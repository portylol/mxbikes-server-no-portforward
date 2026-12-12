// ---- notification sounds: short chimes made at start-up (no sound files), off with the "sounds" setting

enum SoundKind { SND_NOTE, SND_GOOD, SND_MSG, SND_ALERT, SND_COUNT };
std::vector<BYTE> g_snd[SND_COUNT];
std::atomic<DWORD> g_sndLast{0};
std::atomic<int> g_sndPending{-1};   // queued from anywhere (locks may be held), played by the worker
void QueueSound(int kind) { g_sndPending = kind; }

// a WAV in memory: each note is {frequency Hz, start s, length s}, soft attack and a ringing decay
std::vector<BYTE> MakeChime(std::initializer_list<std::array<float, 3>> notes, float vol) {
    const int rate = 22050;
    float total = 0; for (auto& n : notes) total = std::max(total, n[1] + n[2]);
    int count = (int)(total * rate) + rate / 20;
    std::vector<float> mix(count, 0.0f);
    for (auto& n : notes) {
        int a = (int)(n[1] * rate), len = (int)(n[2] * rate);
        for (int i = 0; i < len && a + i < count; i++) {
            float t = (float)i / rate;
            float env = std::min(1.0f, t / 0.006f) * expf(-t * 7.5f / n[2]);
            float s = sinf(6.2831853f * n[0] * t) * 0.8f + sinf(6.2831853f * n[0] * 2 * t) * 0.15f + sinf(6.2831853f * n[0] * 3 * t) * 0.05f;
            mix[a + i] += s * env;
        }
    }
    std::vector<BYTE> w(44 + count * 2);
    auto put32 = [&](int at, DWORD v) { memcpy(&w[at], &v, 4); };
    auto put16 = [&](int at, WORD v) { memcpy(&w[at], &v, 2); };
    memcpy(&w[0], "RIFF", 4); put32(4, (DWORD)(36 + count * 2)); memcpy(&w[8], "WAVEfmt ", 8);
    put32(16, 16); put16(20, 1); put16(22, 1); put32(24, rate); put32(28, rate * 2); put16(32, 2); put16(34, 16);
    memcpy(&w[36], "data", 4); put32(40, (DWORD)(count * 2));
    for (int i = 0; i < count; i++) {
        float v = std::max(-1.0f, std::min(1.0f, mix[i] * vol));
        short s = (short)(v * 32000); memcpy(&w[44 + i * 2], &s, 2);
    }
    return w;
}

void MakeSounds() {
    g_snd[SND_NOTE]  = MakeChime({{{880.0f, 0.0f, 0.22f}}}, 0.55f);                                        // a soft tick
    g_snd[SND_GOOD]  = MakeChime({{{784.0f, 0.0f, 0.18f}}, {{1046.5f, 0.09f, 0.30f}}}, 0.52f);             // up: something good
    g_snd[SND_MSG]   = MakeChime({{{1174.7f, 0.0f, 0.16f}}, {{1568.0f, 0.08f, 0.32f}}}, 0.52f);            // a message
    g_snd[SND_ALERT] = MakeChime({{{659.3f, 0.0f, 0.20f}}, {{523.3f, 0.14f, 0.24f}}, {{392.0f, 0.30f, 0.45f}}}, 0.6f);   // down: kicked, banned, warned
}

void PlayNotifSound(int kind) {
    if (kind < 0 || kind >= SND_COUNT || g_snd[kind].empty()) return;
    if (!Setting("sounds")) return;
    DWORD now = GetTickCount(), last = g_sndLast;
    if (last && now - last < 350) return;   // a burst of notices: one sound
    g_sndLast = now;
    PlaySoundW((LPCWSTR)g_snd[kind].data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}
