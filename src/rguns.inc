// Realistic Guns by Back2Back is a script of VISE. It plays a bang when a round leaves the magazine, so it follows
// any rate by itself and nothing of it is changed here (gameshots.inc silences the game's shots under it). (It skips a round that comes less than 45 ms after the last.)
//
// This only finds out whether it is there, and moves its volume the way VISE's own menu does: scripts list their
// menu rows in %LOCALAPPDATA%\VISE\custom_menu.json and take a click from custom_menu_cmd.json beside it. Its page has
// the rows "Volume: 60%", "Softer (-10%)" and "Louder (+10%)", so the volume moves in steps of 10, one click at a time.
namespace rguns {
static const wchar_t kRunner[] = L"vise-luau.asi";  // the part of VISE that runs scripts
static const wchar_t kScript[] = L"real_guns_sound.luau";
static const char kPage[] = "back2back_guns_sound";
constexpr int kStep = 10;
constexpr double kSkipsMs = 45.0;

static bool g_on = false;           // it is there, and VISE runs scripts
static int g_volume = -1;           // percent, -1: not known
static const char* g_state = "not installed";
static std::wstring g_menuFile, g_cmdFile;
static FILETIME g_menuTime{};       // of the menu file that was read last
static int g_want = -1;             // percent to go to, -1: nowhere
static int g_rowShows = -1;         // what the slider shows
static int g_expect = -1;           // what the volume must be after the last click
static int g_waits = 0;
static ULONGLONG g_next = 0;

// The rows of our page in the menu file. Reads any JSON, whatever the order of the keys.
struct MenuReader {
    const char *p, *end;
    std::string volume;             // the text of the row "volume"
    bool found = false;             // our page is there

    struct Seen { std::string id, label, volume; };
    void space() { while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p; }
    bool eat(char c) {
        space();
        if (p >= end || *p != c) return false;
        ++p;
        return true;
    }
    bool text(std::string& out) {
        out.clear();
        if (!eat('"')) return false;
        for (; p < end && *p != '"'; ++p) {
            if (*p == '\\' && ++p >= end) return false;
            out += *p;  // an escaped character loses its meaning here: none of the texts looked for has one
        }
        return p++ < end;
    }
    bool value(Seen& me, int depth) {
        space();
        if (p >= end || depth > 16) return false;
        std::string s;
        if (*p == '"') return text(s);
        if (*p == '[') {
            for (++p; !eat(']');) {
                Seen child;
                if (!value(child, depth + 1)) return false;
                if (child.id == "volume") me.volume = child.label;
                if (child.id == kPage) found = true, volume = child.volume;
                if (!eat(',') && (p >= end || *p != ']')) return false;
            }
            return true;
        }
        if (*p == '{') {
            for (++p; !eat('}');) {
                std::string key;
                if (!text(key) || !eat(':')) return false;
                space();
                if (p < end && *p == '"') {
                    if (!text(s)) return false;
                    if (key == "id") me.id = s;
                    if (key == "label") me.label = s;
                } else if (!value(me, depth + 1)) {
                    return false;
                }
                if (!eat(',') && (p >= end || *p != '}')) return false;
            }
            return true;
        }
        const char* from = p;  // a number, true, false or null
        while (p < end && *p != ',' && *p != '}' && *p != ']' && *p != ' ' && *p != '\r' && *p != '\n') ++p;
        return p > from;
    }
};

static int volumeIn(const std::string& json, bool& page) {
    MenuReader r{json.data(), json.data() + json.size(), {}, false};
    MenuReader::Seen top;
    page = r.value(top, 0) && r.found;
    if (!page || r.volume.compare(0, 8, "Volume: ")) return -1;
    char* stop = nullptr;
    const long v = strtol(r.volume.c_str() + 8, &stop, 10);
    return stop != r.volume.c_str() + 8 && *stop == '%' && v >= 0 && v <= 100 ? static_cast<int>(v) : -1;
}

static bool g_page = false;  // the menu file has our page

static void readMenu() {
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (g_menuFile.empty() || !GetFileAttributesExW(g_menuFile.c_str(), GetFileExInfoStandard, &a)) {
        g_page = false;
        g_volume = -1;
        g_menuTime = {};
        return;
    }
    if (!CompareFileTime(&a.ftLastWriteTime, &g_menuTime)) return;
    std::string json;
    if (!readText(g_menuFile, json)) return;  // being replaced right now: next time
    g_menuTime = a.ftLastWriteTime;
    g_volume = volumeIn(json, g_page);
}

static bool writtenThisSession() {
    FILETIME start, x, y, z;
    return GetProcessTimes(GetCurrentProcess(), &start, &x, &y, &z) && CompareFileTime(&g_menuTime, &start) > 0;
}

static std::wstring scriptFile() {
    wchar_t buf[MAX_PATH * 2] = L"";
    GetModuleFileNameW(GetModuleHandleW(L"vise_core.dll"), buf, MAX_PATH * 2);  // null: the game's own program
    std::wstring root = buf;
    root.resize(root.find_last_of(L'\\') + 1);
    wchar_t dir[MAX_PATH] = L"";
    GetPrivateProfileStringW(L"vise", L"scripts_dir", L"scripts", dir, MAX_PATH, (root + L"vise.ini").c_str());
    const bool whole = dir[0] == L'\\' || (dir[0] && dir[1] == L':');
    return (whole ? std::wstring(dir) : root + dir) + L"\\" + kScript;
}

static void look() {
    const bool file = GetFileAttributesW(scriptFile().c_str()) != INVALID_FILE_ATTRIBUTES;
    if (!GetModuleHandleW(kRunner)) {
        g_on = false;
        g_state = file ? "its script is there, but VISE isn't running" : "not installed";
        return;
    }
    if (g_menuFile.empty()) {
        wchar_t local[MAX_PATH];
        const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
        if (n && n < MAX_PATH) {
            g_menuFile = std::wstring(local) + L"\\VISE\\custom_menu.json";
            g_cmdFile = std::wstring(local) + L"\\VISE\\custom_menu_cmd.json";
        }
    }
    readMenu();
    // The page alone counts too (it may be installed as a VISE package), unless it was left by an earlier session.
    g_on = file || (g_page && writtenThisSession());
    g_state = g_on ? "follows every round by itself" : "not installed";
}

static bool click(const char* row) {
    static const unsigned long long session = GetTickCount64();
    static unsigned seq = 0;
    char b[256];
    snprintf(b, sizeof(b), "{\"session\":\"firerate-%lu-%llu\",\"seq\":%u,\"menu_id\":\"%s\",\"item_id\":\"%s\",\"type\":\"action\",\"value\":false}",
             GetCurrentProcessId(), session, seq + 1, kPage, row);
    if (!swapText(g_cmdFile, b)) return false;
    ++seq;
    return true;
}

static void tick() {  // while the volume is on its way: a click, then wait until its row says so
    if (g_want < 0 || GetTickCount64() < g_next) return;
    g_next = GetTickCount64() + 50;
    if (g_on) readMenu();
    if (!g_on || g_volume < 0) {
        g_want = g_expect = -1;
        return;
    }
    if (g_expect >= 0 && g_volume != g_expect) {
        if (++g_waits < 60) return;
        logf("Realistic Guns: no answer to a volume change, it stays at %d%%", g_volume);
        g_want = g_expect = -1;
        return;
    }
    g_expect = -1;
    const int away = g_want - g_volume;
    int next = g_volume + (away > 0 ? kStep : -kStep);
    next = next < 0 ? 0 : next > 100 ? 100 : next;
    if (abs(g_want - next) >= abs(away)) {  // no step comes closer
        logf("Realistic Guns: volume %d%%", g_volume);
        g_want = -1;
        return;
    }
    if (click(away > 0 ? "louder" : "softer")) {
        g_expect = next;
        g_waits = 0;
    }
}

static void KEROSENE_CALL onSlider(void*, int32_t v) { g_rowShows = g_want = v < 0 ? 0 : v > 100 ? 100 : v; }
}  // namespace rguns
