// Runs the real BGS - Better Gun Sounds.asi and the built FireRate.asi together, outside the game, and counts the
// shots BGS writes to its log.   bgs_test <folder with BGS, its sounds and FireRate.asi> <1, 2, 3 or 4>
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include "../include/kerosene_addon.h"
static std::wstring g_dir; static int bad;
static void (*g_tick)(); static uint32_t* g_weapon; static int* g_shooting; static void (*g_leave)(HMODULE);
static const wchar_t kBgs[] = L"BGS - Better Gun Sounds";
static int logged() {  // shots in BGS's log so far
    FILE* f = _wfsopen((g_dir + L"\\" + kBgs + L".log").c_str(), L"rb", _SH_DENYNO);
    if (!f) return -1;
    char line[2048]; int n = 0;
    while (fgets(line, sizeof line, f)) n += strstr(line, " SHOT n=") != nullptr;
    fclose(f); return n;
}
static double ms() { LARGE_INTEGER f, t; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t); return t.QuadPart * 1000.0 / f.QuadPart; }
static void frame(double len) { const double t = ms(); g_tick(); while (ms() - t < len) Sleep(1); }
static void idle(int n = 14) { *g_shooting = 0; while (n--) frame(47); }
// frames of a burst; up(i): is the flag up on frame i
template <class F> static void burst(const char* what, int frames, double len, int want, F up) {
    idle(8);
    const int before = logged();
    for (int i = 0; i < frames; ++i) { *g_shooting = up(i); frame(len); }
    idle();
    const int got = logged() - before;
    printf("%s %-62s %2d bang(s), expected %d\n", got == want ? "ok  " : "BAD ", what, got, want); bad += got != want;
}
static HMODULE load(const wchar_t* n) { HMODULE m = LoadLibraryW((g_dir + L"\\" + n + L".asi").c_str()); if (!m) { printf("BAD  %ls did not load (%lu)\n", n, GetLastError()); ++bad; } return m; }
static void drop(HMODULE m) { g_leave(m); FreeLibrary(m); }
// ---- part 3: the volume slider, and how loud BGS's mix is
static KeroIntFn g_slide; static int g_slideAt = -1; static uint32_t g_next = 1;
static uint32_t KEROSENE_CALL any() { return g_next++; }
static uint32_t KEROSENE_CALL zero() { return 0; }
static uint32_t KEROSENE_CALL in(void*, KeroMenu, const char* l, const char*, int32_t v, int32_t, int32_t, int32_t, const char*, KeroIntFn f, void*) {
    if (!strcmp(l, "Better Gun Sounds Volume")) g_slide = f, g_slideAt = v;
    return g_next++;
}
static std::string text(const std::wstring& p) { std::string s; if (FILE* f = _wfopen(p.c_str(), L"rb")) { char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n); fclose(f); } return s; }
static void check(bool ok, const char* what) { printf("%s %s\n", ok ? "ok  " : "BAD ", what); bad += !ok; }
static double g_peak, g_sum; static long long g_n; static void (*g_mix)(float*, int);
static void mixed(double len) {  // one frame of the game, and the sound that plays meanwhile (48 kHz, stereo)
    static std::vector<float> b(48000 * 4);
    const int n = int(len * 48); std::fill(b.begin(), b.begin() + n * 2, 0.f);
    frame(len); g_mix(b.data(), n);
    for (int i = 0; i < n * 2; ++i) { const double x = std::fabs(b[i]); if (x > g_peak) g_peak = x; g_sum += x * x; }
    g_n += n * 2;
}
static double db(double x) { return x > 0 ? 20 * std::log10(x) : -200; }
static double loud(const char* what, int every) {  // returns the level of a 1.4 s burst in dB below full scale
    *g_shooting = 0; for (int i = 0; i < 40; ++i) mixed(47);
    g_peak = g_sum = 0; g_n = 0;
    for (int i = 0; i < 30; ++i) { *g_shooting = i % every == 0; mixed(47); }
    *g_shooting = 0; const double r = db(std::sqrt(g_sum / g_n));
    printf("     %-34s peak %5.2f (%6.1f dB)   average %6.1f dB\n", what, g_peak, db(g_peak), r); return r;
}
static int volumes(HMODULE f, HMODULE b, bool second) {  // in two parts, so they can run at the same time
    const std::wstring ini = g_dir + L"\\" + kBgs + L".ini", log = g_dir + L"\\" + kBgs + L".log";
    KeroseneApiV1 a; void** p = (void**)&a; for (size_t i = 0; i < sizeof(a) / 8; ++i) p[i] = (void*)&any;
    a.size = offsetof(KeroseneApiV1, subscribe); a.abi_major = 1; a.abi_minor = 0; a.context = nullptr; a.add_int = (decltype(a.add_int))in; a.get_state = (decltype(a.get_state))zero;
    ((int32_t(KEROSENE_CALL*)(const KeroseneApiV1*))GetProcAddress(f, "kerosene_addon_init"))(&a);
    check(g_slide && g_slideAt == 35, "the slider starts at the volume in BGS's file (35%)"); if (!g_slide) return 1;
    g_mix = (void (*)(float*, int))GetProcAddress(b, "mixForTest");
    const std::string before = text(ini); double at35 = 0, at10 = 0;
    const std::vector<int> part = second ? std::vector<int>{20, 5, 0} : std::vector<int>{35, 15, 10};
    for (int v : part) {
        g_slide(nullptr, v); for (int i = 0; i < 26; ++i) mixed(47);
        char line[40]; snprintf(line, sizeof line, " volume=%g", v / 100.0);
        const std::string l = text(log); const size_t last = l.rfind("SETTINGS read=36");
        char w[80]; snprintf(w, sizeof w, "BGS read %d%% while running", v); check(last != std::string::npos && l.find(line, last) != std::string::npos, w);
        loud("  2-frame gaps (about 640 rpm)", 2); const double r = loud("  every frame (about 1280 rpm)", 1);
        if (v == 35) at35 = r; if (v == 10) at10 = r;
    }
    if (!second) check(at35 - at10 > 6, "10% is clearly quieter than 35%");
    for (int v = 0; v <= 35; ++v) { g_slide(nullptr, v); frame(20); }  // held down
    for (int i = 0; i < 26; ++i) mixed(47);
    check(text(ini) == before, "back at 35%: the file is exactly as it was");
    check(GetFileAttributesW((ini + L".new").c_str()) == INVALID_FILE_ATTRIBUTES, "no spare file left behind");
    ((void(KEROSENE_CALL*)())GetProcAddress(f, "kerosene_addon_shutdown"))();
    return 0;
}
int wmain(int, wchar_t** v) {
    setvbuf(stdout, nullptr, _IONBF, 0); timeBeginPeriod(1);
    wchar_t full[MAX_PATH]; GetFullPathNameW(v[1], MAX_PATH, full, nullptr); g_dir = full;
    HMODULE vh = LoadLibraryW(L"ViceHook.dll"); if (!vh) return 2;
    g_tick = (void (*)())GetProcAddress(vh, "tick"); g_weapon = (uint32_t*)GetProcAddress(vh, "g_weapon");
    g_shooting = (int*)GetProcAddress(vh, "g_shooting"); g_leave = (void (*)(HMODULE))GetProcAddress(vh, "leave");
    const auto every = [](int) { return 1; }; const auto second = [](int i) { return i % 2 == 0; };
    const uint32_t vf5c = 0xEDDA1BF8, duke = 0x298D4E30, pistol = 0x63701876;
    *(int*)GetProcAddress(vh, "g_quiet") = 1;
    const bool first = v[2][0] == L'1';  // two parts, so they can run at the same time (each with its own folder)
    HMODULE b = load(kBgs); if (!b) return 2;
    *g_weapon = vf5c; idle();
    if (first) {
        burst("BGS alone, a round every frame (the problem)", 17, 47, 1, every);
        burst("BGS alone, a round every second frame", 17, 47, 9, second);
    }
    HMODULE f = load(L"FireRate"); if (!f) return 2; idle(25);
    if (v[2][0] >= L'3') volumes(f, b, v[2][0] == L'4');
    else if (first) {
        burst("with FireRate, a round every frame", 17, 47, 17, every);
        burst("with FireRate, a round every second frame", 17, 47, 9, second);
        burst("with FireRate, rounds in 1, 2, 1, 2 frames", 18, 47, 12, [](int i) { return i % 3 != 2; });
        *g_weapon = duke;
        burst("Duke, a round every frame", 30, 47, 30, every);
        burst("Duke at 125 fps, flag up 3 frames a round, 104 ms apart", 130, 8, 10, [](int i) { return i % 13 < 3; });
        *g_weapon = pistol;
        burst("a gun with no known rate: as BGS does it", 10, 47, 1, every);
    } else {
        burst("with FireRate, a round every frame", 10, 47, 10, every);
        drop(f); idle(5);
        burst("FireRate unloaded: BGS as before", 10, 47, 1, every);
        f = load(L"FireRate"); idle(25);
        burst("FireRate loaded again", 10, 47, 10, every);
        drop(f); drop(b); idle(5);  // the plugin reload key
        b = load(kBgs); f = load(L"FireRate"); idle(25);
        burst("all plugins reloaded (BGS's log starts over)", 10, 47, 10, every);
    }
    drop(f); drop(b); idle(5);
    printf("%s\n", bad ? "FAIL" : "PASS"); return bad;
}
