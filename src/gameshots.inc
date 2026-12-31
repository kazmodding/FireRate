// The game's own gunshots, silent while Realistic Guns plays its own.
//
// Realistic Guns brings silent copies of the game's sound files for this, but they need a part of VISE that puts files
// in place of the game's, and that isn't always there. Without them the game's shots play over the mod's. So the game's
// sound function asks here first, in memory only: none of the mod's files is changed, and the game's neither.
//
// How a gunshot is told from other sounds comes from BGS - Better Gun Sounds by Kepyyy (its mute.h; MIT licence, see
// LICENSE-BGS.txt). With BGS on, nothing here is used: BGS silences the shots it replaces by itself.
namespace gameshots {
constexpr uint32_t kGame = 1794606036;  // 1.0.2.1: the addresses are this version's, and their bytes are compared too
constexpr uint32_t kPlay = 0x4A7680, kFind = 0x4DD3550, kBank = 0x764E3A8;
constexpr uint32_t kCommon = 0x1DD4AE;     // a layer that every gun of the player shares
constexpr uint32_t kShotName = 0xE391E9E5; // the slot "shot" in a weapon's sheet of sounds, the player's shots
static const uint8_t kPlayBytes[32] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0xE0, 0x03, 0x00,
                                       0x00, 0x80, 0xB9, 0xA4, 0x00, 0x00, 0x00, 0x00, 0x0F, 0x84, 0xE1, 0x00, 0x00, 0x00, 0x4C, 0x8D};
static const uint8_t kFindBytes[16] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x44, 0x89, 0xC7, 0x48, 0x89, 0xCB, 0xE8, 0x2E, 0xFE};

using PlayFn = uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t);
using FindFn = const uint8_t* (*)(void*, uint32_t, uint32_t);
static PlayFn g_play = nullptr;
static FindFn g_find = nullptr;
static uint8_t* g_base = nullptr;
static int g_hook = 0;
static bool g_running = false;                    // Realistic Guns' script has listed its menu in this session
static std::vector<uint32_t> g_guns;              // the guns it has a sound for
static const char* g_state = "not used";
static std::atomic<bool> g_mine{false}, g_others{false};  // silence: the gun in the player's hands, other people's
static std::atomic<int> g_inside{0}, g_silenced{0}, g_silencedOthers{0};

static uint32_t slotName(uint64_t id, bool& gun) {  // gun: the sheet is a weapon's (it has a slot "shot")
    gun = false;
    __try {
        void* bank = *reinterpret_cast<void**>(g_base + kBank);
        const uint8_t* f = bank ? g_find(bank, static_cast<uint32_t>(id), 0x31) : nullptr;
        if (!f) return 0;
        const uint32_t n = *reinterpret_cast<const uint16_t*>(f + 5), k = id >> 32 & 0xFFFFF;
        for (uint32_t i = 0; i < n && i < 64 && !gun; ++i) gun = *reinterpret_cast<const uint32_t*>(f + 7 + i * 12) == kShotName;
        return k < n ? *reinterpret_cast<const uint32_t*>(f + 7 + k * 12) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// Other people's shots play one of these four slots at random.
static bool theirs(uint32_t name) {
    return name == 0x150B2893 || name == 0x4F485502 || name == 0xA1960D7D || name == 0xD19A5391;
}

static bool silence(uint64_t id, bool& leave) {  // leave: a gunshot that stays the game's, with its layers
    const bool mine = g_mine;
    if (static_cast<uint32_t>(id) == kCommon) return mine;
    bool gun;
    const uint32_t name = slotName(id, gun);
    if (name == kShotName) {
        leave = !mine;
        if (mine) ++g_silenced;
        return mine;
    }
    if (!gun || !g_others || !theirs(name)) return false;
    ++g_silencedOthers;
    return true;
}

static thread_local int t_left;  // inside a gunshot that was left to the game
static uint64_t onPlay(uint64_t who, uint64_t id, uint64_t params, uint64_t d) {  // in place of the game's function
    ++g_inside;
    bool leave = false;
    uint64_t r = 0;
    if (!((g_mine || g_others) && id >> 52 == 9 && !t_left && silence(id, leave))) {
        t_left += leave;
        r = g_play(who, id, params, d);
        t_left -= leave;
    }
    --g_inside;
    return r;
}

// The guns in the lists GUN_SET and ALT_GUNS of the script, without those whose sound comes on top of the game's
// ("keep = true": launchers). The later name counts, as in the script.
static void readGuns(const std::string& script) {
    std::map<uint32_t, std::string> guns;
    std::set<std::string> keeps;
    bool list = false;
    for (size_t at = 0; at < script.size();) {
        size_t end = script.find('\n', at);
        if (end == std::string::npos) end = script.size();
        const std::string line = script.substr(at, end - at);
        at = end + 1;
        if (!line.compare(0, 15, "local GUN_SET =") || !line.compare(0, 16, "local ALT_GUNS =")) list = true;
        else if (line[0] == '}') list = false;
        const size_t word = line.find_first_not_of(" \t");
        if (word == std::string::npos) continue;
        if (list && !line.compare(word, 3, "[0x")) {
            const uint32_t hash = strtoul(line.c_str() + word + 1, nullptr, 16);
            const size_t a = line.find('"'), b = a == std::string::npos ? a : line.find('"', a + 1);
            if (b != std::string::npos) guns[hash] = line.substr(a + 1, b - a - 1);
        } else if (!list && line.find("keep = true") != std::string::npos && line.find(" = {") != std::string::npos) {
            keeps.insert(line.substr(word, line.find(" = {") - word));
        }
    }
    g_guns.clear();
    for (const auto& g : guns)
        if (!keeps.count(g.second)) g_guns.push_back(g.first);
}

static bool knownGame() {
    __try {
        return !memcmp(g_base + kFind, kFindBytes, sizeof(kFindBytes));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

static void letGo() {  // before this plugin is unloaded: the game has its sounds back
    g_mine = g_others = false;
    if (!g_hook) return;
    vh::hookRemove(g_hook);
    g_hook = 0;
    for (const ULONGLONG t = GetTickCount64(); g_inside > 0 && GetTickCount64() - t < 200;) Sleep(0);
}

// Once, after Realistic Guns was found without BGS. On the game's script thread.
static void start() {
    std::string script;
    if (readText(rguns::scriptFile(), script)) readGuns(script);
    g_base = vh::getGameBase ? static_cast<uint8_t*>(vh::getGameBase()) : nullptr;
    if (g_guns.empty()) g_state = "the game's shots stay: its list of guns can't be read";
    else if (!vh::hookInstall || !vh::hookRemove || !vh::unloadHandlerRegister) g_state = "the game's shots stay: ViceHook is too old";
    else if (!g_base || !vh::getGameVersion || vh::getGameVersion() != kGame || !knownGame()) g_state = "the game's shots stay: this game version isn't known";
    else {
        g_find = reinterpret_cast<FindFn>(g_base + kFind);
        g_hook = vh::hookInstall(g_module, g_base + kPlay, reinterpret_cast<void*>(onPlay), reinterpret_cast<void**>(&g_play), kPlayBytes, sizeof(kPlayBytes));
        if (g_hook > 0) vh::unloadHandlerRegister(g_module, letGo);
        else g_hook = 0;
        g_state = g_hook ? "the game's own shots are silent" : "the game's shots stay: its sounds can't be reached";
    }
    logf("Realistic Guns: %zu gun(s) in its list; %s", g_guns.size(), g_state);
}

// Every frame. look: a weapon was just drawn, or the world just loaded. Only then is it checked whether the script really
// runs, until it does: a script that didn't start must not leave the guns without any sound.
static void tick(uint32_t weapon, bool look) {
    if (!g_hook) return;
    if (!g_running && look) {
        rguns::readMenu();
        g_running = rguns::g_page && rguns::writtenThisSession();
        if (g_running) logf("Realistic Guns: its script runs, so the game's own shots are silent now");
    }
    const bool on = g_running && cfg.rgunsMute;
    g_others = on;
    g_mine = on && std::find(g_guns.begin(), g_guns.end(), weapon) != g_guns.end();
}

static const char* state() {
    if (!g_hook) return g_state;
    return !cfg.rgunsMute ? "the game's own shots are left on" : g_running ? g_state : "waiting for its script";
}
}  // namespace gameshots
