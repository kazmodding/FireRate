// ---------------------------------------------------------------------------
// The game's own time between shots, changed in memory
// ---------------------------------------------------------------------------
// The fire interval is data: weapon_metadata.rpf/_common/weaponcontrolgraphstimings.zmt holds a timing
// table per weapon class, and its value 0x297A5E32 is the seconds between shots. In memory each value is
// a 24-byte record: a tag, then the float. A plain value's tag is 0xE4DF46D5; exceptions for one weapon or
// fire mode follow their value and carry a tag of their own. A table is recognised by the two values before
// the interval, every exception's tag and the value after it. Only the 4 bytes of the interval are written,
// and only right after that fingerprint has been checked again.
namespace mem {
constexpr uint32_t kTag = 0xE4DF46D5u;
constexpr size_t kRec = 24;
constexpr int kMaxExtra = 5;
constexpr size_t kSpan = kRec * (2 + 1 + kMaxExtra + 1);

struct Table {
    const char* name;
    uint32_t before2, before1, after;  // the neighbouring values, as bits
    int extras;
    uint32_t extraTag[kMaxExtra];
};
static const Table kTables[] = {
    {"autorifle carbine", 0x3F1EB852, 0x3E84373F, 0x3F3E4A17, 0, {}},
    {"autorifle assault", 0x3F2F59CD, 0x3E84373F, 0x3F4F7E2C, 3, {0xD006E36A, 0xC073CABE, 0x9C2A3068}},
    {"autorifle battle", 0x3F1CE832, 0x3E84373F, 0x3F4F7E2C, 0, {}},
    {"autorifle bullpup", 0x3F5A221D, 0x3E84373F, 0x3F621438, 0, {}},
    {"autorifle special", 0x3F2EB0D9, 0x3E84373F, 0x3F3E4A17, 0, {}},
    {"machine guns", 0x3F4B2CD8, 0x3E84373F, 0x3F6D84D3, 0, {}},
    {"pistols", 0x3EC80E49, 0x3E8B9735, 0x3F2A32F4, 5, {0x0CF91F08, 0x84B8DB84, 0xB9553050, 0xFD7D5B6B, 0x7424E433}},
    {"smg assault", 0x3F570E2C, 0x3E84373F, 0x3F621438, 0, {}},
    {"smg combat pdw", 0x3F05A33C, 0x3E84373F, 0x3F45421C, 0, {}},
    {"smg compact", 0x3F0DE96C, 0x3E84373F, 0x3F45421C, 0, {}},
    {"smg machine", 0x3F1233BE, 0x3E8177EA, 0x3F45421C, 0, {}},
    {"smg heavy and micro", 0x3EC987E8, 0x3E81769B, 0x3F37F3E0, 1, {0x00DD3F62}},
    {"smg tactical", 0x3F28FA05, 0x3E822AD4, 0x3F37F3E0, 0, {}},
};
constexpr int kTableCount = sizeof(kTables) / sizeof(kTables[0]);

// One interval in the game's data: the table and the record in it (0: the plain value, 1..: an exception).
struct Slot {
    int table, record;
    float vanilla;
};
static const Slot kSlots[] = {
    {0, 0, 0.0857f}, {1, 0, 0.1f},    {2, 0, 0.0923f}, {3, 0, 0.0667f},  {4, 0, 0.08f},
    {5, 0, 0.1f},    {6, 4, 0.07f},   {6, 5, 0.05f},   {7, 0, 0.067f},   {8, 0, 0.06f},
    {9, 0, 0.075f},  {10, 0, 0.0667f}, {11, 0, 0.055f}, {11, 1, 0.0632f}, {12, 0, 0.0667f},
};
constexpr int kSlotCount = sizeof(kSlots) / sizeof(kSlots[0]);

struct WeaponSlot {
    uint32_t hash;
    int slot;
};
static const WeaponSlot kWeaponSlots[] = {
    {0x298D4E30, 0},  {0x01B42DD9, 1},  {0x5DD5E66D, 1},  {0xD20C3144, 2},  {0x1CDD313E, 3},  {0xB371B958, 4},
    {0xF2FB85F4, 5},  {0xD1882243, 5},  {0x58A6DAA2, 6},  {0xB46F4EFE, 7},  {0x78F78BAD, 8},  {0x42A2194A, 9},
    {0x9B877501, 10}, {0xEDDA1BF8, 10}, {0x817F229B, 11}, {0x241C85A2, 12}, {0x5EA6E528, 13}, {0x3B209582, 14},
};
static int slotOf(uint32_t hash) {
    for (const WeaponSlot& w : kWeaponSlots)
        if (w.hash == hash) return w.slot;
    return -1;
}
static int slotOf(const Weapon& w) {
    for (uint32_t h : w.hashes) {
        int s = slotOf(h);
        if (s >= 0) return s;
    }
    return -1;
}

static bool readSafe(uintptr_t a, void* out, size_t n) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<LPCVOID>(a), out, n, &got) && got == n;
}

static uint32_t u32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
static size_t spanOf(const Table& t) { return kRec * (2 + 1 + t.extras + 1); }

// p: where the record two before the interval would be, with spanOf(t) readable bytes.
static bool matches(const Table& t, const uint8_t* p) {
    if (u32(p) != kTag || u32(p + 4) != t.before2) return false;
    if (u32(p + kRec) != kTag || u32(p + kRec + 4) != t.before1) return false;
    const uint8_t* own = p + 2 * kRec;
    if (u32(own) != kTag) return false;
    for (int i = 0; i < t.extras; ++i)
        if (u32(own + (i + 1) * kRec) != t.extraTag[i]) return false;
    const uint8_t* next = own + (1 + t.extras) * kRec;
    if (u32(next) != kTag || u32(next + 4) != t.after) return false;
    for (int i = 0; i <= t.extras; ++i) {  // every interval must look like one
        float f;
        memcpy(&f, own + i * kRec + 4, 4);
        if (!(f >= 0.01f && f <= 5.0f)) return false;
    }
    return true;
}

struct Found {
    int table;
    uintptr_t addr;  // the record two before the interval
};
static CRITICAL_SECTION g_lock;      // guards g_found and g_status
static std::vector<Found> g_found;
static volatile LONG g_busy = 0;
static ULONGLONG g_lastScan = 0;     // when the last search ended
static char g_status[160] = "waiting for the world to load";
static uintptr_t g_quick[kTableCount];  // guarded by g_lock; for putQuick; 0: not known, or more than one copy
static float g_set[kSlotCount];      // what each slot was last set to; 0: never changed

static void setStatus(const char* s) {
    EnterCriticalSection(&g_lock);
    snprintf(g_status, sizeof(g_status), "%s", s);
    LeaveCriticalSection(&g_lock);
}

static DWORD WINAPI scanThread(LPVOID module) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    {
        const ULONGLONG t0 = GetTickCount64();
        std::vector<Found> found;
        std::vector<uint8_t> buf;
        unsigned long long scanned = 0;
        // Graphics memory (write-combined or uncached) is skipped: very slow to read, no game data.
        auto scanRange = [&](uintptr_t lo, uintptr_t hi, uintptr_t skipLo, uintptr_t skipHi) {
            uintptr_t a = lo;
            MEMORY_BASIC_INFORMATION mbi;
            while (a < hi && VirtualQuery(reinterpret_cast<LPCVOID>(a), &mbi, sizeof(mbi)) == sizeof(mbi)) {
                uintptr_t base = reinterpret_cast<uintptr_t>(mbi.BaseAddress), next = base + mbi.RegionSize;
                DWORD pr = mbi.Protect & 0xFF;
                bool readable = mbi.State == MEM_COMMIT && !(mbi.Protect & (PAGE_GUARD | PAGE_NOCACHE | PAGE_WRITECOMBINE)) &&
                                (pr == PAGE_READWRITE || pr == PAGE_WRITECOPY || pr == PAGE_READONLY ||
                                 pr == PAGE_EXECUTE_READWRITE || pr == PAGE_EXECUTE_READ);
                uintptr_t from = base > lo ? base : lo, to = next < hi ? next : hi;
                if (readable && mbi.Type != MEM_IMAGE && !(from >= skipLo && to <= skipHi)) {
                    const size_t chunk = 4u << 20;
                    for (uintptr_t c = from; c < to; c += chunk) {
                        size_t n = static_cast<size_t>(next - c < chunk + kSpan ? next - c : chunk + kSpan);
                        buf.resize(n);
                        const uintptr_t mine = reinterpret_cast<uintptr_t>(buf.data());
                        if (c < mine + buf.capacity() && mine < c + n) continue;  // this search's own copy
                        if (!readSafe(c, buf.data(), n)) continue;
                        scanned += n;
                        const uint8_t* p0 = buf.data();
                        const uint8_t* end = p0 + (n < chunk ? n : chunk);
                        for (const uint8_t* q = p0; q < end; ++q) {
                            q = static_cast<const uint8_t*>(memchr(q, kTag & 0xFF, end - q));
                            if (!q) break;
                            size_t i = static_cast<size_t>(q - p0);
                            if ((i & 3) || i + 8 > n || u32(q) != kTag) continue;
                            for (int t = 0; t < kTableCount; ++t)
                                if (i + spanOf(kTables[t]) <= n && matches(kTables[t], q)) found.push_back({t, c + i});
                        }
                    }
                }
                if (next <= a) break;
                a = next;
            }
        };
        // The game kept this data about 4.7 GB up in every test: look there first, then everywhere.
        scanRange(0x100000000ull, 0x200000000ull, 0, 0);
        bool wide = false;
        if (found.empty()) {
            wide = true;
            SYSTEM_INFO si;
            GetSystemInfo(&si);
            scanRange(reinterpret_cast<uintptr_t>(si.lpMinimumApplicationAddress),
                      reinterpret_cast<uintptr_t>(si.lpMaximumApplicationAddress), 0x100000000ull, 0x200000000ull);
        }
        int kinds = 0;
        for (int t = 0; t < kTableCount; ++t) {
            int copies = 0;
            for (const Found& f : found) copies += f.table == t;
            kinds += copies > 0;
            if (copies != 1) logf("rates: table \"%s\" found %d time(s)", kTables[t].name, copies);
        }
        logf("rates: searched %.1f GB in %llu ms (%s): %d of %d tables", scanned / 1073741824.0, GetTickCount64() - t0,
             wide ? "everywhere" : "the usual place", kinds, kTableCount);
        char s[160];
        if (kinds) snprintf(s, sizeof(s), "ready (%d of %d tables)", kinds, kTableCount);
        else snprintf(s, sizeof(s), "the game's rates were not found");
        setStatus(s);
        EnterCriticalSection(&g_lock);
        g_found.swap(found);
        memset(g_quick, 0, sizeof(g_quick));
        LeaveCriticalSection(&g_lock);
        g_lastScan = GetTickCount64();
    }
    InterlockedExchange(&g_busy, 0);
    FreeLibraryAndExitThread(static_cast<HMODULE>(module), 0);
}

static void startScan(const char* why) {
    if (InterlockedCompareExchange(&g_busy, 1, 0) != 0) return;
    // The search keeps the plugin loaded until it ends, so a plugin reload can't pull its code away.
    HMODULE self = nullptr;
    HANDLE t = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&scanThread), &self)) {
        logf("rates: searching for the game's fire rates (%s)", why);
        t = CreateThread(nullptr, 0, scanThread, self, 0, nullptr);
        if (!t) FreeLibrary(self);
    }
    if (t) CloseHandle(t);
    else InterlockedExchange(&g_busy, 0);
}

enum Result { kNotFound, kSame, kWritten, kFailed };

// The quick way, for every shot. Asking Windows about memory took about 15 ms a time under LarpCity, so once a table has been
// checked and written the careful way, its copy is checked and written directly. Any surprise goes back to the careful way.

static bool putQuick(uintptr_t addr, const Table& t, size_t off, float seconds, float* now) {  // no C++ objects here (SEH)
    __try {
        uint8_t b[kSpan];
        memcpy(b, reinterpret_cast<const void*>(addr), spanOf(t));
        if (!matches(t, b)) return false;
        memcpy(now, b + off, 4);
        if (*now != seconds) *reinterpret_cast<volatile float*>(addr + off) = seconds;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Sets one slot in every copy of its table. before: the value that was there.
static Result put(int slot, float seconds, float* before) {
    const Slot& s = kSlots[slot];
    const Table& t = kTables[s.table];
    Result r = kNotFound;
    uintptr_t quick = 0;
    EnterCriticalSection(&g_lock);
    if (g_quick[s.table]) {
        float now = 0.0f;
        if (putQuick(g_quick[s.table], t, (2 + s.record) * kRec + 4, seconds, &now)) {
            LeaveCriticalSection(&g_lock);
            if (before) *before = now;
            g_set[slot] = seconds;
            return now == seconds ? kSame : kWritten;
        }
        g_quick[s.table] = 0;
    }
    int copies = 0;
    for (const Found& f : g_found) {
        if (f.table != s.table) continue;
        ++copies;
        uint8_t b[kSpan];
        if (!readSafe(f.addr, b, spanOf(t)) || !matches(t, b)) continue;  // no longer there
        const size_t off = (2 + s.record) * kRec + 4;
        float now;
        memcpy(&now, b + off, 4);
        const uintptr_t at = f.addr + off;
        if (now == seconds) {
            if (r == kNotFound) r = kSame;
            continue;
        }
        DWORD old = 0;
        MEMORY_BASIC_INFORMATION mbi{};
        VirtualQuery(reinterpret_cast<LPCVOID>(at), &mbi, sizeof(mbi));
        const DWORD pr = mbi.Protect & 0xFF;
        const bool locked = pr == PAGE_READONLY || pr == PAGE_EXECUTE_READ;
        if (locked) VirtualProtect(reinterpret_cast<LPVOID>(at), 4, PAGE_READWRITE, &old);
        SIZE_T n = 0;
        const bool ok = WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<LPVOID>(at), &seconds, 4, &n) && n == 4;
        if (locked) VirtualProtect(reinterpret_cast<LPVOID>(at), 4, old, &old);
        if (before) *before = now;
        r = ok ? kWritten : kFailed;
        if (!ok) break;
        const bool plain = pr == PAGE_READWRITE || pr == PAGE_WRITECOPY || pr == PAGE_EXECUTE_READWRITE;
        quick = plain ? f.addr : 0;
        static bool told = false;
        if (!plain && !told) logf("rates: the data is write-protected (0x%lX), so every change takes the slow way", mbi.Protect);
        told = told || !plain;
    }
    if (copies == 1) g_quick[s.table] = quick;
    LeaveCriticalSection(&g_lock);
    if (r == kSame || r == kWritten) g_set[slot] = seconds;
    return r;
}

// Puts the game's own rates back wherever this plugin changed them.
static void restoreAll() {
    for (int i = 0; i < kSlotCount; ++i)
        if (g_set[i] != 0.0f && g_set[i] != kSlots[i].vanilla) put(i, kSlots[i].vanilla, nullptr);
}
}  // namespace mem
