// The built FireRate.asi with a stand-in game that fires the AdB M350 by the interval in its data.
// held_test <timing data> <folder with FireRate.asi and FireRate.ini> <fps> <rpm> <0 read all the time, 1 read at the shot> [off | slow | even]
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#pragma comment(lib, "winmm.lib")
static double ms() { static LARGE_INTEGER f; if (!f.QuadPart) QueryPerformanceFrequency(&f); LARGE_INTEGER n; QueryPerformanceCounter(&n); return 1000.0 * n.QuadPart / f.QuadPart; }
static int bad;
static void check(bool ok, const char* what, double got) { printf("%s %s (%.4g)\n", ok ? "ok  " : "BAD ", what, got); bad += !ok; }
int wmain(int argc, wchar_t** v) {
    setvbuf(stdout, nullptr, _IONBF, 0); timeBeginPeriod(1);
    const double fps = _wtof(v[3]), rpm = _wtof(v[4]); const bool late = v[5][0] == L'1', off = argc > 6 && !wcscmp(v[6], L"off"), slow = argc > 6 && !wcscmp(v[6], L"slow"), even = argc > 6 && !wcscmp(v[6], L"even");
    const std::wstring dir = v[2], ini = dir + L"\\FireRate.ini"; wchar_t r[16]; swprintf(r, 16, L"%d", (int)rpm);
    WritePrivateProfileStringW(L"lmgs", L"0xD1882243/0xA1A410AF", r, ini.c_str()); WritePrivateProfileStringW(L"general", L"hold_rate", off ? L"0" : L"1", ini.c_str()); WritePrivateProfileStringW(L"general", L"even_rhythm", even ? L"20" : L"0", ini.c_str());
    FILE* f = _wfopen(v[1], L"rb"); if (!f) return 2; fseek(f, 0, SEEK_END); const long n = ftell(f); rewind(f);
    auto* m = (uint8_t*)VirtualAlloc((void*)0x12C800000ull, n + 64, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); if (!m) return 2;
    fread(m, 1, n, f); fclose(f); std::vector<uint8_t> ref(m, m + n);
    HMODULE vh = LoadLibraryW(L"ViceHook.dll"), fr = LoadLibraryW((dir + L"\\FireRate.asi").c_str()); if (!vh || !fr) { puts("load failed"); return 2; }
    auto tick = (void (*)())GetProcAddress(vh, "tick"); auto& weapon = *(uint32_t*)GetProcAddress(vh, "g_weapon"); auto& flag = *(int*)GetProcAddress(vh, "g_shooting"); auto& timer = *(int*)GetProcAddress(vh, "g_gameTime");
    float* interval = (float*)(m + 0x3f440 + 4); const float period = (float)(60.0 / rpm), plain = off ? period : (float)((std::fmax(1.0, std::floor(period * fps + 0.5)) - 0.5) / fps);
    double game = 1000, next = ms(), last = -1e9, taken = 0; double scale = 1; std::vector<double> at; std::vector<int> gaps; int count = 0; float lo = 9, hi = 0;
    auto frame = [&](bool trigger) {
        const double wait = 1000 / fps * (0.9 + 0.2 * rand() / RAND_MAX); next += wait; while (ms() < next) Sleep(1);
        ++count; game += wait * scale; timer = (int)game;
        const double need = (late ? taken : *interval) * 1000.0; flag = trigger && game - last >= need;  // the game's part of the frame
        if (flag) { last = game; taken = *interval; at.push_back(game); gaps.push_back(count); count = 0; if (*interval < lo) lo = *interval; if (*interval > hi) hi = *interval; }
        tick();
    };
    auto run = [&](double t, bool trigger) { at.clear(); gaps.clear(); for (const double e = ms() + t; ms() < e;) frame(trigger); };
    auto rate = [&] { return at.size() < 2 ? 0.0 : 60000.0 * (at.size() - 1) / (at.back() - at[0]); };
    weapon = 0xD1882243; run(6200, false); check(std::fabs(*interval - plain) < (off ? 1e-5 : 0.012), "the plain time before the first round", *interval); taken = *interval;
    run(7000, true); const double got = rate(); printf("   %.0f rounds, interval %.3f to %.3f s\n", (double)at.size(), lo, hi);
    if (off) check(got < rpm * 0.93 && lo == hi, "not held: slower, one fixed time", got); else if (even) { int other = 0; const int k = (int)std::floor(period * fps + 0.5); for (size_t i = 1; i < gaps.size(); ++i) other += gaps[i] != k; check(other <= 1, "even rhythm: gaps that differ", other); check(std::fabs(got / (fps * 60 / k) - 1) < 0.03, "even rhythm: the steady rate", got); } else check(std::fabs(got / rpm - 1) < 0.03, "a long burst at the rate that was set", got);
    run(700, false); check(std::fabs(*interval - plain) < (off ? 1e-5 : 0.012), "the plain time again after the burst", *interval);
    double sum = 0, want = 0; for (int i = 0; i < (slow ? 1 : 6); ++i) { run(400, true); if (at.size() > 1) { sum += at.back() - at[0]; want += (at.size() - 1) * (even ? std::floor(period * fps + 0.5) * 1000 / fps : 60000 / rpm); } run(500, false); }
    if (!off && !slow) check(std::fabs(sum / want - 1) < 0.12, "short bursts, time used against planned", sum / want); check(std::fabs(*interval - plain) < (off ? 1e-5 : 0.012), "and after short bursts", *interval);
    if (slow) { scale = 0.15; run(700, false); lo = 9; hi = 0; run(3000, true); check(lo == hi && std::fabs(lo - period) < 1e-5, "slow motion: left at the plain time", lo); scale = 1; run(900, false); run(4000, true); check(std::fabs(rate() / rpm - 1) < 0.04, "held again afterwards", rate()); }
    run(300, true); weapon = 0x298D4E30; flag = 0; run(200, false); check(std::fabs(*interval - plain) < (off ? 1e-5 : 0.012), "another gun drawn in the middle of a burst", *interval);
    weapon = 0xD1882243; run(300, false); run(300, true);
    FreeLibrary(fr); Sleep(200); check(!memcmp(m, ref.data(), n), "unloaded in the middle of a burst: data exactly as the game's", *interval);
    puts(bad ? "FAIL" : "PASS"); return bad;
}
