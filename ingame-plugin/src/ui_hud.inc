// ================================================================ ImGui HUD: on-track widgets, edit mode, notices, pop-ups, and the frame entry

ImFont* HudFont(float px, bool bold) {
    if (bold) return px <= 19 * G.S ? F.bold : px <= 34 * G.S ? F.title : F.hudB;
    return px <= 19 * G.S ? F.body : F.hud;
}

// drawing inside a widget: positions in the widget's own units (like the classic WBox), times its scale
struct GW {
    float x, y, s; ImDrawList* dl;
    ImVec2 P(float a, float b) const { return U2P(x + a * s, y + b * s); }
    float Py(float v) const { return v * s * G.uh; }   // a y-unit length in pixels
    void R(float a, float b, float c, float d, ImU32 col, float r = 0, ImDrawFlags fl = 0) const { dl->AddRectFilled(P(a, b), P(c, d), col, r, fl); }
    void T(const std::string& t, float a, float b, float size, ImU32 col, bool bold = false, int align = 0, float maxW = 0) const {
        float px = Py(size); DText(dl, HudFont(px, bold), px, P(a, b), col, t, align, maxW > 0 ? maxW * s * G.uw : 0);
    }
};
ImU32 WBgCol() { int a = g_wAlpha == 0 ? 120 : g_wAlpha == 2 ? 250 : 200; return IM_COL32(12, 14, 19, a); }
void GFrame(const GW& b, float w, float h, ImU32 accent) {
    ImVec2 p = b.P(0, 0), q = b.P(w, h);
    float r = std::min(12 * G.S * b.s, (q.y - p.y) / 3);
    if (g_wAlpha > 0) Shadow(b.dl, p, q, r, 10 * G.S * b.s, g_wAlpha == 2 ? 0.35f : 0.2f);
    b.dl->AddRectFilled(p, q, WBgCol(), r);
    // depth: a soft light from the top, a glow of the accent in the corner, a bright top edge and a dark bottom edge
    float hh = std::min(q.y - p.y, 34 * G.S * b.s);
    GradRectA(b.dl, p, ImVec2(q.x, p.y + hh), Alpha(K_WHITE, g_wAlpha == 0 ? 0.035f : 0.055f), Alpha(K_WHITE, 0.0f), r, true);
    GradRectA(b.dl, p, ImVec2(p.x + (q.x - p.x) * 0.5f, q.y), Alpha(accent, 0.10f), Alpha(accent, 0.0f), r, false);
    b.dl->AddRect(p, q, Alpha(K_WHITE, 0.08f), r);
    b.dl->AddLine(ImVec2(p.x + r, p.y + 0.5f), ImVec2(q.x - r, p.y + 0.5f), Alpha(K_WHITE, 0.14f), 1);
    b.dl->AddLine(ImVec2(p.x + r, q.y - 0.5f), ImVec2(q.x - r, q.y - 0.5f), IM_COL32(0, 0, 0, 90), 1);
    b.dl->AddRectFilled(ImVec2(p.x, p.y + r), ImVec2(p.x + 3 * G.S * b.s, q.y - r), accent, 2 * G.S);
}
// a rounded progress bar
void GBar(const GW& b, float a, float y0, float c, float y1, float f, ImU32 col, ImU32 col2 = 0) {
    ImVec2 p = b.P(a, y0), q = b.P(c, y1);
    float r = (q.y - p.y) / 2;
    b.dl->AddRectFilled(p, q, IM_COL32(255, 255, 255, 22), r);
    f = std::min(1.0f, std::max(0.0f, f));
    if (f <= 0) return;
    ImVec2 e(p.x + std::max(q.y - p.y, (q.x - p.x) * f), q.y);
    if (col2) GradRect(b.dl, p, e, col, col2, r); else b.dl->AddRectFilled(p, e, col, r);
}

bool GServer(const GW& b, bool preview) {
    Session s = Sess(); ServerInfo srv = Srv();
    bool info = srv.mxb && HaveInfo();
    const float W = 0.20f, H = g_wdefs[W_SERVER].h;
    GFrame(b, W, H, srv.mxb ? K_ACCENT : K_BLUE);
    // header: status dot, server name, clock
    std::string name = s.online ? (srv.server.empty() ? s.server : srv.server) : preview && s.track.empty() ? "Server name" : "Testing offline";
    bool up = !info || InfoGet("running") != "0";
    ImVec2 c = b.P(0.0175f, 0.0195f);
    b.dl->AddCircleFilled(c, b.Py(0.0062f), Alpha(s.online ? (up ? K_GOOD : K_BAD) : K_DIM, 0.25f), 16);
    b.dl->AddCircleFilled(c, b.Py(0.0036f), s.online ? (up ? K_GOOD : K_BAD) : K_DIM, 16);
    b.T(name, 0.028f, 0.009f, 0.0160f, K_TEXT, true, 0, W - (g_wClock ? 0.085f : 0.04f));
    if (g_wClock) b.T(Clock(), W - 0.01f, 0.009f, 0.0160f, K_MUTED, true, 2);
    b.R(0.012f, 0.036f, W - 0.01f, 0.0366f, IM_COL32(255, 255, 255, 20));
    RaceData rd; { std::lock_guard<std::mutex> lk(g_raceLock); rd.session = g_race.session; rd.sessionLength = g_race.sessionLength; rd.sessionLaps = g_race.sessionLaps; rd.sessionTime = g_race.sessionTime; rd.order = g_race.order; rd.entries = g_race.entries; rd.conditions = g_race.conditions; rd.airTemp = g_race.airTemp; }
    Ride r; { std::lock_guard<std::mutex> lk(g_rideLock); r = g_ride; }
    float y = 0.043f;
    auto row = [&](const char* icon, ImU32 ic, const std::string& label, const std::string& value, ImU32 vc) {
        if (G.icons) { float px = b.Py(0.0125f); Icon(b.dl, icon, b.P(0.012f, y + 0.001f), ic, px); }
        b.T(label, 0.032f, y, 0.0122f, K_MUTED, false, 0, 0.07f);
        b.T(value, W - 0.01f, y - 0.0005f, 0.0128f, vc, true, 2, W - 0.10f);
        y += 0.0215f;
    };
    for (int i = 0; i < SR_COUNT; i++) {
        if (!(g_wServerRows & (1 << i))) continue;
        switch (i) {
        case SR_TRACK: row(IC_PIN, K_ACCENT, "Track", info && !InfoGet("track").empty() ? InfoGet("track") : s.track.empty() ? "-" : s.track, K_TEXT); break;
        case SR_SESSION: {
            std::string v = rd.session ? SessionName(rd.session) : info && !InfoGet("session").empty() ? InfoGet("session") : "-";
            if (rd.sessionLength > 0) { int left = std::max(0, rd.sessionLength - rd.sessionTime) / 1000; char tl[32]; sprintf_s(tl, "  %d:%02d left", left / 60, left % 60); v += tl; }
            else if (rd.sessionLaps > 0) v += "  " + std::to_string(rd.sessionLaps) + " laps";
            row(IC_TIMER, K_BLUE, "Session", v, K_TEXT); break; }
        case SR_RIDERS: {
            std::string pt = info ? PlayersText() : rd.entries.empty() ? "" : std::to_string(rd.entries.size());
            row(IC_PEOPLE, K_GOOD, "Riders", pt.empty() ? "-" : pt, K_TEXT); break; }
        case SR_STAFF: {
            std::string st = info ? InfoGet("staff") : "";
            if (!info) break;
            // "Owner:1:#ff6a13;Admin:2:#..." -> "1 owner, 2 admin"
            std::string v; int total = 0;
            for (size_t p0 = 0; p0 < st.size();) { size_t e = st.find(';', p0); if (e == std::string::npos) e = st.size(); std::string part = st.substr(p0, e - p0);
                size_t c1 = part.find(':'); if (c1 != std::string::npos) { int n = atoi(part.c_str() + c1 + 1); total += n; if (!v.empty()) v += ", "; v += std::to_string(n) + " " + part.substr(0, c1); } p0 = e + 1; }
            row(IC_SHIELD, K_WARN, "Staff", total ? v : "none online", total ? K_WARN : K_DIM); break; }
        case SR_YOU: {
            int me = MyRaceNum(rd, s.rider), pos = 0; for (size_t k = 0; k < rd.order.size(); k++) if (rd.order[k].num == me) pos = (int)k + 1;
            std::string v = (pos ? "P" + std::to_string(pos) + "   " : "") + (r.bestLap > 0 ? "best " + FmtLap(r.bestLap) : std::to_string(r.laps) + " laps");
            row(IC_FLAG, K_ACCENT2, "You", v, r.bestLap > 0 ? K_GOOD : K_TEXT); break; }
        case SR_WEATHER: {
            static const char* cond[] = {"Clear", "Cloudy", "Rainy"};
            std::string v = rd.conditions >= 0 && rd.conditions < 3 ? cond[rd.conditions] : "-";
            if (rd.airTemp > -50) { char tb[16]; sprintf_s(tb, "  %d\xC2\xB0" "C", (int)(rd.airTemp + 0.5f)); v += tb; }
            row(IC_GLOBE, K_BLUE, "Weather", v, K_TEXT); break; }
        }
    }
    return true;
}

bool GSpeed(const GW& b, bool preview) {
    Ride r; { std::lock_guard<std::mutex> lk(g_rideLock); r = g_ride; }
    if (!r.have && !preview) return false;
    if (!r.have) { r.speed = 18.6f; r.gear = 3; r.rpm = 9200; r.maxRpm = 13000; }
    const float W = 0.15f, H = 0.105f;
    GFrame(b, W, H, K_ACCENT);
    float v = r.speed * (g_wMph ? 2.23694f : 3.6f);
    b.T(std::to_string((int)(v + 0.5f)), 0.054f, 0.004f, 0.052f, K_TEXT, true, 1);
    b.T(g_wMph ? "MPH" : "KM/H", 0.054f, 0.060f, 0.0115f, K_MUTED, true, 1);
    // gear in an orange box
    ImVec2 g0 = b.P(0.103f, 0.012f), g1 = b.P(0.142f, 0.070f);
    GradRect(b.dl, g0, g1, Alpha(K_ACCENT, 0.30f), Alpha(K_ACCENT, 0.12f), 8 * G.S * b.s, true);
    b.dl->AddRect(g0, g1, Alpha(K_ACCENT, 0.6f), 8 * G.S * b.s, 0, 1.2f * G.S);
    b.T(r.gear <= 0 ? "N" : std::to_string(r.gear), 0.1225f, 0.017f, 0.040f, K_ACCENT2, true, 1);
    // RPM: segments that light up green, yellow, red
    int maxR = r.maxRpm > 0 ? r.maxRpm : 14000;
    float f = std::min(1.0f, std::max(0.0f, (float)r.rpm / maxR));
    int shift = r.shiftRpm > 0 ? r.shiftRpm : (int)(maxR * 0.9f);
    bool flash = r.rpm >= shift && fmodf((float)ImGui::GetTime(), 0.2f) < 0.1f;
    const int N = 18;
    float x0 = 0.010f, x1 = W - 0.010f, sw = (x1 - x0) / N;
    for (int i = 0; i < N; i++) {
        float t = (i + 0.5f) / N;
        ImU32 c = t > 0.88f ? K_BAD : t > 0.7f ? K_WARN : K_GOOD;
        bool lit = t <= f;
        if (flash) c = K_BAD;
        b.R(x0 + i * sw + 0.0008f, 0.083f, x0 + (i + 1) * sw - 0.0008f, 0.095f, lit ? c : IM_COL32(255, 255, 255, 20), 2 * G.S);
    }
    b.T(std::to_string(r.rpm), W - 0.010f, 0.064f, 0.0105f, K_DIM, false, 2);
    return true;
}

bool GLaps(const GW& b, bool preview) {
    Ride r; { std::lock_guard<std::mutex> lk(g_rideLock); r = g_ride; }
    if (!r.have && !preview) return false;
    if (!r.have) { r.lastLap = 112300; r.bestLap = 110950; r.lapStartT = 0; r.time = 47.2f; r.laps = 3; }
    const float W = 0.17f, H = 0.128f;
    GFrame(b, W, H, K_BLUE);
    bool out = r.lapStartT < 0;
    b.T(out ? "OUT LAP" : "LAP " + std::to_string(r.laps + 1), 0.012f, 0.008f, 0.0125f, K_MUTED, true);
    {
        std::string rider = Sess().rider;
        std::lock_guard<std::mutex> lk(g_raceLock);
        int me = MyRaceNum(g_race, rider);
        for (size_t i = 0; i < g_race.order.size(); i++)
            if (g_race.order[i].num == me) { b.T("P" + std::to_string(i + 1) + " / " + std::to_string(g_race.order.size()), W - 0.01f, 0.008f, 0.0135f, K_TEXT, true, 2); break; }
    }
    int cur = out ? -1 : (int)((r.time - r.lapStartT) * 1000);
    DWORD now = GetTickCount();
    bool showLast = r.lapAt && now - r.lapAt < 5000;
    std::string big = showLast ? FmtLap(r.lastLap) : out ? "-:--.---" : FmtLap(cur);
    ImU32 bc = showLast ? (r.lastInvalid ? K_BAD : r.lastLap == r.bestLap ? K_GOOD : K_TEXT) : K_TEXT;
    b.T(big, 0.012f, 0.025f, 0.036f, bc, true);
    if (r.splitIdx >= 0 && now - r.splitAt < 4000 && r.bestLap > 0) {
        float w = 0.058f; bool good = r.splitDiff <= 0;
        b.R(W - 0.01f - w, 0.031f, W - 0.01f, 0.058f, Alpha(good ? K_GOOD : K_BAD, 0.22f), 6 * G.S * b.s);
        b.T(FmtLap(r.splitDiff, true), W - 0.01f - w / 2, 0.0355f, 0.0145f, good ? K_GOOD : K_BAD, true, 1);
    }
    b.R(0.012f, 0.069f, W - 0.01f, 0.0698f, IM_COL32(255, 255, 255, 18));
    b.T("LAST", 0.012f, 0.077f, 0.0105f, K_DIM, true);
    b.T(FmtLap(r.lastLap) + (r.lastInvalid ? "  invalid" : ""), 0.052f, 0.074f, 0.0145f, r.lastInvalid ? K_BAD : K_TEXT, true);
    b.T("BEST", 0.012f, 0.101f, 0.0105f, K_DIM, true);
    b.T(FmtLap(r.bestLap), 0.052f, 0.098f, 0.0145f, r.bestLap > 0 ? K_GOOD : K_TEXT, true);
    if (r.lastLap > 0 && r.bestLap > 0 && !r.lastInvalid) {
        int d = r.lastLap == r.bestLap && r.prevBest > 0 ? r.lastLap - r.prevBest : r.lastLap - r.bestLap;
        if (d != 0) b.T(FmtLap(d, true), W - 0.01f, 0.075f, 0.0130f, d < 0 ? K_GOOD : K_BAD, true, 2);
    }
    return true;
}

bool GStandings(const GW& b, bool preview) {
    RaceData rd; { std::lock_guard<std::mutex> lk(g_raceLock); rd.entries = g_race.entries; rd.order = g_race.order; rd.session = g_race.session; rd.sessionLaps = g_race.sessionLaps; }
    if (rd.order.empty() && !preview) return false;
    const float W = 0.19f, ROW = 0.024f, TOP = 0.032f; const int ROWS = 8;
    const float H = TOP + ROWS * ROW + 0.012f;
    GFrame(b, W, H, K_GOOD);
    std::string me = Sess().rider;
    if (rd.order.empty()) {
        b.T("STANDINGS", 0.012f, 0.009f, 0.0125f, K_MUTED, true);
        b.T("Shows during online sessions.", 0.012f, TOP + 0.004f, 0.0135f, K_DIM, false, 0, W - 0.02f);
        return true;
    }
    bool race = RaceSessionKind(rd.session);
    b.T(Upper(SessionName(rd.session)), 0.012f, 0.009f, 0.0125f, K_MUTED, true);
    if (rd.sessionLaps > 0 && race) { int l = rd.order[0].laps; b.T("Lap " + std::to_string(std::min(l + 1, rd.sessionLaps)) + "/" + std::to_string(rd.sessionLaps), W - 0.01f, 0.009f, 0.0125f, K_TEXT, true, 2); }
    int myNum = MyRaceNum(rd, me), myIdx = -1;
    for (size_t i = 0; i < rd.order.size(); i++) if (rd.order[i].num == myNum) myIdx = (int)i;
    std::vector<int> show;
    for (int i = 0; i < (int)rd.order.size() && (int)show.size() < ROWS; i++) show.push_back(i);
    if (myIdx >= ROWS) { show.resize(ROWS - 1); show.push_back(myIdx); }
    float y = TOP;
    for (int i : show) {
        auto& s = rd.order[i];
        bool mine = s.num == myNum;
        if (mine) b.R(0.005f, y - 0.002f, W - 0.005f, y + ROW - 0.003f, Alpha(K_ACCENT, 0.20f), 5 * G.S * b.s);
        ImU32 pc = i == 0 ? IM_COL32(255, 200, 60, 255) : i == 1 ? IM_COL32(200, 205, 215, 255) : i == 2 ? IM_COL32(215, 140, 80, 255) : K_CARD3;
        ImVec2 c = b.P(0.0185f, y + ROW / 2 - 0.0015f);
        b.dl->AddCircleFilled(c, b.Py(0.0085f), i < 3 ? Alpha(pc, 0.25f) : pc, 20);
        b.T(std::to_string(i + 1), 0.0185f, y + 0.0035f, 0.0115f, i < 3 ? pc : mine ? K_ACCENT : K_TEXT, true, 1);
        b.T(std::to_string(s.num), 0.044f, y + 0.0035f, 0.0110f, K_DIM, false, 1);
        b.T(EntryName(rd, s.num), 0.060f, y + 0.0025f, 0.0130f, s.state ? K_MUTED : K_TEXT, mine, 0, W - 0.128f);
        std::string right; ImU32 rc = K_MUTED;
        if (s.state == 1) right = "DNS"; else if (s.state == 3) right = "DNF"; else if (s.state == 4) right = "DSQ";
        else if (race) {
            if (i == 0) { right = std::to_string(s.laps) + (s.laps == 1 ? " lap" : " laps"); rc = K_TEXT; }
            else right = s.gapLaps > 0 ? "+" + std::to_string(s.gapLaps) + (s.gapLaps == 1 ? " lap" : " laps") : FmtLap(s.gap, true);
        } else { right = s.best > 0 ? FmtLap(s.best) : "-"; rc = i == 0 && s.best > 0 ? K_GOOD : K_TEXT; }
        if (s.pit) { right = "PIT"; rc = K_WARN; }
        b.T(right, W - 0.01f, y + 0.003f, 0.0120f, rc, true, 2);
        y += ROW;
    }
    return true;
}

bool GInputs(const GW& b, bool preview) {
    Ride r; { std::lock_guard<std::mutex> lk(g_rideLock); r = g_ride; }
    if (!r.have && !preview) return false;
    if (!r.have) { r.throttle = 0.7f; r.fbrake = 0.1f; r.rbrake = 0.3f; r.clutch = 0; r.steer = -6; }
    const float W = 0.12f, H = 0.105f;
    GFrame(b, W, H, K_CARD3);
    struct Row { const char* l; float v; ImU32 c, c2; } rows[] = {
        {"THR", r.throttle, IM_COL32(40, 170, 110, 255), K_GOOD}, {"FBR", r.fbrake, IM_COL32(190, 50, 50, 255), K_BAD},
        {"RBR", r.rbrake, IM_COL32(200, 100, 50, 255), IM_COL32(245, 140, 80, 255)}, {"CLU", r.clutch, IM_COL32(50, 110, 200, 255), K_BLUE} };
    float y = 0.009f;
    for (auto& row : rows) {
        b.T(row.l, 0.011f, y - 0.0005f, 0.0100f, K_DIM, true);
        GBar(b, 0.037f, y + 0.002f, W - 0.009f, y + 0.0125f, row.v, row.c, row.c2);
        y += 0.020f;
    }
    float mid = (0.037f + W - 0.009f) / 2, half = (W - 0.046f) / 2;
    b.T("STR", 0.011f, y - 0.0005f, 0.0100f, K_DIM, true);
    ImVec2 p = b.P(0.037f, y + 0.002f), q = b.P(W - 0.009f, y + 0.0125f);
    b.dl->AddRectFilled(p, q, IM_COL32(255, 255, 255, 22), (q.y - p.y) / 2);
    b.R(mid - 0.0006f, y + 0.0005f, mid + 0.0006f, y + 0.014f, IM_COL32(255, 255, 255, 70));
    float st = std::min(1.0f, std::max(-1.0f, r.steer / 30.0f));
    ImVec2 c = b.P(mid + st * half, y + 0.00725f);
    b.dl->AddCircleFilled(c, (q.y - p.y) * 0.75f, K_WHITE, 16);
    return true;
}

bool GMap(const GW& b, bool preview) {
    std::vector<std::pair<float, float>> pts; std::vector<RiderDot> dots; RaceData rd; bool loop;
    { std::lock_guard<std::mutex> lk(g_raceLock); loop = !g_race.track.empty(); pts = loop ? g_race.track : g_race.path; if (GetTickCount() - g_race.dotsAt < 3000) dots = g_race.dots; rd.entries = g_race.entries; }
    Ride r; { std::lock_guard<std::mutex> lk(g_rideLock); r = g_ride; }
    if (pts.size() < 8 && !preview) return false;
    const float W = 0.15f, H = 0.26f;
    GFrame(b, W, H, K_BLUE);
    b.T("TRACK", 0.012f, 0.008f, 0.0115f, K_MUTED, true);
    if (pts.size() < 8) { b.T("Draws itself as you ride.", 0.012f, 0.03f, 0.0125f, K_DIM, false, 0, W - 0.02f); return true; }
    float minX = 1e9f, maxX = -1e9f, minZ = 1e9f, maxZ = -1e9f;
    for (auto& p : pts) { minX = std::min(minX, p.first); maxX = std::max(maxX, p.first); minZ = std::min(minZ, p.second); maxZ = std::max(maxZ, p.second); }
    const float PAD = 0.014f, AX = 9.0f / 16.0f;
    float aw = (W - 2 * PAD) / AX, ah = H - 0.034f - PAD;
    float k = std::min(aw / std::max(1.0f, maxX - minX), ah / std::max(1.0f, maxZ - minZ));
    float ox = PAD + (aw - (maxX - minX) * k) / 2 * AX, oy = 0.028f + (ah - (maxZ - minZ) * k) / 2;
    auto P = [&](float x, float z) { return b.P(ox + (x - minX) * k * AX, oy + (maxZ - z) * k); };
    size_t step = std::max<size_t>(1, pts.size() / 400);
    std::vector<ImVec2> line;
    for (size_t i = 0; i < pts.size(); i += step) line.push_back(P(pts[i].first, pts[i].second));
    float th = std::max(1.5f, 2.6f * G.S * b.s);
    ImDrawFlags fl = loop ? ImDrawFlags_Closed : 0;
    b.dl->AddPolyline(line.data(), (int)line.size(), IM_COL32(0, 0, 0, 120), fl, th + 3 * G.S * b.s);
    b.dl->AddPolyline(line.data(), (int)line.size(), IM_COL32(165, 175, 195, 235), fl, th);
    int me = MyRaceNum(rd, Sess().rider);
    auto dot = [&](float x, float z, float rad, ImU32 c) { ImVec2 p = P(x, z); b.dl->AddCircleFilled(p, rad + 1.5f * G.S, IM_COL32(0, 0, 0, 170), 16); b.dl->AddCircleFilled(p, rad, c, 16); };
    float rs = 4 * G.S * b.s;
    bool drewMe = false;
    for (auto& d : dots) if (d.num != me) dot(d.x, d.z, rs, d.crashed ? K_BAD : K_BLUE);
    for (auto& d : dots) if (d.num == me) { dot(d.x, d.z, rs * 1.45f, K_ACCENT); drewMe = true; }
    if (!drewMe && r.have) dot(r.posX, r.posZ, rs * 1.45f, K_ACCENT);
    return true;
}

typedef bool (*GWidgetFn)(const GW&, bool);
bool GDelta(const GW& b, bool preview); bool GGaps(const GW& b, bool preview); bool GSessionW(const GW& b, bool preview); bool GLapChart(const GW& b, bool preview); bool GTelem(const GW& b, bool preview); bool GPerf(const GW& b, bool preview); void PerfFrame();
const GWidgetFn g_gwfns[W_COUNT] = { GServer, GSpeed, GLaps, GStandings, GInputs, GMap, GDelta, GGaps, GSessionW, GLapChart, GTelem, GPerf };

void GuiWidgets() {
    WidgetState ws[W_COUNT]; { std::lock_guard<std::mutex> lk(g_wLock); memcpy(ws, g_w, sizeof(ws)); }
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    for (int i = 0; i < W_COUNT; i++) if (ws[i].on) g_gwfns[i](GW{ws[i].x, ws[i].y, ws[i].s, dl}, false);
}

// ---- edit mode: drag a widget to move it, drag its corner to resize it
void GuiWidgetEdit() {
    float S = G.S;
    if (GameInFront() && (GetAsyncKeyState(VK_ESCAPE) & 0x8000)) { ExitWidgetEdit(true); return; }
    ImGuiIO& io = ImGui::GetIO();
    WidgetState ws[W_COUNT]; { std::lock_guard<std::mutex> lk(g_wLock); memcpy(ws, g_w, sizeof(ws)); }
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    dl->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(0, 0, 0, 90));
    // a faint grid helps line things up
    for (int i = 1; i < 16; i++) { ImVec2 a = U2P(i / 16.0f, 0), b = U2P(i / 16.0f, 1); dl->AddLine(a, b, IM_COL32(255, 255, 255, i == 8 ? 28 : 10)); }
    for (int i = 1; i < 9; i++) { ImVec2 a = U2P(0, i / 9.0f), b = U2P(1, i / 9.0f); dl->AddLine(a, b, IM_COL32(255, 255, 255, 10)); }
    float tw = 560 * S, th = 150 * S;
    ImVec2 tp(G.ox + (G.uw - tw) / 2, G.oy + G.uh * 0.42f);
    float mx, my; P2U(io.MousePos, mx, my);
    bool have = io.MousePos.x > -1000;
    bool overBar = have && io.MousePos.x >= tp.x && io.MousePos.x <= tp.x + tw && io.MousePos.y >= tp.y && io.MousePos.y <= tp.y + th;
    const float HS = 0.016f;
    int hot = -1; bool hotHandle = false;
    if (have && !overBar)
        for (int i = W_COUNT - 1; i >= 0 && hot < 0; i--) {
            if (!ws[i].on) continue;
            float x1 = ws[i].x + g_wdefs[i].w * ws[i].s, y1 = ws[i].y + g_wdefs[i].h * ws[i].s;
            if (mx >= x1 - HS && mx <= x1 + 0.008f && my >= y1 - HS * 1.6f && my <= y1 + 0.012f) { hot = i; hotHandle = true; }
            else if (mx >= ws[i].x && mx <= x1 && my >= ws[i].y && my <= y1) hot = i;
        }
    if (ImGui::IsMouseClicked(0) && g_drag.w < 0 && hot >= 0) {
        g_drag.w = hot; g_drag.resize = hotHandle;
        g_drag.offX = mx - ws[hot].x; g_drag.offY = my - ws[hot].y;
    }
    if (!ImGui::IsMouseDown(0) && g_drag.w >= 0) { g_drag = Drag(); SaveWidgets(); }
    if (g_drag.w >= 0 && have) {
        int i = g_drag.w;
        std::lock_guard<std::mutex> lk(g_wLock);
        WidgetState& w = g_w[i];
        if (g_drag.resize) w.s = std::max((mx - w.x) / g_wdefs[i].w, (my - w.y) / g_wdefs[i].h);
        else { w.x = mx - g_drag.offX; w.y = my - g_drag.offY; }
        ClampWidget(i, w);
        ws[i] = w;
    }
    for (int i = 0; i < W_COUNT; i++) {
        if (!ws[i].on) continue;
        g_gwfns[i](GW{ws[i].x, ws[i].y, ws[i].s, dl}, true);
        ImVec2 a = U2P(ws[i].x, ws[i].y), b = U2P(ws[i].x + g_wdefs[i].w * ws[i].s, ws[i].y + g_wdefs[i].h * ws[i].s);
        bool act = g_drag.w == i || (g_drag.w < 0 && hot == i);
        ImU32 oc = act ? K_ACCENT : IM_COL32(255, 255, 255, 110);
        dl->AddRect(ImVec2(a.x - 3 * S, a.y - 3 * S), ImVec2(b.x + 3 * S, b.y + 3 * S), oc, 13 * S, 0, act ? 2 * S : 1.2f * S);
        bool hh = act && (hotHandle || g_drag.resize);
        dl->AddCircleFilled(b, 8 * S, IM_COL32(0, 0, 0, 160), 20);
        dl->AddCircleFilled(b, 6 * S, hh ? K_ACCENT : K_WHITE, 20);
        if (act) {
            char pct[64]; sprintf_s(pct, "%s   %d%%", g_wdefs[i].name, (int)(ws[i].s * 100 + 0.5f));
            float lw = TextSz(F.smB, pct).x + 20 * S;
            ImVec2 lp(a.x, a.y > G.oy + 40 * S ? a.y - 34 * S : b.y + 10 * S);
            dl->AddRectFilled(lp, ImVec2(lp.x + lw, lp.y + 24 * S), IM_COL32(16, 18, 24, 240), 12 * S);
            dl->AddRect(lp, ImVec2(lp.x + lw, lp.y + 24 * S), Alpha(K_ACCENT, 0.6f), 12 * S);
            DText(dl, F.smB, F.smB->FontSize, ImVec2(lp.x + 10 * S, lp.y + 5 * S), K_TEXT, pct);
        }
    }
    // the toolbar
    ImGui::SetNextWindowPos(tp); ImGui::SetNextWindowSize(ImVec2(tw, th));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22 * S, 18 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 16 * S);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(14, 16, 22, 245));
    Shadow(dl, tp, ImVec2(tp.x + tw, tp.y + th), 16 * S, 24 * S, 0.5f);
    ImGui::Begin("##wedit", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleColor(); ImGui::PopStyleVar(2);
    ImDrawList* tl = ImGui::GetWindowDrawList();
    tl->AddRectFilled(ImVec2(tp.x + 22 * S, tp.y), ImVec2(tp.x + tw - 22 * S, tp.y + 3 * S), K_ACCENT, 2 * S);
    CenterText("Move and resize widgets", K_TEXT, F.title, Avail());
    CenterText("Drag a widget to move it. Drag its corner dot to resize it.", K_MUTED, F.body, Avail());
    Gap(4);
    float bw = (Avail() - 2 * 10 * S) / 3;
    if (Btn("Done", ImVec2(bw, 40 * S), B_PRIMARY)) { ImGui::End(); ExitWidgetEdit(true); return; }
    ImGui::SameLine(0, 10 * S);
    if (Btn("Reset positions", ImVec2(bw, 40 * S), B_NORMAL, true, IC_REFRESH)) { ResetWidgets(false); Note("Widgets back where they started"); }
    ImGui::SameLine(0, 10 * S);
    if (Btn("All 100%", ImVec2(bw, 40 * S))) {
        { std::lock_guard<std::mutex> lk(g_wLock); for (int i = 0; i < W_COUNT; i++) { g_w[i].s = 1; ClampWidget(i, g_w[i]); } }
        SaveWidgets();
    }
    ImGui::End();
    DText(ImGui::GetForegroundDrawList(), F.sm, F.sm->FontSize, ImVec2(tp.x + tw / 2, tp.y + th + 10 * S), K_MUTED, "Esc or " + KeyName(g_menuVk) + ": done", 1);
}

// ---- kick / ban notices (full screen), warnings (a banner)
bool GuiNotice() {
    float S = G.S;
    Notice n; { std::lock_guard<std::mutex> lk(g_stateLock); n = g_notice; }
    DWORD now = GetTickCount();
    if (!n.id || !n.until) { g_blockKeys = false; return false; }
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    if (n.kind == "warn") {
        g_blockKeys = false;
        if ((int)(now - n.until) >= 0) return false;
        float into = (now - n.start) / 1000.0f, e = 1 - powf(1 - std::min(1.0f, into * 4), 3);
        float w = 640 * S, h = 92 * S;
        ImVec2 p(G.ox + (G.uw - w) / 2, G.oy + 26 * S - (1 - e) * 30 * S), q(p.x + w, p.y + h);
        Shadow(dl, p, q, 14 * S, 22 * S, 0.5f);
        GradRect(dl, p, q, Mix(IM_COL32(18, 20, 26, 250), K_WARN, 0.16f), IM_COL32(18, 20, 26, 250), 14 * S);
        dl->AddRect(p, q, Alpha(K_WARN, 0.55f), 14 * S, 0, 1.4f * S);
        dl->AddCircleFilled(ImVec2(p.x + 44 * S, p.y + h / 2), 22 * S, Alpha(K_WARN, 0.18f), 32);
        if (G.icons) Icon(dl, IC_WARN, ImVec2(p.x + 33 * S, p.y + h / 2 - 11 * S), K_WARN, 22 * S);
        else DText(dl, F.title, F.title->FontSize, ImVec2(p.x + 44 * S, p.y + h / 2 - 13 * S), K_WARN, "!", 1);
        DText(dl, F.bold, 19 * S, ImVec2(p.x + 82 * S, p.y + 18 * S), K_WARN, "Warning" + (n.by.empty() ? std::string() : " from " + n.by), 0, w - 260 * S);
        if (!n.expires.empty()) DText(dl, F.sm, F.sm->FontSize, ImVec2(q.x - 20 * S, p.y + 22 * S), K_MUTED, n.expires, 2);
        DText(dl, F.body, F.body->FontSize, ImVec2(p.x + 82 * S, p.y + 50 * S), K_TEXT, n.reason.empty() ? "No reason given" : n.reason, 0, w - 104 * S);
        // time left
        float total = (float)std::max<long>(1, (long)(n.until - n.start)), f = std::max(0.0f, (float)(int)(n.until - now) / total);
        dl->AddRectFilled(ImVec2(p.x + 14 * S, q.y - 4 * S), ImVec2(p.x + 14 * S + (w - 28 * S) * f, q.y - 2 * S), Alpha(K_WARN, 0.7f), 1 * S);
        return false;
    }
    if ((int)(now - (n.until + 800)) >= 0) { g_blockKeys = false; return false; }   // the timer bar ran out: gone
    bool block; { ServerInfo s = Srv(); block = s.block; }
    g_blockKeys = block;
    g_menuOpen = false; g_capture = CAP_NONE;
    ImGuiIO& io = ImGui::GetIO();
    bool kick = n.kind == "kick";
    ImU32 col = kick ? K_WARN : K_BAD;
    // the whole screen goes solid black (nothing of the game shows through), with a faint tint at the top
    {   float W = std::max(io.DisplaySize.x, G.ox + G.uw), H = std::max(io.DisplaySize.y, G.oy + G.uh);
        dl->PushClipRectFullScreen();
        dl->AddRectFilled(ImVec2(-50, -50), ImVec2(W + 50, H + 50), IM_COL32(0, 0, 0, 255));
        GradRect(dl, ImVec2(0, 0), ImVec2(W, H * 0.5f), Mix(IM_COL32(0, 0, 0, 255), col, 0.08f), IM_COL32(0, 0, 0, 255), 0, true);
        dl->PopClipRect(); }
    float w = std::min(720 * S, G.uw * 0.9f), h = 470 * S;
    ImVec2 p(G.ox + (G.uw - w) / 2, G.oy + (G.uh - h) / 2), q(p.x + w, p.y + h);
    Shadow(dl, p, q, 20 * S, 40 * S, 0.6f);
    dl->AddRectFilled(p, q, IM_COL32(17, 19, 26, 255), 20 * S);
    dl->AddRect(p, q, Alpha(col, 0.35f), 20 * S, 0, 1.4f * S);
    GradRect(dl, p, ImVec2(q.x, p.y + 6 * S), col, Lighten(col, 0.3f), 20 * S, false, ImDrawFlags_RoundCornersTop);
    float cx = p.x + w / 2, y = p.y + 44 * S;
    dl->AddCircleFilled(ImVec2(cx, y + 30 * S), 34 * S, Alpha(col, 0.16f), 48);
    dl->AddCircle(ImVec2(cx, y + 30 * S), 34 * S, Alpha(col, 0.5f), 48, 1.6f * S);
    if (G.icons) Icon(dl, kick ? IC_WARN : IC_LOCK, ImVec2(cx - 15 * S, y + 15 * S), col, 30 * S);
    y += 84 * S;
    std::string title = kick ? "You have been kicked" : n.kind == "banned" ? "You are banned from this server" : "You have been banned";
    DText(dl, F.huge, 34 * S, ImVec2(cx, y), col, title, 1, w - 40 * S);
    y += 46 * S;
    if (!n.server.empty()) { DText(dl, F.body, F.body->FontSize, ImVec2(cx, y), K_MUTED, n.server, 1, w - 60 * S); y += 32 * S; }
    // the details, in an inset table
    ImVec2 t0(p.x + 40 * S, y), t1(q.x - 40 * S, y);
    float ty = y + 14 * S;
    std::vector<std::pair<std::string, std::string>> rows = { {"By", n.by.empty() ? "an admin" : n.by}, {"Reason", n.reason.empty() ? "No reason given" : n.reason} };
    if (!kick) rows.push_back({"Expires", n.expires.empty() ? "?" : n.expires});
    std::vector<std::vector<std::string>> lines;
    float tableH = 14 * S;
    for (auto& r : rows) { auto l = WrapPx(F.semi, r.second, t1.x - t0.x - 150 * S); if (l.size() > 3) l.resize(3); if (l.empty()) l.push_back("-"); tableH += l.size() * 24 * S + 10 * S; lines.push_back(l); }
    t1.y = y + tableH + 4 * S;
    dl->AddRectFilled(t0, t1, IM_COL32(10, 11, 15, 255), 12 * S);
    for (size_t i = 0; i < rows.size(); i++) {
        DText(dl, F.smB, F.smB->FontSize, ImVec2(t0.x + 20 * S, ty + 4 * S), K_MUTED, Upper(rows[i].first));
        for (auto& l : lines[i]) { DText(dl, F.semi, F.semi->FontSize, ImVec2(t0.x + 130 * S, ty), K_TEXT, l); ty += 24 * S; }
        ty += 10 * S;
    }
    y = t1.y + 24 * S;
    int left = (int)(((int)(n.until - now) + 999) / 1000);
    DText(dl, F.bold, 19 * S, ImVec2(cx, y), K_TEXT, left > 0 ? "Leaving the server in " + std::to_string(left) + " s" : "Leaving the server...", 1);
    y += 32 * S;
    float total = (float)std::max(1, n.secs) * 1000.0f, f = std::min(1.0f, std::max(0.0f, (float)(int)(n.until - now) / total));
    dl->AddRectFilled(ImVec2(p.x + 80 * S, y), ImVec2(q.x - 80 * S, y + 6 * S), IM_COL32(255, 255, 255, 20), 3 * S);
    dl->AddRectFilled(ImVec2(p.x + 80 * S, y), ImVec2(p.x + 80 * S + (w - 160 * S) * f, y + 6 * S), col, 3 * S);
    y += 18 * S;
    if (block) DText(dl, F.sm, F.sm->FontSize, ImVec2(cx, y), K_DIM, "Your controls are locked while this shows.", 1);
    return true;
}

// ---- "this server forces these settings": a card at the top, click to close
void GuiPopup() {
    float S = G.S;
    DWORD until = g_popupUntil;
    if (!until || (int)(GetTickCount() - until) >= 0) return;
    ServerInfo r = Srv();
    if (r.forced.empty()) return;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    float w = 560 * S;
    std::vector<std::string> msg = WrapPx(F.body, r.message, w - 48 * S); if (msg.size() > 2) msg.resize(2);
    float h = 104 * S + r.forced.size() * 38 * S + msg.size() * 22 * S + 40 * S;
    ImVec2 p(G.ox + (G.uw - w) / 2, G.oy + 40 * S), q(p.x + w, p.y + h);
    Shadow(dl, p, q, 16 * S, 26 * S, 0.5f);
    dl->AddRectFilled(p, q, IM_COL32(17, 19, 26, 248), 16 * S);
    dl->AddRect(p, q, Alpha(K_ACCENT, 0.4f), 16 * S, 0, 1.3f * S);
    GradRect(dl, p, ImVec2(q.x, p.y + 4 * S), K_ACCENT, K_ACCENT2, 16 * S, false, ImDrawFlags_RoundCornersTop);
    if (G.icons) Icon(dl, IC_LOCK, ImVec2(p.x + 24 * S, p.y + 24 * S), K_ACCENT, 20 * S);
    DText(dl, F.title, 22 * S, ImVec2(p.x + 54 * S, p.y + 20 * S), K_TEXT, "Server settings");
    DText(dl, F.body, F.body->FontSize, ImVec2(p.x + 24 * S, p.y + 58 * S), K_MUTED, (r.server.empty() ? std::string("This server") : r.server) + " sets these while you're here:", 0, w - 48 * S);
    float y = p.y + 92 * S;
    for (auto& kv : r.forced) {
        const char* label = SettingLabel(kv.first);
        dl->AddRectFilled(ImVec2(p.x + 20 * S, y), ImVec2(q.x - 20 * S, y + 32 * S), K_CARD2, 8 * S);
        DText(dl, F.semi, F.semi->FontSize, ImVec2(p.x + 34 * S, y + 6 * S), K_TEXT, label ? label : kv.first, 0, w - 160 * S);
        bool on = kv.second == "on"; std::string v = on ? "On" : "Off";
        ChipAt(dl, ImVec2(q.x - 34 * S - TextSz(F.smB, v).x - 20 * S, y + 5 * S), v, on ? K_GOOD : K_ACCENT);
        y += 38 * S;
    }
    for (auto& l : msg) { DText(dl, F.body, F.body->FontSize, ImVec2(p.x + 24 * S, y + 4 * S), K_TEXT, l); y += 22 * S; }
    int left = (int)((until - GetTickCount()) / 1000) + 1;
    DText(dl, F.sm, F.sm->FontSize, ImVec2(p.x + 24 * S, q.y - 30 * S), K_DIM, "Locked in your MXB menu while you're on this server. Click to close (" + std::to_string(left) + ")", 0, w - 48 * S);
    ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsMouseClicked(0) && io.MousePos.x >= p.x && io.MousePos.x <= q.x && io.MousePos.y >= p.y && io.MousePos.y <= q.y) g_popupUntil = 0;
}

void GuiJoinHint() {
    float S = G.S;
    DWORD from = g_hintFrom; if (!from) return;
    DWORD now = GetTickCount();
    if ((int)(now - from) < 0) return;
    if (now - from > 7000) { g_hintFrom = 0; return; }
    if (g_menuOpen || !Setting("join_hint")) return;
    float t = (now - from) / 1000.0f, a = std::min(1.0f, t * 3) * std::min(1.0f, (7.0f - t) * 2);
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    std::string key = KeyName(g_menuVk);
    float kw = TextSz(F.bold, key).x + 18 * S;
    std::string pre = "Press", post = "for the MXB menu";
    float w = TextSz(F.semi, pre).x + kw + TextSz(F.semi, post).x + 60 * S, h = 46 * S;
    ImVec2 p(G.ox + (G.uw - w) / 2, G.oy + G.uh * 0.86f + (1 - a) * 12 * S), q(p.x + w, p.y + h);
    dl->AddRectFilled(p, q, Alpha(IM_COL32(17, 19, 26, 240), a), h / 2);
    dl->AddRect(p, q, Alpha(K_ACCENT, 0.45f * a), h / 2, 0, 1.2f * S);
    float x = p.x + 22 * S;
    DText(dl, F.semi, F.semi->FontSize, ImVec2(x, p.y + 12 * S), Alpha(K_TEXT, a), pre); x += TextSz(F.semi, pre).x + 8 * S;
    dl->AddRectFilled(ImVec2(x, p.y + 10 * S), ImVec2(x + kw, p.y + 36 * S), Alpha(K_ACCENT, a), 6 * S);
    DText(dl, F.bold, F.bold->FontSize, ImVec2(x + kw / 2, p.y + 13 * S), Alpha(K_WHITE, a), key, 1); x += kw + 8 * S;
    DText(dl, F.semi, F.semi->FontSize, ImVec2(x, p.y + 12 * S), Alpha(K_TEXT, a), post);
}

// ---- short confirmations ("GUID copied")
void GuiToast() {
    float S = G.S;
    if (g_note.empty() || GetTickCount() >= g_noteUntil) return;
    float left = (g_noteUntil - GetTickCount()) / 1000.0f, a = std::min(1.0f, left * 4) * std::min(1.0f, (2.5f - left) * 6);
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    float w = TextSz(F.semi, g_note).x + 64 * S, h = 44 * S;
    float by = g_menuOpen ? G.oy + (G.uh + std::min(800 * S, G.uh * 0.92f)) / 2 - 70 * S : G.oy + G.uh * 0.78f;
    ImVec2 p(G.ox + (G.uw - w) / 2, by + (1 - a) * 10 * S), q(p.x + w, p.y + h);
    Shadow(dl, p, q, h / 2, 14 * S, 0.4f * a);
    dl->AddRectFilled(p, q, Alpha(IM_COL32(22, 56, 42, 250), a), h / 2);
    dl->AddRect(p, q, Alpha(K_GOOD, 0.5f * a), h / 2, 0, 1.2f * S);
    dl->AddCircleFilled(ImVec2(p.x + 24 * S, p.y + h / 2), 10 * S, Alpha(K_GOOD, a), 20);
    if (G.icons) Icon(dl, "\xEE\x9C\xBE", ImVec2(p.x + 17 * S, p.y + h / 2 - 7 * S), Alpha(IM_COL32(10, 30, 20, 255), a), 14 * S);
    DText(dl, F.semi, F.semi->FontSize, ImVec2(p.x + 44 * S, p.y + 12 * S), Alpha(K_TEXT, a), g_note);
}

void GuiNotifToast(); void AutoLayoutTick(); void FeedNav(bool menu); void LoadLook();
extern bool g_lookDirty; extern int g_lookScale;
void GuiFrame() {
    if (!g_inEvent) { g_wantPlayers = false; return; }
    AutoLayoutTick();
    if (GuiNotice()) { g_wEdit = false; return; }
    if (g_wEditDone.exchange(false) && g_wEdit) ExitWidgetEdit(true);
    if (g_wEdit) { GuiWidgetEdit(); GuiToast(); return; }
    if (!g_menuOpen) GuiWidgets();
    GuiMenu();
    if (!g_menuOpen) { GuiPopup(); GuiJoinHint(); }
    GuiNotifToast();
    GuiToast();
}

// ---- called from the SwapBuffers hook, on the game's render thread, with its GL context current
void GuiOnSwap(HDC dc) {
    PerfFrame();
    if (!g_guiWanted) return;
    HGLRC rc = wglGetCurrentContext(); if (!rc) return;
    HWND w = WindowFromDC(dc); if (!w) return;
    RECT cr; GetClientRect(w, &cr);
    float W = (float)(cr.right - cr.left), H = (float)(cr.bottom - cr.top);
    if (W < 64 || H < 64) return;
    if (!G.ready) { if (!GuiInit(dc)) { g_guiBroken = true; return; } }
    else if (rc != G.rc) { ImGui_ImplOpenGL2_ForgetFontsTexture(); G.rc = rc; Log("ImGui: the game made a new GL context"); }
    if (w != G.wnd) {   // the window changed (fullscreen switch): move the wheel hook
        if (G.wnd && G.oldProc && (WNDPROC)GetWindowLongPtrW(G.wnd, GWLP_WNDPROC) == &GuiWndProc) SetWindowLongPtrW(G.wnd, GWLP_WNDPROC, (LONG_PTR)G.oldProc);
        G.wnd = w; G.oldProc = (WNDPROC)SetWindowLongPtrW(w, GWLP_WNDPROC, (LONG_PTR)&GuiWndProc);
    }
    // the game's 16:9 UI area, like MouseUi()
    G.W = W; G.H = H;
    if (W / H >= 16.0f / 9.0f) { G.uh = H; G.uw = H * 16.0f / 9.0f; G.ox = (W - G.uw) / 2; G.oy = 0; }
    else { G.uw = W; G.uh = W * 9.0f / 16.0f; G.ox = 0; G.oy = (H - G.uh) / 2; }
    static bool looked = false; if (!looked) { looked = true; LoadLook(); }
    float S = std::min(3.0f, std::max(0.55f, G.uh / 1080.0f * g_lookScale / 100.0f));
    if (fabsf(S - G.builtFor) > 0.01f || g_lookDirty) {
        g_lookDirty = false;
        if (G.builtFor > 0) ImGui_ImplOpenGL2_DestroyFontsTexture();
        BuildFonts(S); ApplyTheme(S);
        Log("ImGui: %dx%d, scale %.2f", (int)W, (int)H, S);
    }
    G.S = S;
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(W, H);
    LARGE_INTEGER now; QueryPerformanceCounter(&now);
    io.DeltaTime = std::max(1.0f / 1000, std::min(0.25f, (float)(now.QuadPart - G.last.QuadPart) / (float)G.freq.QuadPart));
    G.last = now;
    // the mouse: only while something clickable shows
    DWORD pu = g_popupUntil;
    bool popup = pu && (int)(GetTickCount() - pu) < 0;
    bool want = g_inEvent && (g_menuOpen || g_wEdit || popup);
    bool front = GameInFront() || g_tm.on;
    ImVec2 mp(-FLT_MAX, -FLT_MAX); bool down = false;
    if (want && front) {
        if (g_tm.on) { mp = ImVec2(g_tm.x, g_tm.y); down = g_tm.down; }
        else { POINT p; if (GetCursorPos(&p) && ScreenToClient(w, &p)) mp = ImVec2((float)p.x, (float)p.y); down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0; }
    }
    io.AddMousePosEvent(mp.x, mp.y);
    io.AddMouseButtonEvent(0, down);
    int wheel = g_wheel.exchange(0);
    if (wheel && want) io.AddMouseWheelEvent(0, wheel / 120.0f);
    io.MouseDrawCursor = want && front && (g_menuOpen || g_wEdit) && !g_tm.on;
    FeedNav(g_inEvent && g_menuOpen && !g_wEdit);
    ImGui_ImplOpenGL2_NewFrame();
    ImGui::NewFrame();
    g_dumpCur.clear();
    GuiFrame();
    ImGui::Render();
    GlSaved saved = SaveGl();
    ImGui_ImplOpenGL2_RenderDrawData(ImGui::GetDrawData());
    RestoreGl(saved);
    {   // test harness: save this frame as a .bmp
        std::string shot; { std::lock_guard<std::mutex> lk(g_dumpLock); shot.swap(g_shotPath); }
        if (!shot.empty()) {
            int iw = (int)W, ih = (int)H; std::vector<unsigned char> px((size_t)iw * ih * 4);
            glPixelStorei(GL_PACK_ALIGNMENT, 1); glReadBuffer(GL_BACK);
            glReadPixels(0, 0, iw, ih, 0x80E1 /*GL_BGRA*/, GL_UNSIGNED_BYTE, px.data());
            BITMAPFILEHEADER fh{}; BITMAPINFOHEADER ih2{};
            ih2.biSize = sizeof(ih2); ih2.biWidth = iw; ih2.biHeight = ih; ih2.biPlanes = 1; ih2.biBitCount = 32; ih2.biCompression = BI_RGB;
            fh.bfType = 0x4D42; fh.bfOffBits = sizeof(fh) + sizeof(ih2); fh.bfSize = fh.bfOffBits + (DWORD)px.size();
            FILE* fp = nullptr;
            if (fopen_s(&fp, shot.c_str(), "wb") == 0 && fp) { fwrite(&fh, sizeof(fh), 1, fp); fwrite(&ih2, sizeof(ih2), 1, fp); fwrite(px.data(), 1, px.size(), fp); fclose(fp); }
        }
    }
    { std::lock_guard<std::mutex> lk(g_dumpLock); g_dump.swap(g_dumpCur); }
    g_guiFrameAt = GetTickCount();
}
