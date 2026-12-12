// GL test host: loads mxbmanager.dlo like MX Bikes, renders frames with an OpenGL window and calls gdi32!SwapBuffers
// (which the plugin hooks), so the Dear ImGui menu draws exactly as in the game. Driven by a script, no real input:
//   glhost.exe <dlo> <save path> "<cmd>;<cmd>;..."
// commands: frames:N   ride   any MxbTestUi command (open:N, close, edit, mouse:x,y,down, fake, note:..., shot:<bmp path>, dump)
#include <windows.h>
#include <GL/gl.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include <cmath>
struct Ev { char rider[100], bikeId[100], bikeName[100]; int gears, maxRpm, limiter, shift; float optT, alarm[2], fuel, susp[2], steer; char cat[100], trackId[100], trackName[100]; float len; int type; char server[64]; int serverType; char guid[100]; };
#pragma pack(push, 8)
struct Bike { int rpm; float engT, waterT; int gear; float fuel, speed, px, py, pz, vx, vy, vz, ax, ay, az, rot[3][3], yaw, pitch, roll, yawV, pitchV, rollV, susp[2], suspV[2]; int crashed; float steer, thr, fbr, rbr, clutch, wheel[2]; int mat[2]; float bp[2], torque; };
struct Lap { int num, invalid, time, best; };
struct AddEntry { int num; char name[100], bike[100], shortName[100], cat[100]; int unactive, gears, maxRpm; };
struct RaceSess { int session, state, length, laps, cond; float air; };
struct Classif { int session, state, time, n; };
struct ClassEntry { int num, state, best, bestNum, laps, gap, gapLaps, penalty, pit; };
struct Seg { int type; float len, radius, angle, start[2], height; };
struct TrackPos { int num; float x, y, z, yaw, trackPos; int crashed; };
#pragma pack(pop)

typedef void (*DrawFn)(int, int*, void**, int*, void**);
typedef const char* (*TestFn)(const char*);
HWND g_w; HDC g_dc; DrawFn g_draw; TestFn g_test;
float g_t = 0;

void Frame() {
    MSG m; while (PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
    RECT r; GetClientRect(g_w, &r);
    glViewport(0, 0, r.right, r.bottom);
    // a fake "track": sky and dirt
    glClearColor(0.42f, 0.55f, 0.68f, 1); glClear(GL_COLOR_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glBegin(GL_QUADS);
    glColor3f(0.45f, 0.33f, 0.22f); glVertex2f(-1, -1); glVertex2f(1, -1); glColor3f(0.58f, 0.45f, 0.32f); glVertex2f(1, -0.1f); glVertex2f(-1, -0.1f);
    glColor3f(0.30f, 0.45f, 0.25f); glVertex2f(-1, -0.1f); glVertex2f(1, -0.1f); glVertex2f(1, 0.05f); glVertex2f(-1, 0.05f);
    glEnd();
    int nq = 0, ns = 0; void *q = nullptr, *s = nullptr;
    g_draw(0, &nq, &q, &ns, &s);
    SwapBuffers(g_dc);   // through mxbikes-style gdi32 import: the plugin's hook draws ImGui here
    Sleep(15);
    g_t += 0.016f;
}

int main(int argc, char** argv) {
    if (argc < 4) { printf("glhost <dlo> <save path> <script>\n"); return 2; }
    SetProcessDPIAware();
    WNDCLASSA wc{}; wc.lpfnWndProc = DefWindowProcA; wc.hInstance = GetModuleHandleA(nullptr); wc.lpszClassName = "GlHost"; wc.style = CS_OWNDC;
    RegisterClassA(&wc);
    int W = argc > 4 ? atoi(argv[4]) : 1920, H = argc > 5 ? atoi(argv[5]) : 1080;
    RECT wr{0, 0, W, H}; AdjustWindowRect(&wr, WS_POPUP, FALSE);
    g_w = CreateWindowExA(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, "GlHost", "GL host", WS_POPUP | WS_VISIBLE, -W - 100, 0, W, H, nullptr, nullptr, wc.hInstance, nullptr);
    g_dc = GetDC(g_w);
    PIXELFORMATDESCRIPTOR pfd{ sizeof(pfd), 1, PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER, PFD_TYPE_RGBA, 32 };
    pfd.cDepthBits = 24; pfd.cStencilBits = 8;
    SetPixelFormat(g_dc, ChoosePixelFormat(g_dc, &pfd), &pfd);
    HGLRC rc = wglCreateContext(g_dc); wglMakeCurrent(g_dc, rc);
    printf("GL %s\n", (const char*)glGetString(GL_VERSION));

    HMODULE m = LoadLibraryA(argv[1]);
    if (!m) { printf("LoadLibrary failed %lu\n", GetLastError()); return 1; }
    ((int(*)(char*))GetProcAddress(m, "Startup"))(argv[2]);
    int ns, nf; char *sp, *fp; ((int(*)(int*, char**, int*, char**))GetProcAddress(m, "DrawInit"))(&ns, &sp, &nf, &fp);
    g_draw = (DrawFn)GetProcAddress(m, "Draw");
    g_test = (TestFn)GetProcAddress(m, "MxbTestUi");
    if (!g_test) { printf("no MxbTestUi export\n"); return 1; }
    auto eventInit = (void(*)(void*, int))GetProcAddress(m, "EventInit");
    auto runInit = (void(*)(void*, int))GetProcAddress(m, "RunInit");
    auto runTele = (void(*)(void*, int, float, float))GetProcAddress(m, "RunTelemetry");
    auto runLap = (void(*)(void*, int))GetProcAddress(m, "RunLap");
    auto raceSession = (void(*)(void*, int))GetProcAddress(m, "RaceSession");
    auto raceAdd = (void(*)(void*, int))GetProcAddress(m, "RaceAddEntry");
    auto raceClass = (void(*)(void*, int, void*, int))GetProcAddress(m, "RaceClassification");
    auto racePos = (void(*)(int, void*, int))GetProcAddress(m, "RaceTrackPosition");
    auto centreline = (void(*)(int, void*, void*))GetProcAddress(m, "TrackCenterline");

    Ev e{}; strcpy_s(e.rider, "Aidyn12222"); strcpy_s(e.guid, "FF011000010ABCDEF"); strcpy_s(e.trackName, "WDR MX 26 - R06"); strcpy_s(e.bikeName, "KTM 450 SX-F 2026");
    e.maxRpm = 13000; e.limiter = 13000; e.shift = 12000; e.gears = 5;
    eventInit(&e, sizeof(e));
    for (int i = 0; i < 20; i++) Frame();

    std::string script = argv[3];
    size_t p = 0;
    while (p <= script.size()) {
        size_t sc = script.find(';', p); if (sc == std::string::npos) sc = script.size();
        std::string c = script.substr(p, sc - p); p = sc + 1;
        if (c.empty()) continue;
        if (c.rfind("frames:", 0) == 0) { int n = atoi(c.c_str() + 7); for (int i = 0; i < n; i++) Frame(); continue; }
        if (c == "ride") {   // riding data: telemetry, laps, a race, the track and other riders
            runInit(nullptr, 0);
            Bike b{}; b.rpm = 10400; b.gear = 3; b.speed = 19.5f; b.thr = 0.85f; b.rbr = 0.2f; b.steer = 5; b.px = 60; b.pz = 0;
            for (int i = 0; i < 5; i++) runTele(&b, sizeof(b), 1.0f + i * 0.02f, 0);
            Lap l1{0, 0, 131443, 1}; runLap(&l1, sizeof(l1));
            Lap l2{1, 0, 129870, 1}; runLap(&l2, sizeof(l2));
            runTele(&b, sizeof(b), 40.0f, 0);
            RaceSess rs{5, 16, 0, 12, 0, 20}; raceSession(&rs, sizeof(rs));
            const char* names[] = {"Aidyn12222", "Ryan Villopoto", "J. Smith #24", "MXGuy_77", "Dirt Dog", "Kenny R", "Holeshot Hank", "Speedy Sam", "Late Braker", "Sendit Steve"};
            int nums[] = {12, 2, 24, 77, 9, 33, 41, 5, 18, 99};
            for (int i = 0; i < 10; i++) { AddEntry a{}; a.num = nums[i]; strcpy_s(a.name, names[i]); raceAdd(&a, sizeof(a)); }
            Classif c{5, 16, 600000, 10};
            ClassEntry ce[10];
            int order[] = {1, 2, 0, 3, 4, 5, 6, 7, 8, 9};
            for (int i = 0; i < 10; i++) { ce[i] = ClassEntry{nums[order[i]], 0, 128000 + i * 900, 3, 5, i * 1834, 0, 0, 0}; }
            raceClass(&c, sizeof(c), ce, sizeof(ClassEntry));
            Seg segs[6] = {{0, 220, 0, 0, {0, 0}, 0}, {1, 120, 60, 0, {0, 220}, 0}, {0, 80, 0, 90, {60, 280}, 0}, {1, 94, -30, 90, {140, 280}, 0}, {0, 160, 0, 0, {170, 250}, 0}, {1, 260, 85, 180, {170, 90}, 0}};
            centreline(6, segs, nullptr);
            TrackPos tp[10]; for (int i = 0; i < 10; i++) { float a = i * 0.6f; tp[i] = TrackPos{nums[i], 85 + 80 * cosf(a), 0, 140 + 130 * sinf(a), 0, i / 10.0f, i == 6}; }
            racePos(10, tp, sizeof(TrackPos));
            for (int i = 0; i < 5; i++) Frame();
            continue;
        }
        const char* out = g_test(c.c_str());
        if (c == "dump" || c == "page" || c == "gui") printf("%s: %s\n", c.c_str(), out);
    }
    auto deinit = (void(*)())GetProcAddress(m, "EventDeinit"); if (deinit) deinit();
    for (int i = 0; i < 3; i++) Frame();
    auto shut = (void(*)())GetProcAddress(m, "Shutdown"); if (shut) shut();
    return 0;
}
