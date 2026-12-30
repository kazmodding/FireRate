// FireRate.asi - per-weapon fire-rate limiter for GTA VI under LarpCity + ViceHook.
//
// How it works: every frame it watches the player's held weapon. When that weapon
// is listed in FireRate.ini and fires, the trigger is held back with
// DISABLE_PLAYER_FIRING until the weapon's target interval (60000 / rpm ms) has
// passed. So it can only make a weapon fire SLOWER than the game does, never faster.
//
// Two parts:
//  - the limiter, a ViceHook script of its own (works with or without Kerosene);
//  - a Kerosene addon (Addons > Fire Rate in Kerosene's menu) that changes the settings
//    live and writes them back to FireRate.ini.
// The plugin has no hotkeys.
//
// ViceHook's exports are looked up at run time (GetProcAddress), so this builds
// without ViceHook.lib and only uses calls ViceHook 0.3.x already has.

#include <windows.h>
#include <tlhelp32.h>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>

#include "../include/kerosene_addon.h"

#define FIRERATE_VERSION "0.5.3"

// ---------------------------------------------------------------------------
// ViceHook API (resolved at run time)
// ---------------------------------------------------------------------------
namespace vh {
using ScriptRegisterFn = void (*)(HMODULE, void (*)());
using ScriptUnregisterFn = void (*)(HMODULE);
using ScriptWaitFn = void (*)(DWORD);
using NativeInitFn = void (*)(uint64_t);
using NativePush64Fn = void (*)(uint64_t);
using NativeCallFn = uint64_t* (*)();
using NativeExistsFn = BOOL (*)(uint64_t);
using DrawRectFn = void (*)(float, float, float, float, uint32_t);
using DrawTextFn = void (*)(const char*, float, float, float, uint32_t, int);
using LogLineFn = void (*)(const char*);
using GetU32Fn = uint32_t (*)();

ScriptRegisterFn scriptRegister;
ScriptUnregisterFn scriptUnregister;
ScriptWaitFn scriptWait;
NativeInitFn nativeInit;
NativePush64Fn nativePush64;
NativeCallFn nativeCall;
NativeExistsFn nativeExists;
DrawRectFn drawRect;
DrawTextFn drawText;
LogLineFn logLine;
GetU32Fn getGameVersion;
GetU32Fn getHookVersion;

template <typename T>
static bool get(HMODULE h, const char* name, T& out) {
    out = reinterpret_cast<T>(GetProcAddress(h, name));
    return out != nullptr;
}

static bool resolve() {
    HMODULE h = GetModuleHandleW(L"ViceHook.dll");
    if (!h) return false;
    bool ok = get(h, "scriptRegister", scriptRegister) && get(h, "scriptUnregister", scriptUnregister) &&
              get(h, "scriptWait", scriptWait) && get(h, "nativeInit", nativeInit) &&
              get(h, "nativePush64", nativePush64) && get(h, "nativeCall", nativeCall) &&
              get(h, "nativeExists", nativeExists);
    // Optional ones: the plugin works without them.
    get(h, "drawRect", drawRect);
    get(h, "drawText", drawText);
    get(h, "logLine", logLine);
    get(h, "getGameVersion", getGameVersion);
    get(h, "getHookVersion", getHookVersion);
    return ok;
}
}  // namespace vh

static void logf(const char* fmt, ...) {
    if (!vh::logLine) return;
    char buf[512];
    int n = snprintf(buf, sizeof(buf), "[FireRate] ");
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf + n, sizeof(buf) - n, fmt, ap);
    va_end(ap);
    vh::logLine(buf);
}

// ---------------------------------------------------------------------------
// Natives (ids from ViceHook's NativeDB for build 1794606036 / Xbox Series 1.0.2.1)
// Every argument and result is made of 8-byte cells; an entity is two cells.
// ---------------------------------------------------------------------------
struct Entity {
    uint64_t a = 0, b = 0;
    bool valid() const { return a != 0 || b != 0; }
};

namespace nid {
constexpr uint64_t PLAYER_PED_ID = 0x6471F11FF69D8A77ull;
constexpr uint64_t GET_PLAYER_INDEX = 0x26A8372BB81C7A4Full;
// GET_CURRENT_PED_WEAPON(ped, Hash* out, int, bool), called the way Kerosene calls it: its hashes are the
// ones in Kerosene's weapons.txt. (_GET_PED_CURRENT_HELD_WEAPON, used in 0.2.0, returns something else.)
constexpr uint64_t GET_CURRENT_PED_WEAPON = 0x465FE2ABC5781BB4ull;
constexpr uint32_t WEAPON_UNARMED = 0x5595784Fu;
constexpr uint64_t IS_PED_SHOOTING = 0x32F80E5ECB9E97D7ull;
constexpr uint64_t IS_PED_RELOADING = 0x739BA6AEDB4EFF39ull;
constexpr uint64_t DISABLE_PLAYER_FIRING = 0x2A060376D68F6D60ull;
constexpr uint64_t GET_PED_AMMO_TYPE_FROM_WEAPON = 0xCD94608B80152C74ull;
constexpr uint64_t GET_PED_AMMO_BY_TYPE = 0xAA86B93EC62DDFCEull;
constexpr uint64_t GET_WEAPONTYPE_GROUP = 0xAE6600DA1235EB35ull;
constexpr uint64_t GET_GAME_TIMER = 0x582C0998B0981713ull;
constexpr uint64_t GET_FRAME_TIME = 0xEB31C3C7A18DFDD6ull;
}  // namespace nid

static void push(uint64_t c) { vh::nativePush64(c); }
static void push(const Entity& e) { vh::nativePush64(e.a); vh::nativePush64(e.b); }
static uint64_t* call() { return vh::nativeCall(); }

static Entity playerPed() {
    vh::nativeInit(nid::PLAYER_PED_ID);
    uint64_t* r = call();
    Entity e;
    e.a = r[0];
    e.b = r[1];
    return e;
}
static int playerIndex() {
    vh::nativeInit(nid::GET_PLAYER_INDEX);
    return static_cast<int>(call()[0]);
}
static uint32_t heldWeapon(const Entity& ped) {
    alignas(16) uint64_t out[2] = {};
    vh::nativeInit(nid::GET_CURRENT_PED_WEAPON);
    push(ped);
    push(static_cast<uint64_t>(reinterpret_cast<uintptr_t>(out)));
    push(0ull);
    push(0ull);
    call();
    uint32_t w = static_cast<uint32_t>(out[0]);
    return w == nid::WEAPON_UNARMED ? 0 : w;
}
static bool pedShooting(const Entity& ped) {
    vh::nativeInit(nid::IS_PED_SHOOTING);
    push(ped);
    return (call()[0] & 0xFF) != 0;
}
static bool pedReloading(const Entity& ped) {
    vh::nativeInit(nid::IS_PED_RELOADING);
    push(ped);
    return (call()[0] & 0xFF) != 0;
}
static void disableFiring(int player, bool arg) {
    vh::nativeInit(nid::DISABLE_PLAYER_FIRING);
    push(static_cast<uint64_t>(static_cast<uint32_t>(player)));
    push(arg ? 1ull : 0ull);
    call();
}
static uint32_t ammoTypeOf(const Entity& ped, uint32_t weapon) {
    vh::nativeInit(nid::GET_PED_AMMO_TYPE_FROM_WEAPON);
    push(ped);
    push(static_cast<uint64_t>(weapon));
    return static_cast<uint32_t>(call()[0]);
}
static int ammoByType(const Entity& ped, uint32_t ammoType) {
    vh::nativeInit(nid::GET_PED_AMMO_BY_TYPE);
    push(ped);
    push(static_cast<uint64_t>(ammoType));
    return static_cast<int>(call()[0]);
}
static uint32_t weaponTypeGroup(uint32_t weapon) {
    vh::nativeInit(nid::GET_WEAPONTYPE_GROUP);
    push(static_cast<uint64_t>(weapon));
    return static_cast<uint32_t>(call()[0]);
}
static int gameTimer() {
    vh::nativeInit(nid::GET_GAME_TIMER);
    return static_cast<int>(call()[0]);
}
static float frameTime() {
    vh::nativeInit(nid::GET_FRAME_TIME);
    float f;
    std::memcpy(&f, call(), sizeof(f));
    return f;
}

// ---------------------------------------------------------------------------
// Settings (FireRate.ini beside FireRate.asi)
// ---------------------------------------------------------------------------
// Jenkins one-at-a-time, lower-cased: the game's joaat (GET_WEAPONTYPE_GROUP returns joaat("GROUP_<name>")).
static uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; ++s) {
        char ch = *s;
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
        h += static_cast<uint8_t>(ch);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}

struct Group {
    const char* id;        // ini section
    const char* title;     // menu page title
    const char* typeName;  // the game's weapon group these weapons are in
    int fallbackDefault;   // default rate when the ini has none
    uint32_t typeHash;
    bool on;
    int defRpm;            // rate for a weapon of this game group that isn't listed (0: the game's own)
    bool dirty;
    KeroMenu page;
};

static Group g_groups[] = {
    {"assault_rifles", "Assault Rifles", "GROUP_RIFLE", 700, 0, false, 0, false, 0},
    {"smgs", "SMGs", "GROUP_SMG", 800, 0, false, 0, false, 0},
    {"lmgs", "LMGs", "GROUP_MG", 650, 0, false, 0, false, 0},
    // Pistols are mostly semi-auto: only the listed ones are limited unless you set a default.
    {"auto_pistols", "Automatic Pistols", "GROUP_PISTOL", 0, 0, false, 0, false, 0},
};
constexpr int kGroupCount = sizeof(g_groups) / sizeof(g_groups[0]);

// Weapon groups that aren't guns (as Kerosene tells them apart).
static const char* const kNotGuns[] = {"GROUP_UNARMED", "GROUP_MELEE", "GROUP_THROWN", "GROUP_PETROLCAN",
                                       "GROUP_FIREEXTINGUISHER", "GROUP_PARACHUTE"};
static const char* const kAllTypeNames[] = {"GROUP_PISTOL", "GROUP_REVOLVER", "GROUP_SMG", "GROUP_RIFLE",
                                            "GROUP_REPEATER", "GROUP_MG", "GROUP_SHOTGUN", "GROUP_SNIPER",
                                            "GROUP_HEAVY", "GROUP_THROWN", "GROUP_MELEE", "GROUP_UNARMED"};

static const char* typeNameOf(uint32_t type) {
    for (const char* n : kAllTypeNames)
        if (joaat(n) == type) return n;
    return "another group";
}
static int groupOfType(uint32_t type) {
    for (int i = 0; i < kGroupCount; ++i)
        if (g_groups[i].typeHash == type) return i;
    return -1;
}

struct Weapon {
    std::vector<uint32_t> hashes;  // the weapon's hash, then any aliases ("0xA/0xB" in the ini)
    std::string key;               // the ini key as written, kept when saving
    int rpm;                       // 0 = leave this weapon at the game's own rate
    int group;                     // index in g_groups
    std::string comment;           // the ini comment as written, kept when saving
    std::string name;              // comment up to " (": the menu label
    std::string realGun;           // the text in brackets, if any
    bool dirty;
};

static const int kRpmMin = 30, kRpmMax = 3000;
static const size_t kMaxWeapons = 512;  // g_weapons never grows past this, so pointers into it stay valid

namespace trace {
static uint32_t g_execRva[4] = {};  // [trace] exec
}
namespace mem {
static bool g_patchAll = true;  // [memory_test] patch_all_copies: also the copies without the neighbours
static float g_target = 0.0f;  // seconds; 0 = put the game's 0.0857 back
}

struct Config {
    bool enabled = true;
    int overlay = 1;           // 0 off, 1 while holding a gun, 2 always
    bool logShots = false;
    int detect = 2;            // 0 ammo count, 1 IS_PED_SHOOTING, 2 both
    int frameCompPct = 50;     // percent of a frame taken off each wait
    bool disableArg = true;    // second argument of DISABLE_PLAYER_FIRING
    float overlayX = 0.74f, overlayY = 0.86f;
    bool generalDirty = false;
} cfg;

// Capacity reserved once (kMaxWeapons): the menu keeps pointers into it.
static std::vector<Weapon> g_weapons;
static std::vector<std::pair<uint32_t, std::string>> g_names;  // Kerosene's weapons.txt, for names
static bool g_haveIni = false;
static ULONGLONG g_lastChange = 0;

static HMODULE g_module;
static std::wstring g_iniPath;

static std::wstring widen(const char* s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s, -1, &w[0], n);
    return w;
}
static std::string narrow(const wchar_t* w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n - 1 : 0, '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    return s;
}
static std::wstring trim(const std::wstring& s) {
    size_t a = s.find_first_not_of(L" \t\r\n");
    if (a == std::wstring::npos) return L"";
    size_t b = s.find_last_not_of(L" \t\r\n");
    return s.substr(a, b - a + 1);
}

static int iniInt(const wchar_t* sec, const wchar_t* key, int def) {
    return static_cast<int>(GetPrivateProfileIntW(sec, key, def, g_iniPath.c_str()));
}
static float iniFloat(const wchar_t* sec, const wchar_t* key, float def) {
    wchar_t buf[64];
    GetPrivateProfileStringW(sec, key, L"", buf, 64, g_iniPath.c_str());
    if (!buf[0]) return def;
    return static_cast<float>(wcstod(buf, nullptr));
}
static std::wstring iniString(const wchar_t* sec, const wchar_t* key, const wchar_t* def) {
    wchar_t buf[128];
    GetPrivateProfileStringW(sec, key, def, buf, 128, g_iniPath.c_str());
    std::wstring s = trim(buf);
    size_t c = s.find_first_of(L";#");
    if (c != std::wstring::npos) s = trim(s.substr(0, c));
    return s;
}
static void iniWrite(const char* sec, const char* key, const std::string& value) {
    WritePrivateProfileStringW(widen(sec).c_str(), widen(key).c_str(), widen(value.c_str()).c_str(),
                               g_iniPath.c_str());
}

static int clampRpm(long rpm) {
    if (rpm <= 0) return 0;
    if (rpm < kRpmMin) return kRpmMin;
    if (rpm > kRpmMax) return kRpmMax;
    return static_cast<int>(rpm);
}

// Names from Kerosene's weapons.txt (mods\Kerosene\weapons.txt), when it's there.
static void loadNames(const std::wstring& modsDir) {
    FILE* f = _wfopen((modsDir + L"Kerosene\\weapons.txt").c_str(), L"rb");
    if (!f) return;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#') continue;
        char* bar = strchr(line, '|');
        if (!bar) continue;
        *bar = 0;
        unsigned long h = strtoul(line, nullptr, 16);
        std::string name = bar + 1;
        while (!name.empty() && (name.back() == '\r' || name.back() == '\n' || name.back() == ' ')) name.pop_back();
        if (h && !name.empty()) g_names.emplace_back(static_cast<uint32_t>(h), name);
    }
    fclose(f);
}
static const char* keroseneName(uint32_t hash) {
    for (const auto& n : g_names)
        if (n.first == hash) return n.second.c_str();
    return nullptr;
}

static void splitComment(Weapon& w) {
    w.name = w.comment;
    w.realGun.clear();
    size_t br = w.comment.find(" (");
    if (br != std::string::npos) {
        w.name = w.comment.substr(0, br);
        size_t close = w.comment.find(')', br);
        w.realGun = w.comment.substr(br + 2, close == std::string::npos ? std::string::npos : close - br - 2);
    }
    if (w.name.empty()) {
        char h[16];
        snprintf(h, sizeof(h), "0x%08X", w.hashes.empty() ? 0u : w.hashes[0]);
        w.name = h;
    }
}

static bool g_loaded = false;

// Loads FireRate.ini once. The limiter script and the Kerosene addon both call it, whichever
// runs first; it never runs twice, because the menu keeps pointers into g_weapons.
static void loadConfig() {
    if (g_loaded) return;
    g_loaded = true;
    for (Group& g : g_groups) g.typeHash = joaat(g.typeName);
    g_weapons.reserve(kMaxWeapons);

    wchar_t path[MAX_PATH * 2];
    GetModuleFileNameW(g_module, path, MAX_PATH * 2);
    g_iniPath = path;
    std::wstring modsDir = g_iniPath.substr(0, g_iniPath.find_last_of(L'\\') + 1);
    size_t dot = g_iniPath.find_last_of(L'.');
    if (dot != std::wstring::npos) g_iniPath.resize(dot);
    g_iniPath += L".ini";
    loadNames(modsDir);

    g_haveIni = GetFileAttributesW(g_iniPath.c_str()) != INVALID_FILE_ATTRIBUTES;
    if (!g_haveIni) {
        logf("no %s: nothing to limit", narrow(g_iniPath.c_str()).c_str());
        cfg.enabled = false;
        return;
    }

    cfg.enabled = iniInt(L"general", L"enabled", 1) != 0;
    cfg.overlay = iniInt(L"general", L"overlay", 1);
    if (cfg.overlay < 0 || cfg.overlay > 2) cfg.overlay = 1;
    cfg.logShots = iniInt(L"general", L"log_shots", 0) != 0;
    std::wstring d = iniString(L"general", L"detect", L"both");
    cfg.detect = d == L"ammo" ? 0 : d == L"shooting" ? 1 : 2;
    cfg.frameCompPct = iniInt(L"general", L"frame_compensation", 50);
    if (cfg.frameCompPct < 0) cfg.frameCompPct = 0;
    if (cfg.frameCompPct > 100) cfg.frameCompPct = 100;
    cfg.disableArg = iniInt(L"general", L"disable_firing_arg", 1) != 0;
    cfg.overlayX = iniFloat(L"general", L"overlay_x", cfg.overlayX);
    cfg.overlayY = iniFloat(L"general", L"overlay_y", cfg.overlayY);
    // 0.4.0 test: the Duke 556's own time between shots, written into the game's memory (0 = the game's).
    mem::g_target = iniFloat(L"memory_test", L"duke556_interval", 0.0f);
    mem::g_patchAll = iniInt(L"memory_test", L"patch_all_copies", 1) != 0;
    {
        std::wstring ex = iniString(L"trace", L"exec", L"");
        int n = 0;
        const wchar_t* q = ex.c_str();
        while (*q && n < 4) {
            while (*q == L' ' || *q == L',' || *q == L'\t') ++q;
            if (!*q || *q == L';') break;
            wchar_t* e = nullptr;
            unsigned long v = wcstoul(q, &e, 16);
            if (e == q) break;
            trace::g_execRva[n++] = static_cast<uint32_t>(v);
            q = e;
        }
        for (; n < 4; ++n) trace::g_execRva[n] = 0;
    }
    if (mem::g_target < 0.0f || mem::g_target > 2.0f) mem::g_target = 0.0f;

    std::vector<wchar_t> buf(64 * 1024);
    for (int gi = 0; gi < kGroupCount; ++gi) {
        Group& g = g_groups[gi];
        std::wstring sec = widen(g.id);
        g.on = iniInt(sec.c_str(), L"enabled", 0) != 0;
        g.defRpm = clampRpm(iniInt(sec.c_str(), L"default", g.fallbackDefault));
        DWORD n = GetPrivateProfileSectionW(sec.c_str(), buf.data(), static_cast<DWORD>(buf.size()), g_iniPath.c_str());
        int count = 0;
        for (const wchar_t* p = buf.data(); n && *p; p += wcslen(p) + 1) {
            std::wstring line = trim(p);
            if (line.empty() || line[0] == L';' || line[0] == L'#') continue;
            size_t eq = line.find(L'=');
            if (eq == std::wstring::npos) continue;
            std::wstring key = trim(line.substr(0, eq));
            std::wstring val = trim(line.substr(eq + 1));
            if (key == L"enabled" || key == L"default") continue;

            Weapon w{};
            // One hash, or several split by '/': the first is the weapon, the rest are aliases.
            size_t start = 0;
            bool bad = false;
            while (start <= key.size()) {
                size_t slash = key.find(L'/', start);
                std::wstring part = trim(key.substr(start, slash == std::wstring::npos ? std::wstring::npos : slash - start));
                wchar_t* end = nullptr;
                unsigned long hash = wcstoul(part.c_str(), &end, 16);
                if (!hash || (end && *end)) { bad = true; break; }
                w.hashes.push_back(static_cast<uint32_t>(hash));
                if (slash == std::wstring::npos) break;
                start = slash + 1;
            }
            if (bad || w.hashes.empty() || g_weapons.size() >= kMaxWeapons) continue;

            w.key = narrow(key.c_str());
            w.rpm = clampRpm(wcstol(val.c_str(), nullptr, 10));
            w.group = gi;
            size_t c = val.find(L';');
            if (c != std::wstring::npos) w.comment = narrow(trim(val.substr(c + 1)).c_str());
            splitComment(w);
            g_weapons.push_back(w);
            if (w.rpm > 0) ++count;
        }
        logf("[%s] %s, %d weapon(s) with a rate, %d rpm for unlisted %s", g.id, g.on ? "on" : "off", count,
             g.defRpm, g.typeName);
    }
    logf("%zu weapon name(s) read from Kerosene's weapons.txt", g_names.size());
}

// Writes what the menu changed back to FireRate.ini (only the changed lines).
static void saveConfig() {
    if (!g_haveIni) return;
    char v[200];
    if (cfg.generalDirty) {
        iniWrite("general", "enabled", cfg.enabled ? "1" : "0");
        snprintf(v, sizeof(v), "%d", cfg.overlay);
        iniWrite("general", "overlay", v);
        iniWrite("general", "detect", cfg.detect == 0 ? "ammo" : cfg.detect == 1 ? "shooting" : "both");
        snprintf(v, sizeof(v), "%d", cfg.frameCompPct);
        iniWrite("general", "frame_compensation", v);
        iniWrite("general", "disable_firing_arg", cfg.disableArg ? "1" : "0");
        iniWrite("general", "log_shots", cfg.logShots ? "1" : "0");
        cfg.generalDirty = false;
    }
    for (Group& g : g_groups) {
        if (!g.dirty) continue;
        iniWrite(g.id, "enabled", g.on ? "1" : "0");
        snprintf(v, sizeof(v), "%d", g.defRpm);
        iniWrite(g.id, "default", v);
        g.dirty = false;
    }
    for (Weapon& w : g_weapons) {
        if (!w.dirty) continue;
        if (w.comment.empty()) snprintf(v, sizeof(v), "%d", w.rpm);
        else snprintf(v, sizeof(v), "%d ; %s", w.rpm, w.comment.c_str());
        iniWrite(g_groups[w.group].id, w.key.c_str(), v);
        w.dirty = false;
    }
}

static void touched() { g_lastChange = GetTickCount64(); }

static const Weapon* findWeapon(uint32_t hash) {
    for (const Weapon& w : g_weapons)
        for (uint32_t h : w.hashes)
            if (h == hash) return &w;
    return nullptr;
}

// The rate a weapon is held to: its own line in the list, or else its game group's default.
struct Target {
    int rpm = 0;                 // 0: the game's own rate
    const Weapon* weapon = nullptr;
    int group = -1;              // index in g_groups, -1 when none applies
    bool byDefault = false;      // the group's default, not a line of its own
};
static Target targetFor(uint32_t hash, uint32_t type) {
    Target t;
    if (!hash) return t;
    if (const Weapon* w = findWeapon(hash)) {
        t.weapon = w;
        t.group = w->group;
        if (g_groups[w->group].on) t.rpm = w->rpm;
        return t;
    }
    int gi = groupOfType(type);
    if (gi >= 0) {
        t.group = gi;
        t.byDefault = true;
        if (g_groups[gi].on) t.rpm = g_groups[gi].defRpm;
    }
    return t;
}

// ---------------------------------------------------------------------------
// Limiter state
// ---------------------------------------------------------------------------
struct State {
    uint32_t weapon = 0;
    uint32_t type = 0;          // GET_WEAPONTYPE_GROUP of the weapon
    bool gun = false;
    uint32_t ammoType = 0;
    int lastAmmo = -1;
    bool lastShootingFlag = false;
    int lastShot = 0;       // game time of the last shot seen
    int nextAllowed = 0;    // trigger held back until this game time
    int intervals[12] = {};
    int nIntervals = 0;
    int headInterval = 0;
    int shots = 0;
    bool ammoWorks = false;     // saw the ammo count drop at least once for this weapon
    bool heldLastFrame = false; // the trigger was held back on the previous frame
    float frameMs = 16.7f;
    int prevNow = 0;            // game time of the previous tick
    // Burst summary for ViceHook.log: shots, first and last shot, ticks held, ticks run.
    int burstShots = 0, burstFirst = 0, burstLast = 0, burstHeld = 0, burstTicks = 0;
    // How often this script runs (ticks a second), next to the game's own frame time.
    int ticksThisSecond = 0, secondStart = 0;
    float tickRate = 0.0f;
} st;

static const KeroseneApiV1* g_api = nullptr;  // set while the Kerosene addon is running

static void resetWeapon(const Entity& ped, uint32_t weapon) {
    st.weapon = weapon;
    st.type = weapon ? weaponTypeGroup(weapon) : 0;
    st.gun = weapon != 0;
    for (const char* n : kNotGuns)
        if (st.type == joaat(n)) st.gun = false;
    st.ammoType = st.gun ? ammoTypeOf(ped, weapon) : 0;
    st.lastAmmo = -1;
    st.lastShootingFlag = false;
    st.nIntervals = st.headInterval = 0;
    st.nextAllowed = 0;
    st.shots = 0;
    st.ammoWorks = false;
    st.heldLastFrame = false;
    st.burstShots = st.burstHeld = st.burstTicks = 0;
}

namespace trace {
static void burstStart();
static void burstEnd(int shots, int spanMs);
}

static void endBurst(int rpm) {
    if (st.burstShots >= 3) {
        int span = st.burstLast - st.burstFirst;
        int avg = span / (st.burstShots - 1);
        logf("burst 0x%08X: %d shots in %d ms, %d ms apart = %d rpm (target %s%d rpm, limiter %s); "
             "script ran %.1f times/s, game frame %.1f ms, trigger held on %d of %d ticks",
             st.weapon, st.burstShots, span, avg, avg > 0 ? 60000 / avg : 0, rpm ? "" : "none, ", rpm,
             cfg.enabled ? "on" : "off", st.tickRate, st.frameMs, st.burstHeld, st.burstTicks);
    }
    if (st.burstShots >= 1) trace::burstEnd(st.burstShots, st.burstLast - st.burstFirst);
    st.burstShots = st.burstHeld = st.burstTicks = 0;
}

static void recordShot(int now, int rpm) {
    if (st.burstShots > 0 && now - st.burstLast >= 400) endBurst(rpm);
    if (st.burstShots == 0) {
        st.burstFirst = now;
        trace::burstStart();
    }
    st.burstLast = now;
    ++st.burstShots;
    int dt = now - st.lastShot;
    if (st.shots > 0 && dt > 0 && dt < 400) {  // part of one burst of fire
        st.intervals[st.headInterval] = dt;
        st.headInterval = (st.headInterval + 1) % 12;
        if (st.nIntervals < 12) ++st.nIntervals;
    } else {
        st.nIntervals = st.headInterval = 0;
    }
    if (cfg.logShots)
        logf("shot 0x%08X dt %d ms, target %d rpm", st.weapon, st.shots > 0 ? dt : -1, rpm);
    st.lastShot = now;
    ++st.shots;
}

static int measuredRpm() {
    if (st.nIntervals < 3) return 0;
    int sum = 0;
    for (int i = 0; i < st.nIntervals; ++i) sum += st.intervals[i];
    return sum > 0 ? static_cast<int>(60000.0 * st.nIntervals / sum + 0.5) : 0;
}

static void weaponLabel(char* out, size_t cap) {
    if (!st.weapon) { snprintf(out, cap, "-"); return; }
    if (const Weapon* w = findWeapon(st.weapon)) { snprintf(out, cap, "%s", w->name.c_str()); return; }
    const char* kn = keroseneName(st.weapon);
    if (kn) snprintf(out, cap, "%s (not in the list)", kn);
    else snprintf(out, cap, "0x%08X (not in the list)", st.weapon);
}

static void targetText(const Target& t, char* out, size_t cap) {
    if (!st.gun) snprintf(out, cap, "-");
    else if (t.rpm && t.byDefault) snprintf(out, cap, "%d rpm (%s default)", t.rpm, g_groups[t.group].title);
    else if (t.rpm) snprintf(out, cap, "%d rpm", t.rpm);
    else if (t.group >= 0 && !g_groups[t.group].on) snprintf(out, cap, "game's own rate (%s off)", g_groups[t.group].title);
    else snprintf(out, cap, "game's own rate");
}

static void drawOverlay(const Target& t, bool limiting) {
    if (!vh::drawText || !vh::drawRect) return;
    if (cfg.overlay == 0) return;
    if (cfg.overlay == 1 && !st.gun) return;
    if (g_api && (g_api->get_state(g_api->context) & KEROSENE_STATE_CLEAN_MODE)) return;

    char name[128], target[96], l1[200], l2[200], l3[160];
    weaponLabel(name, sizeof(name));
    targetText(t, target, sizeof(target));
    snprintf(l1, sizeof(l1), "FireRate  0x%08X  %s", st.weapon, name);
    int m = measuredRpm();
    char mtxt[32];
    if (m) snprintf(mtxt, sizeof(mtxt), "%d rpm", m); else snprintf(mtxt, sizeof(mtxt), "-");
    snprintf(l2, sizeof(l2), "target %s   measured %s%s", target, mtxt,
             t.rpm && !cfg.enabled ? "   (limiter off)" : limiting ? "   [hold]" : "");
    snprintf(l3, sizeof(l3), "%s   detect: %s   frame %.1f ms   script %.0f/s", typeNameOf(st.type),
             st.ammoWorks ? "ammo" : (cfg.detect == 0 ? "ammo (none yet)" : "flag"), st.frameMs, st.tickRate);

    float x = cfg.overlayX, y = cfg.overlayY;
    vh::drawRect(x - 0.005f, y - 0.004f, 0.25f, 0.082f, 0x101418C0);
    vh::drawText(l1, x, y, 0.020f, 0xFFFFFFFF, 0);
    vh::drawText(l2, x, y + 0.026f, 0.020f, t.rpm ? 0xFFD76EFF : 0xB0B8C0FF, 0);
    vh::drawText(l3, x, y + 0.052f, 0.017f, 0x8C96A0FF, 0);
}

// ---------------------------------------------------------------------------
// Memory test: the game's own time between shots (0.4.0, Duke 556 only)
// ---------------------------------------------------------------------------
// The fire interval is data: weapon_metadata.rpf/_common/weaponcontrolgraphstimings.zmt holds a timing
// table per weapon class, and its value 0x297A5E32 is the seconds between shots. The Duke 556's table
// (0x64D1DCD8) has it at 0.0857 s (700 rpm). Each value sits in a record that starts with the tag
// 0xE4DF46D5 and the float right after it; in the Duke's table the records just before and after hold
// 0.258234 and 0.743318. This scans the game's memory for that fingerprint and writes the new interval.
namespace mem {
constexpr uint32_t kTag = 0xE4DF46D5u;
constexpr float kDukeOrig = 0.0857f;
constexpr float kNeighbourA = 0.258234f;  // 0x2132DCD0, the record before
constexpr float kNeighbourB = 0.743318f;  // 0x4109E0E6, the record after

struct Hit {
    uintptr_t addr;   // the float
    DWORD protect;
    float before;
    bool verified;    // the Duke table's neighbouring values are close by
};

static volatile LONG g_busy = 0;
static uintptr_t g_lastAddr = 0;  // where the Duke's value was last written
static volatile LONG g_generation = 0;  // bumped when a scan finishes
static char g_status[160] = "not run yet";
static float g_lastWritten = 0.24f;  // also looked for, so a restore finds a patched copy

static uint32_t bitsOf(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

static bool readSafe(uintptr_t a, void* out, size_t n) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<LPCVOID>(a), out, n, &got) && got == n;
}

static bool hasNear(const uint8_t* buf, size_t len, size_t at, uint32_t bits) {
    size_t lo = at > 0x100 ? at - 0x100 : 0;
    size_t hi = at + 0x100 < len ? at + 0x100 : len;
    for (size_t i = lo & ~size_t(3); i + 4 <= hi; i += 4) {
        uint32_t v;
        memcpy(&v, buf + i, 4);
        if (v == bits) return true;
    }
    return false;
}

static void hexdump(uintptr_t a) {
    uint8_t b[64];
    if (!readSafe(a - 24, b, sizeof(b))) return;
    char line[64 * 3 + 1];
    for (int i = 0; i < 64; ++i) snprintf(line + i * 3, 4, "%02X ", b[i]);
    logf("  %p-24: %s", reinterpret_cast<void*>(a), line);
}

static DWORD WINAPI scanThread(LPVOID) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    const ULONGLONG t0 = GetTickCount64();
    const float target = g_target > 0.0f ? g_target : kDukeOrig;
    const uint32_t want[3] = {bitsOf(kDukeOrig), bitsOf(target), bitsOf(g_lastWritten)};
    const uint32_t nA = bitsOf(kNeighbourA), nB = bitsOf(kNeighbourB);
    std::vector<Hit> hits;
    int candidates = 0;
    unsigned long long scanned = 0;
    std::vector<uint8_t> buf;

    // Pass 1 looks where the table was last time (the game keeps it in its own memory, about 4.7 GB up);
    // pass 2, only when pass 1 finds nothing, everything else. Graphics memory (write-combined or
    // uncached) is skipped: it is very slow to read and holds no game data.
    auto scanRange = [&](uintptr_t lo, uintptr_t hi, uintptr_t skipLo, uintptr_t skipHi) {
        uintptr_t a = lo;
        MEMORY_BASIC_INFORMATION mbi;
        while (a < hi && VirtualQuery(reinterpret_cast<LPCVOID>(a), &mbi, sizeof(mbi)) == sizeof(mbi)) {
            uintptr_t base = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
            uintptr_t next = base + mbi.RegionSize;
            DWORD pr = mbi.Protect & 0xFF;
            bool readable = mbi.State == MEM_COMMIT && !(mbi.Protect & (PAGE_GUARD | PAGE_NOCACHE | PAGE_WRITECOMBINE)) &&
                            (pr == PAGE_READWRITE || pr == PAGE_WRITECOPY || pr == PAGE_READONLY ||
                             pr == PAGE_EXECUTE_READWRITE || pr == PAGE_EXECUTE_READ);
            uintptr_t from = base > lo ? base : lo, to = next < hi ? next : hi;
            if (readable && mbi.Type != MEM_IMAGE && !(from >= skipLo && to <= skipHi)) {
                const size_t chunk = 4u << 20;
                for (uintptr_t c = from; c < to; c += chunk) {
                    size_t n = static_cast<size_t>(to - c < chunk + 0x200 ? to - c : chunk + 0x200);
                    if (c + n > next) n = static_cast<size_t>(next - c);
                    buf.resize(n);
                    if (!readSafe(c, buf.data(), n)) continue;
                    scanned += n;
                    size_t stop = n < chunk + 8 ? n : chunk + 8;
                    const uint8_t* p0 = buf.data();
                    const uint8_t* q = p0;
                    while (q + 8 <= p0 + stop) {
                        q = static_cast<const uint8_t*>(memchr(q, 0xD5, (p0 + stop) - q));  // kTag's low byte
                        if (!q || q + 8 > p0 + stop) break;
                        size_t i = static_cast<size_t>(q - p0);
                        ++q;
                        if (i & 3) continue;
                        uint32_t tag;
                        memcpy(&tag, p0 + i, 4);
                        if (tag != kTag) continue;
                        uint32_t v;
                        memcpy(&v, p0 + i + 4, 4);
                        if (v != want[0] && v != want[1] && v != want[2]) continue;
                        ++candidates;
                        bool ok = hasNear(p0, n, i, nA) && hasNear(p0, n, i, nB);
                        float f;
                        memcpy(&f, &v, 4);
                        hits.push_back({c + i + 4, mbi.Protect, f, ok});
                    }
                }
            }
            if (next <= a) break;
            a = next;
        }
    };
    auto anyVerified = [&] {
        for (const Hit& h : hits)
            if (h.verified) return true;
        return false;
    };

    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t minA = reinterpret_cast<uintptr_t>(si.lpMinimumApplicationAddress);
    const uintptr_t maxA = reinterpret_cast<uintptr_t>(si.lpMaximumApplicationAddress);
    uintptr_t near0 = g_lastAddr ? (g_lastAddr > (512ull << 20) ? g_lastAddr - (512ull << 20) : minA) : 0x100000000ull;
    uintptr_t near1 = g_lastAddr ? g_lastAddr + (512ull << 20) : 0x200000000ull;
    scanRange(near0, near1, 0, 0);
    int pass = 1;
    if (!anyVerified()) {
        pass = 2;
        scanRange(minA, maxA, near0, near1);
    }

    int written = 0, verifiedCount = 0;
    for (const Hit& h : hits) {
        if (h.verified) ++verifiedCount;
        if (!h.verified && !g_patchAll) {
            logf("memory: copy at %p (protect 0x%lX, %.4f s) has no Duke neighbours: left alone", reinterpret_cast<void*>(h.addr),
                 h.protect, h.before);
            hexdump(h.addr);
            continue;
        }
        DWORD old = 0;
        bool needProtect = (h.protect & 0xFF) == PAGE_READONLY || (h.protect & 0xFF) == PAGE_EXECUTE_READ;
        if (needProtect) VirtualProtect(reinterpret_cast<LPVOID>(h.addr), 4, PAGE_READWRITE, &old);
        SIZE_T put = 0;
        bool ok = WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<LPVOID>(h.addr), &target, 4, &put) && put == 4;
        if (needProtect) VirtualProtect(reinterpret_cast<LPVOID>(h.addr), 4, old, &old);
        float back = 0;
        readSafe(h.addr, &back, 4);
        if (ok && back == target) {
            ++written;
            if (h.verified) g_lastAddr = h.addr;
        }
        logf("memory: Duke 556 interval at %p (protect 0x%lX, %s): %.4f s -> %.4f s, %s", reinterpret_cast<void*>(h.addr),
             h.protect, h.verified ? "Duke table" : "copy without the neighbours", h.before, back,
             ok && back == target ? "written" : "NOT written");
        hexdump(h.addr);
    }
    if (written) g_lastWritten = target;
    snprintf(g_status, sizeof(g_status), "%d copy(s) found (%d in the Duke table), %d set to %.3f s (%d rpm)",
             static_cast<int>(hits.size()), verifiedCount, written, target, static_cast<int>(60.0f / target + 0.5f));
    logf("memory: scanned %.1f GB in %llu ms (%s): %d tag+value match(es); %s", scanned / 1073741824.0,
         GetTickCount64() - t0, pass == 1 ? "near the last place" : "everywhere", candidates, g_status);
    InterlockedIncrement(&g_generation);
    InterlockedExchange(&g_busy, 0);
    return 0;
}

static void startScan(const char* why) {
    if (InterlockedCompareExchange(&g_busy, 1, 0) != 0) return;
    snprintf(g_status, sizeof(g_status), "searching...");
    logf("memory: searching for the Duke 556's interval (%s), target %.4f s", why, g_target);
    HANDLE t = CreateThread(nullptr, 0, scanThread, nullptr, 0, nullptr);
    if (t) CloseHandle(t);
    else InterlockedExchange(&g_busy, 0);
}
}  // namespace mem

// 0.4.4 test: the gunshot sound keeps the vanilla pace though the shots don't. Find numbers that could be
// the Duke 556's vanilla rate (0.0857 s, 85.7 ms, 11.67 shots/s, 700 rpm, 0.0857 as a double), keep only
// the ones that go away when the Duke is put away and come back when it is drawn again, then set those to
// the test rate a few at a time. (0.4.3 set all 19,000 matches at once and crashed the game.)
namespace snd {
enum Kind { kSec, kMs, kPerSec, kRpm, kDouble, kKinds };
static const char* const kKindName[kKinds] = {"seconds 0.0857", "milliseconds 85.7", "shots/s 11.67", "rpm 700",
                                               "double 0.0857"};
constexpr size_t kBatch = 8;
struct Cand {
    uintptr_t addr;
    uint8_t kind;
    uint64_t orig;     // the bits found (4 or 8 bytes)
    uint64_t written;  // what a batch wrote, 0 = not written
};
static std::vector<Cand> g_cands;
static volatile LONG g_busy = 0;
static int g_stage = 0;      // 0 nothing, 1 searched with the Duke, 2 checked with fists, 3 checked with the Duke again
static size_t g_next = 0;    // next candidate for a batch
static char g_status[200] = "step 1 not run yet";

static uint32_t fb(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static uint64_t db(double d) { uint64_t u; memcpy(&u, &d, 8); return u; }
static size_t sizeOf(const Cand& h) { return h.kind == kDouble ? 8 : 4; }
static bool holdsOrig(const Cand& h) {
    uint64_t now = 0;
    return mem::readSafe(h.addr, &now, sizeOf(h)) && now == h.orig;
}

static void where(uintptr_t a, char* out, size_t cap) {
    HMODULE m = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(a), &m) && m) {
        wchar_t w[MAX_PATH];
        DWORD n = GetModuleFileNameW(m, w, MAX_PATH);
        const wchar_t* b = w;
        for (DWORD i = 0; i < n; ++i)
            if (w[i] == L'\\' || w[i] == L'/') b = w + i + 1;
        snprintf(out, cap, "%ls+0x%llX", b, static_cast<unsigned long long>(a - reinterpret_cast<uintptr_t>(m)));
    } else {
        snprintf(out, cap, "heap");
    }
}
static double valueOf(const Cand& h, uint64_t bits) {
    if (h.kind == kDouble) { double d; memcpy(&d, &bits, 8); return d; }
    float f; uint32_t u = static_cast<uint32_t>(bits); memcpy(&f, &u, 4); return f;
}
static void counts(char* out, size_t cap, const char* lead) {
    int c[kKinds] = {};
    for (const Cand& h : g_cands) ++c[h.kind];
    snprintf(out, cap, "%s: %zu left (%d s, %d ms, %d shots/s, %d rpm, %d double)", lead, g_cands.size(), c[kSec],
             c[kMs], c[kPerSec], c[kRpm], c[kDouble]);
}

static DWORD WINAPI findThread(LPVOID) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    const ULONGLONG t0 = GetTickCount64();
    // Narrow ranges: 0.0857 itself and 60/700 = 0.085714, and the same rate in the other units.
    const uint32_t lo[4] = {fb(0.085695f), fb(85.695f), fb(11.665f), fb(700.0f)};
    const uint32_t hi[4] = {fb(0.085720f), fb(85.720f), fb(11.670f), fb(700.0f)};
    const uint64_t dlo = db(0.085695), dhi = db(0.085720);
    const uint32_t dhlo = static_cast<uint32_t>(dlo >> 32), dhhi = static_cast<uint32_t>(dhi >> 32);
    // FireRate's own memory is skipped: in 0.4.4 the search found its own list of earlier finds (each one
    // holds the value it found), and those passed the fists/Duke checks.
    std::vector<Cand> found;
    found.reserve(200000);
    std::vector<uint8_t> buf(4u << 20);
    const uintptr_t fLo = reinterpret_cast<uintptr_t>(found.data()), fHi = fLo + found.capacity() * sizeof(Cand);
    const uintptr_t bLo = reinterpret_cast<uintptr_t>(buf.data()), bHi = bLo + buf.size();
    auto own = [&](uintptr_t x) { return (x >= fLo && x < fHi) || (x >= bLo && x < bHi); };
    unsigned long long scanned = 0;
    const uintptr_t skip = mem::g_lastAddr;  // the timing table's value: already ours

    SYSTEM_INFO si;
    GetSystemInfo(&si);
    uintptr_t a = reinterpret_cast<uintptr_t>(si.lpMinimumApplicationAddress);
    const uintptr_t end = reinterpret_cast<uintptr_t>(si.lpMaximumApplicationAddress);
    MEMORY_BASIC_INFORMATION mbi;
    while (a < end && VirtualQuery(reinterpret_cast<LPCVOID>(a), &mbi, sizeof(mbi)) == sizeof(mbi)) {
        uintptr_t base = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
        uintptr_t next = base + mbi.RegionSize;
        DWORD pr = mbi.Protect & 0xFF;
        bool readable = mbi.State == MEM_COMMIT && !(mbi.Protect & (PAGE_GUARD | PAGE_NOCACHE | PAGE_WRITECOMBINE)) &&
                        (pr == PAGE_READWRITE || pr == PAGE_WRITECOPY || pr == PAGE_READONLY ||
                         pr == PAGE_EXECUTE_READWRITE || pr == PAGE_EXECUTE_READ);
        if (readable) {
            const size_t chunk = 4u << 20;
            for (uintptr_t c = base; c < next; c += chunk) {
                size_t n = static_cast<size_t>(next - c < chunk ? next - c : chunk);
                if (own(c) || own(c + n - 1)) continue;
                if (!mem::readSafe(c, buf.data(), n)) continue;
                scanned += n;
                const uint8_t* p0 = buf.data();
                for (size_t i = 0; i + 4 <= n; i += 4) {
                    uint32_t v;
                    memcpy(&v, p0 + i, 4);
                    if (v < lo[0]) continue;
                    for (int k = 0; k < 3; ++k) {  // 700 rpm (k = 3) left out: far too common
                        if (v < lo[k] || v > hi[k]) continue;
                        if (c + i != skip && found.size() < 200000)
                            found.push_back({c + i, static_cast<uint8_t>(k), v, 0});
                        break;
                    }
                    if ((i & 7) == 4 && v >= dhlo && v <= dhhi) {
                        uint64_t d;
                        memcpy(&d, p0 + i - 4, 8);
                        if (d >= dlo && d <= dhi && found.size() < 200000) found.push_back({c + i - 4, kDouble, d, 0});
                    }
                }
            }
        }
        if (next <= a) break;
        a = next;
    }
    g_cands.swap(found);
    g_stage = 1;
    g_next = 0;
    counts(g_status, sizeof(g_status), "step 1 (Duke in hand)");
    logf("sound: scanned %.1f GB in %llu ms; %s", scanned / 1073741824.0, GetTickCount64() - t0, g_status);
    InterlockedExchange(&g_busy, 0);
    return 0;
}

static void step1() {
    if (InterlockedCompareExchange(&g_busy, 1, 0) != 0) return;
    // Wipe and free the last list, so its values are not found again.
    for (Cand& h : g_cands) h = Cand{};
    std::vector<Cand>().swap(g_cands);
    g_stage = 0;
    snprintf(g_status, sizeof(g_status), "step 1: searching...");
    logf("sound: step 1, searching memory with the Duke 556 in hand");
    HANDLE t = CreateThread(nullptr, 0, findThread, nullptr, 0, nullptr);
    if (t) CloseHandle(t);
    else InterlockedExchange(&g_busy, 0);
}

// Step 2 (fists): keep only what no longer holds the value. Step 3 (Duke again): keep only what holds it again.
static void filter(int stage) {
    if (g_busy) return;
    // Steps 2 and 3 can be repeated in turn (fists, Duke, fists, Duke...) to narrow the list further.
    bool ok = stage == 2 ? (g_stage == 1 || g_stage == 3) : g_stage == 2;
    if (!ok) {
        snprintf(g_status, sizeof(g_status), g_stage == 0 ? "run step 1 first" : stage == 2 ? "run step 3 next" : "run step 2 next");
        return;
    }
    std::vector<Cand> keep;
    for (const Cand& h : g_cands)
        if (holdsOrig(h) == (stage == 3)) keep.push_back(h);
    g_cands.swap(keep);
    g_stage = stage;
    g_next = 0;
    counts(g_status, sizeof(g_status), stage == 2 ? "step 2 (fists)" : "step 3 (Duke again)");
    logf("sound: %s", g_status);
    if (stage == 3 && g_cands.size() <= 400) {
        for (size_t i = 0; i < g_cands.size() && i < 200; ++i) {
            char w[96];
            where(g_cands[i].addr, w, sizeof(w));
            logf("sound: #%zu %s at %p (%s)", i + 1, kKindName[g_cands[i].kind], reinterpret_cast<void*>(g_cands[i].addr), w);
            if (i < 40) mem::hexdump(g_cands[i].addr);
        }
    }
}

static bool writeBits(uintptr_t a, const void* src, size_t n) {
    SIZE_T done = 0;
    if (WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<LPVOID>(a), src, n, &done) && done == n) return true;
    DWORD old = 0;
    if (!VirtualProtect(reinterpret_cast<LPVOID>(a), n, PAGE_READWRITE, &old)) return false;
    bool ok = WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<LPVOID>(a), src, n, &done) && done == n;
    VirtualProtect(reinterpret_cast<LPVOID>(a), n, old, &old);
    return ok;
}

// Sets the next few candidates (logged before each write, so a crash names the last one).
static void nextBatch(float target) {
    if (g_busy) return;
    if (g_stage != 3) {
        snprintf(g_status, sizeof(g_status), "run steps 1 to 3 first");
        return;
    }
    if (g_next >= g_cands.size()) {
        snprintf(g_status, sizeof(g_status), "all %zu candidate(s) done", g_cands.size());
        return;
    }
    size_t first = g_next, done = 0;
    for (; g_next < g_cands.size() && g_next - first < kBatch; ++g_next) {
        Cand& h = g_cands[g_next];
        if (!holdsOrig(h)) {
            logf("sound: #%zu at %p no longer holds the value: skipped", g_next + 1, reinterpret_cast<void*>(h.addr));
            continue;
        }
        uint64_t w = 0;
        if (h.kind == kDouble) w = db(static_cast<double>(target));
        else {
            float f = h.kind == kSec ? target : h.kind == kMs ? target * 1000.0f
                    : h.kind == kPerSec ? 1.0f / target : 60.0f / target;
            w = fb(f);
        }
        logf("sound: #%zu %s at %p: %.6f -> %.6f", g_next + 1, kKindName[h.kind], reinterpret_cast<void*>(h.addr),
             valueOf(h, h.orig), valueOf(h, w));
        if (writeBits(h.addr, &w, sizeOf(h))) { h.written = w; ++done; }
    }
    snprintf(g_status, sizeof(g_status), "candidates %zu to %zu set (%zu written), %zu of %zu done", first + 1, g_next,
             done, g_next, g_cands.size());
    logf("sound: %s", g_status);
}

static void undoAll() {
    if (g_busy) return;
    int done = 0;
    for (Cand& h : g_cands) {
        if (!h.written) continue;
        uint64_t now = 0;
        if (mem::readSafe(h.addr, &now, sizeOf(h)) && now == h.written && writeBits(h.addr, &h.orig, sizeOf(h))) ++done;
        h.written = 0;
    }
    if (g_stage == 3) g_next = 0;
    snprintf(g_status, sizeof(g_status), "%d candidate(s) put back", done);
    logf("sound: %s", g_status);
}
}  // namespace snd

// 0.5.0 fire trace: hardware breakpoints (the CPU's 4 debug registers) on the Duke 556's timing value and
// on its audio object (weapon_autorifle_carbine in the game's audio data). Each time game code reads one
// of them, the code's address is counted. After each of the player's bursts the log lists which code read
// what and how often, next to the number of shots: code that runs once per bang is the sound's trigger.
namespace trace {
constexpr int kSlots = 4;
// 0.5.0 showed the timing value is read by one piece of code (larp-image+0x4E8A31) and the audio object
// not at all while firing, so 0.5.1 watches only the audio object, also when the gun is drawn or put away.
// 0.5.1 showed the audio object is not read after loading either, so 0.5.2 watches the Duke's sound bank
// (gun_shot_autorifle_carbine_v2.awc) where it sits in memory: its header is read to find a sound in it.
static const char* const kSlotName[kSlots] = {"sound bank +0x04", "sound bank +0x08", "sound bank +0x0C",
                                              "sound bank +0x10"};
// The bank's first 16 bytes, XORed with 0x5A so that FireRate holds no plain copy that the search would find.
static const uint8_t kBankEnc[16] = {0x1B, 0x1E, 0x1B, 0x0E, 0x5B, 0x5A, 0x7B, 0xA5, 0x3C, 0x5A, 0x5A, 0x5A, 0xF2, 0x54, 0x5A, 0x5A};
static bool bankAt(const uint8_t* p) {
    for (int i = 0; i < 16; ++i)
        if ((p[i] ^ 0x5A) != kBankEnc[i]) return false;
    return true;
}
static uintptr_t g_watch[kSlots] = {};
// 0.5.3: [trace] exec = up to 4 code addresses (offsets into the game's code, larp-image-*.dll) to count
// calls of instead: each call is logged by its caller, with how many different objects (first argument)
// and which second-argument values it was called with during each burst.
static bool g_exec[kSlots] = {};
static char g_label[kSlots][48] = {};
constexpr int kSet = 2048, kHist = 64;
struct Stats {
    volatile LONG64 objs[kSet];
    volatile LONG nObjs;
    volatile LONG64 val[kHist];
    volatile LONG cnt[kHist];
    volatile LONG calls;
};
static Stats g_stats[kSlots];
static void statsAdd(int slot, uint64_t rcx, uint64_t rdx) {
    Stats& st = g_stats[slot];
    InterlockedIncrement(&st.calls);
    LONG64 k = static_cast<LONG64>(rcx | 1);
    unsigned h = static_cast<unsigned>((rcx >> 4) ^ (rcx >> 17)) % kSet;
    for (int n = 0; n < 64; ++n, h = (h + 1) % kSet) {
        LONG64 cur = st.objs[h];
        if (cur == k) break;
        if (cur == 0) {
            if (InterlockedCompareExchange64(&st.objs[h], k, 0) == 0) { InterlockedIncrement(&st.nObjs); break; }
            if (st.objs[h] == k) break;
        }
    }
    LONG64 v = static_cast<LONG64>(static_cast<uint32_t>(rdx)) + 1;
    for (int i = 0; i < kHist; ++i) {
        LONG64 cur = st.val[i];
        if (cur == v) { InterlockedIncrement(&st.cnt[i]); return; }
        if (cur == 0) {
            if (InterlockedCompareExchange64(&st.val[i], v, 0) == 0 || st.val[i] == v) { InterlockedIncrement(&st.cnt[i]); return; }
        }
    }
}
static void statsReset(int slot) {
    Stats& st = g_stats[slot];
    for (auto& o : st.objs) o = 0;
    for (int i = 0; i < kHist; ++i) { st.val[i] = 0; st.cnt[i] = 0; }
    st.nObjs = 0;
    st.calls = 0;
}
static volatile LONG g_on = 0;
static char g_status[200] = "off";
static PVOID g_veh = nullptr;

struct Entry {
    volatile LONG64 rip;  // 0 = free
    int slot;
    volatile LONG total, burst;
    uintptr_t stack[6];
    volatile LONG logged;
};
constexpr int kEntries = 512;
static Entry g_tab[kEntries];
static volatile LONG g_overflow = 0;

static bool isCode(uintptr_t a) {
    MEMORY_BASIC_INFORMATION m;
    if (a < 0x10000 || VirtualQuery(reinterpret_cast<LPCVOID>(a), &m, sizeof(m)) != sizeof(m)) return false;
    DWORD pr = m.Protect & 0xFF;
    return m.State == MEM_COMMIT && (pr == PAGE_EXECUTE_READ || pr == PAGE_EXECUTE_READWRITE || pr == PAGE_EXECUTE);
}

static void record(int slot, uintptr_t rip, uintptr_t rsp) {
    unsigned h = static_cast<unsigned>((rip >> 2) ^ (rip >> 13) ^ slot) % kEntries;
    for (int n = 0; n < kEntries; ++n, h = (h + 1) % kEntries) {
        Entry& e = g_tab[h];
        LONG64 key = static_cast<LONG64>(rip);
        LONG64 cur = e.rip;
        if (cur == 0) {
            if (InterlockedCompareExchange64(&e.rip, -1, 0) == 0) {  // claim, fill, publish
                e.slot = slot;
                int k = 0;
                for (int i = 0; i < 96 && k < 6; ++i) {
                    uintptr_t v = 0;
                    if (!mem::readSafe(rsp + i * 8, &v, 8)) break;
                    if (isCode(v)) e.stack[k++] = v;
                }
                InterlockedExchange(&e.total, 1);
                InterlockedExchange(&e.burst, 1);
                InterlockedExchange64(&e.rip, key);
                return;
            }
            cur = e.rip;
        }
        while (cur == -1) cur = e.rip;
        if (cur == key && e.slot == slot) {
            InterlockedIncrement(&e.total);
            InterlockedIncrement(&e.burst);
            return;
        }
    }
    InterlockedIncrement(&g_overflow);
}

static LONG CALLBACK veh(PEXCEPTION_POINTERS ep) {
    if (ep->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP) return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT* c = ep->ContextRecord;
    DWORD64 hit = c->Dr6 & 0xF;
    if (!hit) return EXCEPTION_CONTINUE_SEARCH;
    for (int i = 0; i < kSlots; ++i) {
        if (!(hit & (1ull << i))) continue;
        if (g_exec[i]) {
            uintptr_t ret = *reinterpret_cast<const uintptr_t*>(c->Rsp);  // at a function's first instruction
            record(i, ret, static_cast<uintptr_t>(c->Rsp) + 8);
            statsAdd(i, c->Rcx, c->Rdx);
            c->EFlags |= 0x10000;  // resume flag: run the instruction without stopping on it again
        } else {
            record(i, static_cast<uintptr_t>(c->Rip), static_cast<uintptr_t>(c->Rsp));
        }
    }
    c->Dr6 = 0;
    return EXCEPTION_CONTINUE_EXECUTION;
}

// Sets (or clears) the debug registers on every thread of the game but this one.
static int applyAll(bool set) {
    DWORD64 dr7 = 0;
    for (int i = 0; i < kSlots; ++i)
        if (set && g_watch[i])
            dr7 |= (1ull << (i * 2)) | (g_exec[i] ? 0 : (3ull << (16 + i * 4)) | (3ull << (18 + i * 4)));  // execute, or read/write 4 bytes
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    THREADENTRY32 te;
    te.dwSize = sizeof(te);
    int n = 0;
    const DWORD pid = GetCurrentProcessId(), self = GetCurrentThreadId();
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != pid || te.th32ThreadID == self) continue;
        HANDLE t = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_SET_CONTEXT, FALSE, te.th32ThreadID);
        if (!t) continue;
        if (SuspendThread(t) != static_cast<DWORD>(-1)) {
            CONTEXT c = {};
            c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
            if (GetThreadContext(t, &c)) {
                c.Dr0 = set ? g_watch[0] : 0;
                c.Dr1 = set ? g_watch[1] : 0;
                c.Dr2 = set ? g_watch[2] : 0;
                c.Dr3 = set ? g_watch[3] : 0;
                c.Dr6 = 0;
                c.Dr7 = dr7;
                if (SetThreadContext(t, &c)) ++n;
            }
            ResumeThread(t);
        }
        CloseHandle(t);
    }
    CloseHandle(snap);
    return n;
}

// The game's code: the biggest larp-image-*.dll loaded.
static uintptr_t gameImage() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
    if (snap == INVALID_HANDLE_VALUE) return 0;
    MODULEENTRY32W me;
    me.dwSize = sizeof(me);
    uintptr_t best = 0;
    DWORD bestSize = 0;
    for (BOOL ok = Module32FirstW(snap, &me); ok; ok = Module32NextW(snap, &me))
        if (wcsncmp(me.szModule, L"larp-image-", 11) == 0 && me.modBaseSize > bestSize) {
            best = reinterpret_cast<uintptr_t>(me.modBaseAddr);
            bestSize = me.modBaseSize;
        }
    CloseHandle(snap);
    return best;
}

static bool armExec() {
    int any = 0;
    for (int i = 0; i < kSlots; ++i) any |= g_execRva[i] != 0;
    if (!any) return false;
    uintptr_t img = gameImage();
    char w[96];
    snd::where(img, w, sizeof(w));
    logf("trace: counting calls in the game's code at %s", w);
    for (int i = 0; i < kSlots; ++i) {
        g_exec[i] = img && g_execRva[i];
        g_watch[i] = g_exec[i] ? img + g_execRva[i] : 0;
        snprintf(g_label[i], sizeof(g_label[i]), "call +0x%X", g_execRva[i]);
        statsReset(i);
        if (g_exec[i]) {
            uint8_t b[16] = {};
            mem::readSafe(g_watch[i], b, sizeof(b));
            logf("trace: slot %d watches the function at +0x%X (first bytes %02X %02X %02X %02X %02X %02X)", i,
                 g_execRva[i], b[0], b[1], b[2], b[3], b[4], b[5]);
        }
    }
    for (Entry& e : g_tab) { e.rip = 0; e.total = e.burst = 0; e.logged = 0; }
    if (!g_veh) g_veh = AddVectoredExceptionHandler(1, veh);
    InterlockedExchange(&g_on, 1);
    int n = applyAll(true);
    snprintf(g_status, sizeof(g_status), "on: counting calls of %d function(s), %d threads", any, n);
    logf("trace: %s", g_status);
    return true;
}

static DWORD WINAPI armThread(LPVOID) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    if (armExec()) return 0;
    for (int i = 0; i < kSlots; ++i) {
        g_exec[i] = false;
        snprintf(g_label[i], sizeof(g_label[i]), "%s", kSlotName[i]);
    }
    snprintf(g_status, sizeof(g_status), "looking for the Duke 556's sound bank...");
    const ULONGLONG t0 = GetTickCount64();
    std::vector<uintptr_t> exact;
    std::vector<uint8_t> buf((4u << 20) + 32);
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    uintptr_t a = reinterpret_cast<uintptr_t>(si.lpMinimumApplicationAddress);
    const uintptr_t end = reinterpret_cast<uintptr_t>(si.lpMaximumApplicationAddress);
    const uintptr_t bLo = reinterpret_cast<uintptr_t>(buf.data()), bHi = bLo + buf.size();
    MEMORY_BASIC_INFORMATION mbi;
    while (a < end && VirtualQuery(reinterpret_cast<LPCVOID>(a), &mbi, sizeof(mbi)) == sizeof(mbi)) {
        uintptr_t base = reinterpret_cast<uintptr_t>(mbi.BaseAddress), next = base + mbi.RegionSize;
        DWORD pr = mbi.Protect & 0xFF;
        bool readable = mbi.State == MEM_COMMIT && !(mbi.Protect & (PAGE_GUARD | PAGE_NOCACHE | PAGE_WRITECOMBINE)) &&
                        (pr == PAGE_READWRITE || pr == PAGE_WRITECOPY || pr == PAGE_READONLY);
        if (readable && !(base <= bLo && next >= bHi)) {
            const size_t chunk = 4u << 20;
            for (uintptr_t c = base; c < next; c += chunk) {
                size_t n = static_cast<size_t>(next - c < chunk + 32 ? next - c : chunk + 32);
                if (!mem::readSafe(c, buf.data(), n)) continue;
                const uint8_t* p0 = buf.data();
                size_t stop = n >= 32 ? n - 32 : 0;
                if (stop > chunk) stop = chunk;
                for (const uint8_t* q = p0; q < p0 + stop;) {
                    q = static_cast<const uint8_t*>(memchr(q, 'A', (p0 + stop) - q));
                    if (!q) break;
                    size_t i = static_cast<size_t>(q - p0);
                    ++q;
                    if ((i & 3) || !bankAt(p0 + i)) continue;
                    exact.push_back(c + i);
                }
            }
        }
        if (next <= a) break;
        a = next;
    }
    logf("trace: sound bank search took %llu ms: %zu copy(s)", GetTickCount64() - t0, exact.size());
    for (uintptr_t x : exact) { logf("trace: sound bank at %p", reinterpret_cast<void*>(x)); mem::hexdump(x + 24); }
    uintptr_t obj = !exact.empty() ? exact[0] : 0;
    g_watch[0] = obj ? obj + 0x04 : 0;
    g_watch[1] = obj ? obj + 0x08 : 0;
    g_watch[2] = obj ? obj + 0x0C : 0;
    g_watch[3] = obj ? obj + 0x10 : 0;
    for (Entry& e : g_tab) { e.rip = 0; e.total = e.burst = 0; e.logged = 0; }
    if (!g_veh) g_veh = AddVectoredExceptionHandler(1, veh);
    InterlockedExchange(&g_on, 1);
    int n = applyAll(true);
    snprintf(g_status, sizeof(g_status), "on: sound bank %s, %d threads", obj ? "watched" : "NOT found", n);
    logf("trace: %s (sound bank at %p)", g_status, reinterpret_cast<void*>(obj));
    return 0;
}

static void report(const char* what, int shots);

static void start() {
    if (g_on) return;
    HANDLE t = CreateThread(nullptr, 0, armThread, nullptr, 0, nullptr);
    if (t) CloseHandle(t);
}

static void stop() {
    if (!g_on) return;
    report("trace stopped", 0);
    InterlockedExchange(&g_on, 0);
    int n = applyAll(false);
    snprintf(g_status, sizeof(g_status), "off (cleared on %d threads)", n);
    logf("trace: %s", g_status);
}

// Called from the script every couple of seconds: threads started since get the registers too.
static void keepArmed() {
    static ULONGLONG next = 0;
    if (!g_on || GetTickCount64() < next) return;
    next = GetTickCount64() + 2000;
    applyAll(true);
}

static void where(uintptr_t a, char* out, size_t cap) { snd::where(a, out, cap); }

static void burstStart() { report("before this burst", 0); }

// Lists the code that read the watched data since the last report, and starts counting afresh.
static void report(const char* what, int shots) {
    if (!g_on) return;
    logf("trace: %s; what the watch caught since the last report:", what);
    int listed = 0;
    for (int s = 0; s < kSlots; ++s) {
        if (g_exec[s]) {
            Stats& st = g_stats[s];
            if (st.calls) {
                char hist[512] = "";
                size_t L = 0;
                for (int i = 0; i < kHist && st.val[i] && L < sizeof(hist) - 24; ++i)
                    L += snprintf(hist + L, sizeof(hist) - L, "%s0x%llX x%ld", i ? ", " : "",
                                  static_cast<unsigned long long>(st.val[i] - 1), st.cnt[i]);
                logf("trace:   %s: %ld call(s)%s, %ld different object(s) in the 1st argument; 2nd argument: %s", g_label[s],
                     st.calls, shots ? "" : "", st.nObjs, hist);
                if (shots)
                    logf("trace:   %s: %.2f calls and %.2f objects per shot", g_label[s], static_cast<double>(st.calls) / shots,
                         static_cast<double>(st.nObjs) / shots);
            }
            statsReset(s);
        }
        for (Entry& e : g_tab) {
            if (e.rip <= 0 || e.slot != s || e.burst == 0) continue;
            char w[96];
            where(static_cast<uintptr_t>(e.rip), w, sizeof(w));
            const char* verb = g_exec[s] ? "called from" : "read by";
            if (shots)
                logf("trace:   %-20s %s %s %ld time(s) (%.2f per shot; %ld in all)", g_label[s], verb, w, e.burst,
                     static_cast<double>(e.burst) / shots, e.total);
            else
                logf("trace:   %-20s %s %s %ld time(s) (%ld in all)", g_label[s], verb, w, e.burst, e.total);
            if (!e.logged) {
                char line[6 * 64] = "";
                size_t L = 0;
                for (int k = 0; k < 6 && e.stack[k]; ++k) {
                    char m[96];
                    where(e.stack[k], m, sizeof(m));
                    L += snprintf(line + L, sizeof(line) - L, "%s%s", k ? " < " : "", m);
                    if (L >= sizeof(line)) break;
                }
                logf("trace:     further up: %s", line[0] ? line : "(nothing found on the stack)");
                e.logged = 1;
            }
            InterlockedExchange(&e.burst, 0);
            if (++listed >= 80) break;
        }
    }
    if (!listed) logf("trace:   nothing");
    if (g_overflow) logf("trace:   (%ld not counted: table full)", g_overflow);
}

static void burstEnd(int shots, int spanMs) {
    char what[96];
    snprintf(what, sizeof(what), "burst of %d shot(s) in %d ms", shots, spanMs);
    report(what, shots);
}
}  // namespace trace

static void scriptMain() {
    loadConfig();

    const uint64_t needed[] = {nid::PLAYER_PED_ID, nid::GET_PLAYER_INDEX, nid::GET_CURRENT_PED_WEAPON,
                               nid::GET_WEAPONTYPE_GROUP, nid::IS_PED_SHOOTING, nid::DISABLE_PLAYER_FIRING,
                               nid::GET_GAME_TIMER};
    for (uint64_t id : needed) {
        if (!vh::nativeExists(id)) {
            logf("native 0x%016llX not found in this game: FireRate stops", static_cast<unsigned long long>(id));
            cfg.enabled = false;
            for (;;) vh::scriptWait(1000);
        }
    }
    bool ammoNatives = vh::nativeExists(nid::GET_PED_AMMO_TYPE_FROM_WEAPON) &&
                       vh::nativeExists(nid::GET_PED_AMMO_BY_TYPE);
    logf("v" FIRERATE_VERSION " ready: limiter %s, %zu weapon(s) in the list, game %u, ViceHook %06X",
         cfg.enabled ? "on" : "off", g_weapons.size(), vh::getGameVersion ? vh::getGameVersion() : 0,
         vh::getHookVersion ? vh::getHookVersion() : 0);

    for (;;) {
        // Menu changes are written to FireRate.ini a second after the last one.
        if (g_lastChange && GetTickCount64() - g_lastChange > 1000) {
            saveConfig();
            g_lastChange = 0;
        }

        int now = gameTimer();
        if (now - st.secondStart >= 1000 || now < st.secondStart) {
            st.tickRate = st.ticksThisSecond * 1000.0f / static_cast<float>(now - st.secondStart > 0 ? now - st.secondStart : 1000);
            st.ticksThisSecond = 0;
            st.secondStart = now;
        }
        ++st.ticksThisSecond;
        float ft = frameTime();
        if (ft > 0.0f && ft < 0.25f) st.frameMs = st.frameMs * 0.9f + ft * 1000.0f * 0.1f;

        Entity ped = playerPed();
        // Once the player is in the world (the weapon data is loaded by then), look for the Duke's
        // interval in memory, once, five seconds after the first frame with a player.
        static ULONGLONG firstPed = 0;
        static bool scanned = false;
        if (ped.valid() && !scanned) {
            if (!firstPed) firstPed = GetTickCount64();
            if (GetTickCount64() - firstPed > 5000) {
                scanned = true;
                if (mem::g_target > 0.0f) mem::startScan("world loaded");
                else logf("memory: [memory_test] duke556_interval is 0, the game's own Duke 556 rate is kept");
            }
        }
        if (!ped.valid()) {
            vh::scriptWait(0);
            continue;
        }
        uint32_t weapon = heldWeapon(ped);
        trace::keepArmed();
        // A loaded save rebuilds the weapon data: once a second, check the value is still ours, else redo it.
        static ULONGLONG nextCheck = 0;
        if (mem::g_lastAddr && mem::g_target > 0.0f && !mem::g_busy && GetTickCount64() >= nextCheck) {
            nextCheck = GetTickCount64() + 1000;
            float now = 0.0f;
            if (!mem::readSafe(mem::g_lastAddr, &now, 4) || now != mem::g_target) {
                logf("memory: the Duke 556's value at %p is %.4f now (a save was loaded?): searching again",
                     reinterpret_cast<void*>(mem::g_lastAddr), now);
                mem::startScan("value reverted");
            }
        }
        // Copies made when the gun is drawn: search again 2 s after the Duke 556 comes out.
        static ULONGLONG rescanAt = 0;
        if (weapon != st.weapon && weapon == 0x298D4E30u && scanned && mem::g_target > 0.0f)
            rescanAt = GetTickCount64() + 2000;
        if (rescanAt && GetTickCount64() >= rescanAt) {
            rescanAt = 0;
            mem::startScan("Duke 556 drawn");
        }
        if (weapon != st.weapon && trace::g_on) {
            char what[96];
            snprintf(what, sizeof(what), "weapon changed from 0x%08X to 0x%08X", st.weapon, weapon);
            trace::report(what, 0);
        }
        if (weapon != st.weapon) {
            resetWeapon(ped, weapon);
            if (st.gun) {
                Target t = targetFor(weapon, st.type);
                char name[128], target[96];
                weaponLabel(name, sizeof(name));
                targetText(t, target, sizeof(target));
                logf("holding 0x%08X %s, %s: %s", weapon, name, typeNameOf(st.type), target);
            }
        }
        Target t = targetFor(weapon, st.type);
        int detect = ammoNatives ? cfg.detect : 1;

        bool limiting = false;
        if (st.gun) {
            // Shot by ammo count: the total for the weapon's ammo type drops by the rounds fired.
            bool ammoShot = false;
            if (detect != 1 && st.ammoType) {
                int ammo = ammoByType(ped, st.ammoType);
                if (st.lastAmmo >= 0 && ammo >= 0 && ammo < st.lastAmmo && st.lastAmmo - ammo <= 3 &&
                    !pedReloading(ped)) {
                    ammoShot = true;
                    st.ammoWorks = true;
                }
                st.lastAmmo = ammo;
            }
            // Shot by flag: IS_PED_SHOOTING may stay set while the trigger is down, so it only
            // counts when the game was free to fire on the previous frame (not held back by us),
            // and either it just rose or the hold for the previous shot has ended. Without the
            // first check a lingering flag would restart the hold on the very frame the gun
            // should fire, and the gun would never fire again.
            bool flagShot = false;
            if (detect != 0 && !(detect == 2 && st.ammoWorks)) {
                bool f = pedShooting(ped);
                flagShot = f && !st.heldLastFrame && (!st.lastShootingFlag || now >= st.nextAllowed);
                st.lastShootingFlag = f;
            }

            if (ammoShot || flagShot) {
                // The shot is seen a tick after the game fired it, so it's timed at the previous tick:
                // timing it now would add a whole tick to every gap.
                int shotAt = (st.prevNow > 0 && now - st.prevNow < 250) ? st.prevNow : now;
                recordShot(shotAt, t.rpm);
                if (t.rpm && cfg.enabled) {
                    int interval = 60000 / t.rpm;
                    float tickMs = st.tickRate > 1.0f ? 1000.0f / st.tickRate : st.frameMs;
                    int comp = static_cast<int>(tickMs * cfg.frameCompPct / 100.0f);
                    st.nextAllowed = shotAt + interval - comp;
                }
            } else if (st.burstShots > 0 && now - st.burstLast >= 400) {
                endBurst(t.rpm);
            }
            if (st.burstShots > 0) ++st.burstTicks;

            if (t.rpm && cfg.enabled && now < st.nextAllowed) {
                disableFiring(playerIndex(), cfg.disableArg);
                limiting = true;
                if (st.burstShots > 0) ++st.burstHeld;
            }
        }

        st.heldLastFrame = limiting;
        st.prevNow = now;
        drawOverlay(t, limiting);
        vh::scriptWait(0);
    }
}

// ---------------------------------------------------------------------------
// Kerosene addon: Addons > Fire Rate
// ---------------------------------------------------------------------------
static KeroItem g_limiterItem = 0;

static void KEROSENE_CALL onLimiter(void*, int32_t v) { cfg.enabled = v != 0; cfg.generalDirty = true; touched(); }
static void KEROSENE_CALL onOverlay(void*, int32_t v) { cfg.overlay = v; cfg.generalDirty = true; touched(); }
static void KEROSENE_CALL onDetect(void*, int32_t v) { cfg.detect = v; cfg.generalDirty = true; touched(); }
static void KEROSENE_CALL onFrameComp(void*, int32_t v) { cfg.frameCompPct = v; cfg.generalDirty = true; touched(); }
static void KEROSENE_CALL onDisableArg(void*, int32_t v) { cfg.disableArg = v != 0; cfg.generalDirty = true; touched(); }
static void KEROSENE_CALL onLogShots(void*, int32_t v) { cfg.logShots = v != 0; cfg.generalDirty = true; touched(); }

static void KEROSENE_CALL onGroup(void* user, int32_t v) {
    Group* g = static_cast<Group*>(user);
    g->on = v != 0;
    g->dirty = true;
    touched();
}
static void KEROSENE_CALL onGroupDefault(void* user, int32_t v) {
    Group* g = static_cast<Group*>(user);
    g->defRpm = clampRpm(v);
    g->dirty = true;
    touched();
}
static void KEROSENE_CALL onWeaponRpm(void* user, int32_t v) {
    Weapon* w = static_cast<Weapon*>(user);
    w->rpm = clampRpm(v);
    w->dirty = true;
    touched();
}

static void addWeaponRow(const KeroseneApiV1* api, KeroMenu page, Weapon& w) {
    // Weapons that share a name get a number, so every row is told apart.
    int same = 0, index = 0;
    for (const Weapon& o : g_weapons) {
        if (o.group != w.group || o.name != w.name) continue;
        ++same;
        if (&o == &w) index = same;
    }
    char label[KEROSENE_MAX_LABEL + 1];
    if (same > 1 && index > 1) snprintf(label, sizeof(label), "%s %d", w.name.c_str(), index);
    else snprintf(label, sizeof(label), "%s", w.name.c_str());
    char d[KEROSENE_MAX_DESCRIPTION + 1];
    if (w.realGun.empty())
        snprintf(d, sizeof(d), "Hash 0x%08X. 0 rpm leaves it at the game's own rate.", w.hashes[0]);
    else
        snprintf(d, sizeof(d), "Real-world match: %s. Hash 0x%08X. 0 rpm leaves it at the game's own rate.",
                 w.realGun.c_str(), w.hashes[0]);
    api->add_int(api->context, page, label, d, w.rpm, 0, 1500, 25, "%d rpm", onWeaponRpm, &w);
}

// Adds the weapon in your hand to its group's list, at the group's default rate.
static void KEROSENE_CALL onAddHeld(void*) {
    const KeroseneApiV1* api = g_api;
    if (!api) return;
    char msg[200];
    if (!st.gun) { api->notify(api->context, "Hold a gun first"); return; }
    if (findWeapon(st.weapon)) { api->notify(api->context, "This weapon is already in the list"); return; }
    int gi = groupOfType(st.type);
    if (gi < 0) {
        snprintf(msg, sizeof(msg), "Fire Rate only lists assault rifles, SMGs, machine guns and pistols (this is %s)",
                 typeNameOf(st.type));
        api->notify(api->context, msg);
        return;
    }
    if (g_weapons.size() >= kMaxWeapons) { api->notify(api->context, "The list is full"); return; }

    Weapon w{};
    w.hashes.push_back(st.weapon);
    char key[16];
    snprintf(key, sizeof(key), "0x%08X", st.weapon);
    w.key = key;
    w.group = gi;
    w.rpm = g_groups[gi].defRpm > 0 ? g_groups[gi].defRpm : 1000;
    const char* kn = keroseneName(st.weapon);
    w.comment = kn ? kn : key;
    splitComment(w);
    w.dirty = true;
    g_weapons.push_back(w);  // capacity is reserved: no reallocation
    if (g_groups[gi].page) addWeaponRow(api, g_groups[gi].page, g_weapons.back());
    touched();
    snprintf(msg, sizeof(msg), "%s added to %s at %d rpm", g_weapons.back().name.c_str(), g_groups[gi].title,
             g_weapons.back().rpm);
    api->notify(api->context, msg);
    logf("added 0x%08X %s to [%s] at %d rpm", st.weapon, g_weapons.back().name.c_str(), g_groups[gi].id,
         g_weapons.back().rpm);
}

static void KEROSENE_CALL infoWeapon(void*, char* out, uint32_t cap) { weaponLabel(out, cap); }
static void KEROSENE_CALL infoTarget(void*, char* out, uint32_t cap) {
    targetText(targetFor(st.weapon, st.type), out, cap);
}
static void KEROSENE_CALL infoMemory(void*, char* out, uint32_t cap) { snprintf(out, cap, "%s", mem::g_status); }
static void KEROSENE_CALL onMemoryApply(void*) {
    if (mem::g_target <= 0.0f) mem::g_target = 0.24f;
    mem::startScan("menu");
    if (g_api) g_api->notify(g_api->context, "Fire Rate: searching memory for the Duke 556's rate");
}
static void KEROSENE_CALL onMemoryRestore(void*) {
    mem::g_target = 0.0f;
    mem::startScan("menu: restore");
    if (g_api) g_api->notify(g_api->context, "Fire Rate: putting the Duke 556's own rate back");
}

static void KEROSENE_CALL infoSound(void*, char* out, uint32_t cap) { snprintf(out, cap, "%s", snd::g_status); }
static void KEROSENE_CALL onSoundStep1(void*) {
    snd::step1();
    if (g_api) g_api->notify(g_api->context, "Fire Rate: step 1, searching memory (about 20 s)");
}
static void KEROSENE_CALL onSoundStep2(void*) {
    snd::filter(2);
    if (g_api) g_api->notify(g_api->context, snd::g_status);
}
static void KEROSENE_CALL onSoundStep3(void*) {
    snd::filter(3);
    if (g_api) g_api->notify(g_api->context, snd::g_status);
}
static void KEROSENE_CALL onSoundBatch(void*) {
    snd::nextBatch(mem::g_target > 0.0f ? mem::g_target : 0.24f);
    if (g_api) g_api->notify(g_api->context, snd::g_status);
}
static void KEROSENE_CALL onSoundUndo(void*) {
    snd::undoAll();
    if (g_api) g_api->notify(g_api->context, snd::g_status);
}

static void KEROSENE_CALL infoTrace(void*, char* out, uint32_t cap) { snprintf(out, cap, "%s", trace::g_status); }
static void KEROSENE_CALL onTraceStart(void*) {
    trace::start();
    if (g_api) g_api->notify(g_api->context, "Fire Rate: fire trace starting (about 15 s), then fire the Duke 556");
}
static void KEROSENE_CALL onTraceStop(void*) {
    trace::stop();
    if (g_api) g_api->notify(g_api->context, trace::g_status);
}

static void KEROSENE_CALL infoMeasured(void*, char* out, uint32_t cap) {
    int m = measuredRpm();
    if (m) snprintf(out, cap, "%d rpm", m);
    else snprintf(out, cap, "fire a burst");
}

static void KEROSENE_CALL onEffectsOff(void*, const KeroEventV1*) {
    // Turn Everything Off: stop limiting for this session (not saved to FireRate.ini).
    cfg.enabled = false;
    if (g_api && g_limiterItem) g_api->item_set_toggle(g_api->context, g_limiterItem, 0);
}

static void KEROSENE_CALL onMenuClosed(void*, const KeroEventV1*) {
    if (g_lastChange) {  // save now instead of a second later
        saveConfig();
        g_lastChange = 0;
    }
}

static void buildMenu(const KeroseneApiV1* api) {
    void* c = api->context;
    const KeroMenu main = api->menu_create(c, "Fire Rate");
    if (!main) return;

    g_limiterItem = api->add_toggle(c, main, "Limiter",
        "Holds the trigger back so weapons fire at the rounds per minute set here. "
        "It can only slow a weapon down, never speed it up.",
        cfg.enabled ? 1 : 0, onLimiter, nullptr);
    static const char* const kOverlay[] = {"Off", "While Holding a Gun", "Always"};
    api->add_list(c, main, "Overlay", "The box in the bottom right: weapon hash, target and measured rate.",
                  kOverlay, 3, cfg.overlay, onOverlay, nullptr);

    api->add_header(c, main, "Weapons");
    for (Group& g : g_groups) {
        g.page = api->menu_create(c, g.title);
        if (!g.page) continue;
        char desc[160];
        snprintf(desc, sizeof(desc), "Rates for %s.", g.title);
        api->add_link(c, main, g.title, desc, g.page);

        api->add_toggle(c, g.page, "Limit This Group",
                        "Off: every weapon of this group fires at the game's own rate.", g.on ? 1 : 0, onGroup, &g);
        char dd[KEROSENE_MAX_DESCRIPTION + 1];
        snprintf(dd, sizeof(dd),
                 "The rate for a weapon the game puts in this group (%s) that has no row of its own below. "
                 "0 leaves those at the game's own rate.", g.typeName);
        api->add_int(c, g.page, "Default for Unlisted", dd, g.defRpm, 0, 1500, 25, "%d rpm", onGroupDefault, &g);
        api->add_header(c, g.page, "Rounds per Minute");
        int gi = static_cast<int>(&g - g_groups);
        for (Weapon& w : g_weapons)
            if (w.group == gi) addWeaponRow(api, g.page, w);
    }

    api->add_header(c, main, "Weapon in Hand");
    api->add_info(c, main, "Weapon", "The weapon you hold now.", infoWeapon, nullptr);
    api->add_info(c, main, "Target", "The rate FireRate holds it to.", infoTarget, nullptr);
    api->add_info(c, main, "Measured", "The rate of your last burst of fire.", infoMeasured, nullptr);
    api->add_action(c, main, "Add Weapon in Hand",
                    "Gives the weapon you hold a row of its own in its group, starting at the group's default rate.",
                    onAddHeld, nullptr);
    api->add_header(c, main, "Memory Test (Duke 556)");
    api->add_info(c, main, "Status", "Where the game's own time between shots for the Duke 556 was found and what it was set to.",
                  infoMemory, nullptr);
    api->add_action(c, main, "Apply Test Rate",
                    "Searches the game's memory again and sets the Duke 556 to [memory_test] duke556_interval "
                    "(0.24 s, 250 rpm, if that is 0). Draw the gun again afterwards.",
                    onMemoryApply, nullptr);
    api->add_action(c, main, "Restore Game Rate", "Puts the Duke 556's own 0.0857 s (700 rpm) back.",
                    onMemoryRestore, nullptr);
    api->add_header(c, main, "Fire Trace (Duke 556)");
    api->add_info(c, main, "Trace", "Whether the fire trace is on and what it watches.", infoTrace, nullptr);
    api->add_action(c, main, "Start Fire Trace",
                    "Watches the Duke 556's sound bank in memory and logs which game code read it: when you change "
                    "weapons, before and after each burst. May slow the game or crash it: save first.",
                    onTraceStart, nullptr);
    api->add_action(c, main, "Stop Fire Trace", "Takes the watch off again.", onTraceStop, nullptr);
    api->add_header(c, main, "Sound Timer Test (Duke 556)");
    api->add_info(c, main, "Sound Search", "What the search for other copies of the vanilla rate found.", infoSound, nullptr);
    api->add_action(c, main, "1. Search (Duke in hand)",
                    "Hold the Duke 556, then press. Searches memory for its vanilla rate in every unit (about 20 s).",
                    onSoundStep1, nullptr);
    api->add_action(c, main, "2. Check (fists)",
                    "Put the gun away (fists), then press. Keeps only what went away with the gun. Steps 2 and 3 can be repeated in turn to narrow the list.", onSoundStep2, nullptr);
    api->add_action(c, main, "3. Check (Duke again)",
                    "Draw the Duke 556 again, then press. Keeps only what came back with it; the list is logged once it is 400 or fewer.",
                    onSoundStep3, nullptr);
    api->add_action(c, main, "Set Next Batch",
                    "Sets the next 8 candidates to the test rate, then fire and listen. May crash the game: save first. "
                    "Each one is logged before it is written.",
                    onSoundBatch, nullptr);
    api->add_action(c, main, "Undo Candidates", "Puts back every value the batches changed.", onSoundUndo, nullptr);

    const KeroMenu adv = api->menu_create(c, "Fire Rate: Advanced");
    if (adv) {
        api->add_link(c, main, "Advanced", "How shots are seen and how the trigger is held back.", adv);
        static const char* const kDetect[] = {"Ammo Count", "Shooting Flag", "Both"};
        api->add_list(c, adv, "Shot Detection",
                      "How a shot is seen. Both uses the ammo count once it has seen it drop, the shooting flag before that.",
                      kDetect, 3, cfg.detect, onDetect, nullptr);
        api->add_int(c, adv, "Frame Compensation",
                     "Part of a frame taken off each wait, so rounding to whole frames doesn't slow guns more than "
                     "asked. Raise it if Measured stays below Target.",
                     cfg.frameCompPct, 0, 100, 5, "%d%%", onFrameComp, nullptr);
        api->add_toggle(c, adv, "Firing Block Argument",
                        "The second argument FireRate passes to the game's DISABLE_PLAYER_FIRING. "
                        "Switch it if the trigger is never held back.",
                        cfg.disableArg ? 1 : 0, onDisableArg, nullptr);
        api->add_toggle(c, adv, "Log Shots", "Writes every shot and its interval to ViceHook.log.",
                        cfg.logShots ? 1 : 0, onLogShots, nullptr);
    }

    if (KEROSENE_API_HAS(api, subscribe)) {
        api->subscribe(c, KEROSENE_EVENT_EFFECTS_OFF, onEffectsOff, nullptr);
        api->subscribe(c, KEROSENE_EVENT_MENU_CLOSED, onMenuClosed, nullptr);
    }
}

extern "C" {
KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR;
    out->abi_minor = 1;  // events (EFFECTS_OFF) need 1.1: Kerosene 0.10.0 and later
    snprintf(out->id, sizeof(out->id), "firerate");
    snprintf(out->name, sizeof(out->name), "Fire Rate");
    snprintf(out->version, sizeof(out->version), FIRERATE_VERSION);
    return KEROSENE_OK;
}

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    if (api->abi_major != KEROSENE_ADDON_ABI_MAJOR) return KEROSENE_UNSUPPORTED_ABI;
    loadConfig();  // no-op when the limiter script already loaded it
    g_api = api;
    buildMenu(api);
    return KEROSENE_OK;
}

KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown(void) {
    if (g_lastChange) {
        saveConfig();
        g_lastChange = 0;
    }
    g_api = nullptr;
    g_limiterItem = 0;
    for (Group& g : g_groups) g.page = 0;
}
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        DisableThreadLibraryCalls(module);
        if (!vh::resolve()) return TRUE;  // not loaded by ViceHook: stay idle
        vh::scriptRegister(module, scriptMain);
    } else if (reason == DLL_PROCESS_DETACH) {
        // The trace's handler lives in this DLL: take the watch off every thread before it goes.
        trace::stop();
        if (trace::g_veh) RemoveVectoredExceptionHandler(trace::g_veh);
        if (vh::scriptUnregister) vh::scriptUnregister(module);
    }
    return TRUE;
}
