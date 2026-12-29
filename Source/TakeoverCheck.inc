// (StackCheck.cpp) The latch: an encoder pressed and turned a click takes its stack from its journey, and the same again lets it
// go. Against the real engine, with the song's clock put where the check wants it.
struct Play : Rig
{
    Play() { furnish (*this, false, Session::kNotesKey); panel = std::make_unique<MiniPanel> (*s); panel->onSay = [this] (const juce::String& w) { said = w; }; }
    ~Play() { panel = nullptr; }
    std::unique_ptr<MiniPanel> panel; juce::String said; double sec = 0.0, jump = 0.0; juce::uint32 now = 4294960000u;      // (the clock of milliseconds goes round to nothing on the way: that has to be nothing to anyone)
    static constexpr double kBpm = 132.0;
    double bar() const              { return jump + sec * kBpm / 240.0; }
    void put()                      { e.clockForTests (bar() * 4.0, sec); tick(); panel->tick (now); }
    void run()                      { s->userSet (cx::kTempo, tempoToValue (kBpm)); e.setRunning (true); b.clear(); e.render (b); put(); }
    void go (double by, double step = 0.05) { for (int i = 0, n = juce::roundToInt (by / step); i < n; ++i) { sec += step; now += (juce::uint32) juce::roundToInt (step * 1000.0); put(); } }
    void stopped()                  { e.setRunning (false); b.clear(); e.render (b); put(); }
    void again()                    { e.setRunning (true); b.clear(); e.render (b); put(); }
    double at (int c)               { return s->stackAt (kFirst + c); }
    int own (int c)                 { return s->travelOwn (kFirst + c); }
    void latch (int c, int clicks = 1) { panel->knob (c, true, now); now += 40; panel->turnClicks (c, clicks, now); now += 60; panel->knob (c, false, now); }
};
// A set like the one it is for: a sweep of four hours, and three more, each with its own way back. All four begin fully up.
void drift (Play& r)
{
    auto a = way (Travel::once, 0.0, 14400.0, false, -1.0, Travel::linear, Travel::back); a.backOver = 90.0;
    auto b = way (Travel::pendulum, 0.1, 1130.0, false, 0.95, Travel::smooth, Travel::back); b.backOver = 64.0;
    auto c = way (Travel::drift, 0.2, 96.0, true, 0.9, Travel::smooth, Travel::back); c.backOver = 16.0; c.seed = 9;
    auto d = way (Travel::loop, 0.3, 400.0, true, 1.0, Travel::linear, Travel::offset); d.backOver = 24.0;
    for (int i = 0; i < 4; ++i) { r.s->turnSnapKnob (kFirst + i, 1.0f); r.s->travelSet (kFirst + i, i == 0 ? a : i == 1 ? b : i == 2 ? c : d); }
}

int takeoverCheck()
{
    int bad = 0;
    auto check = [&bad] (bool ok, const juce::String& what) { std::printf ("  %s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); std::fflush (stdout); if (! ok) ++bad; };
    auto num = [] (double v) { return juce::String (v, 9); };
    enum { itself = TravelRun::itself, manual = TravelRun::manual, returning = TravelRun::returning };

    // ---- the gesture
    for (const int clicks : { 1, -1, 7, -12 })
    {
        Play r; drift (r); r.run(); r.go (3.0); const double was = r.at (0); const auto before = state (r);
        r.panel->knob (0, true, r.now); r.now += 40; r.panel->turnClicks (0, clicks, r.now); const bool taken = r.own (0) == manual;
        r.panel->turnClicks (0, -clicks * 2, r.now + 5); r.panel->turnClicks (0, 3, r.now + 9); r.now += 700; r.panel->tick (r.now);
        const bool once = r.own (0) == manual && r.at (0) == was && apart (state (r), before) == 0.0;
        r.panel->knob (0, false, r.now);
        const bool clean = r.panel->mode (0) == MiniPanel::stack && ! r.panel->waits (0) && ! r.panel->muted (0) && r.said.endsWith ("MANUAL") && r.own (1) == itself && r.own (2) == itself;
        r.panel->turnClicks (0, clicks > 0 ? -1 : 1, r.now + 3); const double one = std::abs (r.at (0) - was);
        check (taken && once && clean && (std::abs (one - 1.0 / 1024.0) < 1.0e-6 || was + (clicks > 0 ? -1 : 1) / 1024.0 > 1.0), "Pressed and turned " + juce::String (clicks) + ": latched before it is let go, once, nothing moved, no mute and no other mode; and the first click after it is the finest there is (" + num (one) + ")");
    }
    {
        // at the ends, and in between, to the last figure
        bool same = true; double most = 0.0;
        for (const double place : { 0.0, 0.413721, 1.0, 0.8333 }) for (const int clicks : { 1, -1 })
        {
            Play r; auto t = way (Travel::once, place, 1.0, false); r.s->travelSet (kFirst, t); r.s->turnSnapKnob (kFirst, 0.5f); r.run(); r.go (2.0);
            const auto a = state (r); const double p = r.at (0); r.latch (0, clicks);
            same = same && p == place && r.at (0) == p && r.own (0) == manual && apart (state (r), a) == 0.0;
            r.go (1.0); r.latch (0, clicks); r.go (0.05); most = std::max (most, std::max (std::abs (r.at (0) - p), apart (state (r), a)));
        }
        check (same && most < 1.0e-6, "At 0, 0.413721 and 1 and between two snapshots, on a journey that is over, latched and let go: nothing moves, the steps neither (" + num (most) + ")");
    }
    {
        // the edge between a latch and a mute, with nobody having looked in between
        juce::String got; bool right = true;
        for (const int ms : { 449, 450, 451 })
        {
            Play r; drift (r); r.run(); r.go (1.0); r.panel->knob (0, true, r.now); r.now += (juce::uint32) ms; r.panel->turnClicks (0, 1, r.now); r.panel->knob (0, false, r.now);
            const bool l = r.own (0) == manual, m = r.panel->waits (0) || r.panel->muted (0); got << ms << (l ? " latched  " : m ? " muted  " : " nothing  ");
            right = right && l == (ms < 450) && m == (ms >= 450) && r.panel->mode (0) == MiniPanel::stack;
        }
        check (right, "Before 450 ms it is a latch, from there on a mute, though no timer had come: " + got.trim());
    }
    {
        Play r; drift (r); r.run(); r.go (1.0); auto& p = *r.panel;
        p.knob (0, true, r.now); p.knob (0, false, r.now + 80); const bool press = p.mode (0) == MiniPanel::level;
        p.knob (0, true, r.now); p.turnClicks (0, 1, r.now + 30); p.knob (0, false, r.now + 80); const bool notInLevel = r.own (0) == itself && p.mode (0) == MiniPanel::level;
        p.knob (0, true, r.now); p.knob (0, false, r.now + 80); p.knob (0, true, r.now); p.turnClicks (0, 1, r.now + 30); p.knob (0, false, r.now + 80); const bool notInParam = r.own (0) == itself;
        p.knob (0, true, r.now); p.knob (0, false, r.now + 80);
        check (press && notInLevel && notInParam && p.mode (0) == MiniPanel::stack, "A press is the next mode as ever, and in LEVEL and PARAMETER a press with a turn is what it was");
        r.go (1.0); p.knob (1, true, r.now); r.go (0.5); p.knob (1, false, r.now); const bool gone = p.waits (1) || p.muted (1);
        r.latch (0); const bool other = r.own (0) == manual;
        p.knob (1, true, r.now); p.turnClicks (1, 1, r.now + 20); p.knob (1, false, r.now + 90); const bool back = r.own (1) == itself && ! p.muted (1);
        check (gone && other && back, "Held it mutes; with one track muted another stack is latched; and the press that brings a track back is only that");
        p.knob (2, true, r.now); p.knob (2, true, r.now + 4); p.turnClicks (2, 1, r.now + 20); p.letGo(); p.knob (2, false, r.now + 60);
        const bool kept = r.own (2) == manual && p.mode (2) == MiniPanel::stack;
        p.knob (3, true, r.now); p.letGo(); r.now += 900; p.tick (r.now); p.knob (3, false, r.now);
        check (kept && r.own (3) == itself && p.mode (3) == MiniPanel::stack && ! p.waits (3) && ! p.muted (3), "The board or the window gone in the middle of it: no press comes of it, and a latch made stays");
        p.key (0, true, r.now); p.key (1, true, r.now + 5); const double t0 = r.e.tempo(); p.knob (3, true, r.now); p.turnClicks (3, 1, r.now + 9); p.knob (3, false, r.now + 20); p.key (0, false, r.now + 30); p.key (1, false, r.now + 30);
        check (r.own (3) == itself && std::abs (r.e.tempo() - t0) > 0.05, "With the tempo up the encoders are the tempo's");
        Play q; q.run(); const double z = q.at (0); q.panel->knob (0, true, q.now); q.panel->turnClicks (0, 1, q.now + 30); q.panel->knob (0, false, q.now + 90);
        check (q.own (0) == itself && q.at (0) > z && q.s->travelState (kFirst) == TravelRun::idle, "A stack with no journey is turned, pressed or not, and none begins");
        Play w; auto t = way (Travel::once, 1.0, 100.0); t.on = false; w.s->travelSet (kFirst, t); w.run(); w.go (1.0); w.latch (0); check (w.own (0) == itself && w.s->travelState (kFirst) == TravelRun::idle, "Nor is one that never set off set off by it");
        w.s->travelStart (kFirst); w.go (1.0); w.latch (0); check (w.own (0) == manual && w.s->travelTimerRuns(), "One set off by hand, that does not start with RUN, is latched like any other");
        w.s->travelStop (kFirst); check (w.own (0) == itself && w.s->travelState (kFirst) == TravelRun::taken, "STOP TRAVEL ends the latch with the journey");
    }
    // ---- twenty minutes in the hand, the other three and the faders going on
    {
        Play a, b; for (auto* r : { &a, &b }) { drift (*r); r->run(); r->go (300.0); }
        a.latch (0); b.now = a.now; const double held = a.at (0); double off = 0.0, moved = 0.0; bool mine = true;
        for (int i = 0; i < 240; ++i)
        {
            for (auto* r : { &a, &b }) { r->go (5.0); for (int c = 0; c < 4; ++c) r->panel->fader (c, 0.5f + 0.4f * std::sin ((float) (i * (c + 1)))); }
            moved = std::max (moved, std::abs (a.at (0) - held)); mine = mine && a.own (0) == manual;
            for (const int c : { 1, 2, 3 }) off = std::max (off, std::abs (a.at (c) - b.at (c)));
        }
        check (moved == 0.0 && mine && off < 1.0e-6, "Twenty minutes latched: it has not moved by a hair, and the other three are where they would have been (" + num (off) + ")");
        for (int i = 0; i < 40; ++i) { a.now += 90; a.panel->turnClicks (0, i % 9 < 5 ? 2 : -1, a.now); a.go (0.5); b.go (0.5); }
        const double wandered = a.at (0); a.go (10.0); b.go (10.0);
        check (std::abs (wandered - held) > 0.01 && a.at (0) == wandered && a.own (0) == manual, "Explored about, it stays where it is put and never drifts back");
        a.stopped(); a.go (0.0); a.again(); a.go (2.0); b.go (2.0);
        check (a.at (0) == wandered && a.own (0) == manual, "And through STOP and RUN");
        const auto s0 = state (a); a.latch (0); const bool ret = a.own (0) == returning && a.said.endsWith ("RETURNING") && a.at (0) == wandered && apart (state (a), s0) == 0.0;
        a.go (0.05, 0.01); b.go (0.05, 0.01); const double first = std::abs (a.at (0) - wandered); double step = 0.0, last = a.at (0); double half = 0.0;
        for (int i = 0; i < 1790; ++i) { a.go (0.05); b.go (0.05); step = std::max (step, std::abs (a.at (0) - last)); last = a.at (0); if (i == 899) half = a.at (0); }
        const bool still = a.own (0) == returning; a.go (1.0); b.go (1.0);
        check (ret && first < 1.0e-5 && still && a.own (0) == itself && std::abs (a.at (0) - b.at (0)) < 1.0e-9 && std::abs (half - (wandered + b.at (0)) * 0.5) < 0.005 && step < 1.5e-3,
               "Let go, it comes back over its ninety seconds: from where it was heard (" + num (first) + "), half way after half, to where it would have been (" + num (std::abs (a.at (0) - b.at (0))) + "), no step more than " + num (step));
        for (const int c : { 2, 0, 3, 1 }) { a.go (7.0); b.go (7.0); a.latch (c); }
        double put[4]; for (int c = 0; c < 4; ++c) put[c] = a.at (c); a.go (600.0); b.go (600.0);
        bool all = true; for (int c = 0; c < 4; ++c) all = all && a.own (c) == manual && a.at (c) == put[c];
        for (const int c : { 1, 3, 0, 2 }) { a.latch (c); a.go (11.0); b.go (11.0); }
        a.go (120.0); b.go (120.0); double d = 0.0; bool free = true; for (int c = 0; c < 4; ++c) { d = std::max (d, std::abs (a.at (c) - b.at (c))); free = free && a.own (c) == itself; }
        check (all && free && d < 1.0 / 262144.0, "All four latched, ten minutes, let go in another order: every one is back on its own path (" + num (d) + ")");
    }
    // ---- taken again on the way back; a hand on the way back; with the hand's own way of returning still in it
    {
        Play a, b; for (auto* r : { &a, &b }) { drift (*r); r->run(); r->go (200.0); }
        for (int i = 0; i < 6; ++i) { a.now += 60; a.panel->turnClicks (0, -4, a.now); } a.go (20.0); b.go (20.0);
        const double p = a.at (0); const bool excursion = std::abs (p - b.at (0)) > 0.02; a.latch (0); const bool in = a.at (0) == p; a.go (200.0); b.go (200.0);
        check (excursion && in && a.at (0) == p, "Latched in the middle of an excursion that would have come back by itself: it stays, and nothing pulls at it later");
        a.latch (0); a.go (30.0); b.go (30.0); const double m = a.at (0); a.latch (0); const bool again = a.own (0) == manual && a.at (0) == m; a.go (100.0); b.go (100.0);
        check (again && a.at (0) == m, "Pressed and turned on the way back, it is latched where it is by then");
        a.latch (0); a.go (30.0); b.go (30.0); const double h = a.at (0); a.now += 800; a.panel->turnClicks (0, -1, a.now); const double h1 = a.at (0); a.go (0.05); b.go (0.05);
        const bool hand_ = a.own (0) == itself && std::abs (h1 - (h - 1.0 / 1024.0)) < 1.0e-6 && std::abs (a.at (0) - h1) < 1.0e-4; a.go (91.0); b.go (91.0);
        check (hand_ && std::abs (a.at (0) - b.at (0)) < 1.0e-9, "Turned on the way back, it is the hand's own way (AND IT RETURNS) from there");
    }
    // ---- a hand that takes it (TAKES IT), and the way out of that
    {
        Play a, b; auto t = way (Travel::once, 1.0, 1000.0, false); t.backOver = 20.0;
        for (auto* r : { &a, &b }) { r->s->travelSet (kFirst, t); r->run(); r->go (100.0); }
        for (int i = 0; i < 5; ++i) { a.now += 60; a.panel->turnClicks (0, 3, a.now); } const double p = a.at (0); a.go (50.0); b.go (50.0);
        const bool had = a.s->travelState (kFirst) == TravelRun::taken && a.at (0) == p; a.latch (0); const bool ret = a.own (0) == returning; a.go (21.0); b.go (21.0);
        check (had && ret && std::abs (a.at (0) - b.at (0)) < 1.0e-9, "A stack its hand has taken comes back to its time by the same gesture");
        a.panel->turnClicks (0, 3, a.now); a.stopped(); a.again();
        check (a.s->travelState (kFirst) == TravelRun::going, "And, left alone, sets off again with RUN, as it always did");
    }
    // ---- what went by meanwhile is not visited
    {
        bool never = true, back = true; double jump = 0.0, late = 0.0; bool wraps = false;
        for (const int mode : { (int) Travel::pendulum, (int) Travel::drift, (int) Travel::loop, (int) Travel::once })
        {
            Play a, b; auto t = way (mode, 1.0, 20.0, false, 0.0); t.backOver = 12.0; t.seed = 4;
            for (auto* r : { &a, &b }) { r->s->travelSet (kFirst, t); r->run(); r->go (9.0); }
            a.latch (0); const double p = a.at (0); a.go (57.0); b.go (57.0); a.latch (0);       // (let go six seconds before a leg's end: the end comes on the way back)
            if (mode == Travel::once) back = back && a.own (0) == returning;
            double last = a.at (0); never = never && last == p;
            for (int i = 0; i < 235; ++i) { a.go (0.05); b.go (0.05); const double v = a.at (0); jump = std::max (jump, std::abs (v - last)); last = v; }
            a.go (0.3); b.go (0.3); late = std::max (late, std::abs (a.at (0) - b.at (0))); back = back && a.own (0) == itself;
            if (mode == Travel::once) back = back && a.s->travelState (kFirst) == TravelRun::done && a.at (0) == 1.0;
            if (mode == Travel::loop) { last = a.at (0); for (int i = 0; i < 400; ++i) { a.go (0.05); b.go (0.05); wraps = wraps || a.at (0) < last - 0.9; last = a.at (0); } }
        }
        check (never && back && jump < 0.04 && late < 1.0e-6, "Over a pendulum's turn, a drift's post, a loop's jump and an end long past: no end is run to and nothing jumps (the most in a twentieth of a second " + num (jump) + ")");
        check (wraps, "And a loop, back on its own path, jumps where it is meant to");
        Play a; auto t = way (Travel::loop, 1.0, 20.0, false, 0.0); t.backOver = 12.0; a.s->travelSet (kFirst, t); a.run(); a.go (9.0); a.latch (0); a.go (19.3); a.latch (0);
        double last = a.at (0), most = 0.0; for (int i = 0; i < 260; ++i) { a.go (0.05); most = std::max (most, std::abs (a.at (0) - last)); last = a.at (0); }
        check (most < 0.26 && a.own (0) == itself, "A loop's jump in the last of the way back: caught up with in what time there is (" + num (most) + " at most)");
    }
    // ---- bars and time, the tempo, the network
    {
        Play r; auto t = way (Travel::once, 1.0, 200.0); t.backOver = 8.0; r.s->travelSet (kFirst, t); r.run(); r.go (20.0); r.latch (0); const double p = r.at (0);
        r.go (30.0); r.jump += 400.0; r.go (10.0); r.jump -= 777.0; r.go (10.0); const bool stood = r.at (0) == p; r.latch (0); r.go (7.0); r.jump += 31.0; r.go (0.05); const double q = r.at (0); r.jump += 0.0; r.go (12.0);
        const double want = 77.05 * Play::kBpm / 240.0 / 200.0 + 12.0 * Play::kBpm / 240.0 / 200.0;
        check (stood && r.own (0) == itself && std::abs (r.at (0) - want) < 2.0e-3 && std::abs (q - r.at (0)) < 0.2, "Moved to other bars by the network, latched and on the way back: it goes on from as far as it had come (" + num (r.at (0) - want) + ")");
        Play s; auto u = way (Travel::once, 1.0, 200.0); u.backOver = 8.0; s.s->travelSet (kFirst, u); s.run(); s.go (20.0); s.latch (0); s.stopped(); s.go (0.05); s.latch (0);
        const double h = s.at (0); s.sec += 5.0; s.tick(); const bool armed = s.own (0) == returning && s.at (0) == h; s.again(); s.go (16.0);
        check (armed && s.own (0) == itself, "Let go while the music is stopped, it waits, and comes back with RUN");
    }
    // ---- on from here
    {
        bool cont = true, there = true; double jump = 0.0; juce::String got;
        for (const int mode : { (int) Travel::once, (int) Travel::pendulum, (int) Travel::loop, (int) Travel::drift })
        {
            Play a, b; auto t = way (mode, 0.9, 20.0, false, 0.1, Travel::smooth); t.fromHere = true; t.seed = 5;
            for (auto* r : { &a, &b }) { r->s->turnSnapKnob (kFirst, 0.1f); r->s->travelSet (kFirst, t); r->run(); r->go (8.0); }
            a.latch (0); a.go (333.0); a.latch (0); a.go (6.0); b.go (6.0); cont = cont && std::abs (a.at (0) - b.at (0)) < 1.0e-9 && a.own (0) == itself;       // (not touched: as if nothing had been)
            a.latch (0); for (int i = 0; i < 9; ++i) { a.now += 50; a.panel->turnClicks (0, -3, a.now); } a.go (100.0); const double p = a.at (0); a.latch (0); a.go (0.05); b.go (0.05); cont = cont && std::abs (a.at (0) - p) < 2.0e-3;
            double last = a.at (0); for (int i = 0; i < 118; ++i) { a.go (0.05); b.go (0.05); jump = std::max (jump, std::abs (a.at (0) - last)); last = a.at (0); }
            const double e0 = std::abs (a.at (0) - b.at (0)); there = there && e0 < 4.0e-3; a.go (4.0); b.go (4.0); there = there && std::abs (a.at (0) - b.at (0)) < 1.0e-9; got << juce::String (e0, 5) << " ";
        }
        check (cont && there && jump < 0.03, "GOES ON FROM HERE: untouched, exactly as if it had not been stopped; moved, on from the hand to where the leg was going, there when it ends, then its own way (" + got.trim() + ")");
        // (let go with nothing left of a leg, and after a journey's end)
        Play a; auto t = way (Travel::pendulum, 1.0, 10.0, false, 0.0); t.fromHere = true; a.s->travelSet (kFirst, t); a.run(); a.go (9.99, 0.01); a.latch (0); a.s->turnSnapKnob (kFirst, 0.4f); const double p = a.at (0); a.latch (0);
        double last = p, most = 0.0; for (int i = 0; i < 300; ++i) { a.go (0.05); most = std::max (most, std::abs (a.at (0) - last)); last = a.at (0); }
        Play c; auto o = way (Travel::once, 0.8, 5.0, false); o.fromHere = true; o.backOver = 4.0; c.s->travelSet (kFirst, o); c.run(); c.go (6.0); c.latch (0); c.s->turnSnapKnob (kFirst, 0.2f); c.latch (0); double cm = 0.0, cl = c.at (0); for (int i = 0; i < 90; ++i) { c.go (0.05); cm = std::max (cm, std::abs (c.at (0) - cl)); cl = c.at (0); }
        check (std::abs (p - 0.4) < 1.0e-6 && most < 0.02 && cm < 0.03 && c.at (0) == 0.8 && c.s->travelState (kFirst) == TravelRun::done, "With next to nothing of a leg left, or after the end of it all, it still goes and never leaps (" + num (most) + ", " + num (cm) + ")");
    }
    // ---- other hands on the module
    {
        Play r; drift (r); r.run(); r.go (30.0); r.latch (0); const double p = r.at (0); auto& s = *r.s;
        auto t = s.knobs[(size_t) kFirst].travel; t.curve = Travel::smooth; s.travelSet (kFirst, t); t.backOver = 12.0; s.travelSet (kFirst, t); t.fromHere = true; s.travelSet (kFirst, t); s.moduleRename (s.moduleIndex(), "ANOTHER NAME"); r.go (5.0);
        check (r.own (0) == manual && r.at (0) == p, "Its curve, its length back and the module's name changed: still latched");
        const auto written = juce::JSON::toString (s.knobVar (s.knobs[(size_t) kFirst]));
        check (! written.contains ("manual") && ! written.contains ("latch"), "Nothing of a latch is written into the module");
        r.panel->knob (1, true, r.now); s.moduleNew ("EMPTY"); r.now += 60; r.panel->knob (1, false, r.now); r.go (1.0);
        check (r.own (0) == itself && r.panel->mode (1) == MiniPanel::stack && ! r.panel->waits (1), "Another module: no latch, and the press that was down does nothing to it");
        Travel x = way (Travel::once, 1.0, 64.0); check (! juce::JSON::toString (x.toVar()).contains ("resume") && ! juce::JSON::toString (x.toVar()).contains ("return_over"), "The usual ways are not written at all");
        x.fromHere = true; x.backOver = 3.5; const auto y = Travel::fromVar (juce::JSON::parse (juce::JSON::toString (x.toVar()))); check (y.fromHere && y.backOver == 3.5 && y.hand == Travel::take && ! Travel::fromVar (juce::JSON::parse ("{\"mode\":\"once\"}")).fromHere, "resume_policy and the length back are read as they were written, whatever the hand does");
    }
    // ---- the rehearsal: Gravity and Memory taken, Geometry and Matter going on, the faders played
    {
        Play a, b; for (auto* r : { &a, &b }) { drift (*r); r->run(); r->go (7200.0, 0.25); }
        a.latch (0); a.latch (1); const double g = a.at (0), m = a.at (1); double most = 0.0;
        for (int i = 0; i < 120; ++i) for (auto* r : { &a, &b }) { r->go (1.0); for (int c = 0; c < 4; ++c) r->panel->fader (c, 0.5f + 0.5f * std::sin ((float) i * 0.1f * (float) (c + 1))); }
        const bool held = a.at (0) == g && a.at (1) == m; for (const int c : { 2, 3 }) most = std::max (most, std::abs (a.at (c) - b.at (c)));
        a.latch (0); a.go (89.0); b.go (89.0); const bool g89 = a.own (0) == returning; a.go (1.2); b.go (1.2); const bool g90 = a.own (0) == itself && std::abs (a.at (0) - b.at (0)) < 1.0e-9 && a.own (1) == manual && a.at (1) == m;
        a.latch (1); a.go (63.0); b.go (63.0); const bool m63 = a.own (1) == returning; a.go (1.2); b.go (1.2); const bool m64 = a.own (1) == itself && std::abs (a.at (1) - b.at (1)) < 1.0e-9;
        check (std::abs (b.at (0) - 0.47) < 0.05 && held && most < 1.0e-6 && g89 && g90 && m63 && m64, "Two hours into four at 132: two held and two going on, the faders played; the first back in ninety seconds with the second still in the hand, and then that in sixty-four");
    }
    std::printf (bad == 0 ? "TAKING OVER: ALL CHECKS PASSED\n" : "TAKING OVER: %d FAILED\n", bad);
    return bad;
}
