// Test host: loads mxbmanager.dlo the way MX Bikes does and drives it against a real MXB Server Manager relay.
//   host.exe <path to dlo> <save path> <relay port>
// Opens a 1280x720 "game" window in front and works the menu with the mouse and keyboard like a player would
// (it only sends input while its own window is in front, and stops otherwise).
//   1. F8 in the menus (no event)            -> nothing
//   2. EventInit + game traffic to the relay -> the plugin says hello: server-settings pop-up + join hint
//   3. F8, Admin tab, type the password      -> logged in, player list
//   4. pick yourself, a reason, Kick twice   -> the relay kicks: full-screen kick notice
//   5. Settings tab, toggle the hint         -> player.ini
//   6. Discord tab                           -> link code
//   7. a new event, game traffic to the server-list address -> the plugin sends it to the "playit" address instead
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <thread>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
struct Ev { char rider[100], bikeId[100], bikeName[100]; int gears, maxRpm, limiter, shift; float optT, alarm[2], fuel, susp[2], steer; char cat[100], trackId[100], trackName[100]; float len; int type; char server[64]; int serverType; char guid[100]; };
#pragma pack(push, 8)
struct Quad { float pos[4][2]; int sprite; unsigned long color; };
struct Str { char text[100]; float pos[2]; int font; float size; int justify; unsigned long color; };
struct Bike { int rpm; float engT, waterT; int gear; float fuel, speed, px, py, pz, vx, vy, vz, ax, ay, az, rot[3][3], yaw, pitch, roll, yawV, pitchV, rollV, susp[2], suspV[2]; int crashed; float steer, thr, fbr, rbr, clutch, wheel[2]; int mat[2]; float bp[2], torque; };
struct Lap { int num, invalid, time, best; };
struct AddEntry { int num; char name[100], bike[100], shortName[100], cat[100]; int unactive, gears, maxRpm; };
struct RaceSess { int session, state, length, laps, cond; float air; };
struct Classif { int session, state, time, n; };
struct ClassEntry { int num, state, best, bestNum, laps, gap, gapLaps, penalty, pit; };
struct Seg { int type; float len, radius, angle, start[2], height; };
#pragma pack(pop)

static HWND g_w;
static void DrawQuiet();
// like the game: messages, and a frame every ~16 ms
static void Pump(int ms) { DWORD end = GetTickCount() + ms; MSG m; do { while (PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); } DrawQuiet(); Sleep(16); } while (GetTickCount() < end); }
static std::atomic<bool> g_traffic{false}, g_quit{false};
static std::string g_target = "127.0.0.1";
static int g_port = 0;
static void GameTraffic() {
    SOCKET s = socket(AF_INET6, SOCK_DGRAM, IPPROTO_UDP);   // like MX Bikes: an IPv6 socket talking to v4-mapped addresses
    DWORD off = 0; setsockopt(s, IPPROTO_IPV6, IPV6_V6ONLY, (char*)&off, sizeof(off));
    u_long nb = 1; ioctlsocket(s, FIONBIO, &nb);
    while (!g_quit) {
        if (g_traffic) {
            sockaddr_in6 a{}; a.sin6_family = AF_INET6; a.sin6_port = htons((u_short)g_port);
            in_addr v4; inet_pton(AF_INET, g_target.c_str(), &v4);
            a.sin6_addr.u.Byte[10] = 0xFF; a.sin6_addr.u.Byte[11] = 0xFF; memcpy(&a.sin6_addr.u.Byte[12], &v4, 4);
            sendto(s, "GAMEDATA", 8, 0, (sockaddr*)&a, sizeof(a));
            char buf[256]; sockaddr_storage from; int fl = sizeof(from);
            recvfrom(s, buf, sizeof(buf), 0, (sockaddr*)&from, &fl);
        }
        Sleep(30);
    }
    closesocket(s);
}

static bool Front() {
    if (GetForegroundWindow() == g_w) return true;
    SetForegroundWindow(g_w); Pump(300);
    if (GetForegroundWindow() == g_w) return true;
    printf("!! the test window isn't in front: not sending input\n");
    return false;
}
static void Key(WORD vk, bool up) { INPUT in{}; in.type = INPUT_KEYBOARD; in.ki.wVk = vk; in.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0; SendInput(1, &in, sizeof(INPUT)); }
static bool Press(WORD vk) { if (!Front()) return false; Key(vk, false); Pump(120); Key(vk, true); Pump(150); return true; }

typedef void (*DrawFn)(int, int*, void**, int*, void**);
static DrawFn draw;
static std::vector<Str> g_last;
static int Frame(const char* what, bool print = true) {
    int nq = -1, nstr = -1; void* q = nullptr; void* s = nullptr; draw(0, &nq, &q, &nstr, &s);
    g_last.assign((Str*)s, (Str*)s + (nstr > 0 ? nstr : 0));
    if (print) {
        printf("%s: Draw -> %d quads, %d strings\n", what, nq, nstr);
        for (auto& t : g_last) printf("    \"%s\"\n", t.text);
    }
    return nstr;
}
static bool Has(const char* text) { for (auto& t : g_last) if (strstr(t.text, text)) return true; return false; }
static void DrawQuiet() { if (draw) Frame("", false); }
static int g_fail = 0;
static void Expect(bool ok, const char* what) { printf("%s %s\n", ok ? "PASS" : "FAIL", what); if (!ok) g_fail++; }

// clicks a string from the last frame, like a player would
static bool Click(const char* text) {
    const Str* hit = nullptr;
    for (auto& t : g_last) if (strcmp(t.text, text) == 0) { hit = &t; break; }
    if (!hit) for (auto& t : g_last) if (strstr(t.text, text)) { hit = &t; break; }
    if (!hit) { printf("!! no \"%s\" on screen to click\n", text); g_fail++; return false; }
    float x = hit->pos[0] + (hit->justify == 0 ? 0.01f : hit->justify == 2 ? -0.01f : 0), y = hit->pos[1] + hit->size * 0.5f;
    RECT r; GetClientRect(g_w, &r); float W = (float)r.right, H = (float)r.bottom;
    POINT p;
    if (W / H >= 16.0f / 9.0f) { float uw = H * 16.0f / 9.0f; p.x = (LONG)(x * uw + (W - uw) / 2); p.y = (LONG)(y * H); }
    else { float uh = W * 9.0f / 16.0f; p.x = (LONG)(x * W); p.y = (LONG)(y * uh + (H - uh) / 2); }
    ClientToScreen(g_w, &p);
    if (!Front()) return false;
    SetCursorPos(p.x, p.y); Pump(80);
    INPUT in{}; in.type = INPUT_MOUSE; in.mi.dwFlags = MOUSEEVENTF_LEFTDOWN; SendInput(1, &in, sizeof(INPUT)); Pump(80);
    in.mi.dwFlags = MOUSEEVENTF_LEFTUP; SendInput(1, &in, sizeof(INPUT)); Pump(80);
    printf("clicked \"%s\"\n", text);
    return true;
}
static bool Exact(const char* text) { for (auto& t : g_last) if (strcmp(t.text, text) == 0) return true; return false; }
static const Str* Find(const char* text) { for (auto& t : g_last) if (strcmp(t.text, text) == 0) return &t; return nullptr; }
static POINT UiToScreen(float x, float y) {
    RECT r; GetClientRect(g_w, &r); float W = (float)r.right, H = (float)r.bottom; POINT p;
    if (W / H >= 16.0f / 9.0f) { float uw = H * 16.0f / 9.0f; p.x = (LONG)(x * uw + (W - uw) / 2); p.y = (LONG)(y * H); }
    else { float uh = W * 9.0f / 16.0f; p.x = (LONG)(x * W); p.y = (LONG)(y * uh + (H - uh) / 2); }
    ClientToScreen(g_w, &p); return p;
}
static void ClickUi(float x, float y) {
    if (!Front()) return;
    POINT p = UiToScreen(x, y); SetCursorPos(p.x, p.y); Pump(80);
    INPUT in{}; in.type = INPUT_MOUSE; in.mi.dwFlags = MOUSEEVENTF_LEFTDOWN; SendInput(1, &in, sizeof(INPUT)); Pump(80);
    in.mi.dwFlags = MOUSEEVENTF_LEFTUP; SendInput(1, &in, sizeof(INPUT)); Pump(150);
}
// drags with the mouse in UI space, like moving a widget
static void DragUi(float x0, float y0, float x1, float y1) {
    if (!Front()) return;
    POINT a = UiToScreen(x0, y0); SetCursorPos(a.x, a.y); Pump(80);
    INPUT in{}; in.type = INPUT_MOUSE; in.mi.dwFlags = MOUSEEVENTF_LEFTDOWN; SendInput(1, &in, sizeof(INPUT)); Pump(80);
    for (int i = 1; i <= 12; i++) { POINT p = UiToScreen(x0 + (x1 - x0) * i / 12, y0 + (y1 - y0) * i / 12); SetCursorPos(p.x, p.y); Pump(30); }
    Pump(60); in.mi.dwFlags = MOUSEEVENTF_LEFTUP; SendInput(1, &in, sizeof(INPUT)); Pump(120);
    printf("dragged (%.3f,%.3f) -> (%.3f,%.3f)\n", x0, y0, x1, y1);
}
static void Type(const char* s) {
    for (; *s; s++) { if (!Front()) return; SHORT v = VkKeyScanA(*s); bool sh = (v >> 8) & 1; if (sh) Key(VK_SHIFT, false); Key(LOBYTE(v), false); Pump(30); Key(LOBYTE(v), true); if (sh) Key(VK_SHIFT, true); Pump(30); }
}

int main(int argc, char** argv) {
    if (argc < 4) { printf("usage: host <dlo> <save path> <relay port>\n"); return 2; }
    WSADATA wsa; WSAStartup(MAKEWORD(2, 2), &wsa);
    g_port = atoi(argv[3]);
    WNDCLASSA wc{}; wc.lpfnWndProc = DefWindowProcA; wc.hInstance = GetModuleHandleA(nullptr); wc.lpszClassName = "FakeMxBikes"; wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassA(&wc);
    RECT wr{0, 0, 1280, 720}; AdjustWindowRect(&wr, WS_OVERLAPPEDWINDOW, FALSE);
    g_w = CreateWindowA("FakeMxBikes", "Fake MX Bikes", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 100, 100, wr.right - wr.left, wr.bottom - wr.top, nullptr, nullptr, wc.hInstance, nullptr);
    SetForegroundWindow(g_w); Pump(300);
    if (!Front()) return 3;

    HMODULE m = LoadLibraryA(argv[1]);
    if (!m) { printf("LoadLibrary failed %lu\n", GetLastError()); return 1; }
    const char* names[] = {"GetModID","GetModDataVersion","GetInterfaceVersion","Startup","Shutdown","EventInit","EventDeinit","RunInit","RunDeinit","RunStart","RunStop","RunLap","RunSplit","RunTelemetry","DrawInit","Draw","TrackCenterline","RaceEvent","RaceDeinit","RaceAddEntry","RaceRemoveEntry","RaceSession","RaceSessionState","RaceLap","RaceSplit","RaceHoleshot","RaceCommunication","RaceClassification","RaceTrackPosition","RaceVehicleData","SpectateVehicles","SpectateCameras"};
    int missing = 0; for (auto n : names) if (!GetProcAddress(m, n)) { printf("missing export %s\n", n); missing++; }
    Expect(missing == 0, "all exports present");
    printf("Startup -> %d\n", ((int(*)(char*))GetProcAddress(m, "Startup"))(argv[2]));
    int ns = -1, nf = -1; char* sp = nullptr; char* fp = nullptr;
    ((int(*)(int*, char**, int*, char**))GetProcAddress(m, "DrawInit"))(&ns, &sp, &nf, &fp);
    draw = (DrawFn)GetProcAddress(m, "Draw");
    auto eventInit = (void(*)(void*, int))GetProcAddress(m, "EventInit");
    auto eventDeinit = (void(*)())GetProcAddress(m, "EventDeinit");
    std::thread game(GameTraffic);
    auto runInit = (void(*)(void*, int))GetProcAddress(m, "RunInit");
    auto runTele = (void(*)(void*, int, float, float))GetProcAddress(m, "RunTelemetry");
    auto runLap = (void(*)(void*, int))GetProcAddress(m, "RunLap");
    auto raceSession = (void(*)(void*, int))GetProcAddress(m, "RaceSession");
    auto raceAdd = (void(*)(void*, int))GetProcAddress(m, "RaceAddEntry");
    auto raceClass = (void(*)(void*, int, void*, int))GetProcAddress(m, "RaceClassification");
    auto centreline = (void(*)(int, void*, void*))GetProcAddress(m, "TrackCenterline");
    bool noHook = getenv("MXB_TEST_NO_HOOK") != nullptr;
    printf("keyboard: %s\n", noHook ? "key poller only (no hook)" : "hook + key poller");

    Press(VK_F8); Pump(300);
    Expect(Frame("1. menus, after F8") == 0, "no menu outside a track");

    Ev e{}; strcpy_s(e.rider, "Test Rider"); strcpy_s(e.guid, "FF011000010ABCDEF"); strcpy_s(e.server, "Test Server"); strcpy_s(e.trackName, "Test Track"); strcpy_s(e.bikeName, "Test Bike 450");
    // like a LAN join: the game talks to the game port, the relay is one port below
    int relayPort = g_port; g_port = relayPort + 1;
    eventInit(&e, sizeof(e));
    g_traffic = true;
    Pump(7000);
    Frame("2. on track, joined (game port, relay one below)");
    Expect(Has("Server settings") && Has("Kick and ban notices"), "server-settings pop-up");
    Expect(Has("for the MXB menu"), "join hint");
    Expect(Has("2 players"), "server widget with players");

    // riding: telemetry, a lap, a race classification, the track
    runInit(nullptr, 0);
    Bike b{}; b.rpm = 9000; b.gear = 3; b.speed = 20.0f; b.thr = 0.8f; b.px = 10; b.pz = 20;
    for (int i = 0; i < 5; i++) runTele(&b, sizeof(b), 1.0f + i * 0.02f, 0);
    Lap l{1, 0, 95123, 1}; runLap(&l, sizeof(l));
    runTele(&b, sizeof(b), 1.2f, 0);
    RaceSess rs{5, 16, 0, 10, 0, 20}; raceSession(&rs, sizeof(rs));
    AddEntry a5{}; a5.num = 5; strcpy_s(a5.name, "Test Rider"); raceAdd(&a5, sizeof(a5));
    AddEntry a7{}; a7.num = 7; strcpy_s(a7.name, "Other Guy"); raceAdd(&a7, sizeof(a7));
    Classif c{5, 16, 60000, 2}; ClassEntry ce[2] = {{7, 0, 94000, 1, 2, 0, 0, 0, 0}, {5, 0, 95123, 1, 2, 1234, 0, 0, 0}};
    raceClass(&c, sizeof(c), ce, sizeof(ClassEntry));
    Seg segs[4] = {{0, 100, 0, 0, {0, 0}, 0}, {1, 157, 50, 0, {0, 100}, 0}, {0, 100, 0, 180, {100, 100}, 0}, {1, 157, 50, 180, {100, 0}, 0}};
    centreline(4, segs, nullptr);
    Pump(400);
    Frame("2b. riding widgets");
    Expect(Exact("72") && Has("KM/H") && Exact("3"), "speed widget: 72 km/h, 3rd gear");
    Expect(Has("1:35.123"), "lap timer shows the lap");
    Expect(Has("RACE 1") && Has("Other Guy") && Has("+1.234"), "standings with gap");
    Expect(Has("P2 / 2"), "my position on the lap timer");

    Press(VK_F8); Pump(1500);
    Frame("3. menu home");
    Expect(Has("Hey, Test Rider") && Has("MXB Server Manager"), "home page + manager chip");
    Expect(Has("PLAYERS") && Has("SESSION"), "home tiles");
    Expect(Has("Play time") || Has("Status"), "your player card on home");
    Expect(Has("THIS SESSION") && Has("72 km/h"), "session stats on home");
    Click("Players"); Pump(1500); Frame("3. players page");
    Expect(Has("ONLINE NOW (2)"), "online list");
    Click("#7"); Pump(1500); Frame("3. a player's card");
    Expect(Has("Other Guy") && Has("Status"), "player card");
    Click("Report player"); Pump(200); Click("Wrong way"); Pump(100); Click("Send report"); Pump(2500);
    Frame("3. report sent", false);
    Expect(Has("Reported Other Guy"), "report reaches the server");
    Click("Server"); Pump(300); Frame("3. server page");
    Expect(Has("TRACK") && Has("WEATHER") && Has("JOIN AND COMMUNITY"), "server dashboard");
    Click("Admin"); Pump(200); Frame("3. admin tab");
    Expect(Has("Admin login"), "admin login page");
    Click("Click here, then type the password"); Pump(100);
    Type("wrongpass"); Press(VK_RETURN); Pump(2500);
    Frame("3. wrong password", false);
    Expect(Has("Wrong password"), "wrong password refused");
    Click("Click here, then type the password"); Pump(100);
    Type("testpass1"); Pump(100);
    Frame("3. typed", false);
    Expect(Exact("*********") || Exact("*********|"), "password shows as 9 dots (no doubled keys)");
    Press(VK_RETURN); Pump(3000);
    Frame("3. logged in");
    Expect(Has("MODERATE") && Has("ONLINE NOW (2)"), "admin page with players");
    Click("Click here and type"); Pump(100);
    Type("Hello riders"); Pump(100); Frame("3. typed a message", false);
    Expect(Exact("Hello riders") || Exact("Hello riders|"), "message typed");
    Press(VK_RETURN); Pump(2500); Frame("3. message sent");
    Expect(!Has("Sending..."), "server answered the message");
    Click("#5"); Pump(200); Click("Wrong-way riding"); Pump(200); Frame("4. reason picked");
    Expect(Has("Reason: Wrong-way riding"), "reason picked");
    Click("Kick"); Pump(100); Frame("4. armed", false);
    Expect(Has("Sure?"), "kick asks to confirm");
    Click("Sure?"); Pump(4000);
    Frame("4. after kick");
    Expect(Has("You have been kicked") && Has("Wrong-way riding"), "full-screen kick notice");
    Press(VK_F8); Pump(200); Frame("4. F8 during the notice", false);
    Expect(!Has("MXB"), "menu can't open over the notice");
    eventDeinit();
    Expect(Frame("after EventDeinit") == 0, "nothing drawn off track");

    // a new event, the game now joins through the server-list address
    g_traffic = false; Pump(200);
    g_target = "198.51.100.7"; g_port = relayPort;
    eventInit(&e, sizeof(e));
    g_traffic = true;
    Pump(6000);
    Press(VK_F8); Pump(300);
    Frame("5. menu reopened", false);
    Click("Settings"); Pump(300); Frame("5. settings");
    Expect(Has("Locked: forced by"), "forced setting shows as locked");
    Expect(!Has("Widget position"), "widget settings moved off the Settings page");
    Click("Widgets"); Pump(300); Frame("5b. widgets page");
    Expect(Has("Speed and gear") && Has("Track map") && Has("Standings"), "widgets page");
    { int k = 0; const Str* hit = nullptr;   // turn the map on: the 6th On/Off button
      for (auto& s : g_last) if (!strcmp(s.text, "On") || !strcmp(s.text, "Off")) { if (++k == 6) { hit = &s; break; } }
      if (hit && !strcmp(hit->text, "Off")) ClickUi(hit->pos[0], hit->pos[1] + 0.008f); }
    Click("Move and resize on screen"); Pump(400); Frame("5c. edit mode");
    Expect(Has("Move and resize widgets") && Has("TRACK"), "edit mode with the map on");
    const Str* kmh = Find("KM/H"); float kx0 = kmh ? kmh->pos[0] : 0;
    DragUi(0.45f, 0.90f, 0.30f, 0.70f); Frame("5d. moved", false);
    kmh = Find("KM/H");
    Expect(kmh && kmh->pos[0] < kx0 - 0.1f, "speed widget dragged left");
    DragUi(0.421f, 0.776f, 0.50f, 0.83f); Frame("5e. resized");
    Expect(Has("150%") || Has("149%") || Has("151%"), "speed widget resized to about 150%");
    Click("Done"); Pump(300); Frame("5f. done", false);
    Expect(Has("ON-TRACK WIDGETS"), "back in the menu after Done");
    Click("Discord"); Pump(200); Frame("6. discord", false);
    Expect(Has("MXB-"), "link code");
    Click("Server"); Pump(1500); Frame("7. server page (through the route)", false);
    Expect(Has("MXB Server Manager"), "server answered through the playit route");
    Press(VK_ESCAPE); Pump(200);
    Frame("Esc", false);
    Expect(!Has("MENU"), "Esc closes the menu");
    eventDeinit();
    g_traffic = false;
    ((void(*)())GetProcAddress(m, "Shutdown"))();
    FreeLibrary(m);
    g_quit = true; game.join();
    printf("done: %d failure(s)\n", g_fail);
    return g_fail ? 1 : 0;
}
