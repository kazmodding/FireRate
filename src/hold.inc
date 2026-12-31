// ---------------------------------------------------------------------------
// Holding a rate at any frame rate
// ---------------------------------------------------------------------------
// The game fires on whole frames: on the first frame that comes at least the interval after the last round. One fixed
// interval therefore gives one of a few rates (fps x 60 / 1, 2, 3...), and at 17 fps there is nothing between 1020 and
// 510 rpm. So the interval is set again after every round. A schedule says when the next round is due, and the interval is
// chosen so that the frame nearest to that moment fires it. A round that comes late or early is made up by the next ones,
// so the average is the rate that was asked for. More than one round a frame isn't possible.
// Time lost to a stall isn't made up: that would be a rush of rounds after it.
// Mixing short and long gaps gets the average right but sounds uneven: at 17 fps two rounds come 59 ms apart, the next two
// 118 ms. So when one steady gap comes close enough to the rate (`bend`), the gun keeps that one instead.
// Nothing here touches the game: it is told about rounds and frames (in ms of game time) and answers with an interval.
namespace hold {
struct Gun {
    double period = 0;      // ms between rounds, as asked for
    double frame = 0;       // ms a frame takes, smoothed
    double pace = 0;        // the same, smoothed far more: it decides on the even rhythm
    double last = 0, due = 0;
    double set = 0, before = 0;  // the interval after the last round, and after the one before it
    int rounds = 0;
    int votes = 3;          // > 0 (seen in the game with 1.0.2.1): the game takes the interval as it is when a round is fired, so a new one counts a round later
    int even = 0;           // frames in every gap while they are all the same, 0 while they are mixed
    int strayed = 0;        // gaps in a row that fit neither
    bool late() const { return votes > 0; }
};

static void frame(Gun& g, double ms) {
    if (ms <= 0 || ms > 250) return;
    g.frame = g.frame > 0 ? g.frame * 0.85 + ms * 0.15 : ms;
    g.pace = g.pace > 0 ? g.pace * 0.96 + ms * 0.04 : ms;
}

// The gap the game makes of an interval, in ms.
static double gapOf(const Gun& g, double interval) {
    const double n = std::ceil(interval / g.frame - 1e-6);
    return (n < 1 ? 1 : n) * g.frame;
}

// The interval that gives the whole number of frames nearest to a gap. It lies half a frame before the one that should fire,
// so that a frame that is a little short or long doesn't change the count.
static double aimed(double f, double gap, double least) {
    double n = std::floor(gap / f + 0.5);
    if (n < 1) n = 1;
    const double ms = (n - 0.5) * f;
    return ms > least ? ms : least;
}

// The number of frames that is the same for every gap and gives a rate within `bend` (0.15 = 15 %) of the one asked for, or 0.
// 1/3 is always enough, except for rates above one round a frame. Once chosen it stays until another number is clearly nearer:
// no switching to and fro.
static int evenFrames(const Gun& g, double period, double least, double bend) {
    const double f = g.pace > 0 ? g.pace : 16.7, n = period / f;
    if (bend <= 0 || n > 1000) return 0;
    int k = n < 1 ? 1 : static_cast<int>(n);
    if (std::fabs(n / (k + 1) - 1) < std::fabs(n / k - 1)) ++k;
    if (g.even > 0 && std::fabs(n / g.even - 1) < std::fabs(n / k - 1) + 0.1) k = g.even;
    if (k * f < least + 3) return 0;
    return std::fabs(n / k - 1) <= bend + (g.even == k ? 0.04 : 0) ? k : 0;
}

// The interval while the gun is quiet: it makes the first gap.
static double quiet(const Gun& g, double period, double least, double bend) {
    const double f = g.frame > 0 ? g.frame : 16.7;
    const int k = evenFrames(g, period, least, bend);
    return aimed(f, k ? k * f : period, least);
}

static void stop(Gun& g) { g.rounds = 0; g.strayed = 0; }

// A round was fired at `now`. least: no gap shorter than this.
// first: the interval there was before the first round of a burst. Returns the interval to set, in ms.
static double round(Gun& g, double now, double period, double least, double first, double bend) {
    const double f = g.frame > 0 ? g.frame : 16.7;
    g.frame = f;
    if (g.rounds == 0 || period != g.period) {
        g.period = period;
        g.due = now + period;
        g.set = g.before = first > 0 ? first : period;
        g.rounds = 0;
    } else {
        const double gap = now - g.last;
        const double early = std::fabs(gap - gapOf(g, g.set)), late = std::fabs(gap - gapOf(g, g.before));
        if (gapOf(g, g.set) != gapOf(g, g.before) && g.rounds > 1) {
            if (late + f * 0.5 < early) g.votes = g.votes < 6 ? g.votes + 1 : 6;
            else if (early + f * 0.5 < late) g.votes = g.votes > -6 ? g.votes - 1 : -6;
        }
        g.strayed = early > f * 0.75 && late > f * 0.75 ? g.strayed + 1 : 0;
        g.due += period;
        const double soonest = now + period - f * 0.75;  // rounding to frames never puts it further off than this
        if (g.due < soonest) g.due = soonest;
        if (g.due > now + 2 * period) g.due = now + 2 * period;
    }
    ++g.rounds;
    g.last = now;
    g.even = evenFrames(g, period, least, bend);
    if (g.even) g.due = now + period;  // nothing to make up when the gaps get mixed again
    double want = g.even ? g.even * f : g.due - now;
    if (!g.even && g.late()) want += period - gapOf(g, g.set);  // the coming gap is settled already: this is for the one after it
    g.before = g.set;
    g.set = aimed(f, want, least);
    return g.set;
}

// Slow motion: the game's clock against a real one, over about half a second.
struct Clock {
    double game = 0, real = 0;
    void step(double gameMs, double realMs) {
        if (gameMs < 0 || realMs <= 0 || realMs > 1000) return;
        const double k = realMs < 400 ? 1 - realMs / 400 : 0;
        game = game * k + gameMs;
        real = real * k + realMs;
    }
    bool slow() const { return real > 50 && game < real * 0.6; }
};
}  // namespace hold
