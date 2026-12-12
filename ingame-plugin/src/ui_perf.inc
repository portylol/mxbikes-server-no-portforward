// ================================================================ PC performance widget: FPS, frame time, ping, CPU, GPU, memory
// Frame times come from the SwapBuffers hook (every frame the game shows). Everything else is sampled once a second
// on its own thread (PDH for the GPU, DXGI for video memory), so the game's frame never waits on Windows counters.
#include <pdh.h>
#include <pdhmsg.h>
#include <dxgi1_4.h>
#pragma comment(lib, "pdh.lib")
#pragma comment(lib, "dxgi.lib")

struct PerfFrames {
    LARGE_INTEGER last{}, freq{};
    float ms[240]{}; int n = 0, at = 0;      // ring of the last 240 frame times
    float fps = 0, avgMs = 0, low1 = 0;      // updated twice a second
    DWORD calcAt = 0;
};
PerfFrames g_pf;                              // render thread only

struct PerfSys { float cpuGame = -1, cpuAll = -1, gpu = -1, ramGame = -1, ramUsed = -1, ramTotal = -1, vram = -1, vramBudget = -1; };
std::mutex g_perfLock;
PerfSys g_perf;
std::thread g_perfThread;
std::atomic<bool> g_perfWanted{false};

void PerfFrame() {   // call once per SwapBuffers
    LARGE_INTEGER now; QueryPerformanceCounter(&now);
    if (!g_pf.freq.QuadPart) QueryPerformanceFrequency(&g_pf.freq);
    if (g_pf.last.QuadPart) {
        float ms = (float)((now.QuadPart - g_pf.last.QuadPart) * 1000.0 / g_pf.freq.QuadPart);
        if (ms > 0 && ms < 2000) { g_pf.ms[g_pf.at] = ms; g_pf.at = (g_pf.at + 1) % 240; if (g_pf.n < 240) g_pf.n++; }
    }
    g_pf.last = now;
    DWORD t = GetTickCount();
    if (t - g_pf.calcAt >= 500 && g_pf.n > 4) {
        g_pf.calcAt = t;
        std::vector<float> v(g_pf.ms, g_pf.ms + g_pf.n);
        float sum = 0; for (float x : v) sum += x;
        g_pf.avgMs = sum / v.size(); g_pf.fps = g_pf.avgMs > 0 ? 1000.0f / g_pf.avgMs : 0;
        std::sort(v.begin(), v.end(), std::greater<float>());
        size_t k = std::max<size_t>(1, v.size() / 100); float worst = 0; for (size_t i = 0; i < k; i++) worst += v[i];
        g_pf.low1 = worst > 0 ? 1000.0f * k / worst : 0;
    }
}

void PerfLoop() {
    ULONGLONG lastIdle = 0, lastKernel = 0, lastUser = 0, lastProc = 0, lastWall = 0;
    SYSTEM_INFO si; GetSystemInfo(&si); int cpus = std::max(1, (int)si.dwNumberOfProcessors);
    PDH_HQUERY q = nullptr; PDH_HCOUNTER gpuC = nullptr;
    if (PdhOpenQueryW(nullptr, 0, &q) == ERROR_SUCCESS) {
        if (PdhAddEnglishCounterW(q, L"\\GPU Engine(*engtype_3D)\\Utilization Percentage", 0, &gpuC) != ERROR_SUCCESS) gpuC = nullptr;
        PdhCollectQueryData(q);
    }
    IDXGIAdapter3* ad = nullptr;
    {   IDXGIFactory1* fac = nullptr;
        if (SUCCEEDED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&fac))) {
            SIZE_T best = 0; IDXGIAdapter1* a1 = nullptr;
            for (UINT i = 0; fac->EnumAdapters1(i, &a1) != DXGI_ERROR_NOT_FOUND; i++) {   // the card with the most video memory
                DXGI_ADAPTER_DESC1 d; a1->GetDesc1(&d);
                IDXGIAdapter3* a3 = nullptr;
                if (!(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) && d.DedicatedVideoMemory > best && SUCCEEDED(a1->QueryInterface(__uuidof(IDXGIAdapter3), (void**)&a3))) {
                    if (ad) ad->Release(); ad = a3; best = d.DedicatedVideoMemory;
                }
                a1->Release();
            }
            fac->Release();
        }
    }
    Log("pc stats: GPU load %s, video memory %s", gpuC ? "on" : "off", ad ? "on" : "off");
    auto u64 = [](FILETIME f) { return ((ULONGLONG)f.dwHighDateTime << 32) | f.dwLowDateTime; };
    while (g_running) {
        for (int i = 0; i < 10 && g_running; i++) Sleep(100);
        if (!g_running) break;
        if (!g_perfWanted) continue;
        PerfSys p;
        FILETIME fi, fk, fu, c0, e0, pk, pu;
        ULONGLONG wall = GetTickCount64();
        if (GetSystemTimes(&fi, &fk, &fu)) {
            ULONGLONG idle = u64(fi), kern = u64(fk), user = u64(fu);
            if (lastWall) { ULONGLONG tot = (kern - lastKernel) + (user - lastUser); if (tot) p.cpuAll = 100.0f * (float)(tot - (idle - lastIdle)) / tot; }
            lastIdle = idle; lastKernel = kern; lastUser = user;
        }
        if (GetProcessTimes(GetCurrentProcess(), &c0, &e0, &pk, &pu)) {
            ULONGLONG proc = u64(pk) + u64(pu);
            if (lastWall && wall > lastWall) p.cpuGame = std::min(100.0f, (float)(proc - lastProc) / 10000.0f / (float)(wall - lastWall) / cpus * 100.0f);
            lastProc = proc;
        }
        lastWall = wall;
        PROCESS_MEMORY_COUNTERS_EX pm{}; pm.cb = sizeof(pm);
        if (K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&pm, sizeof(pm))) p.ramGame = pm.PrivateUsage / 1048576.0f;
        MEMORYSTATUSEX ms{}; ms.dwLength = sizeof(ms);
        if (GlobalMemoryStatusEx(&ms)) { p.ramTotal = ms.ullTotalPhys / 1073741824.0f; p.ramUsed = (ms.ullTotalPhys - ms.ullAvailPhys) / 1073741824.0f; }
        if (q && gpuC && PdhCollectQueryData(q) == ERROR_SUCCESS) {
            DWORD bytes = 0, count = 0;
            if (PdhGetFormattedCounterArrayW(gpuC, PDH_FMT_DOUBLE, &bytes, &count, nullptr) == PDH_MORE_DATA && bytes) {
                std::vector<BYTE> buf(bytes);
                auto* items = (PDH_FMT_COUNTERVALUE_ITEM_W*)buf.data();
                if (PdhGetFormattedCounterArrayW(gpuC, PDH_FMT_DOUBLE, &bytes, &count, items) == ERROR_SUCCESS) {
                    double sum = 0; for (DWORD i = 0; i < count; i++) if (items[i].FmtValue.CStatus == PDH_CSTATUS_VALID_DATA) sum += items[i].FmtValue.doubleValue;
                    p.gpu = (float)std::min(100.0, sum);
                }
            }
        }
        if (ad) {
            DXGI_QUERY_VIDEO_MEMORY_INFO vi{};
            if (SUCCEEDED(ad->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &vi))) { p.vram = vi.CurrentUsage / 1073741824.0f; p.vramBudget = vi.Budget / 1073741824.0f; }
        }
        std::lock_guard<std::mutex> lk(g_perfLock); g_perf = p;
    }
    if (q) PdhCloseQuery(q);
    if (ad) ad->Release();
}

bool GPerf(const GW& b, bool preview) {
    if (!g_perfThread.joinable()) g_perfThread = std::thread(PerfLoop);
    g_perfWanted = true;
    PerfSys p; { std::lock_guard<std::mutex> lk(g_perfLock); p = g_perf; }
    int ping = g_pingMs; bool mxb = Srv().mxb;
    const float W = 0.17f, H = g_wdefs[W_PERF].h;
    GFrame(b, W, H, K_GOOD);
    float fps = g_pf.fps;
    ImU32 fc = fps >= 90 ? K_GOOD : fps >= 50 ? K_WARN : K_BAD;
    b.T("PC", 0.012f, 0.009f, 0.0110f, K_MUTED, true);
    char hb[32]; sprintf_s(hb, "%d FPS", (int)(fps + 0.5f));
    b.T(hb, W - 0.01f, 0.007f, 0.0135f, fc, true, 2);
    float y = 0.030f;
    if (g_wPerfGraph) {   // frame times, newest on the right; the line is 60 FPS
        ImVec2 pa = b.P(0.012f, y), qa = b.P(W - 0.01f, y + 0.050f);
        b.dl->AddRectFilled(pa, qa, IM_COL32(0, 0, 0, 70), 6 * G.S * b.s);
        float top = 33.3f;   // 30 FPS at the top
        float y60 = qa.y - 3 - (qa.y - pa.y - 6) * (16.7f / top);
        b.dl->AddLine(ImVec2(pa.x + 4, y60), ImVec2(qa.x - 4, y60), IM_COL32(255, 255, 255, 30), 1);
        if (g_pf.n > 1) {
            std::vector<ImVec2> pts;
            for (int i = 0; i < g_pf.n; i++) {
                float ms = g_pf.ms[(g_pf.at - g_pf.n + i + 240) % 240];
                pts.push_back(ImVec2(pa.x + 3 + (qa.x - pa.x - 6) * (i + 240 - g_pf.n) / 239.0f, qa.y - 3 - (qa.y - pa.y - 6) * std::min(1.0f, ms / top)));
            }
            b.dl->AddPolyline(pts.data(), (int)pts.size(), fc, 0, 1.5f * G.S * b.s);
        }
        y += 0.058f;
    }
    auto row = [&](const char* label, float f, ImU32 col, const std::string& val) {
        b.T(label, 0.012f, y, 0.0112f, K_MUTED, false, 0, 0.058f);
        float x0 = 0.072f, x1 = W - 0.052f, yb = y + 0.0055f, yb2 = y + 0.0115f;
        b.R(x0, yb, x1, yb2, IM_COL32(255, 255, 255, 20), 3 * G.S * b.s);
        if (f > 0.005f) b.R(x0, yb, x0 + (x1 - x0) * std::min(1.0f, f), yb2, col, 3 * G.S * b.s);
        b.T(val, W - 0.01f, y - 0.0005f, 0.0118f, K_TEXT, true, 2);
        y += 0.0205f;
    };
    auto load = [](float v) { return v < 0 ? std::string("-") : std::to_string((int)(v + 0.5f)) + "%"; };
    auto lc = [](float v) { return v > 90 ? K_BAD : v > 70 ? K_WARN : K_GOOD; };
    char v[48];
    for (int i = 0; i < PR_COUNT; i++) {
        if (!(g_wPerf & (1 << i))) continue;
        switch (i) {
        case PR_FPS: sprintf_s(v, "%d", (int)(fps + 0.5f)); row("FPS", fps / 144.0f, fc, v); break;
        case PR_FRAMETIME: sprintf_s(v, "%.1f ms", g_pf.avgMs); row("Frame", g_pf.avgMs / 33.3f, g_pf.avgMs > 20 ? K_WARN : K_GOOD, v); break;
        case PR_LOW1: sprintf_s(v, "%d", (int)(g_pf.low1 + 0.5f)); row("1% low", g_pf.low1 / 144.0f, g_pf.low1 >= 60 ? K_GOOD : g_pf.low1 >= 30 ? K_WARN : K_BAD, v); break;
        case PR_PING: row("Ping", ping >= 0 && mxb ? ping / 200.0f : 0, ping > 150 ? K_BAD : ping > 80 ? K_WARN : K_GOOD, ping >= 0 && mxb ? std::to_string(ping) + " ms" : "-"); break;
        case PR_CPUGAME: row("CPU game", p.cpuGame / 100, lc(p.cpuGame), load(p.cpuGame)); break;
        case PR_CPUALL: row("CPU all", p.cpuAll / 100, lc(p.cpuAll), load(p.cpuAll)); break;
        case PR_GPU: row("GPU", p.gpu / 100, lc(p.gpu), load(p.gpu)); break;
        case PR_VRAM: if (p.vram < 0) row("VRAM", 0, K_BLUE, "-"); else { sprintf_s(v, "%.1f GB", p.vram); row("VRAM", p.vramBudget > 0 ? p.vram / p.vramBudget : 0, K_BLUE, v); } break;
        case PR_RAMGAME: if (p.ramGame < 0) row("RAM game", 0, K_BLUE, "-"); else { sprintf_s(v, "%.1f GB", p.ramGame / 1024); row("RAM game", p.ramTotal > 0 ? p.ramGame / 1024 / p.ramTotal : 0, K_BLUE, v); } break;
        case PR_RAMALL: if (p.ramUsed < 0) row("RAM all", 0, K_BLUE, "-"); else { sprintf_s(v, "%.1f/%.0f GB", p.ramUsed, p.ramTotal); row("RAM all", p.ramUsed / p.ramTotal, p.ramUsed / p.ramTotal > 0.9f ? K_BAD : K_BLUE, v); } break;
        case PR_CLOCK: { SYSTEMTIME st; GetLocalTime(&st); sprintf_s(v, "%02d:%02d", st.wHour, st.wMinute); row("Time", 0, K_BLUE, v); break; }
        }
    }
    return true;
}
