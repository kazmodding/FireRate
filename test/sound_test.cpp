// Which gun sound mod FireRate finds, which menu rows it shows for it, and Realistic Guns' volume. Empty DLLs stand in
// for BGS and VISE, and a few lines here do what Realistic Guns and VISE's menu_bridge.luau do with the menu files.
// sound_test <folder with FireRate.asi, FireRate.ini and empty.dll> <1: what is found, 2: the slider, 3: the game's shots> [real_guns_sound.luau]
// Makes bin\, local\ and the rest in that folder; the parts can run at the same time, each with a folder of its own.
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include "../include/kerosene_addon.h"
static int bad;
static void check(bool ok, const char* what, const std::string& got = "") { printf("%s %s%s%s\n", ok ? "ok  " : "BAD ", what, got.empty() ? "" : ": ", got.c_str()); bad += !ok; }
static std::wstring g_dir;
static bool put(const std::wstring& p, const std::string& s) {  // as VISE does it: in one step
    const std::wstring t = p + L".tmp"; FILE* f = _wfopen(t.c_str(), L"wb"); if (!f) return false;
    fwrite(s.data(), 1, s.size(), f); fclose(f); return MoveFileExW(t.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
}
static std::string get(const std::wstring& p) { std::string s; if (FILE* f = _wfsopen(p.c_str(), L"rb", _SH_DENYNO)) { char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n); fclose(f); } return s; }
static std::wstring menuFile() { return g_dir + L"local\\VISE\\custom_menu.json"; }
static std::wstring cmdFile() { return g_dir + L"local\\VISE\\custom_menu_cmd.json"; }
// ---- Kerosene
struct Row { std::string label; bool shown = true; int value = 0; KeroIntFn fn = nullptr; KeroTextFn text = nullptr; KeroToggleFn flip = nullptr; };
static std::map<uint32_t, Row> g_rows; static uint32_t g_next = 1; static KeroTickFn g_uiTick; static int g_told;
static uint32_t KEROSENE_CALL mk(void*, const char*) { return g_next++; }
static uint32_t KEROSENE_CALL any() { return g_next++; }
static uint32_t KEROSENE_CALL zero() { return 0; }
static uint32_t KEROSENE_CALL tog(void*, KeroMenu, const char* l, const char*, int32_t v, KeroToggleFn f, void*) { g_rows[g_next] = {l, true, v, nullptr, nullptr, f}; return g_next++; }
static uint32_t KEROSENE_CALL num(void*, KeroMenu, const char* l, const char*, int32_t v, int32_t, int32_t, int32_t, const char*, KeroIntFn f, void*) { g_rows[g_next] = {l, true, v, f}; return g_next++; }
static uint32_t KEROSENE_CALL info(void*, KeroMenu, const char* l, const char*, KeroTextFn f, void*) { g_rows[g_next] = {l, true, 0, nullptr, f}; return g_next++; }
static int32_t KEROSENE_CALL show(void*, KeroItem i, int32_t v) { if (!g_rows.count(i)) return KEROSENE_BAD_HANDLE; g_rows[i].shown = v != 0; return 0; }
static int32_t KEROSENE_CALL setInt(void*, KeroItem i, int32_t v) { g_rows[i].value = v; return 0; }
static KeroEventFn g_opened;
static int32_t KEROSENE_CALL sub(void*, uint32_t e, KeroEventFn f, void*) { if (e == KEROSENE_EVENT_MENU_OPENED) g_opened = f; return 1; }
static int32_t KEROSENE_CALL regTick(void*, KeroTickFn f, void*) { g_uiTick = f; return 0; }
static void KEROSENE_CALL notify(void*, const char* s) { ++g_told; printf("    message: %s\n", s); }
static Row& row(const char* l) { for (auto& r : g_rows) if (r.second.label == l) return r.second; printf("BAD  no row %s\n", l); ++bad; static Row none; return none; }
static std::string says(const char* l) { char b[128] = ""; if (row(l).text) row(l).text(nullptr, b, sizeof b); return b; }
// ---- Realistic Guns and menu_bridge.luau
struct Guns {
    bool on = false, answers = true, sorted = false; int volume = 60, clicks = 0; bool dirty = true;
    std::string lastRaw, session; double lastSeq = 0; ULONGLONG nextSync = 0;
    std::string label() const { return "Volume: " + std::to_string(volume) + "%" + (volume == 100 ? " (normal)" : volume == 0 ? " (silent)" : ""); }
    void publish() {
        const std::string l = label();
        const char* other = "{\"id\":\"other_mod\",\"title\":\"Other \\\"mod\\\" [x]\",\"description\":\"\",\"items\":[{\"id\":\"volume\",\"label\":\"Volume: 99%\",\"description\":\"{\",\"type\":\"action\"}]}";
        put(menuFile(), sorted  // another order of the keys, and spaces
            ? "{ \"menus\" : [ {\"description\":\"Make the gun sounds softer.\",\"id\":\"back2back_guns_sound\",\"items\":[{\"description\":\"\",\"id\":\"softer\",\"label\":\"Softer (-10%)\",\"type\":\"action\"},\r\n{\"description\":\"How loud\",\"id\":\"volume\",\"label\":\"" + l + "\",\"type\":\"action\"},{\"id\":\"smoke\",\"value\":true,\"n\":[1,2.5,null]}],\"title\":\"Guns\"}, " + other + " ] }"
            : std::string("{\"menus\":[") + other + ",{\"id\":\"back2back_guns_sound\",\"title\":\"Guns Sound by Back2Back\",\"description\":\"x\",\"items\":[{\"id\":\"volume\",\"label\":\"" + l + "\",\"description\":\"y\",\"type\":\"action\"},{\"id\":\"names\",\"label\":\"Original gun names\",\"description\":\"\",\"type\":\"toggle\",\"value\":false}]}]}");
    }
    static std::string field(const std::string& r, const char* k) {
        size_t p = r.find(std::string("\"") + k + "\":"); if (p == std::string::npos) return "";
        p += strlen(k) + 3; const bool q = r[p] == '"'; if (q) ++p; return r.substr(p, r.find_first_of(q ? "\"" : ",}", p) - p);
    }
    void tick() {
        if (!on) return;
        const std::string raw = get(cmdFile());
        if (!raw.empty() && raw != lastRaw) {
            lastRaw = raw; const double seq = atof(field(raw, "seq").c_str());
            if (seq > 0 && !(field(raw, "session") == session && seq <= lastSeq)) {
                session = field(raw, "session"); lastSeq = seq;
                if (answers && field(raw, "menu_id") == "back2back_guns_sound" && field(raw, "type") == "action") {
                    const std::string i = field(raw, "item_id"); ++clicks;
                    const int v = i == "softer" ? volume - 10 : i == "louder" ? volume + 10 : 100;
                    volume = v < 0 ? 0 : v > 100 ? 100 : v; dirty = true;
                }
            }
        }
        if (dirty && GetTickCount64() >= nextSync) { publish(); dirty = false; nextSync = GetTickCount64() + 250; }
    }
} guns;
static void (*g_tick)();
static void run(int ms) { for (ULONGLONG t = GetTickCount64(); GetTickCount64() - t < (ULONGLONG)ms;) { g_tick(); if (g_uiTick) g_uiTick(nullptr, 0.02); guns.tick(); Sleep(15); } }
static HMODULE fr, vh; static KeroseneApiV1 api; static char* g_mod; static int* g_looks;
static void start(bool kerosene = true) {
    g_rows.clear(); g_uiTick = nullptr; g_opened = nullptr; *g_looks = 0; strcpy(g_mod, "not looked");
    fr = LoadLibraryW((g_dir + L"FireRate.asi").c_str()); if (!fr) { puts("BAD  FireRate did not load"); exit(2); }
    if (kerosene) ((int32_t(KEROSENE_CALL*)(const KeroseneApiV1*))GetProcAddress(fr, "kerosene_addon_init"))(&api);
}
static void stop() {  // as the plugin reload key does it: no kerosene_addon_shutdown
    g_uiTick = nullptr; g_opened = nullptr; ((void (*)(HMODULE))GetProcAddress(vh, "leave"))(fr); FreeLibrary(fr);
}
static bool there(const char* l) { for (auto& r : g_rows) if (r.second.label == l) return r.second.shown; return false; }
static void rows(const char* when, bool bgs, bool rg, bool vol) {  // after a reload: the rows, and one look
    stop(); start(); run(300);
    const bool ok = there("Better Gun Sounds Volume") == bgs && there("Better Gun Sounds: Every Round") == bgs && there("Better Gun Sounds") == bgs &&
                    there("Realistic Guns") == rg && there("Realistic Guns Volume") == vol && there("Gun Sound Mods") == (bgs && rg) && *g_looks == 1;
    check(ok, when, says("Gun Sound Mod"));
}
static void slide(int to, int want, int clicks, int ms) {
    const int before = guns.clicks; row("Realistic Guns Volume").value = to; row("Realistic Guns Volume").fn(nullptr, to); run(ms);
    char w[96]; snprintf(w, sizeof w, "slider to %d%%: volume %d%%, row %d%%, %d click(s)", to, guns.volume, row("Realistic Guns Volume").value, guns.clicks - before);
    check(guns.volume == want && row("Realistic Guns Volume").value == want && guns.clicks - before == clicks, w);
}
// ---- The game's sounds: its function that finds a weapon's sheet, as machine code that starts with the game's own bytes
static uint8_t g_gunSheet[64], g_otherSheet[64];
static const uint8_t* sheetOf(uint32_t id) { return id == 0x1111 ? g_gunSheet : id == 0x2222 ? g_otherSheet : nullptr; }
static void sheet(uint8_t* f, std::initializer_list<uint32_t> names) { uint16_t n = 0; for (uint32_t x : names) memcpy(f + 7 + 12 * n++, &x, 4); memcpy(f + 5, &n, 2); }
static void makeGame(uint8_t* base) {
    sheet(g_gunSheet, {0xE391E9E5, 0x4F485502, 0xE05074C0, 0x12345678}); sheet(g_otherSheet, {0x4F485502, 0x12345678});
    uint8_t c[] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x44, 0x89, 0xC7, 0x48, 0x89, 0xCB, 0xE8, 0x2E, 0xFE, 0xFF, 0xFF, 0x8B, 0xCA, 0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xD0, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0x5F, 0x5E, 0xC3};
    auto* fn = &sheetOf; memcpy(c + 22, &fn, 8);
    uint8_t* at = base + 0x4DD3550; DWORD old; VirtualProtect(at - 0x1000, 0x2000, PAGE_EXECUTE_READWRITE, &old);
    memcpy(at, c, sizeof c); at[18 - 466] = 0xC3; *(void**)(base + 0x764E3A8) = base;
}
static int* g_played; static void** g_hookFn;
static bool heard(uint32_t id, int slot, int kind = 9) {  // does the game play this sound?
    const int before = *g_played;
    ((uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t))*g_hookFn)(1, (uint64_t)kind << 52 | (uint64_t)slot << 32 | id, 3, 4);
    return *g_played > before;
}
static void hold(uint32_t* weapon, uint32_t w) { *weapon = w; run(60); }
static const char kList[] = "local GUN_SET = {\r\n    [0x298D4E30] = \"m4x\", -- M16\r\n    [0x9B877501] = \"smgx\",\r\n}\r\nlocal ALT_SETS = {\r\n    rggran = { close = 4, volume = 1.45, keep = true },\r\n    rgarv = { close = 8 },\r\n}\r\n"
                            "local ALT_GUNS = {\r\n    [0x7115D13A] = \"rggran\", -- MGL\r\n    [0x298D4E30] = \"rgarv\",\r\n}\r\nlocal other = { [0x11111111] = \"no\" }\r\n";
int wmain(int argc, wchar_t** v) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    const bool finding = v[2][0] == L'1', shots = v[2][0] == L'3';
    wchar_t full[MAX_PATH]; GetFullPathNameW(v[1], MAX_PATH, full, nullptr); g_dir = std::wstring(full) + L"\\";
    for (const wchar_t* d : {L"bin", L"bin\\plugins", L"bin\\scripts", L"local", L"local\\VISE"}) CreateDirectoryW((g_dir + d).c_str(), nullptr);
    const std::wstring bgsDll = g_dir + L"BGS - Better Gun Sounds.asi", core = g_dir + L"bin\\vise_core.dll", luau = g_dir + L"bin\\plugins\\vise-luau.asi", script = g_dir + L"bin\\scripts\\real_guns_sound.luau";
    for (auto& d : {bgsDll, core, luau}) CopyFileW((g_dir + L"empty.dll").c_str(), d.c_str(), FALSE);
    DeleteFileW(script.c_str()); DeleteFileW(cmdFile().c_str());
    const std::string bgsIni = "[Mix]\r\nvolume             = 0.35   ; everything, 0 to 3\r\n";
    put(g_dir + L"BGS - Better Gun Sounds.ini", bgsIni);
    SetEnvironmentVariableW(L"LOCALAPPDATA", (g_dir + L"local").c_str());
    guns.publish();  // left by an earlier session
    { HANDLE f = CreateFileW(menuFile().c_str(), FILE_WRITE_ATTRIBUTES, 7, nullptr, OPEN_EXISTING, 0, nullptr); FILETIME t{0, 0x01DC0000}; SetFileTime(f, nullptr, nullptr, &t); CloseHandle(f); }
    vh = LoadLibraryW(L"ViceHook.dll"); if (!vh) return 2;
    g_mod = (char*)GetProcAddress(vh, "g_soundMod"); g_looks = (int*)GetProcAddress(vh, "g_looks");
    g_tick = (void (*)())GetProcAddress(vh, "tick"); auto* weapon = (uint32_t*)GetProcAddress(vh, "g_weapon"); auto* shooting = (int*)GetProcAddress(vh, "g_shooting");
    KeroseneApiV1& a = api; void** p = (void**)&a; for (size_t i = 0; i < sizeof(a) / 8; ++i) p[i] = (void*)&zero;
    a.size = sizeof(a); a.abi_major = 1; a.abi_minor = 2; a.context = nullptr; a.menu_create = (decltype(a.menu_create))mk; a.add_toggle = (decltype(a.add_toggle))tog;
    a.add_int = (decltype(a.add_int))num; a.add_info = (decltype(a.add_info))info; a.add_list = (decltype(a.add_list))any; a.add_header = (decltype(a.add_header))any;
    a.add_link = (decltype(a.add_link))any; a.item_set_visible = show; a.item_set_int = setInt; a.register_tick = regTick; a.notify = notify; a.subscribe = sub;
    g_played = (int*)GetProcAddress(vh, "g_played"); g_hookFn = (void**)GetProcAddress(vh, "g_hookFn"); auto* base = (uint8_t*)((void* (*)())GetProcAddress(vh, "getGameBase"))();
    start();
    *weapon = 0x298D4E30;
    if (finding) {
        rows("no sound mod", false, false, false);
        HMODULE b = LoadLibraryW(bgsDll.c_str()); run(2500);
        check(*g_looks == 1 && !strcmp(g_mod, "none found") && !there("Better Gun Sounds"), "BGS loaded later: not looked at again", g_mod);
        rows("reloaded: BGS", true, false, false);
        HMODULE c = LoadLibraryW(core.c_str()), l = LoadLibraryW(luau.c_str()); rows("BGS, and VISE with only an old menu file", true, false, false);
        put(script, "-- "); rows("BGS and Realistic Guns", true, true, true);
        for (int i = 0; i < 100; ++i) g_uiTick(nullptr, 0.09); check(g_told == 0, "no message in the first 9 seconds");
        for (int i = 0; i < 100; ++i) g_uiTick(nullptr, 0.09); check(g_told == 1, "then one message, once");
        FreeLibrary(b); guns.on = true; rows("only Realistic Guns", false, true, true);
        *shooting = 1; for (int i = 0; i < 12; ++i) { g_tick(); Sleep(30); } *shooting = 0; run(600);  // a burst, for the log line
        DeleteFileW(script.c_str()); rows("its script elsewhere, its page is there", false, true, true);
        guns.on = false; put(menuFile(), "{\"menus\":[{\"id\":\"back2back_guns_sound\",\"items\":[{\"id\":\"vol"); rows("half a menu file", false, false, false);
        put(menuFile(), "{\"menus\":[]}"); rows("its page is gone", false, false, false);
        put(script, "-- "); DeleteFileW(menuFile().c_str()); rows("no menu file yet: no slider", false, true, false);
        guns.on = true; guns.dirty = true; run(300); g_opened(nullptr, nullptr); check(there("Realistic Guns Volume"), "its menu file came: the slider is there when the menu opens");
        guns.on = false; FreeLibrary(l); FreeLibrary(c); rows("VISE gone", false, false, false);
        b = LoadLibraryW(bgsDll.c_str()); stop(); start(false); run(200); check(*g_looks == 1 && !strncmp(g_mod, "BGS", 3), "without Kerosene: looked at once, right away", g_mod);
        CopyFileW((g_dir + L"empty.dll").c_str(), (g_dir + L"Kerosene.asi").c_str(), FALSE); LoadLibraryW((g_dir + L"Kerosene.asi").c_str());
        stop(); start(false); run(4000); check(*g_looks == 0, "Kerosene is there: waits for it", g_mod);
        run(2000); check(*g_looks == 1 && !strncmp(g_mod, "BGS", 3), "it never asked: looked at once after 5 seconds", g_mod);
    } else if (shots) {
        const char* kMute = "Realistic Guns: Mute the Game's Shots";
        makeGame(base); LoadLibraryW(core.c_str()); LoadLibraryW(luau.c_str());
        put(script, "-- "); rows("a script without a list of guns", false, true, true); check(!*g_hookFn, "nothing changed in the game", says("Realistic Guns"));
        put(script, kList); base[0x4DD3550] ^= 1; rows("another version of the game", false, true, true); check(!*g_hookFn, "nothing changed in the game", says("Realistic Guns")); base[0x4DD3550] ^= 1;
        HMODULE b = LoadLibraryW(bgsDll.c_str()); rows("with BGS too", true, true, true); check(!*g_hookFn && !there(kMute), "left to BGS"); FreeLibrary(b);
        hold(weapon, 0); rows("only Realistic Guns", false, true, true); check(*g_hookFn && *(void**)GetProcAddress(vh, "g_hookAt") == base + 0x4A7680 && there(kMute), "the game's sounds ask first");
        hold(weapon, 0x298D4E30); check(heard(0x1111, 0) && heard(0x1111, 1), "its script doesn't run yet: the game's shots stay", says("Realistic Guns"));
        guns.on = true; guns.dirty = true; run(300); check(heard(0x1111, 0), "not looked at all the time");
        hold(weapon, 0x9B877501); check(!heard(0x1111, 0), "it runs, and a gun is drawn: silent", says("Realistic Guns"));
        check(!heard(0x1DD4AE, 0), "the layer all guns share: silent"); check(!heard(0x1111, 1), "other people's shots: silent");
        check(heard(0x1111, 2) && heard(0x1111, 3) && heard(0x1111, 9), "the gun's other sounds stay");
        check(heard(0x2222, 0) && heard(0x2222, 1) && heard(0x3333, 0) && heard(0x1111, 0, 8), "sounds that aren't a gun's stay");
        hold(weapon, 0x7115D13A); check(heard(0x1111, 0) && heard(0x1DD4AE, 0), "a launcher keeps the game's sound"); check(!heard(0x1111, 1), "other people's shots: still silent");
        hold(weapon, 0x11111111); check(heard(0x1111, 0), "a gun that isn't in its lists keeps the game's sound");
        hold(weapon, 0); check(heard(0x1111, 0), "no gun in hand: nothing of the player's is silenced");
        hold(weapon, 0x298D4E30); check(!heard(0x1111, 0), "Duke 556: silent");
        row(kMute).flip(nullptr, 0); run(60); check(heard(0x1111, 0) && heard(0x1111, 1), "switched off: all of the game's shots are back", says("Realistic Guns"));
        row(kMute).flip(nullptr, 1); run(60); check(!heard(0x1111, 0), "switched on again: silent");
        *shooting = 1; for (int i = 0; i < 8; ++i) { g_tick(); heard(0x1111, 0); Sleep(40); } *shooting = 0; run(600);
        if (argc > 3) {  // the real script, only read
            CopyFileW(v[3], script.c_str(), FALSE); SetFileAttributesW(script.c_str(), FILE_ATTRIBUTE_NORMAL); hold(weapon, 0); rows("the real list of guns", false, true, true);
            std::string open;
            for (uint32_t w : {0x298D4E30u, 0x01B42DD9u, 0x5DD5E66Du, 0xD20C3144u, 0x1CDD313Eu, 0xB371B958u, 0xF2FB85F4u, 0xD1882243u, 0x58A6DAA2u, 0xB46F4EFEu, 0x78F78BADu, 0x42A2194Au, 0x9B877501u, 0xEDDA1BF8u, 0x817F229Bu, 0x241C85A2u, 0x5EA6E528u, 0x3B209582u}) {
                hold(weapon, w); if (heard(0x1111, 0)) { char n[16]; snprintf(n, sizeof n, "%08X ", w); open += n; }
            }
            check(open.empty(), "all 18 of FireRate's guns are silenced", open);
            hold(weapon, 0x1FEF3CBD); const bool law = heard(0x1111, 0); hold(weapon, 0x9A605B86); check(law && heard(0x1111, 0), "the launchers in it are not");
        }
    } else {
        LoadLibraryW(core.c_str()); LoadLibraryW(luau.c_str()); put(script, "-- ");
        guns.on = true; run(100); rows("Realistic Guns", false, true, true); check(row("Realistic Guns Volume").value == 60, "the slider shows its 60%");
        slide(30, 30, 3, 1500); slide(45, 40, 1, 900);
        guns.volume = 75; guns.dirty = true; run(1300); g_opened(nullptr, nullptr); check(row("Realistic Guns Volume").value == 75, "changed in its own menu: the slider follows when the menu opens");
        guns.sorted = true; slide(100, 100, 3, 1500); slide(100, 100, 0, 400); slide(0, 0, 10, 4000);
        guns.answers = false; slide(50, 0, 0, 5000); guns.answers = true;
        slide(20, 20, 2, 1200);
        KeroIntFn f = row("Realistic Guns Volume").fn; for (int i = 20; i <= 70; i += 10) { f(nullptr, i); run(40); } run(2500);
        check(guns.volume == 70, "slider held down: ends where it was let go", guns.label());
    }
    check(get(g_dir + L"BGS - Better Gun Sounds.ini") == bgsIni, "BGS's settings file untouched");
    check(GetFileAttributesW((cmdFile() + L".new").c_str()) == INVALID_FILE_ATTRIBUTES, "no spare file left behind");
    if (!finding && !shots) ((void(KEROSENE_CALL*)())GetProcAddress(fr, "kerosene_addon_shutdown"))();
    stop(); check(!GetModuleHandleW(L"FireRate.asi"), "unloads"); if (shots) check(!*g_hookFn, "the game has its sound function back");
    printf("%s\n", bad ? "FAIL" : "PASS"); return bad;
}
