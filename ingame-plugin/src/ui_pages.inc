// ================================================================ ImGui menu: the window, the sidebar and every page

const char* const g_pageIcons[P_GCOUNT] = { IC_HOME, IC_PEOPLE, IC_GLOBE, IC_TILES, IC_LINK, IC_GEAR, IC_SHIELD, IC_TIMER, "\xEE\xA2\xBD" };
const char* const g_pageNames[P_GCOUNT] = { "Home", "Players", "Server", "Widgets", "Discord", "Settings", "Admin", "Riding", "Messages" };
const int g_pageOrder[] = { P_HOME, P_RIDING, P_PLAYERS, P_MESSAGES, P_SERVER, P_WIDGETS, P_DISCORD, P_SETTINGS, P_ADMIN };
const int g_pageOrderN = 9;
// in ui_admin.inc / ui_extra.inc
bool g_testScrollEnd = false; void GuiPadSettings(); void GPageAdmin(); void GPageRiders(); void GPageRiding(); void GPageMessages(); int PmUnread(); void OpenPm(int num, const std::string& name); void BellButton(float size); void LookCard(); void DiagnosticsCard(); void LayoutsCard();
void GuiConfirm(); bool ModalOpen(); void WidgetRowsCard(); ImU32 HexCol(const std::string& h, ImU32 def); struct StaffCount; int StaffOnlineCount(); void OpenReport(int num, const std::string& name); void GuiReportModal(); void Tip(const char* text); bool IsFriend(const std::string& n);
ImVec2 g_menuOff(0, 0); bool g_menuOffLoaded = false;

AdminState AdminNow() { std::lock_guard<std::mutex> lk(g_stateLock); return g_admin; }
bool MsgShowing(const AdminState& a) { return !a.msg.empty() && GetTickCount() - a.msgAt < 8000; }
void MsgLine(const AdminState& a) { if (MsgShowing(a)) Txt(a.msg, a.msgBad ? K_BAD : K_GOOD, F.semi); }
std::string Speed(float ms) { return ms > 0 ? std::to_string((int)(ms * (g_wMph ? 2.23694f : 3.6f) + 0.5f)) + (g_wMph ? " mph" : " km/h") : "-"; }
std::string Clock() { SYSTEMTIME t; GetLocalTime(&t); char c[16]; sprintf_s(c, "%02d:%02d", t.wHour, t.wMinute); return c; }

// words wrapped to a pixel width
std::vector<std::string> WrapPx(ImFont* f, const std::string& t, float maxW, float size = 0) {
    std::vector<std::string> out; std::string line, word;
    auto flush = [&]() {
        if (word.empty()) return;
        std::string tryLine = line.empty() ? word : line + " " + word;
        if (!line.empty() && TextSz(f, tryLine, size).x > maxW) { out.push_back(line); line = word; } else line = tryLine;
        word.clear();
    };
    for (char c : t) { if (c == ' ' || c == '\n') { flush(); if (c == '\n') { out.push_back(line); line.clear(); } } else word += c; }
    flush(); if (!line.empty()) out.push_back(line);
    return out;
}
void CenterText(const std::string& t, ImU32 c, ImFont* f, float width) {
    ImVec2 p = ImGui::GetCursorScreenPos(); ImDrawList* dl = ImGui::GetWindowDrawList();
    float y = p.y;
    for (auto& l : WrapPx(f, t, width - 8 * G.S)) { DText(dl, f, f->FontSize, ImVec2(p.x + width / 2, y), c, l, 1); y += f->FontSize * 1.3f; }
    ImGui::Dummy(ImVec2(width, y - p.y));
}

// an empty state: an icon in a circle, a title and a line of help, in the middle of the space left
void Empty(const char* icon, const std::string& title, const std::string& text) {
    float S = G.S, w = Avail(), h = std::max(ImGui::GetContentRegionAvail().y, 200 * S);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), K_CARD, 14 * S);
    dl->AddRect(p, ImVec2(p.x + w, p.y + h), K_LINE, 14 * S);
    float cy = p.y + h * 0.36f;
    dl->AddCircleFilled(ImVec2(p.x + w / 2, cy), 34 * S, Alpha(K_ACCENT, 0.12f), 48);
    dl->AddCircle(ImVec2(p.x + w / 2, cy), 34 * S, Alpha(K_ACCENT, 0.35f), 48, 1.5f * S);
    if (G.icons) Icon(dl, icon, ImVec2(p.x + w / 2 - F.icon->FontSize * 0.75f, cy - F.icon->FontSize * 0.75f), K_ACCENT, F.icon->FontSize * 1.5f);
    DText(dl, F.title, F.title->FontSize * 0.8f, ImVec2(p.x + w / 2, cy + 52 * S), K_TEXT, title, 1);
    float y = cy + 90 * S;
    for (auto& l : WrapPx(F.body, text, std::min(w - 80 * S, 560 * S))) { DText(dl, F.body, F.body->FontSize, ImVec2(p.x + w / 2, y), K_MUTED, l, 1); y += 22 * S; }
    ImGui::Dummy(ImVec2(w, h));
}

// a pill you can pick (reasons)
float PillW(const std::string& t) { return TextSz(F.semi, t).x * 0.92f + 26 * G.S; }
bool Pill(const std::string& t, bool sel, ImU32 col = K_ACCENT) {
    float S = G.S; ImVec2 sz(PillW(t), 32 * S);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::PushID(t.c_str());
    bool pressed = ImGui::InvisibleButton("##p", sz);
    bool hot = ImGui::IsItemHovered();
    ImGui::PopID();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 q(p.x + sz.x, p.y + sz.y);
    dl->AddRectFilled(p, q, sel ? Alpha(col, 0.18f) : hot ? K_CARD3 : K_CARD2, sz.y / 2);
    dl->AddRect(p, q, sel ? Alpha(col, 0.75f) : K_LINE, sz.y / 2, 0, sel ? 1.4f * S : 1);
    DText(dl, F.semi, F.semi->FontSize * 0.92f, ImVec2(p.x + sz.x / 2, p.y + (sz.y - F.semi->FontSize * 0.92f) / 2 - 1 * S), sel ? Lighten(col, 0.2f) : K_TEXT, t, 1);
    return pressed;
}
// lays pills out in lines; returns the clicked index or -1
int PillFlow(const std::vector<std::string>& items, int sel, ImU32 col = K_ACCENT) {
    float lineW = Avail(), used = 0, gap = 8 * G.S; int clicked = -1;
    for (size_t i = 0; i < items.size(); i++) {
        float w = PillW(items[i]);
        if (i > 0) { if (used + gap + w <= lineW) { ImGui::SameLine(0, gap); used += gap + w; } else used = w; } else used = w;
        if (Pill(items[i], sel == (int)i, col)) clicked = (int)i;
    }
    return clicked;
}

// a round icon button (close, copy)
bool IconBtn(const char* id, const char* icon, const char* fallback, float size, ImU32 col = K_MUTED) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool pressed = ImGui::InvisibleButton(id, ImVec2(size, size));
    bool hot = ImGui::IsItemHovered();
    float h = Anim(ImGui::GetID(id), hot ? 1.0f : 0.0f, 18);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 c(p.x + size / 2, p.y + size / 2);
    dl->AddCircleFilled(c, size / 2, Mix(K_CARD2, K_CARD3, h), 32);
    if (G.icons) { float is = F.icon->FontSize * 0.8f; Icon(dl, icon, ImVec2(c.x - is / 2, c.y - is / 2), Mix(col, K_TEXT, h), is); }
    else DText(dl, F.bold, F.bold->FontSize, ImVec2(c.x, c.y - F.bold->FontSize / 2), Mix(col, K_TEXT, h), fallback, 1);
    Rec(fallback, p, ImVec2(p.x + size, p.y + size));
    return pressed;
}

// ---------------------------------------------------------------- shared pieces: the online list and player cards
int g_listSort = 0;   // 0 name, 1 time online, 2 warnings (staff)
void GuiPlayerList(ImVec2 size, bool staff = false) {
    float S = G.S;
    std::vector<PlayerRow> rows; DWORD at;
    { std::lock_guard<std::mutex> lk(g_stateLock); rows = g_players; at = g_playersAt; }
    std::string me = Sess().rider;
    size_t total = rows.size();
    std::string q; { std::lock_guard<std::mutex> lk(g_typeLock); q = g_typeSearch; }
    std::string ql = Upper(Trim(q));
    if (!ql.empty()) rows.erase(std::remove_if(rows.begin(), rows.end(), [&](const PlayerRow& p) { return Upper(p.name).find(ql) == std::string::npos && std::to_string(p.num) != ql; }), rows.end());
    int sortBy = staff ? g_listSort : std::min(g_listSort, 1);
    std::stable_sort(rows.begin(), rows.end(), [&](const PlayerRow& a, const PlayerRow& b) {
        if (sortBy == 2 && a.warns != b.warns) return a.warns > b.warns;
        if (sortBy == 1 && a.mins != b.mins) return a.mins > b.mins;
        bool fa = IsFriend(a.name), fb = IsFriend(b.name); if (fa != fb) return fa;
        return _stricmp(a.name.c_str(), b.name.c_str()) < 0;
    });
    CardBegin("##plist", size, nullptr, K_ACCENT);
    ImVec2 hp = ImGui::GetCursorScreenPos();
    Caps("Online now");
    ImDrawList* dl = ImGui::GetWindowDrawList();
    std::string n = std::to_string(total);
    ChipAt(dl, ImVec2(hp.x + Avail() - TextSz(F.smB, n).x - 20 * S, hp.y - 4 * S), n, K_ACCENT);
    Gap(2);
    GField(CAP_SEARCH, q, "Search riders", Avail());
    {
        std::vector<std::string> sorts = {"A-Z", "Time"}; if (staff) sorts.push_back("Warnings");
        int k = Segmented("##sort", sorts, sortBy, Avail());
        if (k >= 0) g_listSort = k;
    }
    Gap(2);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 6 * S));
    ImGui::BeginChild("##rows", ImVec2(0, ImGui::GetContentRegionAvail().y - 26 * S), 0);
    if (rows.empty()) { Gap(10); Txt(!ql.empty() && total ? "Nobody matches that search." : at ? "Nobody online." : "Loading...", K_MUTED); }
    for (size_t i = 0; i < rows.size(); i++) {
        auto& p = rows[i];
        bool sel = p.num == g_selNum && p.name == g_selName, hot = false;
        ImGui::PushID((int)i);
        ImVec2 rp = ImGui::GetCursorScreenPos();
        float rw = Avail(), rh = 48 * S;
        if (RowButton("##r", ImVec2(rw, rh), sel, hot)) Select(p.num, p.name);
        ImGui::PopID();
        ImDrawList* rl = ImGui::GetWindowDrawList();
        ImU32 ac = p.name == me ? K_ACCENT : p.spec ? K_DIM : K_BLUE;
        Avatar(rl, ImVec2(rp.x + 26 * S, rp.y + rh / 2), 15 * S, p.name, ac);
        if (p.plugin) { rl->AddCircleFilled(ImVec2(rp.x + 37 * S, rp.y + rh / 2 + 11 * S), 5 * S, K_CARD2, 12); rl->AddCircleFilled(ImVec2(rp.x + 37 * S, rp.y + rh / 2 + 11 * S), 3.5f * S, K_ACCENT, 12); }
        DText(rl, p.name == me ? F.bold : F.semi, F.semi->FontSize, ImVec2(rp.x + 52 * S, rp.y + 7 * S), p.spec ? K_MUTED : K_TEXT, p.name, 0, rw - 130 * S);
        DText(rl, F.sm, F.sm->FontSize, ImVec2(rp.x + 52 * S, rp.y + 27 * S), sel ? K_ACCENT2 : K_DIM, "#" + std::to_string(p.num) + (p.name == me ? "  -  you" : ""), 0);
        if (staff && p.warns > 0) { std::string wt = std::to_string(p.warns) + (p.warns == 1 ? " warning" : " warnings"); ChipAt(rl, ImVec2(rp.x + rw - TextSz(F.smB, wt).x - 34 * S, rp.y + 13 * S), wt, K_WARN); }
        else DText(rl, F.semi, F.sm->FontSize, ImVec2(rp.x + rw - 14 * S, rp.y + 16 * S), p.spec ? K_DIM : K_MUTED, p.spec ? "Spectating" : std::to_string(p.mins) + " min", 2);
        if (IsFriend(p.name) && G.icons) Icon(rl, "\xEE\x9C\xB5", ImVec2(rp.x + 38 * S, rp.y + 4 * S), K_WARN, 11 * S);
        {   float nx = rp.x + 52 * S + std::min(TextSz(p.name == me ? F.bold : F.semi, p.name).x, rw - 130 * S) + 8 * S;
            if (!p.tag.empty()) nx += ChipAt(rl, ImVec2(nx, rp.y + 5 * S), p.tag, HexCol(p.color, K_WARN), true) + 4 * S;
            }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(); ImGui::PopStyleColor();
    ImVec2 fp = ImGui::GetCursorScreenPos();
    dl = ImGui::GetWindowDrawList();
    dl->AddCircleFilled(ImVec2(fp.x + 5 * S, fp.y + 9 * S), 3.5f * S, K_ACCENT, 12);
    DText(dl, F.sm, F.sm->FontSize, ImVec2(fp.x + 15 * S, fp.y + 1 * S), K_DIM, "Has the MXB plugin");
    ImGui::Dummy(ImVec2(1, 18 * S));
    CardEnd();
}

void GuiActionButtons(const std::string& reason, bool can);

void GuiReportBox(const Card& c) {
    float S = G.S;
    AdminState a = AdminNow();
    Txt("Something wrong? Tell the server's staff.", K_MUTED, F.sm);
    if (Btn("Report " + Cut(c.name, 24), ImVec2(0, 36 * S), B_DANGER, true, IC_FLAG)) OpenReport(c.num, c.name);
    {   bool can = false; std::string me; { std::lock_guard<std::mutex> lk(g_sessionLock); me = g_session.rider; }
        { std::lock_guard<std::mutex> lk(g_stateLock); for (auto& p : g_players) if (p.num == c.num && p.pmok) can = true; }
        if (Srv().pm == 1 && c.name != me) {
            ImGui::SameLine(0, 8 * S);
            if (Btn("Message", ImVec2(130 * S, 36 * S), B_NORMAL, can, "\xEE\xA2\xBD")) OpenPm(c.num, c.name);
            Tip(can ? "A private chat: only the two of you see it." : "They need the MXB plugin, with private messages on.");
        }
        if (!Token().empty()) {
            ImGui::SameLine(0, 8 * S);
            if (Btn("Watch", ImVec2(110 * S, 36 * S), B_NORMAL, true)) WatchRider(c.num, c.name);
            Tip("Spectate them. Nobody is told who you watch.");
        }
    }
    if (MsgShowing(a)) { ImGui::SameLine(0, 12 * S); ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 8 * S); MsgLine(a); }
}

// a player card (yours on Home, anyone's on Players)
int g_lapScope = 0;   // card laps: 0 this server, 1 all servers
void GuiCard(const Card& c, ImVec2 size, bool actions) {
    float S = G.S;
    CardBegin("##card", size, nullptr, c.you ? K_ACCENT : K_BLUE);
    if (c.num < 0 && c.name.empty()) { CardEnd(); return; }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImU32 col = c.you ? K_ACCENT : K_BLUE;
    Avatar(dl, ImVec2(p.x + 30 * S, p.y + 30 * S), 30 * S, c.name, col);
    DText(dl, F.title, F.title->FontSize, ImVec2(p.x + 76 * S, p.y + 2 * S), K_TEXT, c.name, 0, Avail() - 80 * S);
    float cx = p.x + 76 * S, cy = p.y + 36 * S;
    if (c.num > 0) cx += ChipAt(dl, ImVec2(cx, cy), "#" + std::to_string(c.num), K_MUTED) + 6 * S;
    if (c.you) cx += ChipAt(dl, ImVec2(cx, cy), "You", K_ACCENT) + 6 * S;
    if (c.plugin) cx += ChipAt(dl, ImVec2(cx, cy), "MXB plugin", K_GOOD, true) + 6 * S;
    if (c.admin) cx += ChipAt(dl, ImVec2(cx, cy), "Admin view", K_WARN) + 6 * S;
    ImGui::Dummy(ImVec2(1, 66 * S));
    Divider();
    bool admin = !Token().empty();
    float foot = actions && !c.you ? (admin ? 118 * S : (g_reportOpen ? 150 * S : 84 * S)) : 0;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, 0);
    ImGui::BeginChild("##rows", ImVec2(0, ImGui::GetContentRegionAvail().y - foot), 0);
    if (!c.error.empty()) Txt(c.error, K_BAD);
    else if (c.rows.empty()) {
        if (c.loading) { ImVec2 sp = ImGui::GetCursorScreenPos(); Spinner(ImGui::GetWindowDrawList(), ImVec2(sp.x + 10 * S, sp.y + 10 * S), 8 * S, K_ACCENT); ImGui::Dummy(ImVec2(24 * S, 20 * S)); ImGui::SameLine(); Txt("Loading...", K_MUTED); }
        else Txt("-", K_MUTED);
    } else {
        float lw = 130 * S;
        for (auto& r : c.rows) {
            float y0 = ImGui::GetCursorPosY();
            Txt(r.first, K_MUTED, F.sm);
            ImGui::SameLine(lw); ImGui::SetCursorPosY(y0 - 1 * S);
            TxtWrap(r.second, K_TEXT, F.semi, Avail());
        }
        if (!c.history.empty()) {
            Gap(6); Caps("Recent"); Gap(2);
            for (auto& h : c.history) {
                std::vector<std::string> part; size_t p0 = 0;
                for (;;) { size_t b = h.find('|', p0); part.push_back(h.substr(p0, b == std::string::npos ? std::string::npos : b - p0)); if (b == std::string::npos) break; p0 = b + 1; }
                while (part.size() < 4) part.push_back("");
                ImU32 hc = part[1].rfind("ban", 0) == 0 ? K_BAD : part[1] == "kick" || part[1] == "warn" ? K_WARN : K_MUTED;
                ImVec2 hp = ImGui::GetCursorScreenPos(); ImDrawList* hl = ImGui::GetWindowDrawList();
                DText(hl, F.sm, F.sm->FontSize, ImVec2(hp.x, hp.y + 4 * S), K_DIM, part[0]);
                float chipX = hp.x + 92 * S;
                float cw = ChipAt(hl, ImVec2(chipX, hp.y), part[1].empty() ? "-" : part[1], hc);
                DText(hl, F.body, F.body->FontSize, ImVec2(chipX + cw + 10 * S, hp.y + 1 * S), K_TEXT, part[2].empty() ? "no reason" : part[2], 0, Avail() - (chipX + cw + 10 * S - hp.x));
                ImGui::Dummy(ImVec2(1, 26 * S));
            }
        }
        // tracks and laps (from the MXB plugin): this server's, or every server's. Everyone's own card shows their own all-server history
        // (read from their PC); other riders' all-server history is only there if they chose to share it.
        Gap(6); Caps("Tracks and laps"); Gap(2);
        int k = Segmented("##lapscope", {"This server", "All servers"}, g_lapScope, 300 * S);
        if (k >= 0) g_lapScope = k;
        Gap(2);
        auto split = [](const std::string& l, size_t minParts) { std::vector<std::string> part; size_t p0 = 0;
            for (;;) { size_t b = l.find('|', p0); part.push_back(l.substr(p0, b == std::string::npos ? std::string::npos : b - p0)); if (b == std::string::npos) break; p0 = b + 1; }
            while (part.size() < minParts) part.push_back(""); return part; };
        std::vector<std::vector<std::string>> lapRows, resRows;   // laps: kind|track|laps|best|server|date; results: server|track|session|pos|of|best|date
        if (g_lapScope == 1 && c.you) {
            for (auto& r : RideRows(30)) { auto q = split(r, 5); lapRows.push_back({"a", q[1], q[2], q[3], q[0], q[4]}); }
            for (auto& r : ResultRows(8)) resRows.push_back(split(r, 7));
        } else {
            std::string want = g_lapScope == 1 ? "a" : "h";
            for (auto& l : c.laps) { auto q = split(l, 6); if (q[0] == want) lapRows.push_back(q); }
            if (g_lapScope == 1) for (auto& r : c.res) resRows.push_back(split(r, 7));
            else for (auto& r : c.resHere) { auto q = split(r, 6); resRows.push_back({"", q[0], q[1], q[2], q[3], q[4], q[5]}); }   // track|session|pos|of|best|date
        }
        for (auto& part : lapRows) {
            int laps = atoi(part[2].c_str()), best = atoi(part[3].c_str());
            ImVec2 lp = ImGui::GetCursorScreenPos(); ImDrawList* ll = ImGui::GetWindowDrawList();
            float aw = Avail();
            DText(ll, F.semi, F.semi->FontSize, lp, K_TEXT, part[1], 0, aw * 0.5f);
            std::string right = std::to_string(laps) + (laps == 1 ? " lap" : " laps") + "   best " + (best > 0 ? FmtLap(best) : std::string("-"));
            DText(ll, F.body, F.body->FontSize, ImVec2(lp.x + aw * 0.52f, lp.y), K_ACCENT2, right, 0, aw * 0.48f);
            if (g_lapScope == 1) DText(ll, F.sm, F.sm->FontSize, ImVec2(lp.x, lp.y + 20 * S), K_DIM, part[4] + (part[5].empty() ? "" : "   " + part[5]), 0, aw);
            ImGui::Dummy(ImVec2(1, (g_lapScope == 1 ? 40 : 24) * S));
        }
        if (lapRows.empty()) {
            bool noPl = !c.you && (c.noLaps || (!c.plugin && c.laps.empty()));
            std::string msg = g_lapScope == 1 && !c.you && c.allPrivate ? "They keep their all-server stats private" : noPl ? "No data: they don't have the MXB plugin" : "No data yet";
            Txt(msg, K_MUTED, F.sm);
        }
        if (g_lapScope == 0 || c.you || !c.allPrivate) {
            Gap(6); Caps("Race results"); Gap(2);
            for (auto& q : resRows) {
                int pos = atoi(q[3].c_str()), of = atoi(q[4].c_str()), best = atoi(q[5].c_str());
                ImVec2 lp = ImGui::GetCursorScreenPos(); ImDrawList* ll = ImGui::GetWindowDrawList(); float aw = Avail();
                DText(ll, F.semi, F.semi->FontSize, lp, K_TEXT, q[1], 0, aw * 0.5f);
                std::string right = "P" + std::to_string(pos) + " of " + std::to_string(of) + "   best " + (best > 0 ? FmtLap(best) : std::string("-"));
                DText(ll, F.body, F.body->FontSize, ImVec2(lp.x + aw * 0.52f, lp.y), K_ACCENT2, right, 0, aw * 0.48f);
                DText(ll, F.sm, F.sm->FontSize, ImVec2(lp.x, lp.y + 20 * S), K_DIM, q[2] + (q[0].empty() ? "" : "   " + q[0]) + (q[6].empty() ? "" : "   " + q[6]), 0, aw);
                ImGui::Dummy(ImVec2(1, 40 * S));
            }
            if (resRows.empty()) Txt(!c.you && g_lapScope == 0 && (c.noLaps || (!c.plugin && c.laps.empty())) ? "No data: they don't have the MXB plugin" : "No race results yet", K_MUTED, F.sm);
            if (c.you && g_lapScope == 1) { Gap(4); TxtWrap(g_shareAll ? "Other riders can see this because \"Share my all-server stats\" is on in Settings." : "Only you can see this. Turn on \"Share my all-server stats\" in Settings to let other riders see it.", K_DIM, F.sm); }
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    if (actions && !c.you) {
        Divider();
        if (!admin) GuiReportBox(c);
        else {
            std::string reason = CurrentReason();
            Txt("Reason: " + (reason.empty() ? std::string("none (pick one on the Admin page)") : reason), reason.empty() ? K_MUTED : K_TEXT, F.sm, Avail());
            bool online = false;
            { std::lock_guard<std::mutex> lk(g_stateLock); for (auto& pl : g_players) if (pl.num == g_selNum && pl.name == g_selName) online = true; }
            GuiActionButtons(reason, online);
            MsgLine(AdminNow());
        }
    }
    CardEnd();
}

// ---------------------------------------------------------------- pages
void GPageHome() {
    float S = G.S, w = Avail(), gap = 12 * S;
    Session s = Sess(); ServerInfo srv = Srv();
    // hero
    ImVec2 p = ImGui::GetCursorScreenPos();
    float h = 120 * S;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 q(p.x + w, p.y + h);
    GradRect(dl, p, q, Mix(K_CARD, K_ACCENT, 0.32f), Mix(K_CARD, IM_COL32(30, 36, 60, 255), 0.6f), 14 * S);
    dl->PushClipRect(p, q, true);
    dl->AddCircleFilled(ImVec2(q.x - 170 * S, p.y + h * 0.5f), h * 0.95f, Alpha(K_WHITE, 0.035f), 64);
    dl->AddCircleFilled(ImVec2(q.x - 95 * S, p.y + h * 0.1f), h * 0.6f, Alpha(K_ACCENT, 0.10f), 64);
    dl->PopClipRect();
    dl->AddRect(p, q, Alpha(K_WHITE, 0.07f), 14 * S);
    DText(dl, F.sm, F.sm->FontSize, ImVec2(p.x + 24 * S, p.y + 18 * S), Alpha(K_WHITE, 0.7f), "WELCOME BACK");
    DText(dl, F.huge, 34 * S, ImVec2(p.x + 24 * S, p.y + 36 * S), K_WHITE, s.rider.empty() ? std::string("Rider") : s.rider, 0, w * 0.6f);
    std::string sub = s.online ? (srv.server.empty() ? s.server : srv.server) + "   /   " + s.track : "Testing offline   /   " + s.track;
    DText(dl, F.body, F.body->FontSize, ImVec2(p.x + 24 * S, p.y + 82 * S), Alpha(K_WHITE, 0.75f), sub, 0, w * 0.62f);
    DText(dl, F.huge, 40 * S, ImVec2(q.x - 26 * S, p.y + 26 * S), K_WHITE, Clock(), 2);
    { SYSTEMTIME t; GetLocalTime(&t); static const char* days[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
      static const char* mon[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
      DText(dl, F.sm, F.sm->FontSize, ImVec2(q.x - 26 * S, p.y + 80 * S), Alpha(K_WHITE, 0.7f), std::string(days[t.wDayOfWeek % 7]) + ", " + std::to_string(t.wDay) + " " + mon[(t.wMonth + 11) % 12], 2); }
    ImGui::Dummy(ImVec2(w, h));
    // tiles
    float tw = (w - 3 * gap) / 4, th = 78 * S;
    bool info = srv.mxb && HaveInfo();
    if (info) {
        std::string sess = InfoGet("session");
        GTile("t1", ImVec2(tw, th), "Players", PlayersText(), K_GOOD, IC_PEOPLE); ImGui::SameLine(0, gap);
        GTile("t2", ImVec2(tw, th), "Session", sess.empty() ? "Waiting" : sess, K_BLUE, IC_TIMER); ImGui::SameLine(0, gap);
        GTile("t3", ImVec2(tw, th), "Track", InfoGet("track"), K_TEXT, IC_PIN); ImGui::SameLine(0, gap);
        GTile("t4", ImVec2(tw, th), "Server uptime", InfoGet("uptime"), K_TEXT, IC_REFRESH);
    } else {
        GTile("t1", ImVec2(tw, th), "Bike", s.bike); ImGui::SameLine(0, gap);
        GTile("t2", ImVec2(tw, th), "Track", s.track, K_TEXT, IC_PIN); ImGui::SameLine(0, gap);
        GTile("t3", ImVec2(tw, th), "Mode", s.online ? "Online" : "Offline", s.online ? K_GOOD : K_TEXT, IC_GLOBE); ImGui::SameLine(0, gap);
        GTile("t4", ImVec2(tw, th), "Time", Clock(), K_TEXT, IC_TIMER);
    }
    // your card | quick actions
    float hh = std::max(ImGui::GetContentRegionAvail().y, 300 * S), lw = (w - gap) * 0.58f, rw = w - gap - lw;
    Card mine; { std::lock_guard<std::mutex> lk(g_stateLock); mine = g_myCard; }
    if (srv.mxb) {
        if (!g_myCardAsked || GetTickCount() - g_myCardAsked > 15000) { Ask("card", {{"num", "me"}, {"token", Token()}}); g_myCardAsked = GetTickCount(); }
        if (mine.name.empty()) { mine.name = s.rider; mine.you = true; mine.loading = true; }
        GuiCard(mine, ImVec2(lw, hh), false);
    } else {
        CardBegin("##you", ImVec2(lw, hh), "You", K_ACCENT);
        auto row = [&](const char* k, const std::string& v) { float y0 = ImGui::GetCursorPosY(); Txt(k, K_MUTED, F.sm); ImGui::SameLine(110 * S); ImGui::SetCursorPosY(y0 - 1 * S); Txt(v.empty() ? "-" : v, K_TEXT, F.semi, Avail()); };
        row("Rider", s.rider); row("Bike", s.bike); row("Track", s.track); row("GUID", s.guid);
        Gap(6); Divider();
        TxtWrap(!s.online ? "Join a server running the MXB Server Manager for your player card, server stats, notices and admin tools."
               : srv.gaveUp ? "This server doesn't run the MXB Server Manager, so there's no player card here." : "Asking the server...", K_MUTED, F.body);
        CardEnd();
    }
    ImGui::SameLine(0, gap);
    CardBegin("##quick", ImVec2(rw, hh), "Quick actions");
    float bw = Avail(), bh = 40 * S;
    if (Btn("Copy my GUID", ImVec2(bw, bh), B_NORMAL, true, IC_COPY)) Note(s.guid.empty() ? "No GUID yet" : CopyText(s.guid) ? "GUID copied" : "Could not copy");
    std::string code = LinkCode(s.guid);
    if (Btn("Copy Discord link command", ImVec2(bw, bh), B_NORMAL, !code.empty(), IC_LINK)) Note(CopyText("/link code:" + code) ? "Command copied: paste it in the server's Discord" : "Could not copy");
    if (Btn("Who's online", ImVec2(bw, bh), B_NORMAL, srv.mxb, IC_PEOPLE)) g_page = P_PLAYERS;
    if (Btn("Server info", ImVec2(bw, bh), B_NORMAL, s.online, IC_GLOBE)) g_page = P_SERVER;
    if (Btn("Report a rider", ImVec2(bw, bh), B_DANGER, srv.mxb, IC_FLAG)) OpenReport(-1, "");
    if (!srv.mxb) Tip("Reports go to the server's staff through the MXB Server Manager, so this server needs it.");
    if (!srv.forced.empty() && Btn("This server's forced settings", ImVec2(bw, bh), B_WARN, true, IC_LOCK)) { g_menuOpen = false; g_popupUntil = GetTickCount() + 15000; }
    // this session's riding, at the bottom of the card
    float left = ImGui::GetContentRegionAvail().y;
    if (left > 92 * S) ImGui::Dummy(ImVec2(1, left - 92 * S));
    Divider();
    Caps("This session");
    Ride r; { std::lock_guard<std::mutex> lk(g_rideLock); r = g_ride; }
    ImVec2 sp = ImGui::GetCursorScreenPos(); ImDrawList* sl = ImGui::GetWindowDrawList();
    float cw = bw / 3;
    const std::pair<const char*, std::string> st[3] = { {"Laps", std::to_string(r.laps)}, {"Best lap", FmtLap(r.bestLap)}, {"Top speed", Speed(r.topSpeed)} };
    for (int i = 0; i < 3; i++) {
        DText(sl, F.sm, F.sm->FontSize, ImVec2(sp.x + i * cw, sp.y + 2 * S), K_MUTED, st[i].first);
        DText(sl, F.title, F.title->FontSize * 0.8f, ImVec2(sp.x + i * cw, sp.y + 20 * S), i == 1 && r.bestLap > 0 ? K_GOOD : K_TEXT, st[i].second, 0, cw - 8 * S);
    }
    ImGui::Dummy(ImVec2(bw, 46 * S));
    CardEnd();
}

void GPagePlayers() {
    float S = G.S, w = Avail(), gap = 12 * S;
    ServerInfo srv = Srv();
    static int view = 0;
    if (!srv.mxb) { GPageRiders(); return; }
    ImVec2 tp = ImGui::GetCursorScreenPos();
    int k = Segmented("##pview", {"On the server", "On track now"}, view, 360 * S);
    if (k >= 0) view = k;
    {   ImVec2 after = ImGui::GetCursorScreenPos();
        ImGui::SetCursorScreenPos(ImVec2(tp.x + w - 180 * S, tp.y));
        if (Btn("Report a rider", ImVec2(180 * S, 36 * S), B_DANGER, true, IC_FLAG)) OpenReport(-1, "");
        ImGui::SetCursorScreenPos(after); }
    if (view == 1) { GPageRiders(); return; }
    float h = ImGui::GetContentRegionAvail().y, lw = (w - gap) * 0.42f;
    GuiPlayerList(ImVec2(lw, h), !Token().empty());
    ImGui::SameLine(0, gap);
    Card c; { std::lock_guard<std::mutex> lk(g_stateLock); c = g_card; }
    if (g_selNum >= 0 && GetTickCount() - g_cardAsked > 6000) AskCard(g_selNum, g_selName);
    if (c.num < 0 && c.name.empty()) {
        ImGui::BeginGroup(); ImGui::PushID("pick");
        ImGui::BeginChild("##e", ImVec2(w - gap - lw, h), 0, ImGuiWindowFlags_NoBackground);
        Empty(IC_PEOPLE, "Pick a rider", "Click someone in the list to see their player card.");
        ImGui::EndChild(); ImGui::PopID(); ImGui::EndGroup();
    } else GuiCard(c, ImVec2(w - gap - lw, h), true);
}

void GPageServer() {
    float S = G.S, w = Avail(), gap = 12 * S;
    Session s = Sess(); ServerInfo srv = Srv();
    if (!s.online) { Empty(IC_GLOBE, "You're not on a server", "Join a server running the MXB Server Manager to see its info, rules and Discord here."); return; }
    if (!srv.mxb) {
        Empty(IC_GLOBE, srv.gaveUp ? "Nothing shared here" : "Asking the server...", srv.gaveUp ? "Couldn't reach an MXB Server Manager on this server. If it has one, its manager port isn't open to the internet: join with the server's playit address instead. Your own settings apply." : "Hang on a second.");
        return;
    }
    bool running = InfoGet("running") != "0";
    GChip(running ? "Online" : "Server stopped", running ? K_GOOD : K_BAD, true); ImGui::SameLine(0, 6 * S);
    GChip("MXB Server Manager " + srv.manager, K_ACCENT); ImGui::SameLine(0, 6 * S);
    std::string pp = InfoGet("plugin_players");
    if (!pp.empty()) { GChip(pp + " with the plugin", K_MUTED); ImGui::SameLine(0, 6 * S); }
    ImGui::NewLine();
    Gap(2);
    float tw = (w - 3 * gap) / 4, th = 74 * S;
    std::string spec = InfoGet("spectators");
    const std::pair<std::string, std::string> tiles[8] = {
        {"Players", PlayersText() + (spec.empty() || spec == "0" ? "" : " +" + spec)}, {"Session", InfoGet("session").empty() ? "Waiting" : InfoGet("session")},
        {"Track", InfoGet("track")}, {"Uptime", InfoGet("uptime")},
        {"Race", InfoGet("race")}, {"Practice", InfoGet("practice")}, {"Warmup", InfoGet("warmup")}, {"Weather", InfoGet("weather")} };
    const char* icons[8] = { IC_PEOPLE, IC_TIMER, IC_PIN, IC_REFRESH, IC_FLAG, IC_TIMER, IC_TIMER, IC_GLOBE };
    for (int i = 0; i < 8; i++) {
        if (i % 4) ImGui::SameLine(0, gap);
        GTile(tiles[i].first.c_str(), ImVec2(tw, th), tiles[i].first, tiles[i].second, i == 0 ? K_GOOD : i == 1 ? K_BLUE : K_TEXT, icons[i]);
    }
    float hh = std::max(ImGui::GetContentRegionAvail().y, 200 * S), cw = (w - gap) / 2;
    CardBegin("##join", ImVec2(cw, hh), "Join and community", K_BLUE);
    auto copyRow = [&](const char* label, const std::string& v, const char* done) {
        Txt(label, K_MUTED, F.sm);
        ImVec2 p = ImGui::GetCursorScreenPos(); float aw = Avail();
        ImGui::GetWindowDrawList()->AddRectFilled(p, ImVec2(p.x + aw, p.y + 42 * S), IM_COL32(10, 12, 16, 255), 9 * S);
        DText(ImGui::GetWindowDrawList(), F.semi, F.semi->FontSize, ImVec2(p.x + 14 * S, p.y + 11 * S), v.empty() ? K_DIM : K_TEXT, v.empty() ? "-" : v, 0, aw - 110 * S);
        if (!v.empty()) {
            ImGui::SetCursorScreenPos(ImVec2(p.x + aw - 86 * S, p.y + 5 * S));
            if (Btn(std::string("Copy##") + label, ImVec2(80 * S, 32 * S), B_NORMAL, true, IC_COPY)) Note(CopyText(v) ? done : "Could not copy");
        }
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + 50 * S));
    };
    copyRow("Address", InfoGet("address"), "Address copied");
    copyRow("Discord", InfoGet("discord"), "Discord invite copied");
    Gap(4);
    GChip(std::string("Notices ") + (srv.notices ? "on" : "off"), srv.notices ? K_GOOD : K_MUTED); ImGui::SameLine(0, 6 * S);
    GChip(std::string("In-game admin ") + (srv.admin ? "on" : "off"), srv.admin ? K_WARN : K_MUTED);
    std::string wl = InfoGet("warn_limit");
    if (!wl.empty()) { ImGui::SameLine(0, 6 * S); GChip(wl + " warnings = punishment", K_MUTED); }
    CardEnd();
    ImGui::SameLine(0, gap);
    CardBegin("##forced", ImVec2(cw, hh), "Forced on this server", K_ACCENT);
    if (srv.forced.empty()) TxtWrap("Nothing: your own settings apply.", K_MUTED);
    for (auto& kv : srv.forced) {
        const char* label = SettingLabel(kv.first);
        ImVec2 p = ImGui::GetCursorScreenPos(); float aw = Avail();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p, ImVec2(p.x + aw, p.y + 40 * S), K_CARD2, 9 * S);
        if (G.icons) Icon(dl, IC_LOCK, ImVec2(p.x + 12 * S, p.y + 11 * S), K_DIM, 15 * S);
        DText(dl, F.semi, F.semi->FontSize, ImVec2(p.x + 36 * S, p.y + 10 * S), K_TEXT, label ? label : kv.first, 0, aw - 120 * S);
        bool on = kv.second == "on";
        std::string v = on ? "On" : "Off";
        ChipAt(dl, ImVec2(p.x + aw - TextSz(F.smB, v).x - 32 * S, p.y + 9 * S), v, on ? K_GOOD : K_ACCENT);
        ImGui::Dummy(ImVec2(aw, 40 * S));
    }
    if (!srv.message.empty()) { Gap(4); TxtWrap(srv.message, K_MUTED); }
    CardEnd();
}

void GPageDiscord() {
    float S = G.S;
    Session s = Sess();
    std::string code = LinkCode(s.guid);
    if (code.empty()) { Empty(IC_LINK, "Link your Discord account", "Your GUID isn't known yet. Join a track first."); return; }
    CardBegin("##discord", ImVec2(0, ImGui::GetContentRegionAvail().y), nullptr, K_BLUE, true);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    dl->AddRectFilled(p, ImVec2(p.x + 44 * S, p.y + 44 * S), Alpha(K_BLUE, 0.16f), 12 * S);
    if (G.icons) Icon(dl, IC_LINK, ImVec2(p.x + 11 * S, p.y + 11 * S), K_BLUE, 22 * S);
    DText(dl, F.title, F.title->FontSize, ImVec2(p.x + 58 * S, p.y - 1 * S), K_TEXT, "Link your Discord account");
    DText(dl, F.body, F.body->FontSize, ImVec2(p.x + 58 * S, p.y + 28 * S), K_MUTED, "Your MX Bikes profile and the server's Discord, joined up.");
    ImGui::Dummy(ImVec2(1, 56 * S));
    Caps("Your link code");
    // the code, big, in a glowing box
    ImVec2 c0 = ImGui::GetCursorScreenPos(); float cw = Avail();
    std::string l1 = code, l2;
    if (TextSz(F.title, code).x > cw - 60 * S) { size_t cut = code.find('-', code.size() / 2); if (cut != std::string::npos) { l1 = code.substr(0, cut + 1); l2 = code.substr(cut + 1); } }
    float ch = l2.empty() ? 70 * S : 104 * S;
    dl->AddRectFilled(c0, ImVec2(c0.x + cw, c0.y + ch), IM_COL32(9, 13, 22, 255), 12 * S);
    dl->AddRect(c0, ImVec2(c0.x + cw, c0.y + ch), Alpha(K_BLUE, 0.45f), 12 * S, 0, 1.4f * S);
    dl->AddRect(ImVec2(c0.x - 3 * S, c0.y - 3 * S), ImVec2(c0.x + cw + 3 * S, c0.y + ch + 3 * S), Alpha(K_BLUE, 0.12f), 14 * S, 0, 3 * S);
    DText(dl, F.title, F.title->FontSize, ImVec2(c0.x + cw / 2, c0.y + 20 * S), Lighten(K_BLUE, 0.15f), l1, 1);
    if (!l2.empty()) DText(dl, F.title, F.title->FontSize, ImVec2(c0.x + cw / 2, c0.y + 56 * S), Lighten(K_BLUE, 0.15f), l2, 1);
    ImGui::Dummy(ImVec2(cw, ch + 4 * S));
    if (Btn("Copy code", ImVec2(170 * S, 42 * S), B_NORMAL, true, IC_COPY)) Note(CopyText(code) ? "Code copied" : "Could not copy");
    ImGui::SameLine(0, 10 * S);
    if (Btn("Copy /link command", ImVec2(230 * S, 42 * S), B_PRIMARY, true, IC_LINK)) Note(CopyText("/link code:" + code) ? "Command copied: paste it in the server's Discord" : "Could not copy");
    Gap(10);
    Caps("How it works");
    const char* steps[] = { "Copy the /link command above.", "In the server's Discord, paste it in any channel and send it.", "Join the server (or stay on it): that confirms it's really you." };
    for (int i = 0; i < 3; i++) {
        ImVec2 sp = ImGui::GetCursorScreenPos(); ImDrawList* sl = ImGui::GetWindowDrawList();
        sl->AddCircleFilled(ImVec2(sp.x + 15 * S, sp.y + 15 * S), 15 * S, Alpha(K_BLUE, 0.16f), 32);
        DText(sl, F.bold, F.bold->FontSize, ImVec2(sp.x + 15 * S, sp.y + 4 * S), K_BLUE, std::to_string(i + 1), 1);
        DText(sl, F.body, F.body->FontSize, ImVec2(sp.x + 44 * S, sp.y + 5 * S), K_TEXT, steps[i], 0, Avail() - 50 * S);
        ImGui::Dummy(ImVec2(1, 36 * S));
    }
    Gap(4);
    Txt("Works on servers whose Discord uses the MXB Server Manager bot. Only server admins can remove a link.", K_DIM, F.sm, Avail());
    CardEnd();
}

// a settings row: title, help and a status line on the left, a control on the right
template <class Fn> void SettingRow(const char* id, const std::string& title, const std::string& help, const std::string& sub, ImU32 subCol, float ctrlW, float ctrlH, Fn ctrl) {
    float S = G.S, w = Avail();
    ImGui::PushID(id);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::BeginGroup();
    Txt(title, K_TEXT, F.semi);
    if (!help.empty()) TxtWrap(help, K_MUTED, F.sm, w - ctrlW - 30 * S);
    if (!sub.empty()) Txt(sub, subCol, F.smB);
    ImGui::EndGroup();
    float rh = ImGui::GetItemRectSize().y;
    ImVec2 after = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(ImVec2(p.x + w - ctrlW, p.y + std::max(0.0f, (rh - ctrlH) / 2)));
    ctrl();
    ImGui::SetCursorScreenPos(after);
    ImGui::PopID();
    Gap(4); Divider();
}

void GPageSettings() {
    float S = G.S;
    ServerInfo srv = Srv();
    std::string who = srv.server.empty() ? std::string("this server") : Cut(srv.server, 30);
    CardBegin("##settings", ImVec2(0, ImGui::GetContentRegionAvail().y), "Your settings", K_ACCENT, true);
    int vk = g_menuVk;
    SettingRow("key", "Menu key", "The key that opens this menu. Pick one the game doesn't use.", "", 0, 150 * S, 38 * S, [&]() {
        if (Btn("<", ImVec2(38 * S, 38 * S), B_NORMAL, vk > VK_F1)) SaveMenuKey(vk - 1);
        ImGui::SameLine(0, 6 * S);
        ImVec2 kp = ImGui::GetCursorScreenPos(); ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(kp, ImVec2(kp.x + 62 * S, kp.y + 38 * S), K_CARD3, 8 * S);
        dl->AddRectFilled(ImVec2(kp.x, kp.y + 34 * S), ImVec2(kp.x + 62 * S, kp.y + 38 * S), IM_COL32(0, 0, 0, 90), 8 * S, ImDrawFlags_RoundCornersBottom);
        DText(dl, F.bold, F.bold->FontSize, ImVec2(kp.x + 31 * S, kp.y + 8 * S), K_TEXT, KeyName(vk), 1);
        ImGui::Dummy(ImVec2(62 * S, 38 * S)); ImGui::SameLine(0, 6 * S);
        if (Btn(">", ImVec2(38 * S, 38 * S), B_NORMAL, vk < VK_F12)) SaveMenuKey(vk + 1);
    });
    GuiPadSettings();
    for (int i = 0; i < NDEFS; i++) {
        Source src; bool on = Setting(g_defs[i].key, &src);
        bool locked = src == SRC_SERVER;
        std::string sub = locked ? "Locked: forced by " + who : src == SRC_PLAYER ? "Your choice" : src == SRC_HOST ? "This PC's default (MXB Server Manager)" : "Default";
        SettingRow(g_defs[i].key, g_defs[i].label, g_defs[i].help, sub, locked ? K_ACCENT : K_DIM, 64 * S, 24 * S, [&]() {
            if (Toggle(g_defs[i].key, on, !locked)) SaveSetting(g_defs[i].key, on ? 0 : 1);
        });
    }
    bool classic = _wcsicmp(IniGet(PlayerIni(), L"ui", L"renderer", L"imgui").c_str(), L"classic") == 0;
    SettingRow("style", "Menu style", "Modern draws this menu with Dear ImGui. Classic is the simple look from before.", "Changes after restarting MX Bikes", K_DIM, 240 * S, 34 * S, [&]() {
        int k = Segmented("##style", {"Modern", "Classic"}, classic ? 1 : 0, 240 * S);
        if (k >= 0 && (k == 1) != classic) {
            WritePrivateProfileStringW(L"ui", L"renderer", k == 1 ? L"classic" : nullptr, PlayerIni().c_str());
            Note(k == 1 ? "Classic menu after you restart MX Bikes" : "Modern menu kept"); Log("menu style: %s", k == 1 ? "classic" : "modern");
        }
    });
    Gap(4);
    if (Btn("Reset all to defaults", ImVec2(0, 36 * S), B_SUBTLE, true, IC_REFRESH)) {
        for (int i = 0; i < NDEFS; i++) WritePrivateProfileStringW(g_defs[i].sec, g_defs[i].ini, nullptr, PlayerIni().c_str());
        WritePrivateProfileStringW(L"menu", L"key", nullptr, PlayerIni().c_str());
        WritePrivateProfileStringW(L"menu", L"pad_combo", nullptr, PlayerIni().c_str());
        WritePrivateProfileStringW(L"menu", L"pad_layout", nullptr, PlayerIni().c_str());
        WritePrivateProfileStringW(L"privacy", L"share_all", nullptr, PlayerIni().c_str()); g_ridesDue = true; g_ridesForce = true;
        LoadPrefs(); Note("Back to the defaults"); Log("settings reset to defaults");
    }
    ImGui::SameLine(0, 14 * S); ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 9 * S);
    Txt("Saved on this PC. Servers can lock some while you're on them.", K_DIM, F.sm, Avail());
    Gap(8);
    LookCard();
    DiagnosticsCard();
    if (g_testScrollEnd) { g_testScrollEnd = false; ImGui::SetScrollY(ImGui::GetScrollMaxY() * 0.62f); }
    CardEnd();
}

void GPageWidgets() {
    float S = G.S;
    CardBegin("##widgets", ImVec2(0, ImGui::GetContentRegionAvail().y), nullptr, K_ACCENT, true);
    ImVec2 hp = ImGui::GetCursorScreenPos(); float w = Avail();
    Txt("On-track widgets", K_TEXT, F.title);
    Txt("Turn them on, size them here, or place them on screen.", K_MUTED, F.sm);
    ImVec2 after = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(ImVec2(hp.x + w - 260 * S, hp.y + 6 * S));
    if (Btn("Move and resize on screen", ImVec2(260 * S, 40 * S), B_PRIMARY, true, IC_MOVE)) {
        g_menuOpen = false; g_capture = CAP_NONE; g_wEdit = true; g_drag = Drag(); Log("widgets: edit mode on");
    }
    ImGui::SetCursorScreenPos(after); Gap(6); Divider();
    WidgetState ws[W_COUNT]; { std::lock_guard<std::mutex> lk(g_wLock); memcpy(ws, g_w, sizeof(ws)); }
    bool changed = false;
    const char* icons[W_COUNT] = { IC_GLOBE, IC_TIMER, IC_FLAG, IC_PEOPLE, IC_MOVE, IC_PIN, IC_TIMER, IC_PEOPLE, IC_TIMER, "\xEE\xA6\xB9", "\xEE\xA6\xB9" };
    for (int i = 0; i < W_COUNT; i++) {
        ImGui::PushID(i);
        ImVec2 p = ImGui::GetCursorScreenPos(); float rw = Avail(), rh = 50 * S;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImU32 ic = ws[i].on ? K_ACCENT : K_DIM;
        dl->AddRectFilled(ImVec2(p.x, p.y + 5 * S), ImVec2(p.x + 40 * S, p.y + 45 * S), Alpha(ic, 0.14f), 10 * S);
        if (G.icons) Icon(dl, icons[i], ImVec2(p.x + 11 * S, p.y + 16 * S), ic, 18 * S);
        DText(dl, F.semi, F.semi->FontSize, ImVec2(p.x + 54 * S, p.y + 6 * S), ws[i].on ? K_TEXT : K_MUTED, g_wdefs[i].name);
        DText(dl, F.sm, F.sm->FontSize, ImVec2(p.x + 54 * S, p.y + 28 * S), K_DIM, g_wdefs[i].help, 0, rw - 54 * S - 260 * S);
        // size stepper and switch
        float sx = p.x + rw - 250 * S;
        ImGui::SetCursorScreenPos(ImVec2(sx, p.y + 8 * S));
        if (Btn("-", ImVec2(34 * S, 34 * S), B_NORMAL, ws[i].on && ws[i].s > W_MIN + 0.01f)) { std::lock_guard<std::mutex> lk(g_wLock); g_w[i].s = std::max(W_MIN, g_w[i].s - 0.1f); ClampWidget(i, g_w[i]); changed = true; }
        DText(dl, F.bold, F.bold->FontSize, ImVec2(sx + 70 * S, p.y + 15 * S), ws[i].on ? K_TEXT : K_DIM, std::to_string((int)(ws[i].s * 100 + 0.5f)) + "%", 1);
        ImGui::SetCursorScreenPos(ImVec2(sx + 106 * S, p.y + 8 * S));
        if (Btn("+", ImVec2(34 * S, 34 * S), B_NORMAL, ws[i].on && ws[i].s < W_MAX - 0.01f)) { std::lock_guard<std::mutex> lk(g_wLock); g_w[i].s = std::min(W_MAX, g_w[i].s + 0.1f); ClampWidget(i, g_w[i]); changed = true; }
        ImGui::SetCursorScreenPos(ImVec2(p.x + rw - 52 * S, p.y + 13 * S));
        if (Toggle(g_wdefs[i].id, ws[i].on)) {
            { std::lock_guard<std::mutex> lk(g_wLock); g_w[i].on = !g_w[i].on; }
            changed = true; Log("widget %s %s", g_wdefs[i].id, ws[i].on ? "off" : "on");
        }
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + rh)); ImGui::Dummy(ImVec2(rw, 1));
        ImGui::PopID();
    }
    Gap(4); Divider();
    float ow = (w - 2 * 16 * S) / 3;
    ImGui::BeginGroup(); Txt("Speed in", K_MUTED, F.sm);
    int k = Segmented("##units", {"km/h", "mph"}, g_wMph ? 1 : 0, ow);
    if (k >= 0 && (k == 1) != g_wMph) { std::lock_guard<std::mutex> lk(g_wLock); g_wMph = k == 1; changed = true; }
    ImGui::EndGroup(); ImGui::SameLine(0, 16 * S);
    ImGui::BeginGroup(); Txt("Background", K_MUTED, F.sm);
    k = Segmented("##alpha", {"See-through", "Normal", "Solid"}, g_wAlpha, ow);
    if (k >= 0 && k != g_wAlpha) { std::lock_guard<std::mutex> lk(g_wLock); g_wAlpha = k; changed = true; }
    ImGui::EndGroup(); ImGui::SameLine(0, 16 * S);
    ImGui::BeginGroup(); Txt("Clock on the server widget", K_MUTED, F.sm); Gap(2);
    if (Toggle("clock", g_wClock)) { std::lock_guard<std::mutex> lk(g_wLock); g_wClock = !g_wClock; changed = true; }
    ImGui::EndGroup();
    Gap(8);
    if (Btn("Reset all widgets", ImVec2(0, 36 * S), B_SUBTLE, true, IC_REFRESH)) { ResetWidgets(true); Note("Widgets back to the defaults"); }
    ImGui::SameLine(0, 14 * S); ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 1 * S);
    TxtWrap("Some widgets only show when there's something to show: standings in online sessions, the map once the track is known.", K_DIM, F.sm, Avail());
    if (changed) SaveWidgets();
    Gap(8);
    WidgetRowsCard();
    LayoutsCard();
    CardEnd();
}

void GuiMenu() {
    float S = G.S;
    ImGuiIO& io = ImGui::GetIO();
    if (!g_menuOpen) { g_wantPlayers = false; G.menuT = 0; return; }
    if (GameInFront() && (GetAsyncKeyState(VK_ESCAPE) & 0x8000) && g_capture == CAP_NONE && GetTickCount() - g_escEatenAt > 600 && !ModalOpen()) {
        g_menuOpen = false; Log("menu closed (Esc)"); return;
    }
    Session s = Sess(); ServerInfo srv = Srv();
    g_wantPlayers = srv.mxb && (g_page == P_PLAYERS || g_page == P_ADMIN);
    G.menuT = std::min(1.0f, G.menuT + io.DeltaTime * 5.5f);
    float e = 1 - powf(1 - G.menuT, 3);
    if (g_page != G.lastPage) { G.lastPage = g_page; G.pageT = 0; }
    G.pageT = std::min(1.0f, G.pageT + io.DeltaTime * 6.5f);
    float pe = 1 - powf(1 - G.pageT, 3);
    // dim the game behind
    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    bg->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(4, 6, 10, (int)(150 * e)));
    float ww = std::min(1240 * S, G.uw * 0.94f), wh = std::min(800 * S, G.uh * 0.92f);
    if (!g_menuOffLoaded) {
        g_menuOffLoaded = true;
        g_menuOff.x = (float)_wtof(IniGet(PlayerIni(), L"ui", L"menux", L"0").c_str()); g_menuOff.y = (float)_wtof(IniGet(PlayerIni(), L"ui", L"menuy", L"0").c_str());
    }
    float mx = (G.uw - ww) / 2, my = (G.uh - wh) / 2;
    g_menuOff.x = std::min(mx / G.uw, std::max(-mx / G.uw, g_menuOff.x)); g_menuOff.y = std::min(my / G.uh, std::max(-my / G.uh, g_menuOff.y));
    ImVec2 wp(floorf(G.ox + mx + g_menuOff.x * G.uw), floorf(G.oy + my + g_menuOff.y * G.uh + (1 - e) * 26 * S));

    Shadow(bg, wp, ImVec2(wp.x + ww, wp.y + wh), 18 * S, 34 * S, 0.55f * e);
    ImGui::SetNextWindowPos(wp); ImGui::SetNextWindowSize(ImVec2(ww, wh));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 18 * S);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, K_BG);
    ImGui::Begin("##mxbmenu", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::PopStyleColor(); ImGui::PopStyleVar(2);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // sidebar
    float SW = 236 * S;
    dl->AddRectFilled(wp, ImVec2(wp.x + SW, wp.y + wh), K_SIDE, 18 * S, ImDrawFlags_RoundCornersLeft);
    dl->AddLine(ImVec2(wp.x + SW, wp.y), ImVec2(wp.x + SW, wp.y + wh), K_LINE, 1);
    ImVec2 lg(wp.x + 22 * S, wp.y + 24 * S);
    GradRect(dl, lg, ImVec2(lg.x + 42 * S, lg.y + 42 * S), K_ACCENT2, K_ACCENT, 11 * S, true);
    DText(dl, F.bold, 17 * S, ImVec2(lg.x + 21 * S, lg.y + 11 * S), K_WHITE, "MX", 1);
    DText(dl, F.bold, F.bold->FontSize * 1.08f, ImVec2(lg.x + 54 * S, lg.y + 2 * S), K_TEXT, "MXB Menu");
    DText(dl, F.sm, F.sm->FontSize, ImVec2(lg.x + 54 * S, lg.y + 23 * S), K_DIM, "In-game plugin v" PLUGIN_VERSION);
    float ny = wp.y + 96 * S;
    DText(dl, F.smB, F.smB->FontSize, ImVec2(wp.x + 24 * S, ny), K_DIM, "MENU");
    ny += 22 * S;
    std::string pcount = PlayersText();
    bool admin = !Token().empty();
    for (int oi = 0; oi < g_pageOrderN; oi++) {
        int i = g_pageOrder[oi];
        bool cur = g_page == i;
        ImVec2 a(wp.x + 12 * S, ny), b(wp.x + SW - 12 * S, ny + 44 * S);
        ImGui::SetCursorScreenPos(a);
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##nav", ImVec2(b.x - a.x, b.y - a.y), ImGuiButtonFlags_EnableNav) && !cur) { g_page = i; g_capture = CAP_NONE; Log("menu page: %s", g_pageNames[i]); }
        bool hot = ImGui::IsItemHovered();
        float t = Anim(ImGui::GetID("a"), cur ? 1.0f : hot ? 0.45f : 0.0f, 16);
        ImGui::PopID();
        if (t > 0.01f) {
            if (cur) GradRect(dl, a, b, Mix(K_SIDE, K_ACCENT, 0.22f * t), Mix(K_SIDE, K_ACCENT, 0.05f * t), 10 * S);
            else dl->AddRectFilled(a, b, Alpha(K_WHITE, 0.05f * t), 10 * S);
        }
        if (cur) dl->AddRectFilled(ImVec2(a.x, a.y + 11 * S), ImVec2(a.x + 3.5f * S, b.y - 11 * S), K_ACCENT, 2 * S);
        ImU32 tc = cur ? K_TEXT : Mix(K_MUTED, K_TEXT, hot ? 1.0f : 0.0f);
        if (G.icons) Icon(dl, g_pageIcons[i], ImVec2(a.x + 16 * S, a.y + 13 * S), cur ? K_ACCENT : tc);
        DText(dl, cur ? F.bold : F.semi, F.semi->FontSize, ImVec2(a.x + (G.icons ? 46 : 16) * S, a.y + 12 * S), tc, g_pageNames[i]);
        if (i == P_PLAYERS && srv.mxb && !PlayersText().empty()) { std::string n = InfoGet("players"); if (!n.empty()) ChipAt(dl, ImVec2(b.x - TextSz(F.smB, n).x - 30 * S, a.y + 11 * S), n, K_MUTED); }
        if (i == P_MESSAGES) { int u = PmUnread(); if (u) ChipAt(dl, ImVec2(b.x - TextSz(F.smB, std::to_string(u)).x - 30 * S, a.y + 11 * S), std::to_string(u), K_ACCENT); }
        if (i == P_ADMIN && admin) {
            int unread; { std::lock_guard<std::mutex> lk(g_stateLock); unread = std::max(0, g_mod.newestReport - g_mod.seenReport); }
            if (unread) ChipAt(dl, ImVec2(b.x - TextSz(F.smB, std::to_string(unread)).x - 30 * S, a.y + 11 * S), std::to_string(unread), K_BAD);
            else dl->AddCircleFilled(ImVec2(b.x - 18 * S, a.y + 22 * S), 4 * S, K_WARN, 12);
        }
        ny += 48 * S;
    }
    (void)pcount;
    // sidebar footer: you, and how to close
    ImVec2 fp(wp.x + 14 * S, wp.y + wh - 112 * S);
    dl->AddRectFilled(fp, ImVec2(wp.x + SW - 14 * S, fp.y + 56 * S), K_CARD, 12 * S);
    Avatar(dl, ImVec2(fp.x + 28 * S, fp.y + 28 * S), 16 * S, s.rider, K_ACCENT);
    DText(dl, F.bold, F.bold->FontSize, ImVec2(fp.x + 54 * S, fp.y + 9 * S), K_TEXT, s.rider.empty() ? std::string("Rider") : s.rider, 0, SW - 90 * S);
    DText(dl, F.sm, F.sm->FontSize, ImVec2(fp.x + 54 * S, fp.y + 29 * S), s.online ? K_GOOD : K_DIM, s.online ? "Online" : "Offline");
    ImVec2 kp(wp.x + 24 * S, wp.y + wh - 42 * S);
    std::string key = KeyName(g_menuVk);
    float kw = TextSz(F.smB, key).x + 16 * S;
    dl->AddRectFilled(kp, ImVec2(kp.x + kw, kp.y + 22 * S), K_CARD3, 5 * S);
    dl->AddRectFilled(ImVec2(kp.x, kp.y + 19 * S), ImVec2(kp.x + kw, kp.y + 22 * S), IM_COL32(0, 0, 0, 90), 5 * S, ImDrawFlags_RoundCornersBottom);
    DText(dl, F.smB, F.smB->FontSize, ImVec2(kp.x + kw / 2, kp.y + 3 * S), K_TEXT, key, 1);
    DText(dl, F.sm, F.sm->FontSize, ImVec2(kp.x + kw + 8 * S, kp.y + 2 * S), K_DIM, "or Esc to close");
    // header of the content side
    float cx = wp.x + SW + 28 * S, cw = ww - SW - 56 * S, top = wp.y + 24 * S;
    static const char* subs[P_GCOUNT] = { "Your ride at a glance", "Who's riding with you", "Info, rules and how to join", "What shows on screen while you ride",
                                         "Connect your Discord account", "How the plugin behaves on this PC", "Moderate this server", "Your laps, records and sessions", "Private chat with riders on this server" };
    {   // drag the title to move the menu, double-click to centre it again
        ImGui::SetCursorScreenPos(ImVec2(cx, top));
        ImGui::InvisibleButton("##drag", ImVec2(cw * 0.45f, 56 * S));
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(0, 2)) { g_menuOff.x += io.MouseDelta.x / G.uw; g_menuOff.y += io.MouseDelta.y / G.uh; }
        if (ImGui::IsItemDeactivated()) { WritePrivateProfileStringW(L"ui", L"menux", std::to_wstring(g_menuOff.x).c_str(), PlayerIni().c_str()); WritePrivateProfileStringW(L"ui", L"menuy", std::to_wstring(g_menuOff.y).c_str(), PlayerIni().c_str()); }
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) { g_menuOff = ImVec2(0, 0); WritePrivateProfileStringW(L"ui", L"menux", nullptr, PlayerIni().c_str()); WritePrivateProfileStringW(L"ui", L"menuy", nullptr, PlayerIni().c_str()); }
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    }
    DText(dl, F.title, F.title->FontSize, ImVec2(cx, top), K_TEXT, g_pageNames[g_page]);
    DText(dl, F.body, F.body->FontSize, ImVec2(cx, top + 32 * S), K_MUTED, subs[g_page], 0, cw * 0.5f);
    ImGui::SetCursorScreenPos(ImVec2(cx + cw - 38 * S, top + 2 * S));
    if (IconBtn("##close", IC_CLOSE, "X", 38 * S)) { g_menuOpen = false; g_capture = CAP_NONE; }
    ImGui::SetCursorScreenPos(ImVec2(cx + cw - 84 * S, top + 2 * S));
    BellButton(38 * S);
    {   // status chips, right to left
        std::vector<std::pair<std::string, ImU32>> chips;
        AdminState me = AdminNow();
        if (admin) chips.push_back({me.roleName.empty() ? "Admin" : me.roleName, HexCol(me.color, K_WARN)});
        int sn = StaffOnlineCount(); if (srv.mxb && sn > 0) chips.push_back({std::to_string(sn) + " staff online", K_WARN});
        std::string pt = PlayersText(); if (srv.mxb && !pt.empty()) chips.push_back({pt + " riders", K_TEXT});
        if (srv.mxb) chips.push_back({"MXB Server Manager", K_GOOD});
        else if (s.online) chips.push_back({srv.gaveUp ? "No manager" : "Connecting...", K_MUTED});
        else chips.push_back({"Offline", K_MUTED});
        float x = cx + cw - 96 * S;
        for (auto& c : chips) { float w = TextSz(F.smB, c.first).x + 20 * S + (c.second == K_GOOD ? 12 * S : 0); x -= w; ChipAt(dl, ImVec2(x, top + 9 * S), c.first, c.second, c.second == K_GOOD); x -= 6 * S; }
    }
    // the page
    float py = top + 68 * S + (1 - pe) * 14 * S;
    ImGui::SetCursorScreenPos(ImVec2(cx, py));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12 * S, 12 * S));
    ImGui::BeginChild("##page", ImVec2(cw, wp.y + wh - 24 * S - py), 0, ImGuiWindowFlags_NoBackground);
    switch (g_page) {
        case P_HOME: GPageHome(); break;
        case P_PLAYERS: GPagePlayers(); break;
        case P_SERVER: GPageServer(); break;
        case P_WIDGETS: GPageWidgets(); break;
        case P_DISCORD: GPageDiscord(); break;
        case P_SETTINGS: GPageSettings(); break;
        case P_ADMIN: GPageAdmin(); break;
        case P_RIDING: GPageRiding(); break;
        case P_MESSAGES: GPageMessages(); break;
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(); ImGui::PopStyleColor();
    GuiConfirm();
    GuiReportModal();
    ImGui::End();
    if (g_page != P_ADMIN && g_capture != CAP_NONE && !(g_page == P_PLAYERS && g_capture == CAP_SEARCH) && g_capture != CAP_REPORT && !(g_page == P_MESSAGES && g_capture == CAP_PM)) g_capture = CAP_NONE;
}
