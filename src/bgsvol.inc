// The volume of BGS - Better Gun Sounds, as a slider. BGS reads its own settings file again whenever it changes, so
// the slider only replaces the number on the "volume" line there; the rest of the file stays as it is.
// The file is swapped in one step: BGS must never read half a file and take a louder default from it.
namespace bgsvol {
static std::wstring g_path;       // beside FireRate.asi, where BGS keeps it
static int g_want = -1;           // percent to write, -1: nothing to write
static ULONGLONG g_next = 0;
static KeroItem g_item = 0;

static bool load(std::string& text) {
    HANDLE f = CreateFileW(g_path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    DWORD got = 0;
    bool ok = GetFileSizeEx(f, &size) && size.QuadPart > 0 && size.QuadPart < 1 << 20;
    if (ok) {
        text.resize(static_cast<size_t>(size.QuadPart));
        ok = ReadFile(f, &text[0], static_cast<DWORD>(text.size()), &got, nullptr) && got == text.size();
    }
    CloseHandle(f);
    return ok;
}

// Where the number of the "volume = 0.35 ; everything, 0 to 3" line starts and ends.
static bool find(const std::string& t, size_t& from, size_t& to) {
    for (size_t line = 0; line < t.size();) {
        size_t end = t.find('\n', line);
        if (end == std::string::npos) end = t.size();
        size_t p = t.find_first_not_of(" \t", line);
        if (p != std::string::npos && p < end && !t.compare(p, 6, "volume")) {
            p = t.find_first_not_of(" \t", p + 6);
            if (p != std::string::npos && p < end && t[p] == '=') {
                from = t.find_first_not_of(" \t", p + 1);
                to = from == std::string::npos ? from : t.find_first_not_of("0123456789.", from);
                if (to == std::string::npos) to = t.size();
                return from != std::string::npos && from < end && to > from;
            }
        }
        line = end + 1;
    }
    return false;
}

static int percent() {  // -1: BGS isn't here, or its file has no volume
    std::string t;
    size_t a, b;
    if (g_path.empty() || !load(t) || !find(t, a, b)) return -1;
    const double v = strtod(t.substr(a, b - a).c_str(), nullptr) * 100.0;
    return v > 100.0 ? 100 : static_cast<int>(v + 0.5);
}

static bool write(int pct) {
    std::string t;
    size_t a, b;
    if (!load(t) || !find(t, a, b)) return false;
    char v[16];
    snprintf(v, sizeof(v), "%d.%02d", pct / 100, pct % 100);
    t.replace(a, b - a, v);
    const std::wstring tmp = g_path + L".new";
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD n = 0;
    const bool whole = WriteFile(f, t.data(), static_cast<DWORD>(t.size()), &n, nullptr) && n == t.size();
    CloseHandle(f);
    if (whole && MoveFileExW(tmp.c_str(), g_path.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
    DeleteFileW(tmp.c_str());
    return false;
}

static void tick(bool now) {  // while the slider moves, at most four writes a second
    if (g_want < 0 || (!now && GetTickCount64() < g_next)) return;
    g_next = GetTickCount64() + 250;
    if (write(g_want)) {
        logf("BGS: volume %d%%", g_want);
        g_want = -1;
    }
}

static void KEROSENE_CALL onSlider(void*, int32_t v) { g_want = v < 0 ? 0 : v > 100 ? 100 : v; }
}  // namespace bgsvol
