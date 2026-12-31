// FireRate.asi - per-weapon fire rates for GTA VI under LarpCity + ViceHook.
// Copyright (C) 2026 kaz. SPDX-License-Identifier: GPL-3.0-or-later
//
// How it works: the game keeps the seconds between shots of each weapon class in its data. When the
// player holds a weapon listed in FireRate.ini, that number is set to 60 / rpm in memory (rates.inc),
// and checked once a second, because loading a save puts the game's own back. Weapons of one class
// share the number, so other people's guns of that class fire at the same rate meanwhile.
//
// It looks for a gun sound mod, because the game's own full-auto sound keeps its original pace:
//  - BGS - Better Gun Sounds: makes it play a bang for every round (bgs.inc), and has a slider for its volume (bgsvol.inc);
//  - Realistic Guns by Back2Back: follows the rounds by itself, so a slider for its volume (rguns.inc), and the game's own
//    shots are silenced under it (gameshots.inc).
// Each has its own code here, which only touches that mod.
//
// Two parts:
//  - a ViceHook script of its own (works with or without Kerosene);
//  - a Kerosene addon (Addons > Fire Rate in Kerosene's menu) that changes the settings
//    live and writes them back to FireRate.ini.
// The plugin has no hotkeys.
//
// ViceHook's exports are looked up at run time (GetProcAddress), so this builds
// without ViceHook.lib and only uses calls ViceHook 0.3.x already has.

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../include/kerosene_addon.h"

#define FIRERATE_VERSION "0.8.2"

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
using GetBaseFn = void* (*)();
using HookInstallFn = int (*)(HMODULE, void*, void*, void**, const void*, int);
using HookRemoveFn = BOOL (*)(int);
using UnloadHandlerFn = void (*)(HMODULE, void (*)());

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
GetBaseFn getGameBase;
HookInstallFn hookInstall;
HookRemoveFn hookRemove;
UnloadHandlerFn unloadHandlerRegister;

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
    get(h, "getGameBase", getGameBase);
    get(h, "hookInstall", hookInstall);
    get(h, "hookRemove", hookRemove);
    get(h, "unloadHandlerRegister", unloadHandlerRegister);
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
// GET_CURRENT_PED_WEAPON(ped, Hash* out, int, bool), called the way Kerosene calls it: its hashes are the
// ones in Kerosene's weapons.txt. (_GET_PED_CURRENT_HELD_WEAPON, used in 0.2.0, returns something else.)
constexpr uint64_t GET_CURRENT_PED_WEAPON = 0x465FE2ABC5781BB4ull;
constexpr uint32_t WEAPON_UNARMED = 0x5595784Fu;
constexpr uint64_t IS_PED_SHOOTING = 0x32F80E5ECB9E97D7ull;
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

#include "rates.inc"
#include "hold.inc"
#include "files.inc"
#include "bgs.inc"
#include "bgsvol.inc"
#include "rguns.inc"

struct Config {
    bool enabled = true;
    int overlay = 0;           // 0 off, 1 while holding a gun, 2 always
    bool logShots = false;
    bool bgsEveryRound = true; // BGS - Better Gun Sounds plays a bang for every round (bgs.inc)
    bool rgunsMute = true;     // with Realistic Guns, the game's own shots are silent (gameshots.inc)
    int even = 20;             // %: how far the rate may move so that all gaps are the same (hold.inc)
    bool hold = true;          // the interval is set again after every round, so the rate is the same at any frame rate (hold.inc)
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

// Loads FireRate.ini once. The script and the Kerosene addon both call it, whichever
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
    bgsvol::g_path = modsDir + L"BGS - Better Gun Sounds.ini";
    loadNames(modsDir);

    g_haveIni = GetFileAttributesW(g_iniPath.c_str()) != INVALID_FILE_ATTRIBUTES;
    if (!g_haveIni) {
        logf("no %s: nothing to change", narrow(g_iniPath.c_str()).c_str());
        cfg.enabled = false;
        return;
    }

    cfg.enabled = iniInt(L"general", L"enabled", 1) != 0;
    cfg.overlay = iniInt(L"general", L"overlay", 0);
    if (cfg.overlay < 0 || cfg.overlay > 2) cfg.overlay = 0;
    cfg.logShots = iniInt(L"general", L"log_shots", 0) != 0;
    cfg.bgsEveryRound = iniInt(L"general", L"bgs_every_round", 1) != 0;
    cfg.rgunsMute = iniInt(L"general", L"rguns_mute_game", 1) != 0;
    cfg.hold = iniInt(L"general", L"hold_rate", 1) != 0;
    cfg.even = iniInt(L"general", L"even_rhythm", 20);
    if (cfg.even < 0 || cfg.even > 35) cfg.even = 20;
    cfg.overlayX = iniFloat(L"general", L"overlay_x", cfg.overlayX);
    cfg.overlayY = iniFloat(L"general", L"overlay_y", cfg.overlayY);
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
        iniWrite("general", "bgs_every_round", cfg.bgsEveryRound ? "1" : "0");
        iniWrite("general", "rguns_mute_game", cfg.rgunsMute ? "1" : "0");
        iniWrite("general", "hold_rate", cfg.hold ? "1" : "0");
        snprintf(v, sizeof(v), "%d", cfg.even);
        iniWrite("general", "even_rhythm", v);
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

// The rate a weapon is set to: its own line in the list.
struct Target {
    int rpm = 0;                 // 0: the game's own rate
    const Weapon* weapon = nullptr;
    int slot = -1;               // index in mem::kSlots, -1 when this weapon's rate can't be changed
};
static Target targetFor(uint32_t hash) {
    Target t;
    if (!hash) return t;
    if (const Weapon* w = findWeapon(hash)) {
        t.weapon = w;
        t.slot = mem::slotOf(*w);
        if (t.slot >= 0 && g_groups[w->group].on) t.rpm = w->rpm;
    }
    return t;
}

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------
struct State {
    uint32_t weapon = 0;
    uint32_t type = 0;          // GET_WEAPONTYPE_GROUP of the weapon
    bool gun = false;
    bool lastShootingFlag = false;
    RoundClock rounds;
    int lastShot = 0;       // game time of the last shot seen
    int intervals[12] = {};
    int nIntervals = 0;
    int headInterval = 0;
    int shots = 0;
    float frameMs = 16.7f;
    // Burst summary for ViceHook.log: shots, first and last shot.
    int burstShots = 0, burstFirst = 0, burstLast = 0;
    double rgunsLast = -1e9;     // the last round Realistic Guns played, and the ones it skipped (by its own rule)
    int rgunsSkipped = 0;
    bool slow = false, burstSlow = false;  // slow motion now, and in this burst
    int sets = 0;                // how often hold.inc set the interval in this burst, and how long that took
    double setMs = 0, setMax = 0;
    // How often this script runs (ticks a second), next to the game's own frame time.
    int ticksThisSecond = 0, secondStart = 0;
    float tickRate = 0.0f;
} st;

static const KeroseneApiV1* g_api = nullptr;  // set while the Kerosene addon is running

static hold::Gun g_hold;
static hold::Clock g_clock;

#include "gameshots.inc"
#include "soundmod.inc"

static void resetWeapon(uint32_t weapon) {
    st.weapon = weapon;
    st.type = weapon ? weaponTypeGroup(weapon) : 0;
    st.gun = weapon != 0;
    for (const char* n : kNotGuns)
        if (st.type == joaat(n)) st.gun = false;
    st.lastShootingFlag = false;
    st.nIntervals = st.headInterval = 0;
    st.shots = 0;
    st.burstShots = 0;
    st.burstSlow = false;
    st.sets = 0;
    st.setMs = st.setMax = 0;
    hold::stop(g_hold);
    g_hold.votes = 3;
}

static void endBurst(int rpm) {
    if (st.burstShots >= 3) {
        int span = st.burstLast - st.burstFirst;
        int avg = span / (st.burstShots - 1);
        char sound[96] = "";
        if (soundmod::g_bgs) snprintf(sound, sizeof(sound), "; %d bang(s) BGS would have missed", bgs::g_extra);
        else if (rguns::g_on) snprintf(sound, sizeof(sound), "; %d too close together for Realistic Guns, %d game shot(s) silenced", st.rgunsSkipped,
                                       gameshots::g_silenced.load());
        logf("burst 0x%08X: %d shots in %d ms, %d ms apart = %d rpm (target %s%d rpm, changes %s); "
             "script ran %.1f times/s, game frame %.1f ms%s",
             st.weapon, st.burstShots, span, avg, avg > 0 ? 60000 / avg : 0, rpm ? "" : "none, ", rpm,
             cfg.enabled ? "on" : "off", st.tickRate, st.frameMs, sound);
        if (st.sets) logf("  rate held: set %d time(s), %.3f ms each, %.3f ms at most%s", st.sets, st.setMs / st.sets, st.setMax,
                          g_hold.late() ? "; this gun takes a new time one round later" : "");
        if (st.sets && g_hold.even) logf("  even rhythm: %d frame(s) between all rounds at the end", g_hold.even);
        if (st.burstSlow) logf("  slow motion in this burst: its rpm counts game time, not what you see");
    }
    st.burstSlow = false;
    st.sets = 0;
    st.setMs = st.setMax = 0;
    hold::stop(g_hold);
    bgs::g_extra = 0;
    st.rgunsSkipped = 0;
    gameshots::g_silenced = 0;
    st.burstShots = 0;
}

static void recordShot(int now, int rpm) {
    if (st.burstShots > 0 && now - st.burstLast >= 400) endBurst(rpm);
    if (st.burstShots == 0) st.burstFirst = now;
    st.burstLast = now;
    ++st.burstShots;
    const double at = clockMs();
    if (at - st.rgunsLast < rguns::kSkipsMs) ++st.rgunsSkipped;
    else st.rgunsLast = at;
    int dt = now - st.lastShot;
    if (st.slow) st.burstSlow = true;
    if (st.shots > 0 && dt > 0 && dt < 400 && !st.slow) {  // part of one burst of fire
        st.intervals[st.headInterval] = dt;
        st.headInterval = (st.headInterval + 1) % 12;
        if (st.nIntervals < 12) ++st.nIntervals;
    } else {
        st.nIntervals = st.headInterval = 0;
    }
    if (cfg.logShots)
        logf("shot 0x%08X dt %d ms, target %d rpm, set %.0f, before %.0f, frame %.0f", st.weapon, st.shots > 0 ? dt : -1, rpm, g_hold.set, g_hold.before,
             g_hold.frame);
    st.lastShot = now;
    ++st.shots;
}

static int measuredRpm() {
    if (st.nIntervals < 5) return 0;  // fewer say little: gaps are whole frames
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
    else if (t.slot < 0) snprintf(out, cap, "game's own rate (not in the list)");
    else if (!cfg.enabled) snprintf(out, cap, "game's own rate (changes off)");
    else if (t.rpm) snprintf(out, cap, "%d rpm", t.rpm);
    else if (!g_groups[t.weapon->group].on) snprintf(out, cap, "game's own rate (%s off)", g_groups[t.weapon->group].title);
    else snprintf(out, cap, "game's own rate");
}

static void drawOverlay(const Target& t) {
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
    snprintf(l2, sizeof(l2), "target %s   measured %s", target, mtxt);
    snprintf(l3, sizeof(l3), "%s   frame %.1f ms   script %.0f/s", typeNameOf(st.type), st.frameMs, st.tickRate);

    float x = cfg.overlayX, y = cfg.overlayY;
    vh::drawRect(x - 0.005f, y - 0.004f, 0.25f, 0.082f, 0x101418C0);
    vh::drawText(l1, x, y, 0.020f, 0xFFFFFFFF, 0);
    vh::drawText(l2, x, y + 0.026f, 0.020f, t.rpm ? 0xFFD76EFF : 0xB0B8C0FF, 0);
    vh::drawText(l3, x, y + 0.052f, 0.017f, 0x8C96A0FF, 0);
}

// ---------------------------------------------------------------------------
// Keeping the held weapon's rate set
// ---------------------------------------------------------------------------
// The time between rounds for the rate that was asked for.
static float periodOf(const Target& t) {
    const float vanilla = mem::kSlots[t.slot].vanilla;
    if (t.rpm <= 0) return vanilla;
    // The slider moves in steps of 25: the step nearest the game's own rate is that rate exactly.
    const float off = static_cast<float>(t.rpm) - 60.0f / vanilla;
    return off > -12.5f && off < 12.5f ? vanilla : 60.0f / static_cast<float>(t.rpm);
}

// Realistic Guns stays silent for a round that comes too soon after the last one.
static double leastGap() { return rguns::g_on && !soundmod::g_bgs ? rguns::kSkipsMs + 2 : 0; }  // + 2: its clock isn't the game's

static double bend() { return cfg.even / 100.0; }

static void applyRate(uint32_t weapon, bool drawn, const Target& t) {
    static ULONGLONG nextCheck = 0, nextSearch = 0;
    static float lastWant = 0.0f;
    static int lastSlot = -1;
    const ULONGLONG tick = GetTickCount64();

    if (!cfg.enabled) {
        static bool restored = false;
        if (lastSlot != -2 || !restored) {
            mem::restoreAll();
            restored = true;
            lastSlot = -2;
        }
        return;
    }
    if (t.slot < 0) return;

    float want = periodOf(t);
    static int lastRpm = -1;
    static bool lastHeld = false;
    const bool held = cfg.hold && t.rpm > 0 && !st.slow;
    // While the gun fires, holdRate sets the time after every round. Between bursts it is the plain one.
    if (!drawn && t.slot == lastSlot && t.rpm == lastRpm && g_hold.rounds > 0) return;
    const bool changed = t.slot != lastSlot || t.rpm != lastRpm || drawn || lastWant == 0.0f || held != lastHeld;
    if (held) {
        want = static_cast<float>(hold::quiet(g_hold, want * 1000.0, leastGap(), bend()) / 1000.0);
        if (!changed && std::fabs(want - lastWant) < 0.004f) want = lastWant;  // small swings of the frame rate don't matter
    }
    const bool back = !changed && mem::g_set[t.slot] != want;
    if (!changed && !back && tick < nextCheck) return;
    nextCheck = tick + 1000;
    // The data may have moved. With the rate held, a gun that doesn't follow shows it (holdRate).
    if (drawn && !cfg.hold && tick - mem::g_lastScan > 300000) mem::startScan("weapon drawn");
    if (lastSlot >= 0 && t.slot != lastSlot && mem::g_set[lastSlot] != 0.0f && lastWant > 0.0f && mem::g_set[lastSlot] != lastWant)
        mem::put(lastSlot, lastWant, nullptr);  // put away in the middle of a burst

    float before = 0.0f;
    const mem::Result r = mem::put(t.slot, want, &before);
    if (r == mem::kWritten) {
        if (!back && held == lastHeld) logf("rates: 0x%08X %.4f s -> %.4f s (target %d rpm)", weapon, before, want, t.rpm);
        // Not our change, so the game rebuilt its data (a save was loaded): look for new copies too.
        if (!changed && !back) mem::startScan("the game put its own rate back");
    } else if (r == mem::kFailed) {
        logf("rates: 0x%08X could not be written", weapon);
    } else if (r == mem::kNotFound && !mem::g_busy && tick >= nextSearch) {
        nextSearch = tick + 15000;
        mem::startScan("this weapon's rate isn't where it was");
    }
    lastSlot = t.slot;
    lastRpm = t.rpm;
    lastHeld = held;
    // Not found: try again next second, as if it had just changed.
    lastWant = r == mem::kNotFound || r == mem::kFailed ? 0.0f : want;
}

// A round was fired: the time until the next one (hold.inc).
static void holdRate(int now, const Target& t) {
    if (!cfg.enabled || !cfg.hold || t.slot < 0 || t.rpm <= 0 || st.slow || mem::g_set[t.slot] == 0.0f) {
        hold::stop(g_hold);
        return;
    }
    const double ms = hold::round(g_hold, now, periodOf(t) * 1000.0, leastGap(), mem::g_set[t.slot] * 1000.0, bend());
    const double t0 = clockMs();
    const mem::Result r = mem::put(t.slot, static_cast<float>(ms / 1000.0), nullptr);
    const double took = clockMs() - t0;
    ++st.sets;
    st.setMs += took;
    if (took > st.setMax) st.setMax = took;
    if (r == mem::kNotFound || r == mem::kFailed) {
        hold::stop(g_hold);  // applyRate looks for it again
        mem::g_set[t.slot] = 0.0f;
    } else if (g_hold.strayed >= 10 && GetTickCount64() - mem::g_lastScan > 300000) {
        g_hold.strayed = 0;
        mem::startScan("the gun doesn't follow its rate");
    }
}

static float secondsBetweenShots() {
    const int slot = mem::slotOf(st.weapon);
    if (slot < 0) return 0.0f;
    if (g_hold.rounds > 0) {  // the shorter of the gaps that may be running now
        const double a = hold::gapOf(g_hold, g_hold.set), b = hold::gapOf(g_hold, g_hold.before);
        return static_cast<float>((a < b ? a : b) / 1000.0);
    }
    return mem::g_set[slot] > 0.0f ? mem::g_set[slot] : mem::kSlots[slot].vanilla;
}

static void scriptMain() {
    loadConfig();

    const uint64_t needed[] = {nid::PLAYER_PED_ID, nid::GET_CURRENT_PED_WEAPON,
                               nid::GET_WEAPONTYPE_GROUP, nid::IS_PED_SHOOTING,
                               nid::GET_GAME_TIMER};
    for (uint64_t id : needed) {
        if (!vh::nativeExists(id)) {
            logf("native 0x%016llX not found in this game: FireRate stops", static_cast<unsigned long long>(id));
            cfg.enabled = false;
            for (;;) vh::scriptWait(1000);
        }
    }
    logf("v" FIRERATE_VERSION " ready: changes %s, %zu weapon(s) in the list, game %u, ViceHook %06X",
         cfg.enabled ? "on" : "off", g_weapons.size(), vh::getGameVersion ? vh::getGameVersion() : 0,
         vh::getHookVersion ? vh::getHookVersion() : 0);

    for (;;) {
        // Menu changes are written to FireRate.ini a second after the last one.
        if (g_lastChange && GetTickCount64() - g_lastChange > 1000) {
            saveConfig();
            g_lastChange = 0;
        }

        int now = gameTimer();
        static int lastNow = now;
        static double lastReal = clockMs();
        const double real = clockMs();
        hold::frame(g_hold, now - lastNow);
        g_clock.step(now - lastNow, real - lastReal);
        st.slow = g_clock.slow();
        lastNow = now;
        lastReal = real;
        if (now - st.secondStart >= 1000 || now < st.secondStart) {
            st.tickRate = st.ticksThisSecond * 1000.0f / static_cast<float>(now - st.secondStart > 0 ? now - st.secondStart : 1000);
            st.ticksThisSecond = 0;
            st.secondStart = now;
        }
        ++st.ticksThisSecond;
        float ft = frameTime();
        if (ft > 0.0f && ft < 0.25f) st.frameMs = st.frameMs * 0.9f + ft * 1000.0f * 0.1f;

        Entity ped = playerPed();
        // Once the player is in the world (the weapon data is loaded by then), look for the rates,
        // five seconds after the first frame with a player.
        static ULONGLONG firstPed = 0;
        static bool scanned = false;
        const bool wasScanned = scanned;
        if (ped.valid() && !scanned) {
            if (!firstPed) firstPed = GetTickCount64();
            if (GetTickCount64() - firstPed > 5000) {
                scanned = true;
                mem::startScan("world loaded");
            }
        }
        if (!ped.valid()) {
            gameshots::g_mine = false;
            firstPed = 0;  // loading: look for the rates again once the player is back
            scanned = false;
            vh::scriptWait(0);
            continue;
        }
        uint32_t weapon = heldWeapon(ped);
        const bool drawn = weapon != st.weapon;
        if (weapon != st.weapon) {
            resetWeapon(weapon);
            if (st.gun) {
                Target t = targetFor(weapon);
                char name[128], target[96];
                weaponLabel(name, sizeof(name));
                targetText(t, target, sizeof(target));
                logf("holding 0x%08X %s, %s: %s", weapon, name, typeNameOf(st.type), target);
            }
        }
        Target t = targetFor(weapon);
        if (scanned) applyRate(weapon, drawn, t);
        soundmod::tick(scanned);
        gameshots::tick(weapon, drawn || scanned != wasScanned);
        bgsvol::tick(false);
        rguns::tick();

        if (st.gun) {
            // The flag is up on every frame that fires a round. (0.6.0 counted the ammo, which missed some.)
            const bool up = pedShooting(ped);
            const bool shot = up && st.rounds.see(st.lastShootingFlag, clockMs(), secondsBetweenShots());
            st.lastShootingFlag = up;
            if (shot) {
                recordShot(now, t.rpm);
                holdRate(now, t);
            } else if (st.burstShots > 0 && now - st.burstLast >= 400) {
                endBurst(t.rpm);
            }
        }

        drawOverlay(t);
        vh::scriptWait(0);
    }
}

// ---------------------------------------------------------------------------
// Kerosene addon: Addons > Fire Rate
// ---------------------------------------------------------------------------
static KeroItem g_limiterItem = 0;

static void KEROSENE_CALL onLimiter(void*, int32_t v) { cfg.enabled = v != 0; cfg.generalDirty = true; touched(); }
static void KEROSENE_CALL onOverlay(void*, int32_t v) { cfg.overlay = v; cfg.generalDirty = true; touched(); }
static void KEROSENE_CALL onRgunsMute(void*, int32_t v) { cfg.rgunsMute = v != 0; cfg.generalDirty = true; touched(); }
static void KEROSENE_CALL onBgs(void*, int32_t v) {
    cfg.bgsEveryRound = v != 0;
    bgs::keep(cfg.bgsEveryRound);
    cfg.generalDirty = true;
    touched();
}
static void KEROSENE_CALL onHold(void*, int32_t v) { cfg.hold = v != 0; hold::stop(g_hold); cfg.generalDirty = true; touched(); }
static void KEROSENE_CALL onEven(void*, int32_t v) { cfg.even = v; hold::stop(g_hold); cfg.generalDirty = true; touched(); }
static void KEROSENE_CALL onLogShots(void*, int32_t v) { cfg.logShots = v != 0; cfg.generalDirty = true; touched(); }

static void KEROSENE_CALL onGroup(void* user, int32_t v) {
    Group* g = static_cast<Group*>(user);
    g->on = v != 0;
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
    const int slot = mem::slotOf(w);
    if (slot < 0) return;  // no known rate in the game's data: a slider would do nothing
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
    snprintf(d, sizeof(d), "%s%s%sThe game's own rate is %d rpm; 0 leaves it at that.", w.realGun.empty() ? "" : "Real-world match: ",
             w.realGun.c_str(), w.realGun.empty() ? "" : ". ", static_cast<int>(60.0f / mem::kSlots[slot].vanilla + 0.5f));
    api->add_int(api->context, page, label, d, w.rpm, 0, 1500, 25, "%d rpm", onWeaponRpm, &w);
}

static void KEROSENE_CALL infoWeapon(void*, char* out, uint32_t cap) { weaponLabel(out, cap); }
static void KEROSENE_CALL infoTarget(void*, char* out, uint32_t cap) {
    targetText(targetFor(st.weapon), out, cap);
}
static void KEROSENE_CALL infoStatus(void*, char* out, uint32_t cap) {
    EnterCriticalSection(&mem::g_lock);
    snprintf(out, cap, "%s%s", mem::g_status, mem::g_busy ? " (searching)" : "");
    LeaveCriticalSection(&mem::g_lock);
}

static void KEROSENE_CALL infoBgs(void*, char* out, uint32_t cap) { snprintf(out, cap, "%s", bgs::g_state); }
static void KEROSENE_CALL infoSoundMod(void*, char* out, uint32_t cap) { snprintf(out, cap, "%s", soundmod::name()); }
static void KEROSENE_CALL infoRguns(void*, char* out, uint32_t cap) { snprintf(out, cap, "%s", soundmod::both() ? rguns::g_state : gameshots::state()); }
static void KEROSENE_CALL infoTwoMods(void*, char* out, uint32_t cap) { snprintf(out, cap, "two are on, keep one"); }

static void KEROSENE_CALL infoMeasured(void*, char* out, uint32_t cap) {
    int m = measuredRpm();
    if (m) snprintf(out, cap, "%d rpm", m);
    else snprintf(out, cap, "fire a burst");
}

static void KEROSENE_CALL onEffectsOff(void*, const KeroEventV1*) {
    // Turn Everything Off: put the game's own rates back for this session (not saved to FireRate.ini).
    cfg.enabled = false;
    if (g_api && g_limiterItem) g_api->item_set_toggle(g_api->context, g_limiterItem, 0);
}

static void KEROSENE_CALL onMenuOpened(void*, const KeroEventV1*) {  // the volume may have been changed elsewhere
    if (rguns::g_on && rguns::g_want < 0) {
        rguns::readMenu();
        soundmod::showVolume();
    }
    const int v = bgsvol::g_want < 0 && bgsvol::g_item ? bgsvol::percent() : -1;
    if (v >= 0 && g_api) g_api->item_set_int(g_api->context, bgsvol::g_item, v);
}

static void KEROSENE_CALL onMenuClosed(void*, const KeroEventV1*) {
    bgsvol::tick(true);
    if (g_lastChange) {  // save now instead of a second later
        saveConfig();
        g_lastChange = 0;
    }
}

static void buildMenu(const KeroseneApiV1* api) {
    void* c = api->context;
    const KeroMenu main = api->menu_create(c, "Fire Rate");
    if (!main) return;

    g_limiterItem = api->add_toggle(c, main, "Change Fire Rates",
        "Weapons fire at the rounds per minute set here. Off: the game's own rates. "
        "Other people's guns of the kind you hold fire at your rate too.",
        cfg.enabled ? 1 : 0, onLimiter, nullptr);
    static const char* const kOverlay[] = {"Off", "While Holding a Gun", "Always"};
    api->add_list(c, main, "Overlay", "The box in the bottom right: weapon hash, target and measured rate.",
                  kOverlay, 3, cfg.overlay, onOverlay, nullptr);

    if (soundmod::both())
        api->add_info(c, main, "Gun Sound Mods",
        "BGS - Better Gun Sounds and Realistic Guns are both on, so you hear two bangs for every shot. "
        "Remove or switch off one of them. The End key also does something in both.", infoTwoMods, nullptr);

    if (const int v = soundmod::g_bgs ? bgsvol::percent() : -1; v >= 0)
        bgsvol::g_item = api->add_int(c, main, "Better Gun Sounds Volume",
            "How loud the gunshots of BGS - Better Gun Sounds are, echoes included. 0 is silent. "
            "It's saved in BGS's own settings file.", v, 0, 100, 1, "%d%%", bgsvol::onSlider, nullptr);
    if (rguns::g_on) {
        soundmod::g_rgunsVolume = api->add_int(c, main, "Realistic Guns Volume",
            "How loud Realistic Guns by Back2Back is, explosions included. 0 is silent. This is the same volume as in its "
            "own menu, and it moves in steps of 10, a few steps a second.", 100, 0, 100, rguns::kStep, "%d%%", rguns::onSlider, nullptr);
        soundmod::showVolume();
        api->register_tick(c, soundmod::onUiTick, nullptr);
    }

    api->add_header(c, main, "Weapons");
    for (Group& g : g_groups) {
        g.page = api->menu_create(c, g.title);
        if (!g.page) continue;
        char desc[160];
        snprintf(desc, sizeof(desc), "Rates for %s.", g.title);
        api->add_link(c, main, g.title, desc, g.page);

        api->add_toggle(c, g.page, "Change This Group",
                        "Off: every weapon of this group fires at the game's own rate.", g.on ? 1 : 0, onGroup, &g);
        api->add_header(c, g.page, "Rounds per Minute");
        int gi = static_cast<int>(&g - g_groups);
        for (Weapon& w : g_weapons)
            if (w.group == gi) addWeaponRow(api, g.page, w);
    }

    api->add_header(c, main, "Weapon in Hand");
    api->add_info(c, main, "Weapon", "The weapon you hold now.", infoWeapon, nullptr);
    api->add_info(c, main, "Target", "The rate set for it.", infoTarget, nullptr);
    api->add_info(c, main, "Measured", "The rate of your last burst of fire.", infoMeasured, nullptr);
    api->add_info(c, main, "Status", "Whether the game's own fire rates were found in memory, so they can be changed.",
                  infoStatus, nullptr);

    const KeroMenu adv = api->menu_create(c, "Fire Rate: Advanced");
    if (adv) {
        api->add_link(c, main, "Advanced", "The gun sound mod, matching the frame rate, and the shot log.", adv);
        api->add_info(c, adv, "Gun Sound Mod", "The gun sound mod that was found when Kerosene started: BGS - Better Gun "
                      "Sounds or Realistic Guns by Back2Back. Reload the plugins to look again.", infoSoundMod, nullptr);
        if (soundmod::g_bgs) {
            api->add_toggle(c, adv, "Better Gun Sounds: Every Round",
                            "BGS plays one bang for several rounds when a gun fires on every frame. On: a bang for each.",
                            cfg.bgsEveryRound ? 1 : 0, onBgs, nullptr);
            api->add_info(c, adv, "Better Gun Sounds", "What BGS - Better Gun Sounds does now.", infoBgs, nullptr);
        }
        if (rguns::g_on && !soundmod::g_bgs)
            api->add_toggle(c, adv, "Realistic Guns: Mute the Game's Shots",
                            "The game's own gunshots would play over those of Realistic Guns. On: they are silent.",
                            cfg.rgunsMute ? 1 : 0, onRgunsMute, nullptr);
        if (rguns::g_on)
            api->add_info(c, adv, "Realistic Guns", "What Realistic Guns does now. It skips a round that comes less "
                      "than 45 ms after the last one. With Hold the Rate on, rounds are kept at least that far apart.", infoRguns, nullptr);
        api->add_toggle(c, adv, "Hold the Rate",
                        "The game only fires on whole frames, so guns slow down at a low frame rate. On: every shot is timed "
                        "so that the average is your rate. A gun can't fire more than once a frame.",
                        cfg.hold ? 1 : 0, onHold, nullptr);
        api->add_int(c, adv, "Even Rhythm",
                            "With Hold the Rate on: how far the rate may move from yours so that all rounds are equally far apart. "
                            "Higher sounds smoother at a low frame rate, 0% keeps your rate exactly but sounds uneven.",
                            cfg.even, 0, 35, 5, "%d%%", onEven, nullptr);
        api->add_toggle(c, adv, "Log Shots", "Writes every shot and its interval to ViceHook.log.",
                        cfg.logShots ? 1 : 0, onLogShots, nullptr);
    }

    if (KEROSENE_API_HAS(api, subscribe)) {
        api->subscribe(c, KEROSENE_EVENT_EFFECTS_OFF, onEffectsOff, nullptr);
        api->subscribe(c, KEROSENE_EVENT_MENU_OPENED, onMenuOpened, nullptr);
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
    loadConfig();  // no-op when the script already loaded it
    g_api = api;
    soundmod::look();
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
    bgsvol::tick(true);
    bgsvol::g_item = 0;
    soundmod::g_rgunsVolume = 0;
    for (Group& g : g_groups) g.page = 0;
}
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID ending) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        InitializeCriticalSection(&mem::g_lock);
        DisableThreadLibraryCalls(module);
        if (!vh::resolve()) return TRUE;  // not loaded by ViceHook: stay idle
        vh::scriptRegister(module, scriptMain);
    } else if (reason == DLL_PROCESS_DETACH) {
        if (vh::scriptUnregister) vh::scriptUnregister(module);
        // A plugin reload: leave the game with its own rates. When the game closes there is nothing to do.
        if (!ending && vh::scriptRegister) {
            mem::restoreAll();
            bgs::letGo();
        }
    }
    return TRUE;
}
