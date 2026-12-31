// Which gun sound mod is on. Looked at once, when Kerosene starts this addon: every plugin and VISE are loaded by
// then. The plugin reload key (Reload Plugins in Kerosene) loads this plugin again too, so that looks again.
// The menu gets only the rows of the mod that was found. With both on, every shot is heard twice: that is only said,
// nothing is switched off, because which one stays is up to the player.
namespace soundmod {
static bool g_looked = false;
static bool g_attach = false;       // the script still has to connect to the mod
static bool g_bgs = false;
static KeroItem g_rgunsVolume = 0;

static bool both() { return g_bgs && rguns::g_on; }

static const char* name() {
    if (both()) return "two are on, keep one";
    return g_bgs ? "BGS - Better Gun Sounds" : rguns::g_on ? "Realistic Guns" : "none found";
}

static void look() {
    g_looked = g_attach = true;
    g_bgs = GetModuleHandleW(bgs::kModule) != nullptr;
    rguns::look();
    logf("gun sound mod: %s", name());
}

// On the game's script thread, every frame; does something only right after a look. Without Kerosene (or with this
// addon switched off in it) nobody looked yet: then it is done here, at the latest five seconds into the game.
static void tick(bool late) {
    if (!g_looked && (late || !GetModuleHandleW(L"Kerosene.asi"))) look();
    if (!g_attach) return;
    g_attach = false;
    if (g_bgs) bgs::keep(cfg.bgsEveryRound);
    else if (rguns::g_on) gameshots::start();
}

// The rest runs on Kerosene's side: only there may the menu be changed.
static void showVolume() {  // Realistic Guns' own volume, in the slider; without one there is nothing to slide
    if (!g_api || !g_rgunsVolume) return;
    if (KEROSENE_API_HAS(g_api, item_set_visible)) g_api->item_set_visible(g_api->context, g_rgunsVolume, rguns::g_volume >= 0);
    if (rguns::g_volume < 0) return;
    rguns::g_rowShows = rguns::g_volume;
    g_api->item_set_int(g_api->context, g_rgunsVolume, rguns::g_volume);
}

static void KEROSENE_CALL onUiTick(void*, double seconds) {  // only there with Realistic Guns
    if (rguns::g_want < 0 && rguns::g_volume >= 0 && rguns::g_rowShows != rguns::g_volume) showVolume();  // the steps of 10 don't reach every number
    static double played = 0;
    if (!both() || played > 10 || !g_api) return;
    if ((played += seconds) > 10)  // not on the loading screen
        g_api->notify(g_api->context, "Fire Rate: BGS and Realistic Guns are both on, so every shot is heard twice. Keep one of them.");
}
}  // namespace soundmod
