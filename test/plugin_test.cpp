// Loads the built FireRate.asi with stand-ins for ViceHook and Kerosene, moves its sliders and checks the timing data.
// plugin_test <timing data> <FireRate.asi> [defaults]   with "defaults": the FireRate.ini beside it is the one that ships.
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <vector>
#include "../include/kerosene_addon.h"
struct Row { std::string label; KeroIntFn fn; void* user; int v; };
static std::vector<Row> g_rows; static uint32_t g_next = 1; static int g_infos; static KeroTextFn g_status;
static uint32_t KEROSENE_CALL mk(void*, const char*) { return g_next++; }
static uint32_t KEROSENE_CALL tog(void*, KeroMenu, const char* l, const char*, int32_t v, KeroToggleFn f, void* u) { g_rows.push_back({l, f, u, v}); return g_next++; }
static uint32_t KEROSENE_CALL in(void*, KeroMenu, const char* l, const char* d, int32_t v, int32_t, int32_t, int32_t, const char*, KeroIntFn f, void* u) { g_rows.push_back({l, f, u, v}); printf("  row %-22s %4d  %s\n", l, v, d); return g_next++; }
static uint32_t KEROSENE_CALL info(void*, KeroMenu, const char* l, const char*, KeroTextFn f, void*) { if (!strcmp(l, "Status")) g_status = f; return g_next++; }
static int g_overlay = -1;
static uint32_t KEROSENE_CALL list(void*, KeroMenu, const char* l, const char*, const char* const*, uint32_t, int32_t v, KeroIntFn, void*) { if (!strcmp(l, "Overlay")) g_overlay = v; return g_next++; }
static uint32_t KEROSENE_CALL any() { return g_next++; }
static uint32_t KEROSENE_CALL zero() { return 0; }
static int bad;
static void check(bool ok, const char* what, float got) { printf("%s %s (%.4f)\n", ok ? "ok  " : "BAD ", what, got); bad += !ok; }
int wmain(int argc, wchar_t** v) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    FILE* f = _wfopen(v[1], L"rb"); fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
    auto* m = (uint8_t*)VirtualAlloc((void*)0x12C800000ull, n + 64, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!m) return 2;
    fread(m, 1, n, f); fclose(f);
    std::vector<uint8_t> ref(m, m + n);
    std::wstring ini = v[2]; ini.replace(ini.size() - 4, 4, L".ini"); WritePrivateProfileStringW(L"general", L"hold_rate", L"0", ini.c_str());  // held_test.cpp is about that
    HMODULE vh = LoadLibraryW(L"ViceHook.dll"), fr = LoadLibraryW(v[2]);
    if (!vh || !fr) { puts("load failed"); return 2; }
    auto tick = (void (*)())GetProcAddress(vh, "tick"); auto* weapon = (uint32_t*)GetProcAddress(vh, "g_weapon");
    auto* valid = (int*)GetProcAddress(vh, "g_playerValid");
    KeroseneApiV1 a; void** p = (void**)&a;
    for (size_t i = 0; i < sizeof(a) / 8; ++i) p[i] = (void*)&zero;
    a.size = sizeof(a); a.abi_major = 1; a.abi_minor = 3; a.context = nullptr;
    a.menu_create = (decltype(a.menu_create))mk; a.add_toggle = (decltype(a.add_toggle))tog; a.add_int = (decltype(a.add_int))in;
    a.add_info = (decltype(a.add_info))info;
    a.add_list = list; a.add_header = (decltype(a.add_header))any; a.add_link = (decltype(a.add_link))any;
    a.add_action = (decltype(a.add_action))any;
    auto init = (int32_t(KEROSENE_CALL*)(const KeroseneApiV1*))GetProcAddress(fr, "kerosene_addon_init");
    check(init(&a) == KEROSENE_OK, "addon starts", 0);
    auto run = [&](int ms) { for (DWORD t = GetTickCount(); GetTickCount() - t < (DWORD)ms;) { tick(); Sleep(20); } };
    auto at = [&](int o) { float x; memcpy(&x, m + o + 4, 4); return x; };
    auto slide = [&](const char* l, int rpm) { for (auto& r : g_rows) if (r.label == l) { r.fn(r.user, rpm); return; } printf("BAD  no row %s\n", l); ++bad; };
    const bool defaults = argc > 3;
    struct W { uint32_t h; const char* row; int off; } ws[] = {
        {0x298D4E30, "Duke 556", 0x43118}, {0x01B42DD9, "Kozlov Hind", 0x42668}, {0x5DD5E66D, "Kozlov KZ-59", 0x42668},
        {0xD20C3144, "AdB FRA", 0x42a40}, {0x1CDD313E, "Hillinger Heathen", 0x42dd0}, {0xB371B958, "Vom Feuer VF-G1", 0x434c0},
        {0xF2FB85F4, "Goodwin LMG 6", 0x3f440}, {0xD1882243, "AdB M350", 0x3f440}, {0x58A6DAA2, "Klose K17 MCD", 0x3f770},
        {0xB46F4EFE, "Girardi ES18", 0x3f788}, {0x78F78BAD, "AdB PD-90", 0x414c8}, {0x42A2194A, "Schlamm DW-9", 0x417f8},
        {0x9B877501, "Vom Feuer VF5", 0x41b28}, {0xEDDA1BF8, "Vom Feuer VF5C", 0x41b28}, {0x817F229B, "Zhang Wu Type 9", 0x41df8},
        {0x241C85A2, "Wortham W-10", 0x42080}, {0x5EA6E528, "BZI Vatra", 0x42098}, {0x3B209582, "Deever Tech DSG", 0x42380}};
    *weapon = 0x298D4E30; run(6500);
    if (defaults) {  // as it ships, nothing may differ from the game until a slider is moved
        check(g_overlay == 0, "the on-screen box is off", (float)g_overlay);
        for (auto& r : g_rows) if (r.label == "Change Fire Rates") check(r.v == 1, "changes are on", (float)r.v);
        for (auto& w : ws) { *weapon = w.h; run(80); check(!memcmp(m, ref.data(), n), w.row, at(w.off)); }
        *weapon = 0x298D4E30; run(60); slide("Duke 556", 725); run(60); check(fabs(at(0x43118) - 60.0f / 725) < 1e-5, "one step up is a real change", at(0x43118));
        slide("Duke 556", 700); run(60); check(!memcmp(m, ref.data(), n), "back at the game's own", at(0x43118));
        printf("%s\n", bad ? "FAIL" : "PASS"); return bad;
    }
    check(fabs(at(0x43118) - 0.1f) < 1e-5, "Duke at its saved 600 rpm after loading", at(0x43118));
    int rpm = 300;
    for (auto& w : ws) { *weapon = w.h; run(60); slide(w.row, rpm); run(60); check(fabs(at(w.off) - 60.0f / rpm) < 1e-5, w.row, at(w.off)); rpm += 25; }
    *weapon = 0x298D4E30; slide("Duke 556", 0); run(60); check(at(0x43118) == 0.0857f, "Duke at 0 = the game's own", at(0x43118));
    slide("Duke 556", 450); run(60);
    float g = 0.0857f; memcpy(m + 0x4311c, &g, 4); run(1500); check(fabs(at(0x43118) - 60.0f / 450) < 1e-5, "set again after the game reset it", at(0x43118));
    slide("Change Fire Rates", 0); run(60); check(!memcmp(m, ref.data(), n), "switched off: data exactly as the game's", at(0x43118));
    slide("Change Fire Rates", 1); run(60); check(fabs(at(0x43118) - 60.0f / 450) < 1e-5, "switched on again", at(0x43118));
    *valid = 0; run(100); *valid = 1; memcpy(m, ref.data(), n); run(6500); check(fabs(at(0x43118) - 60.0f / 450) < 1e-5, "set again after a loading screen", at(0x43118));
    char s[128]; g_status(nullptr, s, 128); printf("status: %s\n", s);
    ((void(KEROSENE_CALL*)())GetProcAddress(fr, "kerosene_addon_shutdown"))();
    FreeLibrary(fr); Sleep(200); check(!GetModuleHandleW(L"FireRate.asi"), "unloads", 0);
    check(!memcmp(m, ref.data(), n), "after unloading: data exactly as the game's", at(0x43118));
    printf("%s\n", bad ? "FAIL" : "PASS"); return bad;
}
