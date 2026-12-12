// MXB In-game Plugin for MX Bikes (mxbmanager.dlo)
//
// Everything happens in game, in the MXB menu (F8 by default, on a track):
//   Home      rider, bike, track, server, GUID (copy)
//   Settings  the player's settings. Each one comes from, in order: what the server forces, the player's saved
//             choice (player.ini), the hosting PC's defaults (plugin.ini, written by the MXB Server Manager),
//             then the built-in default. Forced ones are locked and say so.
//   Discord   the link code for /link in a server's Discord (copy)
//   Server    what the server forces and its message
//   Admin     log in with the server's in-game admin password, then warn / kick / ban players with preset reasons
// Plus, on servers running the MXB Server Manager:
//   * kick and ban notices: a full-screen notice (who, why, until when) before the player is removed; warnings
//     show as a banner. The server can lock the controls while it shows.
//   * a pop-up listing the settings the server forces, when joining
//   * joining from the server list goes through the server's playit address (it tells the plugin the address);
//     a setting turns it off
//
// Talking to the server: small UDP packets to the address the game is connected to. The manager's relay answers
// them and never passes them to the game server. See PluginTalk.cs in the manager for the protocol.
//
// Files (all in Documents\PiBoSo\MX Bikes\mxbmanager):
//   player.ini   the player's own settings, written by the menu
//   plugin.ini   written by the MXB Server Manager on a hosting PC: defaults and its own server's route; read only
//   routes.ini   playit addresses that servers have told this plugin about (server-list address = playit address)
//   session.ini  rider, GUID, server, track of the last event
//   plugin.log   what the plugin did, for troubleshooting
//
// The game API is PiBoSo's plugin interface for MX Bikes (interface 9, mod data 8).

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>
#include <shlobj.h>
#include <shellapi.h>
#include <psapi.h>
#include <mmsystem.h>
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "dxguid.lib")
#include <array>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <functional>
#include <ctime>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <cfloat>
#include <GL/gl.h>
#include "imgui.h"
#include "imgui_internal.h"
#include "backends/imgui_impl_opengl2.h"

#ifndef PLUGIN_VERSION
#define PLUGIN_VERSION "1.4.0"
#endif

namespace {

// ---------------------------------------------------------------- game structs we read
#pragma pack(push, 8)
struct SPluginsBikeEvent_t {
    char m_szRiderName[100];
    char m_szBikeID[100];
    char m_szBikeName[100];
    int m_iNumberOfGears;
    int m_iMaxRPM;
    int m_iLimiter;
    int m_iShiftRPM;
    float m_fEngineOptTemperature;
    float m_afEngineTemperatureAlarm[2];
    float m_fMaxFuel;
    float m_afSuspMaxTravel[2];
    float m_fSteerLock;
    char m_szCategory[100];
    char m_szTrackID[100];
    char m_szTrackName[100];
    float m_fTrackLength;
    int m_iType;
    char m_szServerName[64];
    int m_iServerType;
    char m_szGUID[100];
};
struct SPluginQuad_t { float m_aafPos[4][2]; int m_iSprite; unsigned long m_ulColor; };   // corners: TL, BL, BR, TR; ABGR
struct SPluginString_t { char m_szString[100]; float m_afPos[2]; int m_iFont; float m_fSize; int m_iJustify; unsigned long m_ulColor; };
struct SPluginsBikeData_t {
    int m_iRPM; float m_fEngineTemperature, m_fWaterTemperature; int m_iGear; float m_fFuel, m_fSpeedometer;   // speed in m/s
    float m_fPosX, m_fPosY, m_fPosZ, m_fVelocityX, m_fVelocityY, m_fVelocityZ, m_fAccelerationX, m_fAccelerationY, m_fAccelerationZ;
    float m_aafRot[3][3]; float m_fYaw, m_fPitch, m_fRoll, m_fYawVelocity, m_fPitchVelocity, m_fRollVelocity;
    float m_afSuspLength[2], m_afSuspVelocity[2]; int m_iCrashed;
    float m_fSteer, m_fThrottle, m_fFrontBrake, m_fRearBrake, m_fClutch; float m_afWheelSpeed[2]; int m_aiWheelMaterial[2]; float m_afBrakePressure[2]; float m_fSteerTorque;
};
struct SPluginsBikeLap_t { int m_iLapNum, m_iInvalid, m_iLapTime, m_iBest; };
struct SPluginsBikeSplit_t { int m_iSplit, m_iSplitTime, m_iBestDiff; };
struct SPluginsRaceAddEntry_t { int m_iRaceNum; char m_szName[100], m_szBikeName[100], m_szBikeShortName[100], m_szCategory[100]; int m_iUnactive, m_iNumberOfGears, m_iMaxRPM; };
struct SPluginsRaceSession_t { int m_iSession, m_iSessionState, m_iSessionLength, m_iSessionNumLaps, m_iConditions; float m_fAirTemperature; };
struct SPluginsRaceSessionState_t { int m_iSession, m_iSessionState, m_iSessionLength; };
struct SPluginsRaceClassification_t { int m_iSession, m_iSessionState, m_iSessionTime, m_iNumEntries; };
struct SPluginsRaceClassificationEntry_t { int m_iRaceNum, m_iState, m_iBestLap, m_iBestLapNum, m_iNumLaps, m_iGap, m_iGapLaps, m_iPenalty, m_iPit; };
struct SPluginsRaceTrackPosition_t { int m_iRaceNum; float m_fPosX, m_fPosY, m_fPosZ, m_fYaw, m_fTrackPos; int m_iCrashed; };
struct SPluginsTrackSegment_t { int m_iType; float m_fLength, m_fRadius, m_fAngle, m_afStart[2], m_fHeight; };
#pragma pack(pop)

typedef std::vector<std::pair<std::string, std::string>> Fields;

// ---------------------------------------------------------------- basics
HMODULE g_module = nullptr;
std::wstring g_dataDir;       // Documents\PiBoSo\MX Bikes\mxbmanager
std::wstring g_pluginDir;     // ...\MX Bikes\plugins
std::atomic<bool> g_running{false};
std::mutex g_logLock;

std::wstring Widen(const char* s) {
    if (!s || !*s) return L"";
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, nullptr, 0);
    UINT cp = CP_UTF8;
    if (n <= 0) { cp = CP_ACP; n = MultiByteToWideChar(cp, 0, s, -1, nullptr, 0); }
    if (n <= 0) return L"";
    std::wstring w(n - 1, L'\0');
    MultiByteToWideChar(cp, 0, s, -1, &w[0], n);
    return w;
}
std::wstring Widen(const std::string& s) { return Widen(s.c_str()); }

std::string Narrow(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string s(n - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, &s[0], n, nullptr, nullptr);
    return s;
}

void Log(const char* fmt, ...) {
    if (g_dataDir.empty()) return;
    std::lock_guard<std::mutex> lk(g_logLock);
    FILE* f = nullptr;
    if (_wfopen_s(&f, (g_dataDir + L"\\plugin.log").c_str(), L"a") != 0 || !f) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(f, "%04d-%02d-%02d %02d:%02d:%02d  ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    va_list a; va_start(a, fmt); vfprintf(f, fmt, a); va_end(a);
    fputc('\n', f);
    fclose(f);
}

std::wstring IniGet(const std::wstring& file, const wchar_t* sec, const wchar_t* key, const wchar_t* def) {
    wchar_t buf[512];
    GetPrivateProfileStringW(sec, key, def, buf, 512, file.c_str());
    return buf;
}
std::wstring PlayerIni() { return g_dataDir + L"\\player.ini"; }
std::wstring HostIni() { return g_dataDir + L"\\plugin.ini"; }
std::wstring RoutesIni() { return g_dataDir + L"\\routes.ini"; }

std::wstring FindDataDir(const char* savePath) {
    std::wstring base = Widen(savePath);
    if (base.empty() || GetFileAttributesW(base.c_str()) == INVALID_FILE_ATTRIBUTES) {
        PWSTR docs = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &docs))) { base = std::wstring(docs) + L"\\PiBoSo\\MX Bikes"; CoTaskMemFree(docs); }
    }
    while (!base.empty() && (base.back() == L'\\' || base.back() == L'/')) base.pop_back();
    return base + L"\\mxbmanager";
}

int ParseKey(const std::wstring& k) {
    if (k.size() >= 2 && (k[0] == L'F' || k[0] == L'f')) {
        int n = _wtoi(k.c_str() + 1);
        if (n >= 1 && n <= 12) return VK_F1 + n - 1;
    }
    return 0;
}
std::string KeyName(int vk) { return "F" + std::to_string(vk - VK_F1 + 1); }

bool GameInFront() {
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    DWORD pid = 0; GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId();
}

std::string Trim(std::string s) {
    while (!s.empty() && (unsigned char)s.back() <= ' ') s.pop_back();
    size_t i = 0; while (i < s.size() && (unsigned char)s[i] <= ' ') i++;
    return s.substr(i);
}

std::string Upper(std::string s) { for (auto& c : s) c = (char)toupper((unsigned char)c); return s; }

// cut to n bytes without splitting a UTF-8 character
std::string Cut(const std::string& s, size_t n) {
    if (s.size() <= n) return s;
    size_t k = n > 3 ? n - 3 : n;
    while (k > 0 && ((unsigned char)s[k] & 0xC0) == 0x80) k--;
    return s.substr(0, k) + "...";
}

std::vector<std::string> Wrap(const std::string& s, size_t width, size_t maxLines) {
    std::vector<std::string> out;
    std::string rest = Trim(s);
    while (!rest.empty() && out.size() < maxLines) {
        if (rest.size() <= width) { out.push_back(rest); rest.clear(); break; }
        size_t cut = rest.rfind(' ', width);
        if (cut == std::string::npos || cut < width / 2) cut = width;
        out.push_back(Trim(rest.substr(0, cut)));
        rest = Trim(rest.substr(cut));
    }
    if (!rest.empty() && !out.empty()) out.back() = Cut(out.back() + " " + rest, width);
    return out;
}

Fields ParseFields(const char* p, size_t n) {
    Fields f;
    std::string s(p, n);
    size_t pos = 0;
    while (pos < s.size()) {
        size_t nl = s.find('\n', pos); if (nl == std::string::npos) nl = s.size();
        std::string line = s.substr(pos, nl - pos); pos = nl + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t eq = line.find('='); if (eq == std::string::npos || eq == 0) continue;
        f.push_back({line.substr(0, eq), line.substr(eq + 1)});
    }
    return f;
}
std::string Get(const Fields& f, const char* k) { for (auto& kv : f) if (kv.first == k) return kv.second; return ""; }

std::string Clean(const std::string& s) { std::string o; for (char c : s) o += (c == '\n' || c == '\r') ? ' ' : c; return o; }

// ---------------------------------------------------------------- crypto (admin login): PBKDF2-SHA256 + HMAC-SHA256
std::vector<unsigned char> Base64(const std::string& in) {
    static const std::string A = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::vector<unsigned char> out; int acc = 0, bits = 0;
    for (char c : in) {
        size_t v = A.find(c); if (v == std::string::npos) continue;
        acc = (acc << 6) | (int)v; bits += 6;
        if (bits >= 8) { bits -= 8; out.push_back((unsigned char)((acc >> bits) & 0xFF)); }
    }
    return out;
}

std::string Hex(const unsigned char* b, size_t n) {
    static const char* H = "0123456789abcdef";
    std::string s; for (size_t i = 0; i < n; i++) { s += H[b[i] >> 4]; s += H[b[i] & 15]; }
    return s;
}

// proof = HMAC-SHA256(key = PBKDF2-SHA256(password, salt, iter, 32 bytes), message = nonce)
bool LoginProof(const std::string& pw, const std::string& saltB64, int iter, const std::string& nonce, std::string& out) {
    BCRYPT_ALG_HANDLE h = nullptr;
    if (BCryptOpenAlgorithmProvider(&h, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG) != 0) return false;
    std::vector<unsigned char> salt = Base64(saltB64);
    unsigned char key[32]{}, mac[32]{};
    bool ok = BCryptDeriveKeyPBKDF2(h, (PUCHAR)pw.data(), (ULONG)pw.size(), salt.data(), (ULONG)salt.size(), (ULONGLONG)iter, key, 32, 0) == 0;
    if (ok) {
        BCRYPT_HASH_HANDLE hh = nullptr;
        ok = BCryptCreateHash(h, &hh, nullptr, 0, key, 32, 0) == 0
          && BCryptHashData(hh, (PUCHAR)nonce.data(), (ULONG)nonce.size(), 0) == 0
          && BCryptFinishHash(hh, mac, 32, 0) == 0;
        if (hh) BCryptDestroyHash(hh);
    }
    BCryptCloseAlgorithmProvider(h, 0);
    SecureZeroMemory(key, sizeof(key));
    if (ok) out = Hex(mac, 32);
    return ok;
}

// The link code for /link code: in a server's Discord: the GUID in base32 (Crockford) with a 2-letter check.
// Same as the MXB Server Manager's Links.FromCode expects.
std::string LinkCode(std::string guid) {
    guid = Upper(Trim(guid));
    if (guid.size() < 8 || guid.size() > 40) return "";
    for (char c : guid) if (!isxdigit((unsigned char)c)) return "";
    static const char* B32 = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
    std::string body; int acc = 0, bits = 0;
    for (unsigned char x : guid) {
        acc = (acc << 8) | x; bits += 8;
        while (bits >= 5) { body += B32[(acc >> (bits - 5)) & 31]; bits -= 5; }
        acc &= (1 << bits) - 1;
    }
    if (bits > 0) body += B32[(acc << (5 - bits)) & 31];
    int c = 0; for (unsigned char x : guid) c = (c * 31 + x) % 1021;
    body += B32[c >> 5]; body += B32[c & 31];
    std::string o = "MXB";
    for (size_t i = 0; i < body.size(); i += 4) o += "-" + body.substr(i, 4);
    return o;
}

// ---------------------------------------------------------------- settings with fallbacks
// forced by the server  >  the player's choice (player.ini)  >  this PC's defaults (plugin.ini)  >  built in
struct SettingDef { const char* key; const wchar_t* sec; const wchar_t* ini; const wchar_t* hostSec; const wchar_t* hostKey; bool def; const char* label; const char* help; };
const SettingDef g_defs[] = {
    {"notices", L"notices", L"show", L"notices", L"enabled", true, "Kick and ban notices",
        "A full-screen notice says who removed you, why and until when."},
    {"playit_from_list", L"joining", L"playit_from_list", L"routing", L"enabled", true, "Join through playit from the server list",
        "Servers with the MXB Server Manager connect through their playit address."},
    {"join_hint", L"hints", L"join_hint", nullptr, nullptr, true, "Menu hint when joining",
        "A short \"Press F8 for the MXB menu\" when you get on a track."},
    {"pm", L"pm", L"allow", nullptr, nullptr, true, "Private messages",
        "Riders with the MXB plugin on the same server can message you. Turn it off to stop getting them."},
    {"sounds", L"sounds", L"on", nullptr, nullptr, true, "Notification sounds",
        "A short chime for notifications, messages, reports, and kick, ban and warning notices."},
};
const int NDEFS = sizeof(g_defs) / sizeof(*g_defs);
enum Source { SRC_BUILTIN, SRC_HOST, SRC_PLAYER, SRC_SERVER };

struct Prefs { int player[NDEFS]; int host[NDEFS]; int menuVkPlayer = 0, menuVkHost = 0; };
std::mutex g_prefsLock;
Prefs g_prefs;
std::atomic<int> g_menuVk{VK_F8};
std::atomic<bool> g_shareAll{false};   // player.ini [privacy] share_all: let other riders' menus show my all-server stats (off unless I turn it on)
// the controller combo that opens the menu (player.ini [menu] pad_combo "x:<hex>" XInput / "d:<hex>" DirectInput buttons),
// and how DirectInput pads' buttons are laid out for moving around the menu ([menu] pad_layout xbox / playstation)
std::atomic<int> g_comboKind{0};       // 0 none, 1 XInput, 2 DirectInput
std::atomic<DWORD> g_comboMask{0};
std::atomic<int> g_padLayout{0};
std::atomic<bool> g_comboRecording{false};

int IniBool(const std::wstring& file, const wchar_t* sec, const wchar_t* key) {
    if (!sec) return -1;
    std::wstring v = IniGet(file, sec, key, L"");
    if (v.empty()) return -1;
    return v == L"0" || _wcsicmp(v.c_str(), L"off") == 0 || _wcsicmp(v.c_str(), L"false") == 0 ? 0 : 1;
}

void LoadPrefs() {
    Prefs p;
    for (int i = 0; i < NDEFS; i++) {
        p.player[i] = IniBool(PlayerIni(), g_defs[i].sec, g_defs[i].ini);
        p.host[i] = IniBool(HostIni(), g_defs[i].hostSec, g_defs[i].hostKey);
    }
    p.menuVkPlayer = ParseKey(IniGet(PlayerIni(), L"menu", L"key", L""));
    p.menuVkHost = ParseKey(IniGet(HostIni(), L"menu", L"key", L""));
    g_menuVk = p.menuVkPlayer ? p.menuVkPlayer : p.menuVkHost ? p.menuVkHost : VK_F8;
    {   std::wstring c = IniGet(PlayerIni(), L"menu", L"pad_combo", L"");
        int kind = c.size() > 2 && c[1] == L':' ? (c[0] == L'x' ? 1 : c[0] == L'd' ? 2 : 0) : 0;
        DWORD m = kind ? (DWORD)wcstoul(c.c_str() + 2, nullptr, 16) : 0;
        g_comboMask = m; g_comboKind = m ? kind : 0;
        g_shareAll = IniBool(PlayerIni(), L"privacy", L"share_all") == 1;
        g_padLayout = _wcsicmp(IniGet(PlayerIni(), L"menu", L"pad_layout", L"xbox").c_str(), L"playstation") == 0 ? 1 : 0; }
    std::lock_guard<std::mutex> lk(g_prefsLock);
    g_prefs = p;
}

int DefIndex(const char* key) { for (int i = 0; i < NDEFS; i++) if (strcmp(g_defs[i].key, key) == 0) return i; return -1; }

// ---------------------------------------------------------------- the server we're on
struct ServerInfo {
    bool asked = false, mxb = false, gaveUp = false;
    std::string where, server, manager, message;
    Fields forced;                  // setting key -> "on"/"off"
    bool notices = true, block = true, admin = false, menuAll = true;
    std::vector<std::string> reasons;
    std::string staffLogin;         // 1.4.0: password, discord or both
    int pm = -1;                    // private messages: 1 on, 0 off, -1 the manager doesn't do them
};
std::mutex g_srvLock;
ServerInfo g_srv;

struct Session { std::string rider, guid, server, track, bike; bool online = false; };
std::mutex g_sessionLock;
Session g_session;
std::atomic<int> g_eventGen{0};
std::atomic<bool> g_inEvent{false};
std::atomic<bool> g_menuOpen{false};
bool g_wClock = true, g_wMph = false;   // widget options
int g_wAlpha = 1;                        // widget background: 0 light, 1 normal, 2 solid
std::atomic<bool> g_wEdit{false}, g_wEditDone{false};   // moving/resizing widgets; the menu key asks to finish
std::atomic<DWORD> g_popupUntil{0};
std::atomic<DWORD> g_hintFrom{0};

// the value a setting has right now, and where it comes from
bool Setting(const char* key, Source* src = nullptr) {
    int i = DefIndex(key);
    {
        std::lock_guard<std::mutex> lk(g_srvLock);
        for (auto& kv : g_srv.forced) if (kv.first == key) { if (src) *src = SRC_SERVER; return kv.second == "on"; }
    }
    if (i < 0) { if (src) *src = SRC_BUILTIN; return false; }
    std::lock_guard<std::mutex> lk(g_prefsLock);
    if (g_prefs.player[i] >= 0) { if (src) *src = SRC_PLAYER; return g_prefs.player[i] == 1; }
    if (g_prefs.host[i] >= 0) { if (src) *src = SRC_HOST; return g_prefs.host[i] == 1; }
    if (src) *src = SRC_BUILTIN;
    return g_defs[i].def;
}

// the player's own value (ignores the server): used for routing, which happens before joining
bool OwnSetting(const char* key) {
    int i = DefIndex(key); if (i < 0) return false;
    std::lock_guard<std::mutex> lk(g_prefsLock);
    if (g_prefs.player[i] >= 0) return g_prefs.player[i] == 1;
    if (g_prefs.host[i] >= 0) return g_prefs.host[i] == 1;
    return g_defs[i].def;
}

void SaveSetting(const char* key, int value /* -1 = forget */) {
    int i = DefIndex(key); if (i < 0) return;
    WritePrivateProfileStringW(g_defs[i].sec, g_defs[i].ini, value < 0 ? nullptr : value ? L"1" : L"0", PlayerIni().c_str());
    LoadPrefs();
    Log("setting %s = %s", key, value < 0 ? "default" : value ? "on" : "off");
}

void SaveMenuKey(int vk) {
    WritePrivateProfileStringW(L"menu", L"key", vk ? Widen(KeyName(vk)).c_str() : nullptr, PlayerIni().c_str());
    LoadPrefs();
    Log("menu key = %s", KeyName(g_menuVk).c_str());
}

void WriteSession(const SPluginsBikeEvent_t* e) {
    std::wstring f = g_dataDir + L"\\session.ini";
    char nameBuf[101]{}, guid[101]{}, server[65]{}, track[101]{}, bike[101]{};
    memcpy(nameBuf, e->m_szRiderName, 100); memcpy(guid, e->m_szGUID, 100); memcpy(server, e->m_szServerName, 64);
    memcpy(track, e->m_szTrackName, 100); memcpy(bike, e->m_szBikeName, 100);
    {
        std::lock_guard<std::mutex> lk(g_sessionLock);
        g_session.rider = nameBuf; g_session.guid = guid; g_session.server = server; g_session.track = track; g_session.bike = bike;
        g_session.online = server[0] != 0;
    }
    WritePrivateProfileStringW(L"forced", nullptr, nullptr, f.c_str());   // left over from 0.4
    auto put = [&](const wchar_t* k, const char* v) { WritePrivateProfileStringW(L"session", k, Widen(v).c_str(), f.c_str()); };
    put(L"rider", nameBuf); put(L"guid", guid); put(L"server", server); put(L"track", track); put(L"bike", bike);
    SYSTEMTIME t; GetLocalTime(&t);
    wchar_t when[32]; swprintf_s(when, L"%04d-%02d-%02d %02d:%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
    WritePrivateProfileStringW(L"session", L"when", when, f.c_str());
    Log("event: rider \"%s\" on \"%s\" (%s)", nameBuf, server[0] ? server : "offline", track);
}

// ---------------------------------------------------------------- addresses
// v4-mapped IPv6 (::ffff:a.b.c.d) is turned into plain IPv4: MX Bikes uses those, and a plain IPv6 socket
// (IPV6_V6ONLY is on by default on Windows) can't send to them.
bool ToV4(const sockaddr* a, int len, sockaddr_in& out) {
    if (!a) return false;
    if (a->sa_family == AF_INET && len >= (int)sizeof(sockaddr_in)) { out = *(const sockaddr_in*)a; return true; }
    if (a->sa_family == AF_INET6 && len >= (int)sizeof(sockaddr_in6)) {
        auto v = (const sockaddr_in6*)a;
        if (!IN6_IS_ADDR_V4MAPPED(&v->sin6_addr)) return false;
        memset(&out, 0, sizeof(out));
        out.sin_family = AF_INET; out.sin_port = v->sin6_port;
        memcpy(&out.sin_addr, &v->sin6_addr.u.Byte[12], 4);
        return true;
    }
    return false;
}

std::string AddrText(const sockaddr* a) {
    char ip[64] = "?"; int port = 0;
    sockaddr_in v4;
    if (ToV4(a, sizeof(sockaddr_storage), v4)) { inet_ntop(AF_INET, &v4.sin_addr, ip, sizeof(ip)); port = ntohs(v4.sin_port); }
    else if (a && a->sa_family == AF_INET6) { auto v = (const sockaddr_in6*)a; inet_ntop(AF_INET6, &v->sin6_addr, ip, sizeof(ip)); port = ntohs(v->sin6_port); return "[" + std::string(ip) + "]:" + std::to_string(port); }
    return std::string(ip) + ":" + std::to_string(port);
}

bool ParseV4(const std::string& s, sockaddr_in& out) {
    size_t c = s.rfind(':'); if (c == std::string::npos) return false;
    memset(&out, 0, sizeof(out)); out.sin_family = AF_INET;
    int port = atoi(s.substr(c + 1).c_str()); if (port <= 0 || port > 65535) return false;
    out.sin_port = htons((u_short)port);
    return inet_pton(AF_INET, Trim(s.substr(0, c)).c_str(), &out.sin_addr) == 1;
}

bool SameV4(const sockaddr_in& a, const sockaddr_in& b) { return a.sin_port == b.sin_port && a.sin_addr.s_addr == b.sin_addr.s_addr; }

// ---------------------------------------------------------------- routing: server list -> playit
// A route: the address the server list shows for a server  ->  its playit address (resolved here).
// The game's sendto to the listed address is sent to playit instead, and recvfrom from playit is shown to the
// game as coming from the listed address, so the game never knows.
struct Route { std::string from, to, force; sockaddr_in fromA{}, toA{}; bool resolved = false; bool usedLogged = false; };
SRWLOCK g_routeLock = SRWLOCK_INIT;
std::vector<Route> g_routes;
std::atomic<bool> g_routingOn{true};

void LoadRoutes() {
    std::vector<Route> rs;
    auto add = [&](std::string from, std::string to, std::string force) {
        from = Trim(from); to = Trim(to);
        if (from.empty() || to.empty()) return;
        for (auto& r : rs) if (r.from == from) { r.to = to; r.force = force; return; }
        Route r; r.from = from; r.to = to; r.force = force;
        if (!ParseV4(from, r.fromA)) return;
        rs.push_back(r);
    };
    // routes servers told us about: [routes] <listed> = <playit>|<force>
    std::vector<wchar_t> buf(32768);
    DWORD n = GetPrivateProfileSectionW(L"routes", buf.data(), (DWORD)buf.size(), RoutesIni().c_str());
    for (const wchar_t* p = buf.data(); n && *p; p += wcslen(p) + 1) {
        std::string line = Narrow(p);
        size_t eq = line.find('='); if (eq == std::string::npos) continue;
        std::string v = line.substr(eq + 1), force;
        size_t bar = v.find('|'); if (bar != std::string::npos) { force = Trim(v.substr(bar + 1)); v = v.substr(0, bar); }
        add(line.substr(0, eq), v, force);
    }
    // the hosting PC's own server (plugin.ini, written by the manager): route1 = <listed> > <playit>
    for (int i = 1; i <= 4; i++) {
        std::string v = Narrow(IniGet(HostIni(), L"routing", (L"route" + std::to_wstring(i)).c_str(), L""));
        size_t gt = v.find('>'); if (gt == std::string::npos) continue;
        add(v.substr(0, gt), v.substr(gt + 1), "");
    }
    // keep what was already resolved
    AcquireSRWLockShared(&g_routeLock);
    for (auto& r : rs) for (auto& o : g_routes) if (o.from == r.from && o.to == r.to) { r.toA = o.toA; r.resolved = o.resolved; r.usedLogged = o.usedLogged; }
    ReleaseSRWLockShared(&g_routeLock);
    AcquireSRWLockExclusive(&g_routeLock);
    g_routes.swap(rs);
    ReleaseSRWLockExclusive(&g_routeLock);
}

void ResolveRoutes() {
    std::vector<std::string> tos;
    AcquireSRWLockShared(&g_routeLock);
    for (auto& r : g_routes) tos.push_back(r.to);
    ReleaseSRWLockShared(&g_routeLock);
    for (auto& to : tos) {
        size_t c = to.rfind(':'); if (c == std::string::npos) continue;
        std::string host = Trim(to.substr(0, c)), port = Trim(to.substr(c + 1));
        addrinfo hints{}, *res = nullptr; hints.ai_family = AF_INET; hints.ai_socktype = SOCK_DGRAM;
        if (getaddrinfo(host.c_str(), port.c_str(), &hints, &res) != 0 || !res) continue;
        sockaddr_in a = *(sockaddr_in*)res->ai_addr;
        freeaddrinfo(res);
        AcquireSRWLockExclusive(&g_routeLock);
        for (auto& r : g_routes) if (r.to == to) {
            if (!r.resolved || !SameV4(r.toA, a)) Log("route: %s -> %s (%s)", r.from.c_str(), r.to.c_str(), AddrText((sockaddr*)&a).c_str());
            r.toA = a; r.resolved = true;
        }
        ReleaseSRWLockExclusive(&g_routeLock);
    }
}

void SaveRoute(const std::string& from, const std::string& to, const std::string& force) {
    std::string cur = Narrow(IniGet(RoutesIni(), L"routes", Widen(from).c_str(), L""));
    std::string val = to + "|" + force;
    if (cur == val) return;
    WritePrivateProfileStringW(L"routes", Widen(from).c_str(), Widen(val).c_str(), RoutesIni().c_str());
    Log("route saved: %s -> %s%s", from.c_str(), to.c_str(), force.empty() ? "" : (" (server forces " + force + ")").c_str());
    LoadRoutes();
    ResolveRoutes();
}

bool RouteActive(const Route& r) {
    if (!r.resolved) return false;
    if (r.force == "on") return true;
    if (r.force == "off") return false;
    return g_routingOn;
}

// game -> listed address: send to playit. Writes the new address into out (same family as the original).
bool RouteOut(const sockaddr* to, int tolen, sockaddr_storage& out, int& outLen) {
    sockaddr_in v4;
    if (!ToV4(to, tolen, v4)) return false;
    bool hit = false; sockaddr_in dest{};
    AcquireSRWLockShared(&g_routeLock);
    Route* used = nullptr;
    for (auto& r : g_routes) if (SameV4(r.fromA, v4) && RouteActive(r)) { dest = r.toA; hit = true; used = &r; break; }
    bool first = hit && !used->usedLogged;
    std::string from = hit ? used->from : "", tos = hit ? used->to : "";
    ReleaseSRWLockShared(&g_routeLock);
    if (!hit) return false;
    if (first) {
        AcquireSRWLockExclusive(&g_routeLock);
        for (auto& r : g_routes) if (r.from == from) r.usedLogged = true;
        ReleaseSRWLockExclusive(&g_routeLock);
        Log("joining %s through playit (%s)", from.c_str(), tos.c_str());
    }
    memset(&out, 0, sizeof(out));
    if (to->sa_family == AF_INET6) {
        auto o = (sockaddr_in6*)&out;
        o->sin6_family = AF_INET6; o->sin6_port = dest.sin_port;
        o->sin6_addr.u.Byte[10] = 0xFF; o->sin6_addr.u.Byte[11] = 0xFF;
        memcpy(&o->sin6_addr.u.Byte[12], &dest.sin_addr, 4);
        outLen = sizeof(sockaddr_in6);
    } else { *(sockaddr_in*)&out = dest; outLen = sizeof(sockaddr_in); }
    return true;
}

// playit -> game: show it as coming from the listed address
void RouteIn(sockaddr* from, int* fromlen) {
    if (!from || !fromlen) return;
    sockaddr_in v4;
    if (!ToV4(from, *fromlen, v4)) return;
    sockaddr_in listed{}; bool hit = false;
    AcquireSRWLockShared(&g_routeLock);
    for (auto& r : g_routes) if (r.resolved && SameV4(r.toA, v4) && RouteActive(r)) { listed = r.fromA; hit = true; break; }
    ReleaseSRWLockShared(&g_routeLock);
    if (!hit) return;
    if (from->sa_family == AF_INET6) { auto o = (sockaddr_in6*)from; o->sin6_port = listed.sin_port; memcpy(&o->sin6_addr.u.Byte[12], &listed.sin_addr, 4); }
    else { auto o = (sockaddr_in*)from; o->sin_port = listed.sin_port; o->sin_addr = listed.sin_addr; }
}

// ---------------------------------------------------------------- watching the game's connection
// MX Bikes imports ws2_32 sendto (ordinal 20) and recvfrom (ordinal 17). The plugin patches those two entries in
// mxbikes.exe's import table: to see which address the game talks to, and for the playit routes above.
typedef int (WSAAPI* SendtoFn)(SOCKET, const char*, int, int, const sockaddr*, int);
typedef int (WSAAPI* RecvfromFn)(SOCKET, char*, int, int, sockaddr*, int*);
SendtoFn g_realSendto = nullptr;
RecvfromFn g_realRecvfrom = nullptr;
void** g_sendtoSlot = nullptr;
void** g_recvfromSlot = nullptr;

struct Dest { sockaddr_storage addr; int len; unsigned count; DWORD last; };
std::mutex g_destLock;
Dest g_dests[8];
int g_destN = 0;

void NoteDest(const sockaddr* to, int tolen) {
    if (!to || tolen <= 0 || tolen > (int)sizeof(sockaddr_storage) || (to->sa_family != AF_INET && to->sa_family != AF_INET6)) return;
    std::lock_guard<std::mutex> lk(g_destLock);
    int i = 0;
    while (i < g_destN && !(g_dests[i].len == tolen && memcmp(&g_dests[i].addr, to, (size_t)tolen) == 0)) i++;
    if (i == g_destN) {
        if (g_destN < 8) g_destN++;
        else { i = 0; for (int k = 1; k < 8; k++) if (g_dests[k].last < g_dests[i].last) i = k; }
        memset(&g_dests[i], 0, sizeof(Dest));
        memcpy(&g_dests[i].addr, to, (size_t)tolen);
        g_dests[i].len = tolen;
    }
    g_dests[i].count++;
    g_dests[i].last = GetTickCount();
}

int WSAAPI HookSendto(SOCKET sock, const char* buf, int len, int flags, const sockaddr* to, int tolen) {
    sockaddr_storage alt; int altLen = 0;
    if (to && RouteOut(to, tolen, alt, altLen)) { NoteDest((sockaddr*)&alt, altLen); return g_realSendto(sock, buf, len, flags, (sockaddr*)&alt, altLen); }
    NoteDest(to, tolen);
    return g_realSendto(sock, buf, len, flags, to, tolen);
}

int WSAAPI HookRecvfrom(SOCKET sock, char* buf, int len, int flags, sockaddr* from, int* fromlen) {
    int n = g_realRecvfrom(sock, buf, len, flags, from, fromlen);
    if (n >= 0) RouteIn(from, fromlen);
    return n;
}

void** ImportSlot(WORD ordinal, const char* name) {
    BYTE* base = (BYTE*)GetModuleHandleW(nullptr);
    auto dos = (IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
    auto nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return nullptr;
    for (auto imp = (IMAGE_IMPORT_DESCRIPTOR*)(base + dir.VirtualAddress); imp->Name; imp++) {
        if (_stricmp((const char*)(base + imp->Name), "ws2_32.dll") != 0) continue;
        auto names = (IMAGE_THUNK_DATA*)(base + (imp->OriginalFirstThunk ? imp->OriginalFirstThunk : imp->FirstThunk));
        auto slots = (IMAGE_THUNK_DATA*)(base + imp->FirstThunk);
        for (; names->u1.AddressOfData; names++, slots++) {
            bool match = IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal) ? IMAGE_ORDINAL(names->u1.Ordinal) == ordinal
                : strcmp((const char*)((IMAGE_IMPORT_BY_NAME*)(base + names->u1.AddressOfData))->Name, name) == 0;
            if (match) return (void**)&slots->u1.Function;
        }
    }
    return nullptr;
}

bool Patch(void** slot, void* fn, void** orig) {
    if (!slot) return false;
    DWORD old;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) return false;
    if (orig) *orig = *slot;
    *slot = fn;
    VirtualProtect(slot, sizeof(void*), old, &old);
    return true;
}

bool HookGame() {
    void** s = ImportSlot(20, "sendto");
    void** r = ImportSlot(17, "recvfrom");
    if (s && Patch(s, (void*)&HookSendto, (void**)&g_realSendto)) g_sendtoSlot = s;
    if (r && Patch(r, (void*)&HookRecvfrom, (void**)&g_realRecvfrom)) g_recvfromSlot = r;
    Log("game connection: sendto %s, recvfrom %s", g_sendtoSlot ? "watched" : "NOT found", g_recvfromSlot ? "watched" : "NOT found");
    return g_sendtoSlot != nullptr;
}

void UnhookGame() {
    if (g_sendtoSlot && g_realSendto) Patch(g_sendtoSlot, (void*)g_realSendto, nullptr);
    if (g_recvfromSlot && g_realRecvfrom) Patch(g_recvfromSlot, (void*)g_realRecvfrom, nullptr);
    g_sendtoSlot = g_recvfromSlot = nullptr;
}

#include "gl_hook.inc"

// The address the game is busiest with right now: watched for a moment, so a server-list ping doesn't count.
bool GameServerAddress(Dest& out) {
    Dest a[8], b[8]; int an, bn;
    { std::lock_guard<std::mutex> lk(g_destLock); an = g_destN; memcpy(a, g_dests, sizeof(a)); }
    Sleep(1500);
    { std::lock_guard<std::mutex> lk(g_destLock); bn = g_destN; memcpy(b, g_dests, sizeof(b)); }
    unsigned best = 0;
    for (int i = 0; i < bn; i++) {
        unsigned before = 0;
        for (int k = 0; k < an; k++) if (a[k].len == b[i].len && memcmp(&a[k].addr, &b[i].addr, (size_t)b[i].len) == 0) before = a[k].count;
        unsigned d = b[i].count - before;
        if (d > best) { best = d; out = b[i]; }
    }
    return best >= 3;
}

// ---------------------------------------------------------------- notices (kick / ban / warn), admin state
struct Notice { int id = 0; std::string kind, by, reason, expires, server; int secs = 0; DWORD start = 0, until = 0; };
struct AdminState {
    std::string token, tokenFor;             // logged in (for which server address)
    bool loggingIn = false;
    std::string msg; bool msgBad = false; DWORD msgAt = 0;
    std::vector<std::pair<int, std::string>> players; DWORD playersAt = 0; bool playersLoading = false;
    std::string role;                        // role id: "owner", "admin", "mod" or a custom one (older managers: admin / mod)
    std::string roleName, tag, color;        // how the role shows (manager 1.4.0+)
    std::vector<std::string> perms;          // what it may do (empty: an older manager, see HasPerm)
    bool viaDiscord = false;                 // given by the server from a linked Discord account's role
};
// what logged-in staff see: bans, the moderation log, reports, the chat (manager 1.3.0+)
struct BanRow { std::string guid, name, type, expires, reason, by; };
struct LogRow { std::string when, action, name, reason, by; };
struct ReportRow { int id = 0; std::string when, from, num, name, reason; };
struct ModData {
    std::vector<BanRow> bans; int banCount = 0; DWORD bansAt = 0;
    std::vector<LogRow> log; DWORD logAt = 0;
    std::vector<ReportRow> reports; DWORD reportsAt = 0;
    int newestReport = 0, seenReport = 0; bool reportsKnown = false;
    std::vector<std::string> chat; DWORD chatAt = 0;            // 1.3.0: "time|text"
    struct ChatRow { int id = 0; std::string when, name, text, flags; };
    std::vector<ChatRow> chatRows;                              // 1.4.0: id|time|name|text|flags
    struct JoinRow { std::string when, what, name, num; };
    std::vector<JoinRow> joins; DWORD joinsAt = 0;
    struct HistRow { std::string when, kind, text, by; };
    struct History { int num = -1; std::string name, guid, first, playtime, error; std::vector<HistRow> rows; bool loading = false; } hist;
    struct SetRow { std::string key, type, group, label, value, options; bool cut = false; };
    std::vector<SetRow> settings; DWORD settingsAt = 0; int settingsNext = 0; bool settingsLoading = false;
    bool oldManager = false;                 // it answered "unknown request": manager older than 1.3.0
    bool noJoins = false, noSettings = false, noHistory = false;   // older than 1.4.0
};
ModData g_mod;
std::atomic<int> g_modWant{0};               // what the Admin page shows now: 1 bans, 2 log, 4 reports, 8 chat, 16 joins, 32 settings
std::atomic<int> g_pingMs{-1};               // last poll's round trip
std::mutex g_stateLock;
Notice g_notice;          // the one showing (or last shown)
int g_noticeAck = 0;      // tell the server we have it
AdminState g_admin;
std::string g_pendingPw;  // typed password, until login1's answer arrives (then wiped)

// what the server shares with everyone: info (server page + widget), who's online, player cards
struct PlayerRow { int num = 0; std::string name; bool spec = false; int mins = 0; bool plugin = false; int warns = -1; std::string tag, color; bool muted = false; bool pmok = false; };
struct Card { int num = -1; std::string name, error; bool you = false, admin = false, plugin = false, loading = false, noLaps = false, allPrivate = false; Fields rows; std::vector<std::string> history, laps, res, resHere; DWORD at = 0; };
Fields g_info; DWORD g_infoAt = 0;
std::vector<PlayerRow> g_players; DWORD g_playersAt = 0;
Card g_card;      // the card being looked at (Players page)
Card g_myCard;    // your own (Home page)
std::atomic<bool> g_wantPlayers{false};

// the notification list (bell in the menu) and short toasts; safe from any thread
enum NotifKind { N_INFO, N_GOOD, N_WARN, N_FRIEND, N_REPORT, N_MSG };
#include "sounds.inc"
struct Notif { DWORD at; std::string when, text; int kind; bool toast; };
std::mutex g_notifLock;
std::vector<Notif> g_notifs;
std::atomic<int> g_notifUnread{0};
void Notify(int kind, const std::string& text, bool toast = true) {
    SYSTEMTIME st; GetLocalTime(&st); char w[16]; sprintf_s(w, "%02d:%02d", st.wHour, st.wMinute);
    std::lock_guard<std::mutex> lk(g_notifLock);
    g_notifs.push_back({GetTickCount(), w, text, kind, toast});
    if (g_notifs.size() > 40) g_notifs.erase(g_notifs.begin());
    g_notifUnread++;
    if (toast) QueueSound(kind == N_MSG || kind == N_REPORT ? SND_MSG : kind == N_WARN ? SND_ALERT : kind == N_GOOD || kind == N_FRIEND ? SND_GOOD : SND_NOTE);
}

// ---- private messages between riders with the plugin, relayed by the manager (nothing is saved)
struct PmMsg { bool mine = false; std::string when, text, error; int state = 0; };   // state: 0 done, 1 sending, 2 failed
struct PmThread { int num = -1; std::string name; std::vector<PmMsg> msgs; int unread = 0; DWORD at = 0; };
std::mutex g_pmLock;
std::vector<PmThread> g_pm;
int g_pmLastId = 0;                          // the newest message id we have (sent back as pmack=)
std::vector<std::string> g_pmPending;        // thread names of messages waiting for the manager's answer, oldest first
std::string g_pmOpen;                        // the conversation open on the Messages page
std::vector<std::string> PmBlocked() {
    std::wstring v = IniGet(PlayerIni(), L"pm", L"blocked", L"");
    std::vector<std::string> out; std::string s = Narrow(v);
    for (size_t p = 0; p <= s.size();) { size_t e = s.find(';', p); if (e == std::string::npos) e = s.size(); if (e > p) out.push_back(s.substr(p, e - p)); p = e + 1; }
    return out;
}
bool PmIsBlocked(const std::string& name) { for (auto& b : PmBlocked()) if (b == name) return true; return false; }
void PmSetBlocked(const std::string& name, bool on) {
    auto l = PmBlocked(); l.erase(std::remove(l.begin(), l.end(), name), l.end()); if (on) l.push_back(name);
    std::string s; for (auto& b : l) { if (!s.empty()) s += ";"; s += b; }
    WritePrivateProfileStringW(L"pm", L"blocked", Widen(s).c_str(), PlayerIni().c_str());
}
PmThread& PmThreadLocked(const std::string& name, int num) {
    for (auto& th : g_pm) if (th.name == name) { if (num >= 0) th.num = num; return th; }
    g_pm.push_back(PmThread()); g_pm.back().name = name; g_pm.back().num = num; return g_pm.back();
}
std::string NowHM() { SYSTEMTIME st; GetLocalTime(&st); char b[8]; sprintf_s(b, "%02d:%02d", st.wHour, st.wMinute); return b; }
void PmIncoming(const Fields& f) {
    for (auto& kv : f) {
        if (kv.first != "m") continue;
        std::vector<std::string> c; size_t p0 = 0;
        for (int k = 0; k < 4; k++) { size_t b = kv.second.find('|', p0); if (b == std::string::npos) break; c.push_back(kv.second.substr(p0, b - p0)); p0 = b + 1; }
        if (c.size() < 4) continue;
        int id = atoi(c[0].c_str()); std::string text = kv.second.substr(p0);
        std::lock_guard<std::mutex> lk(g_pmLock);
        if (id <= g_pmLastId) continue;
        g_pmLastId = id;
        if (PmIsBlocked(c[2])) continue;
        auto& th = PmThreadLocked(c[2], atoi(c[1].c_str()));
        PmMsg m; m.when = c[3]; m.text = text; th.msgs.push_back(m); th.at = GetTickCount();
        if (th.msgs.size() > 200) th.msgs.erase(th.msgs.begin());
        if (!(g_menuOpen && g_pmOpen == th.name)) th.unread++;
        Notify(N_MSG, c[2] + ": " + (text.size() > 80 ? text.substr(0, 77) + "..." : text), true);
    }
}
void PmAnswer(bool ok, const std::string& err) {
    std::lock_guard<std::mutex> lk(g_pmLock);
    if (g_pmPending.empty()) return;
    std::string name = g_pmPending.front(); g_pmPending.erase(g_pmPending.begin());
    for (auto& th : g_pm) if (th.name == name) for (auto& m : th.msgs) if (m.mine && m.state == 1) { m.state = ok ? 0 : 2; m.error = err; break; }
    if (!ok) Notify(N_WARN, err.empty() ? "Your message wasn't delivered." : err, true);
}

// ---- spectating: the game asks every frame in spectate mode which rider to follow
struct SPluginsSpectateVehicle_t { int m_iRaceNum; char m_szName[100]; };
std::atomic<DWORD> g_specAt{0};               // when the game last asked (we're spectating if that's recent)
std::atomic<int> g_specWant{-1};              // the race number to switch to
std::atomic<DWORD> g_specWantUntil{0};
std::atomic<int> g_specCur{-1};
std::string g_specWantName;
bool Spectating() { return GetTickCount() - g_specAt < 1500; }
void WatchRider(int num, const std::string& name) {
    g_specWantName = name; g_specWantUntil = GetTickCount() + 120000; g_specWant = num;
    if (Spectating()) Notify(N_INFO, "Watching #" + std::to_string(num) + " " + name, true);
    else Notify(N_INFO, "Open spectate mode in the game (Esc, then Spectate): the camera jumps to " + name + ". Nobody is told who you watch.", true);
    g_menuOpen = false;
}

void AdminMsg(const std::string& m, bool bad) { g_admin.msg = m; g_admin.msgBad = bad; g_admin.msgAt = GetTickCount(); }   // caller holds g_stateLock

// ---------------------------------------------------------------- talking to the server
struct Req { std::string t; Fields f; };
std::mutex g_qLock;
std::vector<Req> g_queue;
std::atomic<bool> g_talkWanted{false};
std::thread g_talkThread;

void Ask(const std::string& t, Fields f = {}) { std::lock_guard<std::mutex> lk(g_qLock); g_queue.push_back({t, f}); }
std::vector<std::string> RideRows(size_t max);   // riding.ini, below
std::atomic<bool> g_ridesForce{false};             // send it now (sharing was just turned on or off)
std::vector<std::string> ResultRows(size_t max);
std::atomic<bool> g_ridesDue{false};             // send my riding history to the manager

struct Inflight { int id; std::string t, packet; int tries; DWORD next; };

void HandleAnswer(const Fields& f, const std::string& where, SOCKET sock, const sockaddr* to, int tolen, int& nextId, std::vector<Inflight>& inflight);
std::atomic<bool> g_cardAskedReset{false};
std::string g_shotPath;   // under g_dumpLock (test harness)   // a note or warnings changed: ask for the card again

void ApplyNotice(const Fields& f) {
    int id = atoi(Get(f, "notice").c_str());
    if (id <= 0) return;
    std::lock_guard<std::mutex> lk(g_stateLock);
    if (id == g_notice.id) return;
    Notice n;
    n.id = id; n.kind = Get(f, "kind"); n.by = Get(f, "by"); n.reason = Get(f, "reason"); n.expires = Get(f, "expires"); n.server = Get(f, "server");
    n.secs = atoi(Get(f, "secs").c_str());
    n.start = GetTickCount();
    n.until = n.start + (n.kind == "warn" ? 9000 : (DWORD)std::max(3, n.secs) * 1000);
    g_noticeAck = id;
    if (n.kind == "mute" || n.kind == "unmute") {
        g_notice.id = id;
        if (n.kind == "mute") Notify(N_WARN, "You're muted" + (n.by.empty() ? std::string() : " by " + n.by) + (n.expires.empty() ? std::string() : " until " + n.expires) + (n.reason.empty() ? std::string() : ": " + n.reason));
        else Notify(N_GOOD, "You can chat again");
        Log("notice: %s by %s", n.kind.c_str(), n.by.c_str());
        return;
    }
    bool show = Setting("notices");
    Log("notice from the server: %s by %s (%s)%s", n.kind.c_str(), n.by.c_str(), n.reason.c_str(), show ? "" : " - not shown: kick and ban notices are off");
    if (!show) { g_notice.id = id; return; }
    g_notice = n;
    QueueSound(SND_ALERT);
    if (n.kind != "warn") g_menuOpen = false;
}

void TalkLoop() {
    SOCKET sock = INVALID_SOCKET;
    sockaddr_storage dest{}; int destLen = 0;
    std::string where;
    int gen = -1, nextId = 1, helloTries = 0;
    DWORD nextHello = 0, nextPoll = 0, nextRides = 0;
    bool mxb = false;
    DWORD nextInfo = 0, nextPlayers = 0, nextBans = 0, nextLog = 0, nextReports = 0, nextChat = 0, nextJoins = 0, nextSettings = 0, pollSent = 0; int pollId = -1;
    DWORD lastHello = 0; bool saidGaveUp = false;
    std::vector<sockaddr_storage> cands;   // where to say hello: the game's address, and the ports next to it (the relay)
    std::vector<Inflight> inflight;
    auto closeAll = [&]() {
        if (sock != INVALID_SOCKET) closesocket(sock);
        sock = INVALID_SOCKET; inflight.clear(); mxb = false; helloTries = 0; saidGaveUp = false;
        std::lock_guard<std::mutex> lk(g_qLock); g_queue.clear();
    };
    auto send = [&](const std::string& t, Fields f) {
        if (sock == INVALID_SOCKET) return;
        std::string guid; { std::lock_guard<std::mutex> lk(g_sessionLock); guid = g_session.guid; }
        int id = nextId++;
        std::string p = "MXBQ1\nt=" + t + "\nid=" + std::to_string(id) + "\nguid=" + guid + "\n";
        for (auto& kv : f) p += kv.first + "=" + Clean(kv.second) + "\n";
        bool retry = t != "poll";
        int r = sendto(sock, p.data(), (int)p.size(), 0, (sockaddr*)&dest, destLen);
        if (r == SOCKET_ERROR) Log("talk: sending %s to %s failed (%d)", t.c_str(), where.c_str(), WSAGetLastError());
        if (retry) inflight.push_back({id, t, p, 1, GetTickCount() + 1200});
    };

    while (g_running) {
        // a new event: find the server and say hello
        if (gen != g_eventGen) { closeAll(); gen = g_eventGen; }
        if (g_talkWanted.exchange(false)) {
            closeAll(); gen = g_eventGen;
            Dest d{}; bool found = false;
            for (int t = 0; t < 40 && !found && g_running && gen == g_eventGen && g_inEvent; t++) found = GameServerAddress(d);   // up to a minute: joining can be slow
            if (gen != g_eventGen) continue;
            if (!found) { Log("talk: couldn't see which address the game is connected to"); std::lock_guard<std::mutex> lk(g_srvLock); g_srv.gaveUp = true; continue; }
            sockaddr_in v4;
            if (ToV4((sockaddr*)&d.addr, d.len, v4)) { memset(&dest, 0, sizeof(dest)); *(sockaddr_in*)&dest = v4; destLen = sizeof(v4); }
            else { dest = d.addr; destLen = d.len; }
            where = AddrText((sockaddr*)&dest);
            sock = socket(dest.ss_family, SOCK_DGRAM, IPPROTO_UDP);
            if (sock == INVALID_SOCKET) { Log("talk: no socket (%d)", WSAGetLastError()); continue; }
            if (dest.ss_family == AF_INET6) { DWORD off = 0; setsockopt(sock, IPPROTO_IPV6, IPV6_V6ONLY, (char*)&off, sizeof(off)); }
            { std::lock_guard<std::mutex> lk(g_srvLock); g_srv.where = where; g_srv.asked = true; }
            // A LAN or direct join talks to the game port itself; the manager's relay usually listens one port below
            // (public 54211 -> game 54212). Ask there too, and use whichever answers.
            cands.clear(); cands.push_back(dest);
            for (int delta : {-1, 1, -2, 2}) {
                sockaddr_storage c = dest;
                u_short* port = dest.ss_family == AF_INET ? &((sockaddr_in*)&c)->sin_port : &((sockaddr_in6*)&c)->sin6_port;
                int pn = ntohs(*port) + delta; if (pn <= 0 || pn > 65535) continue;
                *port = htons((u_short)pn);
                cands.push_back(c);
            }
            Log("talk: the game is connected to %s, asking it (and the ports next to it) for the MXB Server Manager", where.c_str());
            helloTries = 0; nextHello = 0; nextInfo = 0; nextPlayers = 0;
        }
        if (sock == INVALID_SOCKET) { Sleep(100); continue; }

        DWORD now = GetTickCount();
        // hello: a few tries, then give up (not an MXB Server Manager server)
        if (!mxb && (int)(now - nextHello) >= 0) {
            std::string name; { std::lock_guard<std::mutex> lk(g_sessionLock); name = g_session.rider; }
            int id = nextId++;
            std::string guid; { std::lock_guard<std::mutex> lk(g_sessionLock); guid = g_session.guid; }
            std::string p = "MXBQ1\nt=hello\nid=" + std::to_string(id) + "\nguid=" + guid + "\nname=" + Clean(name) + "\nver=" PLUGIN_VERSION "\npmoff=" + (Setting("pm") ? "0" : "1") + "\n";
            for (auto& c : cands)
                if (sendto(sock, p.data(), (int)p.size(), 0, (sockaddr*)&c, destLen) == SOCKET_ERROR && &c == &cands[0]) Log("talk: hello to %s failed (%d)", where.c_str(), WSAGetLastError());
            helloTries++; nextHello = now + (helloTries < 8 ? 1500 : 20000);   // then keep asking now and then: the host may open the port
            lastHello = now;
        }
        if (!mxb && helloTries == 8 && !saidGaveUp && now - lastHello > 1500) {
            saidGaveUp = true;
            Log("talk: %s (and the ports next to it) didn't answer: not an MXB Server Manager server, or its port isn't open to the internet. Still asking every 20 s.", where.c_str());
            { std::lock_guard<std::mutex> lk(g_srvLock); g_srv.gaveUp = true; }
        }
        if (mxb) {
            // requests from the menu
            std::vector<Req> q; { std::lock_guard<std::mutex> lk(g_qLock); q.swap(g_queue); }
            for (auto& r : q) send(r.t, r.f);
            // my riding history from every server, for this server's player cards (on joining, then after laps, at most every 2 min)
            if (g_ridesDue && ((int)(now - nextRides) >= 0 || g_ridesForce)) {
                g_ridesDue = false; g_ridesForce = false; nextRides = now + 120000;
                bool share = g_shareAll;
                auto rows = share ? RideRows(36) : std::vector<std::string>();
                auto results = share ? ResultRows(10) : std::vector<std::string>();
                for (size_t i = 0, part = 1; i < rows.size() || part == 1; part++) {
                    Fields rf{{"part", std::to_string(part)}, {"share", share ? "1" : "0"}};
                    if (part == 1) for (auto& r : results) rf.push_back({"res", r});
                    for (size_t k = 0; k < 12 && i < rows.size(); k++, i++) rf.push_back({"s", rows[i]});
                    send("rides", rf);
                    if (i >= rows.size()) break;
                }
            }
            // poll for notices
            std::string tok; { std::lock_guard<std::mutex> lk(g_stateLock); tok = g_admin.token; }
            if ((int)(now - nextPoll) >= 0) {
                int ack; { std::lock_guard<std::mutex> lk(g_stateLock); ack = g_noticeAck; }
                Fields pf; if (ack) pf.push_back({"ack", std::to_string(ack)}); if (!tok.empty()) pf.push_back({"token", tok});
                { std::lock_guard<std::mutex> lk(g_pmLock); if (g_pmLastId) pf.push_back({"pmack", std::to_string(g_pmLastId)}); }
                pf.push_back({"pmoff", Setting("pm") ? "0" : "1"});
                pollSent = now; pollId = nextId;
                send("poll", pf);
                nextPoll = now + 2000;
            }
            // staff: the lists the Admin page shows (every few seconds while it shows them)
            int want = g_modWant;
            if (!tok.empty() && want) {
                bool old; DWORD bAt, lAt, rAt, cAt;
                { std::lock_guard<std::mutex> lk(g_stateLock); old = g_mod.oldManager; bAt = g_mod.bansAt; lAt = g_mod.logAt; rAt = g_mod.reportsAt; cAt = g_mod.chatAt; }
                auto due = [&](DWORD at, DWORD every, DWORD& next) { if (old || (int)(now - next) < 0) return false; if (at && now - at < every) return false; next = now + 1500; return true; };
                if ((want & 1) && due(bAt, 15000, nextBans)) send("bans", {{"token", tok}});
                if ((want & 2) && due(lAt, 8000, nextLog)) send("modlog", {{"token", tok}});
                if ((want & 4) && due(rAt, 6000, nextReports)) send("reports", {{"token", tok}});
                if ((want & 8) && due(cAt, 2500, nextChat)) send("chat", {{"token", tok}, {"fmt", "2"}});
                DWORD jAt, sAt; int sNext; bool noJ, noS;
                { std::lock_guard<std::mutex> lk(g_stateLock); jAt = g_mod.joinsAt; sAt = g_mod.settingsAt; sNext = g_mod.settingsNext; noJ = g_mod.noJoins; noS = g_mod.noSettings; if (sNext) g_mod.settingsNext = 0; }
                if ((want & 16) && !noJ && due(jAt, 5000, nextJoins)) send("joins", {{"token", tok}});
                if ((want & 32) && !noS) {
                    if (sNext) send("settings", {{"token", tok}, {"page", std::to_string(sNext)}});
                    else if (due(sAt, 30000, nextSettings)) { { std::lock_guard<std::mutex> lk(g_stateLock); g_mod.settingsLoading = true; } send("settings", {{"token", tok}, {"page", "1"}}); }
                }
            }
            // server info every 10 s (widget, Server page); who's online every 4 s while the menu is open
            if ((int)(now - nextInfo) >= 0) { send("info", {}); nextInfo = now + 10000; }
            if (g_wantPlayers && (int)(now - nextPlayers) >= 0) { send("players", tok.empty() ? Fields{} : Fields{{"token", tok}}); nextPlayers = now + 4000; }
            // resend what wasn't answered
            for (size_t i = 0; i < inflight.size();) {
                auto& f = inflight[i];
                if ((int)(now - f.next) < 0) { i++; continue; }
                if (f.tries >= 3) {
                    Log("talk: no answer to %s from %s", f.t.c_str(), where.c_str());
                    if (f.t == "card") { std::lock_guard<std::mutex> lk(g_stateLock); g_card.loading = false; g_myCard.loading = false; }
                    if (f.t == "login1" || f.t == "login2" || f.t == "act") {
                        std::lock_guard<std::mutex> lk(g_stateLock);
                        g_admin.loggingIn = false; g_admin.playersLoading = false;
                        AdminMsg("The server didn't answer. Try again.", true);
                    }
                    inflight.erase(inflight.begin() + i); continue;
                }
                sendto(sock, f.packet.data(), (int)f.packet.size(), 0, (sockaddr*)&dest, destLen);
                f.tries++; f.next = now + 1200; i++;
            }
        }
        // answers
        fd_set rd; FD_ZERO(&rd); FD_SET(sock, &rd);
        timeval tv{0, 150000};
        if (select(0, &rd, nullptr, nullptr, &tv) != 1) continue;
        char buf[4096]; sockaddr_storage from{}; int fl = sizeof(from);
        int n = recvfrom(sock, buf, sizeof(buf) - 1, 0, (sockaddr*)&from, &fl);
        if (n <= 6 || memcmp(buf, "MXBA1\n", 6) != 0) continue;
        if (gen != g_eventGen) continue;
        Fields f = ParseFields(buf + 6, (size_t)n - 6);
        std::string t = Get(f, "t"); if (t.empty()) t = "hello";
        int id = atoi(Get(f, "id").c_str());
        if (id == pollId && t == "poll") { g_pingMs = (int)(GetTickCount() - pollSent); pollId = -1; }
        for (size_t i = 0; i < inflight.size(); i++) if (inflight[i].id == id) { inflight.erase(inflight.begin() + i); break; }
        if (t == "hello") {
            if (mxb) continue;
            // talk to whichever address answered from now on
            sockaddr_in v4;
            if (ToV4((sockaddr*)&from, fl, v4)) { memset(&dest, 0, sizeof(dest)); *(sockaddr_in*)&dest = v4; destLen = sizeof(v4); }
            else { dest = from; destLen = fl; }
            std::string was = where; where = AddrText((sockaddr*)&dest);
            if (where != was) Log("talk: the MXB Server Manager answered on %s (the game uses %s)", where.c_str(), was.c_str());
            mxb = true; nextPoll = GetTickCount() + 500; nextInfo = GetTickCount() + 300; nextPlayers = 0; g_ridesDue = true;
            HandleAnswer(f, where, sock, (sockaddr*)&dest, destLen, nextId, inflight);
        } else HandleAnswer(f, where, sock, (sockaddr*)&dest, destLen, nextId, inflight);
    }
    if (sock != INVALID_SOCKET) closesocket(sock);
}

std::vector<std::string> SplitList(const std::string& s, char sep) {
    std::vector<std::string> out;
    for (size_t p = 0; p <= s.size();) { size_t e = s.find(sep, p); if (e == std::string::npos) e = s.size(); std::string x = Trim(s.substr(p, e - p)); if (!x.empty()) out.push_back(x); p = e + 1; }
    return out;
}
// call with g_stateLock held
void TakeStaffLocked(const Fields& f, const std::string& where, bool discord) {
    const char* k[6] = { "token", "role", "rolename", "tag", "color", "perms" };
    const char* ks[6] = { "stoken", "srole", "sname", "stag", "scolor", "sperms" };
    const char* const* use = discord ? ks : k;
    g_admin.token = Get(f, use[0]); g_admin.tokenFor = where;
    g_admin.role = Get(f, use[1]).empty() ? "admin" : Get(f, use[1]);
    g_admin.roleName = Get(f, use[2]); g_admin.tag = Get(f, use[3]); g_admin.color = Get(f, use[4]);
    g_admin.perms = SplitList(Get(f, use[5]), ',');
    g_admin.viaDiscord = discord;
    if (g_admin.roleName.empty()) g_admin.roleName = g_admin.role == "mod" ? "Moderator" : g_admin.role == "owner" ? "Owner" : "Admin";
    g_mod = ModData(); g_admin.playersAt = 0;
}
void HandleAnswer(const Fields& f, const std::string& where, SOCKET sock, const sockaddr* to, int tolen, int& nextId, std::vector<Inflight>& inflight) {
    std::string t = Get(f, "t"); if (t.empty()) t = "hello";
    if (t == "hello") {
        ServerInfo s;
        s.asked = true; s.mxb = true; s.where = where;
        s.server = Get(f, "server"); s.manager = Get(f, "manager"); s.message = Get(f, "message");
        for (auto& kv : f) if (kv.first.rfind("force.", 0) == 0 && (kv.second == "on" || kv.second == "off")) s.forced.push_back({kv.first.substr(6), kv.second});
        s.notices = Get(f, "notices") != "0";
        s.block = Get(f, "block") != "0";
        s.admin = Get(f, "admin") == "1";
        s.menuAll = Get(f, "menu") != "admins";
        s.staffLogin = Get(f, "stafflogin");
        s.pm = Get(f, "pm").empty() ? -1 : Get(f, "pm") == "1" ? 1 : 0;
        std::string rs = Get(f, "reasons");
        for (size_t p = 0; p <= rs.size();) { size_t e = rs.find(';', p); if (e == std::string::npos) e = rs.size(); std::string r = Trim(rs.substr(p, e - p)); if (!r.empty()) s.reasons.push_back(r); p = e + 1; }
        { std::lock_guard<std::mutex> lk(g_srvLock); g_srv = s; }
        Log("talk: %s is an MXB Server Manager %s server (\"%s\"), %d forced setting(s), admin login %s",
            where.c_str(), s.manager.c_str(), s.server.c_str(), (int)s.forced.size(), s.admin ? "on" : "off");
        for (auto& kv : s.forced) Log("  forced: %s = %s", kv.first.c_str(), kv.second.c_str());
        std::string route = Get(f, "route");
        size_t gt = route.find('>');
        if (gt != std::string::npos) {
            std::string force; for (auto& kv : s.forced) if (kv.first == "playit_from_list") force = kv.second;
            SaveRoute(Trim(route.substr(0, gt)), Trim(route.substr(gt + 1)), force);
        }
        if (!s.forced.empty()) g_popupUntil = GetTickCount() + 15000;
        { std::lock_guard<std::mutex> lk(g_stateLock); if (g_admin.tokenFor != where) { g_admin.token.clear(); g_admin.players.clear(); } }
        if (!Get(f, "stoken").empty()) {
            std::lock_guard<std::mutex> lk(g_stateLock);
            TakeStaffLocked(f, where, true);
            Log("staff through Discord on %s: %s", where.c_str(), g_admin.roleName.c_str());
            Notify(N_GOOD, "You're " + g_admin.roleName + " on this server (from your Discord role)");
        }
        return;
    }
    if (t == "pm-in") { PmIncoming(f); return; }
    if (t == "pm") {
        bool ok = Get(f, "ok") == "1"; std::string err = Get(f, "error");
        if (!ok && err == "unknown request") err = "This server's manager is too old for private messages.";
        PmAnswer(ok, err); return;
    }
    if (t == "poll" || t == "notice") {
        PmIncoming(f);
        ApplyNotice(f);
        {   std::lock_guard<std::mutex> lk(g_stateLock);
            if (g_admin.token.empty() && !Get(f, "stoken").empty()) {
                TakeStaffLocked(f, where, true);
                Log("staff through Discord on %s: %s", where.c_str(), g_admin.roleName.c_str());
                Notify(N_GOOD, "You're " + g_admin.roleName + " on this server (from your Discord role)");
            } else if (!g_admin.token.empty() && !Get(f, "perms").empty()) {
                g_admin.perms = SplitList(Get(f, "perms"), ',');
                if (!Get(f, "role").empty()) g_admin.role = Get(f, "role");
            }
        }
        std::string rep = Get(f, "rep");
        if (!rep.empty()) {   // staff: the newest in-game report
            int n = atoi(rep.c_str());
            std::lock_guard<std::mutex> lk(g_stateLock);
            if (!Get(f, "role").empty()) g_admin.role = Get(f, "role");
            if (!g_mod.reportsKnown) { g_mod.reportsKnown = true; g_mod.seenReport = n; }
            else if (n > g_mod.newestReport && n > g_mod.seenReport) Notify(N_REPORT, "New player report. Open the MXB menu: Admin > Reports");
            g_mod.newestReport = n;
            if (g_mod.newestReport > g_mod.seenReport) g_mod.reportsAt = 0;   // fetch the list soon
        }
        return;
    }
    std::lock_guard<std::mutex> lk(g_stateLock);
    bool ok = Get(f, "ok") == "1";
    std::string err = Get(f, "error");
    if (!ok && err == "unknown request" && (t == "joins" || t == "settings" || t == "history" || t == "chathide" || t == "setsetting")) {
        if (t == "joins") g_mod.noJoins = true; else if (t == "history") { g_mod.noHistory = true; g_mod.hist.loading = false; } else g_mod.noSettings = true;
        AdminMsg("This server's manager is older than 1.4.0: update it for that.", true); return;
    }
    if (!ok && err == "unknown request") { g_mod.oldManager = true; AdminMsg("This server's manager is older than 1.3.0: update it for that.", true); return; }
    if (!ok && err == "login") { g_admin.token.clear(); g_admin.loggingIn = false; g_admin.playersLoading = false; AdminMsg("Your admin login ran out. Log in again.", true); return; }
    if (t == "login1") {
        if (!ok) { g_admin.loggingIn = false; AdminMsg(err.empty() ? "Login refused." : err, true); SecureZeroMemory(&g_pendingPw[0], g_pendingPw.size()); g_pendingPw.clear(); return; }
        std::string proof, nonce = Get(f, "nonce");
        int iter = atoi(Get(f, "iter").c_str()); if (iter <= 0 || iter > 2000000) iter = 100000;
        // every role with a password has its own salt (1.4.0: rows s=<role>|<salt>; 1.3.0: salt and salt2): prove each, the manager keeps the one that matches
        std::string salt = Get(f, "salt"), salt2 = Get(f, "salt2"), proof2, rolesProof;
        bool good = true;
        for (auto& kv : f) if (kv.first == "s") {
            size_t bar = kv.second.find('|'); if (bar == std::string::npos) continue;
            std::string pr; if (!LoginProof(g_pendingPw, kv.second.substr(bar + 1), iter, nonce, pr)) { good = false; break; }
            rolesProof += "\np=" + kv.second.substr(0, bar) + "|" + pr;
        }
        if (rolesProof.empty()) good = (salt.empty() || LoginProof(g_pendingPw, salt, iter, nonce, proof)) && (salt2.empty() || LoginProof(g_pendingPw, salt2, iter, nonce, proof2));
        SecureZeroMemory(&g_pendingPw[0], g_pendingPw.size()); g_pendingPw.clear();
        if (!good) { g_admin.loggingIn = false; AdminMsg("Couldn't work out the login (Windows crypto error).", true); return; }
        std::string guid; { std::lock_guard<std::mutex> l2(g_sessionLock); guid = g_session.guid; }
        int id = nextId++;
        std::string p = "MXBQ1\nt=login2\nid=" + std::to_string(id) + "\nguid=" + guid + "\nnonce=" + nonce + (proof.empty() ? "" : "\nproof=" + proof) + (proof2.empty() ? "" : "\nproof2=" + proof2) + rolesProof + "\n";
        sendto(sock, p.data(), (int)p.size(), 0, to, tolen);
        inflight.push_back({id, "login2", p, 1, GetTickCount() + 1200});
        return;
    }
    if (t == "login2") {
        g_admin.loggingIn = false;
        if (!ok) { AdminMsg(err.empty() ? "Wrong password." : err, true); Log("admin login refused: %s", err.c_str()); return; }
        TakeStaffLocked(f, where, false);
        AdminMsg("Logged in as " + g_admin.roleName + ".", false);
        Log("admin login ok on %s", where.c_str());
        g_admin.playersAt = 0;
        return;
    }
    if (t == "info") { if (ok) { g_info = f; g_infoAt = GetTickCount(); } return; }
    if (t == "players") {
        if (!ok) return;
        std::vector<PlayerRow> rows;
        for (auto& kv : f) if (kv.first == "p") {
            std::vector<std::string> c; size_t p0 = 0;
            for (;;) { size_t b = kv.second.find('|', p0); c.push_back(kv.second.substr(p0, b == std::string::npos ? std::string::npos : b - p0)); if (b == std::string::npos) break; p0 = b + 1; }
            if (c.size() < 2) continue;
            PlayerRow r; r.num = atoi(c[0].c_str()); r.name = c[1];
            if (c.size() > 2) r.spec = c[2] == "1";
            if (c.size() > 3) r.mins = atoi(c[3].c_str());
            if (c.size() > 4) r.plugin = c[4] == "1";
            if (c.size() > 5) r.warns = c[5].empty() ? -1 : atoi(c[5].c_str());
            if (c.size() > 6) r.tag = c[6];
            if (c.size() > 7) r.color = c[7];
            if (c.size() > 8) r.muted = c[8] == "1";
            if (c.size() > 9) r.pmok = c[9] == "1";
            rows.push_back(r);
        }
        g_players = rows; g_playersAt = GetTickCount();
        return;
    }
    if (t == "card") {
        Card c;
        c.at = GetTickCount();
        if (!ok) c.error = err.empty() ? "Couldn't get that card." : err;
        c.num = atoi(Get(f, "num").c_str()); c.name = Get(f, "name");
        c.you = Get(f, "you") == "1"; c.admin = Get(f, "admin") == "1"; c.plugin = Get(f, "plugin") == "1";
        for (auto& kv : f) { if (kv.first == "f") c.rows.push_back({kv.second.substr(0, kv.second.find('|')), kv.second.find('|') == std::string::npos ? "" : kv.second.substr(kv.second.find('|') + 1)}); else if (kv.first == "h") c.history.push_back(kv.second); else if (kv.first == "l") c.laps.push_back(kv.second); else if (kv.first == "r") c.res.push_back(kv.second); else if (kv.first == "x") c.resHere.push_back(kv.second); }
        c.noLaps = Get(f, "nolaps") == "1"; c.allPrivate = Get(f, "allprivate") == "1";
        if (c.you) { g_myCard = c; if (g_card.you || g_card.num == c.num) g_card = c; }
        else g_card = c;
        return;
    }
    if (t == "say" || t == "report") {
        if (!ok) { AdminMsg(err.empty() ? "The server refused that." : err, true); if (t == "report") Notify(N_WARN, err.empty() ? "The report wasn't sent." : err); return; }
        AdminMsg(Get(f, "msg").empty() ? "Sent." : Get(f, "msg"), false);
        if (t == "report") Notify(N_GOOD, "Report sent to the server's staff. Thanks!");
        return;
    }
    auto rows = [&](const char* key, size_t minCols) {
        std::vector<std::vector<std::string>> out;
        for (auto& kv : f) if (kv.first == key) {
            std::vector<std::string> c; size_t p0 = 0;
            for (;;) { size_t b = kv.second.find('|', p0); c.push_back(kv.second.substr(p0, b == std::string::npos ? std::string::npos : b - p0)); if (b == std::string::npos) break; p0 = b + 1; }
            while (c.size() < minCols) c.push_back("");
            out.push_back(c);
        }
        return out;
    };
    if (t == "bans") {
        if (!ok) { AdminMsg(err.empty() ? "Couldn't get the bans." : err, true); return; }
        g_mod.bans.clear();
        for (auto& c : rows("b", 6)) g_mod.bans.push_back({c[0], c[1], c[2], c[3], c[4], c[5]});
        g_mod.banCount = atoi(Get(f, "count").c_str()); g_mod.bansAt = GetTickCount();
        return;
    }
    if (t == "modlog") {
        if (!ok) return;
        g_mod.log.clear();
        for (auto& c : rows("e", 5)) g_mod.log.push_back({c[0], c[1], c[2], c[3], c[4]});
        g_mod.logAt = GetTickCount();
        return;
    }
    if (t == "reports") {
        if (!ok) return;
        g_mod.reports.clear();
        for (auto& c : rows("r", 6)) { ReportRow r; r.id = atoi(c[0].c_str()); r.when = c[1]; r.from = c[2]; r.num = c[3]; r.name = c[4]; r.reason = c[5]; g_mod.reports.push_back(r); }
        int last = atoi(Get(f, "last").c_str()); if (last > g_mod.newestReport) g_mod.newestReport = last;
        g_mod.reportsAt = GetTickCount();
        return;
    }
    if (t == "chat") {
        if (!ok) return;
        g_mod.chat.clear(); g_mod.chatRows.clear();
        for (auto& kv : f) if (kv.first == "c") g_mod.chat.push_back(kv.second);
        for (auto& c : rows("c", 5)) {
            ModData::ChatRow r;
            bool v14 = !c[0].empty() && isdigit((unsigned char)c[0][0]) && c[0].find(':') == std::string::npos;
            if (v14) { r.id = atoi(c[0].c_str()); r.when = c[1]; r.name = c[2]; r.text = c[3]; r.flags = c[4]; }
            else {   // 1.3.0: time|"name: text"
                r.when = c[0]; std::string x = c[1]; for (size_t i = 2; i < c.size() && !c[i].empty(); i++) x += "|" + c[i];
                size_t colon = x.find(": "); if (colon != std::string::npos && colon < 45) { r.name = x.substr(0, colon); r.text = x.substr(colon + 2); } else r.text = x;
            }
            g_mod.chatRows.push_back(r);
        }
        g_mod.chatAt = GetTickCount();
        return;
    }
    if (t == "joins") {
        if (!ok) return;
        g_mod.joins.clear();
        for (auto& c : rows("j", 4)) g_mod.joins.push_back({c[0], c[1], c[2], c[3]});
        g_mod.joinsAt = GetTickCount();
        return;
    }
    if (t == "history") {
        g_mod.hist.loading = false;
        if (!ok) { g_mod.hist.error = err.empty() ? "No history for this rider." : err; return; }
        g_mod.hist.error.clear(); g_mod.hist.guid = Get(f, "guid"); g_mod.hist.first = Get(f, "first"); g_mod.hist.playtime = Get(f, "playtime");
        if (!Get(f, "name").empty()) g_mod.hist.name = Get(f, "name");
        g_mod.hist.rows.clear();
        for (auto& c : rows("h", 4)) g_mod.hist.rows.push_back({c[0], c[1], c[2], c[3]});
        return;
    }
    if (t == "settings") {
        g_mod.settingsLoading = false;
        if (!ok) { AdminMsg(err.empty() ? "Couldn't get the settings." : err, true); g_mod.settingsAt = GetTickCount(); return; }
        int page = std::max(1, atoi(Get(f, "page").c_str())), pages = std::max(1, atoi(Get(f, "pages").c_str()));
        if (page == 1) g_mod.settings.clear();
        for (auto& c : rows("s", 6)) {
            std::string v, raw = c[4];
            for (size_t i = 0; i < raw.size(); i++) {
                if (raw[i] == '\\' && i + 1 < raw.size()) { char n = raw[++i]; v += n == 'n' ? '\n' : n == 'p' ? '|' : n; }
                else v += raw[i];
            }
            g_mod.settings.push_back({c[0], c[1], c[2], c[3], v, c[5]});
        }
        for (auto& kv : f) if (kv.first == "x") for (auto& s : g_mod.settings) if (s.key == kv.second) s.cut = true;
        g_mod.settingsNext = page < pages ? page + 1 : 0;
        g_mod.settingsAt = GetTickCount();
        return;
    }
    if (t == "setsetting" || t == "chathide") {
        if (!ok) { AdminMsg(err.empty() ? "The server refused that." : err, true); g_mod.settingsAt = 0; return; }
        AdminMsg(Get(f, "msg").empty() ? "Saved." : Get(f, "msg"), false);
        if (t == "setsetting") g_mod.settingsAt = 0; else g_mod.chatAt = 0;
        return;
    }
    if (t == "unban" || t == "note" || t == "clearwarn" || t == "server") {
        if (!ok) { AdminMsg(err.empty() ? "The server refused that." : err, true); return; }
        AdminMsg(Get(f, "msg").empty() ? "Done." : Get(f, "msg"), false);
        if (t == "unban") g_mod.bansAt = 0;
        g_mod.logAt = 0;
        g_admin.playersAt = GetTickCount() - 2000;
        if (t == "note" || t == "clearwarn") g_cardAskedReset = true;
        return;
    }
    if (t == "act") {
        if (!ok) { AdminMsg(err.empty() ? "The server refused that." : err, true); return; }
        g_mod.logAt = 0; g_mod.bansAt = 0;
        AdminMsg(Get(f, "msg"), false);
        g_admin.playersAt = GetTickCount() - 2000;   // refresh the list soon
        return;
    }
}

// ---------------------------------------------------------------- keyboard: typing in the menu, locked controls
// A low-level keyboard hook, on its own thread. It only does anything while MX Bikes is in front and
//   * a text box in the menu is being typed in (the keys go to the box, not the game), or
//   * a kick/ban notice shows and the server locks the controls.
enum Capture { CAP_NONE, CAP_PASSWORD, CAP_REASON, CAP_SAY, CAP_NOTE, CAP_SEARCH, CAP_BANSEARCH, CAP_REPORT, CAP_SETTING, CAP_PM };
std::atomic<int> g_capture{CAP_NONE};
std::atomic<bool> g_blockKeys{false};
std::atomic<bool> g_submit{false};
std::atomic<DWORD> g_escEatenAt{0};
std::mutex g_typeLock;
std::string g_typePw, g_typeReason, g_typeSay, g_typeNote, g_typeSearch, g_typeBanSearch, g_typeReport, g_typeSetting, g_typePm;
std::thread g_keyPoller;

std::atomic<int> g_pollKeys{0};
std::mutex g_keyLock;                    // the hook and the poller take turns

std::string& TypeBuf(int cap, size_t& max) {
    switch (cap) {
        case CAP_PASSWORD: max = 64; return g_typePw;
        case CAP_SAY: max = 150; return g_typeSay;
        case CAP_NOTE: max = 200; return g_typeNote;
        case CAP_SEARCH: max = 40; return g_typeSearch;
        case CAP_BANSEARCH: max = 40; return g_typeBanSearch;
        case CAP_REPORT: max = 120; return g_typeReport;
        case CAP_SETTING: max = 200; return g_typeSetting;
        case CAP_PM: max = 200; return g_typePm;
        default: max = 80; return g_typeReason;
    }
}
void TypeChar(const std::string& utf8) {
    std::lock_guard<std::mutex> lk(g_typeLock);
    size_t max; std::string& s = TypeBuf(g_capture, max);
    if (s.size() + utf8.size() <= max) s += utf8;
}
void Backspace() {
    std::lock_guard<std::mutex> lk(g_typeLock);
    size_t max; std::string& s = TypeBuf(g_capture, max);
    while (!s.empty()) { unsigned char c = (unsigned char)s.back(); s.pop_back(); if ((c & 0xC0) != 0x80) break; }
}

bool PassThrough(DWORD vk) {
    return vk == VK_LWIN || vk == VK_RWIN || vk == VK_APPS || vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU
        || vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT || vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL
        || vk == VK_CAPITAL || vk == VK_NUMLOCK || vk == VK_SCROLL || (vk >= VK_F1 && vk <= VK_F24) || vk < 8
        || (vk >= VK_BROWSER_BACK && vk <= VK_LAUNCH_APP2);
}

// the modifier keys when a key went down (the poller handles keys a moment later, when Shift may be up again)
struct Mods { bool shift, ctrl, alt, altGr; };
Mods ModsNow() {
    auto d = [](int v) { return (GetAsyncKeyState(v) & 0x8000) != 0; };
    bool altGr = d(VK_RMENU);
    return { d(VK_SHIFT), d(VK_CONTROL) && !altGr, d(VK_MENU) && !altGr, altGr };
}

// one key typed into the focused box (from the hook, or from the poller when the hook gets nothing)
void HandleKey(DWORD vk, DWORD scan, Mods md) {
    std::lock_guard<std::mutex> lk(g_keyLock);
    if (g_capture == CAP_NONE) return;
    if (vk == VK_ESCAPE) { g_capture = CAP_NONE; g_escEatenAt = GetTickCount(); return; }
    if (vk == VK_RETURN) { g_submit = true; return; }
    if (vk == VK_BACK) { Backspace(); return; }
    if (vk == VK_TAB) return;
    if (md.ctrl) {
        if (vk == 'V' && OpenClipboard(nullptr)) {          // Ctrl+V pastes (the first line)
            HANDLE h = GetClipboardData(CF_UNICODETEXT);
            if (h) { auto p = (const wchar_t*)GlobalLock(h); if (p) { std::wstring w; for (; *p && *p != L'\r' && *p != L'\n' && w.size() < 200; p++) if (*p >= 0x20) w += *p; GlobalUnlock(h); if (!w.empty()) TypeChar(Narrow(w)); } }
            CloseClipboard();
        }
        return;
    }
    if (md.alt) return;
    BYTE st[256]{};
    if (md.shift) st[VK_SHIFT] = 0x80;
    if (GetKeyState(VK_CAPITAL) & 1) st[VK_CAPITAL] = 1;
    if (md.altGr) { st[VK_CONTROL] = 0x80; st[VK_MENU] = 0x80; }
    HWND fg = GetForegroundWindow();
    HKL layout = GetKeyboardLayout(fg ? GetWindowThreadProcessId(fg, nullptr) : 0);
    if (!scan) scan = MapVirtualKeyExW(vk, MAPVK_VK_TO_VSC, layout);
    wchar_t out[8]{};
    int n = ToUnicodeEx(vk, scan, st, out, 7, 4 /* don't change the keyboard state */, layout);
    if (n > 0) {
        std::wstring w;
        for (int i = 0; i < n; i++) if (out[i] >= 0x20) w += out[i];
        if (!w.empty()) TypeChar(Narrow(w));
    }
}

#include "input_block.inc"

// Typing in the menu's text boxes: keys are read (GetAsyncKeyState) only while a box is being typed in AND the game is the
// window in front. Nothing is read otherwise, and there's no system-wide keyboard hook. The game itself doesn't get the
// keys meanwhile (input_block.inc).
void KeyPoller() {
    bool was[256]{}; DWORD downAt[256]{}, lastRep[256]{}; bool active = false;
    while (g_running) {
        int cap = g_capture;
        if (cap == CAP_NONE || !GameInFront()) { active = false; Sleep(cap == CAP_NONE ? 30 : 10); continue; }
        DWORD now = GetTickCount();
        if (!active) {   // just started typing: keys already held (the click, Enter, the menu key) don't count
            active = true;
            for (int v = 0; v < 256; v++) was[v] = (GetAsyncKeyState(v) & 0x8000) != 0;
            if (g_pollKeys++ == 0) Log("keyboard: reading keys while you type in a box");
            Sleep(5); continue;
        }
        for (int v = 8; v < 256; v++) {
            if (PassThrough((DWORD)v) || v == VK_LBUTTON || v == VK_RBUTTON || v == VK_MBUTTON || v == VK_XBUTTON1 || v == VK_XBUTTON2) continue;
            bool d = (GetAsyncKeyState(v) & 0x8000) != 0;
            if (d && !was[v]) { downAt[v] = now; lastRep[v] = now; HandleKey((DWORD)v, 0, ModsNow()); }
            if (d && was[v] && now - downAt[v] > 450 && now - lastRep[v] >= 45) { lastRep[v] = now; HandleKey((DWORD)v, 0, ModsNow()); }
            was[v] = d;
        }
        Sleep(5);
    }
}

// ---------------------------------------------------------------- background: menu key, settings reload, routes
std::thread g_worker;

void Worker() {
    bool menuWas = true;   // a key already held when the game starts doesn't count
    int tick = 0;
    while (g_running) {
        int vk = g_menuVk;
        bool front = GameInFront();
        bool down = front && (GetAsyncKeyState(vk) & 0x8000) != 0;   // only the menu key, only while the game is in front
        if (front && g_comboKind && !g_comboRecording && ComboDown(PadNow())) down = true;   // or the controller combo
        if (down && !menuWas) {
            DWORD nu; { std::lock_guard<std::mutex> lk(g_stateLock); nu = g_notice.kind != "warn" && g_notice.until ? g_notice.until + 800 : 0; }
            bool noticeUp = nu && (int)(GetTickCount() - nu) < 0;
            if (!g_inEvent) Log("menu key: not on a track, so there's no menu to open (the game only draws plugins on a track)");
            else if (noticeUp) {}
            else if (g_wEdit) g_wEditDone = true;
            else { g_menuOpen = !g_menuOpen; if (!g_menuOpen) g_capture = CAP_NONE; Log("menu %s", g_menuOpen ? "opened" : "closed"); }
        }
        menuWas = down;
        if (!g_menuOpen && g_capture != CAP_NONE) g_capture = CAP_NONE;
        { int sk = g_sndPending.exchange(-1); if (sk >= 0) PlayNotifSound(sk); }
        if (++tick % 40 == 0) {                  // ~every 2 s
            LoadPrefs();
            g_routingOn = OwnSetting("playit_from_list");
        }
        if (tick % 600 == 0) { LoadRoutes(); ResolveRoutes(); }   // ~every 30 s: playit addresses can change
        Sleep(50);
    }
}

// ---------------------------------------------------------------- riding data: telemetry, laps, race standings, track
struct Ride {
    bool have = false; DWORD at = 0;
    float speed = 0, throttle = 0, fbrake = 0, rbrake = 0, clutch = 0, steer = 0, fuel = 0, posX = 0, posZ = 0, time = 0, topSpeed = 0;
    int rpm = 0, gear = 0, maxRpm = 0, shiftRpm = 0, gears = 0;
    int lapNum = 0, laps = 0, lastLap = -1, bestLap = -1, prevBest = -1; bool lastInvalid = false;
    float lapStartT = -1; DWORD lapAt = 0;
    int splitTime = 0, splitDiff = 0, splitIdx = -1; DWORD splitAt = 0;
    float trackLen = 0;
    int hist[12] = {}; bool histBad[12] = {}; int histN = 0;   // the last laps, oldest first
    float dist = 0, lastT = -1; float delta = 0; bool deltaOk = false;   // live delta to this session's best lap
    int pb = -1; bool pbNew = false; DWORD pbAt = 0;              // personal best on this track (records.ini)
    float engT = 0, waterT = 0, suspF = 0, suspR = 0, suspFmax = 0, suspRmax = 0, roll = 0, pitch = 0, gLat = 0, gLon = 0;
    float hTh[90] = {}, hFb[90] = {}, hRb[90] = {}; int hN = 0, hTick = 0;   // input history for the telemetry graph, oldest first
};
std::mutex g_rideLock;
Ride g_ride;
std::vector<std::pair<float, float>> g_deltaCur, g_deltaRef;   // (metres into the lap, seconds) this lap / the best lap; under g_rideLock
std::string g_trackName;                                        // for personal bests (game thread)

struct Entry { int num = 0; std::string name, bike; bool active = true; };
struct Standing { int num = 0, state = 0, best = 0, laps = 0, gap = 0, gapLaps = 0, penalty = 0, pit = 0; };
struct RiderDot { int num; float x, z; bool crashed; };
struct RaceData {
    std::vector<Entry> entries;
    std::vector<Standing> order; DWORD orderAt = 0;
    int session = 0, state = 0, sessionLength = 0, sessionLaps = 0, sessionTime = 0, conditions = -1; float airTemp = -100;
    std::vector<RiderDot> dots; DWORD dotsAt = 0;
    std::vector<std::pair<float, float>> track;   // centreline points (x, z) in metres
    std::vector<std::pair<float, float>> path;    // where I rode, when the game gives no centreline
};
std::mutex g_raceLock;
RaceData g_race;

std::string FmtLap(int ms, bool sign = false) {
    if (ms < 0 && !sign) return "-";
    char b[32]; int a = ms < 0 ? -ms : ms;
    if (sign) sprintf_s(b, "%c%d.%03d", ms < 0 ? '-' : '+', a / 1000, a % 1000);
    else if (a >= 60000) sprintf_s(b, "%d:%02d.%03d", a / 60000, (a / 1000) % 60, a % 1000);
    else sprintf_s(b, "%d.%03d", a / 1000, a % 1000);
    return b;
}

std::string EntryName(const RaceData& r, int num) { for (auto& e : r.entries) if (e.num == num) return e.name; return "#" + std::to_string(num); }
int MyRaceNum(const RaceData& r, const std::string& rider) {
    for (auto& e : r.entries) if (e.name == rider) return e.num;
    for (auto& e : r.entries) if (_stricmp(e.name.c_str(), rider.c_str()) == 0) return e.num;
    return -1;
}
// MX Bikes: 0 waiting, 1 practice, 2 pre-qualify, 3 qualify, 4 warmup, 5 race 1, 6 race 2
bool RaceSessionKind(int s) { return s >= 5; }
const char* SessionName(int s) {
    static const char* n[] = {"Waiting", "Practice", "Pre-qualify", "Qualifying", "Warmup", "Race 1", "Race 2"};
    return s >= 0 && s <= 6 ? n[s] : "Session";
}

void BuildTrack(int n, const SPluginsTrackSegment_t* seg) {
    std::vector<std::pair<float, float>> pts;
    for (int i = 0; i < n; i++) {
        const auto& s = seg[i];
        float x = s.m_afStart[0], z = s.m_afStart[1];
        pts.push_back({x, z});
        if (s.m_iType == 1 && s.m_fRadius != 0 && s.m_fLength > 0) {     // a curve: add points along the arc
            int steps = std::min(24, std::max(2, (int)(s.m_fLength / 6)));
            float h = s.m_fAngle * 3.14159265f / 180.0f, dl = s.m_fLength / steps;
            for (int k = 1; k < steps; k++) {
                x += sinf(h) * dl; z += cosf(h) * dl;
                h += dl / s.m_fRadius;          // right curves turn clockwise
                pts.push_back({x, z});
            }
        }
    }
    if (n > 0) pts.push_back({seg[0].m_afStart[0], seg[0].m_afStart[1]});
    std::lock_guard<std::mutex> lk(g_raceLock);
    g_race.track = pts;
    Log("track centreline: %d segments, %d map points", n, (int)pts.size());
}

void OnTelemetry(const SPluginsBikeData_t& d, float t) {
    std::lock_guard<std::mutex> lk(g_rideLock);
    Ride& r = g_ride;
    r.have = true; r.at = GetTickCount(); r.time = t;
    r.speed = d.m_fSpeedometer; r.rpm = d.m_iRPM; r.gear = d.m_iGear; r.fuel = d.m_fFuel;
    r.throttle = d.m_fThrottle; r.fbrake = d.m_fFrontBrake; r.rbrake = d.m_fRearBrake; r.clutch = d.m_fClutch; r.steer = d.m_fSteer;
    r.posX = d.m_fPosX; r.posZ = d.m_fPosZ;
    r.engT = d.m_fEngineTemperature; r.waterT = d.m_fWaterTemperature;
    r.suspF = d.m_afSuspLength[0]; r.suspR = d.m_afSuspLength[1];
    if (r.suspF > r.suspFmax) r.suspFmax = r.suspF; if (r.suspR > r.suspRmax) r.suspRmax = r.suspR;
    r.roll = d.m_fRoll; r.pitch = d.m_fPitch; r.gLat = d.m_fAccelerationX / 9.81f; r.gLon = d.m_fAccelerationZ / 9.81f;
    if (++r.hTick % 2 == 0) {   // ~25 samples a second
        if (r.hN == 90) { memmove(r.hTh, r.hTh + 1, sizeof(float) * 89); memmove(r.hFb, r.hFb + 1, sizeof(float) * 89); memmove(r.hRb, r.hRb + 1, sizeof(float) * 89); r.hN = 89; }
        r.hTh[r.hN] = d.m_fThrottle; r.hFb[r.hN] = d.m_fFrontBrake; r.hRb[r.hN] = d.m_fRearBrake; r.hN++;
    }
    // distance into the lap, for the live delta
    if (r.lastT >= 0 && t > r.lastT && t - r.lastT < 0.5f && r.lapStartT >= 0) {
        r.dist += d.m_fSpeedometer * (t - r.lastT);
        if (g_deltaCur.empty() || r.dist - g_deltaCur.back().first >= 4) g_deltaCur.push_back({r.dist, t - r.lapStartT});
        r.deltaOk = false;
        if (g_deltaRef.size() > 10 && r.dist <= g_deltaRef.back().first) {
            auto it = std::lower_bound(g_deltaRef.begin(), g_deltaRef.end(), std::make_pair(r.dist, -1e9f));
            if (it != g_deltaRef.begin() && it != g_deltaRef.end()) {
                auto a = *(it - 1), b = *it; float k = b.first > a.first ? (r.dist - a.first) / (b.first - a.first) : 0;
                r.delta = (t - r.lapStartT) - (a.second + (b.second - a.second) * k); r.deltaOk = true;
            }
        }
    }
    r.lastT = t;
    if (d.m_fSpeedometer > r.topSpeed && d.m_fSpeedometer < 120) r.topSpeed = d.m_fSpeedometer;
    // no centreline from the game: remember where I rode, every few metres
    static float lx = 1e9f, lz = 1e9f;
    float dx = d.m_fPosX - lx, dz = d.m_fPosZ - lz;
    if (dx * dx + dz * dz > 16) {
        lx = d.m_fPosX; lz = d.m_fPosZ;
        std::lock_guard<std::mutex> l2(g_raceLock);
        if (g_race.track.empty() && g_race.path.size() < 4000) g_race.path.push_back({lx, lz});
    }
}

// ---- personal bests per track, riding history, friends: files in the data folder / player.ini, work on every server
std::wstring RecordsIni() { return g_dataDir + L"\\records.ini"; }
std::wstring TrackKey(const std::string& track) { std::wstring w = Widen(track); for (auto& c : w) if (c == L'[' || c == L']' || c == L'=' || c == L';') c = L'_'; return w; }
int LoadPb(const std::string& track) { return track.empty() ? -1 : _wtoi(IniGet(RecordsIni(), TrackKey(track).c_str(), L"best", L"-1").c_str()); }
std::string g_bikeName;
void SavePb(const std::string& track, int ms) {
    std::wstring f = RecordsIni(), sec = TrackKey(track);
    WritePrivateProfileStringW(sec.c_str(), L"best", std::to_wstring(ms).c_str(), f.c_str());
    WritePrivateProfileStringW(sec.c_str(), L"bike", Widen(g_bikeName).c_str(), f.c_str());
    SYSTEMTIME st; GetLocalTime(&st); wchar_t d[32]; swprintf_s(d, L"%04d-%02d-%02d", st.wYear, st.wMonth, st.wDay);
    WritePrivateProfileStringW(sec.c_str(), L"date", d, f.c_str());
    Log("personal best on %s: %s", track.c_str(), FmtLap(ms).c_str());
}
// one line per session ridden: date|track|server|session|position|riders|best|laps
std::wstring ResultsFile() { return g_dataDir + L"\\results.txt"; }
struct PendingResult { bool have = false; std::string track, server, session; int pos = 0, of = 0, best = -1, laps = 0; } g_result;   // under g_raceLock
ServerInfo Srv();
void FlushResult() {
    PendingResult r; { std::lock_guard<std::mutex> lk(g_raceLock); r = g_result; g_result = PendingResult(); }
    if (!r.have || r.laps <= 0) return;
    SYSTEMTIME st; GetLocalTime(&st); char d[32]; sprintf_s(d, "%04d-%02d-%02d %02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
    auto c = [](std::string s) { for (auto& ch : s) if (ch == '|' || ch == '\n' || ch == '\r') ch = '/'; return s; };
    std::string line = std::string(d) + "|" + c(r.track) + "|" + c(r.server) + "|" + c(r.session) + "|" + std::to_string(r.pos) + "|" + std::to_string(r.of) + "|" + std::to_string(r.best) + "|" + std::to_string(r.laps) + "\n";
    FILE* fp = nullptr;
    if (_wfopen_s(&fp, ResultsFile().c_str(), L"ab") == 0 && fp) { fwrite(line.data(), 1, line.size(), fp); fclose(fp); }
    if (r.pos > 0 && Srv().mxb) { Ask("result", {{"track", r.track}, {"session", r.session}, {"pos", std::to_string(r.pos)}, {"of", std::to_string(r.of)}, {"best", std::to_string(r.best)}, {"laps", std::to_string(r.laps)}}); g_ridesDue = true; }   // for this server's player cards
}
// ---- laps per server and track (riding.ini): sent to MXB Server Manager servers for their player cards ("All servers")
std::wstring RidingIni() { return g_dataDir + L"\\riding.ini"; }
std::mutex g_ridingLock;
void SaveRide(const std::string& server, const std::string& track, int ms, bool valid) {
    if (server.empty() || track.empty()) return;
    std::lock_guard<std::mutex> lk(g_ridingLock);
    std::wstring f = RidingIni(), sec = TrackKey(server + " | " + track);
    int laps = _wtoi(IniGet(f, sec.c_str(), L"laps", L"0").c_str()) + 1;
    int best = _wtoi(IniGet(f, sec.c_str(), L"best", L"0").c_str());
    if (valid && ms > 0 && (best <= 0 || ms < best)) best = ms;
    SYSTEMTIME st; GetLocalTime(&st); wchar_t d[32]; swprintf_s(d, L"%04d-%02d-%02d", st.wYear, st.wMonth, st.wDay);
    WritePrivateProfileStringW(sec.c_str(), L"server", Widen(server).c_str(), f.c_str());
    WritePrivateProfileStringW(sec.c_str(), L"track", Widen(track).c_str(), f.c_str());
    WritePrivateProfileStringW(sec.c_str(), L"laps", std::to_wstring(laps).c_str(), f.c_str());
    WritePrivateProfileStringW(sec.c_str(), L"best", std::to_wstring(best).c_str(), f.c_str());
    WritePrivateProfileStringW(sec.c_str(), L"date", d, f.c_str());
}
// rows "server|track|laps|best|date", most recent first
std::vector<std::string> RideRows(size_t max) {
    std::lock_guard<std::mutex> lk(g_ridingLock);
    std::wstring f = RidingIni();
    std::vector<wchar_t> names(65536);
    DWORD n = GetPrivateProfileSectionNamesW(names.data(), (DWORD)names.size(), f.c_str());
    std::vector<std::pair<std::string, std::string>> rows;   // (date, row)
    auto c = [](std::string s) { for (auto& ch : s) if (ch == '|' || ch == '\n' || ch == '\r') ch = '/'; return s.size() > 60 ? s.substr(0, 60) : s; };
    for (DWORD i = 0; i < n && names[i];) {
        std::wstring sec = &names[i]; i += (DWORD)sec.size() + 1;
        std::string date = Narrow(IniGet(f, sec.c_str(), L"date", L""));
        std::string row = c(Narrow(IniGet(f, sec.c_str(), L"server", L""))) + "|" + c(Narrow(IniGet(f, sec.c_str(), L"track", L""))) + "|"
            + Narrow(IniGet(f, sec.c_str(), L"laps", L"0")) + "|" + Narrow(IniGet(f, sec.c_str(), L"best", L"0")) + "|" + date;
        rows.push_back({date, row});
    }
    std::sort(rows.begin(), rows.end(), [](auto& a, auto& b) { return a.first > b.first; });
    std::vector<std::string> out; for (auto& r : rows) { if (out.size() >= max) break; out.push_back(r.second); }
    return out;
}
// rows "server|track|session|position|of|best ms|date" from results.txt, newest first
std::vector<std::string> ResultRows(size_t max) {
    std::vector<std::string> out;
    FILE* fp = nullptr;
    if (_wfopen_s(&fp, ResultsFile().c_str(), L"rb") != 0 || !fp) return out;
    std::vector<std::string> all; char line[1024];
    while (fgets(line, sizeof(line), fp)) all.push_back(line);
    fclose(fp);
    for (size_t i = all.size(); i-- > 0 && out.size() < max;) {
        std::string l = all[i]; while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
        std::vector<std::string> c; size_t p0 = 0;
        for (;;) { size_t b = l.find('|', p0); c.push_back(l.substr(p0, b == std::string::npos ? std::string::npos : b - p0)); if (b == std::string::npos) break; p0 = b + 1; }
        if (c.size() < 8) continue;   // date|track|server|session|pos|of|best|laps
        out.push_back(c[2] + "|" + c[1] + "|" + c[3] + "|" + c[4] + "|" + c[5] + "|" + c[6] + "|" + c[0].substr(0, 10));
    }
    return out;
}
std::vector<std::string> g_friends;   // names, from player.ini [friends] list= (game thread and UI: under g_friendLock)
std::mutex g_friendLock;
void LoadFriends() {
    std::wstring v = IniGet(PlayerIni(), L"friends", L"list", L"");
    std::vector<std::string> out; std::string s = Narrow(v);
    for (size_t p = 0; p <= s.size();) { size_t e = s.find(';', p); if (e == std::string::npos) e = s.size(); std::string n = Trim(s.substr(p, e - p)); if (!n.empty()) out.push_back(n); p = e + 1; }
    std::lock_guard<std::mutex> lk(g_friendLock); g_friends = out;
}
bool IsFriend(const std::string& n) { std::lock_guard<std::mutex> lk(g_friendLock); for (auto& f : g_friends) if (_stricmp(f.c_str(), n.c_str()) == 0) return true; return false; }
void ToggleFriend(const std::string& n) {
    std::string list;
    { std::lock_guard<std::mutex> lk(g_friendLock);
      auto it = std::find_if(g_friends.begin(), g_friends.end(), [&](const std::string& f) { return _stricmp(f.c_str(), n.c_str()) == 0; });
      if (it != g_friends.end()) g_friends.erase(it); else if (g_friends.size() < 100) g_friends.push_back(n);
      for (auto& f : g_friends) { if (!list.empty()) list += ";"; for (char ch : f) list += ch == ';' ? ',' : ch; } }
    WritePrivateProfileStringW(L"friends", L"list", Widen(list).c_str(), PlayerIni().c_str());
}
std::vector<std::string> g_friendsSeen;   // friends already announced this event (game thread)

void OnLap(const SPluginsBikeLap_t& l) {
    std::lock_guard<std::mutex> lk(g_rideLock);
    Ride& r = g_ride;
    r.lapNum = l.m_iLapNum; r.laps++;
    r.lastLap = l.m_iLapTime; r.lastInvalid = l.m_iInvalid != 0 || l.m_iLapTime <= 0;   // the game gives 0 for laps it didn't time
    bool best = false;
    if (!r.lastInvalid && (r.bestLap < 0 || l.m_iLapTime < r.bestLap)) { r.prevBest = r.bestLap; r.bestLap = l.m_iLapTime; best = true; }
    if (r.histN == 12) { memmove(r.hist, r.hist + 1, sizeof(int) * 11); memmove(r.histBad, r.histBad + 1, 11); r.histN = 11; }
    r.hist[r.histN] = l.m_iLapTime; r.histBad[r.histN] = r.lastInvalid; r.histN++;
    if (best && r.lapStartT >= 0 && g_deltaCur.size() > 10) g_deltaRef = g_deltaCur;
    g_deltaCur.clear(); r.dist = 0; r.deltaOk = false;
    // a personal best on this track (kept on this PC, any server)
    if (!r.lastInvalid && !g_trackName.empty() && (r.pb <= 0 || l.m_iLapTime < r.pb)) {
        bool had = r.pb > 0; int old = r.pb;
        r.pb = l.m_iLapTime; r.pbNew = true; r.pbAt = GetTickCount();
        SavePb(g_trackName, l.m_iLapTime);
        if (had) Notify(N_GOOD, "New personal best on " + g_trackName + ": " + FmtLap(l.m_iLapTime) + " (" + FmtLap(l.m_iLapTime - old, true) + ")");
        else Notify(N_GOOD, "First timed lap on " + g_trackName + ": " + FmtLap(l.m_iLapTime), false);
    }
    r.lapStartT = r.time; r.lapAt = GetTickCount(); r.splitIdx = -1;
    Log("lap %d: %s%s", l.m_iLapNum, FmtLap(l.m_iLapTime).c_str(), r.lastInvalid ? " (invalid)" : "");
}

ServerInfo Srv(); Session Sess();
// online laps: kept per server and track, and sent to an MXB Server Manager server for its player cards
void AfterLap(const SPluginsBikeLap_t& l) {
    Session s = Sess();
    if (!s.online || g_trackName.empty()) return;
    bool valid = !(l.m_iInvalid != 0 || l.m_iLapTime <= 0);
    ServerInfo sv = Srv();
    std::string server = !sv.server.empty() ? sv.server : s.server;
    SaveRide(server, g_trackName, l.m_iLapTime, valid);
    if (sv.mxb) { Ask("lap", {{"track", g_trackName}, {"ms", std::to_string(l.m_iLapTime)}, {"valid", valid ? "1" : "0"}, {"bike", g_bikeName}}); g_ridesDue = true; }
}

void OnSplit(const SPluginsBikeSplit_t& s) {
    std::lock_guard<std::mutex> lk(g_rideLock);
    g_ride.splitIdx = s.m_iSplit; g_ride.splitTime = s.m_iSplitTime; g_ride.splitDiff = s.m_iBestDiff; g_ride.splitAt = GetTickCount();
}

void OnClassification(const SPluginsRaceClassification_t& c, const char* arr, int elem) {
    std::vector<Standing> v;
    int n = std::min(c.m_iNumEntries, 200);
    for (int i = 0; i < n && arr && elem > 0; i++) {
        SPluginsRaceClassificationEntry_t e{};
        memcpy(&e, arr + (size_t)i * elem, std::min((size_t)elem, sizeof(e)));
        v.push_back({e.m_iRaceNum, e.m_iState, e.m_iBestLap, e.m_iNumLaps, e.m_iGap, e.m_iGapLaps, e.m_iPenalty, e.m_iPit});
    }
    std::string rider, server; { std::lock_guard<std::mutex> l2(g_sessionLock); rider = g_session.rider; server = g_session.server; }
    std::lock_guard<std::mutex> lk(g_raceLock);
    g_race.order = v; g_race.orderAt = GetTickCount();
    g_race.session = c.m_iSession; g_race.state = c.m_iSessionState; g_race.sessionTime = c.m_iSessionTime;
    int me = MyRaceNum(g_race, rider);
    for (size_t i = 0; i < v.size(); i++) if (v[i].num == me) {
        g_result.have = true; g_result.track = g_trackName; g_result.server = server.empty() ? "Offline" : server; g_result.session = SessionName(c.m_iSession);
        g_result.pos = (int)i + 1; g_result.of = (int)v.size(); g_result.best = v[i].best > 0 ? v[i].best : -1; g_result.laps = v[i].laps;
    }
}

void OnTrackPositions(int n, const char* arr, int elem) {
    std::vector<RiderDot> v;
    for (int i = 0; i < std::min(n, 200) && arr && elem > 0; i++) {
        SPluginsRaceTrackPosition_t p{};
        memcpy(&p, arr + (size_t)i * elem, std::min((size_t)elem, sizeof(p)));
        v.push_back({p.m_iRaceNum, p.m_fPosX, p.m_fPosZ, p.m_iCrashed != 0});
    }
    std::lock_guard<std::mutex> lk(g_raceLock);
    g_race.dots = v; g_race.dotsAt = GetTickCount();
}

// copies a game struct, however big the game says it is
template <class T> bool ReadGame(void* p, int n, T& out) { if (!p || n <= 0) return false; out = T(); memcpy(&out, p, std::min((size_t)n, sizeof(T))); return true; }

void ResetRide(const SPluginsBikeEvent_t* e) {
    { std::lock_guard<std::mutex> lk(g_rideLock); g_ride = Ride(); if (e) { g_ride.maxRpm = e->m_iMaxRPM; g_ride.shiftRpm = e->m_iShiftRPM; g_ride.gears = e->m_iNumberOfGears; g_ride.trackLen = e->m_fTrackLength; } }
    { std::lock_guard<std::mutex> lk(g_raceLock); auto track = g_race.track; g_race = RaceData(); if (e) g_race.track = track; }   // the centreline may come before the event starts
}

// ---------------------------------------------------------------- drawing
const char g_fontNames[] = "mxbmanager_data\\fonts\\Inter-Regular.fnt\0mxbmanager_data\\fonts\\Inter-SemiBold.fnt\0";
enum { FONT_REGULAR = 1, FONT_BOLD = 2 };

constexpr unsigned long RGBA(int r, int g, int b, int a = 255) { return ((unsigned long)a << 24) | ((unsigned long)b << 16) | ((unsigned long)g << 8) | (unsigned long)r; }
const unsigned long C_PANEL = RGBA(18, 21, 27, 240), C_HEADER = RGBA(27, 31, 40, 250), C_LINE = RGBA(52, 58, 72, 255),
    C_ACCENT = RGBA(232, 93, 4), C_TEXT = RGBA(230, 232, 236), C_MUTED = RGBA(139, 147, 163), C_BTN = RGBA(34, 39, 50, 250),
    C_BTN_HOT = RGBA(52, 60, 76, 255), C_GOOD = RGBA(62, 207, 142), C_BAD = RGBA(240, 82, 82), C_WARN = RGBA(245, 190, 60),
    C_FIELD = RGBA(12, 14, 18, 255), C_SEL = RGBA(64, 44, 30, 255), C_DIM = RGBA(8, 9, 12, 238);

std::vector<SPluginQuad_t> g_quads;
std::vector<SPluginString_t> g_strings;

void Rect(float x0, float y0, float x1, float y1, unsigned long c) {
    SPluginQuad_t q{};
    q.m_aafPos[0][0] = x0; q.m_aafPos[0][1] = y0;
    q.m_aafPos[1][0] = x0; q.m_aafPos[1][1] = y1;
    q.m_aafPos[2][0] = x1; q.m_aafPos[2][1] = y1;
    q.m_aafPos[3][0] = x1; q.m_aafPos[3][1] = y0;
    q.m_iSprite = 0; q.m_ulColor = c;
    g_quads.push_back(q);
}

void Text(const std::string& t, float x, float y, float size, unsigned long c, int font = FONT_REGULAR, int justify = 0) {
    if (t.empty()) return;
    SPluginString_t s{};
    strncpy_s(s.m_szString, Cut(t, 99).c_str(), _TRUNCATE);
    s.m_afPos[0] = x; s.m_afPos[1] = y; s.m_iFont = font; s.m_fSize = size; s.m_iJustify = justify; s.m_ulColor = c;
    g_strings.push_back(s);
}

HWND GameWindow() {
    struct F { HWND best; long area; } f{nullptr, 0};
    EnumWindows([](HWND h, LPARAM p) -> BOOL {
        auto* f = (F*)p; DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
        if (pid != GetCurrentProcessId() || !IsWindowVisible(h)) return TRUE;
        RECT r; GetClientRect(h, &r); long a = (r.right - r.left) * (r.bottom - r.top);
        if (a > f->area) { f->area = a; f->best = h; }
        return TRUE;
    }, (LPARAM)&f);
    return f.best;
}

// Mouse position in the game's UI space: (0,0)-(1,1) is the centred 16:9 area, like quads and strings.
bool MouseUi(float& x, float& y) {
    static HWND w = nullptr; static DWORD found = 0;
    if (!w || !IsWindow(w) || GetTickCount() - found > 5000) { w = GameWindow(); found = GetTickCount(); }
    if (!w) return false;
    POINT p; if (!GetCursorPos(&p) || !ScreenToClient(w, &p)) return false;
    RECT r; GetClientRect(w, &r);
    float W = (float)(r.right - r.left), H = (float)(r.bottom - r.top);
    if (W <= 0 || H <= 0) return false;
    if (W / H >= 16.0f / 9.0f) { float uw = H * 16.0f / 9.0f; x = (p.x - (W - uw) / 2) / uw; y = p.y / H; }
    else { float uh = W * 9.0f / 16.0f; x = p.x / W; y = (p.y - (H - uh) / 2) / uh; }
    return true;
}

bool CopyText(const std::string& t) {
    if (!OpenClipboard(nullptr)) return false;
    EmptyClipboard();
    std::wstring w = Widen(t);
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t));
    if (g) { memcpy(GlobalLock(g), w.c_str(), (w.size() + 1) * sizeof(wchar_t)); GlobalUnlock(g); SetClipboardData(CF_UNICODETEXT, g); }
    CloseClipboard();
    return g != nullptr;
}

// this frame's mouse
struct Mouse { bool have = false; float x = -1, y = -1; bool click = false, used = false, down = false; } M;
bool g_mouseWasDown = true;

bool Hot(float x0, float y0, float x1, float y1) { return M.have && M.x >= x0 && M.x <= x1 && M.y >= y0 && M.y <= y1; }
bool Clicked(float x0, float y0, float x1, float y1) { if (M.click && !M.used && Hot(x0, y0, x1, y1)) { M.used = true; return true; } return false; }

bool Button(const std::string& label, float x0, float y0, float x1, float y1, unsigned long base = C_BTN, unsigned long tc = C_TEXT, float fs = 0.017f, bool enabled = true) {
    bool hot = enabled && Hot(x0, y0, x1, y1);
    Rect(x0, y0, x1, y1, hot ? C_BTN_HOT : base);
    if (hot) Rect(x0, y0, x0 + 0.003f, y1, C_ACCENT);
    Text(label, (x0 + x1) / 2, y0 + (y1 - y0 - fs) / 2 - 0.002f, fs, enabled ? tc : C_MUTED, FONT_BOLD, 1);
    return enabled && Clicked(x0, y0, x1, y1);
}

// the mouse cursor: a small arrow (a quad with two corners together makes a triangle)
void DrawCursor() {
    if (!M.have) return;
    const float ax = 0.0105f, ay = 0.026f;
    SPluginQuad_t c{};
    c.m_aafPos[0][0] = M.x; c.m_aafPos[0][1] = M.y;
    c.m_aafPos[1][0] = M.x; c.m_aafPos[1][1] = M.y + ay;
    c.m_aafPos[2][0] = M.x + ax; c.m_aafPos[2][1] = M.y + ay * 0.72f;
    c.m_aafPos[3][0] = M.x; c.m_aafPos[3][1] = M.y;
    c.m_ulColor = RGBA(255, 255, 255);
    g_quads.push_back(c);
}

std::string g_note; DWORD g_noteUntil = 0;
void Note(const std::string& n) { g_note = n; g_noteUntil = GetTickCount() + 2500; }

const char* SettingLabel(const std::string& k) { int i = DefIndex(k.c_str()); return i >= 0 ? g_defs[i].label : nullptr; }

ServerInfo Srv() { std::lock_guard<std::mutex> lk(g_srvLock); return g_srv; }
Session Sess() { std::lock_guard<std::mutex> lk(g_sessionLock); return g_session; }

// ---- the "this server forces..." pop-up
void BuildPopup() {
    DWORD until = g_popupUntil;
    if (!until || (int)(GetTickCount() - until) >= 0) return;
    ServerInfo r = Srv();
    if (r.forced.empty()) return;
    const float X0 = 0.29f, X1 = 0.71f, Y0 = 0.05f, PAD = 0.014f, FS = 0.018f, FS_S = 0.015f;
    size_t first = g_quads.size();
    float y = Y0 + PAD;
    Text("Server settings", X0 + PAD + 0.006f, y, 0.024f, C_TEXT, FONT_BOLD);
    y += 0.036f;
    Text(Cut(r.server.empty() ? std::string("This server") : r.server, 40) + " forces these MXB Plugin settings while you're here:", X0 + PAD + 0.006f, y, FS_S, C_MUTED);
    y += 0.030f;
    for (auto& kv : r.forced) {
        const char* label = SettingLabel(kv.first);
        Text(label ? label : kv.first, X0 + PAD + 0.016f, y, FS, C_TEXT);
        Text(kv.second == "on" ? "On" : "Off", X1 - PAD - 0.006f, y, FS, kv.second == "on" ? C_GOOD : C_ACCENT, FONT_BOLD, 2);
        y += 0.030f;
    }
    for (auto& l : Wrap(r.message, 80, 2)) { Text(l, X0 + PAD + 0.006f, y + 0.004f, FS_S, C_TEXT); y += 0.024f; }
    int left = (int)((until - GetTickCount()) / 1000) + 1;
    Text("Locked in your MXB menu while you're on this server. Click to close (" + std::to_string(left) + ")", X0 + PAD + 0.006f, y + 0.006f, FS_S * 0.9f, C_MUTED);
    y += 0.032f + PAD * 0.5f;
    SPluginQuad_t bg{}, bar{};
    float pts[4][2] = { {X0, Y0}, {X0, y}, {X1, y}, {X1, Y0} };
    memcpy(bg.m_aafPos, pts, sizeof(pts)); bg.m_ulColor = C_PANEL;
    float pb[4][2] = { {X0, Y0}, {X0, y}, {X0 + 0.005f, y}, {X0 + 0.005f, Y0} };
    memcpy(bar.m_aafPos, pb, sizeof(pb)); bar.m_ulColor = C_ACCENT;
    g_quads.insert(g_quads.begin() + first, bar);
    g_quads.insert(g_quads.begin() + first, bg);
    if (Clicked(X0, Y0, X1, y)) g_popupUntil = 0;
}

// ---- kick / ban notices: full screen; warnings: a banner
bool BuildNotice() {
    Notice n; { std::lock_guard<std::mutex> lk(g_stateLock); n = g_notice; }
    DWORD now = GetTickCount();
    if (!n.id || !n.until) { g_blockKeys = false; return false; }
    if (n.kind == "warn") {
        g_blockKeys = false;
        if ((int)(now - n.until) >= 0) return false;
        const float X0 = 0.25f, X1 = 0.75f, Y0 = 0.04f, Y1 = 0.145f;
        Rect(X0, Y0, X1, Y1, C_PANEL);
        Rect(X0, Y0, X0 + 0.006f, Y1, C_WARN);
        Text("Warning" + (n.by.empty() ? std::string() : " from " + Cut(n.by, 40)), X0 + 0.022f, Y0 + 0.014f, 0.022f, C_WARN, FONT_BOLD);
        if (!n.expires.empty()) Text(n.expires, X1 - 0.016f, Y0 + 0.017f, 0.016f, C_MUTED, FONT_REGULAR, 2);
        Text(Cut(n.reason.empty() ? "No reason given" : n.reason, 90), X0 + 0.022f, Y0 + 0.055f, 0.018f, C_TEXT);
        return false;
    }
    // full screen until the server removes us (it waits n.secs), plus a little in case it's slow
    if ((int)(now - (n.until + 800)) >= 0) { g_blockKeys = false; return false; }   // the timer bar ran out: gone
    bool block;
    { ServerInfo s = Srv(); block = s.block; }
    g_blockKeys = block;
    g_menuOpen = false; g_capture = CAP_NONE;
    Rect(-1.0f, -0.1f, 2.0f, 1.1f, RGBA(0, 0, 0, 255));   // the whole screen solid black
    const float X0 = 0.22f, X1 = 0.78f;
    bool kick = n.kind == "kick";
    unsigned long col = kick ? C_WARN : C_BAD;
    float y = 0.24f;
    Rect(X0, y, X1, y + 0.006f, col);
    y += 0.04f;
    std::string title = kick ? "You have been kicked" : n.kind == "banned" ? "You are banned from this server" : "You have been banned";
    Text(title, 0.5f, y, 0.044f, col, FONT_BOLD, 1);
    y += 0.07f;
    if (!n.server.empty()) { Text(Cut(n.server, 70), 0.5f, y, 0.020f, C_MUTED, FONT_REGULAR, 1); y += 0.05f; }
    auto row = [&](const char* k, const std::string& v) {
        Text(k, X0 + 0.05f, y, 0.021f, C_MUTED);
        auto lines = Wrap(v.empty() ? "-" : v, 60, 3);
        for (auto& l : lines) { Text(l, X0 + 0.17f, y, 0.021f, C_TEXT, FONT_BOLD); y += 0.034f; }
        y += 0.008f;
    };
    row("By", n.by.empty() ? "an admin" : n.by);
    row("Reason", n.reason.empty() ? "No reason given" : n.reason);
    if (!kick) row("Expires", n.expires.empty() ? "?" : n.expires);
    y += 0.03f;
    int left = (int)(((int)(n.until - now) + 999) / 1000);
    Text(left > 0 ? "Leaving the server in " + std::to_string(left) + " s" : "Leaving the server...", 0.5f, y, 0.022f, C_TEXT, FONT_BOLD, 1);
    y += 0.045f;
    if (block) Text("Your controls are locked while this shows.", 0.5f, y, 0.016f, C_MUTED, FONT_REGULAR, 1);
    Rect(X0, 0.78f, X1, 0.786f, col);
    return true;
}

void BuildJoinHint() {
    DWORD from = g_hintFrom; if (!from) return;
    DWORD now = GetTickCount();
    if ((int)(now - from) < 0) return;
    if (now - from > 7000) { g_hintFrom = 0; return; }
    if (g_menuOpen || !Setting("join_hint")) return;
    std::string t = "Press " + KeyName(g_menuVk) + " for the MXB menu";
    Rect(0.39f, 0.88f, 0.61f, 0.925f, C_PANEL);
    Rect(0.39f, 0.88f, 0.393f, 0.925f, C_ACCENT);
    Text(t, 0.5f, 0.892f, 0.018f, C_TEXT, FONT_BOLD, 1);
}

// ---- the menu: a sidebar with pages, cards and tiles
enum Page { P_HOME, P_PLAYERS, P_SERVER, P_WIDGETS, P_DISCORD, P_SETTINGS, P_ADMIN, P_COUNT, P_RIDING = P_COUNT, P_MESSAGES, P_GCOUNT };   // the classic menu has the first P_COUNT
int g_page = P_HOME;
int g_selNum = -1; std::string g_selName;
int g_reasonSel = -1;           // index into reasons; -2 = typed reason
std::string g_armed; DWORD g_armedAt = 0;   // an action clicked once, waiting for the confirm click
int g_listPage = 0;
DWORD g_cardAsked = 0, g_myCardAsked = 0;

const float MX0 = 0.16f, MX1 = 0.84f, MY0 = 0.07f, MY1 = 0.93f, HEAD = 0.085f, SIDE = 0.135f;
const float CX0 = MX0 + SIDE + 0.016f, CX1 = MX1 - 0.016f, CY0 = MY0 + HEAD + 0.018f;
const float FS = 0.017f, FS_S = 0.0138f, FS_L = 0.024f;
const unsigned long C_BG = RGBA(13, 15, 20, 246), C_SIDE = RGBA(19, 22, 29, 252), C_CARD = RGBA(24, 28, 37, 252), C_CARD2 = RGBA(31, 36, 47, 255),
    C_BLUE = RGBA(88, 166, 255), C_ACCENT_DIM = RGBA(232, 93, 4, 60);

// text cut to fit a width (the fonts average about half their size per character)
void TextW(const std::string& t, float x, float y, float size, unsigned long c, float width, int font = FONT_REGULAR, int justify = 0) {
    size_t n = (size_t)std::max(3.0f, width / (size * 0.36f));
    Text(Cut(t, n), x, y, size, c, font, justify);
}
float TextWidth(const std::string& t, float size) { return (float)t.size() * size * 0.36f; }

// a card: background, optional title; returns where its content starts
float CardBox(float x0, float y0, float x1, float y1, const char* title = nullptr, unsigned long accent = 0) {
    Rect(x0, y0, x1, y1, C_CARD);
    if (accent) Rect(x0, y0, x1, y0 + 0.003f, accent);
    if (!title) return y0 + 0.014f;
    Text(Upper(title), x0 + 0.012f, y0 + 0.012f, FS_S * 0.92f, C_MUTED, FONT_BOLD);
    return y0 + 0.042f;
}

// a stat tile: small label, big value
void Tile(float x0, float y0, float x1, float y1, const std::string& label, const std::string& value, unsigned long vc = C_TEXT) {
    Rect(x0, y0, x1, y1, C_CARD);
    Rect(x0, y0, x0 + 0.003f, y1, vc == C_TEXT ? C_LINE : vc);
    Text(Upper(label), x0 + 0.012f, y0 + 0.011f, FS_S * 0.85f, C_MUTED, FONT_BOLD);
    TextW(value.empty() ? "-" : value, x0 + 0.012f, y0 + 0.034f, FS * 1.05f, vc, x1 - x0 - 0.02f, FONT_BOLD);
}

// a small coloured label
float Chip(const std::string& t, float x, float y, unsigned long c, unsigned long bg = C_CARD2) {
    float w = TextWidth(t, FS_S * 0.9f) + 0.016f;
    Rect(x, y, x + w, y + 0.026f, bg);
    Text(t, x + w / 2, y + 0.005f, FS_S * 0.9f, c, FONT_BOLD, 1);
    return w;
}

void Dot(float x, float y, unsigned long c) { Rect(x, y, x + 0.006f, y + 0.0107f, c); }

// a box you can click and type in
void Field(int which, const std::string& shown, const char* placeholder, float x0, float y0, float x1, float y1) {
    bool focused = g_capture == which;
    Rect(x0, y0, x1, y1, focused ? RGBA(30, 34, 44, 255) : C_FIELD);
    Rect(x0, y1 - 0.003f, x1, y1, focused ? C_ACCENT : C_LINE);
    bool blink = (GetTickCount() / 500) % 2 == 0;
    float ty = y0 + (y1 - y0 - FS) / 2 - 0.002f;
    if (shown.empty() && !focused) TextW(placeholder, x0 + 0.01f, ty, FS, C_MUTED, x1 - x0 - 0.02f);
    else TextW(shown + (focused && blink ? "|" : ""), x0 + 0.01f, ty, FS, C_TEXT, x1 - x0 - 0.02f);
    if (Clicked(x0, y0, x1, y1) && g_capture != which) { g_capture = which; g_submit = false; Log("typing in a box (%d)", which); }
}

std::string InfoGet(const char* k) { std::lock_guard<std::mutex> lk(g_stateLock); return Get(g_info, k); }
bool HaveInfo() { std::lock_guard<std::mutex> lk(g_stateLock); return g_infoAt != 0; }
std::string Token() { std::lock_guard<std::mutex> lk(g_stateLock); return g_admin.token; }

std::string PlayersText() {
    std::string p = InfoGet("players"), m = InfoGet("max");
    if (p.empty()) return "";
    return p + (m.empty() ? "" : " / " + m);
}

void AskCard(int num, const std::string& name) {
    { std::lock_guard<std::mutex> lk(g_stateLock); if (g_card.num != num || g_card.name != name) { g_card = Card(); g_card.num = num; g_card.name = name; } g_card.loading = true; }
    Ask("card", {{"num", std::to_string(num)}, {"name", name}, {"token", Token()}});
    g_cardAsked = GetTickCount();
}

void Select(int num, const std::string& name) {
    if (num == g_selNum && name == g_selName) return;
    g_selNum = num; g_selName = name; g_armed.clear();
    AskCard(num, name);
}

// the online list (Players and Admin pages); click to select
void PlayerList(float x0, float y0, float x1, float y1) {
    std::vector<PlayerRow> rows; DWORD at;
    { std::lock_guard<std::mutex> lk(g_stateLock); rows = g_players; at = g_playersAt; }
    std::string me = Sess().rider;
    float y = CardBox(x0, y0, x1, y1, ("Online now (" + std::to_string(rows.size()) + ")").c_str(), C_ACCENT);
    const float rh = 0.040f;
    int per = std::max(1, (int)((y1 - y - 0.05f) / (rh + 0.004f)));
    int pages = std::max(1, (int)((rows.size() + per - 1) / per));
    if (g_listPage >= pages) g_listPage = pages - 1;
    if (rows.empty()) Text(at ? "Nobody online." : "Loading...", x0 + 0.012f, y + 0.006f, FS_S, C_MUTED);
    for (int i = 0; i < per; i++) {
        size_t idx = (size_t)(g_listPage * per + i);
        if (idx >= rows.size()) break;
        auto& p = rows[idx];
        float ry = y + i * (rh + 0.004f);
        bool sel = p.num == g_selNum && p.name == g_selName;
        bool hot = Hot(x0 + 0.008f, ry, x1 - 0.008f, ry + rh);
        Rect(x0 + 0.008f, ry, x1 - 0.008f, ry + rh, sel ? C_SEL : hot ? C_BTN_HOT : C_CARD2);
        if (sel) Rect(x0 + 0.008f, ry, x0 + 0.011f, ry + rh, C_ACCENT);
        Text("#" + std::to_string(p.num), x0 + 0.032f, ry + 0.011f, FS_S, sel ? C_ACCENT : C_MUTED, FONT_BOLD, 1);
        TextW(p.name, x0 + 0.054f, ry + 0.010f, FS, p.spec ? C_MUTED : C_TEXT, x1 - x0 - 0.115f + 0.04f, p.name == me ? FONT_BOLD : FONT_REGULAR);
        Text(p.spec ? "spec" : std::to_string(p.mins) + "m", x1 - 0.016f, ry + 0.012f, FS_S * 0.9f, C_MUTED, FONT_REGULAR, 2);
        if (p.plugin) Dot(x0 + 0.013f, ry + 0.015f, C_ACCENT);
        if (Clicked(x0 + 0.008f, ry, x1 - 0.008f, ry + rh)) Select(p.num, p.name);
    }
    if (pages > 1) {
        float by = y1 - 0.042f;
        if (Button("<", x0 + 0.01f, by, x0 + 0.045f, by + 0.03f, C_BTN, C_TEXT, 0.015f, g_listPage > 0)) g_listPage--;
        Text(std::to_string(g_listPage + 1) + " / " + std::to_string(pages), (x0 + x1) / 2, by + 0.007f, FS_S, C_MUTED, FONT_REGULAR, 1);
        if (Button(">", x1 - 0.045f, by, x1 - 0.01f, by + 0.03f, C_BTN, C_TEXT, 0.015f, g_listPage < pages - 1)) g_listPage++;
    } else Text("Orange mark: has the MXB plugin", x0 + 0.012f, y1 - 0.03f, FS_S * 0.85f, C_MUTED);
}

// admin actions on the selected player (click twice: the first click asks to confirm)
void ActionButtons(float x0, float y, float x1, const std::string& reason, bool can) {
    struct Act { const char* id; const char* label; unsigned long c; } acts[] = {
        {"warn", "Warn", C_WARN}, {"kick", "Kick", C_WARN}, {"ban1h", "Ban 1h", C_BAD}, {"ban1d", "Ban 1d", C_BAD}, {"ban7d", "Ban 7d", C_BAD}, {"banperm", "Ban forever", C_BAD} };
    DWORD now = GetTickCount();
    if (!g_armed.empty() && now - g_armedAt > 4000) g_armed.clear();
    float gap = 0.005f, bw = (x1 - x0 - 5 * gap) / 6;
    for (int i = 0; i < 6; i++) {
        float bx = x0 + i * (bw + gap);
        bool armed = g_armed == acts[i].id;
        if (Button(armed ? "Sure?" : acts[i].label, bx, y, bx + bw, y + 0.042f, armed ? RGBA(70, 30, 30, 255) : C_BTN, can ? acts[i].c : C_MUTED, 0.0135f, can)) {
            if (!armed) { g_armed = acts[i].id; g_armedAt = now; }
            else {
                g_armed.clear();
                Ask("act", {{"token", Token()}, {"action", acts[i].id}, {"num", std::to_string(g_selNum)}, {"name", g_selName}, {"reason", reason}});
                Log("admin: %s #%d %s (%s)", acts[i].id, g_selNum, g_selName.c_str(), reason.c_str());
                std::lock_guard<std::mutex> lk(g_stateLock); AdminMsg("Sending...", false);
            }
        }
    }
}

std::string CurrentReason() {
    ServerInfo srv = Srv();
    std::string typed; { std::lock_guard<std::mutex> lk(g_typeLock); typed = g_typeReason; }
    return g_reasonSel >= 0 && g_reasonSel < (int)srv.reasons.size() ? srv.reasons[g_reasonSel] : g_reasonSel == -2 ? Trim(typed) : "";
}

// reporting a rider to the server's admins (players without an admin login)
bool g_reportOpen = false; int g_reportSel = -1; int g_reportFor = -1;
void ReportBox(const Card& c, float x, float ay, float x1, float y1) {
    static const char* reasons[] = {"Cheating", "Wrong way", "Wrecking", "Blocking", "Chat abuse", "Other"};
    static const char* full[] = {"Cheating", "Riding the wrong way", "Crashing into others on purpose", "Blocking", "Abuse in the chat", "Other"};
    if (g_reportFor != c.num) { g_reportOpen = false; g_reportSel = -1; g_reportFor = c.num; }
    AdminState a; { std::lock_guard<std::mutex> lk(g_stateLock); a = g_admin; }
    bool msg = !a.msg.empty() && GetTickCount() - a.msgAt < 8000;
    if (!g_reportOpen) {
        Text("Something wrong? Tell the server's admins.", x, ay + 0.002f, FS_S, C_MUTED);
        if (Button("Report player", x, ay + 0.03f, x + 0.15f, ay + 0.068f, RGBA(70, 30, 30, 255), C_TEXT, 0.015f)) { g_reportOpen = true; g_reportSel = -1; }
        if (msg) TextW(a.msg, x + 0.16f, ay + 0.04f, FS_S * 0.9f, a.msgBad ? C_BAD : C_GOOD, x1 - x - 0.16f, FONT_BOLD);
        return;
    }
    float cx = x, cy = ay - 0.004f;
    for (int i = 0; i < 6; i++) {
        float w = TextWidth(reasons[i], 0.0135f) + 0.02f;
        if (cx + w > x1) { cx = x; cy += 0.034f; }
        bool sel = g_reportSel == i;
        if (Button(reasons[i], cx, cy, cx + w, cy + 0.03f, sel ? C_SEL : C_BTN, sel ? C_ACCENT : C_TEXT, 0.0135f)) g_reportSel = i;
        cx += w + 0.005f;
    }
    float by = y1 - 0.042f;
    if (Button("Send report", x, by, x + 0.12f, by + 0.032f, RGBA(90, 35, 35, 255), C_TEXT, 0.014f, g_reportSel >= 0)) {
        Ask("report", {{"num", std::to_string(c.num)}, {"name", c.name}, {"reason", full[g_reportSel]}});
        Log("report: #%d %s (%s)", c.num, c.name.c_str(), full[g_reportSel]);
        { std::lock_guard<std::mutex> lk(g_stateLock); AdminMsg("Sending...", false); }
        g_reportOpen = false;
    }
    if (Button("Cancel", x + 0.125f, by, x + 0.2f, by + 0.032f, C_BTN, C_MUTED, 0.014f)) g_reportOpen = false;
}

// a player card (yours on Home, anyone's on Players)
void DrawCard(const Card& c, float x0, float y0, float x1, float y1, bool actions) {
    CardBox(x0, y0, x1, y1, nullptr, c.you ? C_ACCENT : C_BLUE);
    float x = x0 + 0.016f, y = y0 + 0.018f;
    if (c.num < 0 && c.name.empty()) { Text("Pick a player to see their card.", x, y + 0.01f, FS, C_MUTED); return; }
    // avatar: the first letter in a square
    std::string initial = c.name.empty() ? "?" : Upper(c.name.substr(0, 1));
    Rect(x, y, x + 0.05f, y + 0.089f, c.you ? C_ACCENT_DIM : RGBA(40, 70, 110, 120));
    Text(initial, x + 0.025f, y + 0.022f, 0.040f, c.you ? C_ACCENT : C_BLUE, FONT_BOLD, 1);
    TextW(c.name, x + 0.064f, y + 0.002f, FS_L, C_TEXT, x1 - x - 0.08f, FONT_BOLD);
    float cx = x + 0.064f, cy = y + 0.044f;
    if (c.num > 0) cx += Chip("#" + std::to_string(c.num), cx, cy, C_TEXT) + 0.006f;
    if (c.you) cx += Chip("You", cx, cy, C_ACCENT) + 0.006f;
    if (c.plugin) cx += Chip("MXB plugin", cx, cy, C_GOOD) + 0.006f;
    if (c.admin) cx += Chip("Admin view", cx, cy, C_WARN) + 0.006f;
    y += 0.105f;
    if (!c.error.empty()) { Text(c.error, x, y, FS_S, C_BAD); return; }
    if (c.rows.empty()) { Text(c.loading ? "Loading..." : "-", x, y, FS_S, C_MUTED); return; }
    float labelW = 0.095f;
    for (auto& r : c.rows) {
        if (y > y1 - (actions ? 0.12f : 0.04f)) break;
        Text(r.first, x, y, FS_S, C_MUTED);
        auto lines = Wrap(r.second, (size_t)((x1 - x - labelW - 0.02f) / (FS_S * 0.36f)), 2);
        for (auto& l : lines) { Text(l, x + labelW, y, FS_S, C_TEXT); y += 0.025f; }
        y += 0.004f;
    }
    if (!c.history.empty() && y < y1 - (actions ? 0.17f : 0.08f)) {
        y += 0.006f;
        Text("RECENT", x, y, FS_S * 0.85f, C_MUTED, FONT_BOLD); y += 0.024f;
        for (auto& h : c.history) {
            if (y > y1 - (actions ? 0.12f : 0.035f)) break;
            std::vector<std::string> p; size_t p0 = 0;
            for (;;) { size_t b = h.find('|', p0); p.push_back(h.substr(p0, b == std::string::npos ? std::string::npos : b - p0)); if (b == std::string::npos) break; p0 = b + 1; }
            while (p.size() < 4) p.push_back("");
            unsigned long col = p[1].rfind("ban", 0) == 0 ? C_BAD : p[1] == "kick" || p[1] == "warn" ? C_WARN : C_MUTED;
            Text(p[0], x, y, FS_S * 0.9f, C_MUTED);
            Text(p[1], x + 0.04f, y, FS_S * 0.9f, col, FONT_BOLD);
            TextW(p[2].empty() ? "no reason" : p[2], x + 0.095f, y, FS_S * 0.9f, C_TEXT, x1 - x - 0.11f);
            y += 0.024f;
        }
    }
    if (actions && !c.you) {
        bool admin = !Token().empty();
        float ay = y1 - 0.105f;
        Rect(x0 + 0.012f, ay - 0.008f, x1 - 0.012f, ay - 0.0068f, C_LINE);
        if (!admin) { ReportBox(c, x, ay, x1 - 0.016f, y1); return; }
        std::string reason = CurrentReason();
        TextW("Reason: " + (reason.empty() ? std::string("none (pick one on the Admin page)") : reason), x, ay, FS_S, reason.empty() ? C_MUTED : C_TEXT, x1 - x0 - 0.03f);
        bool online = false;
        { std::lock_guard<std::mutex> lk(g_stateLock); for (auto& p : g_players) if (p.num == g_selNum && p.name == g_selName) online = true; }
        ActionButtons(x0 + 0.012f, ay + 0.03f, x1 - 0.012f, reason, online);
        AdminState a; { std::lock_guard<std::mutex> lk(g_stateLock); a = g_admin; }
        if (!a.msg.empty() && GetTickCount() - a.msgAt < 8000) TextW(a.msg, x, y1 - 0.024f, FS_S * 0.9f, a.msgBad ? C_BAD : C_GOOD, x1 - x0 - 0.03f, FONT_BOLD);
    }
}

void PageHome() {
    Session s = Sess(); ServerInfo srv = Srv();
    float y = CY0;
    Text("Hey, " + (s.rider.empty() ? std::string("rider") : s.rider), CX0, y, 0.030f, C_TEXT, FONT_BOLD);
    y += 0.044f;
    std::string sub = s.online ? (srv.server.empty() ? s.server : srv.server) + "  -  " + s.track : "Testing offline  -  " + s.track;
    TextW(sub, CX0, y, FS, C_MUTED, CX1 - CX0);
    y += 0.040f;
    // tiles
    float gap = 0.008f, tw = (CX1 - CX0 - 3 * gap) / 4, th = 0.072f;
    bool info = srv.mxb && HaveInfo();
    if (info) {
        std::string sess = InfoGet("session");
        Tile(CX0, y, CX0 + tw, y + th, "Players", PlayersText(), C_GOOD);
        Tile(CX0 + (tw + gap), y, CX0 + 2 * tw + gap, y + th, "Session", sess.empty() ? "Waiting" : sess, C_BLUE);
        Tile(CX0 + 2 * (tw + gap), y, CX0 + 3 * tw + 2 * gap, y + th, "Track", InfoGet("track"));
        Tile(CX0 + 3 * (tw + gap), y, CX1, y + th, "Server uptime", InfoGet("uptime"));
    } else {
        SYSTEMTIME t; GetLocalTime(&t); char clk[16]; sprintf_s(clk, "%02d:%02d", t.wHour, t.wMinute);
        Tile(CX0, y, CX0 + tw, y + th, "Bike", s.bike);
        Tile(CX0 + (tw + gap), y, CX0 + 2 * tw + gap, y + th, "Track", s.track);
        Tile(CX0 + 2 * (tw + gap), y, CX0 + 3 * tw + 2 * gap, y + th, "Mode", s.online ? "Online" : "Offline");
        Tile(CX0 + 3 * (tw + gap), y, CX1, y + th, "Time", clk);
    }
    y += th + 0.014f;
    // your card + quick actions
    float mid = CX0 + (CX1 - CX0) * 0.58f;
    Card mine; { std::lock_guard<std::mutex> lk(g_stateLock); mine = g_myCard; }
    if (srv.mxb) {
        if (!g_myCardAsked || GetTickCount() - g_myCardAsked > 15000) { Ask("card", {{"num", "me"}, {"token", Token()}}); g_myCardAsked = GetTickCount(); }
        if (mine.name.empty()) { mine.name = s.rider; mine.you = true; mine.loading = true; }
        DrawCard(mine, CX0, y, mid - 0.006f, MY1 - 0.02f, false);
    } else {
        float cy = CardBox(CX0, y, mid - 0.006f, MY1 - 0.02f, "You", C_ACCENT);
        auto row = [&](const char* k, const std::string& v) { Text(k, CX0 + 0.014f, cy, FS_S, C_MUTED); TextW(v.empty() ? "-" : v, CX0 + 0.1f, cy, FS_S, C_TEXT, mid - CX0 - 0.12f); cy += 0.03f; };
        row("Rider", s.rider); row("Bike", s.bike); row("Track", s.track); row("GUID", s.guid);
        cy += 0.01f;
        std::string t = !s.online ? "Join a server running the MXB Server Manager for your player card, server stats, notices and admin tools."
            : srv.gaveUp ? "This server doesn't run the MXB Server Manager, so there's no player card here."
            : "Asking the server...";
        for (auto& l : Wrap(t, 52, 3)) { Text(l, CX0 + 0.014f, cy, FS_S, C_MUTED); cy += 0.025f; }
    }
    float qy = CardBox(mid + 0.006f, y, CX1, MY1 - 0.02f, "Quick actions");
    float bx0 = mid + 0.018f, bx1 = CX1 - 0.012f, bh = 0.042f;
    if (Button("Copy my GUID", bx0, qy, bx1, qy + bh)) Note(s.guid.empty() ? "No GUID yet" : CopyText(s.guid) ? "GUID copied" : "Could not copy");
    qy += bh + 0.008f;
    std::string code = LinkCode(s.guid);
    if (Button("Copy Discord link command", bx0, qy, bx1, qy + bh, C_BTN, C_TEXT, 0.017f, !code.empty())) Note(CopyText("/link code:" + code) ? "Command copied: paste it in the server's Discord" : "Could not copy");
    qy += bh + 0.008f;
    if (Button("Who's online", bx0, qy, bx1, qy + bh, C_BTN, C_TEXT, 0.017f, srv.mxb)) g_page = P_PLAYERS;
    qy += bh + 0.008f;
    if (Button("Server info", bx0, qy, bx1, qy + bh, C_BTN, C_TEXT, 0.017f, s.online)) g_page = P_SERVER;
    qy += bh + 0.008f;
    if (!srv.forced.empty() && Button("This server's forced settings", bx0, qy, bx1, qy + bh)) { g_menuOpen = false; g_popupUntil = GetTickCount() + 15000; }
    // this session's riding
    Ride r; { std::lock_guard<std::mutex> lk(g_rideLock); r = g_ride; }
    float sy = MY1 - 0.02f - 0.092f;
    Rect(bx0, sy - 0.008f, bx1, sy - 0.0068f, C_LINE);
    Text("THIS SESSION", bx0, sy, FS_S * 0.85f, C_MUTED, FONT_BOLD);
    sy += 0.024f;
    float cw = (bx1 - bx0) / 3;
    const std::pair<const char*, std::string> st[3] = {
        {"Laps", std::to_string(r.laps)}, {"Best lap", FmtLap(r.bestLap)},
        {"Top speed", r.topSpeed > 0 ? std::to_string((int)(r.topSpeed * (g_wMph ? 2.23694f : 3.6f) + 0.5f)) + (g_wMph ? " mph" : " km/h") : "-"} };
    for (int i = 0; i < 3; i++) {
        Text(st[i].first, bx0 + i * cw, sy, FS_S * 0.85f, C_MUTED);
        TextW(st[i].second, bx0 + i * cw, sy + 0.022f, FS, i == 1 && r.bestLap > 0 ? C_GOOD : C_TEXT, cw - 0.006f, FONT_BOLD);
    }
}

void PagePlayers() {
    ServerInfo srv = Srv();
    if (!srv.mxb) {
        CardBox(CX0, CY0, CX1, CY0 + 0.12f, "Players");
        Text(Sess().online ? (srv.gaveUp ? "This server doesn't run the MXB Server Manager, so it can't share its players." : "Asking the server...") : "Join a server to see who's on it.", CX0 + 0.014f, CY0 + 0.05f, FS_S, C_MUTED);
        return;
    }
    float split = CX0 + (CX1 - CX0) * 0.42f;
    PlayerList(CX0, CY0, split - 0.006f, MY1 - 0.02f);
    Card c; { std::lock_guard<std::mutex> lk(g_stateLock); c = g_card; }
    if (g_selNum >= 0 && GetTickCount() - g_cardAsked > 6000) AskCard(g_selNum, g_selName);
    DrawCard(c, split + 0.006f, CY0, CX1, MY1 - 0.02f, true);
}

void PageServer() {
    Session s = Sess(); ServerInfo srv = Srv();
    float y = CY0;
    if (!s.online) { CardBox(CX0, y, CX1, y + 0.1f, "Server"); Text("You're not on a server.", CX0 + 0.014f, y + 0.05f, FS_S, C_MUTED); return; }
    TextW(srv.server.empty() ? s.server : srv.server, CX0, y, 0.028f, C_TEXT, CX1 - CX0, FONT_BOLD);
    y += 0.044f;
    if (!srv.mxb) {
        std::string t = srv.gaveUp ? "This server doesn't run the MXB Server Manager (or its relay is off), so it shares nothing here. Your own settings apply."
                                   : "Asking the server...";
        for (auto& l : Wrap(t, 90, 3)) { Text(l, CX0, y, FS_S, C_MUTED); y += 0.026f; }
        return;
    }
    float cx = CX0;
    bool running = InfoGet("running") != "0";
    cx += Chip(running ? "Online" : "Server stopped", cx, y, running ? C_GOOD : C_BAD) + 0.006f;
    cx += Chip("MXB Server Manager " + srv.manager, cx, y, C_ACCENT) + 0.006f;
    std::string pp = InfoGet("plugin_players");
    if (!pp.empty()) cx += Chip(pp + " with the plugin", cx, y, C_MUTED) + 0.006f;
    y += 0.040f;
    float gap = 0.008f, tw = (CX1 - CX0 - 3 * gap) / 4, th = 0.068f;
    std::string spec = InfoGet("spectators");
    const std::pair<std::string, std::string> tiles[8] = {
        {"Players", PlayersText() + (spec.empty() || spec == "0" ? "" : " +" + spec)}, {"Session", InfoGet("session").empty() ? "Waiting" : InfoGet("session")},
        {"Track", InfoGet("track")}, {"Uptime", InfoGet("uptime")},
        {"Race", InfoGet("race")}, {"Practice", InfoGet("practice")}, {"Warmup", InfoGet("warmup")}, {"Weather", InfoGet("weather")} };
    for (int i = 0; i < 8; i++) {
        float tx = CX0 + (i % 4) * (tw + gap), ty = y + (i / 4) * (th + gap);
        Tile(tx, ty, tx + tw, ty + th, tiles[i].first, tiles[i].second, i == 0 ? C_GOOD : i == 1 ? C_BLUE : C_TEXT);
    }
    y += 2 * (th + gap) + 0.006f;
    float mid = CX0 + (CX1 - CX0) / 2;
    // join card
    float jy = CardBox(CX0, y, mid - 0.004f, MY1 - 0.02f, "Join and community");
    std::string addr = InfoGet("address"), discord = InfoGet("discord");
    Text("Address", CX0 + 0.014f, jy, FS_S, C_MUTED);
    TextW(addr.empty() ? "-" : addr, CX0 + 0.014f, jy + 0.024f, FS, C_TEXT, mid - CX0 - 0.12f, FONT_BOLD);
    if (!addr.empty() && Button("Copy", mid - 0.085f, jy + 0.012f, mid - 0.016f, jy + 0.048f, C_BTN, C_TEXT, 0.015f)) Note(CopyText(addr) ? "Address copied" : "Could not copy");
    jy += 0.065f;
    Text("Discord", CX0 + 0.014f, jy, FS_S, C_MUTED);
    TextW(discord.empty() ? "-" : discord, CX0 + 0.014f, jy + 0.024f, FS, C_TEXT, mid - CX0 - 0.12f, FONT_BOLD);
    if (!discord.empty() && Button("Copy", mid - 0.085f, jy + 0.012f, mid - 0.016f, jy + 0.048f, C_BTN, C_TEXT, 0.015f)) Note(CopyText(discord) ? "Discord invite copied" : "Could not copy");
    jy += 0.07f;
    std::string wl = InfoGet("warn_limit");
    Text(std::string("Notices ") + (srv.notices ? "on" : "off") + "  -  In-game admin " + (srv.admin ? "on" : "off") + (wl.empty() ? "" : "  -  " + wl + " warnings = punishment"), CX0 + 0.014f, jy, FS_S * 0.92f, C_MUTED);
    // rules card
    float ry = CardBox(mid + 0.004f, y, CX1, MY1 - 0.02f, "Forced on this server");
    if (srv.forced.empty()) { Text("Nothing: your own settings apply.", mid + 0.018f, ry, FS_S, C_MUTED); ry += 0.03f; }
    for (auto& kv : srv.forced) {
        const char* label = SettingLabel(kv.first);
        TextW(label ? label : kv.first, mid + 0.018f, ry, FS_S, C_TEXT, CX1 - mid - 0.08f);
        Text(kv.second == "on" ? "On" : "Off", CX1 - 0.014f, ry, FS_S, kv.second == "on" ? C_GOOD : C_ACCENT, FONT_BOLD, 2);
        ry += 0.028f;
    }
    if (!srv.message.empty()) { ry += 0.008f; for (auto& l : Wrap(srv.message, (size_t)((CX1 - mid - 0.03f) / (FS_S * 0.36f)), 4)) { Text(l, mid + 0.018f, ry, FS_S, C_MUTED); ry += 0.024f; } }
}

void PageDiscord() {
    Session s = Sess();
    std::string code = LinkCode(s.guid);
    float y = CardBox(CX0, CY0, CX1, MY1 - 0.02f, "Link your Discord account", C_BLUE);
    float x = CX0 + 0.016f;
    if (code.empty()) { Text("Your GUID isn't known yet. Join a track first.", x, y + 0.01f, FS, C_MUTED); return; }
    Text("Your link code", x, y + 0.006f, FS_S, C_MUTED);
    y += 0.034f;
    Rect(x, y, CX1 - 0.016f, y + 0.095f, C_FIELD);
    Rect(x, y, x + 0.004f, y + 0.095f, C_BLUE);
    std::string l1 = code, l2;
    if (code.size() > 40) { size_t cut = code.find('-', code.size() / 2); if (cut != std::string::npos) { l1 = code.substr(0, cut + 1); l2 = code.substr(cut + 1); } }
    float mx = (CX0 + CX1) / 2;
    Text(l1, mx, y + 0.014f, 0.025f, C_BLUE, FONT_BOLD, 1);
    if (!l2.empty()) Text(l2, mx, y + 0.052f, 0.025f, C_BLUE, FONT_BOLD, 1);
    y += 0.112f;
    if (Button("Copy code", x, y, x + 0.15f, y + 0.046f)) Note(CopyText(code) ? "Code copied" : "Could not copy");
    if (Button("Copy /link command", x + 0.16f, y, x + 0.36f, y + 0.046f, RGBA(30, 50, 80, 255))) Note(CopyText("/link code:" + code) ? "Command copied: paste it in the server's Discord" : "Could not copy");
    y += 0.075f;
    const char* steps[] = { "1   Copy the /link command above.",
                            "2   In the server's Discord, paste it in any channel and send it.",
                            "3   Join the server (or stay on it): that confirms it's really you.",
                            "" ,
                            "Works on servers whose Discord uses the MXB Server Manager bot.",
                            "Only server admins can remove a link." };
    for (auto st : steps) { if (*st) Text(st, x, y, FS_S, st[0] >= '1' && st[0] <= '3' ? C_TEXT : C_MUTED); y += 0.03f; }
}

void PageSettings() {
    ServerInfo srv = Srv();
    std::string who = srv.server.empty() ? std::string("this server") : Cut(srv.server, 30);
    float y = CardBox(CX0, CY0, CX1, MY1 - 0.02f, "Your settings", C_ACCENT);
    float x = CX0 + 0.016f, bx1 = CX1 - 0.016f;
    auto sep = [&]() { Rect(x, y - 0.008f, bx1, y - 0.0068f, C_LINE); };
    // menu key
    Text("Menu key", x, y, FS, C_TEXT, FONT_BOLD);
    Text("Click to change. Pick a key the game doesn't use.", x, y + 0.026f, FS_S, C_MUTED);
    int vk = g_menuVk;
    if (Button(KeyName(vk), bx1 - 0.11f, y, bx1, y + 0.042f)) { int nk = vk >= VK_F12 ? VK_F1 : vk + 1; SaveMenuKey(nk); }
    y += 0.066f;
    for (int i = 0; i < NDEFS; i++) {
        sep();
        Source src; bool on = Setting(g_defs[i].key, &src);
        Text(g_defs[i].label, x, y, FS, C_TEXT, FONT_BOLD);
        TextW(g_defs[i].help, x, y + 0.026f, FS_S, C_MUTED, bx1 - x - 0.14f);
        bool locked = src == SRC_SERVER;
        if (locked) Text("Locked: forced by " + who, x, y + 0.047f, FS_S * 0.9f, C_ACCENT);
        else Text(src == SRC_PLAYER ? "Your choice" : src == SRC_HOST ? "This PC's default (MXB Server Manager)" : "Default", x, y + 0.047f, FS_S * 0.9f, C_MUTED);
        if (Button(locked ? (on ? "On (locked)" : "Off (locked)") : on ? "On" : "Off", bx1 - 0.11f, y + 0.004f, bx1, y + 0.046f,
                   on ? RGBA(26, 60, 45, 250) : C_BTN, on ? C_GOOD : C_TEXT, 0.016f, !locked))
            SaveSetting(g_defs[i].key, on ? 0 : 1);
        y += 0.074f;
    }
    sep();
    if (Button("Reset all to defaults", x, y, x + 0.19f, y + 0.040f)) {
        for (int i = 0; i < NDEFS; i++) WritePrivateProfileStringW(g_defs[i].sec, g_defs[i].ini, nullptr, PlayerIni().c_str());
        WritePrivateProfileStringW(L"menu", L"key", nullptr, PlayerIni().c_str());
        LoadPrefs(); Note("Back to the defaults"); Log("settings reset to defaults");
    }
    TextW("Saved on this PC. Servers can lock some while you're on them.", x + 0.2f, y + 0.012f, FS_S * 0.9f, C_MUTED, bx1 - x - 0.2f);
}

void PageAdmin() {
    Session s = Sess(); ServerInfo srv = Srv();
    float y = CY0;
    auto box = [&](const std::string& t) {
        float by = CardBox(CX0, y, CX1, y + 0.15f, "Admin", C_WARN);
        for (auto& l : Wrap(t, 90, 4)) { Text(l, CX0 + 0.016f, by, FS_S, C_MUTED); by += 0.026f; }
    };
    if (!s.online) { box("Join a server running the MXB Server Manager to use the admin tools."); return; }
    if (!srv.mxb) { box(srv.gaveUp ? "This server doesn't run the MXB Server Manager, so there are no in-game admin tools here." : "Asking the server..."); return; }
    if (!srv.admin) { box("This server has no in-game admin password. The host can set one in the MXB Server Manager: Settings > In-game Plugin."); return; }
    AdminState a; { std::lock_guard<std::mutex> lk(g_stateLock); a = g_admin; }
    DWORD now = GetTickCount();
    if (a.token.empty()) {
        float x0 = CX0 + (CX1 - CX0) * 0.15f, x1 = CX1 - (CX1 - CX0) * 0.15f;
        float by = CardBox(x0, y + 0.03f, x1, y + 0.37f, nullptr, C_WARN);
        Text("Admin login", (x0 + x1) / 2, by + 0.01f, 0.028f, C_TEXT, FONT_BOLD, 1);
        by += 0.055f;
        for (auto& l : Wrap("Type this server's in-game admin password. It never leaves your PC: only a one-time proof of it is sent.", 64, 3)) { Text(l, (x0 + x1) / 2, by, FS_S, C_MUTED, FONT_REGULAR, 1); by += 0.025f; }
        by += 0.02f;
        std::string pw; { std::lock_guard<std::mutex> lk(g_typeLock); pw = g_typePw; }
        std::string dots; for (size_t i = 0, n = 0; i < pw.size(); i++) if (((unsigned char)pw[i] & 0xC0) != 0x80 && n++ < 40) dots += "*";
        Field(CAP_PASSWORD, dots, "Click here, then type the password", x0 + 0.03f, by, x1 - 0.03f, by + 0.05f);
        by += 0.064f;
        bool submit = g_capture == CAP_PASSWORD && g_submit.exchange(false);
        if ((Button(a.loggingIn ? "Checking..." : "Log in", x0 + 0.03f, by, x1 - 0.03f, by + 0.05f, RGBA(90, 45, 15, 255), C_TEXT, 0.019f, !a.loggingIn) || submit) && !a.loggingIn) {
            std::string typed; { std::lock_guard<std::mutex> lk(g_typeLock); typed = g_typePw; if (!g_typePw.empty()) SecureZeroMemory(&g_typePw[0], g_typePw.size()); g_typePw.clear(); }
            if (typed.empty()) { std::lock_guard<std::mutex> lk(g_stateLock); AdminMsg("Type the password first.", true); }
            else {
                { std::lock_guard<std::mutex> lk(g_stateLock); g_pendingPw = typed; g_admin.loggingIn = true; AdminMsg("Checking...", false); }
                SecureZeroMemory(&typed[0], typed.size());
                g_capture = CAP_NONE;
                Ask("login1");
            }
        }
        by += 0.068f;
        if (!a.msg.empty() && now - a.msgAt < 8000) Text(a.msg, (x0 + x1) / 2, by, FS_S, a.msgBad ? C_BAD : C_GOOD, FONT_BOLD, 1);
        if (g_capture == CAP_PASSWORD) Text("Typing goes to the box, not the game. Enter logs in, Esc stops typing.", (x0 + x1) / 2, y + 0.39f, FS_S * 0.9f, C_MUTED, FONT_REGULAR, 1);
        return;
    }
    // logged in: list | reason + actions
    float split = CX0 + (CX1 - CX0) * 0.40f;
    PlayerList(CX0, y, split - 0.006f, MY1 - 0.02f);
    float x0 = split + 0.006f, x = x0 + 0.016f;
    float ry = CardBox(x0, y, CX1, MY1 - 0.02f, "Moderate", C_WARN);
    if (Button("Log out", CX1 - 0.09f, y + 0.008f, CX1 - 0.012f, y + 0.036f, C_BTN, C_MUTED, 0.013f)) {
        std::lock_guard<std::mutex> lk(g_stateLock); g_admin.token.clear(); AdminMsg("Logged out.", false); return;
    }
    bool selOnline = false;
    { std::lock_guard<std::mutex> lk(g_stateLock); for (auto& p : g_players) if (p.num == g_selNum && p.name == g_selName) selOnline = true; }
    Text("Player", x, ry, FS_S, C_MUTED);
    TextW(selOnline ? "#" + std::to_string(g_selNum) + "  " + g_selName : g_selNum >= 0 ? "That player left" : "Pick one from the list", x + 0.06f, ry - 0.002f, FS, selOnline ? C_TEXT : C_MUTED, CX1 - x - 0.08f, FONT_BOLD);
    ry += 0.036f;
    Text("Reason", x, ry, FS_S, C_MUTED);
    ry += 0.026f;
    float cx = x;
    for (size_t i = 0; i < srv.reasons.size(); i++) {
        std::string r = Cut(srv.reasons[i], 34);
        float w = TextWidth(r, 0.0135f) + 0.02f;
        if (cx + w > CX1 - 0.012f) { cx = x; ry += 0.036f; }
        bool sel = g_reasonSel == (int)i;
        if (Button(r, cx, ry, cx + w, ry + 0.03f, sel ? C_SEL : C_BTN, sel ? C_ACCENT : C_TEXT, 0.0135f)) { g_reasonSel = (int)i; g_capture = CAP_NONE; }
        cx += w + 0.006f;
    }
    ry += 0.04f;
    std::string typedReason; { std::lock_guard<std::mutex> lk(g_typeLock); typedReason = g_typeReason; }
    Field(CAP_REASON, typedReason, "Or click here and type a reason", x, ry, CX1 - 0.012f, ry + 0.042f);
    if (g_capture == CAP_REASON) { g_reasonSel = -2; g_submit = false; }
    ry += 0.058f;
    std::string reason = CurrentReason();
    ActionButtons(x, ry, CX1 - 0.012f, reason, selOnline);
    ry += 0.056f;
    TextW(selOnline ? "Reason: " + (reason.empty() ? std::string("none") : reason) : "Pick a player, a reason, then an action.", x, ry, FS_S * 0.92f, selOnline && !reason.empty() ? C_TEXT : C_MUTED, CX1 - x - 0.01f);
    ry += 0.03f;
    if (!a.msg.empty() && now - a.msgAt < 8000) TextW(a.msg, x, ry, FS_S, a.msgBad ? C_BAD : C_GOOD, CX1 - x - 0.01f, FONT_BOLD);
    ry += 0.04f;
    // a message to everyone in the server chat
    float sy = std::max(ry, MY1 - 0.175f);
    Rect(x, sy - 0.01f, CX1 - 0.012f, sy - 0.0088f, C_LINE);
    Text("Message to everyone (server chat)", x, sy, FS_S, C_MUTED);
    sy += 0.024f;
    std::string typedSay; { std::lock_guard<std::mutex> lk(g_typeLock); typedSay = g_typeSay; }
    Field(CAP_SAY, typedSay, "Click here and type a message", x, sy, CX1 - 0.1f, sy + 0.042f);
    bool enter = g_capture == CAP_SAY && g_submit.exchange(false);
    if ((Button("Send", CX1 - 0.092f, sy, CX1 - 0.012f, sy + 0.042f, RGBA(90, 45, 15, 255), C_TEXT, 0.015f, !Trim(typedSay).empty()) || enter) && !Trim(typedSay).empty()) {
        Ask("say", {{"token", Token()}, {"text", Trim(typedSay)}});
        Log("admin: server message (%d chars)", (int)typedSay.size());
        { std::lock_guard<std::mutex> lk(g_typeLock); g_typeSay.clear(); }
        { std::lock_guard<std::mutex> lk(g_stateLock); AdminMsg("Sending...", false); }
    }
    Text("Every action shows in the manager's Events and the bans log, with your name.", x, MY1 - 0.05f, FS_S * 0.85f, C_MUTED);
}

// ---------------------------------------------------------------- on-track widgets: each can be turned on, moved and resized
enum WidgetId { W_SERVER, W_SPEED, W_LAPS, W_STANDINGS, W_INPUTS, W_MAP, W_DELTA, W_GAPS, W_SESSION, W_LAPCHART, W_TELEM, W_PERF, W_COUNT };
struct WidgetDef { const char* id; const char* name; const char* help; bool on; float x, y, w, h; };
WidgetDef g_wdefs[W_COUNT] = {   // not const: the telemetry widget's height follows its rows
    {"server", "Server", "Server name, track, players and session.", true, 0.788f, 0.012f, 0.20f, 0.082f},
    {"speed", "Speed and gear", "Speed, gear and an RPM bar.", true, 0.425f, 0.875f, 0.15f, 0.105f},
    {"laps", "Lap timer", "This lap, last lap, best lap and split deltas.", true, 0.012f, 0.012f, 0.17f, 0.128f},
    {"standings", "Standings", "Positions and gaps in races, best laps in practice.", true, 0.012f, 0.30f, 0.19f, 0.236f},
    {"inputs", "Inputs", "Throttle, brakes, clutch and steering.", false, 0.592f, 0.875f, 0.12f, 0.105f},
    {"map", "Track map", "The track from above with every rider on it.", false, 0.838f, 0.60f, 0.15f, 0.26f},
    {"delta", "Live delta", "Ahead or behind your best lap of this session, as you ride.", false, 0.40f, 0.012f, 0.20f, 0.052f},
    {"gaps", "Gaps", "The riders just ahead of and behind you, and the gap to each.", false, 0.012f, 0.56f, 0.17f, 0.078f},
    {"session", "Session timer", "Time or laps left in this session.", false, 0.61f, 0.012f, 0.13f, 0.058f},
    {"lapchart", "Lap history", "A chart of your last laps, best in green.", false, 0.012f, 0.66f, 0.17f, 0.10f},
    {"telemetry", "Bike telemetry", "Inputs, RPM, suspension, temperatures, lean and more: you pick the rows.", false, 0.80f, 0.47f, 0.17f, 0.20f},
    {"pc", "PC performance", "FPS, frame time, ping, CPU, GPU and memory: you pick the rows.", false, 0.80f, 0.20f, 0.17f, 0.20f},
};
// telemetry widget rows (player.ini [widgets] telemetry_rows = bits, telemetry_graph = 0/1); server widget rows (server_rows = bits)
enum TelemRow { TR_THROTTLE, TR_FBRAKE, TR_RBRAKE, TR_CLUTCH, TR_STEER, TR_RPM, TR_GEAR, TR_SUSPF, TR_SUSPR, TR_ENGT, TR_WATERT, TR_FUEL, TR_LEAN, TR_PITCH, TR_GFORCE, TR_COUNT };
const char* const g_telemNames[TR_COUNT] = { "Throttle", "Front brake", "Rear brake", "Clutch", "Steering", "RPM", "Gear", "Front suspension", "Rear suspension", "Engine temp", "Water temp", "Fuel", "Lean angle", "Wheelie / pitch", "G-force" };
int g_wTelem = (1 << TR_THROTTLE) | (1 << TR_FBRAKE) | (1 << TR_RBRAKE) | (1 << TR_CLUTCH) | (1 << TR_RPM) | (1 << TR_SUSPF) | (1 << TR_SUSPR);
bool g_wTelemGraph = true;
enum ServerRow { SR_TRACK, SR_SESSION, SR_RIDERS, SR_STAFF, SR_YOU, SR_WEATHER, SR_COUNT };
const char* const g_serverRowNames[SR_COUNT] = { "Track", "Session and time left", "Riders online", "Staff online", "Your position and best lap", "Weather and air temperature" };
enum PerfRow { PR_FPS, PR_FRAMETIME, PR_LOW1, PR_PING, PR_CPUGAME, PR_CPUALL, PR_GPU, PR_VRAM, PR_RAMGAME, PR_RAMALL, PR_CLOCK, PR_COUNT };
const char* const g_perfNames[PR_COUNT] = { "FPS", "Frame time", "1% low FPS", "Ping", "CPU (game)", "CPU (whole PC)", "GPU load", "Video memory", "RAM (game)", "RAM (whole PC)", "Clock" };
int g_wPerf = (1 << PR_FPS) | (1 << PR_FRAMETIME) | (1 << PR_LOW1) | (1 << PR_PING) | (1 << PR_CPUGAME) | (1 << PR_GPU) | (1 << PR_RAMGAME);
bool g_wPerfGraph = true;
int g_wServerRows = (1 << SR_TRACK) | (1 << SR_SESSION) | (1 << SR_RIDERS) | (1 << SR_STAFF) | (1 << SR_YOU);
int Bits(int v) { int n = 0; while (v) { n += v & 1; v >>= 1; } return n; }
void SizeTelem() { int n = Bits(g_wTelem & ((1 << TR_COUNT) - 1)); g_wdefs[W_TELEM].h = 0.034f + (g_wTelemGraph ? 0.058f : 0) + n * 0.0205f + 0.006f; }
void SizePerf() { int n = Bits(g_wPerf & ((1 << PR_COUNT) - 1)); g_wdefs[W_PERF].h = 0.034f + (g_wPerfGraph ? 0.058f : 0) + n * 0.0205f + 0.006f; }
void SizeServer() { int n = Bits(g_wServerRows & ((1 << SR_COUNT) - 1)); g_wdefs[W_SERVER].h = 0.040f + n * 0.0215f + 0.008f; }
struct WidgetState { bool on; float x, y, s; };
std::mutex g_wLock;
WidgetState g_w[W_COUNT];
const float W_MIN = 0.6f, W_MAX = 2.2f;

void ClampWidget(int i, WidgetState& w) {
    w.s = std::min(W_MAX, std::max(W_MIN, w.s));
    float ww = g_wdefs[i].w * w.s, hh = g_wdefs[i].h * w.s;
    w.x = std::min(1.0f - ww, std::max(0.0f, w.x));
    w.y = std::min(1.0f - hh, std::max(0.0f, w.y));
}

void LoadWidgets() {
    std::wstring f = PlayerIni();
    std::lock_guard<std::mutex> lk(g_wLock);
    for (int i = 0; i < W_COUNT; i++) {
        auto& d = g_wdefs[i];
        WidgetState w{d.on, d.x, d.y, 1.0f};
        std::wstring v = IniGet(f, L"widgets", Widen(d.id).c_str(), L"");
        if (!v.empty()) {
            int on = 1; float x = w.x, y = w.y, s = 1;
            if (swscanf_s(v.c_str(), L"%d,%f,%f,%f", &on, &x, &y, &s) >= 1) { w.on = on != 0; w.x = x; w.y = y; w.s = s; }
        } else if (i == W_SERVER) {           // 1.1.0 kept the server widget under [hud]
            int old = IniBool(f, L"hud", L"widget"); if (old >= 0) w.on = old == 1;
            int corner = _wtoi(IniGet(f, L"hud", L"corner", L"1").c_str()) & 3;
            w.x = (corner & 1) ? 1.0f - 0.012f - d.w : 0.012f; w.y = (corner & 2) ? 1.0f - 0.012f - d.h : 0.012f;
        }
        ClampWidget(i, w);
        g_w[i] = w;
    }
    int clock = IniBool(f, L"widgets", L"clock"); if (clock < 0) clock = IniBool(f, L"hud", L"clock");
    g_wClock = clock != 0;
    g_wMph = IniGet(f, L"widgets", L"units", L"kmh") == L"mph";
    g_wAlpha = std::min(2, std::max(0, _wtoi(IniGet(f, L"widgets", L"background", L"1").c_str())));
    { std::wstring v = IniGet(f, L"widgets", L"telemetry_rows", L""); if (!v.empty()) g_wTelem = _wtoi(v.c_str()); }
    g_wTelemGraph = IniGet(f, L"widgets", L"telemetry_graph", L"1") != L"0";
    { std::wstring v = IniGet(f, L"widgets", L"server_rows", L""); if (!v.empty()) g_wServerRows = _wtoi(v.c_str()); }
    { std::wstring v = IniGet(f, L"widgets", L"pc_rows", L""); if (!v.empty()) g_wPerf = _wtoi(v.c_str()); }
    g_wPerfGraph = IniGet(f, L"widgets", L"pc_graph", L"1") != L"0";
    SizeTelem(); SizeServer(); SizePerf();
}

void SaveWidgets() {
    std::wstring f = PlayerIni();
    std::lock_guard<std::mutex> lk(g_wLock);
    for (int i = 0; i < W_COUNT; i++) {
        wchar_t b[96]; swprintf_s(b, L"%d,%.4f,%.4f,%.3f", g_w[i].on ? 1 : 0, g_w[i].x, g_w[i].y, g_w[i].s);
        WritePrivateProfileStringW(L"widgets", Widen(g_wdefs[i].id).c_str(), b, f.c_str());
    }
    WritePrivateProfileStringW(L"widgets", L"clock", g_wClock ? L"1" : L"0", f.c_str());
    WritePrivateProfileStringW(L"widgets", L"units", g_wMph ? L"mph" : L"kmh", f.c_str());
    WritePrivateProfileStringW(L"widgets", L"background", std::to_wstring(g_wAlpha).c_str(), f.c_str());
    WritePrivateProfileStringW(L"widgets", L"telemetry_rows", std::to_wstring(g_wTelem).c_str(), f.c_str());
    WritePrivateProfileStringW(L"widgets", L"telemetry_graph", g_wTelemGraph ? L"1" : L"0", f.c_str());
    WritePrivateProfileStringW(L"widgets", L"server_rows", std::to_wstring(g_wServerRows).c_str(), f.c_str());
    WritePrivateProfileStringW(L"widgets", L"pc_rows", std::to_wstring(g_wPerf).c_str(), f.c_str());
    WritePrivateProfileStringW(L"widgets", L"pc_graph", g_wPerfGraph ? L"1" : L"0", f.c_str());
}

void ResetWidgets(bool alsoOnOff) {
    { std::lock_guard<std::mutex> lk(g_wLock);
      for (int i = 0; i < W_COUNT; i++) { bool on = g_w[i].on; g_w[i] = {alsoOnOff ? g_wdefs[i].on : on, g_wdefs[i].x, g_wdefs[i].y, 1.0f}; } }
    SaveWidgets();
}

// drawing inside a widget: positions and sizes are in the widget's own units, times its scale
struct WBox {
    float x, y, s;
    void R(float a, float b, float c, float d, unsigned long col) const { Rect(x + a * s, y + b * s, x + c * s, y + d * s, col); }
    void T(const std::string& t, float a, float b, float size, unsigned long col, int font = FONT_REGULAR, int just = 0) const { Text(t, x + a * s, y + b * s, size * s, col, font, just); }
    void TW(const std::string& t, float a, float b, float size, unsigned long col, float w, int font = FONT_REGULAR, int just = 0) const { TextW(t, x + a * s, y + b * s, size * s, col, w * s, font, just); }
};
unsigned long WBg() { int a = g_wAlpha == 0 ? 140 : g_wAlpha == 2 ? 245 : 205; return RGBA(13, 15, 20, a); }
void WFrame(const WBox& b, float w, float h, unsigned long accent) { b.R(0, 0, w, h, WBg()); b.R(0, 0, 0.003f, h, accent); }

bool WServer(const WBox& b, bool preview) {
    Session s = Sess(); ServerInfo srv = Srv();
    bool info = srv.mxb && HaveInfo();
    const float W = 0.20f, H = 0.082f;
    WFrame(b, W, H, srv.mxb ? C_ACCENT : C_LINE);
    std::string name = s.online ? (srv.server.empty() ? s.server : srv.server) : preview && s.track.empty() ? "Server name" : "Testing";
    b.TW(name, 0.012f, 0.008f, 0.0155f, C_TEXT, W - (g_wClock ? 0.07f : 0.02f), FONT_BOLD);
    if (g_wClock) { SYSTEMTIME t; GetLocalTime(&t); char clk[16]; sprintf_s(clk, "%02d:%02d", t.wHour, t.wMinute); b.T(clk, W - 0.01f, 0.008f, 0.0155f, C_MUTED, FONT_BOLD, 2); }
    b.TW(info && !InfoGet("track").empty() ? InfoGet("track") : s.track.empty() ? "Track" : s.track, 0.012f, 0.032f, 0.0125f, C_MUTED, W - 0.02f);
    std::string line;
    if (info) {
        std::string pt = PlayersText(), sess = InfoGet("session");
        line = (pt.empty() ? "" : pt + " players") + (sess.empty() ? "" : "  -  " + sess);
        b.R(0.012f, 0.057f, 0.018f, 0.0677f, InfoGet("running") == "0" ? C_BAD : C_GOOD);
    } else {
        Ride r; { std::lock_guard<std::mutex> lk(g_rideLock); r = g_ride; }
        line = r.laps ? std::to_string(r.laps) + " laps  -  best " + FmtLap(r.bestLap) : s.online ? "" : "Offline";
    }
    b.TW(line, info ? 0.024f : 0.012f, 0.054f, 0.0125f, C_TEXT, W - 0.035f);
    return true;
}

bool WSpeed(const WBox& b, bool preview) {
    Ride r; { std::lock_guard<std::mutex> lk(g_rideLock); r = g_ride; }
    if (!r.have && !preview) return false;
    if (!r.have) { r.speed = 18.6f; r.gear = 3; r.rpm = 9200; r.maxRpm = 13000; }
    const float W = 0.15f, H = 0.105f;
    WFrame(b, W, H, C_ACCENT);
    float v = r.speed * (g_wMph ? 2.23694f : 3.6f);
    b.T(std::to_string((int)(v + 0.5f)), 0.056f, 0.006f, 0.050f, C_TEXT, FONT_BOLD, 1);
    b.T(g_wMph ? "MPH" : "KM/H", 0.056f, 0.060f, 0.0115f, C_MUTED, FONT_BOLD, 1);
    b.R(0.104f, 0.010f, 0.142f, 0.072f, C_CARD2);
    b.T(r.gear <= 0 ? "N" : std::to_string(r.gear), 0.123f, 0.016f, 0.040f, C_ACCENT, FONT_BOLD, 1);
    int maxR = r.maxRpm > 0 ? r.maxRpm : 14000;
    float f = std::min(1.0f, std::max(0.0f, (float)r.rpm / maxR));
    int shift = r.shiftRpm > 0 ? r.shiftRpm : (int)(maxR * 0.9f);
    unsigned long c = r.rpm >= shift ? C_BAD : f > 0.75f ? C_WARN : C_GOOD;
    b.R(0.008f, 0.082f, W - 0.008f, 0.095f, C_FIELD);
    if (f > 0) b.R(0.008f, 0.082f, 0.008f + (W - 0.016f) * f, 0.095f, c);
    b.T(std::to_string(r.rpm), W - 0.008f, 0.062f, 0.0105f, C_MUTED, FONT_REGULAR, 2);
    return true;
}

bool WLaps(const WBox& b, bool preview) {
    Ride r; { std::lock_guard<std::mutex> lk(g_rideLock); r = g_ride; }
    if (!r.have && !preview) return false;
    if (!r.have) { r.lastLap = 112300; r.bestLap = 110950; r.lapStartT = 0; r.time = 47.2f; r.laps = 3; }
    const float W = 0.17f, H = 0.128f;
    WFrame(b, W, H, C_BLUE);
    bool out = r.lapStartT < 0;
    b.T(out ? "OUT LAP" : "LAP " + std::to_string(r.laps + 1), 0.012f, 0.008f, 0.0125f, C_MUTED, FONT_BOLD);
    {   // position in the race, when there's a classification
        std::string rider = Sess().rider;
        std::lock_guard<std::mutex> lk(g_raceLock);
        int me = MyRaceNum(g_race, rider);
        for (size_t i = 0; i < g_race.order.size(); i++)
            if (g_race.order[i].num == me) { b.T("P" + std::to_string(i + 1) + " / " + std::to_string(g_race.order.size()), W - 0.01f, 0.008f, 0.0125f, C_TEXT, FONT_BOLD, 2); break; }
    }
    int cur = out ? -1 : (int)((r.time - r.lapStartT) * 1000);
    DWORD now = GetTickCount();
    bool showLast = r.lapAt && now - r.lapAt < 5000;   // just finished a lap: show it for a few seconds
    std::string big = showLast ? FmtLap(r.lastLap) : out ? "-:--.---" : FmtLap(cur);
    unsigned long bc = showLast ? (r.lastInvalid ? C_BAD : r.lastLap == r.bestLap ? C_GOOD : C_TEXT) : C_TEXT;
    b.T(big, 0.012f, 0.026f, 0.034f, bc, FONT_BOLD);
    if (r.splitIdx >= 0 && now - r.splitAt < 4000 && r.bestLap > 0) {
        float w = 0.056f;
        b.R(W - 0.01f - w, 0.032f, W - 0.01f, 0.058f, r.splitDiff <= 0 ? RGBA(26, 70, 50, 255) : RGBA(80, 30, 30, 255));
        b.T(FmtLap(r.splitDiff, true), W - 0.01f - w / 2, 0.036f, 0.0135f, r.splitDiff <= 0 ? C_GOOD : C_BAD, FONT_BOLD, 1);
    }
    b.T("Last", 0.012f, 0.074f, 0.0125f, C_MUTED);
    b.T(FmtLap(r.lastLap) + (r.lastInvalid ? "  invalid" : ""), 0.055f, 0.073f, 0.0135f, r.lastInvalid ? C_BAD : C_TEXT, FONT_BOLD);
    b.T("Best", 0.012f, 0.098f, 0.0125f, C_MUTED);
    b.T(FmtLap(r.bestLap), 0.055f, 0.097f, 0.0135f, r.bestLap > 0 ? C_GOOD : C_TEXT, FONT_BOLD);
    if (r.lastLap > 0 && r.bestLap > 0 && !r.lastInvalid) {
        int d = r.lastLap == r.bestLap && r.prevBest > 0 ? r.lastLap - r.prevBest : r.lastLap - r.bestLap;
        if (d != 0) b.T(FmtLap(d, true), W - 0.01f, 0.073f, 0.0125f, d < 0 ? C_GOOD : C_BAD, FONT_BOLD, 2);
    }
    return true;
}

bool WStandings(const WBox& b, bool preview) {
    RaceData rd; { std::lock_guard<std::mutex> lk(g_raceLock); rd.entries = g_race.entries; rd.order = g_race.order; rd.session = g_race.session; rd.sessionLaps = g_race.sessionLaps; }
    if (rd.order.empty() && !preview) return false;
    const float W = 0.19f, ROW = 0.024f, TOP = 0.032f; const int ROWS = 8;
    const float H = TOP + ROWS * ROW + 0.012f;
    WFrame(b, W, H, C_GOOD);
    std::string me = Sess().rider;
    if (rd.order.empty()) {   // preview with nothing yet
        b.T("STANDINGS", 0.012f, 0.009f, 0.0125f, C_MUTED, FONT_BOLD);
        b.TW("Shows during online sessions.", 0.012f, TOP + 0.004f, 0.0125f, C_MUTED, W - 0.02f);
        return true;
    }
    bool race = RaceSessionKind(rd.session);
    b.T(Upper(SessionName(rd.session)), 0.012f, 0.009f, 0.0125f, C_MUTED, FONT_BOLD);
    if (rd.sessionLaps > 0 && race) { int l = rd.order[0].laps; b.T("Lap " + std::to_string(std::min(l + 1, rd.sessionLaps)) + "/" + std::to_string(rd.sessionLaps), W - 0.01f, 0.009f, 0.0125f, C_TEXT, FONT_BOLD, 2); }
    int myNum = MyRaceNum(rd, me), myIdx = -1;
    for (size_t i = 0; i < rd.order.size(); i++) if (rd.order[i].num == myNum) myIdx = (int)i;
    std::vector<int> show;
    for (int i = 0; i < (int)rd.order.size() && (int)show.size() < ROWS; i++) show.push_back(i);
    if (myIdx >= ROWS) { show.resize(ROWS - 1); show.push_back(myIdx); }
    float y = TOP;
    for (int i : show) {
        auto& s = rd.order[i];
        bool mine = s.num == myNum;
        if (mine) b.R(0.004f, y - 0.002f, W - 0.004f, y + ROW - 0.002f, C_SEL);
        b.T(std::to_string(i + 1), 0.020f, y + 0.002f, 0.0125f, mine ? C_ACCENT : C_MUTED, FONT_BOLD, 1);
        b.T(std::to_string(s.num), 0.045f, y + 0.002f, 0.0115f, C_MUTED, FONT_REGULAR, 1);
        b.TW(EntryName(rd, s.num), 0.062f, y + 0.002f, 0.0125f, s.state ? C_MUTED : C_TEXT, W - 0.13f, mine ? FONT_BOLD : FONT_REGULAR);
        std::string right; unsigned long rc = C_MUTED;
        if (s.state == 1) right = "DNS"; else if (s.state == 3) right = "DNF"; else if (s.state == 4) right = "DSQ";
        else if (race) {
            if (i == 0) { right = std::to_string(s.laps) + (s.laps == 1 ? " lap" : " laps"); rc = C_TEXT; }
            else right = s.gapLaps > 0 ? "+" + std::to_string(s.gapLaps) + (s.gapLaps == 1 ? " lap" : " laps") : FmtLap(s.gap, true);
        } else { right = s.best > 0 ? FmtLap(s.best) : "-"; rc = i == 0 && s.best > 0 ? C_GOOD : C_TEXT; }
        if (s.pit) right = "PIT";
        b.T(right, W - 0.01f, y + 0.002f, 0.0118f, rc, FONT_BOLD, 2);
        y += ROW;
    }
    return true;
}

bool WInputs(const WBox& b, bool preview) {
    Ride r; { std::lock_guard<std::mutex> lk(g_rideLock); r = g_ride; }
    if (!r.have && !preview) return false;
    if (!r.have) { r.throttle = 0.7f; r.fbrake = 0.1f; r.rbrake = 0.3f; r.clutch = 0; r.steer = -6; }
    const float W = 0.12f, H = 0.105f;
    WFrame(b, W, H, C_LINE);
    struct Row { const char* l; float v; unsigned long c; } rows[] = { {"THR", r.throttle, C_GOOD}, {"FBR", r.fbrake, C_BAD}, {"RBR", r.rbrake, RGBA(240, 130, 82)}, {"CLU", r.clutch, C_BLUE} };
    float y = 0.008f;
    for (auto& row : rows) {
        b.T(row.l, 0.010f, y, 0.0105f, C_MUTED, FONT_BOLD);
        b.R(0.036f, y + 0.002f, W - 0.008f, y + 0.0135f, C_FIELD);
        float f = std::min(1.0f, std::max(0.0f, row.v));
        if (f > 0) b.R(0.036f, y + 0.002f, 0.036f + (W - 0.044f) * f, y + 0.0135f, row.c);
        y += 0.020f;
    }
    // steering: a centre line and a marker (the game gives degrees; about 30 is full lock)
    float mid = (0.036f + W - 0.008f) / 2, half = (W - 0.044f) / 2;
    b.T("STR", 0.010f, y, 0.0105f, C_MUTED, FONT_BOLD);
    b.R(0.036f, y + 0.002f, W - 0.008f, y + 0.0135f, C_FIELD);
    b.R(mid - 0.0008f, y + 0.001f, mid + 0.0008f, y + 0.0145f, C_LINE);
    float st = std::min(1.0f, std::max(-1.0f, r.steer / 30.0f));
    float px = mid + st * half;
    b.R(px - 0.003f, y + 0.002f, px + 0.003f, y + 0.0135f, C_TEXT);
    return true;
}

bool WMap(const WBox& b, bool preview) {
    std::vector<std::pair<float, float>> pts; std::vector<RiderDot> dots; RaceData rd; bool loop;
    { std::lock_guard<std::mutex> lk(g_raceLock); loop = !g_race.track.empty(); pts = loop ? g_race.track : g_race.path; if (GetTickCount() - g_race.dotsAt < 3000) dots = g_race.dots; rd.entries = g_race.entries; }
    Ride r; { std::lock_guard<std::mutex> lk(g_rideLock); r = g_ride; }
    if (pts.size() < 8 && !preview) return false;
    const float W = 0.15f, H = 0.26f;
    WFrame(b, W, H, C_BLUE);
    b.T("TRACK", 0.012f, 0.008f, 0.0115f, C_MUTED, FONT_BOLD);
    if (pts.size() < 8) { b.TW("Draws itself as you ride.", 0.012f, 0.03f, 0.0115f, C_MUTED, W - 0.02f); return true; }
    float minX = 1e9f, maxX = -1e9f, minZ = 1e9f, maxZ = -1e9f;
    for (auto& p : pts) { minX = std::min(minX, p.first); maxX = std::max(maxX, p.first); minZ = std::min(minZ, p.second); maxZ = std::max(maxZ, p.second); }
    const float PAD = 0.012f, AX = 9.0f / 16.0f;            // one x unit is 16/9 as wide as a y unit
    float aw = (W - 2 * PAD) / AX, ah = H - 0.03f - PAD;        // the usable area, in y units
    float k = std::min(aw / std::max(1.0f, maxX - minX), ah / std::max(1.0f, maxZ - minZ));
    float ox = PAD + (aw - (maxX - minX) * k) / 2 * AX, oy = 0.026f + (ah - (maxZ - minZ) * k) / 2;
    auto P = [&](float x, float z, float& sx, float& sy) { sx = ox + (x - minX) * k * AX; sy = oy + (maxZ - z) * k; };
    size_t step = std::max<size_t>(1, pts.size() / 300);
    const float th = 0.0022f;
    for (size_t i = 0; i + 1 < pts.size(); i += step) {
        size_t j = std::min(pts.size() - 1, i + step);
        float x0, y0, x1, y1; P(pts[i].first, pts[i].second, x0, y0); P(pts[j].first, pts[j].second, x1, y1);
        float dx = (x1 - x0) / AX, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy);
        if (len <= 0) continue;
        float nx = -dy / len * th * AX, ny = dx / len * th;
        SPluginQuad_t q{};
        q.m_aafPos[0][0] = b.x + (x0 + nx) * b.s; q.m_aafPos[0][1] = b.y + (y0 + ny) * b.s;
        q.m_aafPos[1][0] = b.x + (x0 - nx) * b.s; q.m_aafPos[1][1] = b.y + (y0 - ny) * b.s;
        q.m_aafPos[2][0] = b.x + (x1 - nx) * b.s; q.m_aafPos[2][1] = b.y + (y1 - ny) * b.s;
        q.m_aafPos[3][0] = b.x + (x1 + nx) * b.s; q.m_aafPos[3][1] = b.y + (y1 + ny) * b.s;
        q.m_ulColor = RGBA(150, 158, 175, 230);
        g_quads.push_back(q);
    }
    int me = MyRaceNum(rd, Sess().rider);
    auto dot = [&](float x, float z, float sz, unsigned long c) { float sx, sy; P(x, z, sx, sy); b.R(sx - sz * AX, sy - sz, sx + sz * AX, sy + sz, c); };
    bool drewMe = false;
    for (auto& d : dots) if (d.num != me) dot(d.x, d.z, 0.0045f, d.crashed ? C_BAD : C_BLUE);
    for (auto& d : dots) if (d.num == me) { dot(d.x, d.z, 0.0065f, C_ACCENT); drewMe = true; }
    if (!drewMe && r.have) dot(r.posX, r.posZ, 0.0065f, C_ACCENT);
    return true;
}

typedef bool (*WidgetFn)(const WBox&, bool);
bool WNone(const WBox&, bool) { return false; }   // the newer widgets show in the modern menu only
const WidgetFn g_wfns[W_COUNT] = { WServer, WSpeed, WLaps, WStandings, WInputs, WMap, WNone, WNone, WNone, WNone, WNone, WNone };

void BuildWidgets() {
    WidgetState ws[W_COUNT]; { std::lock_guard<std::mutex> lk(g_wLock); memcpy(ws, g_w, sizeof(ws)); }
    for (int i = 0; i < W_COUNT; i++) if (ws[i].on) g_wfns[i](WBox{ws[i].x, ws[i].y, ws[i].s}, false);
}

// edit mode: drag a widget to move it, drag its corner to resize it
struct Drag { int w = -1; bool resize = false; float offX = 0, offY = 0; } g_drag;
void ExitWidgetEdit(bool reopenMenu) {
    g_wEdit = false; g_drag = Drag(); SaveWidgets();
    Log("widgets: edit mode off, saved");
    if (reopenMenu) { g_menuOpen = true; g_escEatenAt = GetTickCount(); }
}

void BuildWidgetEdit() {
    if (GameInFront() && (GetAsyncKeyState(VK_ESCAPE) & 0x8000)) { ExitWidgetEdit(true); return; }
    WidgetState ws[W_COUNT]; { std::lock_guard<std::mutex> lk(g_wLock); memcpy(ws, g_w, sizeof(ws)); }
    Rect(0, 0, 1, 1, RGBA(0, 0, 0, 70));
    const float HS = 0.016f;   // the resize handle
    const float TX0 = 0.30f, TX1 = 0.70f, TY0 = 0.42f, TY1 = 0.535f;   // the toolbar
    int hot = -1; bool hotHandle = false;
    if (!Hot(TX0, TY0, TX1, TY1))
        for (int i = W_COUNT - 1; i >= 0 && hot < 0; i--) {
            if (!ws[i].on) continue;
            float x1 = ws[i].x + g_wdefs[i].w * ws[i].s, y1 = ws[i].y + g_wdefs[i].h * ws[i].s;
            if (Hot(x1 - HS, y1 - HS * 1.6f, x1 + 0.006f, y1 + 0.01f)) { hot = i; hotHandle = true; }
            else if (Hot(ws[i].x, ws[i].y, x1, y1)) hot = i;
        }
    if (M.click && !M.used && g_drag.w < 0 && hot >= 0) {
        M.used = true;
        g_drag.w = hot; g_drag.resize = hotHandle;
        g_drag.offX = M.x - ws[hot].x; g_drag.offY = M.y - ws[hot].y;
    }
    if (!M.down && g_drag.w >= 0) { g_drag = Drag(); SaveWidgets(); }
    if (g_drag.w >= 0 && M.have) {
        int i = g_drag.w;
        std::lock_guard<std::mutex> lk(g_wLock);
        WidgetState& w = g_w[i];
        if (g_drag.resize) w.s = std::max((M.x - w.x) / g_wdefs[i].w, (M.y - w.y) / g_wdefs[i].h);
        else { w.x = M.x - g_drag.offX; w.y = M.y - g_drag.offY; }
        ClampWidget(i, w);
        ws[i] = w;
    }
    for (int i = 0; i < W_COUNT; i++) {
        if (!ws[i].on) continue;
        g_wfns[i](WBox{ws[i].x, ws[i].y, ws[i].s}, true);
        float x0 = ws[i].x, y0 = ws[i].y, x1 = x0 + g_wdefs[i].w * ws[i].s, y1 = y0 + g_wdefs[i].h * ws[i].s;
        bool act = g_drag.w == i || (g_drag.w < 0 && hot == i);
        unsigned long oc = act ? C_ACCENT : RGBA(255, 255, 255, 110);
        const float t = 0.0015f;
        Rect(x0, y0 - t * 1.8f, x1, y0, oc); Rect(x0, y1, x1, y1 + t * 1.8f, oc); Rect(x0 - t, y0, x0, y1, oc); Rect(x1, y0, x1 + t, y1, oc);
        Rect(x1 - HS * 0.56f, y1 - HS, x1, y1, act && (hotHandle || g_drag.resize) ? C_ACCENT : RGBA(255, 255, 255, 200));
        if (act) {
            char pct[64]; sprintf_s(pct, "%s  %d%%", g_wdefs[i].name, (int)(ws[i].s * 100 + 0.5f));
            float w = TextWidth(pct, 0.012f) + 0.014f, ly = y0 > 0.04f ? y0 - 0.032f : y1 + 0.006f;
            Rect(x0, ly, x0 + w, ly + 0.026f, RGBA(20, 22, 28, 240));
            Text(pct, x0 + 0.007f, ly + 0.006f, 0.012f, C_TEXT, FONT_BOLD);
        }
    }
    Rect(TX0, TY0, TX1, TY1, RGBA(13, 15, 20, 240));
    Rect(TX0, TY0, TX1, TY0 + 0.003f, C_ACCENT);
    Text("Move and resize widgets", 0.5f, TY0 + 0.012f, 0.019f, C_TEXT, FONT_BOLD, 1);
    Text("Drag a widget to move it. Drag its corner to resize it.", 0.5f, TY0 + 0.042f, 0.0135f, C_MUTED, FONT_REGULAR, 1);
    float by = TY0 + 0.068f;
    if (Button("Done", TX0 + 0.015f, by, TX0 + 0.135f, by + 0.036f, RGBA(90, 45, 15, 255), C_TEXT, 0.015f)) { ExitWidgetEdit(true); return; }
    if (Button("Reset positions", TX0 + 0.14f, by, TX0 + 0.265f, by + 0.036f, C_BTN, C_TEXT, 0.015f)) { ResetWidgets(false); Note("Widgets back where they started"); }
    if (Button("All 100%", TX0 + 0.27f, by, TX1 - 0.015f, by + 0.036f, C_BTN, C_TEXT, 0.015f)) {
        { std::lock_guard<std::mutex> lk(g_wLock); for (int i = 0; i < W_COUNT; i++) { g_w[i].s = 1; ClampWidget(i, g_w[i]); } }
        SaveWidgets();
    }
    Text("Esc or " + KeyName(g_menuVk) + ": done", 0.5f, TY1 + 0.008f, 0.012f, C_MUTED, FONT_REGULAR, 1);
    if (!g_note.empty() && GetTickCount() < g_noteUntil) Text(g_note, 0.5f, TY1 + 0.032f, 0.0135f, C_GOOD, FONT_BOLD, 1);
    DrawCursor();
}

// the Widgets page of the menu
void PageWidgets() {
    float y = CardBox(CX0, CY0, CX1, MY1 - 0.02f, "On-track widgets", C_ACCENT);
    float x = CX0 + 0.016f, bx1 = CX1 - 0.016f;
    if (Button("Move and resize on screen", bx1 - 0.24f, CY0 + 0.008f, bx1, CY0 + 0.040f, RGBA(90, 45, 15, 255), C_TEXT, 0.015f)) {
        g_menuOpen = false; g_capture = CAP_NONE; g_wEdit = true; g_drag = Drag(); Log("widgets: edit mode on");
        return;
    }
    WidgetState ws[W_COUNT]; { std::lock_guard<std::mutex> lk(g_wLock); memcpy(ws, g_w, sizeof(ws)); }
    bool changed = false;
    for (int i = 0; i < W_COUNT; i++) {
        Rect(x, y - 0.006f, bx1, y - 0.0048f, C_LINE);
        Text(g_wdefs[i].name, x, y + 0.002f, FS, C_TEXT, FONT_BOLD);
        TextW(g_wdefs[i].help, x, y + 0.027f, FS_S, C_MUTED, bx1 - x - 0.26f);
        // size: - 100% +
        float sx = bx1 - 0.245f;
        if (Button("-", sx, y + 0.004f, sx + 0.03f, y + 0.040f, C_BTN, C_TEXT, 0.016f, ws[i].on && ws[i].s > W_MIN + 0.01f)) { std::lock_guard<std::mutex> lk(g_wLock); g_w[i].s = std::max(W_MIN, g_w[i].s - 0.1f); ClampWidget(i, g_w[i]); changed = true; }
        Text(std::to_string((int)(ws[i].s * 100 + 0.5f)) + "%", sx + 0.058f, y + 0.012f, FS_S, ws[i].on ? C_TEXT : C_MUTED, FONT_BOLD, 1);
        if (Button("+", sx + 0.086f, y + 0.004f, sx + 0.116f, y + 0.040f, C_BTN, C_TEXT, 0.016f, ws[i].on && ws[i].s < W_MAX - 0.01f)) { std::lock_guard<std::mutex> lk(g_wLock); g_w[i].s = std::min(W_MAX, g_w[i].s + 0.1f); ClampWidget(i, g_w[i]); changed = true; }
        if (Button(ws[i].on ? "On" : "Off", bx1 - 0.11f, y + 0.002f, bx1, y + 0.042f, ws[i].on ? RGBA(26, 60, 45, 250) : C_BTN, ws[i].on ? C_GOOD : C_TEXT, 0.016f)) {
            { std::lock_guard<std::mutex> lk(g_wLock); g_w[i].on = !g_w[i].on; }
            changed = true; Log("widget %s %s", g_wdefs[i].id, ws[i].on ? "off" : "on");
        }
        y += 0.056f;
    }
    Rect(x, y - 0.006f, bx1, y - 0.0048f, C_LINE);
    y += 0.004f;
    // options, side by side
    float ow = (bx1 - x - 0.02f) / 3;
    const char* alphas[] = {"See-through", "Normal", "Solid"};
    struct Opt { const char* label; std::string value; } opts[3] = { {"Speed in", g_wMph ? "mph" : "km/h"}, {"Clock on server widget", g_wClock ? "On" : "Off"}, {"Background", alphas[g_wAlpha]} };
    for (int k = 0; k < 3; k++) {
        float ox = x + k * (ow + 0.01f);
        Text(opts[k].label, ox, y, FS_S, C_MUTED);
        if (Button(opts[k].value, ox, y + 0.024f, ox + ow, y + 0.062f, C_BTN, C_TEXT, 0.015f)) {
            std::lock_guard<std::mutex> lk(g_wLock);
            if (k == 0) g_wMph = !g_wMph; else if (k == 1) g_wClock = !g_wClock; else g_wAlpha = (g_wAlpha + 1) % 3;
            changed = true;
        }
    }
    y += 0.08f;
    if (Button("Reset all widgets", x, y, x + 0.17f, y + 0.036f, C_BTN, C_MUTED, 0.014f)) { ResetWidgets(true); Note("Widgets back to the defaults"); }
    TextW("Some widgets only show when there's something to show: standings in online sessions, the map once the track is known.", x + 0.18f, y + 0.002f, FS_S * 0.85f, C_MUTED, bx1 - x - 0.18f);
    if (changed) SaveWidgets();
}

void BuildMenu() {
    if (!g_menuOpen) { g_wantPlayers = false; return; }
    if (GameInFront() && (GetAsyncKeyState(VK_ESCAPE) & 0x8000) && g_capture == CAP_NONE && GetTickCount() - g_escEatenAt > 600) {
        g_menuOpen = false; Log("menu closed (Esc)"); return;
    }
    Session s = Sess(); ServerInfo srv = Srv();
    g_wantPlayers = srv.mxb && (g_page == P_PLAYERS || g_page == P_ADMIN);
    // frame
    Rect(MX0 - 0.004f, MY0 - 0.004f, MX1 + 0.004f, MY1 + 0.004f, RGBA(0, 0, 0, 120));
    Rect(MX0, MY0, MX1, MY1, C_BG);
    // header
    Rect(MX0, MY0, MX1, MY0 + HEAD, C_HEADER);
    Rect(MX0, MY0 + HEAD - 0.002f, MX1, MY0 + HEAD, C_ACCENT);
    Text("MXB", MX0 + 0.018f, MY0 + 0.016f, 0.034f, C_ACCENT, FONT_BOLD);
    Text("MENU", MX0 + 0.081f, MY0 + 0.026f, 0.020f, C_TEXT, FONT_BOLD);
    std::string title = s.online ? (srv.server.empty() ? s.server : srv.server) : "Offline";
    TextW(title, MX0 + SIDE + 0.016f, MY0 + 0.014f, 0.024f, C_TEXT, 0.30f, FONT_BOLD);
    TextW(s.track, MX0 + SIDE + 0.016f, MY0 + 0.048f, FS_S, C_MUTED, 0.30f);
    float cx = MX1 - 0.05f;
    // chips on the right, laid out right to left
    std::vector<std::pair<std::string, unsigned long>> chips;
    if (srv.mxb) chips.push_back({"MXB Server Manager", C_GOOD});
    else if (s.online) chips.push_back({srv.gaveUp ? "No manager" : "Connecting...", C_MUTED});
    std::string pt = PlayersText(); if (srv.mxb && !pt.empty()) chips.push_back({pt + " players", C_TEXT});
    if (!Token().empty()) chips.push_back({"Logged in as admin", C_WARN});
    for (auto& c : chips) { float w = TextWidth(c.first, FS_S * 0.9f) + 0.016f; cx -= w; Chip(c.first, cx, MY0 + 0.03f, c.second); cx -= 0.006f; }
    if (Button("X", MX1 - 0.042f, MY0 + 0.026f, MX1 - 0.012f, MY0 + 0.058f, C_BTN, C_MUTED, 0.015f)) { g_menuOpen = false; g_capture = CAP_NONE; return; }
    // sidebar
    Rect(MX0, MY0 + HEAD, MX0 + SIDE, MY1, C_SIDE);
    const char* names[P_COUNT] = {"Home", "Players", "Server", "Widgets", "Discord", "Settings", "Admin"};
    float ny = MY0 + HEAD + 0.02f;
    for (int i = 0; i < P_COUNT; i++) {
        bool cur = g_page == i;
        bool hot = Hot(MX0, ny, MX0 + SIDE, ny + 0.048f);
        if (cur || hot) Rect(MX0, ny, MX0 + SIDE, ny + 0.048f, cur ? C_CARD2 : C_CARD);
        if (cur) Rect(MX0, ny, MX0 + 0.004f, ny + 0.048f, C_ACCENT);
        Text(names[i], MX0 + 0.022f, ny + 0.014f, FS, cur ? C_TEXT : C_MUTED, cur ? FONT_BOLD : FONT_REGULAR);
        if (i == P_ADMIN && !Token().empty()) Dot(MX0 + SIDE - 0.02f, ny + 0.019f, C_WARN);
        if (Clicked(MX0, ny, MX0 + SIDE, ny + 0.048f)) { g_page = i; g_capture = CAP_NONE; Log("menu page: %s", names[i]); }
        ny += 0.052f;
    }
    // sidebar footer: you, version, keys
    TextW(s.rider, MX0 + 0.016f, MY1 - 0.088f, FS_S, C_TEXT, SIDE - 0.03f, FONT_BOLD);
    Text("Plugin v" PLUGIN_VERSION, MX0 + 0.016f, MY1 - 0.064f, FS_S * 0.85f, C_MUTED);
    Text(KeyName(g_menuVk) + " / Esc to close", MX0 + 0.016f, MY1 - 0.040f, FS_S * 0.85f, C_MUTED);
    if (g_page >= P_COUNT) g_page = P_HOME;
    switch (g_page) {
        case P_HOME: PageHome(); break;
        case P_PLAYERS: PagePlayers(); break;
        case P_SERVER: PageServer(); break;
        case P_WIDGETS: PageWidgets(); break;
        case P_DISCORD: PageDiscord(); break;
        case P_SETTINGS: PageSettings(); break;
        case P_ADMIN: PageAdmin(); break;
    }
    if (g_page != P_ADMIN && g_capture != CAP_NONE) g_capture = CAP_NONE;
    if (!g_note.empty() && GetTickCount() < g_noteUntil) {
        float w = TextWidth(g_note, FS_S) + 0.03f, nx = (CX0 + CX1) / 2;
        Rect(nx - w / 2, MY1 + 0.008f, nx + w / 2, MY1 + 0.042f, RGBA(20, 60, 42, 245));
        Text(g_note, nx, MY1 + 0.016f, FS_S, C_GOOD, FONT_BOLD, 1);
    }
    DrawCursor();
}

void BuildOverlay() {
    g_quads.clear(); g_strings.clear();
    bool front = GameInFront();
    M = Mouse();
    M.have = front && MouseUi(M.x, M.y);
    bool down = M.have && (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    M.click = down && !g_mouseWasDown;
    M.down = down;
    g_mouseWasDown = down;
    if (GuiOwnsScreen()) return;                 // the ImGui menu draws this frame (SwapBuffers hook)
    if (!g_inEvent) return;                     // the game only draws plugins on a track anyway
    if (BuildNotice()) { g_wEdit = false; return; }   // a kick/ban notice covers everything
    if (g_wEditDone.exchange(false) && g_wEdit) ExitWidgetEdit(true);
    if (g_wEdit) { BuildWidgetEdit(); return; }
    if (!g_menuOpen) BuildWidgets();
    BuildMenu();                                 // the menu gets the clicks first
    if (!g_menuOpen) { BuildPopup(); BuildJoinHint(); }
}

// files of the 0.x settings window, which is gone: everything is in the in-game menu now
void RemoveOldSettingsWindow() {
    const wchar_t* old[] = { L"MXB Plugin Settings.exe", L"settings.html", L"Microsoft.Web.WebView2.Core.dll", L"Microsoft.Web.WebView2.WinForms.dll", L"WebView2Loader.dll", L"WebView2-LICENSE.txt" };
    int n = 0;
    for (auto f : old) if (DeleteFileW((g_pluginDir + L"\\mxbmanager_data\\" + f).c_str())) n++;
    if (n) Log("removed %d file(s) of the old settings window", n);
}

// ---------------------------------------------------------------- the modern (Dear ImGui) UI
#include "ui_core.inc"
#include "ui_pages.inc"
#include "ui_admin.inc"
#include "ui_hud.inc"
#include "ui_extra.inc"
#include "ui_perf.inc"
#include "ui_pm.inc"

} // namespace

BOOL APIENTRY DllMain(HMODULE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) { g_module = h; DisableThreadLibraryCalls(h); }
    return TRUE;
}

extern "C" {

__declspec(dllexport) char* GetModID() { static char id[] = "mxbikes"; return id; }
__declspec(dllexport) int GetModDataVersion() { return 8; }
__declspec(dllexport) int GetInterfaceVersion() { return 9; }

// Called once when MX Bikes starts. The return value is the telemetry rate (0 = 100 Hz ... 3 = 10 Hz).
// NOT -1: the game treats that as "send this plugin nothing" (no events, no drawing).
__declspec(dllexport) int Startup(char* _szSavePath) {
    try {
        wchar_t path[MAX_PATH]; GetModuleFileNameW(g_module, path, MAX_PATH);
        g_pluginDir = path; g_pluginDir = g_pluginDir.substr(0, g_pluginDir.find_last_of(L"\\/"));
        g_dataDir = FindDataDir(_szSavePath);
        CreateDirectoryW(g_dataDir.substr(0, g_dataDir.find_last_of(L'\\')).c_str(), nullptr);
        CreateDirectoryW(g_dataDir.c_str(), nullptr);
        Log("MXB In-game Plugin " PLUGIN_VERSION " started (save path \"%s\")", _szSavePath ? _szSavePath : "");
        RemoveOldSettingsWindow();
        LoadPrefs();
        LoadWidgets();
        LoadFriends();
        g_routingOn = OwnSetting("playit_from_list");
        Log("menu key %s; notices %s, playit from the server list %s, join hint %s", KeyName(g_menuVk).c_str(),
            Setting("notices") ? "on" : "off", g_routingOn ? "on" : "off", Setting("join_hint") ? "on" : "off");
        g_running = true;
        WSADATA wsa; WSAStartup(MAKEWORD(2, 2), &wsa);
        LoadRoutes();
        HookGame();
        HookGameInput();
        HookSwap();
        MakeSounds();
        g_worker = std::thread(Worker);
        g_talkThread = std::thread(TalkLoop);
        g_keyPoller = std::thread(KeyPoller);
        std::thread([] { ResolveRoutes(); }).detach();
    } catch (...) {}
    return 1;   // telemetry at 50 Hz: the speed and lap widgets stay smooth
}

__declspec(dllexport) void Shutdown() {
    g_running = false;
    if (g_keyPoller.joinable()) g_keyPoller.join();
    if (g_perfThread.joinable()) g_perfThread.join();
    if (g_worker.joinable()) g_worker.join();
    if (g_talkThread.joinable()) g_talkThread.join();
    UnhookGame(); UnhookGameInput();
    UnhookSwap();
    if (G.wnd && G.oldProc && (WNDPROC)GetWindowLongPtrW(G.wnd, GWLP_WNDPROC) == &GuiWndProc) SetWindowLongPtrW(G.wnd, GWLP_WNDPROC, (LONG_PTR)G.oldProc);
    Log("stopped");
}

__declspec(dllexport) void EventInit(void* _pData, int _iDataSize) {
    g_eventGen++;
    { std::lock_guard<std::mutex> lk(g_srvLock); g_srv = ServerInfo(); }
    { std::lock_guard<std::mutex> lk(g_stateLock); g_notice = Notice(); }
    g_popupUntil = 0; g_blockKeys = false;
    g_inEvent = true;
    g_hintFrom = GetTickCount() + 2500;
    if (!_pData || _iDataSize <= 0) { ResetRide(nullptr); Log("event started"); return; }
    SPluginsBikeEvent_t e{};
    memcpy(&e, _pData, (size_t)_iDataSize < sizeof(e) ? (size_t)_iDataSize : sizeof(e));
    FlushResult();
    ResetRide(&e);
    WriteSession(&e);
    e.m_szTrackName[99] = 0; e.m_szBikeName[99] = 0;
    g_trackName = e.m_szTrackName; g_bikeName = e.m_szBikeName; g_friendsSeen.clear();
    { int pb = LoadPb(g_trackName); std::lock_guard<std::mutex> lk(g_rideLock); g_ride.pb = pb; }
    if (e.m_szServerName[0]) g_talkWanted = true;   // online: find the server and say hello
}

__declspec(dllexport) void EventDeinit() {
    g_eventGen++;
    g_inEvent = false; g_menuOpen = false; g_popupUntil = 0; g_capture = CAP_NONE; g_blockKeys = false; g_hintFrom = 0;
    if (g_wEdit) { g_wEdit = false; SaveWidgets(); }
    {   // offline riding has no classification: keep the laps as a practice result
        Ride r; { std::lock_guard<std::mutex> lk(g_rideLock); r = g_ride; }
        std::lock_guard<std::mutex> lk(g_raceLock);
        if (!g_result.have && r.laps > 0) { g_result.have = true; g_result.track = g_trackName; g_result.server = "Offline"; g_result.session = "Practice"; g_result.best = r.bestLap; g_result.laps = r.laps; }
    }
    FlushResult();
    ResetRide(nullptr);
    { std::lock_guard<std::mutex> lk(g_raceLock); g_race.track.clear(); }
    { std::lock_guard<std::mutex> lk(g_srvLock); g_srv = ServerInfo(); }
    { std::lock_guard<std::mutex> lk(g_stateLock); g_notice = Notice(); }
    { std::lock_guard<std::mutex> lk(g_sessionLock); g_session.online = false; }
}
__declspec(dllexport) void RunInit(void*, int) {
    std::lock_guard<std::mutex> lk(g_rideLock);
    g_ride.lapStartT = -1; g_ride.lapAt = 0; g_ride.splitIdx = -1; g_ride.time = 0;   // back to the pits: the next lap is an out lap
}
__declspec(dllexport) void RunDeinit() { std::lock_guard<std::mutex> lk(g_rideLock); g_ride.have = false; }
__declspec(dllexport) void RunStart() {}
__declspec(dllexport) void RunStop() {}
__declspec(dllexport) void RunLap(void* d, int n) { try { SPluginsBikeLap_t l; if (ReadGame(d, n, l)) { OnLap(l); AfterLap(l); } } catch (...) {} }
__declspec(dllexport) void RunSplit(void* d, int n) { try { SPluginsBikeSplit_t s; if (ReadGame(d, n, s)) OnSplit(s); } catch (...) {} }
__declspec(dllexport) void RunTelemetry(void* d, int n, float _fTime, float) { try { SPluginsBikeData_t b; if (ReadGame(d, n, b)) OnTelemetry(b, _fTime); } catch (...) {} }
__declspec(dllexport) int DrawInit(int* _piNumSprites, char** _pszSpriteName, int* _piNumFonts, char** _pszFontName) {
    if (_piNumSprites) *_piNumSprites = 0;
    if (_pszSpriteName) *_pszSpriteName = nullptr;
    if (_piNumFonts) *_piNumFonts = 2;
    if (_pszFontName) *_pszFontName = const_cast<char*>(g_fontNames);
    Log("draw init: 2 fonts");
    return 0;
}
__declspec(dllexport) void Draw(int, int* _piNumQuads, void** _ppQuad, int* _piNumString, void** _ppString) {
    if (!_piNumQuads || !_ppQuad || !_piNumString || !_ppString) return;
    *_piNumQuads = 0; *_piNumString = 0;
    try { BuildOverlay(); } catch (...) { g_quads.clear(); g_strings.clear(); }
    *_piNumQuads = (int)g_quads.size(); *_ppQuad = g_quads.empty() ? nullptr : g_quads.data();
    *_piNumString = (int)g_strings.size(); *_ppString = g_strings.empty() ? nullptr : g_strings.data();
}
// for the test host only: drive the ImGui UI without real input. Returns what the last ImGui frame drew.
extern "C" __declspec(dllexport) int SpectateVehicles(int, void*, int, int*);
__declspec(dllexport) const char* MxbTestUi(const char* cmd) {
    static std::string out;
    std::string c = cmd ? cmd : "";
    out = "ok";
    if (c.rfind("open:", 0) == 0) { g_page = atoi(c.c_str() + 5); g_menuOpen = true; }
    else if (c == "close") { g_menuOpen = false; g_capture = CAP_NONE; }
    else if (c == "edit") { g_menuOpen = false; g_wEdit = true; }
    else if (c == "editdone") g_wEditDone = true;
    else if (c.rfind("mouse:", 0) == 0) { float x = 0, y = 0; int d = 0; sscanf_s(c.c_str() + 6, "%f,%f,%d", &x, &y, &d); g_tm.on = true; g_tm.x = x; g_tm.y = y; g_tm.down = d != 0; }
    else if (c == "realmouse") g_tm.on = false;
    else if (c == "gui") out = GuiOwnsScreen() ? "1" : "0";
    else if (c == "page") out = std::to_string(g_page) + (g_menuOpen ? " open" : " closed") + (g_wEdit ? " edit" : "");
    else if (c.rfind("note:", 0) == 0) Note(c.substr(5));
    else if (c.rfind("shot:", 0) == 0) { std::lock_guard<std::mutex> lk(g_dumpLock); g_shotPath = c.substr(5); }
    else if (c.rfind("tab:", 0) == 0) g_adminTab = atoi(c.c_str() + 4);
    else if (c.rfind("won:", 0) == 0) { int i = atoi(c.c_str() + 4); if (i >= 0 && i < W_COUNT) { std::lock_guard<std::mutex> lk(g_wLock); g_w[i].on = true; } }
    else if (c.rfind("select:", 0) == 0) { int n = atoi(c.c_str() + 7); std::lock_guard<std::mutex> lk(g_stateLock); for (auto& p : g_players) if (p.num == n) { g_selNum = p.num; g_selName = p.name; } }
    else if (c.rfind("notify:", 0) == 0) Notify(N_GOOD, c.substr(7));
    else if (c.rfind("notice:", 0) == 0) {   // a kick / ban notice, to check how it looks
        std::lock_guard<std::mutex> lk(g_stateLock);
        g_notice = Notice(); g_notice.id = 9; g_notice.kind = c.substr(7); g_notice.by = "Kade Rivers (in game)"; g_notice.reason = "Ramming"; g_notice.expires = "in 1 hour";
        g_notice.server = "Quincy's MX Practice"; g_notice.secs = 8; g_notice.start = GetTickCount(); g_notice.until = GetTickCount() + 8000;
    }
    else if (c == "lapcard" || c == "lapcardp") {   // a player card with laps from this server and all servers
        std::lock_guard<std::mutex> lk(g_stateLock);
        Card k; k.num = 24; k.name = "J. Smith #24"; k.plugin = true; k.at = GetTickCount();
        k.rows = {{"Status", "Online now, #24 for 18m"}, {"Play time", "6h 12m over 14 joins"}};
        k.laps = {"h|WDR MX 26 - R06|42|129870|Quincy's MX Practice|2026-12-11", "h|Dreamland MX|17|141220|Quincy's MX Practice|2026-12-09",
                  "a|Club MXF|88|118400|EU Pro League|2026-12-10", "a|WDR MX 26 - R06|42|129870|Quincy's MX Practice|2026-12-11"};
        k.res = {"EU Pro League|Club MXF|Race 1|3|18|118900|2026-12-10", "Quincy's MX Practice|WDR MX 26 - R06|Race 2|1|9|130100|2026-12-11"};
        k.resHere = {"WDR MX 26 - R06|Race 2|1|9|130100|2026-12-11", "WDR MX 26 - R06|Race 1|4|9|131500|2026-12-11"};
        if (c == "lapcardp") { k.res.clear(); k.allPrivate = true; for (auto it = k.laps.begin(); it != k.laps.end();) it = (*it)[0] == 'a' ? k.laps.erase(it) : it + 1; }
        g_card = k; g_selNum = 24; g_selName = k.name;
    }
    else if (c.rfind("lapscope:", 0) == 0) g_lapScope = atoi(c.c_str() + 9);
    else if (c == "scrollend") g_testScrollEnd = true;
    else if (c.rfind("look:", 0) == 0) {   // theme,accent,opacity[,rgb hex]: how a look draws (not saved)
        unsigned rgb = g_look.rgb; sscanf_s(c.c_str() + 5, "%d,%d,%d,%x", &g_look.theme, &g_look.accent, &g_look.opacity, &rgb);
        g_look.rgb = rgb; ApplyLook();
    }
    else if (c == "combotest") {   // the controller combo and the DirectInput button layouts
        auto yn = [](bool b) { return std::string(b ? "yes" : "NO"); };
        int k0 = g_comboKind; DWORD m0 = g_comboMask;
        PadState s; s.xinput = true; s.xb = 0x0020 | 0x0010 | 0x1000;
        g_comboKind = 1; g_comboMask = 0x0030;
        std::string r = "xinput Back+Start held: " + yn(ComboDown(s));
        s.xb = 0x0010; r += "; only Start: " + yn(!ComboDown(s));
        PadState d; d.dinput = true; d.db = (1u << 6) | (1u << 7);
        g_comboKind = 2; g_comboMask = (1u << 6) | (1u << 7);
        r += "; dinput buttons 7+8: " + yn(ComboDown(d));
        d.db = 1u << 1; g_padLayout = 1; r += "; PlayStation Cross = A: " + yn((DiAsXbox(d) & 0x1000) != 0);
        g_padLayout = 0; r += "; Xbox-order button 2 = B: " + yn((DiAsXbox(d) & 0x2000) != 0);
        d.db = 0; d.pov = 9000; r += "; POV right = D-pad right: " + yn(DiAsXbox(d) == 0x0008);
        g_menuOpen = true; r += "; controller held while the menu is open: " + yn(BlockGameControls());
        g_menuOpen = false; r += "; and just after it closes: " + yn(BlockGameControls());
        Sleep(400); r += "; released 0.4 s later: " + yn(!BlockGameControls());
        r += "; combo name: " + ComboName(1, 0x0030);
        g_comboKind = k0; g_comboMask = m0;
        Log("combotest: %s", r.c_str());
    }
    else if (c == "confirm") ConfirmAct("ban1h", 3600, B_DANGER, "Rude in chat");
    else if (c.rfind("report:", 0) == 0) OpenReport(atoi(c.c_str() + 7), "");
    else if (c.rfind("sndsave:", 0) == 0) {   // the chimes as .wav files, to check them
        for (int i = 0; i < SND_COUNT; i++) { FILE* fp = nullptr; if (fopen_s(&fp, (c.substr(8) + std::to_string(i) + ".wav").c_str(), "wb") == 0 && fp) { fwrite(g_snd[i].data(), 1, g_snd[i].size(), fp); fclose(fp); } }
    }
    else if (c == "ditest") {   // the DirectInput hook: shared by other devices, keyboard zeroed while typing, controllers centred
        std::string r;
        typedef HRESULT(WINAPI* CreateFn)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
        auto create = (CreateFn)GetProcAddress(GetModuleHandleW(L"dinput8.dll"), "DirectInput8Create");
        IDirectInput8A* ia = nullptr; IDirectInputDevice8A* ms = nullptr; IDirectInputDevice8A* kb = nullptr;
        if (create && SUCCEEDED(create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8A, (void**)&ia, nullptr))) {
            ia->CreateDevice(GUID_SysMouse, &ms, nullptr); ia->CreateDevice(GUID_SysKeyboard, &kb, nullptr);
        }
        r += std::string("mouse shares the hooked table: ") + (ms && *(void***)ms == g_diA.vt && g_diA.vt[9] == (void*)&DiGetStateHook<&g_diA> ? "yes" : "NO");
        if (kb) {

            BYTE st[256]; memset(st, 0x80, sizeof(st));
            // the real call fills the state; while typing the hook clears it. Fake a held key by poking after the real call isn't possible, so check the kind
            DiDev d = DiKind(g_diA, kb);
            r += std::string("; keyboard seen as keyboard: ") + (d.kind == 1 ? "yes" : "NO");
            auto real = g_diA.getState;
            g_diA.getState = [](void*, DWORD cb, void* data) -> HRESULT { memset(data, 0x80, cb); return S_OK; };   // every key held
            g_capture = CAP_NONE; g_kbHeldAt = 0;
            kb->GetDeviceState(256, st); bool seen = st[DIK_T] == 0x80;
            g_capture = CAP_SETTING;
            kb->GetDeviceState(256, st); bool zero = true; for (BYTE b : st) if (b) zero = false;
            g_capture = CAP_NONE;
            g_diA.getState = real;
            r += std::string("; not typing, the game sees T: ") + (seen ? "yes" : "NO");
            r += std::string("; while typing the game sees no keys: ") + (zero ? "yes" : "NO");
            r += std::string("; typing blocks the game keyboard: ") + (BlockGameKeyboard() ? "yes (350 ms tail)" : "NO");
            kb->Release();
        }
        if (ms) ms->Release(); if (ia) ia->Release();
        DiDev pad; pad.kind = 3; pad.lo = -1000; pad.hi = 1000; DIJOYSTATE2 js; memset(&js, 0x7f, sizeof(js));
        DiNeutral(pad, sizeof(js), &js);
        bool ok = js.lX == 0 && js.lY == 0 && js.lZ == 0 && js.rgdwPOV[0] == 0xFFFFFFFF && js.rgbButtons[0] == 0;
        DiDev pad2; pad2.kind = 3; DIJOYSTATE j1; memset(&j1, 0x7f, sizeof(j1)); DiNeutral(pad2, sizeof(j1), &j1);
        r += std::string("; controller centred (range -1000..1000): ") + (ok ? "yes" : "NO") + ", default range middle " + std::to_string(j1.lX);
        bool sw = false; { g_capture = CAP_SETTING; sw = SwallowKeyMessage(WM_KEYDOWN) && SwallowKeyMessage(WM_CHAR) && !SwallowKeyMessage(WM_SYSKEYDOWN); g_capture = CAP_NONE; }
        r += std::string("; window key messages held while typing: ") + (sw ? "yes" : "NO");
        out = r; Log("ditest: %s", r.c_str());
    }
    else if (c == "pmfake") {
        { std::lock_guard<std::mutex> lk(g_srvLock); g_srv.pm = 1; }
        { std::lock_guard<std::mutex> lk(g_stateLock); for (auto& p : g_players) p.pmok = p.plugin; }
        Fields f = {{"m", "1|52|Lena V|19:20|you racing the next moto?"}, {"m", "2|52|Lena V|19:21|gate 4 is open btw"}, {"m", "3|17|Kade Rivers|19:22|nice holeshot!"}};
        PmIncoming(f);
        { std::lock_guard<std::mutex> lk(g_pmLock); auto& th = PmThreadLocked("Lena V", 52);
          PmMsg a; a.mine = true; a.when = "19:21"; a.text = "yeah, see you there"; th.msgs.insert(th.msgs.begin() + 1, a);
          PmMsg b; b.mine = true; b.when = "19:23"; b.text = "thanks!"; b.state = 2; b.error = "They aren't taking private messages."; PmThreadLocked("Kade Rivers", 17).msgs.push_back(b);
          g_pmOpen = "Lena V"; }
    }
    else if (c == "spectest") {   // what the game does in spectate mode, with a Watch pending for #45
        WatchRider(45, "brap_lord");
        SPluginsSpectateVehicle_t v[3] = {{10, "Aidyn12222"}, {45, "brap_lord"}, {17, "Kade Rivers"}}; int sel = -1;
        int r = SpectateVehicles(3, v, 0, &sel);
        Log("spectest: returned %d, select %d (want 1)", r, sel);
    }
    else if (c.rfind("history:", 0) == 0) {
        g_histWant = true;
        std::lock_guard<std::mutex> lk(g_stateLock);
        g_mod.hist = ModData::History(); g_mod.hist.num = atoi(c.c_str() + 8); g_mod.hist.name = "brap_lord"; g_mod.hist.first = "11/02/2026"; g_mod.hist.playtime = "14.5"; g_mod.hist.guid = "FF011000010A2B3C";
        g_mod.hist.rows = {{"12/09 19:02", "warn", "Blocked word in chat", "Server"}, {"12/09 18:40", "mute", "Spamming chat (10 min)", "Kade Rivers"}, {"12/08 21:15", "report", "Wrecking other riders", "moto_mike"},
                           {"12/08 21:00", "kick", "Wrecking other riders", "Aidyn12222"}, {"12/07 20:11", "note", "Usually fine, gets heated in motos", "Lena V"}, {"12/07 20:02", "join", "", ""}};
    }
    else if (c == "fake") {   // screenshots: pretend to be on a server running the manager, logged in as staff
        { std::lock_guard<std::mutex> lk(g_srvLock); g_srv.asked = true; g_srv.mxb = true; g_srv.admin = true; g_srv.gaveUp = false; g_srv.server = "Quincy's MX Practice"; g_srv.manager = "1.4.0"; g_srv.where = "127.0.0.1:54210";
          g_srv.reasons = {"Rude in chat", "Wrecking other riders", "Cutting the track", "Blocking", "AFK on track"}; }
        { std::lock_guard<std::mutex> lk(g_sessionLock); g_session.online = true; g_session.server = "Quincy's MX Practice"; }
        std::lock_guard<std::mutex> lk(g_stateLock);
        g_info = {{"players", "9"}, {"max", "24"}, {"session", "Practice"}, {"uptime", "3h 12m"}, {"plugin_players", "5"}, {"warn_limit", "3"}, {"address", "mx.example.net:54210"}, {"spectators", "1"}};
        g_players.clear();
        const char* names[] = {"Aidyn12222", "Kade Rivers", "moto_mike", "Jett #77", "Sam Holloway", "brap_lord", "Lena V", "TurboTom", "Rookie_22"};
        int warns[] = {0, 0, 2, 0, 1, 3, 0, 0, 0};
        for (int i = 0; i < 9; i++) { PlayerRow r; r.num = 10 + i * 7; r.name = names[i]; r.mins = 95 - i * 9; r.plugin = i % 2 == 0; r.spec = i == 8; r.warns = warns[i]; g_players.push_back(r); }
        g_players[0].tag = "OWNER"; g_players[0].color = "#ff6a13"; g_players[1].tag = "ADMIN"; g_players[1].color = "#f0b43c"; g_players[6].tag = "MOD"; g_players[6].color = "#58a6ff"; g_players[5].muted = true;
        g_playersAt = GetTickCount();
        g_admin.token = "test"; g_admin.tokenFor = "127.0.0.1:54210"; g_admin.role = "owner"; g_admin.roleName = "Owner"; g_admin.tag = "OWNER"; g_admin.color = "#ff6a13";
        g_admin.perms = SplitList("warn,kick,ban_short,ban_long,ban_perm,unban,clear_warn,note,say,mute,chat_hide,view_reports,view_bans,view_log,view_chat,view_history,view_joins,restart,settings,roles", ',');
        g_info.push_back({"staff", "Owner:1:#ff6a13;Admin:1:#f0b43c;Moderator:2:#58a6ff"});
        g_mod.joins = {{"12/09 19:06", "join", "TurboTom", "59"}, {"12/09 19:04", "leave", "griefer_99", "88"}, {"12/09 18:58", "join", "Lena V", "52"}, {"12/09 18:55", "join", "Rookie_22", "66"}};
        g_mod.joinsAt = GetTickCount();
        g_mod.chatRows = {{11, "19:01:12", "Kade Rivers", "gg that last moto", ""}, {12, "19:01:40", "moto_mike", "who's up for a race", ""}, {13, "19:02:05", "brap_lord", "*** you all", "f"}, {14, "19:02:30", "Lena V", "me!", ""}, {15, "19:03:30", "", "Next race starts in 5 minutes.", ""}};
        g_mod.settings = {{"motd", "text", "Server", "Join message", "Welcome to Quincy's! Race clean.", ""}, {"warn_limit", "int", "Moderation", "Warnings before a kick", "3", ""},
                          {"warn_action", "choice", "Moderation", "At the limit", "kick", "kick,ban1h,ban1d"}, {"staff_login", "choice", "Moderation", "Staff login", "both", "password,discord,both"},
                          {"blocked_words", "longtext", "Moderation", "Blocked words", "badword\nworseword", ""}, {"blocked_action", "choice", "Moderation", "Blocked word action", "warn", "warn,kick,mute10,log"},
                          {"force_notices", "bool", "Player settings", "Force kick and ban notices on", "1", ""}, {"menu_all", "bool", "Player settings", "Everyone can open the menu", "1", ""}};
        g_mod.settingsAt = GetTickCount();
        g_mod.bans = {{"FF0011AA22", "griefer_99", "perm", "Never", "Wrecking other riders", "Aidyn12222"}, {"FF0033CC44", "spammer", "temp", "12/12 18:00", "Rude in chat", "Kade Rivers"}};
        g_mod.banCount = 2; g_mod.bansAt = GetTickCount();
        g_mod.log = {{"12/09 19:02", "warn", "brap_lord", "Cutting the track", "Aidyn12222"}, {"12/09 18:40", "kick", "griefer_99", "Wrecking other riders", "Kade Rivers"}, {"12/09 18:41", "ban", "griefer_99", "Wrecking other riders", "Aidyn12222"}, {"12/08 22:10", "unban", "old_friend", "Appeal accepted", "Aidyn12222"}};
        g_mod.logAt = GetTickCount();
        ReportRow r1; r1.id = 2; r1.when = "19:05"; r1.from = "Lena V"; r1.num = "45"; r1.name = "brap_lord"; r1.reason = "Wrecking other riders";
        ReportRow r2; r2.id = 1; r2.when = "18:51"; r2.from = "TurboTom"; r2.num = "24"; r2.name = "moto_mike"; r2.reason = "Rude in chat";
        g_mod.reports = {r1, r2}; g_mod.newestReport = 2; g_mod.seenReport = 0; g_mod.reportsKnown = true; g_mod.reportsAt = GetTickCount();
        g_mod.chat = {"19:01:12|Kade Rivers: gg that last moto", "19:01:40|moto_mike: who's up for a race", "19:02:05|Lena V: me!", "19:03:30|[Server] Next race starts in 5 minutes."};
        g_mod.chatAt = GetTickCount();
    }
    else if (c == "fakeriders") {   // a server without the manager
        { std::lock_guard<std::mutex> lk(g_srvLock); g_srv = ServerInfo(); g_srv.asked = true; g_srv.gaveUp = true; }
        { std::lock_guard<std::mutex> lk(g_sessionLock); g_session.online = true; g_session.server = "Public MX Server"; }
        std::lock_guard<std::mutex> lk(g_stateLock); g_admin = AdminState(); g_players.clear();
    }
    else if (c == "dump") {
        std::lock_guard<std::mutex> lk(g_dumpLock); out.clear();
        for (auto& i : g_dump) { char b[96]; sprintf_s(b, "\t%.0f\t%.0f\t%.0f\t%.0f\n", i.x0, i.y0, i.x1, i.y1); out += i.text + b; }
    }
    return out.c_str();
}

__declspec(dllexport) void TrackCenterline(int _iNumSegments, void* _pasSegment, void*) {
    try { if (_pasSegment && _iNumSegments > 0 && _iNumSegments < 100000) BuildTrack(_iNumSegments, (const SPluginsTrackSegment_t*)_pasSegment); } catch (...) {}
}
__declspec(dllexport) void RaceEvent(void*, int) { std::lock_guard<std::mutex> lk(g_raceLock); g_race.entries.clear(); g_race.order.clear(); g_race.dots.clear(); }
__declspec(dllexport) void RaceDeinit() { std::lock_guard<std::mutex> lk(g_raceLock); g_race.entries.clear(); g_race.order.clear(); g_race.dots.clear(); }
__declspec(dllexport) void RaceAddEntry(void* d, int n) {
    try {
        SPluginsRaceAddEntry_t a; if (!ReadGame(d, n, a)) return;
        a.m_szName[99] = 0; a.m_szBikeShortName[99] = 0;
        std::lock_guard<std::mutex> lk(g_raceLock);
        for (auto& e : g_race.entries) if (e.num == a.m_iRaceNum) { e.name = a.m_szName; e.bike = a.m_szBikeShortName; e.active = !a.m_iUnactive; return; }
        g_race.entries.push_back({a.m_iRaceNum, a.m_szName, a.m_szBikeShortName, !a.m_iUnactive});
        std::string n = a.m_szName;
        if (IsFriend(n) && std::find(g_friendsSeen.begin(), g_friendsSeen.end(), n) == g_friendsSeen.end()) { g_friendsSeen.push_back(n); Notify(N_FRIEND, "Your friend " + n + " is on this track"); }
    } catch (...) {}
}
__declspec(dllexport) void RaceRemoveEntry(void* d, int n) {
    int num; if (!ReadGame(d, n, num)) return;
    std::lock_guard<std::mutex> lk(g_raceLock);
    auto& v = g_race.entries; v.erase(std::remove_if(v.begin(), v.end(), [&](const Entry& e) { return e.num == num; }), v.end());
}
__declspec(dllexport) void RaceSession(void* d, int n) {
    SPluginsRaceSession_t s; if (!ReadGame(d, n, s)) return;
    FlushResult();   // a new session: the last one is over
    std::lock_guard<std::mutex> lk(g_raceLock);
    g_race.session = s.m_iSession; g_race.state = s.m_iSessionState; g_race.sessionLength = s.m_iSessionLength; g_race.sessionLaps = s.m_iSessionNumLaps;
    g_race.conditions = s.m_iConditions; g_race.airTemp = s.m_fAirTemperature;
    g_race.order.clear();
}
__declspec(dllexport) void RaceSessionState(void* d, int n) {
    SPluginsRaceSessionState_t s; if (!ReadGame(d, n, s)) return;
    std::lock_guard<std::mutex> lk(g_raceLock);
    g_race.session = s.m_iSession; g_race.state = s.m_iSessionState; g_race.sessionLength = s.m_iSessionLength;
}
__declspec(dllexport) void RaceLap(void*, int) {}
__declspec(dllexport) void RaceSplit(void*, int) {}
__declspec(dllexport) void RaceHoleshot(void*, int) {}
__declspec(dllexport) void RaceCommunication(void*, int) {}
__declspec(dllexport) void RaceClassification(void* d, int n, void* arr, int elem) {
    try { SPluginsRaceClassification_t c; if (ReadGame(d, n, c)) OnClassification(c, (const char*)arr, elem); } catch (...) {}
}
__declspec(dllexport) void RaceTrackPosition(int _iNumVehicles, void* arr, int elem) {
    try { OnTrackPositions(_iNumVehicles, (const char*)arr, elem); } catch (...) {}
}
__declspec(dllexport) void RaceVehicleData(void*, int) {}
__declspec(dllexport) int SpectateVehicles(int _iNumVehicles, void* _pVehicleData, int _iCurSelection, int* _piSelect) {
    g_specAt = GetTickCount();
    auto* v = (SPluginsSpectateVehicle_t*)_pVehicleData;
    if (!v || _iNumVehicles <= 0) return 0;
    g_specCur = _iCurSelection >= 0 && _iCurSelection < _iNumVehicles ? v[_iCurSelection].m_iRaceNum : -1;
    int want = g_specWant;
    if (want < 0) return 0;
    if (GetTickCount() > g_specWantUntil) { g_specWant = -1; return 0; }
    for (int i = 0; i < _iNumVehicles; i++) if (v[i].m_iRaceNum == want) {
        g_specWant = -1;
        Log("spectate: following #%d", want);
        Notify(N_INFO, "Watching #" + std::to_string(want) + " " + g_specWantName, true);
        if (i == _iCurSelection) return 0;
        *_piSelect = i; return 1;
    }
    return 0;
}
__declspec(dllexport) int SpectateCameras(int, void*, int, int* _piSelect) { (void)_piSelect; return 0; }

} // extern "C"
