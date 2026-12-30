// The stacks' fine travel, their travels by themselves and the stacks together, against the real engine and session.
//   Mini-J --stackcheck             every check (no screen, no sound device)
//   Mini-J --stackbench [minutes]   four stacks travelling at once on this machine: what the sound and the travels cost
//   Mini-J --stackmake file.sf000   a module with four stacks that travel by themselves, for a unit to be tried with
#include "MiniPanel.h"
#include "../suite/core/Convolver.h"
#include "Engine.h"
#include "core/Convolver.h"
#include "modules/RoomLoop.h"
#include <cstdio>
#include <ctime>

namespace sf0
{
namespace
{
constexpr int kFirst = Session::kMacroKnobs;

struct Rig
{
    explicit Rig (double rate = 48000.0, int block = 128) : sr (rate), n (block) { e.prepare (rate, block); s = std::make_unique<Session> (e, false); s->userSet (cx::kGlide, 0.0f); b.setSize (2, block); }
    Engine e; std::unique_ptr<Session> s; double sr; int n; juce::AudioBuffer<float> b; double owed = 0.0;
    double worstTick = 0.0, tickSum = 0.0; int ticks = 0;
    void tick()
    {
        const double t = juce::Time::getMillisecondCounterHiRes();
        s->travelTick();
        const double d = juce::Time::getMillisecondCounterHiRes() - t; worstTick = std::max (worstTick, d); tickSum += d; ++ticks;
    }
    void block()                    { b.clear(); e.render (b); owed += n / sr; if (owed >= every) { owed = std::fmod (owed, every); tick(); } }
    void toBar (double bar)         { while (e.songPos() * 0.25 < bar) block(); tick(); }
    void seconds (double x)         { for (double t = 0.0; t < x; t += n / sr) block(); tick(); }
    double every = 0.01;
};

// four stacks of three snapshots each, all of them different: a stack a lane (own), or every stack every lane
std::vector<juce::int64> furnish (Rig& r, bool own, juce::uint32 more, int seed = 5)
{
    auto& s = *r.s; juce::Random rnd (seed);
    s.moduleNew ("TRAVELS");
    const auto home = s.take();
    std::vector<juce::int64> made;
    for (int c = 0; c < 4; ++c)
        for (int j = 0; j < 3; ++j)
        {
            for (int q = 0; q < 4; ++q)
            {
                const int l = mini::laneAt (q);
                for (int k = 0; k < cx::kIns; ++k) if (const int i = cx::lane (l, k); r.e.control (i).morph && r.e.control (i).used) s.userSet (i, 0.1f + 0.8f * rnd.nextFloat());
                auto p = s.pattern (l);
                for (int i = 0; i < p.length; ++i) { auto& st = p.steps[(size_t) i]; st.on = rnd.nextInt (3) != 0; st.vel = 0.2f + 0.8f * rnd.nextFloat(); st.gate = 0.2f + 0.8f * rnd.nextFloat(); st.note = rnd.nextInt (12); }
                s.setPattern (l, p);
                Engine::EqBand eb; eb.type = 1; eb.hz = 200.0f + 4000.0f * rnd.nextFloat(); eb.db = -9.0f + 18.0f * rnd.nextFloat(); eb.q = 0.5f + 2.0f * rnd.nextFloat();
                r.e.setEqBand (l, 5, eb);
            }
            made.push_back (s.take());
        }
    s.recall (home); r.tick();
    for (int c = 0; c < 4; ++c)
        for (int j = 0; j < 3; ++j)
        {
            const auto lanes = own ? 1u << mini::laneAt (c) : (1u << mini::laneAt (0) | 1u << mini::laneAt (1) | 1u << mini::laneAt (2) | 1u << mini::laneAt (3));
            s.stackAdd (kFirst + c, made[(size_t) (c * 3 + j)], lanes | more);
            s.stackLanes (kFirst + c, j, lanes | more);
        }
    return made;
}

// all of the sound a stack can move, in one list
std::vector<double> state (Rig& r, bool steps = true)
{
    std::vector<double> v;
    for (int i = 0; i < kMorphEnd; ++i) if (r.e.control (i).morph) v.push_back (r.e.target (i));
    for (int c = 0; c < 4; ++c)
    {
        const int l = mini::laneAt (c);
        const auto q = r.e.eqBand (l, 5); v.push_back (std::log2 (std::max (1.0f, q.hz)) / 14.0); v.push_back (q.db / 40.0); v.push_back (q.q / 10.0);
        if (! steps) continue;
        const auto p = r.s->pattern (l);
        for (int i = 0; i < p.length; ++i) { const auto& st = p.steps[(size_t) i]; v.push_back (st.on ? st.vel : 0.0); v.push_back (st.on ? st.note / 12.0 : 0.0); }
    }
    return v;
}
double apart (const std::vector<double>& a, const std::vector<double>& b)
{
    if (a.size() != b.size()) return 9.0;
    double m = 0.0; for (size_t i = 0; i < a.size(); ++i) m = std::max (m, std::abs (a[i] - b[i])); return m;
}
Travel way (int mode, double to, double length, bool bars = true, double from = -1.0, int curve = Travel::linear, int hand = Travel::take)
{
    Travel t; t.set = true; t.on = true; t.mode = mode; t.to = to; t.length = length; t.bars = bars; t.from = from; t.curve = curve; t.hand = hand; return t;
}
void byHand (Rig& r, int k, double from, double to, int clicks)      // a hand's turn, in so many even clicks
{
    for (int i = 1; i <= clicks; ++i) r.s->turnSnapKnob (k, (float) (from + (to - from) * i / clicks));
}
static double threadMs()
{
   #if JUCE_LINUX || JUCE_MAC
    timespec t; clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t); return t.tv_sec * 1000.0 + t.tv_nsec * 1.0e-6;
   #else
    return juce::Time::getMillisecondCounterHiRes();
   #endif
}
#include "TakeoverCheck.inc"
#include "OffsetCheck.inc"
#include "ElevenCheck.inc"
#include "DryCheck.inc"
#include "RoomCheck.inc"
}

int roomsCheck (const juce::StringArray& args) { return roomCommand (args); }
int elevensCheck() { return elevenCheck(); }
int dryShapeCheck() { return dryCheck(); }
int offsetsCheck (const juce::File& f) { return f == juce::File() ? offsetCheck() : offsetPlay (f); }
int stackCheck()
{
    int bad = 0;
    auto check = [&bad] (bool ok, const juce::String& what) { std::printf ("  %s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); std::fflush (stdout); if (! ok) ++bad; };
    auto num = [] (double v) { return juce::String (v, 7); };

    // ---- the encoder
    {
        bool falls = true; double was = 1.0e9;
        for (double r = 1.0; r < 80.0; r *= 1.02) { const double c = MiniPanel::clicksFor (r); falls = falls && c <= was + 1.0e-9 && (was > 1.0e8 || was / c < 1.12); was = c; }
        check (MiniPanel::clicksFor (2.0) == 1024.0 && std::abs (MiniPanel::clicksFor (12.0) - 256.0) < 1.0e-6 && std::abs (MiniPanel::clicksFor (60.0) - 48.0) < 1.0e-6 && falls, "An encoder's whole travel is 1024 clicks slowly, 256 at an ordinary pace and 48 fast, with no jump between");
        Rig a, b; furnish (a, true, Session::kNotesKey); furnish (b, true, Session::kNotesKey);
        const auto still = state (a);
        MiniPanel p (*a.s); juce::uint32 now = 1000;
        for (int i = 0; i < 1024; ++i) { p.turnClicks (0, 1, now); now += 400; if (i == 169) {
            // half way to the first snapshot: a step it has and the set has not is half way in
            byHand (b, kFirst, 0.0, 170.0 / 1024.0, 8);
            check (apart (state (a), state (b)) < 2.0e-5, "170 slow clicks and 8 big ones to the same place are the same sound, steps coming in and all (" + num (apart (state (a), state (b))) + ")"); } }
        check (apart (state (a), still) > 0.2, "(and it is another sound than the one it left)");
        check (a.s->stackAt (kFirst) == 1.0, "1024 slow clicks are the whole of it, to the last figure");
        byHand (b, kFirst, 170.0 / 1024.0, 1.0, 40);
        check (apart (state (a), state (b)) < 2.0e-5, "And there it is the last snapshot, as it is by forty (" + num (apart (state (a), state (b))) + ")");
        for (int i = 0; i < 1024; ++i) { p.turnClicks (0, -1, now); now += 400; }
        check (a.s->stackAt (kFirst) == 0.0 && apart (state (a), still) < 2.0e-5, "1024 back, and OFF is the sound it left (" + num (apart (state (a), still)) + ")");
    }
    // ---- by itself and by hand
    for (const bool blend : { false, true })
    {
        Rig a, b; const juce::uint32 more = Session::kNotesKey | (blend ? Session::kBlendKey : 0u);
        furnish (a, false, more); furnish (b, false, more);
        a.e.setRunning (true); b.e.setRunning (true);
        a.s->travelSet (kFirst, way (Travel::once, 0.9, 4.0));
        a.toBar (0.02); check (a.s->travels (kFirst), "A travel sets off with RUN");
        a.toBar (2.02); const double at = a.s->stackAt (kFirst);
        b.toBar (0.02); byHand (b, kFirst, 0.0, 0.2, 5); b.toBar (0.99); byHand (b, kFirst, 0.2, 0.4, 5); b.toBar (2.02); byHand (b, kFirst, 0.4, at, 3);
        a.toBar (2.02);
        const double d = apart (state (a), state (b));
        check (std::abs (at - 0.9 * a.e.songPos() * 0.25 / 4.0) < 1.0e-6, "Half way through its bars it is half way there");
        check (d < 2.0e-4, juce::String (blend ? "With M lit, " : "") + "travelled by itself or brought by hand to the same place, past a snapshot, the sound is the same (" + num (d) + ")");
        b.s->turnSnapKnob (kFirst, 0.9f); a.toBar (4.1); b.toBar (5.1); a.toBar (5.1);
        check (a.s->stackAt (kFirst) == 0.9 && a.s->travelState (kFirst) == TravelRun::done && apart (state (a), state (b)) < 2.0e-4, "It ends exactly where it was sent, and so does the sound (" + num (apart (state (a), state (b))) + ")");
    }
    // ---- the same at any rate and with any buffer
    {
        std::vector<double> first; bool same = true, sec = true; double most = 0.0;
        struct Way { double rate; int block; double every; };
        for (const Way w : { Way { 48000.0, 64, 0.01 }, Way { 44100.0, 512, 0.01 }, Way { 96000.0, 1024, 0.01 }, Way { 48000.0, 128, 0.09 } })
        {
            Rig r (w.rate, w.block); r.every = w.every; furnish (r, true, Session::kNotesKey);
            r.e.setRunning (true);
            r.s->travelSet (kFirst, way (Travel::pendulum, 1.0, 1.5, true, 0.1)); r.s->travelSet (kFirst + 1, way (Travel::once, 0.8, 5.0, false, -1.0, Travel::smooth));
            r.toBar (0.01); r.toBar (3.9); r.seconds (0.0);
            const double want = r.s->knobs[(size_t) kFirst].travel.place (0.0, r.e.songPos() * 0.25 / 1.5); most = std::max (most, std::abs (want - r.s->stackAt (kFirst)));
            sec = sec && r.s->travelState (kFirst + 1) == TravelRun::done && r.s->stackAt (kFirst + 1) == 0.8;
            byHand (r, kFirst, r.s->stackAt (kFirst), 0.5, 1);
            const auto v = state (r); if (first.empty()) first = v; else { same = same && apart (v, first) < 3.0e-4; most = std::max (most, apart (v, first)); }
        }
        check (same && sec, "At 44.1, 48 and 96 kHz, with buffers of 64 to 1024, looked at 100 times a second or 11, it is in the same place with the same sound (" + num (most) + ")");
    }
    // ---- tempo, stops, and the song taken elsewhere (Link)
    {
        Rig r; furnish (r, true, 0);
        r.s->travelSet (kFirst, way (Travel::once, 1.0, 8.0)); r.s->travelSet (kFirst + 1, way (Travel::once, 1.0, 20.0, false));
        r.e.setRunning (true); r.toBar (2.0);
        const double a = r.s->stackAt (kFirst);
        r.s->userSet (cx::kTempo, 0.9f); r.tick(); const double b = r.s->stackAt (kFirst);
        r.toBar (4.0); const double c = r.s->stackAt (kFirst);
        check (std::abs (a - 0.25) < 1.0e-3 && std::abs (b - a) < 1.0e-6 && std::abs (c - 0.5) < 1.0e-3, "A change of tempo moves nothing; bars go on being bars");
        r.e.setRunning (false); r.seconds (2.0); const double d = r.s->stackAt (kFirst), sd = r.s->stackAt (kFirst + 1);
        check (std::abs (d - c) < 1.0e-3 && r.s->travels (kFirst), "Stopped, it stands and waits");
        r.e.setRunning (true); r.seconds (0.05); const double e = r.s->stackAt (kFirst), se = r.s->stackAt (kFirst + 1);
        r.toBar (2.0); const double f = r.s->stackAt (kFirst);
        check (std::abs (e - d) < 0.01 && std::abs (se - sd) < 0.01 && std::abs (f - 0.75) < 2.0e-3, "Started again from the top, it goes on from where it was (" + num (f) + " two bars on)");
    }
    {
        Rig r; furnish (r, true, 0); r.s->travelSet (kFirst, way (Travel::once, 1.0, 100.0)); r.e.setRunning (true);
        auto at = [&] (double bar) { r.e.clockForTests (bar * 4.0, bar); r.tick(); return r.s->stackAt (kFirst); };
        r.b.clear(); r.e.render (r.b); at (0.0); for (double x = 0.0; x < 20.0; x += 0.5) at (x);
        const double a = at (20.0), b = at (500.0), c = at (501.0), d = at (100.0), e = at (101.0);
        check (std::abs (a - 0.2) < 1.0e-9 && std::abs (b - a) < 1.0e-9 && std::abs (c - 0.21) < 1.0e-9 && std::abs (d - c) < 1.0e-9 && std::abs (e - 0.22) < 1.0e-9, "The song taken to another bar by others on the network, forward or back: the travel goes on from where it was");
    }
    // ---- the ways of going, and its ends
    {
        Rig r; const auto made = furnish (r, true, Session::kNotesKey);
        r.s->travelSet (kFirst, way (Travel::pendulum, 1.0, 1.0, true, 1.0 / 3.0)); r.s->travelSet (kFirst + 1, way (Travel::loop, 2.0 / 3.0, 1.0, true, 0.0)); r.s->travelSet (kFirst + 2, way (Travel::drift, 0.7, 0.5, true, 0.3));
        r.e.setRunning (true); r.b.clear(); r.e.render (r.b);
        bool in = true, came = false, home = false; double lo = 1.0, hi = 0.0;
        std::vector<double> path;
        for (double x = 0.0; x < 40.0; x += 0.0371)
        {
            r.e.clockForTests (x * 4.0, x); r.tick();
            const double d = r.s->stackAt (kFirst + 2); path.push_back (d);
            if (x > 1.0) { in = in && d >= 0.3 - 1.0e-9 && d <= 0.7 + 1.0e-9; lo = std::min (lo, d); hi = std::max (hi, d); }
        }
        const double x = 40.0 - 0.0371; juce::ignoreUnused (x);
        r.e.clockForTests (160.0, 40.0); r.tick();
        came = std::abs (r.s->stackAt (kFirst) - 1.0 / 3.0) < 1.0e-9; home = std::abs (r.s->stackAt (kFirst + 1)) < 1.0e-9;
        check (came && home, "Forty bars of back and forth and of a loop, and each is exactly where its fortieth bar begins");
        check (in && hi - lo > 0.3, "A drift stays between its two places and uses the room (" + juce::String (lo, 2) + " to " + juce::String (hi, 2) + ")");
        // (looked at four times a bar and never on the turn, the snapshot at the end is still arrived at)
        Rig q; const auto m2 = furnish (q, true, Session::kNotesKey); q.s->travelSet (kFirst, way (Travel::pendulum, 1.0, 1.0, true, 2.0 / 3.0)); q.e.setRunning (true); q.b.clear(); q.e.render (q.b);
        bool notes = false; const auto want = q.s->findSnap (m2[2])->patterns[(size_t) mini::laneAt (0)];
        for (double y = 0.0; y < 1.4; y += 0.23) { q.e.clockForTests (y * 4.0, y); q.tick(); if (y > 1.0) { const auto p = q.s->pattern (mini::laneAt (0)); int same = 0; for (int i = 0; i < want.length; ++i) same += ! want.steps[(size_t) i].on || p.steps[(size_t) i].note == want.steps[(size_t) i].note; notes = same == want.length; } }
        check (notes, "The snapshot at the end of a swing is arrived at, its notes and all, however seldom the travel is looked at");
        juce::ignoreUnused (made);
    }
    // ---- a hand on it
    for (int h = 0; h < 3; ++h)
    {
        Rig r; furnish (r, true, 0); auto t = way (Travel::once, 1.0, 100.0, true, -1.0, Travel::linear, h); t.backOver = 10.0; r.s->travelSet (kFirst, t);
        r.e.setRunning (true); r.b.clear(); r.e.render (r.b);
        auto at = [&] (double bar) { r.e.clockForTests (bar * 4.0, bar); r.tick(); return r.s->stackAt (kFirst); };
        for (double x = 0.0; x <= 20.0; x += 0.5) at (x);
        for (int i = 0; i < 10; ++i) r.s->turnSnapKnob (kFirst, (float) (r.s->stackAt (kFirst) + 0.02));
        const double held = at (20.5); double y = 0.0, z = 0.0; for (double x = 21.0; x <= 40.0; x += 0.5) { z = at (x); if (x == 25.0) y = z; }
        if (h == Travel::take) check (std::abs (held - 0.4) < 1.0e-6 && std::abs (z - 0.4) < 1.0e-6 && r.s->travelState (kFirst) == TravelRun::taken, "A hand that takes it has it: the travel is over");
        if (h == Travel::offset) check (std::abs (held - 0.405) < 1.0e-5 && std::abs (z - 0.6) < 1.0e-5, "A hand that moves it: the travel goes on, that much further along");
        if (h == Travel::back) check (std::abs (held - 0.405) < 0.01 && std::abs (y - 0.35) < 1.0e-3 && std::abs (z - 0.4) < 1.0e-9, "A hand it returns from: half back after five bars of ten, and after them where it would have been (" + num (z) + ")");
    }
    {
        // four at once, a hand on one: the other three do not know
        Rig a, b; furnish (a, true, Session::kNotesKey); furnish (b, true, Session::kNotesKey);
        for (auto* r : { &a, &b }) { for (int c = 0; c < 4; ++c) r->s->travelSet (kFirst + c, way (Travel::once, 1.0, 6.0 + c)); r->e.setRunning (true); r->toBar (2.0); }
        byHand (a, kFirst + 1, a.s->stackAt (kFirst + 1), 0.9, 7);
        a.toBar (4.0); b.toBar (4.0);
        bool same = true; for (const int c : { 0, 2, 3 }) same = same && std::abs (a.s->stackAt (kFirst + c) - b.s->stackAt (kFirst + c)) < 1.0e-9;
        double d = 0.0; for (const int c : { 0, 2, 3 }) for (int k = 0; k < cx::kIns; ++k) d = std::max (d, (double) std::abs (a.e.target (cx::lane (mini::laneAt (c), k)) - b.e.target (cx::lane (mini::laneAt (c), k))));
        check (same && d < 1.0e-5 && std::abs (a.s->stackAt (kFirst + 1) - 0.9) < 1.0e-6, "Four travel at once; a hand on one leaves the other three as they were (" + num (d) + ")");
    }
    {
        // a macro over a travel, and over the same turn by hand
        const int ctl = cx::lane (mini::laneAt (0), kSoundKnobs + 2);
        Rig a, b; furnish (a, true, 0); furnish (b, true, 0); a.s->travelSet (kFirst, way (Travel::once, 1.0, 6.0));
        for (auto* r : { &a, &b }) { r->s->knobs[0].links.clear(); r->s->knobs[0].links.push_back ({ ctl, 0.2f }); r->e.setRunning (true); }
        a.toBar (1.5); byHand (b, kFirst, 0.0, a.s->stackAt (kFirst), 20);
        const float w0 = a.e.target (ctl); for (auto* r : { &a, &b }) r->s->turnSnapKnob (0, 1.0f); const float w1 = a.e.target (ctl);
        const double p0 = a.s->stackAt (kFirst); a.toBar (4.5); byHand (b, kFirst, p0, a.s->stackAt (kFirst), 20); const double d1 = apart (state (a), state (b));
        for (auto* r : { &a, &b }) r->s->turnSnapKnob (0, 0.0f); const double d2 = apart (state (a), state (b));
        const double p1 = a.s->stackAt (kFirst); a.toBar (6.1); byHand (b, kFirst, p1, 1.0, 20); const double d3 = apart (state (a), state (b));
        check (std::abs (w1 - w0) > 0.02f && d1 < 2.0e-4 && d2 < 2.0e-4 && d3 < 2.0e-4, "A macro moved over a travel does what it does over the same turn by hand, held and let go (" + num (d1) + ", " + num (d2) + ", " + num (d3) + ")");
    }
    // ---- gates and locks on the way
    {
        Rig r; auto& s = *r.s; s.moduleNew ("STEPS"); const int l = mini::laneAt (2); const int ctl = kSoundKnobs + 2;
        Pattern p = s.pattern (l); for (int i = 0; i < p.length; ++i) { p.steps[(size_t) i].on = true; p.steps[(size_t) i].vel = 0.5f; p.steps[(size_t) i].gate = 0.2f; p.steps[(size_t) i].lock = false; } p.locks = {};
        s.setPattern (l, p); const auto home = s.take();
        for (int i = 0; i < p.length; ++i) p.steps[(size_t) i].gate = 0.8f; p.steps[2].lock = true; setLockOff (p, 2, ctl, 0.4f); s.setPattern (l, p); const auto id = s.take();
        for (const bool on : { false, true })
        {
            s.recall (home); r.seconds (0.1); 
            s.knobClear (kFirst, false); s.stackAdd (kFirst, id, 1u << l); s.stackLanes (kFirst, 0, 1u << l | Session::kNotesKey); s.stackBetween (kFirst, on ? 3u : 0u);
            byHand (r, kFirst, 0.0, 0.5, 37);
            const auto q = s.pattern (l); const float g = q.steps[5].gate, k = q.steps[2].lock ? lockOff (q, 2, ctl) : 0.0f;
            check (on ? std::abs (g - 0.5f) < 1.0e-4f && std::abs (k - 0.2f) < 0.005f : g == 0.2f && k == 0.0f, on ? "With GATES and LOCKS blending, half way is half the gate and half the lock (" + num (g) + ", " + num (k) + ")" : juce::String ("Left out, as they start, a gate and a lock wait for the arrival, as they always did"));
            byHand (r, kFirst, 0.5, 1.0, 37); const auto z = s.pattern (l);
            check (std::abs (z.steps[5].gate - 0.8f) < 1.0e-4f && z.steps[2].lock && std::abs (lockOff (z, 2, ctl) - 0.4f) < 0.005f, "And there they are the snapshot's");
            byHand (r, kFirst, 1.0, 0.0, 53);
            const auto o = s.pattern (l); check (std::abs (o.steps[5].gate - 0.2f) < 1.0e-4f && (! o.steps[2].lock || std::abs (lockOff (o, 2, ctl)) < 0.005f), "And OFF is as it was");
        }
    }
    // ---- what a stack reaches
    {
        Rig r; furnish (r, false, 0); auto& s = *r.s; const int l = mini::laneAt (0), cut = cx::lane (l, kSoundKnobs + 2), lev = cx::lane (l, kSoundKnobs + 3), snd = cx::lane (l, 1);
        s.stackReach (kFirst, MacroKnob::rFilter | MacroKnob::rLevel); s.knobs[(size_t) kFirst].spared = { lev };
        const float c0 = r.e.target (cut), l0 = r.e.target (lev), k0 = r.e.target (snd); const auto q0 = r.e.eqBand (l, 5);
        byHand (r, kFirst, 0.0, 1.0, 9);
        check (std::abs (r.e.target (cut) - c0) > 0.01f && r.e.target (lev) == l0 && r.e.target (snd) == k0 && r.e.eqBand (l, 5).hz == q0.hz, "A stack that reaches the filters moves them and nothing else, and leaves alone a control it is told to");
    }
    // ---- together
    {
        Rig r; furnish (r, false, Session::kNotesKey); auto& s = *r.s;
        const auto ground = state (r, false); s.setStacksTogether (true);
        const double places[4] = { 0.21, 0.5, 0.83, 0.37 };
        std::vector<double> first; bool same = true; double most = 0.0; juce::Random rnd (3);
        for (int go = 0; go < 6; ++go)
        {
            // (wandering about, one and then another, and each at last at its place)
            for (int j = 0; j < 40; ++j) { const int c = rnd.nextInt (4); s.turnSnapKnob (kFirst + c, rnd.nextFloat()); }
            int order[4] = { 0, 1, 2, 3 }; for (int j = 3; j > 0; --j) std::swap (order[j], order[rnd.nextInt (j + 1)]);
            for (const int c : order) s.turnSnapKnob (kFirst + c, (float) places[c]);
            auto v = state (r, false); if (first.empty()) first = v; else { most = std::max (most, apart (v, first)); same = same && apart (v, first) < 2.0e-5; }
        }
        check (same, "TOGETHER, where the four stand is what is heard, whichever moved last and however they came there (" + num (most) + ")");
        for (int c = 0; c < 4; ++c) s.turnSnapKnob (kFirst + c, 0.0f);
        check (apart (state (r, false), ground) < 2.0e-5, "All four turned down, the set is what it was before any of them (" + num (apart (state (r, false), ground)) + ")");
        const int ctl = cx::lane (mini::laneAt (1), kSoundKnobs + 2); const float g0 = r.e.target (ctl);
        s.turnSnapKnob (kFirst, 0.4f); const float up = r.e.target (ctl); const float by = up > 0.5f ? -0.1f : 0.1f; s.userSet (ctl, up + by); s.turnSnapKnob (kFirst, 0.0f);
        check (std::abs (r.e.target (ctl) - (g0 + by)) < 1.0e-4f, "What a hand changes under them stays when they are gone");
        check (s.ownerOf (mini::laneAt (0), MacroKnob::rSteps) == kFirst, "A lane's steps are the first stack's that reaches them");
    }
    // ---- kept in the module, and older modules as they were
    {
        Rig a; furnish (a, true, Session::kNotesKey); auto& s = *a.s;
        const auto plain = juce::JSON::toString (s.knobVar (s.knobs[(size_t) kFirst + 3]));
        check (! plain.contains ("travel") && ! plain.contains ("between") && ! plain.contains ("reach") && ! plain.contains ("spares"), "A stack that uses none of this is written as it always was");
        auto t = way (Travel::drift, 0.71234, 16384.0, true, 0.25, Travel::slowEnd, Travel::back); t.backOver = 3.5; t.seed = 77; t.on = false; s.travelSet (kFirst, t);
        s.travelSet (kFirst + 1, way (Travel::once, 0.5, 28800.0, false)); s.stackBetween (kFirst, 3); s.stackReach (kFirst + 1, 7); s.knobs[(size_t) kFirst + 1].spared = { cx::lane (mini::laneAt (1), 2) }; s.setStacksTogether (true); s.touch();
        const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("travels", ".sf000"); juce::String why;
        const bool out = s.moduleExport (f, why);
        Rig b; juce::File assets; const auto bundle = Session::exchangeReadFile (f, assets, why); auto* o = new juce::DynamicObject(); const juce::var opt (o); o->setProperty ("onConflict", "copy");
        const auto got = b.s->exchangeImport (bundle, assets, opt); int at = -1; for (size_t i = 0; i < b.s->modules.size(); ++i) if (b.s->modules[i].name.startsWith ("TRAVELS")) at = (int) i;
        const bool in = (bool) got.getProperty ("applied", false) && at >= 0 && (b.s->moduleIndex() == at || b.s->moduleLoad (at));
        const auto& k = b.s->knobs[(size_t) kFirst]; const auto& k1 = b.s->knobs[(size_t) kFirst + 1]; const auto& g = k.travel;
        check (out && in && g.set && ! g.on && g.mode == t.mode && g.curve == t.curve && g.hand == t.hand && g.from == t.from && g.to == t.to && g.length == t.length && g.backOver == t.backOver && g.seed == t.seed
               && k1.travel.length == 28800.0 && ! k1.travel.bars && k.between == 3 && k1.reach == 7 && k1.spared.size() == 1 && b.s->stacksTogether && ! b.s->knobs[(size_t) kFirst + 3].travel.set, "Exported and taken in by another Mini-J, every travel is as it was made" + (why.isNotEmpty() ? " (" + why + ")" : juce::String()));
        if (assets.getFileName().startsWith ("sf000-exchange-")) assets.deleteRecursively();
        f.deleteFile();
    }
    // ---- the longest there are
    {
        Rig a, b; furnish (a, true, Session::kNotesKey); furnish (b, true, Session::kNotesKey);
        a.s->travelSet (kFirst, way (Travel::once, 1.0, 16384.0)); a.s->travelSet (kFirst + 1, way (Travel::once, 0.77, 28800.0, false)); a.s->travelSet (kFirst + 2, way (Travel::pendulum, 1.0, 512.0, true, 0.0)); a.s->travelSet (kFirst + 3, way (Travel::once, 0.4, 28800.0, false, -1.0, Travel::smooth));
        a.e.setRunning (true); a.b.clear(); a.e.render (a.b);
        const double bpm = 16384.0 * 240.0 / 28800.0; double most = 0.0; const auto t0 = juce::Time::getMillisecondCounterHiRes();
        for (double sec = 0.0; sec < 28800.0; sec += 0.05) { const double bar = sec * bpm / 240.0; a.e.clockForTests (bar * 4.0, sec); a.tick(); most = std::max (most, std::abs (a.s->stackAt (kFirst) - bar / 16384.0)); }
        a.e.clockForTests (16384.0 * 4.0, 28800.0); a.tick();
        check (a.s->stackAt (kFirst) == 1.0 && a.s->stackAt (kFirst + 1) == 0.77 && a.s->stackAt (kFirst + 3) == 0.4 && a.s->stackAt (kFirst + 2) == 0.0 && most < 1.0e-5, "Eight hours and 16384 bars, four at once: every one ends where it should, to the last figure, and was never off its line by more than " + num (most));
        for (const int c : { 0, 1, 3 }) byHand (b, kFirst + c, 0.0, c == 0 ? 1.0 : c == 1 ? 0.77 : 0.4, 11);
        const double d = apart (state (a), state (b)); check (d < 3.0e-4, "And the sound is what a hand brings in eleven turns (" + num (d) + ")");
        std::printf ("        (%d looks at four travels in %.1f s: %.3f ms each, the longest %.2f ms)\n", a.ticks, (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, a.tickSum / a.ticks, a.worstTick);
    }
    bad += takeoverCheck();
    bad += offsetCheck();
    bad += elevenCheck();
    std::printf (bad == 0 ? "THE STACKS: ALL CHECKS PASSED\n" : "THE STACKS: %d FAILED\n", bad);
    return bad == 0 ? 0 : 1;
}

static void setOff (Rig& r)
{
    furnish (r, false, Session::kNotesKey);
    auto& s = *r.s;
    // (every stack a different way, none of them a whole number of another's bars, so the four never do the same thing twice)
    s.travelSet (kFirst, way (Travel::pendulum, 1.0, 7.0, true, 0.0, Travel::smooth)); s.travelSet (kFirst + 1, way (Travel::pendulum, 1.0, 11.0, true, 0.0));
    s.travelSet (kFirst + 2, way (Travel::drift, 1.0, 5.0, true, 0.0, Travel::smooth)); s.travelSet (kFirst + 3, way (Travel::pendulum, 1.0, 37.0, false, 0.0));
    for (int c = 0; c < 4; ++c) s.stackBetween (kFirst + c, 3);
}

int stackMake (const juce::File& to)
{
    Rig r; setOff (r); juce::String why; r.s->moduleTempo (132.0);
    const bool ok = r.s->moduleExport (to, why);
    std::printf ("%s %s\n", ok ? "written:" : "not written:", (ok ? to.getFullPathName() : why).toRawUTF8());
    return ok ? 0 : 1;
}

// what is kept on this machine (as a unit would start with it), played: what it costs, and a sum of the sound, to be set beside
// another build's
static int hereBench (double minutes, bool two)
{
    Engine e; if (two) e.second = std::make_unique<SecondHand>(); e.prepare (48000.0, 128); Session s (e, true); juce::AudioBuffer<float> b (2, 128); e.setRunning (true); e.profile = true;
    juce::uint64 sum = 1469598103934665603ull; double owed = 0.0, tickMs = 0.0, all = 0.0, most = 0.0; int over = 0; const int end = (int) (minutes * 60.0 * 375.0);
    for (int i = 0; i < end; ++i)
    {
        b.clear(); double t = threadMs(); e.render (b); t = threadMs() - t; all += t; most = std::max (most, t); over += t > 128.0 / 48.0;
        for (int ch = 0; ch < 2; ++ch) for (int k = 0; k < 128; ++k) { juce::uint32 w; const float v = b.getSample (ch, k) + 0.0f; std::memcpy (&w, &v, 4); sum = (sum ^ w) * 1099511628211ull; }
        owed += 128.0 / 48000.0; if (owed >= 0.01) { owed -= 0.01; const double q = threadMs(); s.travelTick(); tickMs += threadMs() - q; }
    }
    const double secs = end * 128.0 / 48000.0; std::printf ("%s: the sound %.1f%% of its time, the longest %.2f ms, %d of %d too long; the travels %.1f%%. Sum %016llx\n", s.moduleName().toRawUTF8(), all / secs * 0.1, most, over, end, tickMs / secs * 0.1, (unsigned long long) sum);
    for (int c = 0; c < 4; ++c) std::printf ("  track %d %.1f%%", c + 1, 100.0 * e.profLane[(size_t) mini::laneAt (c)] / secs); if (two) std::printf ("  shared %u, alone %u", (unsigned) e.second->shared.load(), (unsigned) e.second->alone.load()); std::printf ("\n");
    return 0;
}
// A module's file, played as a unit would (with its second core, when it has one): how much of the time there is it takes, on
// average and in its dearest second, with every knob as it comes and then with each stack stood at each of its snapshots.
int moduleCost (const juce::File& f, double minutes)
{
    Engine e; e.second = std::make_unique<SecondHand>(); e.prepare (48000.0, 128); Session s (e, false); e.profile = true;
    juce::File assets; juce::String why; const auto bundle = Session::exchangeReadFile (f, assets, why);
    auto* o = new juce::DynamicObject(); const juce::var options (o); o->setProperty ("onConflict", "copy");
    const auto got = bundle.isObject() ? s.exchangeImport (bundle, assets, options) : juce::var();
    if (assets.getFileName().startsWith ("sf000-exchange-")) assets.deleteRecursively();
    if (! (bool) got.getProperty ("applied", false)) { std::printf ("It cannot be read: %s\n", why.toRawUTF8()); return 2; }
    s.moduleLoad ((int) s.modules.size() - 1); juce::AudioBuffer<float> b (2, 128); const double room = 128.0 / 48.0; double owed = 0.0, dearest = 0.0; juce::String where;
    auto play = [&] (double secs, const juce::String& what)
    {
        // (the first second is let go by: what was there before is still ringing)
        const int per = 375, n = juce::jmax (1, juce::roundToInt (secs)); double all = 0.0, most = 0.0; int late = 0; std::array<double, 4> was {}; 
        for (int q = -1; q < n; ++q)
        {
            if (q == 0) for (int c = 0; c < 4; ++c) was[(size_t) c] = e.profLane[(size_t) mini::laneAt (c)] + e.profIns[(size_t) mini::laneAt (c)];
            double sec = 0.0;
            for (int i = 0; i < per; ++i) { b.clear(); double t = threadMs(); e.render (b); t = threadMs() - t; sec += t; if (q >= 0) late += t > room; owed += 0.128 / 48.0; if (owed >= 0.01) { owed -= 0.01; s.travelTick(); } }
            if (q >= 0) { all += sec; most = std::max (most, sec); }
        }
        const double avg = all / (n * 10.0), top = most / 10.0; if (top > dearest) { dearest = top; where = what; }
        std::printf ("  %5.1f %% average  %5.1f %% dearest second ", avg, top);
        for (int c = 0; c < 4; ++c) { const auto l = (size_t) mini::laneAt (c); std::printf (" T%d %4.1f", c + 1, 100.0 * (e.profLane[l] + e.profIns[l] - was[(size_t) c]) / n); }
        std::printf ("  late %d   %s\n", late, what.toRawUTF8()); std::fflush (stdout);
    };
    std::printf ("%s\n", s.moduleName().toRawUTF8()); e.setRunning (true); play (minutes * 60.0, "as it comes");
    for (int k = Session::kMacroKnobs; k < Session::kMacroKnobs + 4; ++k)
    {
        const auto name = s.knobs[(size_t) k].name; const int n = (int) s.knobs[(size_t) k].snaps.size(); if (n == 0) continue;
        s.travelStop (k); const double at = s.stackAt (k);
        for (int i = 0; i < n; i += juce::jmax (1, n / 6)) { s.turnSnapKnob (k, (float) (i + 1) / (float) n); play (4.0, name + " at " + juce::String (i + 1) + " of " + juce::String (n)); }
        s.turnSnapKnob (k, (float) at);
    }
    std::printf ("DEAREST: %.1f %% (%s)\n", dearest, where.toRawUTF8());
    return 0;
}
static int survey()
{
    using St = Engine::SetupState; const int l = mini::laneAt (3);
    auto run = [&] (const char* name, const St& st, int every = 2, float shapeGate = 0.5f)
    {
        Engine e; e.second = std::make_unique<SecondHand>(); e.prepare (48000.0, 128); Session s (e, false); e.profile = true; juce::AudioBuffer<float> b (2, 128);
        St base { { "sy_circuit", 0.0f }, { "sy_voices", 7.0f / 15.0f }, { "sy_release", 0.6f }, { "sy_sustain", 0.5f }, { "sy_mix", 0.3f } }; for (auto& x : st) { bool had = false; for (auto& y : base) if (y.first == x.first) { y.second = x.second; had = true; } if (! had) base.push_back (x); }
        e.applySetup ({ 0, l, 0 }, base); Pattern p; p.length = 16; for (int i = 0; i < 16; i += every) { auto& t = p.steps[(size_t) i]; t.on = true; t.vel = 0.7f; t.gate = 0.5f; t.note = (i * 5) % 12; } s.setPattern (l, p); s.userSet (cx::lane (l, 9), 0.0f);
        e.setRunning (true); for (int i = 0; i < 375 * 6; ++i) { b.clear(); e.render (b); } const double a = e.profLane[(size_t) l]; for (int i = 0; i < 375 * 12; ++i) { b.clear(); e.render (b); }
        std::printf ("  %5.1f  %s\n", 100.0 * (e.profLane[(size_t) l] - a) / 12.0, name); std::fflush (stdout);
    };
    for (int again = 0; again < 2; ++again)
    {
        run ("base: CLEAN LP, 8 voices, release .6, B mixed, eighths", {}); run ("table B out", { { "sy_mix", 0.0f } });
        run ("fm", { { "sy_fm", 0.1f } }); run ("timbre", { { "sy_timbre", 0.3f } }); run ("sync", { { "sy_sync", 1.0f } }); run ("warp", { { "sy_warp", 0.3f } });
        run ("ladder", { { "sy_circuit", 0.6f } }); run ("diode", { { "sy_circuit", 0.8f } }); run ("ms20", { { "sy_circuit", 1.0f } }); run ("bp", { { "sy_circuit", 0.2f } });
        run ("unison 2", { { "sy_unison", 1.0f / 6.0f } }); run ("unison 4", { { "sy_unison", 0.5f } }); run ("unison 7", { { "sy_unison", 1.0f } }); run ("unison 4 + fm", { { "sy_unison", 0.5f }, { "sy_fm", 0.1f } });
        run ("body tube", { { "sy_body", 4.0f / 6.0f } }); run ("body gong long", { { "sy_body", 1.0f }, { "sy_body_decay", 0.9f } }); run ("noise white", { { "sy_noise", 0.4f } }); run ("noise metal", { { "sy_noise", 0.4f }, { "sy_color", 1.0f } });
        run ("release .3 (43 ms)", { { "sy_release", 0.3f } }); run ("release .75 (2.3 s)", { { "sy_release", 0.75f } }); run ("release .9 (5 s)", { { "sy_release", 0.9f } });
        run ("voices 1", { { "sy_voices", 0.0f } }); run ("voices 4", { { "sy_voices", 0.2f } }); run ("voices 16", { { "sy_voices", 1.0f } }); run ("chord min7", { { "sy_chord", 3.0f / 8.0f }, { "sy_voices", 1.0f } });
        run ("sixteenths", {}, 1); run ("quarters", {}, 4); run ("lpg", { { "sy_lpg", 0.6f } }); run ("space", { { "sy_space", 0.5f } });
        run ("worst: fm unison 4 release .75 chord", { { "sy_fm", 0.1f }, { "sy_unison", 0.5f }, { "sy_release", 0.75f }, { "sy_chord", 3.0f / 8.0f }, { "sy_voices", 1.0f } });
    }
    return 0;
}
int stackBench (double minutes, const juce::String& how)
{
    if (how == "survey") return survey();
    if (how == "here" || how == "here2") return hereBench (minutes, how == "here2");       // (2: with the second hand, as in the box)
    // (how: "still" has the four stand half way instead, and "module" the one it comes with travel; to set beside the rest)
    Rig r; if (how != "module") setOff (r); else { const int l[4] = { 7, 11, 5, 13 }; for (int c = 0; c < 4; ++c) r.s->travelSet (kFirst + c, way (Travel::pendulum, 1.0, l[c], true, 0.0)); }
    if (how == "still") for (int c = 0; c < 4; ++c) { r.s->travelSet (kFirst + c, Travel()); r.s->turnSnapKnob (kFirst + c, 0.5f); }
    r.e.setRunning (true); r.e.profile = true;
    const double room = 1000.0 * r.n / r.sr; double sum = 0.0, most = 0.0, tickMost = 0.0; int blocks = 0, over = 0; bool finite = true;
    struct Slow { double ms, beat; int since; juce::String what; }; std::vector<Slow> worst; int lastTick = 0;
    const auto end = (int) (minutes * 60.0 * r.sr / r.n);
    for (int i = 0; i < end; ++i)
    {
        // (this thread's own time, not the clock's: what else the machine did meanwhile is not the engine's)
        const auto was = std::make_tuple (r.e.profLane, r.e.profIns, r.e.profRet, r.e.profMaster, r.e.profAll);
        r.b.clear(); const double beat = r.e.songPos(), t = threadMs(); r.e.render (r.b); const double d = threadMs() - t;
        if (worst.size() < 12 || d > worst.back().ms)
        {
            Slow w { d, beat, i - lastTick, {} }; auto add = [&] (const char* n, double now, double then) { if (1000.0 * (now - then) > 0.15) w.what << "  " << n << " " << juce::String (1000.0 * (now - then), 2); };
            for (int c = 0; c < 4; ++c) { const auto l = (size_t) mini::laneAt (c); const juce::String nm ("track " + juce::String (c + 1)); add (nm.toRawUTF8(), r.e.profLane[l], std::get<0> (was)[l]); add ((nm + " fx").toRawUTF8(), r.e.profIns[l], std::get<1> (was)[l]); }
            add ("returns", r.e.profRet, std::get<2> (was)); add ("master", r.e.profMaster, std::get<3> (was)); add ("(all)", r.e.profAll, std::get<4> (was));
            worst.push_back (w); std::sort (worst.begin(), worst.end(), [] (const Slow& a, const Slow& b) { return a.ms > b.ms; }); if (worst.size() > 12) worst.pop_back();
        }
        const float pk = r.b.getMagnitude (0, r.n); finite = finite && std::isfinite (pk) && pk < 4.0f;
        sum += d; most = std::max (most, d); over += d > room; ++blocks;
        r.owed += r.n / r.sr; if (r.owed >= 0.01) { r.owed -= 0.01; r.tick(); lastTick = i + 1; tickMost = std::max (tickMost, r.worstTick); }
        if (i % std::max (1, end / 10) == 0) { std::printf ("  %3d%%  %.1f bars  sound %.1f%% of its time\n", (int) std::round (100.0 * i / end), r.e.songPos() * 0.25, 100.0 * sum / (blocks * room)); std::fflush (stdout); }
    }
    std::printf ("%.0f minutes of music, four stacks travelling. The sound: %.1f%% of its time, the longest buffer %.2f of its %.2f ms, %d of %d too long.\nThe travels: %.3f ms a look, the longest %.2f ms (a hundred looks a second, not on the sound's thread). %s\n",
                 minutes, 100.0 * sum / (blocks * room), most, room, over, blocks, r.tickSum / std::max (1, r.ticks), tickMost, finite ? "Nothing broke in the sound." : "THE SOUND BROKE.");
    const double secs = blocks * r.n / r.sr; std::printf ("Of its time:");
    for (int c = 0; c < 4; ++c) { const auto l = (size_t) mini::laneAt (c); std::printf ("  track %d %.1f%% + effects %.1f%%", c + 1, 100.0 * r.e.profLane[l] / secs, 100.0 * r.e.profIns[l] / secs); }
    std::printf ("  returns %.1f%%  master %.1f%%  pockets %.1f%%\n", 100.0 * r.e.profRet / secs, 100.0 * r.e.profMaster / secs, 100.0 * r.e.profPockets / secs);
    std::printf ("The longest buffers (ms; the beat; buffers since a look at the travels; where):\n");
    for (auto& w : worst) std::printf ("  %5.2f  beat %8.3f  %d %s\n", w.ms, w.beat, w.since, w.what.toRawUTF8());
    return finite ? 0 : 1;
}
}
