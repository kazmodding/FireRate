// BGS - Better Gun Sounds plays a bang when the game's "is shooting" flag goes up. Once a gun fires on every
// frame, the flag stays up for the whole burst and BGS plays one bang for all of it: at 21 frames a second that
// starts around 640 rpm. This replaces the one comparison in BGS that decides (in memory only, its file isn't
// touched) with a question to this plugin: is this frame a new round?
//
// The flag is up only on the frames where a round leaves. In case it ever stays up longer (many frames a second),
// a round is only new once half of the time between shots has gone by.

static double clockMs() {
    static LARGE_INTEGER freq{};
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return static_cast<double>(t.QuadPart) * 1000.0 / static_cast<double>(freq.QuadPart);
}

// Turns the flag, seen once a frame, into rounds. between: seconds between shots, 0 when not known (then only a
// flag that goes up counts, as in BGS itself).
struct RoundClock {
    double last = -1e9;
    bool see(bool wasUp, double nowMs, float between) {
        const bool fresh = !wasUp || (between > 0.0f && nowMs - last >= 500.0 * between);
        if (fresh) last = nowMs;
        return fresh;
    }
};

static float secondsBetweenShots();  // of the weapon in hand, as the game has it now; 0: not known

namespace bgs {
static const wchar_t kModule[] = L"BGS - Better Gun Sounds.asi";

// and bpl,1 / je / cmp byte [rbx+iShot],dil / jne +18h / ... call shot / ... mov [rbx+iShot],bpl
//                  ^ kAt: these 7 bytes become "call stub; 2-byte nop"
static const int kPattern[] = {0x40, 0x80, 0xE5, 0x01, 0x74, 0x21, 0x40, 0x38, 0xBB, -1, -1, 0x00, 0x00, 0x75, 0x18, 0xC5, 0xF8, 0x10, 0x43,
                               0x20, 0x48, 0x8D, 0x54, 0x24, 0x20, 0x48, 0x8B, 0xCB, 0xC5, 0xF8, 0x11, 0x44, 0x24, 0x20, 0xE8, -1,   -1,
                               -1,   -1,   0x48, 0x8B, 0x03, 0x40, 0x88, 0xAB, -1,   -1,   0x00, 0x00};
constexpr int kLen = sizeof(kPattern) / sizeof(kPattern[0]);
constexpr int kAt = 6, kFlagAt = 9, kFlagAgainAt = 45;

using AskFn = uint8_t (*)(uint8_t wasUp);
// Lives in a page of its own near BGS and stays there, so nothing breaks if either plugin is unloaded first:
// with no function in "ask" it does what BGS did.
#pragma pack(push, 1)
struct Stub {
    uint8_t code[56];
    AskFn ask;
    char mark[16];
};
#pragma pack(pop)
static const char kMark[16] = "FireRate-BGS-1";

static Stub* g_stub = nullptr;
static uint8_t* g_site = nullptr;   // the 7 bytes
static HMODULE g_seen = nullptr;    // the BGS that was looked at last
static const char* g_state = "not installed";
static RoundClock g_clock;
static int g_extra = 0;             // rounds BGS would have missed, for the log

static uint8_t ask(uint8_t wasUp) {
    const bool fresh = g_clock.see(wasUp != 0, clockMs(), secondsBetweenShots());
    if (fresh && wasUp) ++g_extra;
    return fresh ? 1 : 0;
}

static bool samePlace(const uint8_t* p, bool ours) {
    for (int i = 0; i < kLen; ++i) {
        if (ours && i >= kAt && i < kAt + 7) continue;
        if (kPattern[i] >= 0 && p[i] != kPattern[i]) return false;
    }
    if (ours) return p[kAt] == 0xE8 && p[kAt + 5] == 0x66 && p[kAt + 6] == 0x90;
    return !memcmp(p + kFlagAt, p + kFlagAgainAt, 4);
}

static Stub* makeStub(uint8_t* site, uint32_t flag) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t step = si.dwAllocationGranularity, at = reinterpret_cast<uintptr_t>(site) & ~(step - 1);
    uint8_t* page = nullptr;
    for (uintptr_t d = step; d < 0x70000000 && !page; d += step) {  // near enough for a 5-byte call
        for (uintptr_t a : {at - d, at + d}) {
            MEMORY_BASIC_INFORMATION mbi;
            if (page || a > at + d || !VirtualQuery(reinterpret_cast<LPCVOID>(a), &mbi, sizeof(mbi)) || mbi.State != MEM_FREE) continue;
            page = static_cast<uint8_t*>(VirtualAlloc(reinterpret_cast<LPVOID>(a), sizeof(Stub), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        }
    }
    if (!page) return nullptr;
    Stub* s = reinterpret_cast<Stub*>(page);
    memset(s->code, 0xCC, sizeof(s->code));
    // Leaves the zero flag set when this is a new round, as BGS's own comparison did.
    uint8_t c[] = {
        0x48, 0x83, 0xEC, 0x28,                    // sub rsp, 28h
        0x0F, 0xB6, 0x8B, 0, 0, 0, 0,              // movzx ecx, byte [rbx+iShot]
        0x48, 0x8B, 0x05, 0, 0, 0, 0,              // mov rax, [ask]
        0x48, 0x85, 0xC0,                          // test rax, rax
        0x74, 0x09,                                // jz own
        0xFF, 0xD0,                                // call rax
        0x48, 0x83, 0xC4, 0x28,                    // add rsp, 28h
        0x3C, 0x01,                                // cmp al, 1
        0xC3,                                      // ret
        0x48, 0x83, 0xC4, 0x28,                    // own: add rsp, 28h
        0x84, 0xC9,                                // test cl, cl
        0xC3};                                     // ret
    static_assert(sizeof(c) <= sizeof(s->code), "the stub's code must fit");
    memcpy(c + 7, &flag, 4);
    const int32_t rel = static_cast<int32_t>(offsetof(Stub, ask)) - 18;
    memcpy(c + 14, &rel, 4);
    memcpy(s->code, c, sizeof(c));
    memcpy(s->mark, kMark, sizeof(s->mark));
    s->ask = nullptr;
    DWORD old;
    VirtualProtect(page, sizeof(Stub), PAGE_EXECUTE_READWRITE, &old);
    FlushInstructionCache(GetCurrentProcess(), page, sizeof(Stub));
    return s;
}

// Finds the place, once per loaded BGS. Runs on the game's script thread, as BGS does: BGS is waiting for its next
// frame meanwhile, never in the middle of these bytes.
static void attach(HMODULE m) {
    g_seen = m;
    g_site = nullptr;
    g_stub = nullptr;
    auto* base = reinterpret_cast<uint8_t*>(m);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    auto* sec = IMAGE_FIRST_SECTION(nt);
    uint8_t *own = nullptr, *left = nullptr;
    int n = 0;
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        if (!(sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) || sec[i].Misc.VirtualSize < static_cast<DWORD>(kLen)) continue;
        uint8_t *p = base + sec[i].VirtualAddress, *end = p + sec[i].Misc.VirtualSize - kLen;
        for (; p <= end; ++p) {
            if (*p != 0x40) continue;
            if (samePlace(p, false)) own = p, ++n;
            else if (samePlace(p, true)) left = p, ++n;
        }
    }
    if (n != 1) {
        g_state = "this version isn't known: left alone";
        logf("BGS: its shot check was found %d time(s), so it is left alone", n);
        return;
    }
    if (left) {  // from before this plugin was reloaded
        int32_t rel;
        memcpy(&rel, left + kAt + 1, 4);
        auto* s = reinterpret_cast<Stub*>(left + kAt + 5 + rel);
        if (memcmp(s->mark, kMark, sizeof(kMark))) {
            g_state = "changed by something else: left alone";
            return;
        }
        g_stub = s;
        g_site = left + kAt;
    } else {
        uint32_t flag;
        memcpy(&flag, own + kFlagAt, 4);
        Stub* s = makeStub(own + kAt, flag);
        DWORD old;
        if (!s || !VirtualProtect(own + kAt, 7, PAGE_EXECUTE_READWRITE, &old)) {
            g_state = "could not be changed";
            logf("BGS: its shot check could not be changed");
            return;
        }
        uint8_t c[7] = {0xE8, 0, 0, 0, 0, 0x66, 0x90};
        const int32_t rel = static_cast<int32_t>(s->code - (own + kAt + 5));
        memcpy(c + 1, &rel, 4);
        memcpy(own + kAt, c, sizeof(c));
        VirtualProtect(own + kAt, 7, old, &old);
        FlushInstructionCache(GetCurrentProcess(), own + kAt, 7);
        g_stub = s;
        g_site = own + kAt;
    }
    logf("BGS: found, its shot check at +0x%X now asks this plugin", static_cast<unsigned>(g_site - base));
}

// After looking for BGS, and when its switch in the menu is used.
static void keep(bool on) {
    const HMODULE m = GetModuleHandleW(kModule);
    if (!m) {
        g_seen = nullptr;
        g_stub = nullptr;
        g_site = nullptr;
        g_state = "not installed";
        return;
    }
    if (m != g_seen || (g_site && *g_site != 0xE8)) attach(m);  // the second: reloaded at the same address
    if (!g_stub) return;
    g_stub->ask = on ? ask : nullptr;
    g_state = on ? "a bang for every round" : "as BGS does it";
}

static void letGo() {  // unloading: BGS goes back to its own way
    if (g_stub && GetModuleHandleW(kModule) == g_seen) g_stub->ask = nullptr;
    g_stub = nullptr;
}
}  // namespace bgs
