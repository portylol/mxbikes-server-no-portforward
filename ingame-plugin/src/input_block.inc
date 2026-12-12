// ---- keeping keys and controllers away from the game
// MX Bikes reads the keyboard and controllers through DirectInput (and window messages for chat typing).
// The low-level keyboard hook can't stop that on every PC (on some it gets no keys at all), so the plugin
// also answers DirectInput for the game:
//   - typing in a menu box: the game sees no keys pressed (T, Y, Esc... don't reach it)
//   - a kick/ban notice that locks the controls: no keys, no buttons, sticks and pedals centred
// Patched in DirectInput's shared device table, so it covers devices the game opened before the plugin loaded.

typedef HRESULT(STDMETHODCALLTYPE* DiGetStateFn)(void* self, DWORD cb, void* data);
typedef HRESULT(STDMETHODCALLTYPE* DiGetDataFn)(void* self, DWORD cbObj, void* data, DWORD* inOut, DWORD flags);
typedef HRESULT(STDMETHODCALLTYPE* DiSetPropFn)(void* self, const GUID& prop, const void* ph);
typedef HRESULT(STDMETHODCALLTYPE* DiCapsFn)(void* self, void* caps);

struct DiTable { void** vt = nullptr; DiGetStateFn getState = nullptr; DiGetDataFn getData = nullptr; DiSetPropFn setProp = nullptr; DiCapsFn caps = nullptr; };
DiTable g_diA, g_diW;
std::mutex g_diLock;
struct DiDev { int kind = 0; LONG lo = 0, hi = 65535; bool ranged = false; };   // kind: 1 keyboard, 2 mouse, 3 controller
std::map<void*, DiDev> g_diDevs;
std::atomic<int> g_diBlockedKb{0}, g_diBlockedPad{0};

std::atomic<DWORD> g_kbHeldAt{0};
// typing or a notice, and a moment after (the Enter that sends a message is still down when typing ends)
bool BlockGameKeyboard() {
    DWORD now = GetTickCount();
    if (g_capture != CAP_NONE || g_blockKeys) { g_kbHeldAt = now ? now : 1; return true; }
    DWORD at = g_kbHeldAt;
    return at && now - at < 350;
}
// a notice that locks the controls, or the menu is open (the controller drives the menu then), and a moment after it closes
std::atomic<DWORD> g_padHeldAt{0};
bool BlockGameControls() {
    DWORD now = GetTickCount();
    if (g_blockKeys || g_menuOpen) { g_padHeldAt = now ? now : 1; return true; }
    DWORD at = g_padHeldAt;
    return at && now - at < 350;
}

// ---- controllers for the menu. Two sources: what the game's own DirectInput controllers report (any pad the game uses:
// PlayStation, generic, wheels; recorded as the game reads them, before anything is held), and XInput (Xbox pads).
// Read only for the menu and the open-menu combo, never sent anywhere.
struct PadSnap { DWORD buttons = 0; DWORD pov = 0xFFFFFFFF; float x = 0, y = 0; DWORD at = 0; };
std::map<void*, PadSnap> g_diPads;   // under g_diLock
typedef DWORD(WINAPI* XInputGetStateFn)(DWORD, void*);
struct XPad { DWORD packet; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; };
XInputGetStateFn g_xinput = nullptr; std::atomic<bool> g_xinputTried{false};
void LoadXInput() {
    if (g_xinputTried.exchange(true)) return;
    HMODULE x = LoadLibraryW(L"xinput1_4.dll"); if (!x) x = LoadLibraryW(L"xinput9_1_0.dll");
    if (x) g_xinput = (XInputGetStateFn)GetProcAddress(x, "XInputGetState");
}
struct PadState { bool xinput = false, dinput = false; WORD xb = 0; DWORD db = 0; DWORD pov = 0xFFFFFFFF; float dx = 0, dy = 0; float lx = 0, ly = 0; };
PadState PadNow() {
    PadState s;
    LoadXInput();
    if (g_xinput) for (DWORD i = 0; i < 4; i++) {
        XPad p{}; if (g_xinput(i, &p) != 0) continue;
        s.xinput = true; s.xb |= p.buttons;
        float lx = p.lx / 32767.0f, ly = p.ly / 32767.0f;
        if (fabsf(lx) > fabsf(s.lx)) s.lx = lx; if (fabsf(ly) > fabsf(s.ly)) s.ly = ly;
    }
    DWORD now = GetTickCount();
    std::lock_guard<std::mutex> lk(g_diLock);
    for (auto& kv : g_diPads) {
        const PadSnap& p = kv.second; if (now - p.at > 600) continue;
        s.dinput = true; s.db |= p.buttons;
        if (p.pov != 0xFFFFFFFF && (p.pov & 0xFFFF) != 0xFFFF) s.pov = p.pov;
        if (fabsf(p.x) > fabsf(s.dx)) s.dx = p.x; if (fabsf(p.y) > fabsf(s.dy)) s.dy = p.y;
    }
    return s;
}
void RecordPad(void* self, const DiDev& d, const DIJOYSTATE* j) {
    PadSnap p; p.at = GetTickCount(); p.pov = j->rgdwPOV[0];
    for (int i = 0; i < 32; i++) if (j->rgbButtons[i] & 0x80) p.buttons |= 1u << i;
    float half = std::max(1.0f, (d.hi - d.lo) / 2.0f), mid = d.lo + half;
    p.x = std::max(-1.0f, std::min(1.0f, (j->lX - mid) / half)); p.y = std::max(-1.0f, std::min(1.0f, -(j->lY - mid) / half));
    std::lock_guard<std::mutex> lk(g_diLock);
    if (g_diPads.size() > 16 && !g_diPads.count(self)) g_diPads.clear();
    g_diPads[self] = p;
}
// the open-menu combo (player.ini [menu] pad_combo): "x:<hex>" = XInput buttons, "d:<hex>" = DirectInput buttons; all held at once
bool ComboDown(const PadState& s) {
    DWORD m = g_comboMask; int k = g_comboKind;
    if (!k || !m) return false;
    return k == 1 ? (s.xb & m) == m : (s.db & m) == m;
}
// a DirectInput pad as Xbox buttons, for the menu (pad_layout: 0 Xbox-style button order, 1 PlayStation)
WORD DiAsXbox(const PadState& s) {
    WORD b = 0; DWORD d = s.db; bool ps = g_padLayout == 1;
    auto on = [&](int i) { return (d >> i) & 1; };
    if (ps) { if (on(1)) b |= 0x1000; if (on(2)) b |= 0x2000; if (on(0)) b |= 0x4000; if (on(3)) b |= 0x8000; if (on(8)) b |= 0x0020; if (on(9)) b |= 0x0010; }
    else { if (on(0)) b |= 0x1000; if (on(1)) b |= 0x2000; if (on(2)) b |= 0x4000; if (on(3)) b |= 0x8000; if (on(6)) b |= 0x0020; if (on(7)) b |= 0x0010; }
    if (on(4)) b |= 0x0100; if (on(5)) b |= 0x0200;
    if (s.pov != 0xFFFFFFFF && (s.pov & 0xFFFF) != 0xFFFF) {
        DWORD a = s.pov;
        if (a >= 31500 || a <= 4500) b |= 0x0001; if (a >= 4500 && a <= 13500) b |= 0x0008;
        if (a >= 13500 && a <= 22500) b |= 0x0002; if (a >= 22500 && a <= 31500) b |= 0x0004;
    }
    return b;
}

DiDev DiKind(DiTable& t, void* self) {
    {
        std::lock_guard<std::mutex> lk(g_diLock);
        auto it = g_diDevs.find(self);
        if (it != g_diDevs.end() && it->second.kind) return it->second;
    }
    DIDEVCAPS c{}; c.dwSize = sizeof(c);
    int kind = 3;
    if (t.caps && SUCCEEDED(t.caps(self, &c))) {
        BYTE ty = (BYTE)(c.dwDevType & 0xFF);
        kind = ty == DI8DEVTYPE_KEYBOARD ? 1 : ty == DI8DEVTYPE_MOUSE ? 2 : 3;
    }
    std::lock_guard<std::mutex> lk(g_diLock);
    DiDev& d = g_diDevs[self]; d.kind = kind; return d;
}

void DiNeutral(const DiDev& d, DWORD cb, void* data) {
    if (d.kind == 1) { memset(data, 0, cb); return; }
    if (d.kind == 2) { memset(data, 0, cb); return; }
    // a controller: centre every axis, release every button, POV hats centred
    if (cb != sizeof(DIJOYSTATE) && cb != sizeof(DIJOYSTATE2)) { memset(data, 0, cb); return; }
    LONG mid = d.lo + (d.hi - d.lo) / 2;
    auto* j = (DIJOYSTATE*)data;
    memset(data, 0, cb);
    j->lX = j->lY = j->lZ = j->lRx = j->lRy = j->lRz = mid;
    j->rglSlider[0] = j->rglSlider[1] = mid;
    for (auto& p : j->rgdwPOV) p = 0xFFFFFFFF;
}

template <DiTable* T>
HRESULT STDMETHODCALLTYPE DiGetStateHook(void* self, DWORD cb, void* data) {
    HRESULT hr = T->getState(self, cb, data);
    if (FAILED(hr) || !data || !cb) return hr;
    bool kb = BlockGameKeyboard(), pad = BlockGameControls();
    bool joy = cb == sizeof(DIJOYSTATE) || cb == sizeof(DIJOYSTATE2);
    if (!kb && !pad && !joy) return hr;
    DiDev d = DiKind(*T, self);
    if (d.kind == 3 && joy) RecordPad(self, d, (const DIJOYSTATE*)data);   // for the menu and the combo, before it's held
    if (!kb && !pad) return hr;
    if ((d.kind == 1 && kb) || (d.kind != 1 && pad)) {
        DiNeutral(d, cb, data);
        if (d.kind == 1) { if (g_diBlockedKb++ == 0) Log("input: the game's keyboard is held while you type or a notice shows"); }
        else if (g_diBlockedPad++ == 0) Log("input: the game's controllers are held while a notice or the menu shows");
    }
    return hr;
}

template <DiTable* T>
HRESULT STDMETHODCALLTYPE DiGetDataHook(void* self, DWORD cbObj, void* data, DWORD* inOut, DWORD flags) {
    HRESULT hr = T->getData(self, cbObj, data, inOut, flags);
    if (FAILED(hr) || !inOut) return hr;
    bool kb = BlockGameKeyboard(), pad = BlockGameControls();
    if (!kb && !pad) return hr;
    DiDev d = DiKind(*T, self);
    if ((d.kind == 1 && kb) || (d.kind != 1 && pad)) *inOut = 0;   // the presses happened, but the game doesn't hear of them
    return hr;
}

template <DiTable* T>
HRESULT STDMETHODCALLTYPE DiSetPropHook(void* self, const GUID& prop, const void* ph) {
    HRESULT hr = T->setProp(self, prop, ph);
    if (SUCCEEDED(hr) && &prop == &DIPROP_RANGE && ph) {   // the game's axis range: "centred" is the middle of it
        auto r = (const DIPROPRANGE*)ph;
        std::lock_guard<std::mutex> lk(g_diLock);
        DiDev& d = g_diDevs[self];
        if (r->diph.dwHow == DIPH_DEVICE || !d.ranged) { d.lo = r->lMin; d.hi = r->lMax; d.ranged = true; }
    }
    return hr;
}

template <DiTable* T>
bool DiPatch(void* dev, DiGetStateFn gs, DiGetDataFn gd, DiSetPropFn sp) {
    void** vt = *(void***)dev;
    if (T->vt == vt) return true;
    DWORD old;
    if (!VirtualProtect(&vt[3], sizeof(void*) * 8, PAGE_READWRITE, &old)) return false;
    T->vt = vt;
    T->caps = (DiCapsFn)vt[3];
    T->setProp = (DiSetPropFn)vt[6];
    T->getState = (DiGetStateFn)vt[9];
    T->getData = (DiGetDataFn)vt[10];
    vt[6] = (void*)sp; vt[9] = (void*)gs; vt[10] = (void*)gd;
    VirtualProtect(&vt[3], sizeof(void*) * 8, old, &old);
    return true;
}

void DiUnpatch(DiTable& t) {
    if (!t.vt) return;
    DWORD old;
    if (VirtualProtect(&t.vt[3], sizeof(void*) * 8, PAGE_READWRITE, &old)) {
        t.vt[6] = (void*)t.setProp; t.vt[9] = (void*)t.getState; t.vt[10] = (void*)t.getData;
        VirtualProtect(&t.vt[3], sizeof(void*) * 8, old, &old);
    }
    t.vt = nullptr;
}

void HookGameInput() {
    HMODULE di = GetModuleHandleW(L"dinput8.dll");
    if (!di) di = LoadLibraryW(L"dinput8.dll");
    typedef HRESULT(WINAPI* CreateFn)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
    auto create = di ? (CreateFn)GetProcAddress(di, "DirectInput8Create") : nullptr;
    if (!create) { Log("input: DirectInput not found, the game's keys can't be held"); return; }
    bool a = false, w = false;
    IDirectInput8A* ia = nullptr;
    if (SUCCEEDED(create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8A, (void**)&ia, nullptr)) && ia) {
        IDirectInputDevice8A* k = nullptr;
        if (SUCCEEDED(ia->CreateDevice(GUID_SysKeyboard, &k, nullptr)) && k) { a = DiPatch<&g_diA>(k, &DiGetStateHook<&g_diA>, &DiGetDataHook<&g_diA>, &DiSetPropHook<&g_diA>); k->Release(); }
        ia->Release();
    }
    IDirectInput8W* iw = nullptr;
    if (SUCCEEDED(create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8W, (void**)&iw, nullptr)) && iw) {
        IDirectInputDevice8W* k = nullptr;
        if (SUCCEEDED(iw->CreateDevice(GUID_SysKeyboard, &k, nullptr)) && k) {
            if (*(void***)k == g_diA.vt) w = true;   // same table as the A one: already done
            else w = DiPatch<&g_diW>(k, &DiGetStateHook<&g_diW>, &DiGetDataHook<&g_diW>, &DiSetPropHook<&g_diW>);
            k->Release();
        }
        iw->Release();
    }
    Log("input: game keyboard and controllers %s", a || w ? "can be held (typing, notices)" : "NOT hooked");
}

void UnhookGameInput() { DiUnpatch(g_diA); DiUnpatch(g_diW); }

// window messages: chat typing and the chat key also come this way
bool SwallowKeyMessage(UINT m) {
    if (!BlockGameKeyboard()) return false;
    return m == WM_KEYDOWN || m == WM_KEYUP || m == WM_CHAR || m == WM_DEADCHAR || m == WM_UNICHAR;
}
