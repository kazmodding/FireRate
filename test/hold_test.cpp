// Fires whole magazines through hold.inc alone: every rate, frame rate and kind of game. No files, no hooks.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <utility>
#include <vector>
#include "../src/hold.inc"
static double g_bend = 0;
static uint32_t g_x = 1;
static double rnd() { g_x ^= g_x << 13; g_x ^= g_x >> 17; g_x ^= g_x << 5; return g_x / 4294967296.0; }
struct Result { double rpm, shortest, longest; int strayed; int least, most; };
// shape 0: even frames, 1: +-12 %, 2: every now and then one frame twice as long, 3: the frame rate wanders between 0.7 and 1.4 times
static Result fire(double rpm, double fps, bool late, int shape, double least, int rounds, hold::Gun& g) {
    const double period = 60000 / rpm, f0 = 1000 / fps; hold::stop(g); for (int i = 0; i < 30; ++i) hold::frame(g, f0);
    double t = 0, set = hold::quiet(g, period, least, g_bend), taken = set, last = -1; std::vector<double> at; int shotAt = 0, fewest = 999, most = 0;
    int strayed = 0;
    for (int i = 0; (int)at.size() < rounds; ++i) {
        double f = f0 * (shape == 0 ? 1 : shape == 1 ? 0.88 + 0.24 * rnd() : shape == 2 ? (rnd() < 0.04 ? 2 : 1) : 1.05 + 0.35 * std::sin(i / 40.0));
        f = std::floor(f + rnd()); t += f; hold::frame(g, f);  // the game's timer counts whole ms
        if (last < 0 || t - last >= (late ? taken : set)) { if (!at.empty()) { const int k = i - shotAt; if (k < fewest) fewest = k; if (k > most) most = k; } shotAt = i; at.push_back(t); last = t; taken = set; set = hold::round(g, t, period, least, set, g_bend); if (g.strayed > strayed) strayed = g.strayed; }
    }
    Result r{60000 * (at.size() - 1) / (at.back() - at[0]), 1e9, 0, strayed, fewest, most};
    for (size_t i = 1; i < at.size(); ++i) { const double d = at[i] - at[i - 1]; if (d < r.shortest) r.shortest = d; if (d > r.longest) r.longest = d; }
    return r;
}
int main() {
    int bad = 0, n = 0; double worst = 0;
    for (int late = 0; late < 2; ++late) for (int shape = 0; shape < 4; ++shape) {
        double w = 0; char at[80] = "";
        for (double fps : {14., 15.4, 17., 19., 22., 24.7, 26., 30., 41., 60., 75., 120., 240.}) for (double rpm = 300; rpm <= 1500; rpm += 25) {
            if (rpm > fps * 60 * (shape == 0 ? 0.97 : shape == 3 ? 0.68 : 0.85)) continue;  // near one round a frame there is no room
            hold::Gun g; const Result r = fire(rpm, fps, late, shape, 0, 100, g); const double e = 100 * std::fabs(r.rpm / rpm - 1); ++n;
            if (e > w) { w = e; snprintf(at, sizeof at, "%.0f rpm at %.1f fps: %.0f", rpm, fps, r.rpm); }
            if (r.strayed >= 10) { ++bad; printf("BAD  strayed: %.0f rpm at %.1f fps\n", rpm, fps); }
        }
        const bool ok = w < (shape == 2 ? 10 : 3);  /* stalls are not made up */ bad += !ok; if (w > worst) worst = w;
        printf("%s %s, frames %d: furthest off %.2f %% (%s)\n", ok ? "ok  " : "BAD ", late ? "read at the shot" : "read all the time", shape, w, at);
    }
    for (int late = 0; late < 2; ++late) {  // short bursts, by a gun that was drawn a moment ago
        double off = 0, rush = 0; for (double fps : {15.4, 17., 19., 22., 26., 30., 60.}) for (double rpm = 450; rpm <= 1000; rpm += 25) for (int k = 4; k <= 8; ++k) {
            if (rpm > fps * 60 * 0.85) continue; hold::Gun g; g.votes = late ? 3 : -3; const Result r = fire(rpm, fps, late, 1, 0, k, g); const double e = (60000 / r.rpm - 60000 / rpm) * (k - 1) / (1000 / fps);
            if (std::fabs(e) > off) off = std::fabs(e); if (-e > rush) rush = -e; }
        const bool ok = off < 1.3; bad += !ok; printf("%s bursts of 4 to 8 (%s): at most %.2f frames off, %.2f early\n", ok ? "ok  " : "BAD ", late ? "read at the shot" : "read all the time", off, rush);
    }
    puts("   the M350 as in play: 700 rpm");
    for (double fps : {15.4, 17., 22., 26.}) { hold::Gun g; Result r = fire(700, fps, false, 1, 0, 100, g); printf("   %.1f fps: %.0f rpm, gaps %.0f to %.0f ms\n", fps, r.rpm, r.shortest, r.longest); }
    { hold::Gun g; Result r = fire(700, 10, false, 1, 0, 50, g); const bool ok = r.rpm > 570 && r.rpm < 630; bad += !ok; printf("%s 10 fps can't do 700: every frame, %.0f\n", ok ? "ok  " : "BAD ", r.rpm); }
    { hold::Gun g; fire(700, 30, false, 1, 0, 100, g); const bool a = !g.late(); hold::Gun h; fire(700, 30, true, 1, 0, 100, h); const bool ok = a && h.late(); bad += !ok; printf("%s tells the two kinds of game apart\n", ok ? "ok  " : "BAD "); }
    { int close = 0; for (double fps = 14; fps < 100; fps += 1) for (double rpm : {700., 900., 1100., 1300.}) { hold::Gun g; close += fire(rpm, fps, false, 1, 45, 60, g).shortest < 45; } bad += close > 0; printf("%s with Realistic Guns no gap under 45 ms (%d)\n", close ? "BAD " : "ok  ", close); }
    for (double rpm : {1.0, 60.0}) { hold::Gun g; hold::round(g, 0, 60000 / rpm, 0, 0, 0.15); const double s = hold::round(g, 1, 60000 / rpm, 0, 0, 0.15); const bool ok = s > 0 && s < 200000 && s == s; bad += !ok; printf("%s odd numbers are safe (%.0f)\n", ok ? "ok  " : "BAD ", s); }
    { hold::Clock c; for (int i = 0; i < 40; ++i) c.step(60, 60); const bool a = c.slow(); for (int i = 0; i < 20; ++i) c.step(9, 60); const bool b = c.slow(); for (int i = 0; i < 40; ++i) c.step(60, 60); const bool ok = !a && b && !c.slow(); bad += !ok; printf("%s slow motion is noticed, and its end\n", ok ? "ok  " : "BAD "); }
    for (int late = 0; late < 2; ++late) for (double b : {0.15, 0.2, 0.35}) {  // even rhythm
        g_bend = b; int even = 0, all = 0, uneven = 0; double off = 0;
        for (double fps : {15.4, 17., 18., 19., 22., 24.7, 26., 30., 41., 60., 120.}) for (double rpm = 450; rpm <= 1000; rpm += 25) {
            if (rpm > fps * 60 * 0.85) continue; hold::Gun g; g.votes = late ? 3 : -3; const Result r = fire(rpm, fps, late, 1, 0, 60, g); ++all;
            const double e = std::fabs(r.rpm / rpm - 1); if (e > off) off = e; if (g.even) { ++even; uneven += r.least != r.most && fps < 27; } }
        const bool ok = off < b + 0.06 && (b < 0.3 || even == all) && uneven <= all / 20; bad += !ok;
        printf("%s even rhythm %.0f %% (%s): %d of %d steady, %d of those not quite; furthest off %.0f %%\n", ok ? "ok  " : "BAD ", b * 100, late ? "read at the shot" : "read all the time", even, all, uneven, off * 100);
    }
    for (double b : {0.0, 0.2, 0.35}) for (auto [rpm, fps] : {std::pair{600., 17.5}, {750., 19.}, {800., 18.5}, {550., 19.}}) { g_bend = b; hold::Gun g; const Result r = fire(rpm, fps, true, 1, 0, 100, g); printf("   even %2.0f %%: %.0f rpm at %.1f fps gives %.0f, gaps of %d to %d frames\n", b * 100, rpm, fps, r.rpm, r.least, r.most); }
    g_bend = 0;
    printf("%d magazines, %s\n", n, bad ? "FAIL" : "PASS"); return bad;
}
