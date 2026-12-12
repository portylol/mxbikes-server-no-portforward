// Staff roles for the in-game plugin (Settings → Staff Roles), plus the chat moderation the manager does itself:
// the join/leave log, mutes, the blocked-word filter and hidden chat lines.
using System;
using System.Collections.Generic;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;

namespace MxbManager
{
    public class StaffRole
    {
        public string Id = "";              // short slug, never changes ("owner", "admin", "mod", ...)
        public string Name = "";
        public string Tag = "";             // shown in game next to the rider's name, e.g. "ADMIN"
        public string Color = "#3b82f6";
        public int Rank;                    // higher = more senior; the owner is always on top
        public string PasswordHash = "";    // PBKDF2-SHA256, 100000 iterations, 16-byte salt; never sent to the page
        public string PasswordSalt = "";
        public string PasswordNew;          // write-only from the page: a new password to set
        public bool PasswordClear;          // write-only from the page: remove the password
        public bool PasswordSet;            // read-only for the page
        public string DiscordRoleId = "";   // riders linked to a Discord member with this role get it without a password
        public List<string> Perms = new List<string>();
        public List<string> ImmuneFrom = new List<string>();   // role ids that can't warn, kick or ban riders who have this role
    }

    public static class Staff
    {
        public const string OwnerId = "owner";
        public const int OwnerRank = 1000;

        /// <summary>Permission keys and what they mean (the page shows the same labels).</summary>
        public static readonly string[][] PermList = {
            new[] { "warn", "Warn riders" },
            new[] { "kick", "Kick riders" },
            new[] { "ban_short", "Ban for up to 1 hour" },
            new[] { "ban_long", "Ban for longer than 1 hour (1 day, 7 days, any length)" },
            new[] { "ban_perm", "Ban permanently" },
            new[] { "unban", "Unban riders" },
            new[] { "clear_warn", "Clear a rider's warnings" },
            new[] { "note", "Write staff notes on riders" },
            new[] { "say", "Send server messages to the chat" },
            new[] { "view_reports", "See player reports" },
            new[] { "view_bans", "See the ban list" },
            new[] { "view_log", "See the moderation log" },
            new[] { "view_chat", "See the chat log" },
            new[] { "view_history", "See a rider's history" },
            new[] { "view_joins", "See who joined and left" },
            new[] { "restart", "Restart the server" },
            new[] { "settings", "Change server settings from the game" },
            new[] { "roles", "Change the staff login mode" },
            new[] { "self_punish", "Warn, kick or ban themselves (off: staff can only act on other riders)" },
        };
        public static readonly string[] AllPerms = PermList.Select(x => x[0]).ToArray();
        static readonly string[] ModDefault = { "warn", "kick", "ban_short", "note", "say", "view_reports", "view_bans", "view_log", "view_chat", "view_history", "view_joins" };

        static PluginConfig P { get { var c = Program.Cfg; if (c.Plugin == null) c.Plugin = new PluginConfig(); return c.Plugin; } }

        /// <summary>Makes the roles list valid: the owner role exists and has every permission; the old admin and
        /// moderator passwords become the "admin" and "mod" roles the first time.</summary>
        public static void Ensure(PluginConfig p)
        {
            if (p == null) return;
            if (p.Roles == null) p.Roles = new List<StaffRole>();
            p.Roles.RemoveAll(r => r == null);
            if (!p.RolesMigrated)
            {
                p.RolesMigrated = true;
                if (!p.Roles.Any(r => r.Id == "admin"))
                    p.Roles.Add(new StaffRole { Id = "admin", Name = "Admin", Tag = "ADMIN", Color = "#e74c3c", Rank = 100, PasswordHash = p.AdminPasswordHash ?? "", PasswordSalt = p.AdminPasswordSalt ?? "", Perms = AllPerms.Where(x => x != "roles").ToList() });
                if (!p.Roles.Any(r => r.Id == "mod"))
                    p.Roles.Add(new StaffRole { Id = "mod", Name = "Moderator", Tag = "MOD", Color = "#3498db", Rank = 50, PasswordHash = p.ModPasswordHash ?? "", PasswordSalt = p.ModPasswordSalt ?? "", Perms = ModDefault.ToList() });
            }
            var owner = p.Roles.FirstOrDefault(r => r.Id == OwnerId);
            if (owner == null) { owner = new StaffRole { Id = OwnerId, Name = "Owner", Tag = "OWNER", Color = "#f1c40f" }; p.Roles.Insert(0, owner); }
            foreach (var r in p.Roles)
            {
                r.Id = (r.Id ?? "").Trim().ToLowerInvariant();
                r.Name = One(r.Name, 30); if (r.Name.Length == 0) r.Name = r.Id;
                r.Tag = One(r.Tag, 12).ToUpperInvariant();
                r.Color = CleanColor(r.Color);
                r.PasswordHash = r.PasswordHash ?? ""; r.PasswordSalt = r.PasswordSalt ?? "";
                r.DiscordRoleId = (r.DiscordRoleId ?? "").Trim();
                r.Perms = (r.Perms ?? new List<string>()).Where(x => AllPerms.Contains(x)).Distinct().ToList();
                r.PasswordNew = null; r.PasswordClear = false; r.PasswordSet = false;
                if (r.Id != OwnerId) r.Rank = Math.Max(0, Math.Min(OwnerRank - 1, r.Rank));
            }
            owner.Rank = OwnerRank; owner.Perms = AllPerms.ToList();
            if (owner.Name.Length == 0) owner.Name = "Owner";
            p.StaffLogin = NormMode(p.StaffLogin);
            p.BlockedWords = CleanWords(p.BlockedWords);
            p.BlockedWordsAction = NormWordAction(p.BlockedWordsAction);
        }

        public static string NormMode(string m) { m = (m ?? "").Trim().ToLowerInvariant(); return m == "password" || m == "discord" ? m : "both"; }
        public static string NormWordAction(string a) { a = (a ?? "").Trim().ToLowerInvariant(); return a == "kick" || a == "mute10" || a == "log" ? a : "warn"; }
        public static List<string> CleanWords(List<string> w)
        {
            return (w ?? new List<string>()).Select(x => (x ?? "").Trim()).Where(x => x.Length > 0 && x.Length <= 40).Distinct(StringComparer.OrdinalIgnoreCase).Take(300).ToList();
        }

        static string One(string s, int max) { s = (s ?? "").Replace("\r", " ").Replace("\n", " ").Trim(); return s.Length > max ? s.Substring(0, max) : s; }
        public static string CleanColor(string c) { c = (c ?? "").Trim(); return Regex.IsMatch(c, "^#[0-9a-fA-F]{6}$") ? c.ToLowerInvariant() : "#3b82f6"; }

        public static string Mode() { return NormMode(P.StaffLogin); }
        public static List<StaffRole> Roles() { var p = P; if (p.Roles == null || !p.Roles.Any(r => r.Id == OwnerId)) Ensure(p); return p.Roles.ToList(); }
        public static StaffRole Role(string id) { return id == null ? null : Roles().FirstOrDefault(r => r.Id == id); }
        public static int RankOf(StaffRole r) { return r == null ? -1 : r.Id == OwnerId ? int.MaxValue : r.Rank; }
        public static List<string> PermsOf(StaffRole r) { return r == null ? new List<string>() : r.Id == OwnerId ? AllPerms.ToList() : (r.Perms ?? new List<string>()).Where(x => AllPerms.Contains(x)).ToList(); }
        public static bool Has(StaffRole r, string perm) { return r != null && (r.Id == OwnerId || (r.Perms != null && r.Perms.Contains(perm))); }
        /// <summary>Null when actor may punish a rider with the target role; otherwise why not. The owner role is immune from
        /// every other role; other roles are immune from the roles ticked in their ImmuneFrom list.</summary>
        public static string Immunity(StaffRole actor, StaffRole target, string targetName)
        {
            if (target == null || actor == null || actor.Id == OwnerId) return null;
            if (target.Id == OwnerId || (target.ImmuneFrom != null && target.ImmuneFrom.Contains(actor.Id)))
                return (targetName ?? "That rider") + " is " + target.Name + ", and " + target.Name + " can't be punished by " + actor.Name + ".";
            return null;
        }
        public static bool HasPassword(StaffRole r) { return r != null && !string.IsNullOrEmpty(r.PasswordHash) && !string.IsNullOrEmpty(r.PasswordSalt); }
        /// <summary>Any way to log in as staff from the game.</summary>
        public static bool AnyLogin()
        {
            string m = Mode();
            return Roles().Any(r => (m != "discord" && HasPassword(r)) || (m != "password" && Links.Valid(r.DiscordRoleId)));
        }

        public static string Hash(string pw, byte[] salt)
        {
            using (var k = new Rfc2898DeriveBytes(pw, salt, 100000, HashAlgorithmName.SHA256)) return Convert.ToBase64String(k.GetBytes(32));
        }

        public static string Slug(string name, IEnumerable<string> taken)
        {
            string s = Regex.Replace((name ?? "").ToLowerInvariant(), "[^a-z0-9]+", "-").Trim('-');
            if (s.Length > 16) s = s.Substring(0, 16).Trim('-');
            if (s.Length == 0) s = "role";
            var t = new HashSet<string>(taken);
            string id = s; for (int i = 2; t.Contains(id); i++) id = s + "-" + i;
            return id;
        }

        /// <summary>Settings were saved from the page (or the game): keep the stored hashes, set or clear passwords.
        /// Returns an error message, or null.</summary>
        public static string Apply(PluginConfig n, PluginConfig old)
        {
            var oldRoles = old != null && old.Roles != null ? old.Roles : new List<StaffRole>();
            if (n.Roles == null) n.Roles = oldRoles.Select(Copy).ToList();
            n.Roles.RemoveAll(r => r == null);
            if (!n.Roles.Any(r => r.Id == OwnerId)) { var o = oldRoles.FirstOrDefault(r => r.Id == OwnerId); if (o != null) n.Roles.Insert(0, Copy(o)); }
            // legacy 1.3.0 password fields: the page never sees them, keep what was stored
            if (old != null) { n.AdminPasswordHash = old.AdminPasswordHash; n.AdminPasswordSalt = old.AdminPasswordSalt; n.ModPasswordHash = old.ModPasswordHash; n.ModPasswordSalt = old.ModPasswordSalt; n.RolesMigrated = n.RolesMigrated || old.RolesMigrated; }
            n.AdminPasswordNew = null; n.ModPasswordNew = null; n.AdminPasswordClear = false; n.ModPasswordClear = false;
            var ids = new HashSet<string>();
            foreach (var r in n.Roles)
            {
                r.Name = One(r.Name, 30);
                if (r.Name.Length == 0) return "Every staff role needs a name.";
                r.Id = (r.Id ?? "").Trim().ToLowerInvariant();
                if (r.Id.Length == 0) r.Id = Slug(r.Name, n.Roles.Select(x => x.Id ?? "").Concat(ids));
                if (!Regex.IsMatch(r.Id, "^[a-z0-9_-]{1,20}$")) return "Role \"" + r.Name + "\" has an invalid ID.";
                if (!ids.Add(r.Id)) return "Two staff roles have the same ID (" + r.Id + ").";
                if ((r.Tag ?? "").Trim().Length > 12) return "Role \"" + r.Name + "\": keep the tag to 12 characters.";
                r.DiscordRoleId = (r.DiscordRoleId ?? "").Trim();
                if (r.DiscordRoleId.Length > 0 && !Links.Valid(r.DiscordRoleId)) return "Role \"" + r.Name + "\": \"" + r.DiscordRoleId + "\" isn't a Discord role ID.";
                if (r.Id != OwnerId && (r.Rank < 0 || r.Rank >= OwnerRank)) return "Role \"" + r.Name + "\": rank must be 0 to " + (OwnerRank - 1) + ".";
                string pw = r.PasswordNew; bool clear = r.PasswordClear;
                if (!string.IsNullOrEmpty(pw) && pw.Length < 6) return "The password for \"" + r.Name + "\" needs at least 6 characters.";
                var o = oldRoles.FirstOrDefault(x => x.Id == r.Id);
                if (clear) { r.PasswordHash = ""; r.PasswordSalt = ""; if (o != null && HasPassword(o)) Events.Add("info", "plugin", "In-game password removed for the " + r.Name + " role"); }
                else if (!string.IsNullOrEmpty(pw))
                {
                    var salt = new byte[16]; using (var rng = RandomNumberGenerator.Create()) rng.GetBytes(salt);
                    r.PasswordSalt = Convert.ToBase64String(salt); r.PasswordHash = Hash(pw, salt);
                    Events.Add("info", "plugin", "In-game password " + (o != null && HasPassword(o) ? "changed" : "set") + " for the " + r.Name + " role");
                }
                else { r.PasswordHash = o != null ? o.PasswordHash : ""; r.PasswordSalt = o != null ? o.PasswordSalt : ""; }
            }
            foreach (var r in n.Roles) r.ImmuneFrom = (r.ImmuneFrom ?? new List<string>()).Select(x => (x ?? "").Trim().ToLowerInvariant()).Where(x => x != r.Id && ids.Contains(x)).Distinct().ToList();
            foreach (var o in oldRoles.Where(o => o.Id != OwnerId && !n.Roles.Any(r => r.Id == o.Id))) Events.Add("info", "plugin", "Staff role " + o.Name + " deleted");
            Ensure(n);
            return null;
        }

        static StaffRole Copy(StaffRole r)
        {
            return new StaffRole { Id = r.Id, Name = r.Name, Tag = r.Tag, Color = r.Color, Rank = r.Rank, PasswordHash = r.PasswordHash, PasswordSalt = r.PasswordSalt, DiscordRoleId = r.DiscordRoleId, Perms = (r.Perms ?? new List<string>()).ToList(), ImmuneFrom = (r.ImmuneFrom ?? new List<string>()).ToList() };
        }

        /// <summary>The config copy for the page: no hashes or salts, only whether a password is set.</summary>
        public static void Scrub(PluginConfig p)
        {
            if (p == null || p.Roles == null) return;
            foreach (var r in p.Roles) { r.PasswordSet = HasPassword(r); r.PasswordHash = ""; r.PasswordSalt = ""; r.PasswordNew = ""; r.PasswordClear = false; }
        }
    }

    // ------------------------------------------------------------------ chat moderation done by the manager
    public class JoinEv { public long T; public string Kind; public string Name; public int Num; public string Guid; }
    public class MuteInfo { public string Guid, Name, By, Reason; public long T, Until; public int Strikes; }   // Until 0 = until they leave

    public static class Moderation
    {
        static readonly List<JoinEv> joins = new List<JoinEv>();
        static readonly Dictionary<string, MuteInfo> mutes = new Dictionary<string, MuteInfo>();
        static readonly List<long> hidden = new List<long>();

        // ---- join / leave log (the last 200; logs\players-DATE.log has them all)
        public static void OnJoin(OnlinePlayer p) { Add("join", p); }
        public static void OnLeave(OnlinePlayer p, string reason)
        {
            Add("leave", p);
            lock (mutes) { MuteInfo m; if (p.Guid != null && mutes.TryGetValue(p.Guid, out m) && m.Until == 0) mutes.Remove(p.Guid); }
        }
        static void Add(string kind, OnlinePlayer p)
        {
            if (p == null) return;
            lock (joins) { joins.Add(new JoinEv { T = U.Now(), Kind = kind, Name = p.Name, Num = p.Num, Guid = p.Guid }); if (joins.Count > 200) joins.RemoveRange(0, joins.Count - 200); }
        }
        public static List<JoinEv> Joins() { lock (joins) return joins.ToList(); }

        // ---- mutes. MX Bikes' dedicated server has no per-rider mute command (its console only knows kick, eject,
        // whitelist/blacklist update, restart, ...; server.ini can only switch chat off for everyone), so the
        // manager enforces mutes itself: see OnChat.
        public static MuteInfo MuteOf(string guid)
        {
            if (string.IsNullOrEmpty(guid)) return null;
            lock (mutes)
            {
                MuteInfo m; if (!mutes.TryGetValue(guid, out m)) return null;
                if (m.Until > 0 && m.Until <= U.Now()) { mutes.Remove(guid); return null; }
                return m;
            }
        }
        public static bool IsMuted(string guid) { return MuteOf(guid) != null; }

        public static string UntilText(MuteInfo m)
        {
            if (m == null) return "";
            if (m.Until == 0) return "until they leave";
            return new DateTime(1970, 1, 1, 0, 0, 0, DateTimeKind.Utc).AddMilliseconds(m.Until).ToLocalTime().ToString("HH:mm", System.Globalization.CultureInfo.InvariantCulture);
        }

        /// <summary>secs 0 = until they leave the server.</summary>
        public static string Mute(string guid, string name, long secs, string reason, string source, string by)
        {
            if (string.IsNullOrEmpty(guid)) return "No GUID for that player.";
            var m = new MuteInfo { Guid = guid, Name = name, By = by, Reason = string.IsNullOrWhiteSpace(reason) ? "No reason given" : reason, T = U.Now(), Until = secs > 0 ? U.Now() + secs * 1000 : 0 };
            lock (mutes) mutes[guid] = m;
            ServerLog.RecordSanction(guid, name, "mute", m.Reason + (secs > 0 ? " (" + Punish.FormatSeconds(secs) + ")" : " (until they leave)"), source, secs, by);
            string until = secs > 0 ? "until " + UntilText(m) + " (" + Punish.FormatSeconds(secs) + ")" : "until you leave the server";
            PluginTalk.MuteNotice(guid, "You are muted " + until + ". Your chat messages are hidden from the logs and Discord, and chatting while muted gets you warned, then kicked.", by, m.Reason, secs > 0 ? UntilText(m) : "until you leave");
            return "ok";
        }

        public static string Unmute(string guid, string source, string by)
        {
            MuteInfo m; lock (mutes) { if (!mutes.TryGetValue(guid ?? "", out m)) return "That rider isn't muted."; mutes.Remove(guid); }
            ServerLog.RecordSanction(guid, m.Name, "unmute", "Unmuted", source, 0, by);
            PluginTalk.MuteNotice(guid, "You are no longer muted.", by, "Unmuted", "");
            return "ok";
        }

        // ---- hidden chat lines
        public static void Hide(LogLine ln) { ln.Hidden = true; lock (hidden) { hidden.Add(ln.Id); if (hidden.Count > 1000) hidden.RemoveRange(0, hidden.Count - 1000); } }
        public static List<long> HiddenIds() { lock (hidden) return hidden.ToList(); }

        // ---- word filter: whole words, any case, simple leetspeak (0→o 1→i 3→e 4→a 5→s 7→t @→a $→s)
        static string Norm(string s)
        {
            var sb = new StringBuilder();
            foreach (char ch0 in (s ?? "").ToLowerInvariant())
            {
                char ch = ch0;
                switch (ch) { case '0': ch = 'o'; break; case '1': ch = 'i'; break; case '3': ch = 'e'; break; case '4': case '@': ch = 'a'; break; case '5': case '$': ch = 's'; break; case '7': ch = 't'; break; }
                sb.Append(char.IsLetterOrDigit(ch) ? ch : ' ');
            }
            return " " + Regex.Replace(sb.ToString(), " +", " ").Trim() + " ";
        }
        public static string BlockedWordIn(string text)
        {
            var words = (Program.Cfg.Plugin ?? new PluginConfig()).BlockedWords;
            if (words == null || words.Count == 0) return null;
            string t = Norm(text);
            foreach (var w in words)
            {
                string n = Norm(w).Trim();
                if (n.Length > 0 && t.Contains(" " + n + " ")) return w;
            }
            return null;
        }

        /// <summary>The text with every blocked word (or phrase) replaced by ***, matched the same way as BlockedWordIn:
        /// whole words, any case, simple leetspeak.</summary>
        public static string MaskBlocked(string text)
        {
            text = text ?? "";
            var words = (Program.Cfg.Plugin ?? new PluginConfig()).BlockedWords;
            if (words == null || words.Count == 0 || text.Length == 0) return text;
            // the words of the text as Norm sees them: runs of characters that normalise to a letter or digit
            var toks = new List<int[]>();   // start, end (exclusive)
            int i = 0;
            Func<char, bool> wordCh = ch => ch == '@' || ch == '$' || char.IsLetterOrDigit(char.ToLowerInvariant(ch));
            while (i < text.Length)
            {
                if (!wordCh(text[i])) { i++; continue; }
                int s = i; while (i < text.Length && wordCh(text[i])) i++;
                toks.Add(new[] { s, i });
            }
            var norm = toks.Select(t => Norm(text.Substring(t[0], t[1] - t[0])).Trim()).ToList();
            var spans = new List<int[]>();   // first token, last token of each match
            foreach (var w in words)
            {
                var parts = Norm(w).Trim().Split(' ').Where(x => x.Length > 0).ToArray();
                if (parts.Length == 0) continue;
                for (int a = 0; a + parts.Length <= toks.Count; a++)
                {
                    bool ok = true;
                    for (int b = 0; b < parts.Length && ok; b++) ok = norm[a + b] == parts[b];
                    if (ok) spans.Add(new[] { a, a + parts.Length - 1 });
                }
            }
            if (spans.Count == 0) return text;
            // overlapping matches become one ***; separate words keep the text between them
            spans.Sort((x, y) => x[0] != y[0] ? x[0].CompareTo(y[0]) : y[1].CompareTo(x[1]));
            var merged = new List<int[]>();
            foreach (var sp in spans)
            {
                if (merged.Count > 0 && sp[0] <= merged[merged.Count - 1][1]) merged[merged.Count - 1][1] = Math.Max(merged[merged.Count - 1][1], sp[1]);
                else merged.Add(new[] { sp[0], sp[1] });
            }
            var sb = new StringBuilder(); int pos = 0;
            foreach (var sp in merged)
            {
                sb.Append(text, pos, toks[sp[0]][0] - pos).Append("***");
                pos = toks[sp[1]][1];
            }
            sb.Append(text, pos, text.Length - pos);
            return sb.ToString();
        }

        /// <summary>Who wrote this chat line: the online rider whose name starts it ("Name: text"), or null (server / system line).</summary>
        public static OnlinePlayer SenderOf(string text, List<OnlinePlayer> online)
        {
            return online.Where(p => !string.IsNullOrEmpty(p.Name) && text.StartsWith(p.Name + ": ", StringComparison.Ordinal)).OrderByDescending(p => p.Name.Length).FirstOrDefault();
        }

        /// <summary>Every new game chat line. Returns false when it must not go to the Discord chat relay.</summary>
        public static bool OnChat(LogLine ln)
        {
            var who = SenderOf(ln.Text, ServerLog.OnlineList());
            if (who == null) return true;
            ln.Who = who.Name;
            string msg = ln.Text.Substring(who.Name.Length + 2);
            bool relay = true;
            string bad = BlockedWordIn(msg);
            var m = MuteOf(who.Guid);
            if (m != null)
            {
                ln.Flags += "m"; relay = false;
                int strike; lock (mutes) strike = ++m.Strikes;
                var p = who;
                Events.Add("warn", "plugin", p.Name + " chatted while muted" + (strike >= 2 ? " again - kicking" : " - warning") + ": \"" + msg + "\"");
                ThreadPool.QueueUserWorkItem(delegate
                {
                    try
                    {
                        string r = strike >= 2 ? Punish.Kick(p.Guid, p.Name, "Chatting while muted", false, "auto", "Mute") : Punish.Warn(p.Guid, p.Name, "Chatting while muted", "auto", "Mute");
                        if (!r.StartsWith("ok")) Events.Add("warn", "plugin", "Mute enforcement for " + p.Name + " failed: " + r);
                    }
                    catch (Exception e) { Log.Error("plugin", "mute enforcement: " + e.Message); }
                });
            }
            if (bad != null)
            {
                ln.Flags += "f"; relay = false;
                if (m == null)
                {
                    string act = Staff.NormWordAction((Program.Cfg.Plugin ?? new PluginConfig()).BlockedWordsAction);
                    var p = who;
                    Events.Add("warn", "plugin", "Word filter: " + p.Name + " (GUID " + p.Guid + ") said \"" + bad + "\"" + (act == "log" ? " (logged only)" : act == "mute10" ? " - muting for 10 minutes" : act == "kick" ? " - kicking" : " - warning"));
                    if (act != "log")
                        ThreadPool.QueueUserWorkItem(delegate
                        {
                            try
                            {
                                string r = act == "kick" ? Punish.Kick(p.Guid, p.Name, "Blocked word", false, "auto", "Word filter")
                                         : act == "mute10" ? Mute(p.Guid, p.Name, 600, "Blocked word", "auto", "Word filter")
                                         : Punish.Warn(p.Guid, p.Name, "Blocked word", "auto", "Word filter");
                                if (!r.StartsWith("ok")) Events.Add("warn", "plugin", "Word filter action on " + p.Name + " failed: " + r);
                            }
                            catch (Exception e) { Log.Error("plugin", "word filter: " + e.Message); }
                        });
                }
            }
            return relay;
        }
    }

    // ------------------------------------------------------------------ Discord helpers for staff roles
    public static partial class DiscordBot
    {
        static List<object> guildRoles; static long guildRolesAt;
        /// <summary>The Discord server's roles for the Staff Roles page (id, name, color), highest first. Null if the bot can't reach Discord.</summary>
        public static List<object> GuildRoleList()
        {
            if (guildRoles != null && U.Now() - guildRolesAt < 120000) return guildRoles;
            if (G.Length == 0 || !C.Enabled || string.IsNullOrWhiteSpace(C.BotToken)) return null;
            var arr = HttpAny("GET", Api + "/guilds/" + G + "/roles", null, true) as object[];
            if (arr == null) return guildRoles;
            var list = new List<KeyValuePair<int, object>>();
            foreach (Dictionary<string, object> r in arr)
            {
                string id = (string)r["id"];
                bool managed = r.ContainsKey("managed") && r["managed"] is bool && (bool)r["managed"];
                if (id == G || managed) continue;
                int color = 0; try { color = Convert.ToInt32(r["color"]); } catch { }
                list.Add(new KeyValuePair<int, object>(Convert.ToInt32(r["position"]), new { id, name = Convert.ToString(r["name"]), color = color == 0 ? "" : "#" + color.ToString("x6") }));
            }
            guildRoles = list.OrderByDescending(x => x.Key).Select(x => x.Value).ToList(); guildRolesAt = U.Now();
            return guildRoles;
        }

        /// <summary>A member's roles fetched fresh (not from the minute-long cache). Null if Discord couldn't be asked;
        /// an empty list if they aren't in the server.</summary>
        public static List<string> FreshMemberRoles(string userId)
        {
            if (!Links.Valid(userId)) return null;
            Forget(userId);
            Level l; List<string> roles;
            if (!MemberAccess(userId, out l, out roles)) return null;
            return roles ?? new List<string>();
        }
    }
}
