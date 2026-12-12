// Talking to the MXB In-game Plugin of players on this server.
//
// The plugin sends small UDP packets to the same address the game is connected to (the playit address, or the
// public port). The relay sees them before the game would, answers them here, and never passes them on.
// Nothing else is needed: no extra port or tunnel.
//
// Every packet is text:  "MXBQ1\n" then key=value lines (plugin → manager)
//                        "MXBA1\n" then key=value lines (manager → plugin)
// t= says what it is, id= ties an answer to its question, guid= is the sender's GUID. A key may repeat (rows).
// Repeated rows (p, s, b, e, r, c, h, f, j, m) are capped so an answer stays one UDP packet (~1350 bytes); "|" separates
// a row's fields and "|" inside data becomes "/". Plain fields are cut at 300 characters (s= rows at 1000).
//
// ---------------------------------------------------------------- requests anyone may send
//   hello   guid name ver [pmoff=1|0] → server, manager, message, force.<setting>=on|off, notices, block,
//                                      admin=1|0 (some staff login exists), stafflogin=password|discord|both,
//                                      menu=all|admins, reasons (";"-separated), route (server-list address > playit address),
//                                      pm=1|0 (Plugin.PrivateMessages: private messages on here),
//                                      + the Discord staff offer (below) when it applies
//   poll    guid [ack=<notice id>] [token] [pmoff=1|0] [pmack=<highest pm id it has>]
//                                    → any notice waiting for this player (sent every 2 s):
//                                      notice, kind (kick|ban|banned|warn|mute), by, reason, expires, secs, server
//                                      (kind=mute also: text, until; text "You are no longer muted." when lifted).
//                                      With a valid token: rep=<newest report id, 0 = none>, role=<role id>, rolename,
//                                      tag, color, perms=<comma-separated permission keys> (always fresh).
//                                      Without a valid token: the Discord staff offer when it applies.
//                                      With or without a token: waiting private messages (see pm below) as
//                                      m=<id>|<from num>|<from name>|<HH:mm>|<text> rows, oldest first, as many as fit.
//   players guid [token]            → p=<num>|<name>|<spectator 0/1>|<minutes on>|<plugin 0/1>|<active warnings, empty
//                                      without a staff token>|<staff tag or empty>|<#color or empty>|<muted 1/0>
//                                      |<can get a PM now 1/0: plugin in touch, PMs on here, their pmoff isn't 1>
//                                      Tag and colour show for riders who are staff right now (logged in by password,
//                                      or Discord auto-staff) - to everyone.
//   info    guid                    → ok, server, running, players, spectators, max, track, session, uptime, race,
//                                      practice, warmup, weather, discord, address, warn_limit, manager, plugin_players,
//                                      staff=<Name>:<count>:<#color>;...  (roles with someone online, highest rank first)
//   card    guid [token] num name   → a player card (num=me for your own): ok, name, num, you, admin, plugin,
//                                      f=<label>|<value> rows, h=<MM/dd>|<action>|<reason>|<by> rows
//   report  guid num name reason    → ok, msg. One report per 60 s per sender, otherwise
//                                      error="Wait a minute before reporting again.". Staff see it through poll rep=.
//                                      Also posted to Discord in the background when the bot is connected and
//                                      Plugin.ReportsToDiscord is on: channel Plugin.ReportChannelId, else the
//                                      /reportplayer channel (Discord.ReportChannelId), else not posted; pings
//                                      Plugin.ReportPingRoleId if set. Failures go to Events.
//   pm      guid to=<race num> toname=<name> text=<up to 200 chars>
//                                    → ok=1, or ok=0 error= one of: "Private messages are off on this server.",
//                                      "Type a message first.", "That rider isn't on the server any more.", "That's you.",
//                                      "You need to be on the server to send private messages.",
//                                      "They don't have the MXB plugin, so they can't get private messages.",
//                                      "They aren't taking private messages." (their pmoff=1), "You're muted.",
//                                      "Slow down a little." (max 1 per 1.5 s and 20 per minute per sender).
//                                      Blocked words become ***. Both riders must be on this server.
//                                      The message waits for the recipient (in memory only: max 30, dropped after
//                                      10 minutes, oldest dropped first) and comes in their poll answers as m= rows until
//                                      they send pmack= with its id or higher. It's also pushed at once to their last
//                                      known address as t=pm-in with the same m= rows. Ids only ever go up.
//                                      In m= text a "|" becomes "¦". Message text is never logged or saved.
//
// ---------------------------------------------------------------- staff login
// Staff roles live in config Plugin.Roles (Settings → Staff Roles). Each has an id, name, tag, #color, rank,
// optional password (PBKDF2-SHA256, 100000 iterations, 16-byte salt), optional Discord role and permission keys:
//   warn kick ban_short ban_long ban_perm unban clear_warn note say view_reports view_bans view_log
//   view_chat view_history view_joins restart settings roles
// The built-in "owner" role always exists and has every permission. Plugin.StaffLogin = password | discord | both.
// The passwords themselves never travel: only a one-time proof of them.
//   login1  guid                    → ok=1, iter=100000, nonce, s=<roleId>|<saltB64> per role with a password
//                                      (also salt= / salt2= for the "admin" / "mod" roles, for 1.3.0 plugins)
//   login2  guid nonce p=<roleId>|<proof> ... [proof] [proof2]
//                                    → ok=1, token, role=<roleId>, rolename, tag, color, perms
//                                      proof = hex HMAC-SHA256(key = PBKDF2(password, that role's salt), nonce);
//                                      proof / proof2 are the 1.3.0 fields for the admin / mod salts.
//                                      Several matches: the highest rank wins. None: ok=0 error="Wrong password."
//                                      (one failure counted; 5 per IP in 10 minutes locks login for 10 minutes).
//   With StaffLogin=discord both answer ok=0 error="This server uses Discord roles for staff.".
// Discord auto-staff (StaffLogin discord or both): when the sender's GUID is linked to a Discord member who has a
// role's Discord role (highest rank wins; member roles re-read about every 60 s), hello and every poll without a valid
// token carry stoken, srole, sname, stag, scolor, sperms (same meaning as login2's token, role, rolename, tag, color,
// perms). When the member loses the role, that token stops working and the offer stops.
// Requests with a token answer ok=0 error=login when the session is missing, expired, belongs to another GUID, its
// role was deleted, or it no longer fits the login mode / Discord role. Without the permission a request needs:
// ok=0 error="Your role can't do that.".
//
// ---------------------------------------------------------------- staff requests (guid token ...)    [permission]
//   act     action num name reason [secs] → ok, msg
//              warn [warn] · kick [kick] · ban1h [ban_short] · ban1d ban7d [ban_long] · banperm [ban_perm]
//              bantemp secs=600..30 days [ban_short up to 3600 s, ban_long above]
//              mute secs=60..86400 or 0 = until they leave [mute] · unmute [mute]
//   say     text                    → ok, msg                       [say]   message to the server chat
//   bans                            → count, b=<guid>|<name>|<temp|perm|session>|<expires>|<reason>|<by>  newest first [view_bans]
//   unban   target reason           → ok, msg   target = the banned player's GUID (from bans)               [unban]
//   modlog                          → e=<MM/dd HH:mm>|<action>|<name>|<reason>|<by>  newest first          [view_log]
//   reports                         → last=<newest report id>, r=<id>|<HH:mm>|<from>|<num>|<name>|<reason>  newest first [view_reports]
//   chat    [fmt=2]                 → c=<id>|<HH:mm:ss>|<name>|<text>|<flags>  newest last                [view_chat]
//              name empty = server / system line; flags: h = hidden by staff (text left empty), f = caught by the
//              word filter, m = sent while muted. 1.3.0 plugins (hello ver below 1.4.0, and no fmt=2) still get
//              the old c=<HH:mm:ss>|<text> rows without hidden lines.
//   chathide line=<id>              → ok, msg="Hidden from the logs and Discord."                         [chat_hide]
//              (id= is already the packet id, so the chat line id goes in line=; a second id= line also works)
//              Hides the line from the manager's console/chat view, from later chat answers, and from the Discord
//              chat relay if it hasn't been posted yet (the relay posts every 2 s; lines already posted to Discord
//              stay). Messages already shown in riders' games can't be deleted.
//   note    num name text           → ok, msg   sets the player's staff note (empty text clears it)       [note]
//   clearwarn num name              → ok, msg                                                             [clear_warn]
//   server  action=restart          → ok, msg   restarts the game server                                  [restart]
//   joins                           → j=<MM/dd HH:mm>|join|leave|<name>|<num>  newest first (last 200 kept) [view_joins]
//   history num name | target=<guid> → ok, name, guid, first=<first seen, e.g. Dec 9, 2026>, playtime=<hours, 1 decimal>,
//              h=<MM/dd HH:mm>|<kind>|<text>|<by>  newest first, up to 30
//              kinds: join leave warn kick ban unban mute note report name                       [view_history]
//   settings [page=N]               → ok, page, pages, s=<key>|<type>|<group>|<label>|<value>|<options>, x=<key>  [settings]
//              type: bool (1/0) · int · text · longtext (lines) · choice (options "a,b,c").
//              In values "\" is sent as "\\", a newline as "\n" and "|" as "\p" (unescape in that order of
//              precedence: "\\", "\n", "\p"). x=<key> marks a value cut to fit the packet (later lines left out):
//              saving it replaces the whole list. Plugin.StaffLogin also needs the roles permission.
//   setsetting key value            → ok, msg   value escaped like above (a literal "|" is fine too)       [settings]
//              Validated and saved exactly like the manager's own Settings page.
//
// ---------------------------------------------------------------- mutes
// The MX Bikes dedicated server has no per-rider mute or chat-block console command (its console only takes kick,
// eject, whitelist/blacklist update, restart and the like; server.ini can only turn chat off for everyone), so the
// manager enforces mutes itself: a muted rider's chat lines get flag m and never reach the Discord chat relay; the
// first line they send while muted earns an automatic warning ("Chatting while muted", by "Mute"), the next one a kick.
// Their plugin gets a notice (kind=mute) so it can tell them. Their lines still show in other riders' games.
//
// The manager can also send a notice straight away ("t=notice") to the address the player last polled from, and
// private messages the same way ("t=pm-in", m= rows as in poll).
using System;
using System.Collections.Generic;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Reflection;
using System.Security.Cryptography;
using System.Text;
using System.Threading;

namespace MxbManager
{
    public static class PluginTalk
    {
        static readonly byte[] Magic = Encoding.ASCII.GetBytes("MXBQ1\n");
        class Client { public string Guid, Name, Ver, Key; public EndPoint Ep; public long LastSeen; public bool PmOff; }
        class Pm { public int Id; public long T; public int FromNum; public string FromName, Text; }
        class Notice { public int Id; public List<KeyValuePair<string, string>> F = new List<KeyValuePair<string, string>>(); public long Until; }
        class Session { public string Guid, Name, RoleId; public long Expires; public bool Discord; public StaffRole R; }
        class Rep { public int Id; public long T; public string From, Name, Guid, Reason; public int Num; }
        class NoteEv { public long T; public string Guid, Text, By; }
        class DStaff { public string Uid; public List<string> Roles; public long At; public bool Busy; }

        static readonly object lk = new object();
        static readonly Dictionary<string, Client> clients = new Dictionary<string, Client>();      // by GUID
        static readonly Dictionary<string, Notice> notices = new Dictionary<string, Notice>();      // by GUID
        static readonly Dictionary<string, KeyValuePair<string, long>> nonces = new Dictionary<string, KeyValuePair<string, long>>();   // GUID → nonce, expiry
        static readonly Dictionary<string, Session> sessions = new Dictionary<string, Session>();   // token → session
        static readonly Dictionary<string, List<long>> loginFails = new Dictionary<string, List<long>>();
        static readonly Dictionary<string, List<long>> rate = new Dictionary<string, List<long>>();
        static readonly Dictionary<string, long> logged = new Dictionary<string, long>();
        static readonly Dictionary<string, DStaff> dstaff = new Dictionary<string, DStaff>();        // GUID → Discord roles of the linked member
        static readonly List<Rep> reports = new List<Rep>();                                        // in-game reports, last 50
        static readonly List<NoteEv> noteLog = new List<NoteEv>();                                  // in-game note changes, last 200
        static readonly Dictionary<string, List<Pm>> pms = new Dictionary<string, List<Pm>>();      // recipient GUID → waiting private messages (memory only)
        static readonly Dictionary<string, List<long>> pmSent = new Dictionary<string, List<long>>(); // sender GUID → send times (rate limit)
        static Socket sock;
        static int noticeSeq, reportSeq, pmSeq;
        static long windowStart; static int windowCount;
        public static long Answered;
        const string NoPerm = "Your role can't do that.";

        static PluginConfig P { get { return Program.Cfg.Plugin ?? (Program.Cfg.Plugin = new PluginConfig()); } }

        public static bool IsQuery(byte[] buf, int n)
        {
            if (n < Magic.Length || n > 2048) return false;
            for (int i = 0; i < Magic.Length; i++) if (buf[i] != Magic[i]) return false;
            return true;
        }

        /// <summary>The forced settings as the plugin names them: key → "on"/"off".</summary>
        public static Dictionary<string, string> Forced()
        {
            var p = P;
            var d = new Dictionary<string, string>();
            Action<string, string> add = (k, v) => { v = (v ?? "").Trim().ToLower(); if (v == "on" || v == "off") d[k] = v; };
            add("notices", p.ForceNotices);
            add("playit_from_list", p.ForcePlayitFromList);
            add("join_hint", p.ForceJoinHint);
            return d;
        }

        static string One(string s, int max) { s = (s ?? "").Replace("\r", " ").Replace("\n", " ").Trim(); return s.Length > max ? s.Substring(0, max) : s; }

        /// <summary>Has this player's plugin been in touch in the last few seconds?</summary>
        public static bool HasPlugin(string guid)
        {
            if (string.IsNullOrEmpty(guid)) return false;
            lock (lk) { Client c; return clients.TryGetValue(guid, out c) && U.Now() - c.LastSeen < 10000; }
        }

        public static int PluginPlayers() { lock (lk) return clients.Values.Count(c => U.Now() - c.LastSeen < 10000); }

        /// <summary>
        /// Shows a full-screen notice in the player's game (kick, ban, banned, warn). Returns how many seconds to wait
        /// before removing them, or 0 if they don't have the plugin (or notices are off).
        /// </summary>
        public static int NoticeFor(string guid, string kind, string by, string reason, string expires, int seconds)
        {
            var p = P;
            if (!HasPlugin(guid)) return 0;
            if (kind != "warn" && !p.KickBanNotices) return 0;
            int secs = kind == "warn" ? 0 : Math.Max(0, Math.Min(60, seconds));
            var n = new Notice { Id = Interlocked.Increment(ref noticeSeq), Until = U.Now() + Math.Max(secs, 8) * 1000L + 20000 };
            Action<string, string> f = (k, v) => n.F.Add(new KeyValuePair<string, string>(k, One(v, 160)));
            f("notice", n.Id.ToString()); f("kind", kind); f("by", by); f("reason", reason); f("expires", expires); f("secs", secs.ToString());
            f("server", Program.Cfg.JoinName);
            Push(guid, n, kind, secs);
            return secs;
        }

        /// <summary>Tells a rider's plugin they were muted or unmuted (kind=mute with text, by, until).</summary>
        public static void MuteNotice(string guid, string text, string by, string reason, string until)
        {
            if (!HasPlugin(guid)) return;
            var n = new Notice { Id = Interlocked.Increment(ref noticeSeq), Until = U.Now() + 30000 };
            Action<string, string> f = (k, v) => n.F.Add(new KeyValuePair<string, string>(k, One(v, 200)));
            f("notice", n.Id.ToString()); f("kind", "mute"); f("text", text); f("by", by); f("reason", reason); f("until", until); f("expires", until); f("secs", "0");
            f("server", Program.Cfg.JoinName);
            Push(guid, n, "mute", 0);
        }

        static void Push(string guid, Notice n, string kind, int secs)
        {
            Client c;
            lock (lk) { notices[guid] = n; clients.TryGetValue(guid, out c); }
            if (c != null && c.Ep != null && sock != null)
            {
                try { var b = Build("notice", null, n.F); sock.SendTo(b, c.Ep); } catch (Exception e) { Log.Debug("plugin", "notice push failed: " + e.Message); }
            }
            Events.Add("info", "plugin", "Showing a " + kind + " notice in " + (c != null ? c.Name : guid) + "'s game" + (secs > 0 ? " for " + secs + " s" : ""));
        }

        static int Cap(string key) { return key == "s" ? 1000 : 300; }
        static byte[] Build(string t, string id, IEnumerable<KeyValuePair<string, string>> f)
        {
            var sb = new StringBuilder("MXBA1\n");
            sb.Append("t=").Append(t).Append('\n');
            if (id != null) sb.Append("id=").Append(id).Append('\n');
            foreach (var kv in f) sb.Append(kv.Key).Append('=').Append(One(kv.Value, Cap(kv.Key))).Append('\n');
            return Encoding.UTF8.GetBytes(sb.ToString());
        }

        static bool Limited(string key, int perSecond)
        {
            long now = U.Now();
            lock (rate)
            {
                if (now - windowStart > 1000) { windowStart = now; windowCount = 0; }
                if (++windowCount > 300) return true;
                List<long> l; if (!rate.TryGetValue(key, out l)) rate[key] = l = new List<long>();
                l.RemoveAll(x => now - x > 1000);
                if (l.Count >= perSecond) return true;
                l.Add(now);
                if (rate.Count > 3000) rate.Clear();
                return false;
            }
        }

        /// <summary>Called by the relay for every plugin packet.</summary>
        public static void Handle(Socket s, byte[] buf, int n, EndPoint from, string key)
        {
            sock = s;
            if (Limited(key, 20)) return;
            var q = new Dictionary<string, string>();
            var all = new List<KeyValuePair<string, string>>();
            foreach (var line in Encoding.UTF8.GetString(buf, Magic.Length, n - Magic.Length).Split('\n'))
            {
                int i = line.IndexOf('=');
                if (i > 0)
                {
                    string k = line.Substring(0, i).Trim(), v = line.Substring(i + 1).Trim();
                    if (!q.ContainsKey(k)) q[k] = v;
                    all.Add(new KeyValuePair<string, string>(k, v));
                }
            }
            Func<string, string> g = k => q.ContainsKey(k) ? q[k] : "";
            string t = g("t"); if (t == "") t = "hello";
            string id = g("id"), guid = One(g("guid"), 40).ToUpperInvariant();
            var a = new List<KeyValuePair<string, string>>();
            Action<string, string> f = (k, v) => a.Add(new KeyValuePair<string, string>(k, v ?? ""));
            // a staff request: a valid token, and the role has the permission (null = any staff)
            Func<string, Session> staff = perm =>
            {
                var ses = Auth(g("token"), guid, f);
                if (ses == null) return null;
                if (perm != null && !Staff.Has(ses.R, perm)) { f("ok", "0"); f("error", NoPerm); return null; }
                return ses;
            };
            try
            {
                Session ses;
                switch (t)
                {
                    case "hello": Hello(guid, One(g("name"), 60), One(g("ver"), 20), from, key, f); PmOff(guid, g("pmoff")); break;
                    case "poll": Poll(guid, g("ack"), g("token"), from, key, f); PmOff(guid, g("pmoff")); PmAck(guid, g("pmack")); PmRows(guid, t, id, a); break;
                    case "pm": SendPm(guid, g("to"), g("toname"), g("text"), f); break;
                    case "login1": Login1(guid, key, f); break;
                    case "login2": Login2(guid, g("nonce"), g("proof"), g("proof2"), all.Where(x => x.Key == "p").Select(x => x.Value).Take(40).ToList(), key, f); break;
                    case "players": Players(Find(g("token"), guid) != null, f); break;
                    case "info": Info(f); break;
                    case "card": Card(guid, g("token"), g("num"), g("name"), f); break;
                    case "lap": Lap(guid, One(g("track"), 80), g("ms"), g("valid"), One(g("bike"), 60), f); break;
                    case "result": Result(guid, One(g("track"), 80), One(g("session"), 30), g("pos"), g("of"), g("best"), g("laps"), f); break;
                    case "rides": Rides(guid, g("part"), g("share") == "1", all.Where(x => x.Key == "s").Select(x => x.Value).Take(40).ToList(), all.Where(x => x.Key == "res").Select(x => x.Value).Take(12).ToList(), f); break;
                    case "report": Report(guid, g("num"), g("name"), One(g("reason"), 120), f); break;
                    case "act": if ((ses = staff(null)) != null) Act(ses, g("action"), g("num"), g("name"), One(g("reason"), 120), g("secs"), f); break;
                    case "say": if ((ses = staff("say")) != null) Say(ses, One(g("text"), 200), f); break;
                    case "bans": if ((ses = staff("view_bans")) != null) Bans(f); break;
                    case "unban": if ((ses = staff("unban")) != null) Unban(ses, One(g("target"), 40), One(g("reason"), 120), f); break;
                    case "modlog": if ((ses = staff("view_log")) != null) ModLog(f); break;
                    case "reports": if ((ses = staff("view_reports")) != null) Reports(f); break;
                    case "chat": if ((ses = staff("view_chat")) != null) Chat(g("fmt") == "2" || NewPlugin(guid), f); break;
                    case "chathide": f("ok", "0"); f("error", "Hiding chat lines is done from the MXB Server Manager, not the game."); break;
                    case "note": if ((ses = staff("note")) != null) Note(ses, g("num"), g("name"), One(g("text"), 200), f); break;
                    case "clearwarn": if ((ses = staff("clear_warn")) != null) ClearWarn(ses, g("num"), g("name"), f); break;
                    case "server": if ((ses = staff("restart")) != null) ServerAct(ses, g("action"), f); break;
                    case "joins": if ((ses = staff("view_joins")) != null) Joins(f); break;
                    case "history": if ((ses = staff("view_history")) != null) History(g("num"), g("name"), One(g("target"), 40).ToUpperInvariant(), f); break;
                    case "settings": if ((ses = staff("settings")) != null) Settings(ses, g("page"), f); break;
                    case "setsetting": if ((ses = staff("settings")) != null) SetSetting(ses, g("key"), g("value"), f); break;
                    default: f("ok", "0"); f("error", "unknown request"); break;
                }
            }
            catch (Exception e) { a.Clear(); f("ok", "0"); f("error", "manager error: " + e.Message); Log.Error("plugin", t + ": " + e.Message); }
            try { s.SendTo(Build(t, id, a), from); Interlocked.Increment(ref Answered); }
            catch (Exception e) { Log.Debug("plugin", "Couldn't answer the plugin at " + key + ": " + e.Message); }
        }

        /// <summary>chathide: "id" is already the packet id, so the chat line id comes as line=, or as a second id= line.</summary>
        static string LineId(List<KeyValuePair<string, string>> all, string line)
        {
            if (!string.IsNullOrEmpty(line)) return line;
            var ids = all.Where(x => x.Key == "id").Select(x => x.Value).ToList();
            return ids.Count >= 2 ? ids[1] : "";
        }

        /// <summary>Plugins from 1.4.0 on get the new chat rows.</summary>
        static bool NewPlugin(string guid)
        {
            string v; lock (lk) { Client c; v = clients.TryGetValue(guid, out c) ? c.Ver : null; }
            return v != null && Updates.Compare(v, "1.4.0") >= 0;
        }

        static void Seen(string guid, string name, string ver, EndPoint from, string key)
        {
            if (guid.Length == 0) return;
            lock (lk)
            {
                Client c; if (!clients.TryGetValue(guid, out c)) clients[guid] = c = new Client { Guid = guid };
                if (!string.IsNullOrEmpty(name)) c.Name = name;
                if (!string.IsNullOrEmpty(ver)) c.Ver = ver;
                c.Ep = from; c.Key = key; c.LastSeen = U.Now();
                if (clients.Count > 2000) foreach (var old in clients.Values.Where(x => U.Now() - x.LastSeen > 3600000).Select(x => x.Guid).ToList()) clients.Remove(old);
            }
        }

        static string NameOf(string guid)
        {
            var on = ServerLog.OnlineList().FirstOrDefault(x => x.Guid == guid);
            if (on != null) return on.Name;
            lock (lk) { Client c; if (clients.TryGetValue(guid, out c) && !string.IsNullOrEmpty(c.Name)) return c.Name; }
            return guid;
        }

        // ---------- laps (plugin 1.4.0+): one per lap while riding here, and their riding history from every server
        static readonly Dictionary<string, long> lastLap = new Dictionary<string, long>();
        static void Lap(string guid, string track, string ms, string valid, string bike, Action<string, string> f)
        {
            var on = ServerLog.OnlineList().FirstOrDefault(x => x.Guid == guid);
            int t; int.TryParse(ms, out t);
            lock (lk) { long at; if (lastLap.TryGetValue(guid, out at) && U.Now() - at < 4000) { f("ok", "0"); f("error", "too fast"); return; } lastLap[guid] = U.Now(); }
            // the track the server is running wins; the plugin's name for it only when the console hasn't said yet
            string tr = ServerLog.CurrentTrack; if (string.IsNullOrEmpty(tr)) tr = track;
            bool ok = on != null && t >= 0 && t < 3600000 && ServerLog.AddLap(guid, tr, t, valid == "1" && t >= 5000, bike);
            f("ok", ok ? "1" : "0");
        }
        static void Result(string guid, string track, string session, string pos, string of, string best, string laps, Action<string, string> f)
        {
            var on = ServerLog.OnlineList().FirstOrDefault(x => x.Guid == guid);
            int p, o, b, l; int.TryParse(pos, out p); int.TryParse(of, out o); int.TryParse(best, out b); int.TryParse(laps, out l);
            string tr = ServerLog.CurrentTrack; if (string.IsNullOrEmpty(tr)) tr = track;
            bool ok = on != null && !string.IsNullOrWhiteSpace(session) && ServerLog.AddResult(guid, tr, session, p, o, b, l);
            f("ok", ok ? "1" : "0");
        }
        static void Rides(string guid, string part, bool share, List<string> rows, List<string> results, Action<string, string> f)
        {
            if (!ServerLog.OnlineList().Any(x => x.Guid == guid)) { f("ok", "0"); return; }
            int pn; int.TryParse(part, out pn);
            var list = new List<RideRow>();
            foreach (var s in rows)
            {
                var c = s.Split('|'); if (c.Length < 4) continue;
                int laps, best; int.TryParse(c[2], out laps); int.TryParse(c[3], out best);
                if (string.IsNullOrWhiteSpace(c[1]) || laps <= 0) continue;
                list.Add(new RideRow { Server = One(c[0], 60), Track = One(c[1], 80), Laps = Math.Min(laps, 100000), Best = best, Date = c.Length > 4 ? One(c[4], 10) : "" });
            }
            // results "server|track|session|position|of|best ms|date": only kept when they share
            var res = new List<string>();
            foreach (var s in results)
            {
                var c = s.Split('|'); if (c.Length < 7) continue;
                int pos, of, best; int.TryParse(c[3], out pos); int.TryParse(c[4], out of); int.TryParse(c[5], out best);
                if (pos <= 0 || of <= 0) continue;
                res.Add(One(c[0], 60).Replace("|", "/") + "|" + One(c[1], 80).Replace("|", "/") + "|" + One(c[2], 30).Replace("|", "/") + "|" + pos + "|" + of + "|" + Math.Max(0, best) + "|" + One(c[6], 10).Replace("|", "/"));
            }
            ServerLog.SetShared(guid, pn, share, list, res);
            f("ok", "1");
        }

        static void Hello(string guid, string name, string ver, EndPoint from, string key, Action<string, string> f)
        {
            Seen(guid, name, ver, from, key);
            ServerLog.PluginSeenNow(guid);
            var p = P;
            f("server", Program.Cfg.JoinName);
            f("manager", Program.Version);
            if (!string.IsNullOrWhiteSpace(p.ForceMessage)) f("message", p.ForceMessage);
            var forced = Forced();
            foreach (var kv in forced) f("force." + kv.Key, kv.Value);
            f("notices", p.KickBanNotices ? "1" : "0");
            f("block", p.BlockControls ? "1" : "0");
            f("admin", Staff.AnyLogin() ? "1" : "0");   // a staff login exists
            f("stafflogin", Staff.Mode());
            f("menu", p.MenuForEveryone ? "all" : "admins");
            f("pm", p.PrivateMessages ? "1" : "0");
            f("reasons", string.Join(";", (p.AdminReasons ?? new List<string>()).Select(x => (x ?? "").Replace(";", ",").Trim()).Where(x => x.Length > 0).Take(12)));
            string from1 = Plugin.ListAddress(), to = (Program.Cfg.PlayitAddress ?? "").Trim();
            if (p.AutoRoute && !string.IsNullOrEmpty(from1) && to.Length > 0) f("route", from1 + ">" + to);
            OfferDiscord(guid, f);
            bool first;
            lock (logged) { long tm; first = !logged.TryGetValue(guid, out tm) || U.Now() - tm > 600000; if (first) logged[guid] = U.Now(); }
            if (first)
                Events.Add("info", "plugin", (name.Length > 0 ? name : "?") + (guid.Length > 0 ? " (GUID " + guid + ")" : "") + " joined with the MXB In-game Plugin " + ver +
                    (forced.Count > 0 ? " - sent your forced settings: " + string.Join(", ", forced.Select(kv => kv.Key + " " + kv.Value)) : ""));
        }

        static void Poll(string guid, string ack, string token, EndPoint from, string key, Action<string, string> f)
        {
            Seen(guid, null, null, from, key);
            Notice n;
            lock (lk)
            {
                if (notices.TryGetValue(guid, out n) && (n.Until < U.Now() || n.Id.ToString() == ack)) { notices.Remove(guid); n = null; }
            }
            if (n != null) foreach (var kv in n.F) f(kv.Key, kv.Value);
            var ses = Find(token, guid);
            if (ses != null)
            {   // logged-in staff: the newest report (so the menu can flag new ones), their role and its permissions
                int last; lock (reports) last = reports.Count > 0 ? reports[reports.Count - 1].Id : 0;
                f("rep", last.ToString()); f("role", ses.R.Id); f("rolename", ses.R.Name); f("tag", ses.R.Tag); f("color", ses.R.Color);
                f("perms", string.Join(",", Staff.PermsOf(ses.R)));
            }
            else OfferDiscord(guid, f);
        }

        // ---------- Discord auto-staff
        /// <summary>The staff role this GUID gets through Discord right now, or null. Member roles are re-read in the
        /// background about once a minute; until the first answer there is none.</summary>
        static StaffRole DiscordRoleFor(string guid)
        {
            if (string.IsNullOrEmpty(guid) || Staff.Mode() == "password") return null;
            var roles = Staff.Roles().Where(r => Links.Valid(r.DiscordRoleId)).ToList();
            if (roles.Count == 0) return null;
            var rec = ServerLog.GetRecord(guid);
            if (rec == null || !Links.Valid(rec.DiscordId)) return null;
            string uid = rec.DiscordId;
            DStaff d; bool refresh = false;
            lock (dstaff)
            {
                if (!dstaff.TryGetValue(guid, out d)) dstaff[guid] = d = new DStaff();
                if (!d.Busy && (d.Uid != uid || U.Now() - d.At > 60000)) { d.Busy = true; refresh = true; }
            }
            if (refresh)
            {
                var dd = d;
                ThreadPool.QueueUserWorkItem(delegate
                {
                    List<string> list = null;
                    try { list = DiscordBot.FreshMemberRoles(uid); } catch (Exception e) { Log.Debug("plugin", "Discord staff check: " + e.Message); }
                    lock (dstaff) { if (list != null) { dd.Roles = list; dd.Uid = uid; } dd.At = U.Now(); dd.Busy = false; }
                });
            }
            List<string> have; lock (dstaff) have = d.Uid == uid ? d.Roles : null;
            if (have == null) return null;
            return roles.Where(r => have.Contains(r.DiscordRoleId.Trim())).OrderByDescending(Staff.RankOf).FirstOrDefault();
        }

        static void OfferDiscord(string guid, Action<string, string> f)
        {
            var role = DiscordRoleFor(guid);
            if (role == null) return;
            string token = null;
            lock (lk)
            {
                foreach (var kv in sessions) if (kv.Value.Guid == guid && kv.Value.Discord && kv.Value.RoleId == role.Id && kv.Value.Expires > U.Now()) { token = kv.Key; break; }
                if (token == null) foreach (var k in sessions.Where(kv => kv.Value.Guid == guid && kv.Value.Discord).Select(kv => kv.Key).ToList()) sessions.Remove(k);
            }
            if (token == null)
            {
                token = NewToken();
                string name = NameOf(guid);
                lock (lk) sessions[token] = new Session { Guid = guid, Name = name, RoleId = role.Id, Discord = true, Expires = U.Now() + 12 * 3600000L };
                Events.Add("info", "plugin", name + " (in game) is staff through Discord: " + role.Name);
            }
            f("stoken", token); f("srole", role.Id); f("sname", role.Name); f("stag", role.Tag); f("scolor", role.Color);
            f("sperms", string.Join(",", Staff.PermsOf(role)));
        }

        static string NewToken()
        {
            var tb = new byte[16]; using (var rng = RandomNumberGenerator.Create()) rng.GetBytes(tb);
            return BitConverter.ToString(tb).Replace("-", "").ToLower();
        }

        // ---------- staff login: the password never travels, only an HMAC of a one-time nonce keyed with its PBKDF2 hash.
        static void Login1(string guid, string key, Action<string, string> f)
        {
            if (Staff.Mode() == "discord") { f("ok", "0"); f("error", "This server uses Discord roles for staff."); return; }
            var pw = Staff.Roles().Where(Staff.HasPassword).ToList();
            if (pw.Count == 0) { f("ok", "0"); f("error", "This server has no in-game staff password. Set one in the MXB Server Manager: Settings → Staff Roles."); return; }
            if (TooManyFails(key)) { f("ok", "0"); f("error", "Too many wrong passwords. Try again in 10 minutes."); return; }
            var nb = new byte[16]; using (var rng = RandomNumberGenerator.Create()) rng.GetBytes(nb);
            string nonce = BitConverter.ToString(nb).Replace("-", "").ToLower();
            lock (lk) nonces[guid + "|" + key] = new KeyValuePair<string, long>(nonce, U.Now() + 60000);
            f("ok", "1");
            f("iter", "100000"); f("nonce", nonce);
            foreach (var r in pw) f("s", r.Id + "|" + r.PasswordSalt);
            var admin = pw.FirstOrDefault(r => r.Id == "admin"); var mod = pw.FirstOrDefault(r => r.Id == "mod");
            if (admin != null) f("salt", admin.PasswordSalt);   // 1.3.0 plugins
            if (mod != null) f("salt2", mod.PasswordSalt);
        }

        /// <summary>Constant-time check of proof = HMAC-SHA256(hash, nonce). False when that password isn't set or no proof was sent.</summary>
        static bool ProofOk(string hash, string nonce, string proof)
        {
            if (string.IsNullOrEmpty(hash) || string.IsNullOrEmpty(proof)) return false;
            byte[] expect;
            using (var h = new HMACSHA256(Convert.FromBase64String(hash))) expect = h.ComputeHash(Encoding.ASCII.GetBytes(nonce));
            byte[] got;
            try { got = Hex(proof); } catch { got = new byte[0]; }
            int diff = expect.Length ^ got.Length;
            for (int i = 0; i < Math.Min(expect.Length, got.Length); i++) diff |= expect[i] ^ got[i];
            return diff == 0;
        }

        static bool TooManyFails(string key)
        {
            string ip = key.Contains(":") ? key.Substring(0, key.LastIndexOf(':')) : key;
            lock (loginFails) { List<long> l; if (!loginFails.TryGetValue(ip, out l)) return false; l.RemoveAll(x => U.Now() - x > 600000); return l.Count >= 5; }
        }
        static void Fail(string key)
        {
            string ip = key.Contains(":") ? key.Substring(0, key.LastIndexOf(':')) : key;
            lock (loginFails) { List<long> l; if (!loginFails.TryGetValue(ip, out l)) loginFails[ip] = l = new List<long>(); l.Add(U.Now()); }
        }

        static void Login2(string guid, string nonce, string proof, string proof2, List<string> rows, string key, Action<string, string> f)
        {
            if (Staff.Mode() == "discord") { f("ok", "0"); f("error", "This server uses Discord roles for staff."); return; }
            var pw = Staff.Roles().Where(Staff.HasPassword).ToList();
            KeyValuePair<string, long> want;
            bool have;
            lock (lk) { have = nonces.TryGetValue(guid + "|" + key, out want); if (have) nonces.Remove(guid + "|" + key); }
            if (!have || want.Value < U.Now() || want.Key != nonce || pw.Count == 0) { f("ok", "0"); f("error", "Login expired. Try again."); return; }
            if (TooManyFails(key)) { f("ok", "0"); f("error", "Too many wrong passwords. Try again in 10 minutes."); return; }
            var match = new List<StaffRole>();
            foreach (var row in rows)
            {
                int bar = row.IndexOf('|'); if (bar <= 0) continue;
                var r = pw.FirstOrDefault(x => x.Id == row.Substring(0, bar).Trim());
                if (r != null && ProofOk(r.PasswordHash, nonce, row.Substring(bar + 1).Trim())) match.Add(r);
            }
            var admin = pw.FirstOrDefault(r => r.Id == "admin"); var mod = pw.FirstOrDefault(r => r.Id == "mod");
            if (admin != null && ProofOk(admin.PasswordHash, nonce, proof)) match.Add(admin);
            if (mod != null && ProofOk(mod.PasswordHash, nonce, proof2)) match.Add(mod);
            string name = NameOf(guid);
            if (match.Count == 0)
            {
                Fail(key);
                Events.Add("warn", "plugin", "Wrong in-game staff password from " + name + " (GUID " + guid + ")");
                f("ok", "0"); f("error", "Wrong password."); return;
            }
            var role = match.OrderByDescending(Staff.RankOf).First();   // several match: the most senior role wins
            string token = NewToken();
            lock (lk)
            {
                sessions[token] = new Session { Guid = guid, Name = name, RoleId = role.Id, Expires = U.Now() + 12 * 3600000L };
                if (sessions.Count > 300) foreach (var k in sessions.Where(kv => kv.Value.Expires < U.Now()).Select(kv => kv.Key).ToList()) sessions.Remove(k);
            }
            Events.Add("info", "plugin", name + " (GUID " + guid + ") logged in as in-game " + role.Name);
            f("ok", "1"); f("token", token); f("role", role.Id); f("rolename", role.Name); f("tag", role.Tag); f("color", role.Color);
            f("perms", string.Join(",", Staff.PermsOf(role)));
        }

        static byte[] Hex(string s)
        {
            s = (s ?? "").Trim();
            var b = new byte[s.Length / 2];
            for (int i = 0; i < b.Length; i++) b[i] = Convert.ToByte(s.Substring(i * 2, 2), 16);
            return b;
        }

        /// <summary>Is this session still good: its role exists, it fits the login mode, and a Discord session's member
        /// still has the role. Sets s.R.</summary>
        static bool Valid(Session s)
        {
            var role = Staff.Role(s.RoleId);
            string mode = Staff.Mode();
            bool ok = role != null && s.Expires > U.Now();
            if (ok && s.Discord) { var d = DiscordRoleFor(s.Guid); ok = d != null && d.Id == s.RoleId; }
            else if (ok && mode == "discord") ok = false;
            if (ok && !s.Discord && !Staff.HasPassword(role)) ok = false;   // the role's password was removed
            s.R = ok ? role : null;
            return ok;
        }

        /// <summary>The live session for this token and GUID, or null (answers nothing).</summary>
        static Session Find(string token, string guid)
        {
            if (string.IsNullOrEmpty(token)) return null;
            Session s;
            lock (lk) { if (!sessions.TryGetValue(token, out s) || s.Guid != guid) return null; }
            if (Valid(s)) return s;
            lock (lk) sessions.Remove(token);
            return null;
        }

        static Session Auth(string token, string guid, Action<string, string> f)
        {
            var s = Find(token, guid);
            if (s == null) { f("ok", "0"); f("error", "login"); }
            return s;
        }

        /// <summary>The staff role a rider has right now (password session or Discord auto-staff), or null.</summary>
        /// <summary>The staff role a rider has right now for immunity: logged in in game, or through their linked Discord account.</summary>
        public static StaffRole RoleOfRider(string guid)
        {
            var a = StaffOf(guid); StaffRole b = null;
            try { b = DiscordRoleFor(guid); } catch { }
            return Staff.RankOf(b) > Staff.RankOf(a) ? b : a;
        }
        /// <summary>The staff role a Discord member gets from their Discord roles (highest rank), or null.</summary>
        public static StaffRole RoleOfDiscordRoles(List<string> memberRoles)
        {
            if (memberRoles == null) return null;
            return Staff.Roles().Where(r => Links.Valid(r.DiscordRoleId) && memberRoles.Contains(r.DiscordRoleId.Trim())).OrderByDescending(Staff.RankOf).FirstOrDefault();
        }

        static StaffRole StaffOf(string guid)
        {
            if (string.IsNullOrEmpty(guid)) return null;
            List<Session> list; lock (lk) list = sessions.Values.Where(x => x.Guid == guid).ToList();
            return list.Where(Valid).Select(x => x.R).OrderByDescending(Staff.RankOf).FirstOrDefault();
        }

        /// <summary>Who did it, for Events lines: "Name (in game, Admin)".</summary>
        static string Who(Session s) { return s.Name + " (in game, " + (s.R != null ? s.R.Name : s.RoleId) + ")"; }
        static string By(Session s) { return s.Name + " (in game)"; }
        static bool Deny(Action<string, string> f) { f("ok", "0"); f("error", NoPerm); return false; }

        // one row field: no newlines, no "|"
        static string Cell(string s, int max) { return One(s, max).Replace("|", "/"); }
        /// <summary>Adds a repeated row if the answer still fits one UDP packet; size = bytes used so far.</summary>
        static bool Row(Action<string, string> f, ref int size, string k, string v)
        {
            int n = Encoding.UTF8.GetByteCount(k) + Encoding.UTF8.GetByteCount(One(v, Cap(k))) + 2;
            if (size + n > 1350) return false;
            size += n; f(k, v);
            return true;
        }
        static string Local(long ms, string fmt) { return new DateTime(1970, 1, 1, 0, 0, 0, DateTimeKind.Utc).AddMilliseconds(ms).ToLocalTime().ToString(fmt, System.Globalization.CultureInfo.InvariantCulture); }

        static string Dur(long sec) { var s = TimeSpan.FromSeconds(Math.Max(0, sec)); return s.TotalDays >= 1 ? (int)s.TotalDays + "d " + s.Hours + "h" : s.TotalHours >= 1 ? (int)s.TotalHours + "h " + s.Minutes + "m" : s.Minutes + "m"; }
        static string Ago(long t) { if (t <= 0) return "never"; var s = TimeSpan.FromMilliseconds(U.Now() - t); return s.TotalDays >= 1 ? (int)s.TotalDays + "d ago" : s.TotalHours >= 1 ? (int)s.TotalHours + "h ago" : Math.Max(1, (int)s.TotalMinutes) + "m ago"; }

        // the server at a glance, for the menu's Server page and the on-track widget
        static void Info(Action<string, string> f)
        {
            var c = Program.Cfg;
            var online = ServerLog.OnlineList();
            f("ok", "1");
            f("server", c.JoinName);
            f("running", Server.Running ? "1" : "0");
            f("players", online.Count(x => !x.Spectator).ToString());
            f("spectators", online.Count(x => x.Spectator).ToString());
            f("max", Stats.IniGet("connection", "maxclient") ?? "");
            f("track", ServerLog.CurrentTrack ?? Stats.IniGet("event", "track") ?? "");
            f("session", string.IsNullOrEmpty(ServerLog.Session) ? "" : System.Text.RegularExpressions.Regex.Replace(ServerLog.Session, @"\s+-\s+\[.*$", ""));
            if (Server.Running) f("uptime", Dur((U.Now() - Server.StartedAt) / 1000));
            string rm = Stats.IniGet("race", "race_minutes"), pr = Stats.IniGet("race", "practice_length"), wu = Stats.IniGet("race", "warmup_length");
            if (!string.IsNullOrEmpty(rm)) f("race", rm + " min");
            if (!string.IsNullOrEmpty(pr)) f("practice", pr + " min");
            if (!string.IsNullOrEmpty(wu)) f("warmup", wu + " min");
            string cond = Stats.IniGet("weather", "conditions");
            f("weather", cond == "1" ? "Cloudy" : cond == "2" ? "Rainy" : "Clear");
            var d = c.Discord;
            if (d != null && !string.IsNullOrWhiteSpace(d.InviteUrl)) f("discord", d.InviteUrl.Trim());
            if (!string.IsNullOrWhiteSpace(c.PlayitAddress)) f("address", c.PlayitAddress.Trim());
            if (c.WarnLimit > 0) f("warn_limit", c.WarnLimit.ToString());
            f("manager", Program.Version);
            f("plugin_players", PluginPlayers().ToString());
            // staff online per role, most senior first
            var counts = online.Select(x => StaffOf(x.Guid)).Where(r => r != null).GroupBy(r => r.Id)
                .Select(g2 => new { R = g2.First(), N = g2.Count() }).OrderByDescending(x => Staff.RankOf(x.R)).ToList();
            f("staff", string.Join(";", counts.Select(x => One(x.R.Name, 30).Replace(":", " ").Replace(";", " ") + ":" + x.N + ":" + x.R.Color)));
        }

        // a player card, like the Discord one: what everyone may see, plus staff fields for logged-in staff (and your own card)
        static void Card(string guid, string token, string num, string name, Action<string, string> f)
        {
            var online = ServerLog.OnlineList();
            OnlinePlayer on = null;
            if (num == "me") on = online.FirstOrDefault(x => x.Guid == guid);
            else on = FindListed(num, name);
            if (on == null) { f("ok", "0"); f("error", "That player isn't on the server any more."); return; }
            PlayerRecord r = null;
            try { r = ServerLog.GetRecord(on.Guid); } catch (Exception e) { Log.Debug("plugin", "card: no record: " + e.Message); }
            bool admin = Find(token, guid) != null;   // any logged-in staff
            bool staff = admin || on.Guid == guid;
            var L = (Program.Cfg.Discord ?? new DiscordConfig()).Card ?? new CardLayout();
            Func<string, bool> show = vis => vis == "all" || vis == null || (vis == "staff" && staff);
            Action<string, string> row = (k, v) => f("f", k + "|" + One(string.IsNullOrEmpty(v) ? "-" : v, 120).Replace("|", "/"));
            Action<Action> safe = a => { try { a(); } catch (Exception e) { Log.Debug("plugin", "card field skipped: " + e.Message); } };
            f("ok", "1");
            f("name", on.Name); f("num", on.Num.ToString()); f("you", on.Guid == guid ? "1" : "0"); f("admin", admin ? "1" : "0");
            f("plugin", HasPlugin(on.Guid) ? "1" : "0");
            if (show(L.Status)) row("Status", "Online now, #" + on.Num + (on.Spectator ? " (spectating)" : "") + " for " + Dur((U.Now() - on.Joined) / 1000));
            var sr = StaffOf(on.Guid);
            if (sr != null) row("Staff", sr.Name);
            if (admin) { var mu = Moderation.MuteOf(on.Guid); if (mu != null) row("Muted", Moderation.UntilText(mu) + " by " + mu.By); }
            if (r != null)
            {
                if (show(L.PlayTime)) safe(() => row("Play time", Dur(r.TotalSeconds) + " over " + r.Joins + " join" + (r.Joins == 1 ? "" : "s")));
                if (show(L.FirstSeen)) safe(() => row("First seen", r.FirstSeen > 0 ? new DateTime(1970, 1, 1, 0, 0, 0, DateTimeKind.Utc).AddMilliseconds(r.FirstSeen).ToLocalTime().ToString("MMM d, yyyy") + " (" + Ago(r.FirstSeen) + ")" : "-"));
                if (show(L.Names)) safe(() => { var names = r.Names ?? new List<string>(); if (names.Count > 1) row("Also known as", string.Join(", ", names.Take(names.Count - 1).Reverse().Take(5))); });
                if (show(L.Discord)) safe(() => row("Discord", string.IsNullOrEmpty(r.DiscordId) ? "not linked" : (string.IsNullOrEmpty(r.DiscordName) ? "linked" : "@" + r.DiscordName)));
                if (show(L.Guid)) safe(() => row("GUID", r.Guid));
                if (show(L.Warnings)) safe(() => row("Warnings", Punish.ActiveWarnings(r) + (Program.Cfg.WarnLimit > 0 ? " of " + Program.Cfg.WarnLimit : "")));
                if (show(L.Punishments)) safe(() =>
                {
                    row("Kicks / bans", r.Kicks + " / " + r.Bans);
                    List<Sanction> recent; lock (ServerLog.Sync) recent = (r.Sanctions ?? new List<Sanction>()).OrderByDescending(x => x.T).Take(4).ToList();
                    foreach (var x in recent) f("h", new DateTime(1970, 1, 1, 0, 0, 0, DateTimeKind.Utc).AddMilliseconds(x.T).ToLocalTime().ToString("MM/dd") + "|" + x.Action + "|" + One(x.Reason, 60).Replace("|", "/") + "|" + One(x.By, 30).Replace("|", "/"));
                });
                if (admin) safe(() => { if (!string.IsNullOrWhiteSpace(r.Notes)) row("Notes", r.Notes); });
                // laps: l=<h this server | a all servers (shared)>|<track>|<laps>|<best ms>|<server>|<date>; r=<server>|<track>|<session>|<pos>|<of>|<best ms>|<date> (shared race results);
                // nolaps=1 = never had the plugin; allprivate=1 = they keep their all-server stats to themselves
                safe(() =>
                {
                    if (r.PluginSeen == 0 && !HasPlugin(r.Guid)) { f("nolaps", "1"); return; }
                    foreach (var x in ServerLog.TrackRows(r, 6)) f("l", "h|" + Cell(x.Track, 40) + "|" + x.Laps + "|" + x.Best + "|" + Cell(x.Server, 30) + "|" + x.Date);
                    // their all-servers history and race results: only when they turned on "Share my all-server stats" in their plugin
                    foreach (var x in ServerLog.ResultRows(r, 6)) f("x", Cell(x.Track, 40) + "|" + Cell(x.Session, 20) + "|" + x.Pos + "|" + x.Of + "|" + x.Best + "|" + new DateTime(1970, 1, 1, 0, 0, 0, DateTimeKind.Utc).AddMilliseconds(x.T).ToLocalTime().ToString("yyyy-MM-dd"));
                    var sh = ServerLog.SharedOf(r.Guid);
                    if (sh == null) f("allprivate", "1");
                    else
                    {
                        foreach (var x in sh.Rides.OrderByDescending(y => y.Date ?? "").Take(8)) f("l", "a|" + Cell(x.Track, 40) + "|" + x.Laps + "|" + x.Best + "|" + Cell(x.Server, 30) + "|" + x.Date);
                        foreach (var x in sh.Results.Take(6)) f("r", One(x, 200));
                    }
                });
            }
        }

        // staff (a valid token) also get each player's active warning count; tags, colours and mutes are for everyone
        static void Players(bool staff, Action<string, string> f)
        {
            f("ok", "1");
            int size = 40;
            foreach (var p in ServerLog.OnlineList().Take(60))
            {
                var role = StaffOf(p.Guid);
                string v = p.Num + "|" + Cell(p.Name, 40) + "|" + (p.Spectator ? 1 : 0) + "|" + Math.Max(0, (U.Now() - p.Joined) / 60000) + "|" + (HasPlugin(p.Guid) ? 1 : 0)
                    + "|" + (staff ? Punish.ActiveWarnings(ServerLog.GetRecord(p.Guid)).ToString() : "")
                    + "|" + (role != null ? Cell(role.Tag, 12) : "") + "|" + (role != null ? role.Color : "") + "|" + (Moderation.IsMuted(p.Guid) ? 1 : 0)
                    + "|" + (PmReady(p.Guid) ? 1 : 0);
                if (!Row(f, ref size, "p", v)) break;
            }
        }

        static string ListName(string n) { return One(n, 40).Replace("|", "/"); }

        // the player the plugin means: its race number, and the name as the plugin's list showed it
        static OnlinePlayer FindListed(string num, string name)
        {
            int n; if (!int.TryParse(num, out n)) return null;
            var online = ServerLog.OnlineList();
            name = (name ?? "").Trim();
            return online.FirstOrDefault(x => x.Num == n && (name == "" || ListName(x.Name) == name || x.Name == name))
                ?? online.FirstOrDefault(x => x.Num == n && ListName(x.Name).Equals(name, StringComparison.OrdinalIgnoreCase));
        }

        static readonly Dictionary<string, long> reported = new Dictionary<string, long>();
        static void Report(string guid, string num, string name, string reason, Action<string, string> f)
        {
            lock (reported) { long t; if (reported.TryGetValue(guid, out t) && U.Now() - t < 60000) { f("ok", "0"); f("error", "Wait a minute before reporting again."); return; } }
            var p = FindListed(num, name);
            if (p == null) { f("ok", "0"); f("error", "That player isn't on the server any more."); return; }
            lock (reported) reported[guid] = U.Now();
            string who = NameOf(guid);
            string why = string.IsNullOrWhiteSpace(reason) ? "no reason given" : reason;
            Events.Add("warn", "alerts", "In-game report from " + who + " (GUID " + guid + ") about #" + p.Num + " " + p.Name + " (GUID " + p.Guid + "): " + why);
            lock (reports)
            {   // kept for the staff's Reports page (not saved: gone when the manager restarts); staff polls see rep=<id>
                reports.Add(new Rep { Id = ++reportSeq, T = U.Now(), From = who, Num = p.Num, Name = p.Name, Guid = p.Guid, Reason = why });
                if (reports.Count > 50) reports.RemoveRange(0, reports.Count - 50);
            }
            try
            {   // to Discord too, in the background (never blocks this thread)
                var me = ServerLog.OnlineList().FirstOrDefault(x => x.Guid == guid);
                DiscordBot.PostInGameReport(p.Name, p.Num, p.Guid, who, me != null ? me.Num : -1, guid, why, Program.Cfg.JoinName,
                    ServerLog.CurrentTrack ?? Stats.IniGet("event", "track") ?? "");
            }
            catch (Exception e) { Events.Add("warn", "plugin", "Couldn't post an in-game report to Discord: " + e.Message); }
            f("ok", "1"); f("msg", "Reported " + p.Name + " to the server's staff.");
        }

        // ---------- private messages between riders with the plugin (relayed, kept in memory only, never logged)
        const int PmKeep = 30; const long PmTtl = 600000;

        static void PmOff(string guid, string v)
        {
            if (guid.Length == 0 || (v != "1" && v != "0")) return;
            lock (lk) { Client c; if (clients.TryGetValue(guid, out c)) c.PmOff = v == "1"; }
        }

        /// <summary>Can this rider get a private message right now: PMs on here, plugin in touch, and they haven't turned PMs off.</summary>
        static bool PmReady(string guid)
        {
            if (!P.PrivateMessages || !HasPlugin(guid)) return false;
            lock (lk) { Client c; return clients.TryGetValue(guid, out c) && !c.PmOff; }
        }

        static void PmAck(string guid, string ack)
        {
            int n; if (guid.Length == 0 || !int.TryParse(ack, out n)) return;
            lock (lk) { List<Pm> l; if (pms.TryGetValue(guid, out l)) { l.RemoveAll(x => x.Id <= n); if (l.Count == 0) pms.Remove(guid); } }
        }

        /// <summary>The waiting messages for this GUID, oldest first (expired ones dropped).</summary>
        static List<Pm> Waiting(string guid)
        {
            lock (lk)
            {
                List<Pm> l; if (!pms.TryGetValue(guid, out l)) return new List<Pm>();
                l.RemoveAll(x => U.Now() - x.T > PmTtl);
                if (l.Count == 0) { pms.Remove(guid); return new List<Pm>(); }
                return l.ToList();
            }
        }

        static string PmRow(Pm m) { return m.Id + "|" + m.FromNum + "|" + Cell(m.FromName, 40) + "|" + Local(m.T, "HH:mm") + "|" + One(m.Text, 200).Replace("|", "¦"); }

        /// <summary>Adds m= rows for the waiting messages to an answer, oldest first, as many as fit the packet.</summary>
        static void PmRows(string guid, string t, string id, List<KeyValuePair<string, string>> a)
        {
            if (guid.Length == 0) return;
            var list = Waiting(guid);
            if (list.Count == 0) return;
            int size = Build(t, id, a).Length;
            Action<string, string> f = (k, v) => a.Add(new KeyValuePair<string, string>(k, v));
            foreach (var m in list) if (!Row(f, ref size, "m", PmRow(m))) break;
        }

        static void SendPm(string guid, string num, string name, string text, Action<string, string> f)
        {
            Action<string> no = e => { f("ok", "0"); f("error", e); };
            if (!P.PrivateMessages) { no("Private messages are off on this server."); return; }
            text = One(text, 200);
            if (text.Length == 0) { no("Type a message first."); return; }
            var to = FindListed(num, name);
            if (to == null) { no("That rider isn't on the server any more."); return; }
            if (to.Guid == guid) { no("That's you."); return; }
            var me = ServerLog.OnlineList().FirstOrDefault(x => x.Guid == guid);
            if (me == null) { no("You need to be on the server to send private messages."); return; }
            if (!HasPlugin(to.Guid)) { no("They don't have the MXB plugin, so they can't get private messages."); return; }
            if (!PmReady(to.Guid)) { no("They aren't taking private messages."); return; }
            if (Moderation.IsMuted(guid)) { no("You're muted."); return; }
            lock (pmSent)
            {
                List<long> l; if (!pmSent.TryGetValue(guid, out l)) pmSent[guid] = l = new List<long>();
                l.RemoveAll(x => U.Now() - x > 60000);
                if ((l.Count > 0 && U.Now() - l[l.Count - 1] < 1500) || l.Count >= 20) { no("Slow down a little."); return; }
                l.Add(U.Now());
                if (pmSent.Count > 500) foreach (var k in pmSent.Where(kv => kv.Value.Count == 0 || U.Now() - kv.Value[kv.Value.Count - 1] > 60000).Select(kv => kv.Key).ToList()) pmSent.Remove(k);
            }
            var pm = new Pm { Id = Interlocked.Increment(ref pmSeq), T = U.Now(), FromNum = me.Num, FromName = me.Name, Text = Moderation.MaskBlocked(text) };
            lock (lk)
            {
                List<Pm> l; if (!pms.TryGetValue(to.Guid, out l)) pms[to.Guid] = l = new List<Pm>();
                l.Add(pm);
                if (l.Count > PmKeep) l.RemoveRange(0, l.Count - PmKeep);   // the oldest waiting ones make room
                foreach (var k in pms.Where(kv => kv.Value.All(x => U.Now() - x.T > PmTtl)).Select(kv => kv.Key).ToList()) pms.Remove(k);
            }
            f("ok", "1");
            PushPms(to.Guid);
        }

        /// <summary>Sends the waiting messages straight to the rider's last known address (t=pm-in), like notices.</summary>
        static void PushPms(string guid)
        {
            Client c; lock (lk) clients.TryGetValue(guid, out c);
            if (c == null || c.Ep == null || sock == null) return;
            var rows = new List<KeyValuePair<string, string>>();
            PmRows(guid, "pm-in", null, rows);
            if (rows.Count == 0) return;
            try { sock.SendTo(Build("pm-in", null, rows), c.Ep); } catch (Exception e) { Log.Debug("plugin", "private message push failed: " + e.Message); }
        }

        static void Reports(Action<string, string> f)
        {
            List<Rep> list; lock (reports) list = reports.ToList();
            f("ok", "1"); f("last", list.Count > 0 ? list[list.Count - 1].Id.ToString() : "0");
            int size = 60;
            for (int i = list.Count - 1; i >= 0; i--)
            {
                var r = list[i];
                if (!Row(f, ref size, "r", r.Id + "|" + Local(r.T, "HH:mm") + "|" + Cell(r.From, 40) + "|" + r.Num + "|" + Cell(r.Name, 40) + "|" + Cell(r.Reason, 120))) break;
            }
        }

        static void Bans(Action<string, string> f)
        {
            var list = ServerLog.BannedPlayers();
            List<string> rows;
            lock (ServerLog.Sync)
                rows = list.OrderByDescending(r => r.BannedAt).Select(r => Cell(r.Guid, 40) + "|" + Cell(r.Names.LastOrDefault() ?? "?", 40) + "|" + r.BanType + "|" +
                    Cell(Punish.ExpiresText(r.BanType, r.BanUntil), 40) + "|" + Cell(string.IsNullOrEmpty(r.BanReason) ? "-" : r.BanReason, 100) + "|" + Cell(string.IsNullOrEmpty(r.BanBy) ? "-" : r.BanBy, 40)).ToList();
            f("ok", "1"); f("count", list.Count.ToString());
            int size = 70;
            foreach (var v in rows) if (!Row(f, ref size, "b", v)) break;
        }

        static void Unban(Session s, string target, string reason, Action<string, string> f)
        {
            var rec = ServerLog.GetRecord(target);
            if (rec == null || rec.BanType == null) { f("ok", "0"); f("error", "That player isn't banned."); return; }
            if (string.IsNullOrWhiteSpace(reason)) reason = "Unbanned in game";
            string by = By(s), name = rec.Names.LastOrDefault() ?? target;
            Events.Add("info", "plugin", Who(s) + ": Unbanning " + name + " - " + reason);
            string g = target, rsn = reason;
            ThreadPool.QueueUserWorkItem(delegate
            {
                try { string r = Punish.Unban(g, rsn, "plugin", by); if (r != "ok") Events.Add("warn", "plugin", "Unbanning " + name + " from the game failed: " + r); }
                catch (Exception e) { Log.Error("plugin", "in-game unban failed: " + e.Message); }
            });
            f("ok", "1"); f("msg", "Unbanning " + name + "…");
        }

        static void ModLog(Action<string, string> f)
        {
            f("ok", "1");
            int size = 60;
            foreach (var x in ServerLog.AllSanctions().Take(25))
            {
                string v = Local(x.T, "MM/dd HH:mm") + "|" + Cell(x.Action, 20) + "|" + Cell(x.Name ?? "?", 40) + "|" + Cell(string.IsNullOrEmpty(x.Reason) ? "-" : x.Reason, 80) + "|" + Cell(string.IsNullOrEmpty(x.By) ? x.Source : x.By, 40);
                if (!Row(f, ref size, "e", v)) break;
            }
        }

        // the game chat, newest last: as many of the last 30 lines as fit
        static void Chat(bool fmt2, Action<string, string> f)
        {
            f("ok", "1");
            var lines = ServerLog.Recent("chat", 30);
            var keep = new List<string>();
            int size = 60;
            for (int i = lines.Count - 1; i >= 0; i--)
            {
                var ln = lines[i];
                string v;
                if (fmt2)
                {
                    string who = ln.Who ?? "", text = who.Length > 0 && ln.Text.StartsWith(who + ": ") ? ln.Text.Substring(who.Length + 2) : ln.Text;
                    v = ln.Id + "|" + Local(ln.T, "HH:mm:ss") + "|" + Cell(who, 40) + "|" + (ln.Hidden ? "" : Cell(text, 160)) + "|" + (ln.Hidden ? "h" : "") + (ln.Flags ?? "");
                }
                else
                {
                    if (ln.Hidden) continue;
                    v = Local(ln.T, "HH:mm:ss") + "|" + Cell(ln.Text, 160);
                }
                int n = Encoding.UTF8.GetByteCount(v) + 3;
                if (size + n > 1350) break;
                size += n; keep.Add(v);
            }
            for (int i = keep.Count - 1; i >= 0; i--) f("c", keep[i]);
        }

        static void ChatHide(Session s, string idText, Action<string, string> f)
        {
            long lid;
            var ln = long.TryParse(idText, out lid) ? ServerLog.ById(lid) : null;
            if (ln == null || ln.Cat != "chat") { f("ok", "0"); f("error", "That chat line is too old to hide."); return; }
            if (!ln.Hidden)
            {
                Moderation.Hide(ln);
                Events.Add("info", "plugin", Who(s) + ": hid a chat line" + (ln.Who != null ? " from " + ln.Who : ""));
            }
            f("ok", "1"); f("msg", "Hidden from the logs and Discord.");
        }

        static void Note(Session s, string num, string name, string text, Action<string, string> f)
        {
            var p = FindListed(num, name);
            if (p == null) { f("ok", "0"); f("error", name + " isn't on the server any more."); return; }
            if (ServerLog.GetRecord(p.Guid) == null) { f("ok", "0"); f("error", "No record for " + p.Name + " yet."); return; }
            text = (text ?? "").Trim();
            ServerLog.SetNote(p.Guid, text);
            lock (noteLog) { noteLog.Add(new NoteEv { T = U.Now(), Guid = p.Guid, Text = text.Length == 0 ? "Note cleared" : text, By = By(s) }); if (noteLog.Count > 200) noteLog.RemoveAt(0); }
            Events.Add("info", "plugin", Who(s) + ": " + (text.Length == 0 ? "cleared the note on " + p.Name : "note on " + p.Name + ": \"" + text + "\""));
            f("ok", "1"); f("msg", text.Length == 0 ? "Note cleared." : "Note saved.");
        }

        static void ClearWarn(Session s, string num, string name, Action<string, string> f)
        {
            var p = FindListed(num, name);
            if (p == null) { f("ok", "0"); f("error", name + " isn't on the server any more."); return; }
            if (ServerLog.GetRecord(p.Guid) == null) { f("ok", "0"); f("error", "No record for " + p.Name + " yet."); return; }
            string by = By(s);
            Events.Add("info", "plugin", Who(s) + ": Clearing " + p.Name + "'s warnings");
            var pp = p;
            ThreadPool.QueueUserWorkItem(delegate
            {
                try { string r = Punish.ClearWarnings(pp.Guid, "Cleared in game", by); if (r != "ok") Events.Add("warn", "plugin", "Clearing " + pp.Name + "'s warnings from the game failed: " + r); }
                catch (Exception e) { Log.Error("plugin", "in-game clearwarn failed: " + e.Message); }
            });
            f("ok", "1"); f("msg", "Clearing " + p.Name + "'s warnings…");
        }

        static void ServerAct(Session s, string action, Action<string, string> f)
        {
            if (action != "restart") { f("ok", "0"); f("error", "Unknown server action."); return; }
            Events.Add("info", "plugin", Who(s) + ": Restarting the server");
            string who = "in-game staff " + s.Name;
            ThreadPool.QueueUserWorkItem(delegate
            {
                try { string r = Server.Restart(who); if (r != "ok") Events.Add("warn", "plugin", "Restart from the game failed: " + r); }
                catch (Exception e) { Log.Error("plugin", "in-game restart failed: " + e.Message); }
            });
            f("ok", "1"); f("msg", "Restarting the server…");
        }

        static void Say(Session s, string text, Action<string, string> f)
        {
            if (string.IsNullOrWhiteSpace(text)) { f("ok", "0"); f("error", "Type a message first."); return; }
            if (text.StartsWith("/") || text.StartsWith("!")) { f("ok", "0"); f("error", "Server commands can't be sent from the game."); return; }
            string r = Server.SendCommand(text, "plugin");
            Events.Add("info", "plugin", Who(s) + ": server message \"" + text + "\"" + (r == "ok" ? "" : " - failed: " + r));
            if (r != "ok") { f("ok", "0"); f("error", r); return; }
            f("ok", "1"); f("msg", "Sent to the server chat.");
        }

        static readonly string[] Actions = { "warn", "kick", "ban1h", "ban1d", "ban7d", "banperm", "bantemp" };   // muting isn't done from the game (1.4.0): the manager and Discord do it

        static void Act(Session s, string action, string num, string name, string reason, string secsText, Action<string, string> f)
        {
            if (action == "mute" || action == "unmute") { f("ok", "0"); f("error", "Muting is done from the MXB Server Manager or Discord, not the game."); return; }
            if (!Actions.Contains(action)) { f("ok", "0"); f("error", "Unknown action."); return; }
            long secs = action == "ban1h" ? 3600 : action == "ban1d" ? 86400 : action == "ban7d" ? 7 * 86400 : 0;
            if (action == "bantemp")
            {   // any length from 10 minutes to 30 days
                if (!long.TryParse(secsText, out secs)) { f("ok", "0"); f("error", "Pick how long the ban lasts."); return; }
                secs = Math.Max(600, Math.Min(30 * 86400L, secs));
            }
            if (action == "mute")
            {   // 60 s to 24 h, or 0 = until they leave
                if (!long.TryParse(secsText, out secs)) { f("ok", "0"); f("error", "Pick how long the mute lasts."); return; }
                if (secs != 0) secs = Math.Max(60, Math.Min(86400, secs));
            }
            string perm = action == "warn" ? "warn" : action == "kick" ? "kick" : action == "banperm" ? "ban_perm" : action == "mute" || action == "unmute" ? "mute"
                        : secs <= 3600 ? "ban_short" : "ban_long";
            if (!Staff.Has(s.R, perm)) { Deny(f); return; }
            var p = FindListed(num, name);
            if (p == null) { f("ok", "0"); f("error", name + " isn't on the server any more."); return; }
            if (p.Guid == s.Guid && !Staff.Has(s.R, "self_punish")) { f("ok", "0"); f("error", "You can't do that to yourself. Your role needs the \"act on themselves\" permission."); return; }
            var im = Staff.Immunity(s.R, RoleOfRider(p.Guid), p.Name);
            if (im != null) { f("ok", "0"); f("error", im); return; }
            if (string.IsNullOrWhiteSpace(reason)) reason = "No reason given";
            string by = By(s);
            if (action == "mute" || action == "unmute")
            {
                string r = action == "mute" ? Moderation.Mute(p.Guid, p.Name, secs, reason, "plugin", by) : Moderation.Unmute(p.Guid, "plugin", by);
                Events.Add("info", "plugin", Who(s) + ": " + (action == "mute" ? "Muting " + p.Name + (secs > 0 ? " for " + Punish.FormatSeconds(secs) : " until they leave") + " - " + reason : "Unmuting " + p.Name) + (r == "ok" ? "" : " - failed: " + r));
                if (r != "ok") { f("ok", "0"); f("error", r); return; }
                f("ok", "1"); f("msg", action == "mute" ? "Muted " + p.Name + "." : "Unmuted " + p.Name + ".");
                return;
            }
            string what;
            switch (action)
            {
                case "warn": what = "Warning " + p.Name; break;
                case "kick": what = "Kicking " + p.Name; break;
                case "ban1h": case "ban1d": case "ban7d": what = "Banning " + p.Name + " for " + (secs == 3600 ? "1 hour" : secs == 86400 ? "1 day" : "7 days"); break;
                case "bantemp": what = "Banning " + p.Name + " for " + Punish.FormatSeconds(secs); break;
                default: what = "Banning " + p.Name + " permanently"; break;   // banperm
            }
            Events.Add("info", "plugin", Who(s) + ": " + what + " - " + reason);
            var pp = p; string act = action, rsn = reason;
            ThreadPool.QueueUserWorkItem(delegate
            {
                try
                {
                    string r = act == "warn" ? Punish.Warn(pp.Guid, pp.Name, rsn, "plugin", by)
                             : act == "kick" ? Punish.Kick(pp.Guid, pp.Name, rsn, true, "plugin", by)
                             : Punish.Ban(pp.Guid, pp.Name, act == "banperm" ? "ban-perm" : "ban-temp", secs, rsn, true, "plugin", by);
                    if (!r.StartsWith("ok")) Events.Add("warn", "plugin", what + " from the game failed: " + r);
                }
                catch (Exception e) { Log.Error("plugin", "in-game action failed: " + e.Message); }
            });
            f("ok", "1"); f("msg", what + "…");
        }

        // ---------- join / leave log and player history
        static void Joins(Action<string, string> f)
        {
            var list = Moderation.Joins();
            f("ok", "1");
            int size = 40;
            for (int i = list.Count - 1; i >= 0; i--)
            {
                var j = list[i];
                if (!Row(f, ref size, "j", Local(j.T, "MM/dd HH:mm") + "|" + j.Kind + "|" + Cell(j.Name, 40) + "|" + (j.Num < 0 ? "" : j.Num.ToString()))) break;
            }
        }

        static void History(string num, string name, string target, Action<string, string> f)
        {
            string g = target;
            if (string.IsNullOrEmpty(g)) { var on = FindListed(num, name); if (on == null) { f("ok", "0"); f("error", name + " isn't on the server any more."); return; } g = on.Guid; }
            var r = ServerLog.GetRecord(g);
            if (r == null) { f("ok", "0"); f("error", "No record for that rider yet."); return; }
            var ev = new List<Tuple<long, string, string, string>>();   // time, kind, text, by
            string nm; long first, secs;
            lock (ServerLog.Sync)
            {
                nm = r.Names.LastOrDefault() ?? g; first = r.FirstSeen; secs = r.TotalSeconds;
                foreach (var s in r.Sessions)
                {
                    ev.Add(Tuple.Create(s.Join, "join", "#" + s.Num + " as " + s.Name + (s.Spectator ? " (spectating)" : ""), ""));
                    if (s.Leave > 0) ev.Add(Tuple.Create(s.Leave, "leave", s.Reason ?? "", ""));
                }
                foreach (var x in r.Sanctions)
                {
                    string a = x.Action ?? "", kind = a == "warn" || a == "unwarn" ? "warn" : a == "kick" || a == "game-kick" ? "kick" : a.StartsWith("ban-") || a == "game-ban" || a == "cheat" ? "ban"
                             : a == "unban" ? "unban" : a == "mute" || a == "unmute" ? "mute" : a;
                    string text = (a == "unwarn" ? "Warnings cleared: " : a == "unmute" ? "Unmuted: " : a.StartsWith("ban-") ? a.Substring(4) + " ban: " : "") + (x.Reason ?? "");
                    ev.Add(Tuple.Create(x.T, kind, text, string.IsNullOrEmpty(x.By) ? x.Source ?? "" : x.By));
                }
                foreach (var n in r.NameHistory.OrderBy(x => x.First).Skip(1)) ev.Add(Tuple.Create(n.First, "name", "Now called " + n.Name, ""));
            }
            var on2 = ServerLog.OnlineList().FirstOrDefault(x => x.Guid == g);
            if (on2 != null) secs += Math.Max(0, (U.Now() - on2.Joined) / 1000);
            lock (noteLog) foreach (var n in noteLog.Where(x => x.Guid == g)) ev.Add(Tuple.Create(n.T, "note", n.Text, n.By));
            lock (reports) foreach (var rp in reports.Where(x => x.Guid == g)) ev.Add(Tuple.Create(rp.T, "report", "Reported by " + rp.From + ": " + rp.Reason, rp.From));
            f("ok", "1"); f("name", nm); f("guid", g);
            f("first", first > 0 ? Local(first, "MMM d, yyyy") : "-");
            f("playtime", (secs / 3600.0).ToString("0.0", System.Globalization.CultureInfo.InvariantCulture));
            int size = 140;
            foreach (var e in ev.OrderByDescending(x => x.Item1).Take(30))
                if (!Row(f, ref size, "h", Local(e.Item1, "MM/dd HH:mm") + "|" + e.Item2 + "|" + Cell(e.Item3, 90) + "|" + Cell(e.Item4, 40))) break;
        }

        // ---------- in-game settings (owner and roles with the settings permission)
        class Def { public string Key, Type, Group, Label, Options, Perm; public int Min, Max; }
        static Def D(string key, string type, string group, string label, string options = "", int min = 0, int max = 0, string perm = null)
        { return new Def { Key = key, Type = type, Group = group, Label = label, Options = options, Min = min, Max = max, Perm = perm }; }
        static readonly Def[] Defs = {
            D("JoinName", "text", "Server", "Server name"),
            D("Plugin.ForceMessage", "text", "Server", "Join pop-up message"),
            D("JoinNote", "longtext", "Server", "Join notes for players"),
            D("WarnLimit", "int", "Moderation", "Warnings before the punishment (0 = off)", "", 0, 20),
            D("WarnAction", "choice", "Moderation", "At the warning limit", "kick,ban-session,ban-temp,ban-perm"),
            D("WarnBanMinutes", "int", "Moderation", "Ban length at the limit (minutes)", "", 1, 525600),
            D("WarnExpireHours", "int", "Moderation", "Warnings expire after (hours, 0 = never)", "", 0, 8760),
            D("WarnAnnounce", "bool", "Moderation", "Show warnings in chat"),
            D("AlwaysAnnounceBans", "bool", "Moderation", "Always show bans in chat"),
            D("Plugin.AdminReasons", "longtext", "Moderation", "Quick reasons (up to 12)"),
            D("Plugin.BlockedWords", "longtext", "Moderation", "Blocked words"),
            D("Plugin.BlockedWordsAction", "choice", "Moderation", "When a blocked word is used", "warn,kick,mute10,log"),
            D("Plugin.ReportsToDiscord", "bool", "Moderation", "Send in-game reports to Discord"),
            D("Plugin.StaffLogin", "choice", "Moderation", "Staff login", "password,discord,both", 0, 0, "roles"),
            D("Plugin.ForceNotices", "choice", "Player settings", "Kick and ban notices", "player,on,off"),
            D("Plugin.ForcePlayitFromList", "choice", "Player settings", "Join through playit from the server list", "player,on,off"),
            D("Plugin.ForceJoinHint", "choice", "Player settings", "Menu hint when joining", "player,on,off"),
            D("Plugin.MenuForEveryone", "bool", "Player settings", "Everyone can open the menu"),
            D("Plugin.KickBanNotices", "bool", "Player settings", "Full-screen kick and ban notices"),
            D("Plugin.KickNoticeSeconds", "int", "Player settings", "Kick notice (seconds)", "", 0, 60),
            D("Plugin.BanNoticeSeconds", "int", "Player settings", "Ban notice (seconds)", "", 0, 60),
            D("ChatMessagesOn", "bool", "Chat", "Send timed chat messages"),
            D("ChatMessages", "longtext", "Chat", "Timed chat messages"),
            D("ChatMessageMinutes", "int", "Chat", "Timed messages every (minutes)", "", 1, 1440),
            D("ChatMessagesRandom", "bool", "Chat", "Timed messages in random order"),
            D("ChatMessagesNeedPlayers", "bool", "Chat", "Timed messages only while someone is on"),
            D("WarnMessage", "text", "Chat", "Warning chat message"),
            D("Plugin.PrivateMessages", "bool", "Chat", "Private messages between riders"),
        };
        static bool IsForce(Def d) { return d.Options == "player,on,off"; }

        static FieldInfo Locate(Config c, string path, out object owner)
        {
            object o = c; owner = null;
            var parts = path.Split('.');
            for (int i = 0; i < parts.Length - 1; i++)
            {
                var fi0 = o.GetType().GetField(parts[i]); if (fi0 == null) return null;
                o = fi0.GetValue(o); if (o == null) return null;
            }
            owner = o;
            return o.GetType().GetField(parts[parts.Length - 1]);
        }

        static string Esc(string s) { return (s ?? "").Replace("\r", "").Replace("\\", "\\\\").Replace("\n", "\\n").Replace("|", "\\p"); }
        static string Unesc(string s)
        {
            var sb = new StringBuilder(); s = s ?? "";
            for (int i = 0; i < s.Length; i++)
            {
                if (s[i] == '\\' && i + 1 < s.Length) { char n = s[++i]; sb.Append(n == 'n' ? '\n' : n == 'p' ? '|' : n); }
                else sb.Append(s[i]);
            }
            return sb.ToString();
        }

        static string ValueOf(Config c, Def d)
        {
            object owner; var fi = Locate(c, d.Key, out owner);
            if (fi == null) return "";
            object v = fi.GetValue(owner);
            if (d.Type == "bool") return v is bool && (bool)v ? "1" : "0";
            if (v is List<string>) return string.Join("\n", (List<string>)v);
            string s = Convert.ToString(v, System.Globalization.CultureInfo.InvariantCulture) ?? "";
            if (IsForce(d) && s.Trim() == "") s = "player";
            if (d.Key == "Plugin.StaffLogin") s = Staff.NormMode(s);
            if (d.Key == "Plugin.BlockedWordsAction") s = Staff.NormWordAction(s);
            return s;
        }

        static void Settings(Session s, string pageText, Action<string, string> f)
        {
            var c = Program.Cfg;
            var rows = new List<KeyValuePair<string, string>>();   // the rows in order: s= and x= markers
            foreach (var d in Defs)
            {
                string val = ValueOf(c, d), head = d.Key + "|" + d.Type + "|" + Cell(d.Group, 30) + "|" + Cell(d.Label, 60) + "|", tail = "|" + d.Options;
                bool cut = false;
                int room = 900 - Encoding.UTF8.GetByteCount(head + tail);
                string ev = Esc(val);
                if (Encoding.UTF8.GetByteCount(ev) > room)
                {
                    cut = true;
                    if (d.Type == "longtext")
                    {   // whole lines only
                        var lines = val.Split('\n').ToList();
                        while (lines.Count > 0 && Encoding.UTF8.GetByteCount(Esc(string.Join("\n", lines))) > room) lines.RemoveAt(lines.Count - 1);
                        ev = Esc(string.Join("\n", lines));
                    }
                    else { while (ev.Length > 0 && Encoding.UTF8.GetByteCount(ev) > room) ev = ev.Substring(0, ev.Length - 1); if (ev.EndsWith("\\")) ev = ev.Substring(0, ev.Length - 1); }
                }
                rows.Add(new KeyValuePair<string, string>("s", head + ev + tail));
                if (cut) rows.Add(new KeyValuePair<string, string>("x", d.Key));
            }
            // pack into pages of one packet each (an x= marker stays with its row)
            var pages = new List<List<KeyValuePair<string, string>>> { new List<KeyValuePair<string, string>>() };
            int size = 0;
            foreach (var kv in rows)
            {
                int n = Encoding.UTF8.GetByteCount(kv.Key) + Encoding.UTF8.GetByteCount(One(kv.Value, Cap(kv.Key))) + 2;
                if (size + n > 1260 && pages[pages.Count - 1].Count > 0 && kv.Key != "x") { pages.Add(new List<KeyValuePair<string, string>>()); size = 0; }
                pages[pages.Count - 1].Add(kv); size += n;
            }
            int page; if (!int.TryParse(pageText, out page) || page < 1) page = 1;
            if (page > pages.Count) page = pages.Count;
            f("ok", "1"); f("page", page.ToString()); f("pages", pages.Count.ToString());
            foreach (var kv in pages[page - 1]) f(kv.Key, kv.Value);
        }

        static void SetSetting(Session s, string key, string raw, Action<string, string> f)
        {
            var d = Defs.FirstOrDefault(x => x.Key == key);
            if (d == null) { f("ok", "0"); f("error", "Unknown setting."); return; }
            if (d.Perm != null && !Staff.Has(s.R, d.Perm)) { Deny(f); return; }
            string value = Unesc(raw ?? "");
            var copy = U.Json().Deserialize<Config>(U.ToJson(Program.Cfg));
            if (copy.Plugin == null) copy.Plugin = new PluginConfig();
            object owner; var fi = Locate(copy, d.Key, out owner);
            if (fi == null) { f("ok", "0"); f("error", "Unknown setting."); return; }
            object set;
            switch (d.Type)
            {
                case "bool":
                    {
                        string v = value.Trim().ToLowerInvariant();
                        if (v == "1" || v == "true" || v == "on") set = true;
                        else if (v == "0" || v == "false" || v == "off") set = false;
                        else { f("ok", "0"); f("error", d.Label + ": use 1 or 0."); return; }
                        break;
                    }
                case "int":
                    {
                        int n;
                        if (!int.TryParse(value.Trim(), out n) || n < d.Min || n > d.Max) { f("ok", "0"); f("error", d.Label + ": pick a number from " + d.Min + " to " + d.Max + "."); return; }
                        set = n; break;
                    }
                case "choice":
                    {
                        string v = value.Trim().ToLowerInvariant();
                        if (!d.Options.Split(',').Contains(v)) { f("ok", "0"); f("error", d.Label + ": pick one of " + d.Options.Replace(",", ", ") + "."); return; }
                        set = IsForce(d) && v == "player" ? "" : v; break;
                    }
                case "longtext":
                    {
                        var lines = value.Replace("\r", "").Split('\n').Select(x => x.Trim()).Where(x => x.Length > 0).ToList();
                        int maxItems = d.Key == "Plugin.AdminReasons" ? 12 : d.Key == "Plugin.BlockedWords" ? 300 : 50;
                        int maxLen = d.Key == "Plugin.AdminReasons" ? 60 : d.Key == "Plugin.BlockedWords" ? 40 : 300;
                        if (lines.Count > maxItems) { f("ok", "0"); f("error", d.Label + ": up to " + maxItems + " lines."); return; }
                        if (lines.Any(x => x.Length > maxLen)) { f("ok", "0"); f("error", d.Label + ": keep each line under " + maxLen + " characters."); return; }
                        if (fi.FieldType == typeof(string)) set = string.Join("\n", lines); else set = lines;
                        break;
                    }
                default:
                    {
                        string v = value.Replace("\r", " ").Replace("\n", " ").Trim();
                        if (v.Length > 200) { f("ok", "0"); f("error", d.Label + ": keep it under 200 characters."); return; }
                        if (d.Key == "JoinName" && v.Length == 0) { f("ok", "0"); f("error", "The server name can't be empty."); return; }
                        set = v; break;
                    }
            }
            fi.SetValue(owner, set);
            // the same path the manager's Settings page saves through, so it takes effect the same way
            object res = Api.SaveConfig(U.ToJson(copy));
            var okp = res.GetType().GetProperty("ok"); var errp = res.GetType().GetProperty("error");
            bool ok = okp != null && okp.GetValue(res, null) is bool && (bool)okp.GetValue(res, null);
            if (!ok) { f("ok", "0"); f("error", errp != null ? Convert.ToString(errp.GetValue(res, null)) : "Couldn't save."); return; }
            Events.Add("info", "plugin", s.Name + " (in game) changed " + d.Label);
            f("ok", "1"); f("msg", "Saved: " + d.Label + ".");
        }
    }
}
