#pragma once
// A stack's travel: where its knob is to go by itself, how long it takes, and what a hand on it means. Worked out afresh from
// how far the song (or the time played) has come, never added up from the last place, so eight hours of it end where they
// should. Nothing here knows the engine: Session.cpp (travelTick) turns the knob to where this says, as a hand would.
#include <juce_core/juce_core.h>
#include <cmath>

namespace sf0
{
struct Travel
{
    enum Mode { once = 0, pendulum, loop, drift, kModes };
    enum Curve { linear = 0, smooth, slowStart, slowEnd, kCurves };
    // take: the hand has the stack, and the travel is over until RUN or START. offset: the travel goes on, moved by as much as
    // the hand turned. back: the same, and it comes back to where it would have been over `back`.
    enum Hand { take = 0, offset, back, kHands };
    static constexpr double kMostBars = 16384.0, kMostSeconds = 28800.0, kLeastBars = 0.25, kLeastSeconds = 1.0;

    bool set = false;               // there is one
    bool on = true;                 // it sets off with RUN
    int mode = once, curve = linear, hand = take;
    double from = -1.0, to = 1.0;   // places along the knob; from below 0: wherever it stands
    bool bars = true;               // its lengths are bars, or seconds played
    double length = 64.0, backOver = 8.0;
    juce::uint32 seed = 1;          // (drift: which of the ways it can wander)
    // What letting go of the latch does (a press and a turn, taken again): the travel's own clock went on meanwhile and the stack
    // comes back to it over backOver; or its clock stood still, and it goes on from the hand's place.
    bool fromHere = false;
    double usualBack() const        { return bars ? 8.0 : 30.0; }

    double most() const             { return bars ? kMostBars : kMostSeconds; }
    double least() const            { return bars ? kLeastBars : kLeastSeconds; }
    void tidy()
    {
        mode = juce::jlimit (0, (int) kModes - 1, mode); curve = juce::jlimit (0, (int) kCurves - 1, curve); hand = juce::jlimit (0, (int) kHands - 1, hand);
        auto fine = [] (double v, double or_) { return std::isfinite (v) ? v : or_; };
        to = juce::jlimit (0.0, 1.0, fine (to, 1.0)); from = fine (from, -1.0) < 0.0 ? -1.0 : std::min (1.0, from);
        length = juce::jlimit (least(), most(), fine (length, 64.0)); backOver = juce::jlimit (least(), most(), fine (backOver, 8.0));
    }

    static double shaped (int curve, double u)
    {
        u = juce::jlimit (0.0, 1.0, u);
        switch (curve)
        {
            case smooth:    return u * u * (3.0 - 2.0 * u);
            case slowStart: return u * u;
            case slowEnd:   return u * (2.0 - u);
            default:        return u;
        }
    }
    static double chance (juce::uint32 seed, juce::int64 n)         // 0 to 1, the same for the same two figures anywhere
    {
        auto z = (juce::uint64) n * 0x9E3779B97F4A7C15ull + ((juce::uint64) seed << 32 | seed);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull; z ^= z >> 31;
        return (double) (z >> 11) * (1.0 / 9007199254740992.0);
    }
    // Where it is, x lengths after it set off from `stood`.
    double place (double stood, double x) const
    {
        x = std::max (0.0, x);
        const double a = from < 0.0 ? stood : from;
        if (mode == once) return stood + (to - stood) * shaped (curve, x);
        const double leg = std::floor (x), u = x - leg;
        const bool first = leg < 0.5;
        if (mode == loop) { const double b = first ? stood : a; return b + (to - b) * shaped (curve, u); }
        if (mode == pendulum)
        {
            if (first) return stood + (to - stood) * shaped (curve, u);
            const bool home = std::fmod (leg, 2.0) > 0.5;
            return home ? to + (a - to) * shaped (curve, u) : a + (to - a) * shaped (curve, u);
        }
        const double lo = std::min (a, to), hi = std::max (a, to);
        auto post = [&] (juce::int64 n) { return n <= 0 ? stood : lo + (hi - lo) * chance (seed, n); };
        const auto n = (juce::int64) leg; const double p = post (n);
        return p + (post (n + 1) - p) * shaped (curve, u);
    }

    // Where the leg it is on ends (n: how many have been): before a loop has jumped back.
    double legEnd (double stood, double n) const { return mode == once || mode == loop ? to : place (stood, n + 1.0); }

    static const char* const* modes()   { static const char* const n[] = { "once", "pendulum", "loop", "drift" }; return n; }
    static const char* const* curves()  { static const char* const n[] = { "linear", "smooth", "slow_start", "slow_end" }; return n; }
    static const char* const* hands()   { static const char* const n[] = { "take", "offset", "return" }; return n; }
    juce::var toVar() const
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("on", on); o->setProperty ("mode", modes()[mode]); o->setProperty ("curve", curves()[curve]); o->setProperty ("hand", hands()[hand]);
        if (from >= 0.0) o->setProperty ("from", from);
        o->setProperty ("to", to); o->setProperty (bars ? "bars" : "seconds", length);
        if (hand == back || backOver != usualBack()) o->setProperty ("return_over", backOver);
        if (fromHere) o->setProperty ("resume_policy", "from_here");
        if (mode == drift) o->setProperty ("seed", (juce::int64) seed);
        return juce::var (o);
    }
    static Travel fromVar (const juce::var& v)
    {
        Travel t;
        if (! v.isObject()) return t;
        auto which = [&] (const char* key, const char* const* names, int n, int or_) { const auto s = v.getProperty (key, "").toString(); for (int i = 0; i < n; ++i) if (s == names[i]) return i; return or_; };
        t.set = true; t.on = (bool) v.getProperty ("on", true);
        t.mode = which ("mode", modes(), kModes, once); t.curve = which ("curve", curves(), kCurves, linear); t.hand = which ("hand", hands(), kHands, take);
        t.from = (double) v.getProperty ("from", -1.0); t.to = (double) v.getProperty ("to", 1.0);
        t.bars = ! v.hasProperty ("seconds"); t.length = (double) v.getProperty (t.bars ? "bars" : "seconds", 64.0);
        t.backOver = (double) v.getProperty ("return_over", t.usualBack()); t.fromHere = v.getProperty ("resume_policy", "").toString() == "from_here"; t.seed = (juce::uint32) (juce::int64) v.getProperty ("seed", 1);
        t.tidy();
        return t;
    }
};

// A travel under way
struct TravelRun
{
    enum State { idle = 0, going, taken, done };
    int state = idle;
    double stood = 0.0;                     // where the knob was as it set off
    double held = 0.0, ref = 0.0, last = 0.0;       // its clock: what was counted before the song last moved, and since when it counts now
    int starts = 0;                         // (how many times the clock had set off, as this last saw it)
    double offset = 0.0, handAt = 0.0;      // what a hand has added, and when it last did
    double leg = 0.0;                       // (which leg it was on: the end of one is always come to)
    // Whose it is. The latch: manual until it is let go, through STOP and RUN, whatever the clock does; then returning, and its
    // own again. (An ordinary hand under TAKES IT is `taken` instead: over until the next RUN. byHand: its clock went on.)
    enum Own { itself = 0, manual, returning };
    int own = itself; bool byHand = false;
    double caught = 0.0, frozen = 0.0; bool onPath = false;         // where it was latched, how far its clock had come, and whether that was its own place
    double homeFrom = 0.0, homeAt = 0.0, homeOver = 0.0;            // coming back: from where, since when, over how long
    bool bent = false; double bentAt = 0.0, bentFrom = 0.0;         // resumed from a hand's place: until this leg's end it goes from there
    // where its own clock has it, e since it set off
    double path (const Travel& t, double e) const
    {
        const double x = e / t.length;
        if (bent)
        {
            const double n = std::floor (bentAt / t.length), end = n + 1.0;
            if (x < end) { const double a = bentAt / t.length; return bentFrom + (t.legEnd (stood, n) - bentFrom) * Travel::shaped (t.curve, (x - a) / std::max (1.0e-12, end - a)); }
        }
        return t.place (stood, x);
    }
    double elapsed() const                  { return std::max (0.0, held + last - ref); }
};
}
