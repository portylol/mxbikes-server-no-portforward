// ================================================================ ImGui admin tools: tabs for moderating, reports, bans, the log, chat and the server
// Staff log in on the Admin page with the in-game admin password or (manager 1.3.0+) the moderator password.
// Moderators can warn, kick, ban for an hour, keep notes and see everything; admins can do the rest.

bool IsStaff() { return !Token().empty(); }
// what the logged-in role may do (manager 1.4.0 sends the list; older managers: admin or moderator)
bool HasPerm(const char* key) {
    AdminState a = AdminNow();
    if (a.token.empty()) return false;
    if (!a.perms.empty()) { for (auto& p : a.perms) if (p == key) return true; return false; }
    static const char* modP[] = {"warn", "kick", "ban_short", "note", "say", "view_reports", "view_bans", "view_log", "view_chat"};
    static const char* admP[] = {"warn", "kick", "ban_short", "ban_long", "ban_perm", "unban", "clear_warn", "note", "say", "view_reports", "view_bans", "view_log", "view_chat", "restart"};
    if (a.role == "mod") { for (auto p : modP) if (!strcmp(p, key)) return true; return false; }
    for (auto p : admP) if (!strcmp(p, key)) return true;
    return false;
}
bool IsAdminRole() { return HasPerm("ban_long"); }
ImU32 HexCol(const std::string& h, ImU32 def) {
    if (h.size() != 7 || h[0] != '#') return def;
    unsigned v = strtoul(h.c_str() + 1, nullptr, 16);
    return IM_COL32((v >> 16) & 255, (v >> 8) & 255, v & 255, 255);
}
const char* NoPerm() { return "Your role can't do that."; }
ModData ModNow() { std::lock_guard<std::mutex> lk(g_stateLock); return g_mod; }

// ---- a confirm dialog: every action that removes someone asks first
struct ConfirmBox { bool want = false; std::string title, body, ok; int kind = B_DANGER; std::function<void()> act; } g_confirm;
void AskConfirm(const std::string& title, const std::string& body, const std::string& ok, int kind, std::function<void()> act) {
    g_confirm.want = true; g_confirm.title = title; g_confirm.body = body; g_confirm.ok = ok; g_confirm.kind = kind; g_confirm.act = act;
}
bool ModalOpen() { return ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel); }
void GuiConfirm() {
    float S = G.S;
    if (g_confirm.want) { ImGui::OpenPopup("##confirm"); g_confirm.want = false; }
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x / 2, io.DisplaySize.y / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(480 * S, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(26 * S, 22 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 16 * S);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(20, 23, 31, 255));
    ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, IM_COL32(0, 0, 0, 120));
    if (ImGui::BeginPopupModal("##confirm", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 wp = ImGui::GetWindowPos(); float ww = ImGui::GetWindowWidth();
        ImU32 col = g_confirm.kind == B_DANGER ? K_BAD : g_confirm.kind == B_WARN ? K_WARN : K_ACCENT;
        dl->AddRectFilled(ImVec2(wp.x + 26 * S, wp.y), ImVec2(wp.x + ww - 26 * S, wp.y + 3 * S), col, 2 * S);
        ImVec2 p = ImGui::GetCursorScreenPos();
        dl->AddCircleFilled(ImVec2(p.x + 20 * S, p.y + 20 * S), 20 * S, Alpha(col, 0.16f), 32);
        if (G.icons) Icon(dl, IC_WARN, ImVec2(p.x + 11 * S, p.y + 11 * S), col, 18 * S);
        DText(dl, F.title, 21 * S, ImVec2(p.x + 54 * S, p.y + 6 * S), K_TEXT, g_confirm.title, 0, ww - 110 * S);
        ImGui::Dummy(ImVec2(1, 48 * S));
        TxtWrap(g_confirm.body, K_MUTED, F.body, ImGui::GetContentRegionAvail().x);
        Gap(10);
        float bw = (ImGui::GetContentRegionAvail().x - 10 * S) / 2;
        if (Btn("Cancel", ImVec2(bw, 42 * S), B_NORMAL) || ImGui::IsKeyPressed(ImGuiKey_Escape)) { ImGui::CloseCurrentPopup(); g_escEatenAt = GetTickCount(); }
        ImGui::SameLine(0, 10 * S);
        if (Btn(g_confirm.ok, ImVec2(bw, 42 * S), g_confirm.kind == B_DANGER ? B_DANGER : B_PRIMARY)) { auto a = g_confirm.act; ImGui::CloseCurrentPopup(); if (a) a(); }
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(2); ImGui::PopStyleVar(2);
}

void Tip(const char* text) {
    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_AllowWhenDisabled)) return;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10 * G.S, 7 * G.S));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(30, 34, 45, 250));
    ImGui::BeginTooltip(); ImGui::PushFont(F.sm); ImGui::PushTextWrapPos(320 * G.S); ImGui::TextUnformatted(text); ImGui::PopTextWrapPos(); ImGui::PopFont(); ImGui::EndTooltip();
    ImGui::PopStyleColor(); ImGui::PopStyleVar();
}

// a row of tabs with optional count badges; returns the clicked one or -1
int TabBar(const char* id, const std::vector<std::string>& names, const std::vector<int>& badges, int cur) {
    float S = G.S;
    ImVec2 p = ImGui::GetCursorScreenPos(); float w = Avail(), h = 40 * S;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddLine(ImVec2(p.x, p.y + h), ImVec2(p.x + w, p.y + h), K_LINE, 1);
    float x = p.x; int clicked = -1;
    ImGui::PushID(id);
    for (size_t i = 0; i < names.size(); i++) {
        float tw = TextSz(F.semi, names[i]).x + 30 * S + (i < badges.size() && badges[i] > 0 ? 28 * S : 0);
        ImGui::SetCursorScreenPos(ImVec2(x, p.y));
        ImGui::PushID((int)i);
        if (ImGui::InvisibleButton("##tab", ImVec2(tw, h), ImGuiButtonFlags_EnableNav)) clicked = (int)i;
        bool hot = ImGui::IsItemHovered();
        ImGui::PopID();
        bool sel = (int)i == cur;
        if (hot && !sel) dl->AddRectFilled(ImVec2(x, p.y + 4 * S), ImVec2(x + tw, p.y + h - 4 * S), Alpha(K_WHITE, 0.04f), 8 * S);
        DText(dl, sel ? F.bold : F.semi, F.semi->FontSize, ImVec2(x + 15 * S, p.y + 10 * S), sel ? K_TEXT : hot ? K_TEXT : K_MUTED, names[i]);
        if (i < badges.size() && badges[i] > 0) {
            std::string b = badges[i] > 99 ? "99+" : std::to_string(badges[i]);
            float bx = x + tw - 34 * S;
            dl->AddRectFilled(ImVec2(bx, p.y + 11 * S), ImVec2(bx + 24 * S, p.y + 29 * S), K_BAD, 9 * S);
            DText(dl, F.smB, F.smB->FontSize, ImVec2(bx + 12 * S, p.y + 12 * S), K_WHITE, b, 1);
        }
        if (sel) dl->AddRectFilled(ImVec2(x + 10 * S, p.y + h - 3 * S), ImVec2(x + tw - 10 * S, p.y + h), K_ACCENT, 2 * S);
        x += tw + 4 * S;
    }
    ImGui::PopID();
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + h + 10 * S));
    ImGui::Dummy(ImVec2(w, 0));
    return clicked;
}

// ---- the actions on a rider (Players card and the Moderate tab)
struct ActDef { const char* id; const char* label; int kind; long secs; const char* perm; const char* tip; };
const ActDef g_acts[] = {
    {"warn", "Warn", B_WARN, 0, "warn", "A warning notice in their game. Enough warnings and the server punishes them."},
    {"kick", "Kick", B_WARN, 0, "kick", "Removes them from the server. They can join again."},
    {"ban1h", "Ban 1h", B_DANGER, 3600, "ban_short", "Bans them for an hour."},
    {"ban1d", "Ban 1d", B_DANGER, 86400, "ban_long", "Bans them for a day."},
    {"ban7d", "Ban 7d", B_DANGER, 7 * 86400, "ban_long", "Bans them for a week."},
    {"banperm", "Ban forever", B_DANGER, -1, "ban_perm", "A permanent ban."},
};
std::string ActWords(const std::string& id, long secs, const std::string& name) {
    if (id == "warn") return "Warn " + name;
    if (id == "kick") return "Kick " + name;
    if (id == "mute") return secs == 0 ? "Mute " + name + " until they leave" : "Mute " + name + " for " + (secs >= 3600 ? std::to_string(secs / 3600) + (secs == 3600 ? " hour" : " hours") : std::to_string(secs / 60) + " minutes");
    if (id == "unmute") return "Unmute " + name;
    if (secs < 0) return "Ban " + name + " forever";
    long h = secs / 3600;
    return "Ban " + name + " for " + (h % 24 == 0 ? std::to_string(h / 24) + (h == 24 ? " day" : " days") : std::to_string(h) + (h == 1 ? " hour" : " hours"));
}
void DoAct(const std::string& action, long secs, const std::string& reason) {
    Fields f = {{"token", Token()}, {"action", action}, {"num", std::to_string(g_selNum)}, {"name", g_selName}, {"reason", reason}};
    if (action == "bantemp" || action == "mute") f.push_back({"secs", std::to_string(secs)});
    Ask("act", f);
    Log("staff: %s #%d %s (%s)", action.c_str(), g_selNum, g_selName.c_str(), reason.c_str());
    std::lock_guard<std::mutex> lk(g_stateLock); AdminMsg("Sending...", false);
}
void ConfirmAct(const std::string& action, long secs, int kind, const std::string& reason) {
    std::string words = ActWords(action, secs, g_selName.empty() ? std::string("this rider") : g_selName);
    std::string a = action; long s = secs; std::string r = reason;
    AskConfirm(words + "?", "Reason: " + (reason.empty() ? std::string("none given") : reason) + ". It shows in the manager's Events and the log with your name.",
               words.substr(0, words.find(' ')), kind, [a, s, r]() { DoAct(a, s, r); });
}

void GuiActionButtons(const std::string& reason, bool can) {
    float S = G.S, gap = 8 * S, w = Avail();
    int per = w / 6 - gap >= 92 * S ? 6 : 3;
    float bw = (w - (per - 1) * gap) / per;
    for (int i = 0; i < 6; i++) {
        if (i % per) ImGui::SameLine(0, gap);
        bool allowed = HasPerm(g_acts[i].perm);
        if (Btn(g_acts[i].label, ImVec2(bw, 38 * S), g_acts[i].kind, can && allowed)) ConfirmAct(g_acts[i].id, g_acts[i].secs, g_acts[i].kind, reason);
        Tip(allowed ? g_acts[i].tip : NoPerm());
    }
}

// a coloured role tag, like "ADMIN"
float TagChip(ImDrawList* dl, ImVec2 p, const std::string& tag, const std::string& color) {
    if (tag.empty()) return 0;
    return ChipAt(dl, p, tag, HexCol(color, K_WARN), true);
}

// a rider's history (joins, sanctions, notes, reports)
bool g_histWant = false;
void OpenHistory(int num, const std::string& name) {
    { std::lock_guard<std::mutex> lk(g_stateLock); g_mod.hist = ModData::History(); g_mod.hist.num = num; g_mod.hist.name = name; g_mod.hist.loading = true; }
    Ask("history", {{"token", Token()}, {"num", std::to_string(num)}, {"name", name}});
    g_histWant = true;
}
ImU32 KindColour(const std::string& k) {
    if (k == "ban" || k == "kick") return K_BAD;
    if (k == "warn" || k == "mute" || k == "report") return K_WARN;
    if (k == "unban" || k == "join") return K_GOOD;
    if (k == "note" || k == "name") return K_BLUE;
    return K_MUTED;
}
void GuiHistoryModal() {
    float S = G.S;
    if (g_histWant) { ImGui::OpenPopup("##hist"); g_histWant = false; }
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x / 2, io.DisplaySize.y / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(760 * S, 600 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(26 * S, 22 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 16 * S);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(20, 23, 31, 255));
    ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, IM_COL32(0, 0, 0, 120));
    if (ImGui::BeginPopupModal("##hist", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings)) {
        ModData::History h; { std::lock_guard<std::mutex> lk(g_stateLock); h = g_mod.hist; }
        ImDrawList* dl = ImGui::GetWindowDrawList(); ImVec2 p = ImGui::GetCursorScreenPos(); float w = Avail();
        Avatar(dl, ImVec2(p.x + 22 * S, p.y + 22 * S), 22 * S, h.name, K_BLUE);
        DText(dl, F.title, 21 * S, ImVec2(p.x + 56 * S, p.y + 2 * S), K_TEXT, h.name + "'s history");
        std::string sub = "#" + std::to_string(h.num) + (h.first.empty() ? "" : "   first seen " + h.first) + (h.playtime.empty() ? "" : "   " + h.playtime + " h played") + (h.guid.empty() ? "" : "   " + h.guid);
        DText(dl, F.sm, F.sm->FontSize, ImVec2(p.x + 56 * S, p.y + 30 * S), K_MUTED, sub, 0, w - 60 * S);
        ImGui::SetCursorScreenPos(ImVec2(p.x + w - 44 * S, p.y));
        if (IconBtn("##hclose", IC_CLOSE, "X", 38 * S) || ImGui::IsKeyPressed(ImGuiKey_Escape)) { ImGui::CloseCurrentPopup(); g_escEatenAt = GetTickCount(); }
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + 60 * S));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(10, 12, 16, 255));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10 * S);
        ImGui::BeginChild("##hrows", ImVec2(w, ImGui::GetContentRegionAvail().y), ImGuiChildFlags_AlwaysUseWindowPadding);
        if (h.loading) Txt("Loading...", K_MUTED);
        else if (!h.error.empty()) Txt(h.error, K_WARN);
        else if (h.rows.empty()) Txt("Nothing on record yet.", K_MUTED);
        for (auto& r : h.rows) {
            ImVec2 q = ImGui::GetCursorScreenPos(); ImDrawList* l = ImGui::GetWindowDrawList(); float aw = Avail();
            DText(l, F.sm, F.sm->FontSize, ImVec2(q.x, q.y + 3 * S), K_DIM, r.when);
            ChipAt(l, ImVec2(q.x + 96 * S, q.y), r.kind, KindColour(r.kind));
            DText(l, F.body, F.body->FontSize, ImVec2(q.x + 180 * S, q.y + 1 * S), K_TEXT, r.text.empty() ? "-" : r.text, 0, aw - 330 * S);
            DText(l, F.sm, F.sm->FontSize, ImVec2(q.x + aw, q.y + 3 * S), K_DIM, r.by, 2, 140 * S);
            ImGui::Dummy(ImVec2(aw, 30 * S));
        }
        ImGui::EndChild(); ImGui::PopStyleVar(); ImGui::PopStyleColor();
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(2); ImGui::PopStyleVar(2);
}

// ---- tabs
int g_adminTab = 0;
int g_customBan = 1;                     // 6h, 3d, 14d, 30d
std::string g_noteFor;                   // the rider the note box was filled for

void ModerateTab(float h) {
    float S = G.S, w = Avail(), gap = 12 * S, lw = (w - gap) * 0.40f;
    ServerInfo srv = Srv(); AdminState a = AdminNow();
    GuiPlayerList(ImVec2(lw, h), true);
    ImGui::SameLine(0, gap);
    CardBegin("##mod", ImVec2(w - gap - lw, h), nullptr, K_WARN, true);
    float mw = Avail();
    bool selOnline = false; PlayerRow sel;
    { std::lock_guard<std::mutex> lk(g_stateLock); for (auto& p : g_players) if (p.num == g_selNum && p.name == g_selName) { selOnline = true; sel = p; } }
    {   // the picked rider
        ImVec2 p = ImGui::GetCursorScreenPos(); ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p, ImVec2(p.x + mw, p.y + 60 * S), K_CARD2, 12 * S);
        if (selOnline) {
            Avatar(dl, ImVec2(p.x + 30 * S, p.y + 30 * S), 18 * S, g_selName, K_BLUE);
            DText(dl, F.bold, F.bold->FontSize * 1.1f, ImVec2(p.x + 60 * S, p.y + 9 * S), K_TEXT, g_selName, 0, mw - 260 * S);
            float cx = p.x + 60 * S;
            cx += ChipAt(dl, ImVec2(cx, p.y + 33 * S), "#" + std::to_string(g_selNum), K_MUTED) + 6 * S;
            if (sel.warns >= 0) {
                std::string wl = InfoGet("warn_limit");
                cx += ChipAt(dl, ImVec2(cx, p.y + 33 * S), std::to_string(sel.warns) + (wl.empty() ? "" : "/" + wl) + (sel.warns == 1 && wl.empty() ? " warning" : " warnings"), sel.warns > 0 ? K_WARN : K_GOOD) + 6 * S;
            }
            if (sel.plugin) cx += ChipAt(dl, ImVec2(cx, p.y + 33 * S), "MXB plugin", K_GOOD, true) + 6 * S;
            if (!sel.tag.empty()) cx += TagChip(dl, ImVec2(cx, p.y + 33 * S), sel.tag, sel.color) + 6 * S;
            if (sel.spec) cx += ChipAt(dl, ImVec2(cx, p.y + 33 * S), "Spectating", K_MUTED) + 6 * S;
            ImGui::SetCursorScreenPos(ImVec2(p.x + mw - 334 * S, p.y + 12 * S));
            if (Btn("Watch", ImVec2(90 * S, 36 * S), B_NORMAL, selOnline)) WatchRider(g_selNum, g_selName);
            Tip("Spectate them. Nobody is told who you watch.");
            ImGui::SameLine(0, 8 * S);
            bool hp = HasPerm("view_history");
            if (Btn("History", ImVec2(100 * S, 36 * S), B_NORMAL, hp)) OpenHistory(g_selNum, g_selName);
            Tip(hp ? "Joins, warnings, kicks, bans, mutes, notes and reports for this rider." : NoPerm());
            ImGui::SameLine(0, 8 * S);
            if (Btn("Player card", ImVec2(118 * S, 36 * S), B_NORMAL, true, IC_PEOPLE)) { g_page = P_PLAYERS; AskCard(g_selNum, g_selName); }
            Tip("Their full player card: play time, names, Discord.");
        } else DText(dl, F.semi, F.semi->FontSize, ImVec2(p.x + 18 * S, p.y + 20 * S), K_MUTED, g_selNum >= 0 ? "That rider left" : "Pick a rider from the list");
        ImGui::SetCursorScreenPos(p); ImGui::Dummy(ImVec2(mw, 60 * S));
    }
    Gap(2);
    Caps("Reason");
    std::vector<std::string> rs; for (auto& r : srv.reasons) rs.push_back(Cut(r, 34));
    int k = PillFlow(rs, g_reasonSel, K_WARN);
    if (k >= 0) { g_reasonSel = k; g_capture = CAP_NONE; }
    std::string typedReason; { std::lock_guard<std::mutex> lk(g_typeLock); typedReason = g_typeReason; }
    GField(CAP_REASON, typedReason, "Or click here and type a reason", mw);
    if (g_capture == CAP_REASON) { g_reasonSel = -2; g_submit = false; }
    std::string reason = CurrentReason();
    Gap(2);
    GuiActionButtons(reason, selOnline);
    {   // a ban of any length
        float segW = std::min(300 * S, mw - 190 * S);
        static const std::vector<std::string> lens = {"6 hours", "3 days", "14 days", "30 days"};
        static const long secs[] = {6 * 3600, 3 * 86400, 14 * 86400, 30 * 86400};
        ImVec2 rp = ImGui::GetCursorScreenPos();
        int c = Segmented("##banlen", lens, g_customBan, segW);
        if (c >= 0) g_customBan = c;
        ImVec2 after = ImGui::GetCursorScreenPos();
        ImGui::SetCursorScreenPos(ImVec2(rp.x + segW + 10 * S, rp.y - 2 * S));
        bool can = HasPerm("ban_long");
        if (Btn("Ban for " + lens[g_customBan], ImVec2(mw - segW - 10 * S, 38 * S), B_DANGER, selOnline && can)) ConfirmAct("bantemp", secs[g_customBan], B_DANGER, reason);
        Tip(can ? "A ban of the length picked on the left." : NoPerm());
        ImGui::SetCursorScreenPos(ImVec2(rp.x, std::max(after.y, ImGui::GetCursorScreenPos().y)));
    }
    MsgLine(a);
    Gap(2); Divider();
    // tools: warnings, notes
    Caps("Notes and warnings");
    {
        Card c; { std::lock_guard<std::mutex> lk(g_stateLock); c = g_card; }
        if (g_cardAskedReset.exchange(false) && selOnline) { AskCard(g_selNum, g_selName); g_noteFor.clear(); }
        if (selOnline && (c.num != g_selNum || c.name != g_selName) && GetTickCount() - g_cardAsked > 3000) AskCard(g_selNum, g_selName);
        std::string key = std::to_string(g_selNum) + "|" + g_selName;
        if (selOnline && g_noteFor != key && c.num == g_selNum && c.name == g_selName && !c.loading) {
            std::string note; for (auto& r : c.rows) if (r.first == "Notes") note = r.second;
            { std::lock_guard<std::mutex> lk(g_typeLock); g_typeNote = note; }
            g_noteFor = key;
        }
        std::string typed; { std::lock_guard<std::mutex> lk(g_typeLock); typed = g_typeNote; }
        bool canNote = HasPerm("note");
        GField(CAP_NOTE, typed, selOnline ? "Click and type a private note about this rider" : "Pick a rider first", mw - 140 * S);
        ImGui::SameLine(0, 10 * S);
        bool enter = g_capture == CAP_NOTE && g_submit.exchange(false);
        if ((Btn("Save note", ImVec2(130 * S, 42 * S), B_NORMAL, selOnline && canNote) || enter) && selOnline && canNote) {
            Ask("note", {{"token", Token()}, {"num", std::to_string(g_selNum)}, {"name", g_selName}, {"text", Trim(typed)}});
            g_capture = CAP_NONE; std::lock_guard<std::mutex> lk(g_stateLock); AdminMsg("Saving the note...", false);
        }
        Tip("Only staff see notes. They show on the player card and in the manager.");
        bool canClear = HasPerm("clear_warn");
        if (Btn("Clear warnings", ImVec2(170 * S, 36 * S), B_SUBTLE, selOnline && canClear && sel.warns != 0, IC_REFRESH)) {
            std::string n = g_selName; int num = g_selNum;
            AskConfirm("Clear " + n + "'s warnings?", "Their active warnings go back to 0. The old ones stay in the history.", "Clear", B_PRIMARY,
                       [n, num]() { Ask("clearwarn", {{"token", Token()}, {"num", std::to_string(num)}, {"name", n}}); });
        }
        Tip(canClear ? "Sets their active warnings back to 0." : NoPerm());
        ImGui::SameLine(0, 8 * S);
        if (Btn("Copy name", ImVec2(130 * S, 36 * S), B_SUBTLE, selOnline, IC_COPY)) Note(CopyText(g_selName) ? "Name copied" : "Could not copy");
    }
    Gap(2); Divider();
    Caps("Message to everyone (server chat)");
    std::string typedSay; { std::lock_guard<std::mutex> lk(g_typeLock); typedSay = g_typeSay; }
    GField(CAP_SAY, typedSay, "Click here and type a message", mw - 110 * S);
    ImGui::SameLine(0, 10 * S);
    bool enter = g_capture == CAP_SAY && g_submit.exchange(false);
    if ((Btn("Send", ImVec2(100 * S, 42 * S), B_PRIMARY, !Trim(typedSay).empty(), IC_SEND) || enter) && !Trim(typedSay).empty()) {
        Ask("say", {{"token", Token()}, {"text", Trim(typedSay)}});
        Log("staff: server message (%d chars)", (int)typedSay.size());
        { std::lock_guard<std::mutex> lk(g_typeLock); g_typeSay.clear(); }
        { std::lock_guard<std::mutex> lk(g_stateLock); AdminMsg("Sending...", false); }
    }
    Gap(2);
    Txt("Every action shows in the manager's Events and the bans log, with your name.", K_DIM, F.sm, mw);
    CardEnd();
}

void OldManagerNote() {
    Empty(IC_SHIELD, "Update the server's manager", "Reports, bans, the moderation log and chat need the MXB Server Manager 1.3.0 or newer on this server. Warn, kick and ban still work.");
}

void ReportsTab(float h) {
    float S = G.S;
    g_modWant = g_modWant | 4;
    ModData m = ModNow();
    if (m.oldManager) { OldManagerNote(); return; }
    { std::lock_guard<std::mutex> lk(g_stateLock); g_mod.seenReport = g_mod.newestReport; }
    CardBegin("##reports", ImVec2(0, h), nullptr, K_BAD, true);
    Caps("Reports from riders"); Gap(2);
    if (m.reports.empty()) { Txt(m.reportsAt ? "No reports since the manager started." : "Loading...", K_MUTED); CardEnd(); return; }
    std::vector<PlayerRow> online; { std::lock_guard<std::mutex> lk(g_stateLock); online = g_players; }
    for (size_t i = 0; i < m.reports.size(); i++) {
        auto& r = m.reports[i];
        ImGui::PushID((int)i);
        ImVec2 p = ImGui::GetCursorScreenPos(); float w = Avail(), rh = 64 * S;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p, ImVec2(p.x + w, p.y + rh), K_CARD2, 12 * S);
        if (r.id > m.seenReport) dl->AddRectFilled(ImVec2(p.x, p.y + 12 * S), ImVec2(p.x + 3 * S, p.y + rh - 12 * S), K_BAD, 2 * S);
        dl->AddCircleFilled(ImVec2(p.x + 30 * S, p.y + rh / 2), 18 * S, Alpha(K_BAD, 0.14f), 28);
        if (G.icons) Icon(dl, IC_FLAG, ImVec2(p.x + 21 * S, p.y + rh / 2 - 9 * S), K_BAD, 18 * S);
        DText(dl, F.bold, F.bold->FontSize, ImVec2(p.x + 60 * S, p.y + 11 * S), K_TEXT, "#" + r.num + " " + r.name, 0, w - 440 * S);
        DText(dl, F.body, F.body->FontSize, ImVec2(p.x + 60 * S, p.y + 34 * S), K_MUTED, r.reason + "   -   reported by " + r.from + " at " + r.when, 0, w - 440 * S);
        bool on = false; for (auto& o : online) if (std::to_string(o.num) == r.num && o.name == r.name) on = true;
        ImGui::SetCursorScreenPos(ImVec2(p.x + w - 370 * S, p.y + 13 * S));
        if (Btn("Watch", ImVec2(112 * S, 38 * S), B_NORMAL, on)) WatchRider(atoi(r.num.c_str()), r.name);
        Tip(on ? "Spectate them to see what they're doing. Nobody is told who you watch." : "They're not on the server any more.");
        ImGui::SameLine(0, 8 * S);
        if (Btn("Moderate", ImVec2(120 * S, 38 * S), B_PRIMARY, on)) { Select(atoi(r.num.c_str()), r.name); g_adminTab = 0; }
        Tip(on ? "Pick this rider on the Moderate tab." : "They're not on the server any more.");
        ImGui::SameLine(0, 8 * S);
        if (Btn("Copy", ImVec2(100 * S, 38 * S), B_SUBTLE, true, IC_COPY)) Note(CopyText(r.name + " (#" + r.num + "): " + r.reason + ", reported by " + r.from) ? "Report copied" : "Could not copy");
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + rh + 8 * S));
        ImGui::Dummy(ImVec2(w, 0));
        ImGui::PopID();
    }
    CardEnd();
}

void BansTab(float h) {
    float S = G.S;
    g_modWant = g_modWant | 1;
    ModData m = ModNow();
    if (m.oldManager) { OldManagerNote(); return; }
    bool admin = HasPerm("unban");
    CardBegin("##bans", ImVec2(0, h), nullptr, K_BAD, true);
    std::string q; { std::lock_guard<std::mutex> lk(g_typeLock); q = g_typeBanSearch; }
    float w = Avail();
    ImVec2 hp = ImGui::GetCursorScreenPos();
    Caps("Banned riders (" + std::to_string(m.banCount) + ")");
    ImGui::SetCursorScreenPos(ImVec2(hp.x + w - 300 * S, hp.y - 10 * S));
    GField(CAP_BANSEARCH, q, "Search bans", 300 * S);
    ImGui::SetCursorScreenPos(ImVec2(hp.x, hp.y + 40 * S));
    if (m.bans.empty()) Txt(m.bansAt ? "Nobody is banned." : "Loading...", K_MUTED);
    std::string ql = Upper(Trim(q));
    int shown = 0;
    for (size_t i = 0; i < m.bans.size(); i++) {
        auto& b = m.bans[i];
        if (!ql.empty() && Upper(b.name).find(ql) == std::string::npos && Upper(b.reason).find(ql) == std::string::npos && Upper(b.guid).find(ql) == std::string::npos) continue;
        shown++;
        ImGui::PushID((int)i);
        ImVec2 p = ImGui::GetCursorScreenPos(); float rw = Avail(), rh = 62 * S;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p, ImVec2(p.x + rw, p.y + rh), K_CARD2, 12 * S);
        Avatar(dl, ImVec2(p.x + 30 * S, p.y + rh / 2), 17 * S, b.name, K_BAD);
        DText(dl, F.bold, F.bold->FontSize, ImVec2(p.x + 60 * S, p.y + 10 * S), K_TEXT, b.name.empty() ? b.guid : b.name, 0, rw * 0.35f);
        std::string type = b.type == "perm" ? "Permanent" : b.type == "session" ? "Until restart" : "Temporary";
        float cx = p.x + 60 * S + std::min(TextSz(F.bold, b.name).x, rw * 0.35f) + 10 * S;
        ChipAt(dl, ImVec2(cx, p.y + 9 * S), type, b.type == "perm" ? K_BAD : K_WARN);
        DText(dl, F.sm, F.sm->FontSize, ImVec2(p.x + 60 * S, p.y + 35 * S), K_MUTED, (b.reason.empty() ? std::string("No reason") : b.reason) + "   -   by " + (b.by.empty() ? std::string("?") : b.by) + "   -   " + b.expires, 0, rw - 230 * S);
        ImGui::SetCursorScreenPos(ImVec2(p.x + rw - 140 * S, p.y + 12 * S));
        if (Btn("Unban", ImVec2(126 * S, 38 * S), B_GOOD, admin)) {
            std::string g = b.guid, n = b.name;
            AskConfirm("Unban " + (n.empty() ? g : n) + "?", "They can join the server again straight away. This shows in the bans log with your name.", "Unban", B_PRIMARY,
                       [g, n]() { Ask("unban", {{"token", Token()}, {"target", g}, {"reason", "Unbanned in game"}}); std::lock_guard<std::mutex> lk(g_stateLock); AdminMsg("Unbanning " + n + "...", false); });
        }
        Tip(admin ? "Lift the ban." : NoPerm());
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + rh + 8 * S)); ImGui::Dummy(ImVec2(rw, 0));
        ImGui::PopID();
    }
    if (!m.bans.empty() && shown == 0) Txt("No bans match that search.", K_MUTED);
    if (m.banCount > (int)m.bans.size()) Txt("Showing the newest " + std::to_string(m.bans.size()) + ". The manager has the full list.", K_DIM, F.sm);
    MsgLine(AdminNow());
    CardEnd();
}

ImU32 ActionColour(const std::string& a) {
    if (a.rfind("ban", 0) == 0 || a == "cheat" || a == "game-ban") return K_BAD;
    if (a == "warn" || a == "kick" || a == "game-kick") return K_WARN;
    if (a == "unban" || a == "unwarn") return K_GOOD;
    return K_MUTED;
}

void LogTab(float h) {
    float S = G.S;
    g_modWant = g_modWant | 2;
    ModData m = ModNow();
    if (m.oldManager) { OldManagerNote(); return; }
    CardBegin("##log", ImVec2(0, h), nullptr, K_BLUE, true);
    Caps("Moderation log (newest first)"); Gap(2);
    if (m.log.empty()) Txt(m.logAt ? "Nothing yet." : "Loading...", K_MUTED);
    for (size_t i = 0; i < m.log.size(); i++) {
        auto& e = m.log[i];
        ImVec2 p = ImGui::GetCursorScreenPos(); float w = Avail();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        if (i % 2 == 0) dl->AddRectFilled(p, ImVec2(p.x + w, p.y + 40 * S), Alpha(K_WHITE, 0.025f), 8 * S);
        DText(dl, F.sm, F.sm->FontSize, ImVec2(p.x + 10 * S, p.y + 12 * S), K_DIM, e.when);
        float cw = ChipAt(dl, ImVec2(p.x + 104 * S, p.y + 8 * S), e.action, ActionColour(e.action));
        float nx = p.x + 104 * S + std::max(cw, 90 * S) + 10 * S;
        DText(dl, F.semi, F.semi->FontSize, ImVec2(nx, p.y + 10 * S), K_TEXT, e.name, 0, w * 0.22f);
        float rx = nx + w * 0.22f + 12 * S;
        DText(dl, F.body, F.body->FontSize, ImVec2(rx, p.y + 10 * S), K_MUTED, e.reason.empty() ? "-" : e.reason, 0, p.x + w - rx - 170 * S);
        DText(dl, F.sm, F.sm->FontSize, ImVec2(p.x + w - 12 * S, p.y + 12 * S), K_DIM, e.by, 2, 160 * S);
        ImGui::Dummy(ImVec2(w, 40 * S));
    }
    CardEnd();
}

std::vector<std::string> ChatPresets() {
    static const wchar_t* defs[4] = { L"Please race clean and respect other riders.", L"Next race starts in 5 minutes.", L"Join our Discord: see the MXB menu (F8) > Server.", L"Track change soon. GG everyone!" };
    std::vector<std::string> out;
    for (int i = 0; i < 4; i++) { wchar_t k[16]; swprintf_s(k, L"preset%d", i + 1); out.push_back(Narrow(IniGet(PlayerIni(), L"admin", k, defs[i]))); }
    return out;
}

void ChatTab(float h) {
    float S = G.S;
    g_modWant = g_modWant | 8;
    ModData m = ModNow();
    if (m.oldManager) { OldManagerNote(); return; }
    bool canSay = HasPerm("say");   // chat moderation (hide, mute) isn't in the game: use the manager or Discord
    CardBegin("##chat", ImVec2(0, h), nullptr, K_BLUE, false);
    Caps("Server chat (live)");
    float listH = ImGui::GetContentRegionAvail().y - 150 * S;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(10, 12, 16, 255));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10 * S);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14 * S, 10 * S));
    ImGui::BeginChild("##lines", ImVec2(0, listH), ImGuiChildFlags_AlwaysUseWindowPadding);
    static size_t lastCount = 0; static DWORD lastAt = 0;
    if (m.chatRows.empty()) Txt(m.chatAt ? "No chat yet." : "Loading...", K_MUTED);
    for (auto& r : m.chatRows) {
        bool hidden = r.flags.find('h') != std::string::npos, filtered = r.flags.find('f') != std::string::npos;
        ImGui::PushID(r.id ? r.id : (int)(&r - &m.chatRows[0]) + 100000);
        ImVec2 p = ImGui::GetCursorScreenPos(); ImDrawList* dl = ImGui::GetWindowDrawList(); float aw = Avail();
        bool hot = ImGui::IsMouseHoveringRect(p, ImVec2(p.x + aw, p.y + 26 * S));
        if (hot) dl->AddRectFilled(ImVec2(p.x - 6 * S, p.y - 2 * S), ImVec2(p.x + aw + 6 * S, p.y + 24 * S), Alpha(K_WHITE, 0.04f), 6 * S);
        DText(dl, F.sm, F.sm->FontSize, ImVec2(p.x, p.y + 2 * S), K_DIM, r.when.size() > 5 ? r.when.substr(0, 5) : r.when);
        float x = p.x + 54 * S;
        if (!r.name.empty()) {
            ImU32 nc = IsFriend(r.name) ? K_GOOD : K_BLUE;
            { std::lock_guard<std::mutex> lk(g_stateLock); for (auto& pl : g_players) if (pl.name == r.name && !pl.tag.empty()) nc = HexCol(pl.color, K_WARN); }
            DText(dl, F.bold, F.bold->FontSize, ImVec2(x, p.y), nc, r.name + ":");
            x += TextSz(F.bold, r.name + ":").x + 8 * S;
        } else { DText(dl, F.bold, F.bold->FontSize, ImVec2(x, p.y), K_ACCENT2, "Server:"); x += TextSz(F.bold, "Server:").x + 8 * S; }
        float tagsW = (filtered ? 70 * S : 0) + (hidden ? 64 * S : 0);
        DText(dl, F.body, F.body->FontSize, ImVec2(x, p.y), hidden ? K_DIM : K_TEXT, hidden && r.text.empty() ? std::string("(hidden by staff)") : r.text, 0, p.x + aw - x - tagsW);
        float cx = p.x + aw - tagsW;
        if (filtered) cx += ChipAt(dl, ImVec2(cx, p.y - 2 * S), "Filtered", K_BAD) + 6 * S;
        if (hidden) cx += ChipAt(dl, ImVec2(cx, p.y - 2 * S), "Hidden", K_DIM) + 6 * S;
        ImGui::Dummy(ImVec2(1, 26 * S));
        ImGui::PopID();
    }
    if (m.chatRows.size() != lastCount || m.chatAt != lastAt) { ImGui::SetScrollHereY(1.0f); lastCount = m.chatRows.size(); lastAt = m.chatAt; }
    ImGui::EndChild();
    ImGui::PopStyleVar(2); ImGui::PopStyleColor();
    Gap(2);
    float mw = Avail();
    std::string typedSay; { std::lock_guard<std::mutex> lk(g_typeLock); typedSay = g_typeSay; }
    GField(CAP_SAY, typedSay, canSay ? "Click here and type a message to everyone" : NoPerm(), mw - 110 * S);
    ImGui::SameLine(0, 10 * S);
    bool enter = g_capture == CAP_SAY && g_submit.exchange(false);
    if ((Btn("Send", ImVec2(100 * S, 42 * S), B_PRIMARY, canSay && !Trim(typedSay).empty(), IC_SEND) || enter) && canSay && !Trim(typedSay).empty()) {
        Ask("say", {{"token", Token()}, {"text", Trim(typedSay)}});
        { std::lock_guard<std::mutex> lk(g_typeLock); g_typeSay.clear(); }
        { std::lock_guard<std::mutex> lk(g_stateLock); AdminMsg("Sending...", false); g_mod.chatAt = 0; }
    }
    auto ps = ChatPresets();
    float pw = (mw - 3 * 8 * S) / 4;
    for (int i = 0; i < 4; i++) {
        if (i) ImGui::SameLine(0, 8 * S);
        ImGui::PushID(i);
        if (Btn(Ellipsize(F.semi, ps[i], pw - 24 * S), ImVec2(pw, 36 * S), B_SUBTLE, canSay)) {
            Ask("say", {{"token", Token()}, {"text", ps[i]}});
            std::lock_guard<std::mutex> lk(g_stateLock); AdminMsg("Sending...", false); g_mod.chatAt = 0;
        }
        Tip(("Send: " + ps[i] + "\n(Change these in player.ini, [admin] preset1 to preset4.)").c_str());
        ImGui::PopID();
    }
    MsgLine(AdminNow());
    CardEnd();
}

void JoinsTab(float h) {
    float S = G.S;
    g_modWant = g_modWant | 16;
    ModData m = ModNow();
    if (m.noJoins) { Empty(IC_PEOPLE, "Update the server's manager", "The join and leave log needs MXB Server Manager 1.4.0 or newer."); return; }
    CardBegin("##joins", ImVec2(0, h), nullptr, K_GOOD, true);
    Caps("Joins and leaves (newest first)"); Gap(2);
    if (m.joins.empty()) Txt(m.joinsAt ? "Nobody has joined or left yet." : "Loading...", K_MUTED);
    bool hp = HasPerm("view_history");
    for (size_t i = 0; i < m.joins.size(); i++) {
        auto& j = m.joins[i];
        ImGui::PushID((int)i);
        ImVec2 p = ImGui::GetCursorScreenPos(); float w = Avail(); ImDrawList* dl = ImGui::GetWindowDrawList();
        if (i % 2 == 0) dl->AddRectFilled(p, ImVec2(p.x + w, p.y + 40 * S), Alpha(K_WHITE, 0.025f), 8 * S);
        bool in = j.what == "join";
        DText(dl, F.sm, F.sm->FontSize, ImVec2(p.x + 10 * S, p.y + 12 * S), K_DIM, j.when);
        ChipAt(dl, ImVec2(p.x + 104 * S, p.y + 8 * S), in ? "Joined" : "Left", in ? K_GOOD : K_MUTED);
        DText(dl, F.semi, F.semi->FontSize, ImVec2(p.x + 200 * S, p.y + 10 * S), K_TEXT, j.name, 0, w * 0.4f);
        DText(dl, F.sm, F.sm->FontSize, ImVec2(p.x + 200 * S + std::min(TextSz(F.semi, j.name).x, w * 0.4f) + 10 * S, p.y + 12 * S), K_DIM, j.num.empty() ? "" : "#" + j.num);
        ImGui::SetCursorScreenPos(ImVec2(p.x + w - 110 * S, p.y + 4 * S));
        if (Btn("History", ImVec2(100 * S, 32 * S), B_SUBTLE, hp)) OpenHistory(atoi(j.num.c_str()), j.name);
        Tip(hp ? "Everything on record for this rider." : NoPerm());
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + 40 * S)); ImGui::Dummy(ImVec2(w, 0));
        ImGui::PopID();
    }
    CardEnd();
}

// the owner's settings: everything the manager lets the game change
bool g_setEditWant = false; ModData::SetRow g_setEdit; int g_setEditLine = -1;   // -1 whole value, -2 add a line
void SendSetting(const std::string& key, const std::string& value) {
    std::string v;
    for (char c : value) { if (c == '\\') v += "\\\\"; else if (c == '\n') v += "\\n"; else if (c == '|') v += "\\p"; else if (c != '\r') v += c; }
    Ask("setsetting", {{"token", Token()}, {"key", key}, {"value", v}});
    std::lock_guard<std::mutex> lk(g_stateLock);
    for (auto& s : g_mod.settings) if (s.key == key) s.value = value;   // show it straight away
    AdminMsg("Saving...", false);
}
void GuiSettingEditModal() {
    float S = G.S;
    if (g_setEditWant) { ImGui::OpenPopup("##setedit"); g_setEditWant = false; }
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x / 2, io.DisplaySize.y / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(620 * S, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(26 * S, 22 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 16 * S);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(20, 23, 31, 255));
    if (ImGui::BeginPopupModal("##setedit", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        float w = 568 * S;
        Txt(g_setEditLine == -2 ? "Add to: " + g_setEdit.label : g_setEdit.label, K_TEXT, F.title);
        Gap(2);
        std::string typed; { std::lock_guard<std::mutex> lk(g_typeLock); typed = g_typeSetting; }
        GField(CAP_SETTING, typed, "Click here and type", w);
        if (g_capture != CAP_SETTING && typed.empty()) g_capture = CAP_SETTING;
        bool enter = g_capture == CAP_SETTING && g_submit.exchange(false);
        Gap(4);
        float bw = (w - 10 * S) / 2;
        if (Btn("Cancel", ImVec2(bw, 42 * S), B_NORMAL)) { g_capture = CAP_NONE; ImGui::CloseCurrentPopup(); }
        ImGui::SameLine(0, 10 * S);
        if (Btn("Save", ImVec2(bw, 42 * S), B_PRIMARY) || enter) {
            std::string v = Trim(typed);
            if (g_setEdit.type == "int") { bool digits = !v.empty(); for (char c : v) if (!isdigit((unsigned char)c) && c != '-') digits = false; if (!digits) v.clear(); }
            if (g_setEditLine == -2) { if (!v.empty()) SendSetting(g_setEdit.key, g_setEdit.value.empty() ? v : g_setEdit.value + "\n" + v); }
            else if (!(g_setEdit.type == "int" && v.empty())) SendSetting(g_setEdit.key, v);
            g_capture = CAP_NONE; ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(); ImGui::PopStyleVar(2);
}
void EditSetting(const ModData::SetRow& s, bool addLine) {
    g_setEdit = s; g_setEditLine = addLine ? -2 : -1; g_setEditWant = true;
    std::lock_guard<std::mutex> lk(g_typeLock); g_typeSetting = addLine ? "" : s.value;
}
void SettingsTab(float h) {
    float S = G.S;
    g_modWant = g_modWant | 32;
    ModData m = ModNow();
    if (m.noSettings) { Empty(IC_GEAR, "Update the server's manager", "Changing the server's settings from the game needs MXB Server Manager 1.4.0 or newer."); return; }
    CardBegin("##settings", ImVec2(0, h), nullptr, K_ACCENT, true);
    ImVec2 hp = ImGui::GetCursorScreenPos(); float w = Avail();
    Txt("Server settings", K_TEXT, F.title);
    Txt("Changes save to the MXB Server Manager straight away and show in its Events with your name.", K_MUTED, F.sm, w - 160 * S);
    ImVec2 after = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(ImVec2(hp.x + w - 140 * S, hp.y + 4 * S));
    if (Btn("Reload", ImVec2(140 * S, 36 * S), B_SUBTLE, true, IC_REFRESH)) { std::lock_guard<std::mutex> lk(g_stateLock); g_mod.settingsAt = 0; }
    ImGui::SetCursorScreenPos(after);
    MsgLine(AdminNow());
    if (m.settings.empty()) { Gap(6); Txt(m.settingsAt && !m.settingsLoading ? "The server didn't send any settings." : "Loading...", K_MUTED); CardEnd(); return; }
    std::string group;
    for (size_t i = 0; i < m.settings.size(); i++) {
        auto& s = m.settings[i];
        if (s.group != group) { group = s.group; Gap(6); Caps(group.empty() ? "Other" : group); Divider(); }
        ImGui::PushID((int)i);
        if (s.type == "bool") {
            bool on = s.value == "1" || s.value == "true";
            SettingRow(s.key.c_str(), s.label, "", "", 0, 64 * S, 24 * S, [&]() { if (Toggle("v", on)) SendSetting(s.key, on ? "0" : "1"); });
        } else if (s.type == "choice") {
            auto opts = SplitList(s.options, ',');
            int cur = 0; for (size_t k = 0; k < opts.size(); k++) if (opts[k] == s.value) cur = (int)k;
            float cw = std::min(w * 0.5f, 110 * S * opts.size());
            SettingRow(s.key.c_str(), s.label, "", "", 0, cw, 34 * S, [&]() { int k = Segmented("##c", opts, cur, cw); if (k >= 0 && k != cur) SendSetting(s.key, opts[k]); });
        } else if (s.type == "int") {
            int v = atoi(s.value.c_str());
            SettingRow(s.key.c_str(), s.label, "", "", 0, 180 * S, 34 * S, [&]() {
                if (Btn("-", ImVec2(34 * S, 34 * S), B_NORMAL)) SendSetting(s.key, std::to_string(v - 1));
                ImGui::SameLine(0, 6 * S);
                if (Btn(std::to_string(v), ImVec2(96 * S, 34 * S), B_SUBTLE)) EditSetting(s, false);
                ImGui::SameLine(0, 6 * S);
                if (Btn("+", ImVec2(34 * S, 34 * S), B_NORMAL)) SendSetting(s.key, std::to_string(v + 1));
            });
        } else if (s.type == "longtext" && s.cut) {
            SettingRow(s.key.c_str(), s.label, "Too long to show here: change it in the MXB Server Manager.", "", 0, 1, 34 * S, [&]() {});
        } else if (s.type == "longtext") {
            auto lines = SplitList(s.value, '\n');
            SettingRow(s.key.c_str(), s.label, std::to_string(lines.size()) + (lines.size() == 1 ? " line" : " lines"), "", 0, 120 * S, 34 * S, [&]() {
                if (Btn("Add", ImVec2(120 * S, 34 * S), B_NORMAL)) EditSetting(s, true); });
            for (size_t k = 0; k < lines.size(); k++) {
                ImGui::PushID((int)k);
                ImVec2 lp = ImGui::GetCursorScreenPos(); ImDrawList* dl = ImGui::GetWindowDrawList();
                dl->AddRectFilled(lp, ImVec2(lp.x + w, lp.y + 34 * S), K_CARD2, 8 * S);
                DText(dl, F.body, F.body->FontSize, ImVec2(lp.x + 12 * S, lp.y + 7 * S), K_TEXT, lines[k], 0, w - 70 * S);
                ImGui::SetCursorScreenPos(ImVec2(lp.x + w - 42 * S, lp.y + 2 * S));
                if (IconBtn("##rm", IC_CLOSE, "X", 30 * S)) {
                    std::string nv; for (size_t q = 0; q < lines.size(); q++) if (q != k) { if (!nv.empty()) nv += "\n"; nv += lines[q]; }
                    SendSetting(s.key, nv);
                }
                ImGui::SetCursorScreenPos(ImVec2(lp.x, lp.y + 38 * S)); ImGui::Dummy(ImVec2(w, 0));
                ImGui::PopID();
            }
        } else {   // text
            SettingRow(s.key.c_str(), s.label, s.value.empty() ? "(empty)" : Cut(s.value, 90), "", 0, 120 * S, 34 * S, [&]() {
                if (Btn("Edit", ImVec2(120 * S, 34 * S), B_NORMAL)) EditSetting(s, false); });
        }
        ImGui::PopID();
    }
    CardEnd();
}

// staff online, from the info answer: "Owner:1:#ff6a13;Admin:2:#..."
struct StaffCount { std::string name; int n; ImU32 col; };
std::vector<StaffCount> StaffOnline() {
    std::vector<StaffCount> out;
    std::string st = InfoGet("staff");
    for (auto& part : SplitList(st, ';')) {
        auto c = SplitList(part, ':');
        if (c.size() >= 2) out.push_back({c[0], atoi(c[1].c_str()), HexCol(c.size() > 2 ? c[2] : "", K_WARN)});
    }
    return out;
}

int StaffOnlineCount() { int n = 0; for (auto& c : StaffOnline()) n += c.n; return n; }

void ServerTab(float h) {
    float S = G.S, w = Avail(), gap = 12 * S;
    ServerInfo srv = Srv();
    float tw = (w - 3 * gap) / 4, th = 74 * S;
    std::string spec = InfoGet("spectators");
    int staffN = 0; for (auto& c : StaffOnline()) staffN += c.n;
    GTile("s1", ImVec2(tw, th), "Riders", PlayersText() + (spec.empty() || spec == "0" ? "" : " +" + spec), K_GOOD, IC_PEOPLE); ImGui::SameLine(0, gap);
    GTile("s2", ImVec2(tw, th), "Session", InfoGet("session").empty() ? "Waiting" : InfoGet("session"), K_BLUE, IC_TIMER); ImGui::SameLine(0, gap);
    GTile("s3", ImVec2(tw, th), "Staff online", std::to_string(staffN), K_WARN, IC_SHIELD); ImGui::SameLine(0, gap);
    GTile("s4", ImVec2(tw, th), "Uptime", InfoGet("uptime"), K_TEXT, IC_REFRESH);
    CardBegin("##srvctl", ImVec2(0, std::max(ImGui::GetContentRegionAvail().y, 200 * S)), "Server controls", K_WARN, true);
    AdminState a = AdminNow();
    {   ImVec2 p = ImGui::GetCursorScreenPos(); ImDrawList* dl = ImGui::GetWindowDrawList();
        DText(dl, F.body, F.body->FontSize, p, K_MUTED, "You're logged in as");
        float x = p.x + TextSz(F.body, "You're logged in as").x + 8 * S;
        x += ChipAt(dl, ImVec2(x, p.y - 3 * S), a.roleName.empty() ? "Admin" : a.roleName, HexCol(a.color, K_WARN), true) + 8 * S;
        if (a.viaDiscord) DText(dl, F.sm, F.sm->FontSize, ImVec2(x, p.y + 1 * S), K_DIM, "from your Discord role");
        ImGui::Dummy(ImVec2(1, 26 * S)); }
    Gap(4);
    bool canRestart = HasPerm("restart");
    if (Btn("Restart the server", ImVec2(240 * S, 44 * S), B_DANGER, canRestart && !ModNow().oldManager, IC_REFRESH))
        AskConfirm("Restart the server?", "Everyone on it is disconnected for a moment, then the server starts again with the same settings. Riders can rejoin straight after.", "Restart", B_DANGER,
                   []() { Ask("server", {{"token", Token()}, {"action", "restart"}}); std::lock_guard<std::mutex> lk(g_stateLock); AdminMsg("Restarting...", false); });
    Tip(canRestart ? "Stops and starts the game server." : NoPerm());
    ImGui::SameLine(0, 10 * S);
    std::string addr = InfoGet("address");
    if (Btn("Copy join address", ImVec2(210 * S, 44 * S), B_NORMAL, !addr.empty(), IC_COPY)) Note(CopyText(addr) ? "Address copied" : "Could not copy");
    ImGui::SameLine(0, 10 * S);
    if (Btn("Log out", ImVec2(120 * S, 44 * S), B_SUBTLE, !a.viaDiscord)) { std::lock_guard<std::mutex> lk(g_stateLock); g_admin = AdminState(); AdminMsg("Logged out.", false); }
    if (a.viaDiscord) Tip("You're staff from your Discord role, so you stay logged in while you have it.");
    MsgLine(a);
    Gap(8); Divider();
    Caps("Staff online now");
    {   auto st = StaffOnline();
        ImVec2 p = ImGui::GetCursorScreenPos(); ImDrawList* dl = ImGui::GetWindowDrawList(); float x = p.x;
        if (st.empty()) DText(dl, F.body, F.body->FontSize, p, K_DIM, srv.manager < "1.4.0" ? "Needs MXB Server Manager 1.4.0." : "Nobody.");
        for (auto& c : st) x += ChipAt(dl, ImVec2(x, p.y), std::to_string(c.n) + " " + c.name, c.col, true) + 8 * S;
        ImGui::Dummy(ImVec2(1, 30 * S)); }
    Gap(4); Divider();
    Caps("What your role can do");
    struct Row { const char* what; const char* perm; } rowsTbl[] = {
        {"Warn", "warn"}, {"Kick", "kick"}, {"Ban up to an hour", "ban_short"}, {"Longer bans", "ban_long"}, {"Permanent bans", "ban_perm"}, {"Unban", "unban"},
        {"Clear warnings", "clear_warn"}, {"Notes on riders", "note"}, {"Message the server chat", "say"},
        {"See reports", "view_reports"}, {"See bans", "view_bans"}, {"See the moderation log", "view_log"}, {"See the chat", "view_chat"}, {"See rider history", "view_history"},
        {"See joins and leaves", "view_joins"}, {"Restart the server", "restart"}, {"Change server settings", "settings"}, {"Act on themselves", "self_punish"} };
    float cw = (Avail() - 12 * S) / 2; int i = 0;
    for (auto& r : rowsTbl) {
        if (i % 2) ImGui::SameLine(0, 12 * S);
        ImVec2 p = ImGui::GetCursorScreenPos(); ImDrawList* dl = ImGui::GetWindowDrawList();
        bool yes = HasPerm(r.perm);
        dl->AddCircleFilled(ImVec2(p.x + 8 * S, p.y + 10 * S), 7 * S, Alpha(yes ? K_GOOD : K_DIM, 0.25f), 16);
        if (G.icons) Icon(dl, yes ? "\xEE\x9C\xBE" : IC_CLOSE, ImVec2(p.x + 3 * S, p.y + 5 * S), yes ? K_GOOD : K_DIM, 10 * S);
        DText(dl, F.body, F.body->FontSize, ImVec2(p.x + 24 * S, p.y), yes ? K_TEXT : K_DIM, r.what);
        ImGui::Dummy(ImVec2(cw, 26 * S));
        i++;
    }
    Gap(4);
    Txt("The server owner sets roles, tags and what each can do in the MXB Server Manager: Settings > In-game Plugin > Roles.", K_DIM, F.sm, Avail());
    CardEnd();
}

void GPageAdmin() {
    float S = G.S, w = Avail();
    Session s = Sess(); ServerInfo srv = Srv();
    g_modWant = 0;
    if (!s.online) { Empty(IC_SHIELD, "Admin tools", "Join a server running the MXB Server Manager to use the admin tools."); return; }
    if (!srv.mxb) { Empty(IC_SHIELD, "Admin tools", srv.gaveUp ? "Couldn't reach an MXB Server Manager on this server. If it has one, its manager port isn't open to the internet: join with the server's playit address instead, or ask the host to forward it." : "Asking the server..."); return; }
    if (srv.staffLogin == "discord" && Token().empty()) { Empty(IC_SHIELD, "Staff come from Discord here", "This server gives staff tools to linked Discord accounts with a staff role. Link yours (MXB menu > Discord), then rejoin: you'll be logged in by yourself."); return; }
    if (!srv.admin && Token().empty()) { Empty(IC_SHIELD, "No in-game staff login here", "This server has no staff passwords set. The owner can add roles, with passwords or Discord roles, in the MXB Server Manager: Settings > In-game Plugin."); return; }
    AdminState a = AdminNow();
    if (a.token.empty()) {
        float cw = std::min(w, 480 * S), h = ImGui::GetContentRegionAvail().y;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (w - cw) / 2);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + std::max(0.0f, (h - 400 * S) / 2));
        CardBegin("##login", ImVec2(cw, 0), nullptr, K_WARN);
        ImVec2 p = ImGui::GetCursorScreenPos(); float iw = Avail();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        Gap(6);
        dl->AddCircleFilled(ImVec2(p.x + iw / 2, p.y + 34 * S), 28 * S, Alpha(K_WARN, 0.14f), 40);
        if (G.icons) Icon(dl, IC_SHIELD, ImVec2(p.x + iw / 2 - 12 * S, p.y + 22 * S), K_WARN, 24 * S);
        ImGui::Dummy(ImVec2(1, 66 * S));
        CenterText("Staff login", K_TEXT, F.title, iw);
        CenterText("Type your staff password for this server. It never leaves your PC: only a one-time proof of it is sent. If the server uses Discord roles, link your account and rejoin instead.", K_MUTED, F.body, iw);
        Gap(8);
        std::string pw; { std::lock_guard<std::mutex> lk(g_typeLock); pw = g_typePw; }
        std::string dots; for (size_t i = 0, n = 0; i < pw.size(); i++) if (((unsigned char)pw[i] & 0xC0) != 0x80 && n++ < 40) dots += "*";
        GField(CAP_PASSWORD, dots, "Click here, then type the password", iw, true);
        Gap(2);
        bool submit = g_capture == CAP_PASSWORD && g_submit.exchange(false);
        if ((Btn(a.loggingIn ? "Checking..." : "Log in", ImVec2(iw, 44 * S), B_PRIMARY, !a.loggingIn) || submit) && !a.loggingIn) {
            std::string typed; { std::lock_guard<std::mutex> lk(g_typeLock); typed = g_typePw; if (!g_typePw.empty()) SecureZeroMemory(&g_typePw[0], g_typePw.size()); g_typePw.clear(); }
            if (typed.empty()) { std::lock_guard<std::mutex> lk(g_stateLock); AdminMsg("Type the password first.", true); }
            else {
                { std::lock_guard<std::mutex> lk(g_stateLock); g_pendingPw = typed; g_admin.loggingIn = true; AdminMsg("Checking...", false); }
                SecureZeroMemory(&typed[0], typed.size());
                g_capture = CAP_NONE;
                Ask("login1");
            }
        }
        if (MsgShowing(a)) CenterText(a.msg, a.msgBad ? K_BAD : K_GOOD, F.semi, iw);
        if (g_capture == CAP_PASSWORD) CenterText("Typing goes to the box, not the game. Enter logs in, Esc stops typing.", K_DIM, F.sm, iw);
        CardEnd();
        return;
    }
    ModData m = ModNow();
    int unread = std::max(0, m.newestReport - m.seenReport);
    // the tabs this role may see
    struct TabDef { int id; const char* name; const char* perm; };
    static const TabDef all[] = { {0, "Moderate", nullptr}, {1, "Reports", "view_reports"}, {2, "Bans", "view_bans"}, {3, "Log", "view_log"}, {4, "Chat", "view_chat"},
                                  {6, "Joins", "view_joins"}, {7, "Settings", "settings"}, {5, "Server", nullptr} };
    std::vector<int> ids; std::vector<std::string> names; std::vector<int> badges;
    for (auto& d : all) if (!d.perm || HasPerm(d.perm)) { ids.push_back(d.id); names.push_back(d.name); badges.push_back(d.id == 1 ? unread : 0); }
    int cur = 0; for (size_t i = 0; i < ids.size(); i++) if (ids[i] == g_adminTab) cur = (int)i;
    if (ids[cur] != g_adminTab) g_adminTab = ids[cur];
    int k = TabBar("##admintabs", names, badges, cur);
    if (k >= 0 && ids[k] != g_adminTab) { g_adminTab = ids[k]; if (g_capture != CAP_NONE) g_capture = CAP_NONE; }
    float h = ImGui::GetContentRegionAvail().y;
    switch (g_adminTab) {
        case 0: ModerateTab(h); break;
        case 1: ReportsTab(h); break;
        case 2: BansTab(h); break;
        case 3: LogTab(h); break;
        case 4: ChatTab(h); break;
        case 6: JoinsTab(h); break;
        case 7: SettingsTab(h); break;
        default: ServerTab(h); break;
    }
    GuiHistoryModal();
    GuiSettingEditModal();
}

// ---------------------------------------------------------------- report a rider: a window anyone can open (Home, Players, a player card)
struct ReportBox { bool want = false; int num = -1; std::string name; int reason = -1; } g_rep;
const char* const g_repFull[] = {"Cheating", "Riding the wrong way", "Crashing into others on purpose", "Blocking", "Abuse in the chat", "Cutting the track", "Other"};
void OpenReport(int num, const std::string& name) {
    g_rep.want = true; g_rep.num = num; g_rep.name = name; g_rep.reason = -1;
    if (num >= 0 && name.empty()) { std::lock_guard<std::mutex> lk(g_stateLock); for (auto& p : g_players) if (p.num == num) g_rep.name = p.name; }
    if (num >= 0 && g_rep.name.empty()) { std::lock_guard<std::mutex> lk(g_raceLock); for (auto& e : g_race.entries) if (e.num == num) g_rep.name = e.name; }
    { std::lock_guard<std::mutex> lk(g_typeLock); g_typeReport.clear(); }
    if (!g_menuOpen) g_menuOpen = true;
}
void GuiReportModal() {
    float S = G.S;
    if (g_rep.want) { ImGui::OpenPopup("##report"); g_rep.want = false; }
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x / 2, io.DisplaySize.y / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(620 * S, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(26 * S, 22 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 16 * S);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(20, 23, 31, 255));
    ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, IM_COL32(0, 0, 0, 120));
    if (ImGui::BeginPopupModal("##report", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 wp = ImGui::GetWindowPos(); float ww = ImGui::GetWindowWidth();
        dl->AddRectFilled(ImVec2(wp.x + 26 * S, wp.y), ImVec2(wp.x + ww - 26 * S, wp.y + 3 * S), K_BAD, 2 * S);
        ImVec2 p = ImGui::GetCursorScreenPos();
        dl->AddCircleFilled(ImVec2(p.x + 20 * S, p.y + 20 * S), 20 * S, Alpha(K_BAD, 0.16f), 32);
        if (G.icons) Icon(dl, IC_FLAG, ImVec2(p.x + 11 * S, p.y + 11 * S), K_BAD, 18 * S);
        DText(dl, F.title, 21 * S, ImVec2(p.x + 54 * S, p.y + 6 * S), K_TEXT, "Report a rider");
        ImGui::Dummy(ImVec2(1, 48 * S));
        float w = ImGui::GetContentRegionAvail().x;
        // who: everyone the manager lists, else the riders in the session
        std::vector<std::pair<int, std::string>> who;
        { std::lock_guard<std::mutex> lk(g_stateLock); for (auto& pl : g_players) who.push_back({pl.num, pl.name}); }
        if (who.empty()) { std::lock_guard<std::mutex> lk(g_raceLock); for (auto& e : g_race.entries) who.push_back({e.num, e.name}); }
        std::string me = Sess().rider;
        Caps("Who");
        if (g_rep.num >= 0 && !g_rep.name.empty()) {
            ImVec2 q = ImGui::GetCursorScreenPos();
            Avatar(dl, ImVec2(q.x + 18 * S, q.y + 18 * S), 16 * S, g_rep.name, K_BAD);
            DText(dl, F.bold, F.bold->FontSize, ImVec2(q.x + 44 * S, q.y + 7 * S), K_TEXT, "#" + std::to_string(g_rep.num) + "  " + g_rep.name);
            ImGui::SetCursorScreenPos(ImVec2(q.x + w - 110 * S, q.y));
            if (Btn("Change", ImVec2(110 * S, 34 * S), B_SUBTLE)) { g_rep.num = -1; g_rep.name.clear(); }
            ImGui::SetCursorScreenPos(ImVec2(q.x, q.y + 40 * S)); ImGui::Dummy(ImVec2(w, 0));
        } else {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(10, 12, 16, 255));
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10 * S);
            ImGui::BeginChild("##who", ImVec2(w, std::min(220 * S, 12 * S + who.size() * 38 * S)), 0);
            if (who.empty()) Txt("Nobody to report yet.", K_MUTED);
            for (auto& x : who) {
                if (x.second == me) continue;
                bool hot = false;
                ImGui::PushID(x.first);
                ImVec2 rp = ImGui::GetCursorScreenPos();
                if (RowButton("##w", ImVec2(Avail(), 34 * S), false, hot)) { g_rep.num = x.first; g_rep.name = x.second; }
                ImGui::PopID();
                DText(ImGui::GetWindowDrawList(), F.semi, F.semi->FontSize, ImVec2(rp.x + 12 * S, rp.y + 7 * S), K_TEXT, "#" + std::to_string(x.first) + "  " + x.second);
            }
            ImGui::EndChild(); ImGui::PopStyleVar(); ImGui::PopStyleColor();
        }
        Gap(2);
        Caps("What happened");
        static const std::vector<std::string> shortNames = {"Cheating", "Wrong way", "Wrecking", "Blocking", "Chat abuse", "Cutting", "Other"};
        int k = PillFlow(shortNames, g_rep.reason, K_BAD);
        if (k >= 0) g_rep.reason = k;
        Gap(2);
        std::string details; { std::lock_guard<std::mutex> lk(g_typeLock); details = g_typeReport; }
        GField(CAP_REPORT, details, "Details, optional (lap, corner, what they said)", w);
        if (g_capture == CAP_REPORT) g_submit = false;
        Gap(6);
        Txt("Your name goes with the report. False reports can get you warned.", K_DIM, F.sm, w);
        Gap(4);
        float bw = (w - 10 * S) / 2;
        bool can = g_rep.num >= 0 && g_rep.reason >= 0 && Srv().mxb;
        if (Btn("Cancel", ImVec2(bw, 42 * S), B_NORMAL) || (ImGui::IsKeyPressed(ImGuiKey_Escape) && g_capture == CAP_NONE)) { g_capture = CAP_NONE; ImGui::CloseCurrentPopup(); g_escEatenAt = GetTickCount(); }
        ImGui::SameLine(0, 10 * S);
        if (Btn("Send report", ImVec2(bw, 42 * S), B_DANGER, can, IC_SEND)) {
            std::string reason = g_repFull[g_rep.reason];
            std::string d = Trim(details);
            Ask("report", {{"num", std::to_string(g_rep.num)}, {"name", g_rep.name}, {"reason", d.empty() ? reason : reason + ": " + d}});
            Log("report: #%d %s (%s)", g_rep.num, g_rep.name.c_str(), reason.c_str());
            { std::lock_guard<std::mutex> lk(g_typeLock); g_typeReport.clear(); }
            g_capture = CAP_NONE;
            ImGui::CloseCurrentPopup();
        }
        if (!Srv().mxb) Txt("This server doesn't run the MXB Server Manager, so reports can't reach its staff.", K_WARN, F.sm, w);
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(2); ImGui::PopStyleVar(2);
}
