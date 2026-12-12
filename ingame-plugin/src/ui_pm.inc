// ================================================================ Messages: private chat with riders on the same server
// The manager relays them (nothing is saved anywhere). Both riders need the MXB plugin, with private messages on.

int PmUnread() { std::lock_guard<std::mutex> lk(g_pmLock); int n = 0; for (auto& th : g_pm) n += th.unread; return n; }

void OpenPm(int num, const std::string& name) {
    { std::lock_guard<std::mutex> lk(g_pmLock); PmThreadLocked(name, num).unread = 0; g_pmOpen = name; }
    g_page = P_MESSAGES; g_capture = CAP_PM;
}

void PmSend(const PmThread& th, const std::string& text) {
    {   std::lock_guard<std::mutex> lk(g_pmLock);
        auto& t = PmThreadLocked(th.name, th.num);
        PmMsg m; m.mine = true; m.when = NowHM(); m.text = text; m.state = 1; t.msgs.push_back(m); t.at = GetTickCount();
        g_pmPending.push_back(th.name); }
    Ask("pm", {{"to", std::to_string(th.num)}, {"toname", th.name}, {"text", text}});
    Log("pm: sent to #%d (%d chars)", th.num, (int)text.size());
}

void GPageMessages() {
    float S = G.S;
    ServerInfo srv = Srv();
    if (!srv.mxb) { Empty("\xEE\xA2\xBD", "Private messages", "Join a server running the MXB Server Manager to message the riders on it who have the MXB plugin."); return; }
    if (srv.pm == -1) { Empty("\xEE\xA2\xBD", "Update the server's manager", "Private messages need MXB Server Manager 1.4.0 or newer on this server."); return; }
    if (srv.pm == 0) { Empty("\xEE\xA2\xBD", "Private messages are off here", "This server's owner turned private messages off."); return; }

    std::vector<PmThread> threads; std::string open;
    { std::lock_guard<std::mutex> lk(g_pmLock); threads = g_pm; open = g_pmOpen; }
    std::vector<PlayerRow> online; { std::lock_guard<std::mutex> lk(g_stateLock); online = g_players; }
    std::string me; { std::lock_guard<std::mutex> lk(g_sessionLock); me = g_session.rider; }
    std::sort(threads.begin(), threads.end(), [](const PmThread& a, const PmThread& b) { return a.at > b.at; });
    auto onlineRow = [&](const std::string& n) -> const PlayerRow* { for (auto& p : online) if (p.name == n) return &p; return nullptr; };

    float h = ImGui::GetContentRegionAvail().y, lw = 330 * S;
    // ---- left: conversations, then everyone you can message
    CardBegin("##pmlist", ImVec2(lw, h), nullptr, K_ACCENT, true);
    if (!Setting("pm")) { Txt("Your private messages are off (Settings), so nobody can message you.", K_WARN, F.sm, Avail()); Gap(4); }
    auto rowFn = [&](const std::string& name, int num, const std::string& sub, int unread, bool can, int id) {
        ImGui::PushID(id);
        ImVec2 p = ImGui::GetCursorScreenPos(); float w = Avail(), rh = 54 * S;
        bool cur = name == open;
        if (ImGui::InvisibleButton("##t", ImVec2(w, rh), ImGuiButtonFlags_EnableNav)) OpenPm(num, name);
        bool hot = ImGui::IsItemHovered();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        if (cur) GradRect(dl, p, ImVec2(p.x + w, p.y + rh), Alpha(K_ACCENT, 0.20f), Alpha(K_ACCENT, 0.05f), 10 * S);
        else if (hot) dl->AddRectFilled(p, ImVec2(p.x + w, p.y + rh), Alpha(K_WHITE, 0.05f), 10 * S);
        Avatar(dl, ImVec2(p.x + 26 * S, p.y + rh / 2), 17 * S, name, can ? K_BLUE : K_DIM);
        DText(dl, unread ? F.bold : F.semi, F.semi->FontSize, ImVec2(p.x + 52 * S, p.y + 8 * S), can ? K_TEXT : K_MUTED, name, 0, w - 110 * S);
        DText(dl, F.sm, F.sm->FontSize, ImVec2(p.x + 52 * S, p.y + 30 * S), unread ? K_TEXT : K_DIM, sub, 0, w - 110 * S);
        if (unread) ChipAt(dl, ImVec2(p.x + w - TextSz(F.smB, std::to_string(unread)).x - 26 * S, p.y + 16 * S), std::to_string(unread), K_ACCENT);
        ImGui::PopID();
    };
    Caps("Conversations"); Gap(2);
    if (threads.empty()) { Txt("No messages yet.", K_DIM, F.sm); Gap(4); }
    int id = 0;
    for (auto& th : threads) {
        const PlayerRow* pr = onlineRow(th.name);
        std::string sub = th.msgs.empty() ? "" : (th.msgs.back().mine ? "You: " : "") + th.msgs.back().text;
        if (!pr) sub = "Left the server";
        rowFn(th.name, pr ? pr->num : th.num, sub, th.unread, pr && pr->pmok, id++);
    }
    Gap(6); Divider(); Caps("Message someone"); Gap(2);
    int shown = 0;
    for (auto& p : online) {
        if (p.name == me || !p.pmok) continue;
        bool has = false; for (auto& th : threads) if (th.name == p.name) has = true;
        if (has) continue;
        rowFn(p.name, p.num, "#" + std::to_string(p.num) + (IsFriend(p.name) ? "  -  friend" : ""), 0, true, 1000 + p.num);
        shown++;
    }
    if (!shown) Txt("Nobody else here has the MXB plugin with private messages on.", K_DIM, F.sm, Avail());
    CardEnd();
    ImGui::SameLine(0, 14 * S);

    // ---- right: the open conversation
    const PmThread* th = nullptr; for (auto& x : threads) if (x.name == open) th = &x;
    if (!th) { ImGui::BeginGroup(); Empty("\xEE\xA2\xBD", "Pick someone to chat with", "Private messages only show to the two of you. The server doesn't keep them, and staff don't see them."); ImGui::EndGroup(); return; }
    {   std::lock_guard<std::mutex> lk(g_pmLock); for (auto& x : g_pm) if (x.name == open) x.unread = 0; }
    const PlayerRow* pr = onlineRow(th->name);
    bool can = pr && pr->pmok, blocked = PmIsBlocked(th->name);
    CardBegin("##pmthread", ImVec2(0, h), nullptr, K_BLUE, false);
    {   ImVec2 p = ImGui::GetCursorScreenPos(); float w = Avail(); ImDrawList* dl = ImGui::GetWindowDrawList();
        Avatar(dl, ImVec2(p.x + 20 * S, p.y + 20 * S), 20 * S, th->name, K_BLUE);
        DText(dl, F.title, 19 * S, ImVec2(p.x + 50 * S, p.y + 1 * S), K_TEXT, th->name, 0, w - 300 * S);
        DText(dl, F.sm, F.sm->FontSize, ImVec2(p.x + 50 * S, p.y + 26 * S), can ? K_GOOD : K_DIM,
              pr ? (can ? "#" + std::to_string(pr->num) + "  -  on the server" : "#" + std::to_string(pr->num) + "  -  not taking messages") : "Not on the server");
        ImGui::SetCursorScreenPos(ImVec2(p.x + w - 230 * S, p.y + 2 * S));
        if (Btn(blocked ? "Unblock" : "Block", ImVec2(110 * S, 36 * S), blocked ? B_NORMAL : B_SUBTLE)) {
            PmSetBlocked(th->name, !blocked); Note(blocked ? "Unblocked" : th->name + " is blocked: you won't see their messages");
        }
        Tip("Blocked riders' messages are dropped on your PC.");
        ImGui::SameLine(0, 8 * S);
        if (Btn("Report", ImVec2(110 * S, 36 * S), B_DANGER, pr != nullptr, IC_FLAG)) OpenReport(pr->num, pr->name);
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + 52 * S)); }
    Divider();
    float listH = ImGui::GetContentRegionAvail().y - 66 * S;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(10, 12, 16, 255));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10 * S);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14 * S, 12 * S));
    ImGui::BeginChild("##pmmsgs", ImVec2(0, listH), ImGuiChildFlags_AlwaysUseWindowPadding);
    static size_t lastN = 0; static std::string lastName;
    if (th->msgs.empty()) Txt("Say hi. Only " + th->name + " sees this.", K_DIM);
    for (size_t i = 0; i < th->msgs.size(); i++) {
        auto& m = th->msgs[i];
        float aw = Avail(), maxW = aw * 0.68f;
        ImVec2 ts = F.body->CalcTextSizeA(F.body->FontSize, FLT_MAX, maxW - 24 * S, m.text.c_str());
        float bw = std::max(ts.x, TextSz(F.sm, m.when + (m.state == 1 ? "  sending..." : "")).x) + 24 * S, bh = ts.y + 34 * S;
        ImVec2 p = ImGui::GetCursorScreenPos(); ImDrawList* dl = ImGui::GetWindowDrawList();
        float x = m.mine ? p.x + aw - bw : p.x;
        ImU32 bg = m.mine ? (m.state == 2 ? Alpha(K_BAD, 0.25f) : Mix(K_ACCENT, IM_COL32(20, 23, 31, 255), 0.55f)) : K_CARD2;
        dl->AddRectFilled(ImVec2(x, p.y), ImVec2(x + bw, p.y + bh), bg, 12 * S);
        dl->AddText(F.body, F.body->FontSize, ImVec2(x + 12 * S, p.y + 8 * S), K_TEXT, m.text.c_str(), nullptr, maxW - 24 * S);
        std::string foot = m.when + (m.state == 1 ? "  sending..." : "");
        DText(dl, F.sm, F.sm->FontSize, ImVec2(x + 12 * S, p.y + bh - 21 * S), m.mine ? Alpha(K_WHITE, 0.6f) : K_DIM, foot);
        ImGui::Dummy(ImVec2(aw, bh));
        if (m.state == 2) { ImVec2 q = ImGui::GetCursorScreenPos(); DText(ImGui::GetWindowDrawList(), F.sm, F.sm->FontSize, ImVec2(q.x + aw, q.y), K_BAD, "Not delivered: " + m.error, 2, aw); ImGui::Dummy(ImVec2(aw, 18 * S)); }
        ImGui::Dummy(ImVec2(1, 6 * S));
    }
    if (th->msgs.size() != lastN || th->name != lastName) { ImGui::SetScrollHereY(1.0f); lastN = th->msgs.size(); lastName = th->name; }
    ImGui::EndChild();
    ImGui::PopStyleVar(2); ImGui::PopStyleColor();
    Gap(2);
    std::string typed; { std::lock_guard<std::mutex> lk(g_typeLock); typed = g_typePm; }
    float mw = Avail();
    std::string ph = can ? "Click here and type a message to " + th->name : "You can't message them right now";
    GField(CAP_PM, typed, ph.c_str(), mw - 110 * S);
    ImGui::SameLine(0, 10 * S);
    bool enter = g_capture == CAP_PM && g_submit.exchange(false);
    bool ok = can && !Trim(typed).empty();
    if ((Btn("Send", ImVec2(100 * S, 42 * S), B_PRIMARY, ok, IC_SEND) || enter) && ok) {
        PmSend(*th, Trim(typed));
        std::lock_guard<std::mutex> lk(g_typeLock); g_typePm.clear();
    }
    CardEnd();
}
