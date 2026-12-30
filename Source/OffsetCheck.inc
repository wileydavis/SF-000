// (StackCheck.cpp) What a hand adds to a parameter in PARAMETER, and keeps, whatever the stacks, their travels and the macros do.
// Every one is held against the same set, played the same way, with nothing added.
struct Two
{
    Play a, b;                                              // (a has the hand on it)
    explicit Two (bool together, bool travel = false)
    {
        for (auto* r : { &a, &b })
        {
            r->s->trimClockForTests = 1000.0;
            r->s->setStacksTogether (together);
            if (travel) drift (*r);
            r->run();
        }
    }
    template <typename F> void both (F f) { f (a); f (b); }
    void mode (int c, int m)        { for (int i = 0; i < 4 && (int) a.panel->mode (c) != m; ++i) { a.panel->knob (c, true, a.now); a.now += 40; a.panel->knob (c, false, a.now); a.now += 900; } }
    void param (int c, int p)       { mode (c, MiniPanel::parameter); for (int i = 0; i < 12 && a.panel->param (c) != p; ++i) { a.panel->key (c, true, a.now); a.now += 40; a.panel->key (c, false, a.now); a.now += 400; } }
    void tap (int c, int ms = 40)   { a.panel->knob (c, true, a.now); a.now += (juce::uint32) ms; a.panel->knob (c, false, a.now); }
    void twice (int c, int gap = 120) { tap (c); a.now += (juce::uint32) gap; tap (c); }
    void ease (double ms)           { a.s->trimClockForTests += ms; a.s->trimTick(); }
    double by (int ctl)             { return (double) a.e.target (ctl) - (double) b.e.target (ctl); }
    // the most that anything is off from the same set with nothing added, one control's share of "add" aside
    double off (int ctl = -1, double add = 0.0, int ctl2 = -1, double add2 = 0.0)
    {
        double most = 0.0;
        for (int i = 0; i < kMorphEnd; ++i) if (a.e.control (i).morph && a.e.control (i).used)
            most = std::max (most, std::abs ((double) a.e.target (i) - juce::jlimit (0.0, 1.0, (double) b.e.target (i) + (i == ctl ? add : i == ctl2 ? add2 : 0.0))));
        return most;
    }
};

int offsetCheck()
{
    int bad = 0;
    auto check = [&bad] (bool ok, const juce::String& what) { std::printf ("  %s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); std::fflush (stdout); if (! ok) ++bad; };
    auto num = [] (double v) { return juce::String (v, 6); };
    constexpr double near_ = 1.0e-4;
    const int k2 = kFirst + 1;
    auto macro = [] (Play& r, int k, int ctl, float amount) { auto& kn = r.s->knobs[(size_t) k]; kn.links = { { ctl, amount } }; kn.cfg.clear(); kn.depth = 1.0f; };

    // ---- the table: what is authored, what a macro adds, what the hand adds
    {
        Two t (false); t.param (2, 3); const int c = t.a.panel->control (2); auto& s = *t.a.s;
        const bool cutoff = t.a.panel->detail (2) == "CUTOFF"; macro (t.a, 1, c, 0.10f); s.turnSnapKnob (1, 0.0f);
        s.userSet (c, 0.2f); t.a.panel->turn (2, 0.15f, t.a.now); const float r1 = t.a.e.target (c);
        // (the scene moved under it, as a stack does it: a snapshot with the knob at that place, travelled to)
        auto author = [&] (float v) { Two q (false); (void) q; Snapshot sn = s.capture (true); sn.values.assign (sn.values.size(), -1.0f); sn.values[(size_t) c] = v; sn.id = 9000000 + (juce::int64) (v * 1000.0f); sn.hasPlayed = false; if (s.findSnap (sn.id) == nullptr) s.library.push_back (sn);
                                      auto& kn = s.knobs[(size_t) kFirst]; kn.clearSnaps(); kn.add (sn.id); kn.travel = Travel(); s.turnSnapKnob (kFirst, 0.0f); s.turnSnapKnob (kFirst, 1.0f); };
        author (0.4f); const float r2 = t.a.e.target (c);
        // (one by one, a stack brings a knob to where its snapshot has it with the macros' share in it: so the fader comes up after)
        s.turnSnapKnob (1, 1.0f); const float r3 = t.a.e.target (c); s.turnSnapKnob (1, 0.0f);
        author (0.9f); s.turnSnapKnob (1, 1.0f); const float r4 = t.a.e.target (c); s.turnSnapKnob (1, 0.0f);
        author (0.4f); s.turnSnapKnob (1, 1.0f); const float r5 = t.a.e.target (c);
        const bool ok = std::abs (r1 - 0.35f) < near_ && std::abs (r2 - 0.55f) < near_ && std::abs (r3 - 0.65f) < near_ && std::abs (r4 - 1.0f) < near_ && std::abs (r5 - 0.65f) < near_;
        check (cutoff && ok, "20 and 15 by hand is " + num (r1) + "; 40, " + num (r2) + "; and 10 from a macro, " + num (r3) + "; 90, " + num (r4) + "; and 40 again, " + num (r5));
    }
    // ---- sweeps, one by one and together, up and down, a plain parameter and the four of a track
    for (const bool together : { false, true })
    {
        double most = 0.0; int n = 0; juce::Random rnd (7);
        for (int p = 0; p < 11; ++p) for (const float by : { 0.15f, -0.12f })
        {
            Two t (together); t.both ([&] (Play& r) { r.s->turnSnapKnob (kFirst, 0.4f); r.s->turnSnapKnob (k2, 0.3f); });
            t.param (2, p); const int c = t.a.panel->control (2); const double was = t.a.e.target (c);
            const float goes = was + by > 0.98 || was + by < 0.02 ? -by : by;
            t.a.panel->turn (2, goes, t.a.now); most = std::max (most, t.off (c, goes)); t.mode (2, MiniPanel::stack);
            for (int i = 0; i < 60; ++i) { const int k = kFirst + rnd.nextInt (4); const float v = i % 9 == 0 ? 0.0f : i % 7 == 0 ? 1.0f : rnd.nextFloat(); t.both ([&] (Play& r) { r.s->turnSnapKnob (k, v); }); most = std::max (most, t.off (c, goes)); ++n; }
            for (int k = kFirst; k < kFirst + 4; ++k) t.both ([&] (Play& r) { r.s->turnSnapKnob (k, 0.0f); });
            most = std::max (most, t.off (c, goes));
        }
        check (most < near_, juce::String (together ? "Stacks together: " : "Stacks one by one: ") + "the eleven raised and lowered, " + juce::String (n) + " turns of four stacks, to nothing and back: always the same curve and what was added, once (off by " + num (most) + " at most)");
    }
    // ---- travels by themselves, taken over and let go
    for (const bool together : { false, true })
    {
        Two t (together, true); t.both ([] (Play& r) { r.go (5.0); }); t.param (2, 3); const int c = t.a.panel->control (2);
        const double was = t.a.e.target (c); const float by = was > 0.5 ? -0.15f : 0.15f; t.a.panel->turn (2, by, t.a.now); t.mode (2, MiniPanel::stack);
        t.b.now = t.a.now; double most = t.off (c, by);
        for (int i = 0; i < 10000; ++i)
        {
            t.both ([] (Play& r) { r.go (0.05); });
            if (i == 2500 || i == 4000) t.both ([] (Play& r) { r.latch (0); });
            if (i % 250 == 0) most = std::max (most, t.off (c, by));
        }
        most = std::max (most, t.off (c, by));
        const bool taken = t.a.own (0) == t.b.own (0);
        check (taken && most < near_, juce::String (together ? "Together: " : "One by one: ") + "ten thousand looks of four travels, one of them taken over and let go in between: no drift (" + num (most) + ")");
    }
    // ---- the two ends
    {
        double worst = 0.0; bool kept = true;
        for (const bool top : { true, false })
        {
            Two t (false); t.param (2, 3); const int c = t.a.panel->control (2); const float w = top ? 1.0f : -1.0f;
            t.both ([&] (Play& r) { r.s->userSet (c, 0.5f + 0.45f * w); macro (r, 1, c, 0.3f * w); });
            t.a.panel->turn (2, 0.02f * w, t.a.now);
            t.both ([] (Play& r) { r.s->turnSnapKnob (1, 1.0f); }); const float end = t.a.e.target (c);
            for (int i = 0; i < 20; ++i) t.a.panel->turn (2, 0.1f * w, t.a.now);                   // (further out: nothing)
            kept = kept && end == (top ? 1.0f : 0.0f) && std::abs (t.a.s->handTrim (c) - 0.02 * w) < 1.0e-6;
            t.both ([] (Play& r) { r.s->turnSnapKnob (1, 0.0f); }); worst = std::max (worst, std::abs (t.by (c) - 0.02 * w));
            t.both ([] (Play& r) { r.s->turnSnapKnob (1, 1.0f); });
            t.a.panel->turn (2, -0.05f * w, t.a.now); worst = std::max (worst, std::abs (t.a.e.target (c) - (0.5 + 0.45 * w)));      // (inward: at once)
            t.a.panel->turn (2, 0.5f * w, t.a.now); worst = std::max (worst, std::abs ((double) t.a.e.target (c) - (top ? 1.0 : 0.0)));
        }
        check (kept && worst < near_, "At either end: carried past it by a macro, what was added is kept; turned further out twenty times, nothing is stored up; turned back in, it moves at once (" + num (worst) + ")");
    }
    // ---- one parameter from another, one track from another; a filter that goes both ways
    {
        Two t (true, true); t.both ([] (Play& r) { r.go (3.0); });
        t.param (2, 3); const int c3 = t.a.panel->control (2); t.param (2, 2); const int f3 = t.a.panel->control (2); const bool both = t.a.e.control (f3).kind == Kind::Bipolar;
        const float bf = t.a.e.target (f3) > 0.5f ? -0.2f : 0.2f; t.a.panel->turn (2, bf, t.a.now);
        t.param (2, 3); const float bc = t.a.e.target (c3) > 0.5f ? -0.1f : 0.1f; t.a.panel->turn (2, bc, t.a.now);
        t.param (3, 3); const int c4 = t.a.panel->control (3); const float b4 = t.a.e.target (c4) > 0.5f ? -0.17f : 0.17f; t.a.panel->turn (3, b4, t.a.now);
        t.b.now = t.a.now; t.both ([] (Play& r) { r.go (4.0); });
        const bool three = std::abs (t.by (c3) - bc) < near_ && std::abs (t.by (f3) - bf) < near_ && std::abs (t.by (c4) - b4) < near_;
        const juce::String lit = t.a.panel->shows (2);
        // ---- two presses: that one back, over eighty thousandths of a second, everything still going
        t.twice (2); const bool stays = t.a.panel->mode (2) == MiniPanel::parameter && t.a.panel->param (2) == 3; double last = std::abs (bc), jump = 0.0; bool down = true;
        for (int i = 0; i < 9; ++i) { t.ease (10.0); t.b.now = t.a.now; t.both ([] (Play& r) { r.go (0.01, 0.01); }); const double now = std::abs (t.by (c3)); down = down && now <= last + 1.0e-6; jump = std::max (jump, last - now); last = now; }
        const bool gone = t.a.s->handTrim (c3) == 0.0 && t.a.s->handTrims() == 2; t.both ([] (Play& r) { r.go (2.0); });
        check (both && three && lit == "CUT " + juce::String (bc > 0 ? "+10" : "-10"), "Three of them on two tracks, a filter that goes both ways among them: each its own (" + lit + ")");
        check (stays && down && gone && jump < 0.03 && t.off (f3, bf, c4, b4) < near_, "Pressed twice in PARAMETER: that one eases back in 80 ms while the stacks travel, the largest step " + num (jump) + ", it is still in PARAMETER, and the others are as they were (" + num (t.off (f3, bf, c4, b4)) + ")");
    }
    // ---- the gesture, and what it is not
    {
        Two t (false); t.param (2, 3); const int c = t.a.panel->control (2); auto& p = *t.a.panel; auto& s = *t.a.s;
        auto add = [&] { t.a.now += 900; t.ease (200.0); t.param (2, 3); t.a.now += 900; if (s.handTrim (c) == 0.0) p.turn (2, t.a.e.target (c) > 0.5f ? -0.1f : 0.1f, t.a.now); t.a.now += 900; };
        auto has = [&] { t.ease (200.0); return s.handTrim (c) != 0.0; };
        add(); t.tap (2); const bool once = p.mode (2) == MiniPanel::stack; t.a.now += 281; t.tap (2); const bool slow = p.mode (2) == MiniPanel::level && has();
        add(); t.tap (2, 440); t.a.now += 100; const bool longTap = p.mode (2) == MiniPanel::stack && has();
        add(); t.tap (2); t.a.now += 280; t.tap (2); const bool edge = p.mode (2) == MiniPanel::parameter && ! has();
        check (once && slow && longTap && edge, "One press is the next mode at once; two with 280 ms between are the way back, with 281 two modes on (" + juce::String ((int) once) + juce::String ((int) slow) + juce::String ((int) longTap) + juce::String ((int) edge) + ")");
        add(); t.tap (2); t.a.now += 100; p.knob (2, true, t.a.now); t.a.now += 500; p.tick (t.a.now); p.knob (2, false, t.a.now); const bool held = (p.waits (2) || p.muted (2)) && has() && p.mode (2) == MiniPanel::stack;
        t.tap (2); t.a.now += 900; p.tick (t.a.now); const bool back = ! p.muted (2) && ! p.waits (2) && has();
        add(); t.tap (2); t.a.now += 60; p.turnClicks (2, 1, t.a.now); t.a.now += 60; t.tap (2); const bool turned = p.mode (2) == MiniPanel::level && has();
        add(); t.tap (2); t.a.now += 30; p.key (2, true, t.a.now); t.a.now += 40; p.key (2, false, t.a.now); t.a.now += 30; t.tap (2); const bool keyed = p.mode (2) == MiniPanel::level && has();
        add(); t.tap (2); t.a.now += 60; p.knob (2, true, t.a.now); p.leave (2); t.a.now += 60; const bool left = p.mode (2) == MiniPanel::stack && has();
        add(); t.tap (2); t.a.now += 60; p.fader (1, 0.4f); t.a.now += 60; t.tap (2); const bool faded = p.mode (2) == MiniPanel::parameter && ! has(); p.fader (1, 0.0f);
        check (held && back && turned && keyed && left && faded, "The second one held is the mute, and a press brings the track back; a turn or a key between them, or a mouse that moved, and it is not a pair; a fader moved meanwhile is no matter (" + juce::String ((int) held) + juce::String ((int) back) + juce::String ((int) turned) + juce::String ((int) keyed) + juce::String ((int) left) + juce::String ((int) faded) + ")");
        add(); t.mode (2, MiniPanel::stack); t.twice (2); const bool stackTwice = p.mode (2) == MiniPanel::parameter && has();
        t.mode (2, MiniPanel::level); t.a.now += 900; t.twice (2); const bool levelTwice = p.mode (2) == MiniPanel::stack && has();
        for (int i = 0; i < 40; ++i) { t.tap (2); t.a.now += 900; } add(); const double one = s.handTrim (c); const bool same = std::abs (std::abs (one) - 0.1) < 1.0e-6;
        s.handTrimBack (c); t.ease (1.0); s.trimTick(); t.tap (3); s.trimClockForTests += 200.0; s.trimTick(); t.param (2, 0); t.twice (2); const bool none = p.mode (2) == MiniPanel::level;
        check (stackTwice && levelTwice && same && none, "Two presses begun in STACK or LEVEL, or with nothing added, are two modes on; and forty presses round the modes add nothing");
        add(); const double full = s.handTrim (c); t.twice (2); t.ease (40.0); const double half = s.handTrim (c); p.turn (2, half > 0 ? 0.03f : -0.03f, t.a.now); t.ease (300.0);
        check (std::abs (half) < std::abs (full) * 0.6 && std::abs (half) > std::abs (full) * 0.4 && std::abs (std::abs (s.handTrim (c)) - std::abs (half) - 0.03) < 1.0e-6, "Turned while it eases back, it stops there and is the hand's again");
        // (a latch in the second press)
        Two q (false, true); q.both ([] (Play& r) { r.go (2.0); }); q.param (0, 2); const int qc = q.a.panel->control (0); q.a.panel->turn (0, q.a.e.target (qc) > 0.5f ? -0.1f : 0.1f, q.a.now); q.tap (0); q.a.now += 100; q.a.latch (0);
        check (q.a.own (0) == TravelRun::manual && q.a.s->handTrim (qc) != 0.0 && ! q.a.s->handTrimEases (qc) && q.a.panel->mode (0) == MiniPanel::stack, "Pressed and turned just after, a stack is taken over as ever, and nothing goes back");
    }
    // ---- macros in their banks, mute, stop and start
    {
        Two t (true); t.param (2, 3); const int c = t.a.panel->control (2); t.both ([&] (Play& r) { macro (r, 2, c, 0.12f); r.s->userSet (c, 0.4f); });
        t.a.panel->turn (2, 0.15f, t.a.now); double most = t.off (c, 0.15);
        t.both ([&] (Play& r) { r.s->turnSnapKnob (2, 0.8f); }); most = std::max (most, t.off (c, 0.15));
        t.both ([&] (Play& r) { (void) r.s->macroNext (2); }); most = std::max (most, t.off (c, 0.15)); const bool parked = std::abs (t.b.e.target (c) - 0.496f) < 0.2f;
        t.both ([&] (Play& r) { r.s->turnSnapKnob (2, 0.5f); r.s->turnSnapKnob (kFirst, 0.6f); }); most = std::max (most, t.off (c, 0.15));
        t.both ([&] (Play& r) { r.s->userSet (MiniPanel::muteOf (2), 1.0f); r.stopped(); r.s->turnSnapKnob (kFirst, 0.2f); }); most = std::max (most, t.off (c, 0.15));
        t.a.panel->turn (2, -0.05f, t.a.now); most = std::max (most, t.off (c, 0.10));
        t.both ([&] (Play& r) { r.s->userSet (MiniPanel::muteOf (2), 0.0f); r.again(); r.s->turnSnapKnob (kFirst, 0.0f); }); most = std::max (most, t.off (c, 0.10));
        check (parked && most < near_, "Through a macro parked in its bank, a mute, a stop, a turn while it is stopped, a start and the stack at nothing: the same (" + num (most) + ")");
    }
    // ---- another instrument in the lane, and the first one back
    {
        Two t (false); const int l = mini::laneAt (2); t.param (2, 3); const int c = t.a.panel->control (2); t.param (2, 2); const int f = t.a.panel->control (2);
        t.both ([&] (Play& r) { r.s->userSet (c, 0.4f); r.s->userSet (f, 0.5f); });
        t.a.panel->turn (2, 0.1f, t.a.now); t.param (2, 3); t.a.panel->turn (2, 0.2f, t.a.now); const juce::String was = t.a.panel->detail (2);
        float model = 0.0f, other = 0.0f; for (auto& sp : t.a.e.setupParams ({ 0, l, 0 })) if (sp.id == "model") model = sp.value;
        juce::String is = was; for (int i = 0; i <= 40 && (is == was || is.isEmpty()); ++i) { other = (float) i / 40.0f; t.both ([&] (Play& r) { r.s->setupByHand ({ 0, l, 0 }, "model", other); }); is = t.a.panel->detail (2); }
        const double there = t.off (f, 0.1); t.both ([&] (Play& r) { r.s->turnSnapKnob (kFirst, 0.5f); r.s->turnSnapKnob (kFirst, 0.0f); }); const double after = t.off (f, 0.1); const bool clean = t.a.panel->added (2) == 0.0;
        t.both ([&] (Play& r) { r.s->setupByHand ({ 0, l, 0 }, "model", model); }); const double home = t.off (f, 0.1, t.a.panel->control (2), 0.2);
        check (was == "CUTOFF" && is.isNotEmpty() && is != was && there < near_ && after < near_ && clean && home < near_, was + " raised, then an instrument with " + is + " there: that is not touched, FILTER keeps its own, and " + was + " has its again when it is back (" + num (std::max ({ there, after, home })) + ")");
    }
    // ---- what is written down, and what ends it
    {
        Two t (true); t.param (2, 3); const int c = t.a.panel->control (2); auto& s = *t.a.s; t.both ([] (Play& r) { r.s->turnSnapKnob (kFirst, 0.3f); });
        auto said = [] (Play& r) { auto v = r.s->stateVar(); return juce::JSON::toString (v.getProperty ("base", juce::var()).getProperty ("values", v.getProperty ("base", juce::var()))) ; };
        auto strip = [] (juce::String x) { juce::StringArray o; for (auto& line : juce::StringArray::fromLines (x)) if (! line.contains ("\"id\"") && ! line.contains ("\"time\"") && ! line.contains ("\"uid\"")) o.add (line); return o.joinIntoString ("\n"); };
        const auto before = strip (said (t.a)); std::vector<std::vector<float>> snaps; for (auto& x : s.library) snaps.push_back (x.values);
        const auto knobs = juce::JSON::toString (s.moduleKnobsNow());
        t.a.panel->turn (2, t.a.e.target (c) > 0.5f ? -0.15f : 0.15f, t.a.now); const double by = s.handTrim (c);
        const bool scene = before == strip (said (t.a)) && before.isNotEmpty(); bool kept = knobs == juce::JSON::toString (s.moduleKnobsNow());
        for (size_t i = 0; i < snaps.size(); ++i) kept = kept && snaps[i] == s.library[i].values;
        t.both ([] (Play& r) { r.s->turnSnapKnob (kFirst, 0.7f); r.s->turnSnapKnob (kFirst, 0.0f); });
        check (scene && kept && t.off (c, by) < near_, "The set as it is saved, the module and every snapshot are the same with it as without");
        // (a snapshot taken by hand is what is heard; recalled, it is that again and not more)
        const double heard = t.a.e.target (c); const auto id = s.take(); s.recall (id); const double again = t.a.e.target (c); const bool still = std::abs (s.handTrim (c) - by) < 1.0e-9;
        s.handTrimBack (c); t.ease (100.0); const double under = std::abs (t.a.e.target (c) - t.b.e.target (c));
        check (std::abs (heard - again) < near_ && still && under < near_, "A snapshot taken with it is what was heard, recalled it is the same, and put back afterwards the scene under it is there (" + num (under) + ")");
        t.a.panel->turn (2, 0.05f * (by > 0 ? 1.0f : -1.0f), t.a.now); const int n = s.handTrims();
        const bool no = ! s.moduleLoad (s.moduleIndex()) && ! s.moduleLoad (99) && s.handTrims() == n && n == 1;
        t.a.panel->knob (2, true, t.a.now); t.a.now += 40; t.a.panel->knob (2, false, t.a.now);
        const int home = s.moduleIndex(); t.both ([] (Play& r) { r.s->moduleNew ("EMPTY"); }); const bool cleared = s.handTrims() == 0 && t.off() < near_;
        t.a.now += 60; t.a.panel->knob (2, true, t.a.now); t.a.now += 40; t.a.panel->knob (2, false, t.a.now); const bool noPair = t.a.panel->mode (2) == MiniPanel::level;
        s.moduleLoad (home); check (no && cleared && noPair && s.handTrims() == 0, "A module that does not load leaves it; one that does ends it, takes none of it along, and ends a pair of presses begun before");
        t.param (2, 3); t.a.panel->turn (2, 0.1f, t.a.now); t.a.panel->turn (2, -0.25f, t.a.now); s.takeStateForRead (s.stateVar()); check (s.handTrims() == 0, "A session read in ends it");
    }
    // ---- a knob put to a place on its own page is there, and nothing is on top of it
    {
        Two t (true); t.param (2, 3); const int c = t.a.panel->control (2); t.a.panel->turn (2, 0.1f, t.a.now); t.both ([&] (Play& r) { r.s->userSet (c, 0.5f); });
        const bool there = std::abs (t.a.e.target (c) - 0.5f) < 1.0e-6f && t.a.s->handTrim (c) == 0.0; t.both ([] (Play& r) { r.s->turnSnapKnob (kFirst, 0.5f); });
        check (there && t.off() < near_, "A knob put to a place on a page of its own is at that place, and what was added is in it");
    }
    std::printf (bad == 0 ? "OFFSETS: ALL CHECKS PASSED\n" : "OFFSETS: %d FAILED\n", bad);
    return bad;
}

// The same on a module's own file, played: --offsetcheck FILE.sf000
int offsetPlay (const juce::File& f)
{
    struct Side { Engine e; std::unique_ptr<Session> s; std::unique_ptr<MiniPanel> p; juce::AudioBuffer<float> b { 2, 128 }; double owed = 0.0, ms = 0.0, sound = 0.0; int ticks = 0; };
    Side a, c; juce::uint32 now = 100000; int bad = 0;
    for (auto* r : { &a, &c })
    {
        r->e.prepare (48000.0, 128); r->s = std::make_unique<Session> (r->e, false); r->s->trimClockForTests = 1000.0;
        juce::File assets; juce::String why; const auto bundle = Session::exchangeReadFile (f, assets, why); auto* o = new juce::DynamicObject(); const juce::var options (o); o->setProperty ("onConflict", "copy");
        const auto got = bundle.isObject() ? r->s->exchangeImport (bundle, assets, options) : juce::var(); if (assets.getFileName().startsWith ("sf000-exchange-")) assets.deleteRecursively();
        if (! (bool) got.getProperty ("applied", false)) { std::printf ("It cannot be read: %s\n", why.toRawUTF8()); return 2; }
        r->s->moduleLoad ((int) r->s->modules.size() - 1); r->p = std::make_unique<MiniPanel> (*r->s); r->e.setRunning (true);
    }
    auto both = [&] (auto fn) { fn (a); fn (c); };
    auto play = [&] (double secs) { for (int i = 0, n = juce::roundToInt (secs * 375.0); i < n; ++i) both ([] (Side& r) { r.b.clear(); double t = threadMs(); r.e.render (r.b); r.sound += threadMs() - t; r.owed += 0.128 / 48.0; if (r.owed >= 0.01) { r.owed -= 0.01; t = threadMs(); r.s->travelTick(); r.ms += threadMs() - t; ++r.ticks; } }); now += (juce::uint32) juce::roundToInt (secs * 1000.0); };
    auto knob = [&] (const juce::String& name) { for (int k = 0; k < 16; ++k) if (a.s->knobs[(size_t) k].name.containsIgnoreCase (name)) return k; return -1; };
    auto to = [&] (const juce::String& name, float v) { if (const int k = knob (name); k >= 0) both ([&] (Side& r) { r.s->turnSnapKnob (k, v); }); return knob (name) >= 0; };
    auto on = [&] (int col, int par) { auto& p = *a.p; while (p.mode (col) != MiniPanel::parameter) { p.knob (col, true, now); now += 40; p.knob (col, false, now); now += 900; } while (p.param (col) != par) { p.key (col, true, now); now += 40; p.key (col, false, now); now += 400; } return p.control (col); };
    auto off = [&] (int ctl, double add) { double m = 0.0; for (int i = 0; i < kMorphEnd; ++i) if (a.e.control (i).morph && a.e.control (i).used) m = std::max (m, std::abs (a.e.target (i) - juce::jlimit (0.0, 1.0, (double) c.e.target (i) + (i == ctl ? add : 0.0)))); return m; };
    auto back = [&] (int col, int ctl, const juce::String& moves) { auto& p = *a.p; for (int i = 0; i < 2; ++i) { p.knob (col, true, now); now += 40; p.knob (col, false, now); now += 120; } double last = std::abs ((double) a.e.target (ctl) - c.e.target (ctl)), step = 0.0; for (int i = 0; i < 10; ++i) { to (moves, 0.30f + 0.02f * (float) i); a.s->trimClockForTests += 10.0; a.s->trimTick(); play (0.01); const double d = std::abs ((double) a.e.target (ctl) - c.e.target (ctl)); step = std::max (step, last - d); last = d; } return std::pair<double, double> (step, last); };
    std::printf ("%s\n", a.s->moduleName().toRawUTF8()); juce::StringArray names; for (auto& k : a.s->knobs) if (k.name.isNotEmpty()) names.add (k.name); std::printf ("  %s\n", names.joinIntoString (", ").toRawUTF8());
    play (2.0); const bool r1 = to ("ROLL", 0.75f), w1 = to ("WEIGHT", 0.84f), f1 = to ("FLUX", 0.30f);
    const int bass = on (2, 3); const float up = a.e.target (bass) < 0.8f ? 0.15f : -0.15f; const juce::String what = a.p->says (2); a.p->turn (2, up, now); double most = off (bass, up);
    for (int i = 0; i <= 60; ++i) { to ("GRAIN", 0.25f + 0.75f * (1.0f - std::abs ((float) i - 30.0f) / 30.0f)); play (0.05); most = std::max (most, off (bass, up)); }
    const auto e1 = back (2, bass, "FLUX"); play (0.5); const double after = off (-1, 0.0);
    std::printf ("  %s  ROLL %s, WEIGHT %s, FLUX %s; track 3 %s %+.2f through GRAIN and back: off by %.7f; back while FLUX moves, the largest step %.4f, then off by %.7f\n", most < 1.0e-4 && after < 1.0e-4 ? "ok  " : "FAIL", r1 ? "0.75" : "none", w1 ? "0.84" : "none", f1 ? "0.30" : "none", what.toRawUTF8(), up, most, e1.first, after); bad += ! (most < 1.0e-4 && after < 1.0e-4);
    const int field = knob ("FIELD"); const int lead = on (3, 3); const float by = a.e.target (lead) < 0.7f ? 0.12f : -0.12f; a.p->turn (3, by, now); most = 0.0; const double was = field >= 0 ? a.s->stackAt (field) : 0.0;
    for (int i = 0; i < 80; ++i) { play (0.25); most = std::max (most, off (lead, by)); }
    const double moved = field >= 0 ? std::abs (a.s->stackAt (field) - was) : 0.0; const auto e2 = back (3, lead, "FLUX"); play (0.5); const double after2 = off (-1, 0.0);
    std::printf ("  %s  Track 4 %s %+.2f while FIELD travels by itself (by %.4f): off by %.7f; back, the largest step %.4f, then off by %.7f\n", most < 1.0e-4 && after2 < 1.0e-4 ? "ok  " : "FAIL", a.p->says (3).toRawUTF8(), by, moved, most, e2.first, after2); bad += ! (most < 1.0e-4 && after2 < 1.0e-4);
    if (knob ("SPACE") >= 0)
    {
        const int hats = on (1, 10), kick = a.s->handDest (mini::laneAt (0), 10); const float less = a.e.target (hats) > 0.3f ? -0.2f : 0.2f; a.p->turn (1, less, now); most = 0.0; const float dry = a.e.target (kick); double wet = 0.0;
        for (int i = 0; i <= 40; ++i) { to ("SPACE", 1.0f - std::abs ((float) i - 20.0f) / 20.0f); play (0.05); most = std::max (most, off (hats, less)); wet = std::max (wet, (double) std::abs (a.e.target (kick) - c.e.target (kick))); }
        const auto e3 = back (1, hats, "FLUX"); play (0.5); const double after3 = off (-1, 0.0); const bool ok = most < 1.0e-4 && wet < 1.0e-6 && after3 < 1.0e-4; bad += ! ok;
        std::printf ("  %s  Track 2 SND B %+.2f while SPACE is swept: off by %.7f, the kick's send as it would be without (%.2f as it began); back, the largest step %.4f, then off by %.7f\n", ok ? "ok  " : "FAIL", less, most, dry, e3.first, after3);
    }
    // what it costs: every one of them on, too small to be heard, against none
    for (int col = 0; col < 4; ++col) for (int par = 0; par < 11; ++par) { const int i = on (col, par); a.s->handTurn (i, a.s->handAt (i) > 0.5f ? -0.0005f : 0.0005f); }
    both ([] (Side& r) { r.ms = r.sound = 0.0; r.ticks = 0; }); play (20.0);
    std::printf ("  %d on: sound %.2f %% against %.2f %% of the time there is; a look of the travels %.4f ms against %.4f\n", a.s->handTrims(), a.sound / 200.0, c.sound / 200.0, a.ms / std::max (1, a.ticks), c.ms / std::max (1, c.ticks));
    std::printf (bad == 0 ? "OFFSETS ON A MODULE: ALL CHECKS PASSED\n" : "OFFSETS ON A MODULE: %d FAILED\n", bad); return bad;
}
