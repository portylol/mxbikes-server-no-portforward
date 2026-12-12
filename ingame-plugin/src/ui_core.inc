// ================================================================ ImGui design system: theme, fonts, input, building blocks

// ---- palette (ImU32 is ABGR: IM_COL32 takes r, g, b, a)
ImU32 K_BG = IM_COL32(12, 14, 19, 244), K_SIDE = IM_COL32(17, 20, 27, 255), K_CARD = IM_COL32(23, 27, 36, 255), K_CARD2 = IM_COL32(31, 36, 48, 255),
    K_CARD3 = IM_COL32(40, 46, 61, 255), K_LINE = IM_COL32(255, 255, 255, 18), K_TEXT = IM_COL32(236, 238, 243, 255), K_MUTED = IM_COL32(139, 147, 167, 255),
    K_DIM = IM_COL32(98, 106, 124, 255), K_ACCENT = IM_COL32(255, 106, 19, 255), K_ACCENT2 = IM_COL32(255, 154, 60, 255), K_GOOD = IM_COL32(62, 207, 142, 255),
    K_BAD = IM_COL32(240, 82, 82, 255), K_WARN = IM_COL32(245, 190, 60, 255), K_BLUE = IM_COL32(88, 166, 255, 255), K_WHITE = IM_COL32(255, 255, 255, 255);

ImU32 Alpha(ImU32 c, float a) { int al = (int)(((c >> 24) & 255) * a); return (c & 0x00FFFFFF) | ((ImU32)std::min(255, std::max(0, al)) << 24); }
ImU32 Mix(ImU32 a, ImU32 b, float t) {
    t = std::min(1.0f, std::max(0.0f, t));
    auto ch = [&](int s) { return (ImU32)(((a >> s) & 255) + (((int)((b >> s) & 255) - (int)((a >> s) & 255)) * t)) << s; };
    return ch(0) | ch(8) | ch(16) | ch(24);
}
ImU32 Lighten(ImU32 c, float t) { return Mix(c, (c & 0xFF000000) | 0x00FFFFFF, t); }

// ---- state
struct GuiFonts { ImFont *body = nullptr, *bold = nullptr, *semi = nullptr, *sm = nullptr, *smB = nullptr, *title = nullptr, *huge = nullptr, *icon = nullptr, *hud = nullptr, *hudB = nullptr; };
struct Gui {
    bool ready = false; HGLRC rc = nullptr; HWND wnd = nullptr; WNDPROC oldProc = nullptr;
    float S = 1;                 // scale: 1 at 1080p
    float builtFor = 0;          // the scale the fonts were made for
    bool icons = false;
    LARGE_INTEGER freq{}, last{};
    float ox = 0, oy = 0, uw = 1, uh = 1, W = 1, H = 1;   // the game's 16:9 UI area in pixels
    float menuT = 0, pageT = 1; int lastPage = -1; bool menuWas = false;
    bool mouseWasDown = false;
} G;
GuiFonts F;
std::atomic<int> g_wheel{0};
// tests drive the ImGui mouse without real input (MxbTestUi)
struct TestMouse { bool on = false; float x = 0, y = 0; bool down = false; } g_tm;

// what the last frame drew, for the test host (MxbUiDump)
struct UiItem { std::string text; float x0, y0, x1, y1; };
std::mutex g_dumpLock;
std::vector<UiItem> g_dump, g_dumpCur;
void Rec(const std::string& t, ImVec2 a, ImVec2 b) { if (!t.empty()) g_dumpCur.push_back({t, a.x, a.y, b.x, b.y}); }

// UI space (the classic 0..1 16:9 area) <-> pixels
ImVec2 U2P(float x, float y) { return ImVec2(G.ox + x * G.uw, G.oy + y * G.uh); }
void P2U(ImVec2 p, float& x, float& y) { x = (p.x - G.ox) / G.uw; y = (p.y - G.oy) / G.uh; }

// ---- fonts: Segoe UI and the Segoe icon font from Windows (the default ImGui font if they're missing)
std::string WinFont(const char* f) { char w[MAX_PATH]; GetWindowsDirectoryA(w, MAX_PATH); std::string p = std::string(w) + "\\Fonts\\" + f; return GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES ? p : ""; }

// icons (Segoe MDL2 Assets / Segoe Fluent Icons)
#define IC_HOME "\xEE\xA0\x8F"      // E80F
#define IC_PEOPLE "\xEE\x9C\x96"    // E716
#define IC_GLOBE "\xEE\x9D\xB4"     // E774
#define IC_TILES "\xEE\xA2\xA9"     // E8A9
#define IC_LINK "\xEE\x9C\x9B"      // E71B
#define IC_GEAR "\xEE\x9C\x93"      // E713
#define IC_SHIELD "\xEE\x9F\xAF"    // E7EF
#define IC_CLOSE "\xEE\xA2\xBB"     // E8BB
#define IC_COPY "\xEE\xA3\x88"      // E8C8
#define IC_SEND "\xEE\x9C\xA4"      // E724
#define IC_FLAG "\xEE\x9F\x81"      // E7C1
#define IC_WARN "\xEE\x9E\xBA"      // E7BA
#define IC_LOCK "\xEE\x9C\xAE"      // E72E
#define IC_MOVE "\xEE\x9F\x82"      // E7C2
#define IC_TIMER "\xEE\xA4\x96"     // E916
#define IC_PIN "\xEE\x9C\x87"       // E707
#define IC_REFRESH "\xEE\x9C\xAC"   // E72C

void BuildFonts(float S) {
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();
    F = GuiFonts();
    std::string reg = WinFont("segoeui.ttf"), semi = WinFont("seguisb.ttf"), bold = WinFont("segoeuib.ttf");
    std::string icon = WinFont("SegoeIcons.ttf"); if (icon.empty()) icon = WinFont("segmdl2.ttf");
    if (semi.empty()) semi = bold.empty() ? reg : bold;
    if (bold.empty()) bold = semi;
    static const ImWchar text[] = { 0x0020, 0x00FF, 0x0100, 0x024F, 0x0370, 0x03FF, 0x0400, 0x04FF, 0x2010, 0x205E, 0x2190, 0x21FF, 0x25A0, 0x25FF, 0 };
    static const ImWchar icons[] = { 0xE700, 0xE9FF, 0xEA18, 0xEA18, 0xEA8F, 0xEA8F, 0 };
    ImFontConfig c; c.OversampleH = 2; c.OversampleV = 1; c.PixelSnapH = true;
    auto add = [&](const std::string& f, float px) -> ImFont* {
        if (f.empty()) { ImFontConfig d; d.SizePixels = px; return io.Fonts->AddFontDefault(&d); }
        return io.Fonts->AddFontFromFileTTF(f.c_str(), px, &c, text);
    };
    F.body = add(reg, 16.5f * S);
    F.semi = add(semi, 16.5f * S);
    F.bold = add(bold, 16.5f * S);
    F.sm = add(reg, 13.5f * S);
    F.smB = add(semi, 12.5f * S);
    F.title = add(bold, 25.0f * S);
    F.huge = add(bold, 40.0f * S);
    F.hud = add(semi, 30.0f * S);
    F.hudB = add(bold, 72.0f * S);
    G.icons = !icon.empty();
    if (G.icons) { ImFontConfig ic; ic.PixelSnapH = true; ic.GlyphMinAdvanceX = 18.0f * S; F.icon = io.Fonts->AddFontFromFileTTF(icon.c_str(), 17.0f * S, &ic, icons); }
    if (!F.icon) F.icon = F.body;
    io.FontDefault = F.body;
    io.Fonts->Build();
    G.builtFor = S;
}

void ApplyTheme(float S) {
    ImGuiStyle& s = ImGui::GetStyle();
    s = ImGuiStyle();
    s.WindowRounding = 16 * S; s.ChildRounding = 12 * S; s.FrameRounding = 8 * S; s.PopupRounding = 10 * S; s.ScrollbarRounding = 8 * S; s.GrabRounding = 8 * S;
    s.WindowBorderSize = 1; s.ChildBorderSize = 1; s.FrameBorderSize = 0; s.PopupBorderSize = 1;
    s.WindowPadding = ImVec2(0, 0); s.FramePadding = ImVec2(12 * S, 8 * S); s.ItemSpacing = ImVec2(10 * S, 10 * S); s.ItemInnerSpacing = ImVec2(8 * S, 6 * S);
    s.ScrollbarSize = 8 * S; s.GrabMinSize = 12 * S; s.AntiAliasedFill = true; s.AntiAliasedLines = true;
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text] = ImGui::ColorConvertU32ToFloat4(K_TEXT);
    c[ImGuiCol_TextDisabled] = ImGui::ColorConvertU32ToFloat4(K_DIM);
    c[ImGuiCol_WindowBg] = ImGui::ColorConvertU32ToFloat4(K_BG);
    c[ImGuiCol_ChildBg] = ImGui::ColorConvertU32ToFloat4(K_CARD);
    c[ImGuiCol_PopupBg] = ImGui::ColorConvertU32ToFloat4(K_CARD2);
    c[ImGuiCol_Border] = ImGui::ColorConvertU32ToFloat4(K_LINE);
    c[ImGuiCol_FrameBg] = ImGui::ColorConvertU32ToFloat4(IM_COL32(10, 12, 16, 255));
    c[ImGuiCol_FrameBgHovered] = ImGui::ColorConvertU32ToFloat4(K_CARD2);
    c[ImGuiCol_FrameBgActive] = ImGui::ColorConvertU32ToFloat4(K_CARD3);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab] = ImGui::ColorConvertU32ToFloat4(K_CARD3);
    c[ImGuiCol_ScrollbarGrabHovered] = ImGui::ColorConvertU32ToFloat4(Lighten(K_CARD3, 0.15f));
    c[ImGuiCol_ScrollbarGrabActive] = ImGui::ColorConvertU32ToFloat4(K_ACCENT);
    c[ImGuiCol_SliderGrab] = ImGui::ColorConvertU32ToFloat4(K_ACCENT);
    c[ImGuiCol_SliderGrabActive] = ImGui::ColorConvertU32ToFloat4(K_ACCENT2);
    c[ImGuiCol_Separator] = ImGui::ColorConvertU32ToFloat4(K_LINE);
}

LRESULT CALLBACK GuiWndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_MOUSEWHEEL) g_wheel += GET_WHEEL_DELTA_WPARAM(w);
    if (SwallowKeyMessage(m)) return 0;   // typing in a menu box or a notice: the game's chat doesn't get the keys
    return CallWindowProcW(G.oldProc, h, m, w, l);
}

bool GuiInit(HDC dc) {
    if (!g_gl.loaded) LoadGlExt();
    if (!ImGui::GetCurrentContext()) {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr; io.LogFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
        io.ConfigWindowsMoveFromTitleBarOnly = true;
        QueryPerformanceFrequency(&G.freq); QueryPerformanceCounter(&G.last);
    }
    if (!ImGui_ImplOpenGL2_Init()) { Log("ImGui: OpenGL backend failed"); return false; }
    G.rc = wglGetCurrentContext();
    HWND w = WindowFromDC(dc);
    if (w && w != G.wnd) {
        G.wnd = w;
        G.oldProc = (WNDPROC)SetWindowLongPtrW(w, GWLP_WNDPROC, (LONG_PTR)&GuiWndProc);
    }
    G.ready = true;
    Log("ImGui %s ready (OpenGL %s)", IMGUI_VERSION, (const char*)glGetString(GL_VERSION));
    return true;
}

void GuiShutdown() {
    if (G.wnd && G.oldProc && (WNDPROC)GetWindowLongPtrW(G.wnd, GWLP_WNDPROC) == &GuiWndProc) SetWindowLongPtrW(G.wnd, GWLP_WNDPROC, (LONG_PTR)G.oldProc);
    G.wnd = nullptr; G.oldProc = nullptr;
    if (ImGui::GetCurrentContext()) {
        if (G.ready && wglGetCurrentContext() == G.rc && G.rc) ImGui_ImplOpenGL2_Shutdown();
        ImGui::DestroyContext();
    }
    G.ready = false;
}

// smooth values: ease towards a target, stored per ID
float Anim(ImGuiID id, float target, float speed = 14) {
    float* v = ImGui::GetStateStorage()->GetFloatRef(id, target);
    float dt = ImGui::GetIO().DeltaTime;
    *v += (target - *v) * std::min(1.0f, dt * speed);
    if (fabsf(*v - target) < 0.002f) *v = target;
    return *v;
}

// ---- text
ImVec2 TextSz(ImFont* f, const std::string& t, float size = 0) { return f->CalcTextSizeA(size > 0 ? size : f->FontSize, FLT_MAX, 0, t.c_str()); }
std::string Ellipsize(ImFont* f, const std::string& t, float maxW, float size = 0) {
    if (TextSz(f, t, size).x <= maxW) return t;
    std::string s = t;
    while (!s.empty() && TextSz(f, s + "...", size).x > maxW) { s.pop_back(); while (!s.empty() && ((unsigned char)s.back() & 0xC0) == 0x80) s.pop_back(); }
    return s + "...";
}
// draws text at a screen position; align 0 left, 1 centre, 2 right
void DText(ImDrawList* dl, ImFont* f, float size, ImVec2 p, ImU32 c, const std::string& t, int align = 0, float maxW = 0) {
    if (t.empty()) return;
    std::string s = maxW > 0 ? Ellipsize(f, t, maxW, size) : t;
    ImVec2 sz = TextSz(f, s, size);
    if (align == 1) p.x -= sz.x / 2; else if (align == 2) p.x -= sz.x;
    p.x = floorf(p.x + 0.5f); p.y = floorf(p.y + 0.5f);
    dl->AddText(f, size, p, c, s.c_str());
    Rec(s, p, ImVec2(p.x + sz.x, p.y + sz.y));
}
// text in the layout
void Txt(const std::string& t, ImU32 c = K_TEXT, ImFont* f = nullptr, float maxW = 0) {
    if (!f) f = F.body;
    std::string s = maxW > 0 ? Ellipsize(f, t, maxW) : t;
    ImGui::PushFont(f); ImGui::PushStyleColor(ImGuiCol_Text, c);
    ImGui::TextUnformatted(s.c_str());
    ImGui::PopStyleColor(); ImGui::PopFont();
    Rec(s, ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
}
void TxtWrap(const std::string& t, ImU32 c = K_MUTED, ImFont* f = nullptr, float width = 0) {
    if (!f) f = F.body;
    ImGui::PushFont(f); ImGui::PushStyleColor(ImGuiCol_Text, c);
    ImGui::PushTextWrapPos(width > 0 ? ImGui::GetCursorPosX() + width : 0.0f);
    ImGui::TextUnformatted(t.c_str());
    ImGui::PopTextWrapPos(); ImGui::PopStyleColor(); ImGui::PopFont();
    Rec(t, ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
}
void Caps(const std::string& t, ImU32 c = K_MUTED) { Txt(Upper(t), c, F.smB); }
void Gap(float px) { ImGui::Dummy(ImVec2(1, px * G.S)); }
float Avail() { return ImGui::GetContentRegionAvail().x; }

// ---- icon + text helpers
void Icon(ImDrawList* dl, const char* ic, ImVec2 p, ImU32 c, float size = 0) { if (G.icons && ic) dl->AddText(F.icon, size > 0 ? size : F.icon->FontSize, p, c, ic); }

// ---- buttons. kind: 0 normal, 1 primary (orange gradient), 2 danger, 3 subtle, 4 good, 5 warn-outline
enum { B_NORMAL, B_PRIMARY, B_DANGER, B_SUBTLE, B_GOOD, B_WARN };
bool Btn(const std::string& label, ImVec2 size = ImVec2(0, 0), int kind = B_NORMAL, bool enabled = true, const char* icon = nullptr, ImFont* font = nullptr) {
    if (!font) font = F.semi;
    float S = G.S;
    ImVec2 ts = TextSz(font, label);
    float iw = icon && G.icons ? F.icon->FontSize + 6 * S : 0;
    if (size.x <= 0) size.x = ts.x + iw + 28 * S;
    if (size.y <= 0) size.y = 38 * S;
    ImGui::PushID(label.c_str()); if (icon) ImGui::PushID(icon);
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool pressed = ImGui::InvisibleButton("##b", size);
    bool hot = enabled && ImGui::IsItemHovered(), held = enabled && ImGui::IsItemActive();
    float h = Anim(ImGui::GetID("h"), hot ? 1.0f : 0.0f, 18);
    if (icon) ImGui::PopID(); ImGui::PopID();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 q(p.x + size.x, p.y + size.y);
    float r = 9 * S;
    ImU32 tc = K_TEXT;
    if (kind == B_PRIMARY) {
        // one colour, from the accent: lighter on hover, darker while pressed
        ImU32 a = Mix(K_ACCENT, K_ACCENT2, h * 0.30f);
        if (held) a = Mix(a, IM_COL32(0, 0, 0, 255), 0.15f);
        if (!enabled) a = Alpha(a, 0.4f);
        dl->AddRectFilled(p, q, a, r);
        if (h > 0) dl->AddRect(ImVec2(p.x - 2 * S, p.y - 2 * S), ImVec2(q.x + 2 * S, q.y + 2 * S), Alpha(K_ACCENT, 0.35f * h), r + 2 * S, 0, 2 * S);
        tc = enabled ? K_WHITE : Alpha(K_WHITE, 0.6f);
    } else {
        ImU32 base = kind == B_DANGER ? IM_COL32(72, 28, 32, 255) : kind == B_GOOD ? IM_COL32(24, 62, 46, 255) : kind == B_SUBTLE ? Alpha(K_CARD2, 0.0f) : K_CARD2;
        ImU32 bg = Mix(base, kind == B_DANGER ? IM_COL32(110, 36, 40, 255) : kind == B_GOOD ? IM_COL32(30, 82, 60, 255) : K_CARD3, held ? 1.0f : h * 0.8f);
        if (!enabled) bg = Alpha(bg, 0.45f);
        dl->AddRectFilled(p, q, bg, r);
        dl->AddRect(p, q, kind == B_WARN ? Alpha(K_WARN, 0.6f) : Alpha(K_WHITE, 0.05f + 0.06f * h), r, 0, 1);
        tc = !enabled ? K_DIM : kind == B_DANGER ? IM_COL32(255, 140, 140, 255) : kind == B_GOOD ? K_GOOD : kind == B_WARN ? K_WARN : K_TEXT;
    }
    float tx = p.x + (size.x - ts.x - iw) / 2, ty = p.y + (size.y - ts.y) / 2;
    if (iw > 0) { Icon(dl, icon, ImVec2(tx, p.y + (size.y - F.icon->FontSize) / 2 + 1 * S), tc); tx += iw; }
    dl->AddText(font, font->FontSize, ImVec2(floorf(tx), floorf(ty)), tc, label.c_str());
    Rec(label, p, q);
    return enabled && pressed;
}

// an iOS-style switch; returns true when clicked
bool Toggle(const char* id, bool on, bool enabled = true) {
    float S = G.S, w = 44 * S, h = 24 * S;
    ImGui::PushID(id);
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool pressed = ImGui::InvisibleButton("##t", ImVec2(w, h), ImGuiButtonFlags_EnableNav);
    bool hot = enabled && ImGui::IsItemHovered();
    float t = Anim(ImGui::GetID("k"), on ? 1.0f : 0.0f, 16);
    ImGui::PopID();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImU32 bg = Mix(IM_COL32(52, 58, 74, 255), K_ACCENT, t);
    if (hot) bg = Lighten(bg, 0.08f);
    if (!enabled) bg = Alpha(bg, 0.45f);
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), bg, h / 2);
    float kx = p.x + h / 2 + t * (w - h);
    dl->AddCircleFilled(ImVec2(kx, p.y + h / 2 + 1 * S), h / 2 - 3 * S, IM_COL32(0, 0, 0, 60), 24);
    dl->AddCircleFilled(ImVec2(kx, p.y + h / 2), h / 2 - 3 * S, enabled ? K_WHITE : IM_COL32(200, 200, 200, 255), 24);
    if (!enabled && G.icons) Icon(dl, IC_LOCK, ImVec2(p.x + w + 6 * S, p.y + 3 * S), K_DIM, 14 * S);
    Rec(on ? "On" : "Off", p, ImVec2(p.x + w, p.y + h));
    return enabled && pressed;
}

// a small tinted pill
float ChipAt(ImDrawList* dl, ImVec2 p, const std::string& t, ImU32 c, bool dot = false) {
    float S = G.S;
    ImVec2 ts = TextSz(F.smB, t);
    float dw = dot ? 12 * S : 0;
    ImVec2 q(p.x + ts.x + 20 * S + dw, p.y + ts.y + 8 * S);
    dl->AddRectFilled(p, q, Alpha(c, 0.14f), (q.y - p.y) / 2);
    dl->AddRect(p, q, Alpha(c, 0.28f), (q.y - p.y) / 2);
    if (dot) dl->AddCircleFilled(ImVec2(p.x + 13 * S, (p.y + q.y) / 2), 3.5f * S, c, 12);
    dl->AddText(F.smB, F.smB->FontSize, ImVec2(p.x + 10 * S + dw, p.y + 4 * S), c, t.c_str());
    Rec(t, p, q);
    return q.x - p.x;
}
void GChip(const std::string& t, ImU32 c, bool dot = false) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ChipAt(ImGui::GetWindowDrawList(), p, t, c, dot);
    ImGui::Dummy(ImVec2(w, TextSz(F.smB, t).y + 8 * G.S));
}

// a round avatar with the first letter
void Avatar(ImDrawList* dl, ImVec2 c, float r, const std::string& name, ImU32 col) {
    dl->AddCircleFilled(c, r, Alpha(col, 0.18f), 32);
    dl->AddCircle(c, r, Alpha(col, 0.45f), 32, 1.5f * G.S);
    std::string ini = name.empty() ? "?" : Upper(name.substr(0, 1));
    float sz = r * 1.05f;
    ImVec2 ts = TextSz(F.bold, ini, sz);
    dl->AddText(F.bold, sz, ImVec2(c.x - ts.x / 2, c.y - ts.y / 2), col, ini.c_str());
}

// a rounded rectangle with a colour gradient (left to right, or top to bottom)
void GradRect(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 c0, ImU32 c1, float r, bool vertical = false, ImDrawFlags fl = 0) {
    int v0 = dl->VtxBuffer.Size;
    dl->AddRectFilled(a, b, c0, r, fl);
    ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, v0, dl->VtxBuffer.Size, a, vertical ? ImVec2(a.x, b.y) : ImVec2(b.x, a.y), c0, c1);
}
// like GradRect, but the alpha fades too (for soft light and glow)
void GradRectA(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 c0, ImU32 c1, float r, bool vertical = false) {
    int v0 = dl->VtxBuffer.Size;
    dl->AddRectFilled(a, b, IM_COL32_WHITE, r);
    ImVec4 f0 = ImGui::ColorConvertU32ToFloat4(c0), f1 = ImGui::ColorConvertU32ToFloat4(c1);
    for (int i = v0; i < dl->VtxBuffer.Size; i++) {
        ImDrawVert& v = dl->VtxBuffer[i];
        float k = vertical ? (b.y > a.y ? (v.pos.y - a.y) / (b.y - a.y) : 0) : (b.x > a.x ? (v.pos.x - a.x) / (b.x - a.x) : 0);
        k = k < 0 ? 0 : k > 1 ? 1 : k;
        v.col = ImGui::ColorConvertFloat4ToU32(ImVec4(f0.x + (f1.x - f0.x) * k, f0.y + (f1.y - f0.y) * k, f0.z + (f1.z - f0.z) * k, f0.w + (f1.w - f0.w) * k));
    }
}
// a soft shadow under a rounded box
void Shadow(ImDrawList* dl, ImVec2 a, ImVec2 b, float r, float size, float strength = 0.35f) {
    for (int i = 6; i >= 1; i--) { float g = size * i / 6; dl->AddRectFilled(ImVec2(a.x - g, a.y - g + size * 0.35f), ImVec2(b.x + g, b.y + g + size * 0.35f), IM_COL32(0, 0, 0, (int)(255 * strength / 6 * (1.0f - (i - 1) / 6.0f))), r + g); }
}

// a spinner (loading)
void Spinner(ImDrawList* dl, ImVec2 c, float r, ImU32 col) {
    float t = (float)ImGui::GetTime() * 6;
    dl->PathClear();
    for (int i = 0; i <= 20; i++) { float a = t + i * (4.2f / 20); dl->PathLineTo(ImVec2(c.x + cosf(a) * r, c.y + sinf(a) * r)); }
    dl->PathStroke(col, 0, 2.5f * G.S);
}

// ---- cards: a rounded child window with an optional caption
void CardBegin(const char* id, ImVec2 size, const char* title = nullptr, ImU32 accent = 0, bool scroll = false) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, K_CARD);
    ImGui::PushStyleColor(ImGuiCol_Border, K_LINE);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18 * G.S, 16 * G.S));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10 * G.S, 8 * G.S));
    ImGui::BeginChild(id, size, ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding | (size.y == 0 ? ImGuiChildFlags_AutoResizeY : 0),
                      scroll ? 0 : (ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse));
    if (accent) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 p = ImGui::GetWindowPos(); float w = ImGui::GetWindowWidth();
        dl->AddRectFilled(ImVec2(p.x + 18 * G.S, p.y), ImVec2(p.x + w - 18 * G.S, p.y + 2.5f * G.S), accent, 2 * G.S);
    }
    if (title) { Caps(title); Gap(2); }
}
void CardEnd() { ImGui::EndChild(); ImGui::PopStyleVar(2); ImGui::PopStyleColor(2); }

// a stat tile: caption and a big value
void GTile(const char* id, ImVec2 size, const std::string& label, const std::string& value, ImU32 vc = K_TEXT, const char* icon = nullptr) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::Dummy(size);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float S = G.S;
    ImVec2 q(p.x + size.x, p.y + size.y);
    dl->AddRectFilled(p, q, K_CARD, 12 * S);
    dl->AddRect(p, q, K_LINE, 12 * S);
    dl->AddRectFilled(ImVec2(p.x, p.y + 14 * S), ImVec2(p.x + 3 * S, q.y - 14 * S), vc == K_TEXT ? K_CARD3 : vc, 2 * S);
    if (icon) Icon(dl, icon, ImVec2(q.x - 30 * S, p.y + 14 * S), Alpha(vc == K_TEXT ? K_MUTED : vc, 0.7f));
    DText(dl, F.smB, F.smB->FontSize, ImVec2(p.x + 16 * S, p.y + 13 * S), K_MUTED, Upper(label), 0, size.x - 50 * S);
    DText(dl, F.title, F.title->FontSize * 0.86f, ImVec2(p.x + 16 * S, p.y + 34 * S), vc, value.empty() ? "-" : value, 0, size.x - 26 * S);
    (void)id;
}

// a box you click and type in (typing goes through the plugin's keyboard capture, not ImGui)
void GField(int which, const std::string& shown, const char* placeholder, float width, bool password = false) {
    float S = G.S, h = 42 * S;
    ImGui::PushID(which);
    ImVec2 p = ImGui::GetCursorScreenPos();
    if (ImGui::InvisibleButton("##f", ImVec2(width, h), ImGuiButtonFlags_EnableNav) && g_capture != which) { g_capture = which; g_submit = false; Log("typing in a box (%d)", which); }
    bool hot = ImGui::IsItemHovered();
    ImGui::PopID();
    bool focused = g_capture == which;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 q(p.x + width, p.y + h);
    dl->AddRectFilled(p, q, focused ? IM_COL32(18, 21, 28, 255) : IM_COL32(10, 12, 16, 255), 9 * S);
    dl->AddRect(p, q, focused ? K_ACCENT : hot ? Alpha(K_WHITE, 0.16f) : Alpha(K_WHITE, 0.07f), 9 * S, 0, focused ? 1.6f * S : 1);
    if (focused) dl->AddRect(ImVec2(p.x - 3 * S, p.y - 3 * S), ImVec2(q.x + 3 * S, q.y + 3 * S), Alpha(K_ACCENT, 0.18f), 11 * S, 0, 3 * S);
    float ty = p.y + (h - F.body->FontSize) / 2;
    std::string text = shown;
    bool blink = fmodf((float)ImGui::GetTime(), 1.0f) < 0.55f;
    if (text.empty() && !focused) DText(dl, F.body, F.body->FontSize, ImVec2(p.x + 14 * S, ty), K_DIM, placeholder, 0, width - 28 * S);
    else {
        std::string vis = Ellipsize(F.body, text, width - 34 * S);
        if (vis != text) { vis = text; while (!vis.empty() && TextSz(F.body, "..." + vis).x > width - 34 * S) vis.erase(0, 1); vis = "..." + vis; }   // keep the end in view
        DText(dl, password ? F.bold : F.body, F.body->FontSize, ImVec2(p.x + 14 * S, ty), K_TEXT, vis);
        if (focused && blink) { float cx = p.x + 14 * S + TextSz(password ? F.bold : F.body, vis).x + 2 * S; dl->AddRectFilled(ImVec2(cx, ty + 2 * S), ImVec2(cx + 1.6f * S, ty + F.body->FontSize - 1 * S), K_ACCENT); }
    }
}

// segmented control: returns the clicked index, or -1
int Segmented(const char* id, const std::vector<std::string>& opts, int cur, float width) {
    float S = G.S, h = 34 * S;
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + width, p.y + h), IM_COL32(10, 12, 16, 255), 9 * S);
    float sw = width / opts.size();
    float at = Anim(ImGui::GetID(id), (float)cur, 16);
    dl->AddRectFilled(ImVec2(p.x + at * sw + 3 * S, p.y + 3 * S), ImVec2(p.x + (at + 1) * sw - 3 * S, p.y + h - 3 * S), K_CARD3, 7 * S);
    int clicked = -1;
    for (size_t i = 0; i < opts.size(); i++) {
        ImGui::SetCursorScreenPos(ImVec2(p.x + i * sw, p.y));
        ImGui::PushID(id); ImGui::PushID((int)i);
        if (ImGui::InvisibleButton("##s", ImVec2(sw, h), ImGuiButtonFlags_EnableNav)) clicked = (int)i;
        bool hot = ImGui::IsItemHovered();
        ImGui::PopID(); ImGui::PopID();
        DText(dl, F.semi, F.semi->FontSize * 0.92f, ImVec2(p.x + i * sw + sw / 2, p.y + (h - F.semi->FontSize * 0.92f) / 2 - 1 * S), (int)i == cur ? K_TEXT : hot ? K_TEXT : K_MUTED, opts[i], 1);
    }
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + h)); ImGui::Dummy(ImVec2(width, 0));
    return clicked;
}

// a thin divider in the layout
void Divider() { ImVec2 p = ImGui::GetCursorScreenPos(); ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x, p.y), ImVec2(p.x + Avail(), p.y), K_LINE, 1); Gap(8); }

// a full-width clickable row (lists); returns true when clicked
bool RowButton(const char* id, ImVec2 size, bool selected, bool& hot) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool pressed = ImGui::InvisibleButton(id, size);
    hot = ImGui::IsItemHovered();
    float h = Anim(ImGui::GetID(id), selected ? 1.0f : hot ? 0.5f : 0.0f, 18);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 q(p.x + size.x, p.y + size.y);
    dl->AddRectFilled(p, q, Mix(K_CARD2, IM_COL32(64, 40, 24, 255), selected ? h : 0) , 10 * G.S);
    if (!selected && h > 0) dl->AddRectFilled(p, q, Alpha(K_WHITE, 0.04f * h * 2), 10 * G.S);
    if (selected) dl->AddRect(p, q, Alpha(K_ACCENT, 0.55f), 10 * G.S, 0, 1.2f * G.S);
    return pressed;
}
