// Opens the server's UDP ports on the home router automatically (UPnP IGD, then NAT-PMP), so nobody has to
// log in to their router. The in-game server list sends players to <home IP>:<game port>, which only works
// when that port is open on the router - this is what makes it open.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.NetworkInformation;
using System.Net.Sockets;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Xml;

namespace MxbManager
{
    public static class PortMap
    {
        public static string State = "starting";   // starting | ok | partial | failed | off
        public static string Method, Message = "Checking your router…", ExternalIp, LanIp, Gateway, Router;
        public static long CheckedAt;
        public static bool Cgnat;
        static List<int> mapped = new List<int>();
        static string ctrlUrl, svcType;
        static Thread th;
        static volatile bool stopping;
        static readonly AutoResetEvent kick = new AutoResetEvent(false);
        static readonly object lk = new object();
        const string Desc = "MXB Server";

        public static void Start()
        {
            if (th != null) return;
            th = new Thread(Loop) { IsBackground = true, Name = "portmap" };
            th.Start();
        }
        public static void Retry() { ctrlUrl = null; kick.Set(); }

        public static object Status()
        {
            return new { state = State, method = Method, message = Message, externalIp = ExternalIp, lanIp = LanIp, gateway = Gateway, router = Router, ports = mapped.ToList(), wanted = Wanted(), checkedAt = CheckedAt, cgnat = Cgnat, enabled = Program.Cfg.AutoPortMap };
        }

        static List<int> Wanted()
        {
            var c = Program.Cfg;
            int game = c.RelayEnabled ? c.InternalPort : c.PublicPort;
            var l = new List<int> { game };
            if (c.RelayEnabled && c.PublicPort != game) l.Add(c.PublicPort);
            return l;
        }

        static void Loop()
        {
            string lastState = null;
            while (!stopping)
            {
                try { lock (lk) Run(); }
                catch (Exception e) { State = "failed"; Message = "Automatic port opening failed: " + e.Message; }
                CheckedAt = U.Now();
                if (State != lastState)
                {
                    lastState = State;
                    if (State == "ok") Events.Add("info", "network", "Router ports opened automatically (" + Method + "): UDP " + string.Join(", ", mapped) + (ExternalIp != null ? " on " + ExternalIp : "") + ". The in-game server list can reach your server.");
                    else if (State != "off") Events.Add("warn", "network", Message);
                }
                // renew well before the 1 hour lease runs out; retry failures every 10 minutes
                kick.WaitOne(State == "ok" || State == "partial" ? 20 * 60 * 1000 : 10 * 60 * 1000);
            }
        }

        // ---------- your public address when the router won't tell (UPnP off), for the server-list address the plugin uses:
        // one STUN request (the standard way games and voice chat learn their own internet address). It carries no data
        // about you; switch: Settings → In-game Plugin → "Find my internet address".
        public static string WebIp;
        static long webIpAt; static int webIpBusy;
        static readonly string[][] StunServers = { new[] { "stun.l.google.com", "19302" }, new[] { "stun.cloudflare.com", "3478" } };
        /// <summary>The public IPv4 address for the server list: the router's answer, else STUN's (refreshed every 30 minutes in the background).</summary>
        public static string PublicIp()
        {
            if (!string.IsNullOrEmpty(ExternalIp) && !IsPrivateV4(ExternalIp)) return ExternalIp;
            if (Program.Cfg.Plugin != null && !Program.Cfg.Plugin.FindPublicIp) return null;
            if (U.Now() - webIpAt > 30 * 60 * 1000 && Interlocked.Exchange(ref webIpBusy, 1) == 0)
            {
                webIpAt = U.Now();
                ThreadPool.QueueUserWorkItem(_ =>
                {
                    try
                    {
                        foreach (var s in StunServers)
                        {
                            string ip = null;
                            try { ip = Stun(s[0], int.Parse(s[1])); } catch (Exception e) { Log.Debug("network", "public address from " + s[0] + ": " + e.Message); }
                            if (ip != null && !IsPrivateV4(ip))
                            {
                                if (WebIp != ip) Events.Add("info", "network", "Your internet address is " + ip + " (from a STUN request to " + s[0] + ", because your router didn't say).");
                                WebIp = ip; break;
                            }
                        }
                    }
                    finally { Interlocked.Exchange(ref webIpBusy, 0); }
                });
            }
            return WebIp;
        }

        /// <summary>STUN binding request (RFC 5389): the server answers with the address it saw us come from.</summary>
        static string Stun(string host, int port)
        {
            var addr = Dns.GetHostAddresses(host).FirstOrDefault(a => a.AddressFamily == AddressFamily.InterNetwork);
            if (addr == null) return null;
            using (var u = new UdpClient(AddressFamily.InterNetwork))
            {
                u.Client.ReceiveTimeout = 3000;
                var req = new byte[20]; req[1] = 0x01;                                // binding request, no attributes
                req[4] = 0x21; req[5] = 0x12; req[6] = 0xA4; req[7] = 0x42;           // magic cookie
                var tid = new byte[12]; new Random().NextBytes(tid); Buffer.BlockCopy(tid, 0, req, 8, 12);
                var ep = new IPEndPoint(addr, port);
                for (int attempt = 0; attempt < 2; attempt++)
                {
                    u.Send(req, req.Length, ep);
                    byte[] r;
                    try { var from = new IPEndPoint(IPAddress.Any, 0); r = u.Receive(ref from); } catch (SocketException) { continue; }
                    if (r.Length < 20 || r[0] != 0x01 || r[1] != 0x01) continue;           // binding success response
                    for (int i = 0; i < 12; i++) if (r[8 + i] != tid[i]) return null;
                    int len = (r[2] << 8) | r[3], at = 20;
                    while (at + 4 <= 20 + len && at + 4 <= r.Length)
                    {
                        int type = (r[at] << 8) | r[at + 1], alen = (r[at + 2] << 8) | r[at + 3];
                        if ((type == 0x0020 || type == 0x0001) && alen >= 8 && r[at + 5] == 0x01 && at + 12 <= r.Length)
                        {
                            var b = new byte[4]; Buffer.BlockCopy(r, at + 8, b, 0, 4);
                            if (type == 0x0020) { b[0] ^= 0x21; b[1] ^= 0x12; b[2] ^= 0xA4; b[3] ^= 0x42; }   // XOR-MAPPED-ADDRESS
                            return new IPAddress(b).ToString();
                        }
                        at += 4 + ((alen + 3) & ~3);
                    }
                }
            }
            return null;
        }
        static bool IsPrivateV4(string ip)
        {
            IPAddress a; if (!IPAddress.TryParse(ip, out a) || a.AddressFamily != AddressFamily.InterNetwork) return true;
            var b = a.GetAddressBytes();
            return b[0] == 10 || b[0] == 127 || (b[0] == 172 && b[1] >= 16 && b[1] < 32) || (b[0] == 192 && b[1] == 168) || (b[0] == 100 && b[1] >= 64 && b[1] < 128) || (b[0] == 169 && b[1] == 254) || b[0] == 0;
        }

        static void Run()
        {
            if (!Program.Cfg.AutoPortMap) { RemoveInner(); State = "off"; Method = null; Message = "Automatic port opening is turned off in Settings."; return; }
            FindNetwork();
            if (Gateway == null) { State = "failed"; Message = "No router found (is this PC connected to the internet?)."; return; }
            var want = Wanted();
            string upErr, pmpErr;
            if (TryUpnp(want, out upErr)) Method = "UPnP";
            else if (TryNatPmp(want, out pmpErr)) { Method = "NAT-PMP"; upErr = null; }
            else
            {
                Method = null; mapped.Clear();
                State = "failed";
                PublicIp();
                Message = "Your router didn't allow automatic port opening (" + (upErr ?? "UPnP is off or not supported") + "). " +
                          "Players can still join with your playit address. To also be joinable from the in-game server list, turn on UPnP in your router's settings and click Try again, " +
                          "or forward UDP " + string.Join(" and ", want) + " to this PC (" + LanIp + "). " +
                          "Forward both: with only the game port open, players who join from the server list get in, but their MXB In-game Plugin can't reach the manager (no admin tools, reports or messages).";
                return;
            }
            Cgnat = IsCgnat(ExternalIp);
            bool all = want.All(p => mapped.Contains(p));
            State = all ? "ok" : "partial";
            Message = Cgnat
                ? "Ports were opened on your router, but your internet provider shares one internet address between many homes (CG-NAT: router address " + ExternalIp + "), so the server list still can't reach you. Players need your playit address."
                : all ? "UDP " + string.Join(" and ", mapped) + " opened on your router automatically (" + Method + "). Players can join from the in-game server list."
                      : "Only UDP " + string.Join(", ", mapped) + " could be opened (" + Method + ").";
            if (Cgnat) State = "partial";
        }

        static void FindNetwork()
        {
            LanIp = null; Gateway = null;
            try
            {
                using (var s = new Socket(AddressFamily.InterNetwork, SocketType.Dgram, ProtocolType.Udp))
                { s.Connect("8.8.8.8", 53); LanIp = ((IPEndPoint)s.LocalEndPoint).Address.ToString(); }   // the address Windows uses for the internet (no packet is sent)
            }
            catch { }
            foreach (var ni in NetworkInterface.GetAllNetworkInterfaces())
            {
                if (ni.OperationalStatus != OperationalStatus.Up) continue;
                var ip = ni.GetIPProperties();
                var gw = ip.GatewayAddresses.Select(g => g.Address).FirstOrDefault(a => a.AddressFamily == AddressFamily.InterNetwork && !a.Equals(IPAddress.Any));
                if (gw == null) continue;
                var me = ip.UnicastAddresses.Select(u => u.Address).FirstOrDefault(a => a.AddressFamily == AddressFamily.InterNetwork);
                if (me == null) continue;
                if (LanIp != null && me.ToString() != LanIp) continue;
                Gateway = gw.ToString(); LanIp = me.ToString(); return;
            }
        }

        static bool IsCgnat(string ip)
        {
            IPAddress a; if (ip == null || !IPAddress.TryParse(ip, out a)) return false;
            var b = a.GetAddressBytes(); if (b.Length != 4) return false;
            return b[0] == 10 || (b[0] == 100 && b[1] >= 64 && b[1] <= 127) || (b[0] == 172 && b[1] >= 16 && b[1] <= 31) || (b[0] == 192 && b[1] == 168);
        }

        // ------------------------------------------------------------------ UPnP
        static bool TryUpnp(List<int> ports, out string err)
        {
            err = null;
            if (ctrlUrl == null && !DiscoverUpnp(out err)) return false;
            mapped.Clear();
            foreach (int p in ports)
            {
                string e = AddUpnp(p);
                if (e == null) mapped.Add(p); else err = e;
            }
            if (mapped.Count == 0) { ctrlUrl = null; return false; }
            try { var r = Soap("GetExternalIPAddress", ""); var m = Regex.Match(r, "<NewExternalIPAddress>([^<]*)<"); if (m.Success && m.Groups[1].Value.Length > 0) ExternalIp = m.Groups[1].Value; } catch { }
            return true;
        }

        static string AddUpnp(int port)
        {
            foreach (int lease in new[] { 3600, 0 })
            {
                try
                {
                    Soap("AddPortMapping",
                        "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + port + "</NewExternalPort><NewProtocol>UDP</NewProtocol>" +
                        "<NewInternalPort>" + port + "</NewInternalPort><NewInternalClient>" + LanIp + "</NewInternalClient><NewEnabled>1</NewEnabled>" +
                        "<NewPortMappingDescription>" + Desc + "</NewPortMappingDescription><NewLeaseDuration>" + lease + "</NewLeaseDuration>");
                    return null;
                }
                catch (Exception e)
                {
                    if (e.Message.Contains("725")) continue;   // OnlyPermanentLeasesSupported -> retry with 0
                    if (e.Message.Contains("718")) return "UDP " + port + " is already forwarded to another device on your network";
                    return e.Message;
                }
            }
            return "the router refused the port";
        }

        static bool DiscoverUpnp(out string err)
        {
            err = null;
            var locs = new List<string>();
            try
            {
                using (var udp = new UdpClient(new IPEndPoint(IPAddress.Parse(LanIp), 0)))
                {
                    udp.Client.ReceiveTimeout = 2500;
                    var ep = new IPEndPoint(IPAddress.Parse("239.255.255.250"), 1900);
                    foreach (var st in new[] { "urn:schemas-upnp-org:device:InternetGatewayDevice:1", "urn:schemas-upnp-org:device:InternetGatewayDevice:2", "urn:schemas-upnp-org:service:WANIPConnection:1" })
                    {
                        var msg = Encoding.ASCII.GetBytes("M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\nST: " + st + "\r\n\r\n");
                        udp.Send(msg, msg.Length, ep); udp.Send(msg, msg.Length, ep);
                    }
                    var end = DateTime.UtcNow.AddSeconds(3);
                    while (DateTime.UtcNow < end)
                    {
                        try
                        {
                            IPEndPoint from = null;
                            var t = Encoding.ASCII.GetString(udp.Receive(ref from));
                            var m = Regex.Match(t, @"(?im)^location:\s*(\S+)");
                            if (m.Success && !locs.Contains(m.Groups[1].Value)) locs.Add(m.Groups[1].Value);
                        }
                        catch (SocketException) { break; }
                    }
                }
            }
            catch (Exception e) { err = "UPnP search failed: " + e.Message; return false; }
            if (locs.Count == 0) { err = "UPnP is off or not supported on your router"; return false; }
            // the router itself first
            foreach (var loc in locs.OrderBy(l => l.Contains("//" + Gateway + ":") ? 0 : 1))
            {
                try
                {
                    var req = (HttpWebRequest)WebRequest.Create(loc); req.Timeout = 4000;
                    string xml; using (var resp = req.GetResponse()) using (var rd = new StreamReader(resp.GetResponseStream())) xml = rd.ReadToEnd();
                    var doc = new XmlDocument(); doc.XmlResolver = null; doc.LoadXml(xml);
                    string name = null; var fn = doc.GetElementsByTagName("friendlyName"); if (fn.Count > 0) name = fn[0].InnerText;
                    foreach (var want in new[] { "WANIPConnection", "WANPPPConnection" })
                        foreach (XmlNode svc in doc.GetElementsByTagName("service"))
                        {
                            string type = Child(svc, "serviceType"), cu = Child(svc, "controlURL");
                            if (type == null || cu == null || type.IndexOf(want, StringComparison.OrdinalIgnoreCase) < 0) continue;
                            ctrlUrl = new Uri(new Uri(loc), cu).ToString(); svcType = type; Router = name;
                            return true;
                        }
                }
                catch { }
            }
            err = "the router answered but has no port-forwarding service";
            return false;
        }

        static string Child(XmlNode n, string local)
        {
            foreach (XmlNode c in n.ChildNodes) if (c.LocalName == local) return c.InnerText.Trim();
            return null;
        }

        static string Soap(string action, string args)
        {
            string body = "<?xml version=\"1.0\"?><s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body>" +
                          "<u:" + action + " xmlns:u=\"" + svcType + "\">" + args + "</u:" + action + "></s:Body></s:Envelope>";
            var req = (HttpWebRequest)WebRequest.Create(ctrlUrl);
            req.Method = "POST"; req.Timeout = 6000; req.ContentType = "text/xml; charset=\"utf-8\"";
            req.Headers.Add("SOAPAction", "\"" + svcType + "#" + action + "\"");
            var b = Encoding.UTF8.GetBytes(body); req.ContentLength = b.Length;
            using (var s = req.GetRequestStream()) s.Write(b, 0, b.Length);
            try { using (var resp = req.GetResponse()) using (var rd = new StreamReader(resp.GetResponseStream())) return rd.ReadToEnd(); }
            catch (WebException we)
            {
                string t = "";
                if (we.Response != null) try { using (var rd = new StreamReader(we.Response.GetResponseStream())) t = rd.ReadToEnd(); } catch { }
                var code = Regex.Match(t, "<errorCode>(\\d+)<"); var desc = Regex.Match(t, "<errorDescription>([^<]*)<");
                throw new Exception(code.Success ? "router error " + code.Groups[1].Value + (desc.Success ? " " + desc.Groups[1].Value : "") : we.Message);
            }
        }

        // ------------------------------------------------------------------ NAT-PMP (Apple and some other routers)
        static bool TryNatPmp(List<int> ports, out string err)
        {
            err = null;
            try
            {
                using (var u = new UdpClient())
                {
                    u.Client.ReceiveTimeout = 1500;
                    u.Connect(Gateway, 5351);
                    var ep = new IPEndPoint(IPAddress.Any, 0);
                    u.Send(new byte[] { 0, 0 }, 2);
                    var r = u.Receive(ref ep);
                    if (r.Length >= 12 && r[2] == 0 && r[3] == 0) ExternalIp = new IPAddress(new[] { r[8], r[9], r[10], r[11] }).ToString();
                    mapped.Clear();
                    foreach (int p in ports)
                    {
                        u.Send(PmpReq(p, 3600), 12);
                        r = u.Receive(ref ep);
                        if (r.Length >= 4 && r[2] == 0 && r[3] == 0) mapped.Add(p); else err = "NAT-PMP error " + (r.Length >= 4 ? ((r[2] << 8) | r[3]).ToString() : "?");
                    }
                }
                return mapped.Count > 0;
            }
            catch (SocketException) { err = "no NAT-PMP"; return false; }
        }
        static byte[] PmpReq(int p, int life)
        {
            return new byte[] { 0, 1, 0, 0, (byte)(p >> 8), (byte)p, (byte)(p >> 8), (byte)p, (byte)(life >> 24), (byte)(life >> 16), (byte)(life >> 8), (byte)life };
        }

        // ------------------------------------------------------------------ cleanup when the manager closes
        public static void Remove() { stopping = true; try { lock (lk) RemoveInner(); } catch { } }
        static void RemoveInner()
        {
            if (mapped.Count == 0) return;
            foreach (int p in mapped.ToList())
            {
                try
                {
                    if (Method == "UPnP") Soap("DeletePortMapping", "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + p + "</NewExternalPort><NewProtocol>UDP</NewProtocol>");
                    else if (Method == "NAT-PMP") using (var u = new UdpClient()) { u.Client.ReceiveTimeout = 1000; u.Connect(Gateway, 5351); u.Send(PmpReq(p, 0), 12); var ep = new IPEndPoint(IPAddress.Any, 0); u.Receive(ref ep); }
                }
                catch { }
            }
            mapped.Clear();
        }
    }
}
