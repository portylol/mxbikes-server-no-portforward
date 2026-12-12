// ================================================================ ImGui extras: notifications, riders on any server, your riding, look and
// diagnostics settings, widget layouts, the newer widgets, and keyboard / gamepad control of the menu

#define IC_BELL "\xEE\xA8\x8F"       // EA8F
#define IC_STAR "\xEE\x9C\xB4"       // E734
#define IC_STARF "\xEE\x9C\xB5"      // E735
#define IC_CHECK "\xEE\x9C\xBE"      // E73E
#define IC_CHART "\xEE\xA6\xB9"      // E9D9

// ---------------------------------------------------------------- look: size, theme, accent colour, background (player.ini [ui])
// accent: 0-7 = a preset, 8 = custom (accent_rgb); theme: the menu's base colours; opacity: how solid the menu background is
struct Look { int scale = 100; int accent = 0; bool solid = false; int theme = 0; int opacity = 92; unsigned rgb = 0xFF6A13; } g_look;
bool g_lookDirty = false; int g_lookScale = 100;
const int ACCENTS = 8;
const ImU32 g_accents[ACCENTS][2] = { {IM_COL32(255, 106, 19, 255), IM_COL32(255, 154, 60, 255)}, {IM_COL32(56, 132, 255, 255), IM_COL32(110, 170, 255, 255)},
                                {IM_COL32(34, 197, 120, 255), IM_COL32(90, 220, 160, 255)}, {IM_COL32(150, 90, 255, 255), IM_COL32(185, 140, 255, 255)},
                                {IM_COL32(235, 60, 80, 255), IM_COL32(255, 115, 125, 255)}, {IM_COL32(20, 184, 196, 255), IM_COL32(90, 220, 228, 255)},
                                {IM_COL32(236, 72, 153, 255), IM_COL32(248, 130, 190, 255)}, {IM_COL32(234, 179, 8, 255), IM_COL32(250, 210, 80, 255)} };
const char* const g_accentNames[ACCENTS] = { "Orange", "Blue", "Green", "Purple", "Red", "Teal", "Pink", "Yellow" };
struct ThemeDef { const char* name; ImU32 bg, side, card, card2, card3; };
const ThemeDef g_themes[] = {
    {"Midnight", IM_COL32(12, 14, 19, 255), IM_COL32(17, 20, 27, 255), IM_COL32(23, 27, 36, 255), IM_COL32(31, 36, 48, 255), IM_COL32(40, 46, 61, 255)},
    {"Carbon",   IM_COL32(10, 10, 11, 255), IM_COL32(16, 16, 18, 255), IM_COL32(24, 24, 27, 255), IM_COL32(33, 33, 37, 255), IM_COL32(44, 44, 49, 255)},
    {"Navy",     IM_COL32(8, 14, 28, 255),  IM_COL32(12, 20, 38, 255), IM_COL32(18, 28, 50, 255), IM_COL32(26, 38, 64, 255), IM_COL32(36, 50, 80, 255)},
    {"Forest",   IM_COL32(9, 16, 13, 255),  IM_COL32(13, 23, 19, 255), IM_COL32(19, 32, 27, 255), IM_COL32(27, 43, 36, 255), IM_COL32(37, 56, 47, 255)},
    {"Plum",     IM_COL32(17, 11, 22, 255), IM_COL32(24, 16, 31, 255), IM_COL32(32, 22, 42, 255), IM_COL32(43, 30, 56, 255), IM_COL32(56, 40, 72, 255)},
    {"Slate",    IM_COL32(20, 24, 31, 255), IM_COL32(27, 32, 41, 255), IM_COL32(36, 42, 54, 255), IM_COL32(46, 53, 68, 255), IM_COL32(58, 67, 85, 255)},
};
const int THEMES = (int)(sizeof(g_themes) / sizeof(g_themes[0]));
ImU32 RgbCol(unsigned rgb) { return IM_COL32((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255, 255); }
void ApplyLook() {
    g_lookScale = g_look.scale; g_lookDirty = true;
    if (g_look.accent >= ACCENTS) { K_ACCENT = RgbCol(g_look.rgb); K_ACCENT2 = Lighten(K_ACCENT, 0.25f); }
    else { K_ACCENT = g_accents[g_look.accent][0]; K_ACCENT2 = g_accents[g_look.accent][1]; }
    const ThemeDef& th = g_themes[std::min(THEMES - 1, std::max(0, g_look.theme))];
    K_SIDE = th.side; K_CARD = th.card; K_CARD2 = th.card2; K_CARD3 = th.card3;
    K_BG = Alpha(th.bg, std::min(100, std::max(60, g_look.opacity)) / 100.0f);
}
void LoadLook() {
    std::wstring f = PlayerIni();
    g_look.scale = std::min(130, std::max(80, _wtoi(IniGet(f, L"ui", L"scale", L"100").c_str())));
    g_look.accent = std::min(ACCENTS, std::max(0, _wtoi(IniGet(f, L"ui", L"accent", L"0").c_str())));
    g_look.theme = std::min(THEMES - 1, std::max(0, _wtoi(IniGet(f, L"ui", L"theme", L"0").c_str())));
    g_look.rgb = wcstoul(IniGet(f, L"ui", L"accent_rgb", L"FF6A13").c_str(), nullptr, 16) & 0xFFFFFF;
    std::wstring op = IniGet(f, L"ui", L"opacity", L"");
    if (!op.empty()) g_look.opacity = std::min(100, std::max(60, _wtoi(op.c_str())));
    else g_look.opacity = IniGet(f, L"ui", L"background", L"glass") == L"solid" ? 100 : 92;   // 1.4.0 and older: glass / solid
    g_look.solid = g_look.opacity >= 100;
    ApplyLook();
}
void SaveLook() {
    std::wstring f = PlayerIni();
    g_look.solid = g_look.opacity >= 100;
    WritePrivateProfileStringW(L"ui", L"scale", std::to_wstring(g_look.scale).c_str(), f.c_str());
    WritePrivateProfileStringW(L"ui", L"accent", std::to_wstring(g_look.accent).c_str(), f.c_str());
    WritePrivateProfileStringW(L"ui", L"theme", std::to_wstring(g_look.theme).c_str(), f.c_str());
    WritePrivateProfileStringW(L"ui", L"opacity", std::to_wstring(g_look.opacity).c_str(), f.c_str());
    wchar_t hx[16]; swprintf_s(hx, L"%06X", g_look.rgb & 0xFFFFFF);
    WritePrivateProfileStringW(L"ui", L"accent_rgb", hx, f.c_str());
    WritePrivateProfileStringW(L"ui", L"background", g_look.solid ? L"solid" : L"glass", f.c_str());
    ApplyLook();   // fonts and the theme are rebuilt next frame
}

// ---------------------------------------------------------------- notifications: the bell, and toasts while riding
std::vector<Notif> NotifsNow() { std::lock_guard<std::mutex> lk(g_notifLock); return g_notifs; }
ImU32 NotifColour(int k) { return k == N_GOOD ? K_GOOD : k == N_WARN ? K_WARN : k == N_FRIEND || k == N_MSG ? K_BLUE : k == N_REPORT ? K_BAD : K_ACCENT; }
const char* NotifIcon(int k) { return k == N_GOOD ? IC_TIMER : k == N_FRIEND ? IC_STARF : k == N_MSG ? "\xEE\xA2\xBD" : k == N_REPORT ? IC_FLAG : k == N_WARN ? IC_WARN : IC_BELL; }

void BellButton(float size) {
    float S = G.S;
    ImVec2 p = ImGui::GetCursorScreenPos();
    if (IconBtn("##bell", IC_BELL, "!", size)) { ImGui::OpenPopup("##notifs"); g_notifUnread = 0; }
    Tip("Notifications");
    int n = g_notifUnread;
    if (n > 0) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        std::string t = n > 9 ? "9+" : std::to_string(n);
        dl->AddCircleFilled(ImVec2(p.x + size - 6 * S, p.y + 6 * S), 9 * S, K_BAD, 20);
        DText(dl, F.smB, F.smB->FontSize, ImVec2(p.x + size - 6 * S, p.y - 1 * S), K_WHITE, t, 1);
    }
    ImGui::SetNextWindowPos(ImVec2(p.x + size, p.y + size + 8 * S), ImGuiCond_Always, ImVec2(1, 0));
    ImGui::SetNextWindowSize(ImVec2(420 * S, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16 * S, 14 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 14 * S);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(22, 25, 34, 252));
    if (ImGui::BeginPopup("##notifs")) {
        Caps("Notifications");
        auto list = NotifsNow();
        if (list.empty()) { Gap(4); Txt("Nothing yet. Personal bests, friends joining, warnings and reports show here.", K_MUTED, F.sm, 380 * S); }
        int shown = 0;
        for (int i = (int)list.size() - 1; i >= 0 && shown < 12; i--, shown++) {
            auto& n = list[i];
            ImVec2 q = ImGui::GetCursorScreenPos(); ImDrawList* dl = ImGui::GetWindowDrawList();
            ImU32 c = NotifColour(n.kind);
            auto lines = WrapPx(F.body, n.text, 300 * S); if (lines.size() > 2) lines.resize(2);
            float rh = 16 * S + lines.size() * 20 * S;
            dl->AddRectFilled(q, ImVec2(q.x + 388 * S, q.y + rh), K_CARD2, 10 * S);
            dl->AddCircleFilled(ImVec2(q.x + 20 * S, q.y + rh / 2), 12 * S, Alpha(c, 0.16f), 24);
            if (G.icons) Icon(dl, NotifIcon(n.kind), ImVec2(q.x + 13 * S, q.y + rh / 2 - 7 * S), c, 14 * S);
            float y = q.y + 8 * S;
            for (auto& l : lines) { DText(dl, F.body, F.body->FontSize, ImVec2(q.x + 42 * S, y), K_TEXT, l); y += 20 * S; }
            DText(dl, F.sm, F.sm->FontSize, ImVec2(q.x + 378 * S, q.y + 8 * S), K_DIM, n.when, 2);
            ImGui::Dummy(ImVec2(388 * S, rh + 4 * S));
        }
        if (!list.empty()) { Gap(2); if (Btn("Clear all", ImVec2(120 * S, 32 * S), B_SUBTLE)) { std::lock_guard<std::mutex> lk(g_notifLock); g_notifs.clear(); } }
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(); ImGui::PopStyleVar(2);
}

// pop-up notifications: round pills stacked in the top right, each fades out after a few seconds
void GuiNotifToast() {
    float S = G.S;
    std::vector<Notif> list;
    { std::lock_guard<std::mutex> lk(g_notifLock); for (int i = (int)g_notifs.size() - 1; i >= 0 && list.size() < 4; i--) if (g_notifs[i].toast && GetTickCount() - g_notifs[i].at < 5500) list.push_back(g_notifs[i]); }
    if (list.empty()) return;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    float right = G.ox + G.uw - 16 * S, y = G.oy + 16 * S;
    {   // start under the server widget when it sits in the top right
        WidgetState w; { std::lock_guard<std::mutex> lk(g_wLock); w = g_w[W_SERVER]; }
        if (w.on && !g_menuOpen && w.x + g_wdefs[W_SERVER].w * w.s > 0.75f && w.y < 0.15f) y = G.oy + (w.y + g_wdefs[W_SERVER].h * w.s) * G.uh + 10 * S;
    }
    for (auto& n : list) {
        float age = (GetTickCount() - n.at) / 1000.0f;
        float in = std::min(1.0f, age * 4.5f), out = std::min(1.0f, std::max(0.0f, (5.5f - age) * 2.5f));
        float a = in * out, ease = 1 - powf(1 - in, 3);
        ImU32 c = NotifColour(n.kind);
        std::string t = Ellipsize(F.semi, n.text, 520 * S);
        float h = 44 * S, w = TextSz(F.semi, t).x + 66 * S;
        ImVec2 p(right - w + (1 - ease) * 60 * S, y), q(p.x + w, p.y + h);
        Shadow(dl, p, q, h / 2, 14 * S, 0.5f * a);
        dl->AddRectFilled(p, q, Alpha(IM_COL32(16, 19, 26, 245), a), h / 2);
        GradRectA(dl, p, ImVec2(p.x + w * 0.6f, q.y), Alpha(c, 0.22f * a), Alpha(c, 0.0f), h / 2, false);
        dl->AddRect(p, q, Alpha(c, 0.65f * a), h / 2, 0, 1.4f * S);
        dl->AddCircleFilled(ImVec2(p.x + h / 2, p.y + h / 2), h / 2 - 6 * S, Alpha(c, a), 28);
        if (G.icons) Icon(dl, NotifIcon(n.kind), ImVec2(p.x + h / 2 - 7.5f * S, p.y + h / 2 - 7.5f * S), Alpha(IM_COL32(12, 14, 19, 255), a), 15 * S);
        DText(dl, F.semi, F.semi->FontSize, ImVec2(p.x + h + 6 * S, p.y + (h - F.semi->FontSize) / 2 - 1 * S), Alpha(K_TEXT, a), t);
        // time left, as a thin line along the bottom
        float f = std::max(0.0f, 1 - age / 5.5f);
        dl->AddLine(ImVec2(p.x + h / 2, q.y - 2 * S), ImVec2(p.x + h / 2 + (w - h) * f, q.y - 2 * S), Alpha(c, 0.5f * a), 2 * S);
        y += (h + 8 * S) * std::max(0.35f, a);
    }
}

// ---------------------------------------------------------------- riders on any server (from the game's race data)
int g_riderSel = -1;
void GPageRiders() {
    float S = G.S, w = Avail(), gap = 12 * S;
    RaceData rd; { std::lock_guard<std::mutex> lk(g_raceLock); rd.entries = g_race.entries; rd.order = g_race.order; rd.session = g_race.session; }
    if (rd.entries.empty()) {
        ServerInfo srv = Srv();
        Empty(IC_PEOPLE, "Riders", Sess().online ? (srv.gaveUp || !srv.asked ? "Riders show up here once the game shares the session (on track, after a moment)." : "Asking the server...")
                                                  : "Join a server to see who's riding. Your own riding is on the Riding page.");
        return;
    }
    std::string me = Sess().rider; int myNum = MyRaceNum(rd, me);
    std::map<int, int> pos; std::map<int, Standing> st;
    for (size_t i = 0; i < rd.order.size(); i++) { pos[rd.order[i].num] = (int)i + 1; st[rd.order[i].num] = rd.order[i]; }
    std::vector<Entry> list = rd.entries;
    std::sort(list.begin(), list.end(), [&](const Entry& a, const Entry& b) {
        int pa = pos.count(a.num) ? pos[a.num] : 999, pb = pos.count(b.num) ? pos[b.num] : 999;
        bool fa = IsFriend(a.name), fb = IsFriend(b.name);
        if (pa != pb) return pa < pb;
        if (fa != fb) return fa;
        return a.num < b.num;
    });
    float h = ImGui::GetContentRegionAvail().y, lw = (w - gap) * 0.46f;
    CardBegin("##riders", ImVec2(lw, h), nullptr, K_ACCENT);
    ImVec2 hp = ImGui::GetCursorScreenPos();
    Caps("Riders in this session");
    ChipAt(ImGui::GetWindowDrawList(), ImVec2(hp.x + Avail() - 46 * S, hp.y - 4 * S), std::to_string(list.size()), K_ACCENT);
    Gap(4);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 6 * S));
    ImGui::BeginChild("##rrows", ImVec2(0, ImGui::GetContentRegionAvail().y - 26 * S), 0);
    bool race = RaceSessionKind(rd.session);
    for (size_t i = 0; i < list.size(); i++) {
        auto& e = list[i];
        bool sel = e.num == g_riderSel, hot = false, fr = IsFriend(e.name), mine = e.num == myNum;
        ImGui::PushID(e.num);
        ImVec2 rp = ImGui::GetCursorScreenPos(); float rw = Avail(), rh = 46 * S;
        if (RowButton("##r", ImVec2(rw - 40 * S, rh), sel, hot)) g_riderSel = e.num;
        ImGui::SameLine(0, 0);
        ImVec2 sp = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("##star", ImVec2(40 * S, rh), ImGuiButtonFlags_EnableNav)) ToggleFriend(e.name);
        bool starHot = ImGui::IsItemHovered();
        Tip(fr ? "Remove from friends" : "Add to friends: you get a note when they're on the same track");
        ImGui::PopID();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        int p = pos.count(e.num) ? pos[e.num] : 0;
        ImU32 pc = p == 1 ? IM_COL32(255, 200, 60, 255) : p == 2 ? IM_COL32(200, 205, 215, 255) : p == 3 ? IM_COL32(215, 140, 80, 255) : K_MUTED;
        dl->AddCircleFilled(ImVec2(rp.x + 24 * S, rp.y + rh / 2), 15 * S, p > 0 && p <= 3 ? Alpha(pc, 0.2f) : K_CARD3, 24);
        DText(dl, F.bold, F.bold->FontSize * 0.9f, ImVec2(rp.x + 24 * S, rp.y + rh / 2 - 8 * S), p ? pc : K_DIM, p ? std::to_string(p) : "-", 1);
        DText(dl, mine ? F.bold : F.semi, F.semi->FontSize, ImVec2(rp.x + 50 * S, rp.y + 6 * S), e.active ? (mine ? K_ACCENT2 : K_TEXT) : K_DIM, e.name, 0, rw - 200 * S);
        DText(dl, F.sm, F.sm->FontSize, ImVec2(rp.x + 50 * S, rp.y + 26 * S), K_DIM, "#" + std::to_string(e.num) + "  " + e.bike, 0, rw - 200 * S);
        std::string right; ImU32 rc = K_MUTED;
        if (st.count(e.num)) {
            auto& s = st[e.num];
            if (race) right = p == 1 ? std::to_string(s.laps) + " laps" : s.gapLaps > 0 ? "+" + std::to_string(s.gapLaps) + " lap" + (s.gapLaps > 1 ? "s" : "") : FmtLap(s.gap, true);
            else { right = s.best > 0 ? FmtLap(s.best) : "-"; if (p == 1 && s.best > 0) rc = K_GOOD; }
        }
        DText(dl, F.semi, F.semi->FontSize * 0.92f, ImVec2(rp.x + rw - 52 * S, rp.y + 14 * S), rc, right, 2);
        if (G.icons) Icon(dl, fr ? IC_STARF : IC_STAR, ImVec2(sp.x + 11 * S, sp.y + rh / 2 - 9 * S), fr ? K_WARN : starHot ? K_TEXT : K_DIM, 18 * S);
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(); ImGui::PopStyleColor();
    Txt("Star riders to make them friends: you'll hear when they join.", K_DIM, F.sm);
    CardEnd();
    ImGui::SameLine(0, gap);
    // the picked rider
    Entry* e = nullptr; for (auto& x : list) if (x.num == g_riderSel) e = &x;
    if (!e) {
        ImGui::BeginChild("##rpick", ImVec2(w - gap - lw, h), 0, ImGuiWindowFlags_NoBackground);
        Empty(IC_PEOPLE, "Pick a rider", "Their position, laps and best lap, compared with yours.");
        ImGui::EndChild();
        return;
    }
    CardBegin("##rcard", ImVec2(w - gap - lw, h), nullptr, K_BLUE);
    ImDrawList* dl = ImGui::GetWindowDrawList(); ImVec2 p = ImGui::GetCursorScreenPos();
    Avatar(dl, ImVec2(p.x + 30 * S, p.y + 30 * S), 30 * S, e->name, e->num == myNum ? K_ACCENT : K_BLUE);
    DText(dl, F.title, F.title->FontSize, ImVec2(p.x + 76 * S, p.y + 2 * S), K_TEXT, e->name, 0, Avail() - 80 * S);
    float cx = p.x + 76 * S;
    cx += ChipAt(dl, ImVec2(cx, p.y + 36 * S), "#" + std::to_string(e->num), K_MUTED) + 6 * S;
    if (IsFriend(e->name)) cx += ChipAt(dl, ImVec2(cx, p.y + 36 * S), "Friend", K_WARN) + 6 * S;
    if (!e->active) cx += ChipAt(dl, ImVec2(cx, p.y + 36 * S), "Left", K_DIM) + 6 * S;
    ImGui::Dummy(ImVec2(1, 70 * S)); Divider();
    float tw = (Avail() - 12 * S) / 2, th = 74 * S;
    int ps = pos.count(e->num) ? pos[e->num] : 0;
    Standing s = st.count(e->num) ? st[e->num] : Standing();
    GTile("rp", ImVec2(tw, th), "Position", ps ? "P" + std::to_string(ps) + " of " + std::to_string(rd.order.size()) : "-", K_ACCENT); ImGui::SameLine(0, 12 * S);
    GTile("rl", ImVec2(tw, th), "Laps", st.count(e->num) ? std::to_string(s.laps) : "-");
    GTile("rb", ImVec2(tw, th), "Best lap", s.best > 0 ? FmtLap(s.best) : "-", K_GOOD); ImGui::SameLine(0, 12 * S);
    std::string vs = "-";
    if (st.count(myNum) && e->num != myNum && st[myNum].best > 0 && s.best > 0) vs = FmtLap(s.best - st[myNum].best, true);
    GTile("rv", ImVec2(tw, th), "Their best vs yours", e->num == myNum ? "That's you" : vs, vs.size() && vs[0] == '-' && vs != "-" ? K_BAD : K_TEXT);
    Gap(4);
    Txt("Bike: " + (e->bike.empty() ? std::string("-") : e->bike), K_MUTED);
    Gap(6);
    if (e->num != myNum && Btn(IsFriend(e->name) ? "Remove friend" : "Add friend", ImVec2(180 * S, 40 * S), B_NORMAL, true, IsFriend(e->name) ? IC_STARF : IC_STAR)) ToggleFriend(e->name);
    if (e->num != myNum) { ImGui::SameLine(0, 10 * S); if (Btn("Report", ImVec2(140 * S, 40 * S), B_DANGER, Srv().mxb, IC_FLAG)) OpenReport(e->num, e->name);
        if (!Srv().mxb) Tip("Reports need the MXB Server Manager on this server."); }
    CardEnd();
}

// ---------------------------------------------------------------- your riding: this session, personal bests, recent sessions
struct PbRow { std::string track, bike, date; int best; };
std::vector<PbRow> g_pbs; DWORD g_pbsAt = 0;
std::vector<std::vector<std::string>> g_results; DWORD g_resultsAt = 0;
void LoadRecords() {
    std::vector<PbRow> pbs;
    std::wstring f = RecordsIni();
    std::vector<wchar_t> buf(65536);
    DWORD n = GetPrivateProfileSectionNamesW(buf.data(), (DWORD)buf.size(), f.c_str());
    for (const wchar_t* s = buf.data(); s < buf.data() + n && *s; s += wcslen(s) + 1) {
        int b = _wtoi(IniGet(f, s, L"best", L"-1").c_str()); if (b <= 0) continue;
        pbs.push_back({Narrow(s), Narrow(IniGet(f, s, L"bike", L"")), Narrow(IniGet(f, s, L"date", L"")), b});
    }
    std::sort(pbs.begin(), pbs.end(), [](const PbRow& a, const PbRow& b) { return a.date > b.date; });
    g_pbs = pbs; g_pbsAt = GetTickCount();
    std::vector<std::vector<std::string>> res;
    FILE* fp = nullptr;
    if (_wfopen_s(&fp, ResultsFile().c_str(), L"rb") == 0 && fp) {
        char line[1024];
        while (fgets(line, sizeof(line), fp)) {
            std::string l = line; while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
            std::vector<std::string> c; size_t p0 = 0;
            for (;;) { size_t b = l.find('|', p0); c.push_back(l.substr(p0, b == std::string::npos ? std::string::npos : b - p0)); if (b == std::string::npos) break; p0 = b + 1; }
            if (c.size() >= 8) res.push_back(c);
        }
        fclose(fp);
    }
    if (res.size() > 30) res.erase(res.begin(), res.end() - 30);
    std::reverse(res.begin(), res.end());
    g_results = res; g_resultsAt = GetTickCount();
}

void LapChart(ImDrawList* dl, ImVec2 p, ImVec2 q, const Ride& r, float barR) {
    if (r.histN == 0) return;
    int lo = INT_MAX, hi = 0, best = INT_MAX;
    for (int i = 0; i < r.histN; i++) if (!r.histBad[i] && r.hist[i] > 0) { lo = std::min(lo, r.hist[i]); hi = std::max(hi, r.hist[i]); best = std::min(best, r.hist[i]); }
    if (lo == INT_MAX) { lo = 0; hi = 1; }
    float span = std::max(1000.0f, (float)(hi - lo)) * 1.25f, base = lo - span * 0.2f;
    float bw = (q.x - p.x) / 12, h = q.y - p.y;
    for (int i = 0; i < r.histN; i++) {
        float x = p.x + i * bw;
        bool bad = r.histBad[i] || r.hist[i] <= 0;
        float f = bad ? 0.15f : std::min(1.0f, std::max(0.12f, (r.hist[i] - base) / span));
        ImU32 c = bad ? Alpha(K_BAD, 0.6f) : r.hist[i] == best ? K_GOOD : K_CARD3;
        dl->AddRectFilled(ImVec2(x + bw * 0.15f, q.y - h * f), ImVec2(x + bw * 0.85f, q.y), c, barR, ImDrawFlags_RoundCornersTop);
    }
}

void GPageRiding() {
    float S = G.S, w = Avail(), gap = 12 * S;
    if (!g_pbsAt || GetTickCount() - g_pbsAt > 10000) LoadRecords();
    Ride r; { std::lock_guard<std::mutex> lk(g_rideLock); r = g_ride; }
    float tw = (w - 3 * gap) / 4, th = 78 * S;
    GTile("l1", ImVec2(tw, th), "Laps this session", std::to_string(r.laps), K_TEXT, IC_FLAG); ImGui::SameLine(0, gap);
    GTile("l2", ImVec2(tw, th), "Best this session", FmtLap(r.bestLap), r.bestLap > 0 ? K_GOOD : K_TEXT, IC_TIMER); ImGui::SameLine(0, gap);
    GTile("l3", ImVec2(tw, th), "Your record here", r.pb > 0 ? FmtLap(r.pb) : "-", K_ACCENT, IC_STARF); ImGui::SameLine(0, gap);
    GTile("l4", ImVec2(tw, th), "Top speed", Speed(r.topSpeed), K_TEXT, IC_CHART);
    float h = ImGui::GetContentRegionAvail().y, lw = (w - gap) * 0.5f;
    CardBegin("##laps", ImVec2(lw, h), "Your last laps", K_GOOD);
    ImVec2 p = ImGui::GetCursorScreenPos(); float cw = Avail(), ch = 140 * S;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + cw, p.y + ch), IM_COL32(10, 12, 16, 255), 10 * S);
    if (r.histN == 0) DText(dl, F.body, F.body->FontSize, ImVec2(p.x + cw / 2, p.y + ch / 2 - 10 * S), K_DIM, "Ride a lap to see it here.", 1);
    else LapChart(dl, ImVec2(p.x + 10 * S, p.y + 12 * S), ImVec2(p.x + cw - 10 * S, p.y + ch - 10 * S), r, 4 * S);
    ImGui::Dummy(ImVec2(cw, ch + 4 * S));
    for (int i = r.histN - 1; i >= 0 && i >= r.histN - 8; i--) {
        ImVec2 q = ImGui::GetCursorScreenPos(); ImDrawList* l = ImGui::GetWindowDrawList();
        bool bad = r.histBad[i] || r.hist[i] <= 0;
        DText(l, F.sm, F.sm->FontSize, ImVec2(q.x, q.y + 2 * S), K_DIM, "Lap " + std::to_string(r.laps - (r.histN - 1 - i)));
        DText(l, F.semi, F.semi->FontSize, ImVec2(q.x + 80 * S, q.y), bad ? K_BAD : r.hist[i] == r.bestLap ? K_GOOD : K_TEXT, bad ? (r.hist[i] > 0 ? FmtLap(r.hist[i]) + "  invalid" : std::string("not timed")) : FmtLap(r.hist[i]));
        if (!bad && r.bestLap > 0 && r.hist[i] != r.bestLap) DText(l, F.sm, F.sm->FontSize, ImVec2(q.x + Avail(), q.y + 2 * S), K_MUTED, FmtLap(r.hist[i] - r.bestLap, true), 2);
        ImGui::Dummy(ImVec2(1, 24 * S));
    }
    CardEnd();
    ImGui::SameLine(0, gap);
    ImGui::BeginGroup();
    float half = (h - gap) / 2;
    CardBegin("##pbs", ImVec2(w - gap - lw, half), "Personal bests (this PC)", K_ACCENT, true);
    if (g_pbs.empty()) TxtWrap("Your best lap on every track shows here. It's kept on this PC and works on any server.", K_MUTED);
    for (auto& pb : g_pbs) {
        ImVec2 q = ImGui::GetCursorScreenPos(); ImDrawList* l = ImGui::GetWindowDrawList(); float aw = Avail();
        bool here = pb.track == g_trackName;
        DText(l, here ? F.bold : F.semi, F.semi->FontSize, ImVec2(q.x, q.y), here ? K_ACCENT2 : K_TEXT, pb.track, 0, aw - 120 * S);
        DText(l, F.sm, F.sm->FontSize, ImVec2(q.x, q.y + 21 * S), K_DIM, pb.bike + (pb.date.empty() ? "" : "   " + pb.date), 0, aw - 120 * S);
        DText(l, F.bold, F.bold->FontSize, ImVec2(q.x + aw, q.y + 8 * S), K_GOOD, FmtLap(pb.best), 2);
        ImGui::Dummy(ImVec2(aw, 42 * S));
    }
    CardEnd();
    CardBegin("##results", ImVec2(w - gap - lw, half), "Recent sessions", K_BLUE, true);
    if (g_results.empty()) TxtWrap("Each session you ride is saved here: track, server, position and best lap.", K_MUTED);
    for (auto& c : g_results) {
        ImVec2 q = ImGui::GetCursorScreenPos(); ImDrawList* l = ImGui::GetWindowDrawList(); float aw = Avail();
        int ps = atoi(c[4].c_str()), of = atoi(c[5].c_str()), best = atoi(c[6].c_str());
        std::string posT = ps > 0 ? "P" + std::to_string(ps) + "/" + std::to_string(of) : c[7] + " laps";
        ImU32 pc = ps == 1 ? IM_COL32(255, 200, 60, 255) : ps > 0 && ps <= 3 ? K_ACCENT2 : K_MUTED;
        ChipAt(l, ImVec2(q.x, q.y + 4 * S), posT, pc);
        DText(l, F.semi, F.semi->FontSize, ImVec2(q.x + 78 * S, q.y), K_TEXT, c[1] + "  -  " + c[3], 0, aw - 190 * S);
        DText(l, F.sm, F.sm->FontSize, ImVec2(q.x + 78 * S, q.y + 21 * S), K_DIM, c[2] + "   " + c[0], 0, aw - 190 * S);
        DText(l, F.semi, F.semi->FontSize, ImVec2(q.x + aw, q.y + 8 * S), best > 0 ? K_TEXT : K_DIM, best > 0 ? FmtLap(best) : "-", 2);
        ImGui::Dummy(ImVec2(aw, 42 * S));
    }
    CardEnd();
    ImGui::EndGroup();
}

// ---------------------------------------------------------------- diagnostics (Settings page)
void DiagnosticsCard() {
    float S = G.S;
    Session s = Sess(); ServerInfo srv = Srv();
    std::vector<std::pair<std::string, std::string>> rows = {
        {"Plugin", "MXB In-game Plugin " PLUGIN_VERSION},
        {"Menu", std::string("Dear ImGui ") + IMGUI_VERSION + " on OpenGL " + (const char*)glGetString(GL_VERSION)},
        {"Screen", std::to_string((int)G.W) + " x " + std::to_string((int)G.H) + ", " + std::to_string((int)(ImGui::GetIO().Framerate + 0.5f)) + " fps"},
        {"Game connection", std::string(g_sendtoSlot ? "watched" : "NOT watched") + (g_routingOn ? ", playit routing on" : "")},
        {"Server", s.online ? (srv.mxb ? "MXB Server Manager " + srv.manager + " at " + srv.where : srv.gaveUp ? "no MXB Server Manager" : "asking...") : "not on a server"},
        {"Ping to the manager", g_pingMs >= 0 && srv.mxb ? std::to_string((int)g_pingMs) + " ms" : "-"},
        {"Staff login", IsStaff() ? (IsAdminRole() ? "admin" : "moderator") : "no"},
        {"Data folder", Narrow(g_dataDir)},
    };
    CardBegin("##diag", ImVec2(0, 0), "Diagnostics", K_BLUE);
    std::string all;
    for (auto& r : rows) {
        float y0 = ImGui::GetCursorPosY();
        Txt(r.first, K_MUTED, F.sm); ImGui::SameLine(190 * S); ImGui::SetCursorPosY(y0 - 1 * S);
        Txt(r.second, K_TEXT, F.semi, Avail());
        all += r.first + ": " + r.second + "\n";
    }
    Gap(4);
    if (Btn("Copy for support", ImVec2(190 * S, 38 * S), B_NORMAL, true, IC_COPY)) Note(CopyText(all) ? "Diagnostics copied: paste them to the server's staff" : "Could not copy");
    Tip("Copies these lines, for a support ticket or the server's Discord.");
    ImGui::SameLine(0, 10 * S);
    if (Btn("Open the log folder", ImVec2(210 * S, 38 * S), B_SUBTLE)) ShellExecuteW(nullptr, L"explore", g_dataDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    Tip("plugin.log, your settings (player.ini), personal bests and session history.");
    CardEnd();
}

void LookCard() {
    float S = G.S;
    CardBegin("##look", ImVec2(0, 0), "Look", K_ACCENT);
    float w = Avail();
    SettingRow("size", "Menu size", "Bigger or smaller than the game's own UI.", "", 0, 320 * S, 34 * S, [&]() {
        static const int sizes[] = {85, 100, 115, 130};
        int cur = 1; for (int i = 0; i < 4; i++) if (g_look.scale == sizes[i]) cur = i;
        int k = Segmented("##scale", {"85%", "100%", "115%", "130%"}, cur, 320 * S);
        if (k >= 0 && sizes[k] != g_look.scale) { g_look.scale = sizes[k]; SaveLook(); }
    });
    SettingRow("theme", "Theme", "The menu's base colours.", "", 0, THEMES * 44 * S, 36 * S, [&]() {
        for (int i = 0; i < THEMES; i++) {
            if (i) ImGui::SameLine(0, 8 * S);
            ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::PushID(100 + i);
            if (ImGui::InvisibleButton("##th", ImVec2(36 * S, 36 * S), ImGuiButtonFlags_EnableNav) && g_look.theme != i) { g_look.theme = i; SaveLook(); }
            Tip(g_themes[i].name);
            ImGui::PopID();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(p, ImVec2(p.x + 36 * S, p.y + 36 * S), g_themes[i].bg, 8 * S);
            dl->AddRectFilled(ImVec2(p.x + 6 * S, p.y + 6 * S), ImVec2(p.x + 30 * S, p.y + 18 * S), g_themes[i].card2, 4 * S);
            dl->AddRectFilled(ImVec2(p.x + 6 * S, p.y + 22 * S), ImVec2(p.x + 22 * S, p.y + 30 * S), K_ACCENT, 3 * S);
            dl->AddRect(p, ImVec2(p.x + 36 * S, p.y + 36 * S), g_look.theme == i ? K_WHITE : Alpha(K_WHITE, 0.15f), 8 * S, 0, (g_look.theme == i ? 2.0f : 1.0f) * S);
        }
    });
    SettingRow("accent", "Accent colour", "Buttons, highlights and the active page. The last one is your own colour.", "", 0, (ACCENTS + 1) * 38 * S, 30 * S, [&]() {
        for (int i = 0; i <= ACCENTS; i++) {
            if (i) ImGui::SameLine(0, 8 * S);
            ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::PushID(i);
            if (ImGui::InvisibleButton("##ac", ImVec2(30 * S, 30 * S), ImGuiButtonFlags_EnableNav) && g_look.accent != i) { g_look.accent = i; SaveLook(); }
            Tip(i < ACCENTS ? g_accentNames[i] : "Your own colour (pick it below)");
            ImGui::PopID();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImU32 c = i < ACCENTS ? g_accents[i][0] : RgbCol(g_look.rgb);
            dl->AddCircleFilled(ImVec2(p.x + 15 * S, p.y + 15 * S), 12 * S, c, 24);
            if (i == ACCENTS) DText(dl, F.bold, F.sm->FontSize, ImVec2(p.x + 15 * S, p.y + 6 * S), K_WHITE, "+", 1);
            if (g_look.accent == i) dl->AddCircle(ImVec2(p.x + 15 * S, p.y + 15 * S), 15 * S, K_WHITE, 24, 2 * S);
        }
    });
    if (g_look.accent >= ACCENTS) {
        SettingRow("accentrgb", "Your colour", "Drag to pick. Saved when you let go.", "", 0, 320 * S, 34 * S, [&]() {
            static float hsv[3] = {-1, 0, 0};
            float r = ((g_look.rgb >> 16) & 255) / 255.0f, g = ((g_look.rgb >> 8) & 255) / 255.0f, b = (g_look.rgb & 255) / 255.0f;
            if (hsv[0] < 0) ImGui::ColorConvertRGBtoHSV(r, g, b, hsv[0], hsv[1], hsv[2]);
            bool ch = false;
            ImGui::SetNextItemWidth(150 * S); ch |= ImGui::SliderFloat("##hue", &hsv[0], 0, 1, "Hue");
            ImGui::SameLine(0, 8 * S); ImGui::SetNextItemWidth(150 * S); ch |= ImGui::SliderFloat("##sat", &hsv[1], 0.25f, 1, "Strength");
            if (ch) {
                ImGui::ColorConvertHSVtoRGB(hsv[0], hsv[1], std::max(0.75f, hsv[2]), r, g, b);
                g_look.rgb = ((unsigned)(r * 255) << 16) | ((unsigned)(g * 255) << 8) | (unsigned)(b * 255);
                ApplyLook(); g_lookDirty = false;   // live preview
            }
            if (ImGui::IsItemDeactivatedAfterEdit() || (!ImGui::IsAnyItemActive() && ch)) SaveLook();
        });
    }
    SettingRow("bg", "Menu background", "How much of the track shows through the menu. 100% is solid.", "", 0, 320 * S, 34 * S, [&]() {
        ImGui::SetNextItemWidth(320 * S);
        int op = g_look.opacity;
        if (ImGui::SliderInt("##opac", &op, 60, 100, "%d%%")) { g_look.opacity = op; ApplyLook(); g_lookDirty = false; }
        if (ImGui::IsItemDeactivatedAfterEdit()) SaveLook();
    });
    {   if (Btn("Reset the look", ImVec2(180 * S, 34 * S), B_SUBTLE)) { int sc = g_look.scale; g_look = Look(); g_look.scale = sc; SaveLook(); }
        Tip("Back to the Midnight theme, orange accent and the normal background."); }
    TxtWrap("Tip: drag the menu by its title to move it, double-click the title to put it back. Arrow keys or a gamepad work too: D-pad to move, A to press, B to go back, LB / RB to change page.", K_DIM, F.sm, w);
    CardEnd();
}

// ---------------------------------------------------------------- widget layouts: Race, Practice, Minimal (player.ini [layout.*])
const wchar_t* const g_layoutKeys[3] = { L"layout.race", L"layout.practice", L"layout.minimal" };
const char* const g_layoutNames[3] = { "Race", "Practice", "Minimal" };
bool LayoutSaved(int k) { return IniGet(PlayerIni(), g_layoutKeys[k], L"saved", L"") == L"1"; }
void SaveLayout(int k) {
    std::wstring f = PlayerIni();
    std::lock_guard<std::mutex> lk(g_wLock);
    for (int i = 0; i < W_COUNT; i++) {
        wchar_t b[96]; swprintf_s(b, L"%d,%.4f,%.4f,%.3f", g_w[i].on ? 1 : 0, g_w[i].x, g_w[i].y, g_w[i].s);
        WritePrivateProfileStringW(g_layoutKeys[k], Widen(g_wdefs[i].id).c_str(), b, f.c_str());
    }
    WritePrivateProfileStringW(g_layoutKeys[k], L"saved", L"1", f.c_str());
}
bool LoadLayout(int k) {
    if (!LayoutSaved(k)) return false;
    std::wstring f = PlayerIni();
    { std::lock_guard<std::mutex> lk(g_wLock);
      for (int i = 0; i < W_COUNT; i++) {
          std::wstring v = IniGet(f, g_layoutKeys[k], Widen(g_wdefs[i].id).c_str(), L"");
          int on = 0; float x = g_wdefs[i].x, y = g_wdefs[i].y, s = 1;
          if (!v.empty() && swscanf_s(v.c_str(), L"%d,%f,%f,%f", &on, &x, &y, &s) >= 1) { g_w[i] = {on != 0, x, y, s}; ClampWidget(i, g_w[i]); }
      } }
    SaveWidgets();
    Log("widgets: layout %s loaded", g_layoutNames[k]);
    return true;
}
bool AutoLayout() { return IniGet(PlayerIni(), L"ui", L"autolayout", L"0") == L"1"; }
void AutoLayoutTick() {   // a race starts or ends: switch layout, when that's on
    static int lastKind = -1;
    int s; { std::lock_guard<std::mutex> lk(g_raceLock); s = g_race.session; }
    int kind = s == 0 ? -1 : RaceSessionKind(s) ? 0 : 1;
    if (kind == lastKind || kind < 0) { if (kind >= 0) lastKind = kind; return; }
    lastKind = kind;
    if (AutoLayout() && LoadLayout(kind)) Notify(N_INFO, std::string(g_layoutNames[kind]) + " widget layout", true);
}

void LayoutsCard() {
    float S = G.S;
    CardBegin("##layouts", ImVec2(0, 0), "Layouts", K_BLUE);
    float w = Avail(), cw = (w - 2 * 12 * S) / 3;
    for (int k = 0; k < 3; k++) {
        if (k) ImGui::SameLine(0, 12 * S);
        ImGui::BeginGroup(); ImGui::PushID(k);
        ImVec2 p = ImGui::GetCursorScreenPos(); ImDrawList* dl = ImGui::GetWindowDrawList();
        bool saved = LayoutSaved(k);
        dl->AddRectFilled(p, ImVec2(p.x + cw, p.y + 92 * S), K_CARD2, 12 * S);
        DText(dl, F.bold, F.bold->FontSize, ImVec2(p.x + 14 * S, p.y + 10 * S), K_TEXT, g_layoutNames[k]);
        DText(dl, F.sm, F.sm->FontSize, ImVec2(p.x + 14 * S, p.y + 31 * S), saved ? K_GOOD : K_DIM, saved ? "Saved" : "Empty");
        ImGui::SetCursorScreenPos(ImVec2(p.x + 10 * S, p.y + 50 * S));
        float bw = (cw - 28 * S) / 2;
        if (Btn("Save", ImVec2(bw, 32 * S), B_NORMAL)) { SaveLayout(k); Note(std::string(g_layoutNames[k]) + " layout saved"); }
        Tip("Keep the widgets as they are now under this name.");
        ImGui::SameLine(0, 8 * S);
        if (Btn("Use", ImVec2(bw, 32 * S), B_PRIMARY, saved)) { LoadLayout(k); Note(std::string(g_layoutNames[k]) + " layout"); }
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + 92 * S)); ImGui::Dummy(ImVec2(cw, 0));
        ImGui::PopID(); ImGui::EndGroup();
    }
    Gap(4);
    bool on = AutoLayout();
    if (Toggle("autolayout", on)) WritePrivateProfileStringW(L"ui", L"autolayout", on ? L"0" : L"1", PlayerIni().c_str());
    ImGui::SameLine(0, 12 * S); ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 2 * S);
    Txt("Switch layout by session: Race in races, Practice otherwise", K_TEXT, F.body);
    CardEnd();
}

// ---------------------------------------------------------------- the newer widgets
int MyIndex(const RaceData& rd, int myNum) { for (size_t i = 0; i < rd.order.size(); i++) if (rd.order[i].num == myNum) return (int)i; return -1; }

bool GDelta(const GW& b, bool preview) {
    Ride r; { std::lock_guard<std::mutex> lk(g_rideLock); r = g_ride; }
    if (!r.have && !preview) return false;
    if (!r.have) { r.deltaOk = true; r.delta = -0.347f; }
    const float W = 0.20f, H = 0.052f;
    GFrame(b, W, H, K_GOOD);
    if (!r.deltaOk) { b.T("DELTA", 0.012f, 0.008f, 0.0115f, K_MUTED, true); b.T("after your best lap", 0.012f, 0.026f, 0.0125f, K_DIM); return true; }
    float d = r.delta; bool ahead = d <= 0;
    ImU32 c = ahead ? K_GOOD : K_BAD;
    char t[32]; sprintf_s(t, "%+.2f", d);
    b.T(t, W / 2, 0.006f, 0.022f, c, true, 1);
    float mid = W / 2, half = W / 2 - 0.012f, f = std::min(1.0f, fabsf(d) / 2.0f);
    b.R(0.012f, 0.037f, W - 0.012f, 0.044f, IM_COL32(255, 255, 255, 22), 3 * G.S);
    if (ahead) b.R(mid - half * f, 0.037f, mid, 0.044f, c, 3 * G.S); else b.R(mid, 0.037f, mid + half * f, 0.044f, c, 3 * G.S);
    b.R(mid - 0.0006f, 0.034f, mid + 0.0006f, 0.047f, K_WHITE);
    return true;
}

bool GGaps(const GW& b, bool preview) {
    RaceData rd; { std::lock_guard<std::mutex> lk(g_raceLock); rd.entries = g_race.entries; rd.order = g_race.order; rd.session = g_race.session; }
    int me = MyRaceNum(rd, Sess().rider), i = MyIndex(rd, me);
    if (i < 0 && !preview) return false;
    const float W = 0.17f, H = 0.078f;
    GFrame(b, W, H, K_BLUE);
    bool race = RaceSessionKind(rd.session);
    auto row = [&](float y, const char* label, int j) {
        b.T(label, 0.012f, y + 0.003f, 0.0105f, K_DIM, true);
        if (j < 0 || j >= (int)rd.order.size()) { b.T("-", W - 0.01f, y, 0.0135f, K_DIM, true, 2); return; }
        auto& o = rd.order[j]; auto& m = rd.order[i];
        b.T("P" + std::to_string(j + 1) + " " + EntryName(rd, o.num), 0.052f, y, 0.0130f, K_TEXT, false, 0, W - 0.115f);
        std::string g; ImU32 c = K_MUTED;
        if (race) { if (o.gapLaps != m.gapLaps) g = std::to_string(abs(o.gapLaps - m.gapLaps)) + "L"; else { int ms = abs(o.gap - m.gap); g = FmtLap(j < i ? -ms : ms, true); c = j < i ? K_BAD : K_GOOD; } }
        else if (o.best > 0 && m.best > 0) { g = FmtLap(o.best - m.best, true); c = o.best < m.best ? K_BAD : K_GOOD; }
        b.T(g, W - 0.01f, y, 0.0130f, c, true, 2);
    };
    if (i < 0) { b.T("AHEAD", 0.012f, 0.012f, 0.0105f, K_DIM, true); b.T("P2 Rider  -0.842", 0.052f, 0.009f, 0.013f, K_TEXT); b.T("BEHIND", 0.012f, 0.044f, 0.0105f, K_DIM, true); b.T("P4 Rider  +1.205", 0.052f, 0.041f, 0.013f, K_TEXT); return true; }
    row(0.010f, "AHEAD", i - 1);
    b.R(0.012f, 0.0385f, W - 0.01f, 0.0392f, IM_COL32(255, 255, 255, 18));
    row(0.044f, "BEHIND", i + 1 < (int)rd.order.size() ? i + 1 : -1);
    return true;
}

bool GSessionW(const GW& b, bool preview) {
    RaceData rd; { std::lock_guard<std::mutex> lk(g_raceLock); rd.session = g_race.session; rd.sessionLength = g_race.sessionLength; rd.sessionLaps = g_race.sessionLaps; rd.sessionTime = g_race.sessionTime; rd.order = g_race.order; }
    if (rd.session == 0 && !preview) return false;
    const float W = 0.13f, H = 0.058f;
    GFrame(b, W, H, K_WARN);
    b.T(Upper(rd.session ? SessionName(rd.session) : "Race 1"), 0.012f, 0.008f, 0.0110f, K_MUTED, true);
    std::string big = "-";
    if (rd.sessionLength > 0) {
        int left = std::max(0, rd.sessionLength - rd.sessionTime) / 1000;
        char t[32]; sprintf_s(t, "%d:%02d", left / 60, left % 60); big = t;
        if (rd.sessionLaps > 0 && left == 0) big = "+" + std::to_string(rd.sessionLaps) + " laps";
    } else if (rd.sessionLaps > 0) {
        int lead = rd.order.empty() ? 0 : rd.order[0].laps;
        big = "Lap " + std::to_string(std::min(lead + 1, rd.sessionLaps)) + "/" + std::to_string(rd.sessionLaps);
    } else if (preview) big = "12:34";
    b.T(big, 0.012f, 0.024f, 0.024f, K_TEXT, true);
    return true;
}

bool GLapChart(const GW& b, bool preview) {
    Ride r; { std::lock_guard<std::mutex> lk(g_rideLock); r = g_ride; }
    if (r.histN == 0 && !preview) return false;
    if (r.histN == 0) { int v[] = {131400, 129800, 130500, 0, 128900, 129300}; for (int i = 0; i < 6; i++) { r.hist[i] = v[i]; r.histBad[i] = v[i] == 0; } r.histN = 6; r.bestLap = 128900; }
    const float W = 0.17f, H = 0.10f;
    GFrame(b, W, H, K_GOOD);
    b.T("LAST LAPS", 0.012f, 0.008f, 0.0110f, K_MUTED, true);
    if (r.bestLap > 0) b.T(FmtLap(r.bestLap), W - 0.01f, 0.007f, 0.0125f, K_GOOD, true, 2);
    LapChart(b.dl, b.P(0.012f, 0.03f), b.P(W - 0.01f, H - 0.01f), r, 2 * G.S * b.s);
    return true;
}

// ---------------------------------------------------------------- keyboard and gamepad for the menu
WORD g_padWas = 0; bool g_navOn = false;
void FeedNav(bool menu) {
    ImGuiIO& io = ImGui::GetIO();
    bool front = GameInFront();
    bool on = menu && front;
    // the controller is read only while the menu is open and the game is in front: an Xbox pad (XInput), or any pad the game uses
    PadState ps; if (on && !g_comboRecording) ps = PadNow();
    bool havePad = ps.xinput || ps.dinput;
    if (on) { io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad; if (havePad) io.BackendFlags |= ImGuiBackendFlags_HasGamepad; else io.BackendFlags &= ~ImGuiBackendFlags_HasGamepad; }
    else io.ConfigFlags &= ~(ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad);
    auto key = [&](ImGuiKey k, bool down) { io.AddKeyEvent(k, on && down); };
    auto vk = [on](int v) { return on && (GetAsyncKeyState(v) & 0x8000) != 0; };
    bool typing = g_capture != CAP_NONE;
    key(ImGuiKey_UpArrow, !typing && vk(VK_UP)); key(ImGuiKey_DownArrow, !typing && vk(VK_DOWN));
    key(ImGuiKey_LeftArrow, !typing && vk(VK_LEFT)); key(ImGuiKey_RightArrow, !typing && vk(VK_RIGHT));
    key(ImGuiKey_Space, !typing && vk(VK_SPACE)); key(ImGuiKey_Enter, !typing && vk(VK_RETURN));
    key(ImGuiKey_Escape, vk(VK_ESCAPE)); key(ImGuiKey_Tab, !typing && vk(VK_TAB));
    WORD bt = ps.xinput ? ps.xb : ps.dinput ? DiAsXbox(ps) : 0;
    if (ps.xinput && ps.dinput) bt |= (WORD)(DiAsXbox(ps) & 0x000F);   // a D-pad that only shows through DirectInput
    key(ImGuiKey_GamepadDpadUp, bt & 0x0001); key(ImGuiKey_GamepadDpadDown, bt & 0x0002);
    key(ImGuiKey_GamepadDpadLeft, bt & 0x0004); key(ImGuiKey_GamepadDpadRight, bt & 0x0008);
    key(ImGuiKey_GamepadFaceDown, bt & 0x1000); key(ImGuiKey_GamepadFaceRight, bt & 0x2000);
    key(ImGuiKey_GamepadFaceLeft, bt & 0x4000); key(ImGuiKey_GamepadFaceUp, bt & 0x8000);
    float lx = ps.xinput ? ps.lx : ps.dx, ly = ps.xinput ? ps.ly : ps.dy;
    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickLeft, on && lx < -0.4f, on && lx < -0.4f ? -lx : 0);
    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickRight, on && lx > 0.4f, on && lx > 0.4f ? lx : 0);
    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickUp, on && ly > 0.4f, on && ly > 0.4f ? ly : 0);
    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickDown, on && ly < -0.4f, on && ly < -0.4f ? -ly : 0);
    // our own: LB / RB change page, B closes the menu (when nothing else wants it)
    WORD pressed = on ? (WORD)(bt & ~g_padWas) : 0;
    g_padWas = bt;
    if (on) {
        int idx = 0; for (int i = 0; i < g_pageOrderN; i++) if (g_pageOrder[i] == g_page) idx = i;
        if (pressed & 0x0100) { g_page = g_pageOrder[(idx + g_pageOrderN - 1) % g_pageOrderN]; g_capture = CAP_NONE; }
        if (pressed & 0x0200) { g_page = g_pageOrder[(idx + 1) % g_pageOrderN]; g_capture = CAP_NONE; }
        if ((pressed & 0x2000) && !ModalOpen() && g_capture == CAP_NONE) { g_menuOpen = false; Log("menu closed (gamepad)"); }
    }
    g_navOn = on;
}

// ---------------------------------------------------------------- controller settings: the open-menu combo, button layout
std::string ComboName(int kind, DWORD m) {
    if (!kind || !m) return "None";
    std::string s;
    auto add = [&](const char* n) { if (!s.empty()) s += " + "; s += n; };
    if (kind == 1) {
        static const struct { WORD b; const char* n; } xb[] = { {0x0100, "LB"}, {0x0200, "RB"}, {0x0020, "Back"}, {0x0010, "Start"}, {0x1000, "A"}, {0x2000, "B"}, {0x4000, "X"}, {0x8000, "Y"},
            {0x0040, "Left stick"}, {0x0080, "Right stick"}, {0x0001, "D-pad up"}, {0x0002, "D-pad down"}, {0x0004, "D-pad left"}, {0x0008, "D-pad right"} };
        for (auto& x : xb) if (m & x.b) add(x.n);
    } else for (int i = 0; i < 32; i++) if (m & (1u << i)) add(("Button " + std::to_string(i + 1)).c_str());
    return s;
}
void SaveCombo(int kind, DWORD m) {
    wchar_t v[32] = L""; if (kind && m) swprintf_s(v, L"%c:%X", kind == 1 ? L'x' : L'd', m);
    WritePrivateProfileStringW(L"menu", L"pad_combo", v, PlayerIni().c_str());
    g_comboMask = m; g_comboKind = m ? kind : 0;
    Log("menu: controller combo %s", ComboName(kind, m).c_str());
}
void GuiPadSettings() {
    float S = G.S;
    static bool rec = false, saw = false; static DWORD recAt = 0, ux = 0, ud = 0; static bool viaX = false;
    if (rec) {
        PadState s = PadNow();
        bool any = s.xb || s.db;
        if (any) { if (!saw) viaX = s.xinput && s.xb; saw = true; ux |= s.xb; ud |= s.db; }
        if (saw && !any) { rec = false; g_comboRecording = false; if (viaX ? ux : ud) SaveCombo(viaX ? 1 : 2, viaX ? ux : ud); }
        else if (GetTickCount() - recAt > 10000) { rec = false; g_comboRecording = false; Note("No controller buttons pressed: the combo wasn't changed"); }
    }
    int kind = g_comboKind; DWORD m = g_comboMask;
    std::string sub = rec ? (saw ? "Holding: " + ComboName(viaX ? 1 : 2, viaX ? ux : ud) + "  (let go to save)" : "Hold the buttons together now, then let go...")
                    : kind ? ComboName(kind, m) + (((m & (m - 1)) == 0) ? "  (one button: the game gets it too)" : "") : "Off";
    SettingRow("padcombo", "Controller combo", "Hold these controller buttons together to open or close this menu. Pick buttons you don't ride with, e.g. Back + Start.", sub, rec ? K_ACCENT : K_DIM, 250 * S, 36 * S, [&]() {
        if (Btn(rec ? "Waiting..." : "Set combo", ImVec2(150 * S, 36 * S), rec ? B_SUBTLE : B_PRIMARY, !rec)) { rec = true; saw = false; ux = ud = 0; recAt = GetTickCount(); g_comboRecording = true; }
        ImGui::SameLine(0, 8 * S);
        if (Btn("Clear", ImVec2(90 * S, 36 * S), B_SUBTLE, !rec && kind)) SaveCombo(0, 0);
    });
    int lay = g_padLayout;
    SettingRow("padlayout", "Controller buttons", "For moving around this menu with a controller that isn't an Xbox pad: which button is confirm (A / Cross) and back (B / Circle). The D-pad or left stick moves, LB / RB change page.", "", 0, 260 * S, 34 * S, [&]() {
        int k = Segmented("##padlay", {"Xbox order", "PlayStation"}, lay, 260 * S);
        if (k >= 0 && k != lay) { g_padLayout = k; WritePrivateProfileStringW(L"menu", L"pad_layout", k == 1 ? L"playstation" : L"xbox", PlayerIni().c_str()); }
    });
    bool sh = g_shareAll;
    SettingRow("shareall", "Share my all-server stats", "Lets other riders see your tracks, laps and race results from every server in their menu. Off: they only see what you've ridden on the server they're on. You always see your own.", sh ? "On: other riders can see them" : "Off: only you", sh ? K_ACCENT : K_DIM, 64 * S, 24 * S, [&]() {
        if (Toggle("shareall", sh)) {
            g_shareAll = !sh;
            WritePrivateProfileStringW(L"privacy", L"share_all", sh ? L"0" : L"1", PlayerIni().c_str());
            g_ridesDue = true; g_ridesForce = true;
            Log("privacy: all-server stats %s", sh ? "private" : "shared with other riders");
        }
    });
}

// ---------------------------------------------------------------- telemetry widget (rows picked on the Widgets page)
bool GTelem(const GW& b, bool preview) {
    Ride r; { std::lock_guard<std::mutex> lk(g_rideLock); r = g_ride; }
    if (!r.have && !preview) return false;
    if (!r.have) {
        r.throttle = 0.82f; r.fbrake = 0.05f; r.rbrake = 0.3f; r.clutch = 0.0f; r.steer = -7; r.rpm = 10400; r.maxRpm = 13000; r.gear = 3;
        r.suspF = 0.18f; r.suspFmax = 0.30f; r.suspR = 0.22f; r.suspRmax = 0.32f; r.engT = 96; r.waterT = 84; r.fuel = 4.2f; r.roll = 0.42f; r.pitch = 0.12f; r.gLat = 0.8f; r.gLon = -0.4f;
        for (int i = 0; i < 90; i++) { r.hTh[i] = 0.5f + 0.45f * sinf(i * 0.12f); r.hFb[i] = i % 40 > 30 ? 0.7f : 0; r.hRb[i] = i % 40 > 28 ? 0.5f : 0; } r.hN = 90;
    }
    const float W = 0.17f, H = g_wdefs[W_TELEM].h;
    GFrame(b, W, H, K_BLUE);
    b.T("TELEMETRY", 0.012f, 0.009f, 0.0110f, K_MUTED, true);
    char gb[8]; sprintf_s(gb, "%s", r.gear <= 0 ? "N" : std::to_string(r.gear).c_str());
    b.T(std::string("GEAR ") + gb, W - 0.01f, 0.008f, 0.0115f, K_ACCENT2, true, 2);
    float y = 0.030f;
    const ImU32 cTh = K_GOOD, cFb = K_BAD, cRb = IM_COL32(255, 150, 60, 255), cCl = K_BLUE;
    if (g_wTelemGraph) {   // throttle and brakes over the last ~3.5 s
        ImVec2 p = b.P(0.012f, y), q = b.P(W - 0.01f, y + 0.050f);
        b.dl->AddRectFilled(p, q, IM_COL32(0, 0, 0, 70), 6 * G.S * b.s);
        for (int k = 1; k < 4; k++) { float gy = p.y + (q.y - p.y) * k / 4; b.dl->AddLine(ImVec2(p.x + 4, gy), ImVec2(q.x - 4, gy), IM_COL32(255, 255, 255, 12), 1); }
        auto line = [&](const float* v, ImU32 col) {
            if (r.hN < 2) return;
            std::vector<ImVec2> pts;
            for (int i = 0; i < r.hN; i++) pts.push_back(ImVec2(p.x + 3 + (q.x - p.x - 6) * (i + 90 - r.hN) / 89.0f, q.y - 3 - (q.y - p.y - 6) * std::min(1.0f, std::max(0.0f, v[i]))));
            b.dl->AddPolyline(pts.data(), (int)pts.size(), col, 0, 1.6f * G.S * b.s);
        };
        line(r.hRb, Alpha(cRb, 0.9f)); line(r.hFb, cFb); line(r.hTh, cTh);
        y += 0.058f;
    }
    auto bar = [&](const char* label, float f, ImU32 col, const std::string& val, bool centred = false) {
        b.T(label, 0.012f, y, 0.0112f, K_MUTED, false, 0, 0.058f);
        float x0 = 0.072f, x1 = W - 0.046f, yb = y + 0.0055f, yb2 = y + 0.0115f;
        b.R(x0, yb, x1, yb2, IM_COL32(255, 255, 255, 20), 3 * G.S * b.s);
        if (centred) {
            float m = (x0 + x1) / 2, w = (x1 - x0) / 2 * std::min(1.0f, std::max(-1.0f, f));
            if (w < 0) b.R(m + w, yb, m, yb2, col, 3 * G.S * b.s); else b.R(m, yb, m + w, yb2, col, 3 * G.S * b.s);
            b.R(m - 0.0005f, yb - 0.002f, m + 0.0005f, yb2 + 0.002f, K_WHITE);
        } else if (f > 0.005f) b.R(x0, yb, x0 + (x1 - x0) * std::min(1.0f, f), yb2, col, 3 * G.S * b.s);
        b.T(val, W - 0.01f, y - 0.0005f, 0.0118f, K_TEXT, true, 2);
        y += 0.0205f;
    };
    auto pct = [](float f) { return std::to_string((int)(std::min(1.0f, std::max(0.0f, f)) * 100 + 0.5f)) + "%"; };
    auto deg = [](float rad) { return std::to_string((int)(rad * 57.2958f + (rad >= 0 ? 0.5f : -0.5f))) + "\xC2\xB0"; };
    for (int i = 0; i < TR_COUNT; i++) {
        if (!(g_wTelem & (1 << i))) continue;
        char v[32];
        switch (i) {
        case TR_THROTTLE: bar("Throttle", r.throttle, cTh, pct(r.throttle)); break;
        case TR_FBRAKE: bar("Front brk", r.fbrake, cFb, pct(r.fbrake)); break;
        case TR_RBRAKE: bar("Rear brk", r.rbrake, cRb, pct(r.rbrake)); break;
        case TR_CLUTCH: bar("Clutch", r.clutch, cCl, pct(r.clutch)); break;
        case TR_STEER: sprintf_s(v, "%+.0f\xC2\xB0", r.steer); bar("Steering", r.steer / 30.0f, K_ACCENT, v, true); break;
        case TR_RPM: { int mx = r.maxRpm > 0 ? r.maxRpm : 14000; float f = (float)r.rpm / mx; bar("RPM", f, f > 0.92f ? K_BAD : f > 0.8f ? K_WARN : K_ACCENT, std::to_string(r.rpm)); break; }
        case TR_GEAR: bar("Gear", r.gears > 0 ? (float)r.gear / r.gears : r.gear / 5.0f, K_ACCENT2, gb); break;
        case TR_SUSPF: { float f = r.suspFmax > 0 ? 1 - r.suspF / r.suspFmax : 0; bar("Front sus", f, IM_COL32(120, 200, 255, 255), pct(f)); break; }
        case TR_SUSPR: { float f = r.suspRmax > 0 ? 1 - r.suspR / r.suspRmax : 0; bar("Rear sus", f, IM_COL32(120, 200, 255, 255), pct(f)); break; }
        case TR_ENGT: sprintf_s(v, "%d\xC2\xB0" "C", (int)r.engT); bar("Engine", r.engT / 130.0f, r.engT > 110 ? K_BAD : K_WARN, v); break;
        case TR_WATERT: sprintf_s(v, "%d\xC2\xB0" "C", (int)r.waterT); bar("Water", r.waterT / 120.0f, r.waterT > 100 ? K_BAD : K_BLUE, v); break;
        case TR_FUEL: sprintf_s(v, "%.1f L", r.fuel); bar("Fuel", r.fuel / 7.0f, r.fuel < 1 ? K_BAD : K_GOOD, v); break;
        case TR_LEAN: bar("Lean", r.roll / 1.05f, K_ACCENT, deg(r.roll), true); break;
        case TR_PITCH: bar("Pitch", r.pitch / 0.8f, K_ACCENT2, deg(r.pitch), true); break;
        case TR_GFORCE: { float g = sqrtf(r.gLat * r.gLat + r.gLon * r.gLon); sprintf_s(v, "%.1f G", g); bar("G-force", g / 2.5f, g > 1.5f ? K_WARN : K_GOOD, v); break; }
        }
    }
    return true;
}

// pick what the telemetry and server widgets show (Widgets page)
void WidgetRowsCard() {
    float S = G.S;
    CardBegin("##wrows", ImVec2(0, 0), "What the widgets show", K_BLUE);
    bool changed = false;
    auto chips = [&](const char* id, const char* const* names, int count, int& mask) {
        ImGui::PushID(id);
        float x0 = ImGui::GetCursorPosX(), maxX = x0 + Avail(), x = x0;
        for (int i = 0; i < count; i++) {
            float w = PillW(names[i]) + 22 * S;
            if (x > x0 && x + w > maxX) { x = x0; } else if (x > x0) ImGui::SameLine(0, 8 * S);
            ImGui::PushID(i);
            bool on = (mask & (1 << i)) != 0;
            if (Pill(std::string(on ? "\xE2\x9C\x93 " : "") + names[i], on, K_BLUE)) { mask ^= (1 << i); changed = true; }
            ImGui::PopID();
            x += w + 8 * S;
        }
        ImGui::PopID();
    };
    Txt("PC performance rows", K_TEXT, F.semi); Gap(2);
    chips("perf", g_perfNames, PR_COUNT, g_wPerf);
    Gap(4);
    {   bool pg = g_wPerfGraph;
        if (Toggle("pgraph", pg)) { g_wPerfGraph = !g_wPerfGraph; changed = true; }
        ImGui::SameLine(0, 12 * S); ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 2 * S);
        Txt("Frame time graph on top", K_TEXT, F.body); }
    Gap(8);
    Txt("Bike telemetry rows", K_TEXT, F.semi); Gap(2);
    chips("telem", g_telemNames, TR_COUNT, g_wTelem);
    Gap(4);
    bool graph = g_wTelemGraph;
    if (Toggle("tgraph", graph)) { g_wTelemGraph = !g_wTelemGraph; changed = true; }
    ImGui::SameLine(0, 12 * S); ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 2 * S);
    Txt("Throttle and brake graph on top", K_TEXT, F.body);
    Gap(8);
    Txt("Server widget rows", K_TEXT, F.semi); Gap(2);
    chips("srv", g_serverRowNames, SR_COUNT, g_wServerRows);
    if (changed) { std::lock_guard<std::mutex> lk(g_wLock); SizeTelem(); SizeServer(); SizePerf(); for (int i = 0; i < W_COUNT; i++) ClampWidget(i, g_w[i]); }
    if (changed) SaveWidgets();
    CardEnd();
}
