// Stands in for ViceHook.dll and the game's natives, for plugin_test.cpp and bgs_test.cpp.
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#define E extern "C" __declspec(dllexport)
E int g_gameTime = 0;  // the game's timer (0: the real one)
E uint32_t g_weapon = 0; E int g_playerValid = 1; E int g_shooting = 0; E int g_quiet = 0;
struct Script { HMODULE m; void (*main)(); void* fiber; void (*unload)(); };
static Script g_s[8]; static int g_count; static void* g_host; static uint64_t g_id, g_a[8]; alignas(16) static uint64_t g_r[4]; static int g_n;
static void CALLBACK run(void* p) { ((Script*)p)->main(); for (;;) SwitchToFiber(g_host); }
static Script* of(HMODULE m) { for (Script& s : g_s) if (s.m == m) return &s; return nullptr; }
E void scriptRegister(HMODULE m, void (*f)()) { for (Script& s : g_s) if (!s.m) { s = {m, f, nullptr, nullptr}; return; } }
E void scriptUnregister(HMODULE m) { if (Script* s = of(m)) { if (s->fiber) DeleteFiber(s->fiber); *s = {}; } }
E void scriptWait(DWORD) { SwitchToFiber(g_host); }
E void unloadHandlerRegister(HMODULE m, void (*f)()) { if (Script* s = of(m)) s->unload = f; }
E void leave(HMODULE m) { if (Script* s = of(m)) if (s->unload) s->unload(); }  // what a plugin reload does before unloading
E void tick() {
    if (!g_host) g_host = ConvertThreadToFiber(nullptr);
    for (Script& s : g_s) if (s.m) { if (!s.fiber) s.fiber = CreateFiber(1 << 20, run, &s); SwitchToFiber(s.fiber); }
}
E void nativeInit(uint64_t id) { g_id = id; g_n = 0; }
E void nativePush64(uint64_t v) { g_a[g_n++ & 7] = v; }
E BOOL nativeExists(uint64_t) { return TRUE; }
E uint64_t* nativeCall() {
    g_r[0] = g_r[1] = 0;
    if (g_id == 0x6471F11FF69D8A77ull) g_r[0] = g_playerValid;
    else if (g_id == 0x465FE2ABC5781BB4ull) *(uint32_t*)g_a[2] = g_weapon;
    else if (g_id == 0x32F80E5ECB9E97D7ull) g_r[0] = g_shooting;
    else if (g_id == 0x582C0998B0981713ull) g_r[0] = g_gameTime ? g_gameTime : GetTickCount();
    else if (g_id == 0xAE6600DA1235EB35ull) g_r[0] = 0x39D5C192;
    return g_r;
}
E char g_soundMod[128] = ""; E int g_looks = 0;  // the last line about the gun sound mod, and how many there were
E void logLine(const char* s) { if (const char* m = strstr(s, "gun sound mod: ")) { strncpy(g_soundMod, m + 15, 127); ++g_looks; } if (!g_quiet || strstr(s, "BGS")) printf("    log: %s\n", s); }  // g_quiet: only what is about BGS
E void drawRect(float, float, float, float, uint32_t) {}
E void drawText(const char*, float, float, float, uint32_t, int) {}
E uint32_t getGameVersion() { return 1794606036; }
E uint32_t getHookVersion() { return 0x001D02; }
// For BGS: an empty game image, and its own hooks for running outside the game.
E void* getGameBase() { static void* p = VirtualAlloc(nullptr, 0xA000000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); return p; }
E int worldGetAll(int, void*, int) { return 0; }
// The game's sound function: counts the sounds that reach it.
E int g_played = 0; E void* g_hookFn = nullptr; E void* g_hookAt = nullptr;
static uint64_t nothing(uint64_t, uint64_t, uint64_t, uint64_t) { ++g_played; return 0; }
E int hookInstall(HMODULE, void* at, void* fn, void** orig, const void*, int) { *orig = (void*)&nothing; g_hookAt = at; g_hookFn = fn; return 1; }
E BOOL hookRemove(int) { g_hookFn = g_hookAt = nullptr; return TRUE; }
E bool testEndKey() { return false; }
E const uint8_t* testFindSheet(void*, uint32_t, uint32_t) { return nullptr; }
E bool testRay(void**) { return false; }
E int testMix = 1;
