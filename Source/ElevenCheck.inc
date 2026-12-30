// (StackCheck.cpp) The eleven parameters of PARAMETER: which they are on each instrument, what a tap of the key shows, the sampler's
// three that are in its CONFIG, and what the hands add with all of them on.     Mini-J --elevencheck
int elevenCheck()
{
    int bad = 0;
    auto check = [&bad] (bool ok, const juce::String& what) { std::printf ("  %s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); std::fflush (stdout); if (! ok) ++bad; };
    auto num = [] (double v) { return juce::String (v, 6); };
    static const char* const names[11] = { "GATE", "DENS", "FILT", "CUT", "RES", "ENV", "CHAR", "DRIVE", "TUNE", "SND A", "SND B" };
    static const char* const its[3][6] = { { "sp_cutoff", "sp_res", "sp_envamt", "sp_pos", "sp_drive", "sp_tune" }, { "sy_cutoff", "sy_res", "sy_envamt", "sy_shape", "sy_drive", "sy_tune" }, { "fg_tone", "fg_body", "fg_impact", "fg_char", "fg_drive", "fg_tune" } };
    static const char* const models[3] = { "SAMPLE", "SYNTH", "KICK FORGE" };
    auto press = [] (Play& r, int c) { r.panel->knob (c, true, r.now); r.now += 40; r.panel->knob (c, false, r.now); r.now += 900; };
    auto tap = [] (Play& r, int c) { r.panel->key (c, true, r.now); r.now += 40; r.panel->key (c, false, r.now); };
    auto enter = [&] (Play& r, int c) { for (int i = 0; i < 4 && r.panel->mode (c) != MiniPanel::parameter; ++i) press (r, c); };
    auto to = [&] (Play& r, int c, int p) { enter (r, c); for (int i = 0; i < 12 && r.panel->param (c) != p; ++i) { tap (r, c); r.now += 700; } r.panel->tick (r.now); };
    auto model = [] (Play& r, int c, int m) { r.s->setupByHand ({ 0, mini::laneAt (c), 0 }, "model", (float) m * 0.5f); };
    auto idOf = [] (Play& r, int d) { return Session::isHandCfg (d) ? juce::String (Session::handCfgId (d)) : d >= 0 && d % cx::kPerLane < kSoundKnobs ? juce::String (r.e.laneKnob (d / cx::kPerLane, d % cx::kPerLane).param) : juce::String(); };
    auto all = [] (Play& r) { std::vector<double> v; for (int c = 0; c < 4; ++c) for (int e = 0; e < hand::kCells; ++e) v.push_back (r.s->handAt (r.s->handCell (mini::laneAt (c), e))); return v; };

    // ---- which they are
    {
        bool round = true, fresh = true, right = true, alone = true, cells = true; juce::String wrong; int turns = 0;
        for (int m = 0; m < 3; ++m) for (const bool notes : { false, true })
        {
            Play r; r.s->trimClockForTests = 1000.0;
            for (int c = 0; c < 4; ++c) { model (r, c, m); r.s->setupByHand ({ 0, mini::laneAt (c), 0 }, "plays", notes ? 1.0f : 0.0f); }
            for (int c = 0; c < 4; ++c)
            {
                const int l = mini::laneAt (c); enter (r, c); fresh = fresh && r.panel->param (c) == 0;
                for (int p = 0; p < 11; ++p)
                {
                    const int d = r.panel->control (c); const auto id = idOf (r, d);
                    const int place = p < 3 ? cx::lane (l, kSoundKnobs + p) : p > 8 ? cx::lane (l, p == 9 ? cx::kSendA : cx::kSendB) : -1;
                    const bool is = r.panel->param (c) == p && r.panel->says (c) == names[p] && (place >= 0 ? d == place : id == its[m][p - 3]) && Session::isHandCfg (d) == (m == 0 && p > 2 && p < 6);
                    if (! is) wrong << models[m] << " " << names[p] << "=" << id << "/" << d << " "; right = right && is;
                    cells = cells && r.s->handCell (l, p) == d && r.s->handCellSays (l, p) == names[p];
                    // turned: that, and nothing else of any track's
                    const auto was = all (r); const double at = r.s->handAt (d); const float by = at > 0.5 ? -0.2f : 0.2f; r.panel->turn (c, by, r.now); const auto is2 = all (r);
                    int moved = 0; for (size_t i = 0; i < was.size(); ++i) if (std::abs (was[i] - is2[i]) > 1.0e-5) ++moved;
                    const bool one = moved == 1 && std::abs (r.s->handAt (d) - at - by) < 1.0e-5; if (! one) wrong << models[m] << " " << names[p] << " moved " << moved << " "; alone = alone && one; ++turns;
                    tap (r, c); r.now += 300;
                }
                round = round && r.panel->param (c) == 0;
            }
            const int extra = r.s->handCell (mini::laneAt (0), 12); cells = cells && idOf (r, extra) == (m == 0 ? "sp_size" : m == 1 ? "sy_decay" : "fg_ground") && r.s->handCell (mini::laneAt (0), 11) == cx::lane (mini::laneAt (0), 11) && r.s->handCell (mini::laneAt (0), 14) == cx::lane (mini::laneAt (0), cx::kEqMid);
            // every one of the eleven on every track at once, and then the same with the other instruments: none put out, none on another's
            if (! notes)
            {
                const bool full = r.s->handTrims() == 44; std::array<std::array<double, 11>, 4> had {};
                for (int c = 0; c < 4; ++c) for (int p = 0; p < 11; ++p) had[(size_t) c][(size_t) p] = r.s->handTrim (r.s->handDest (mini::laneAt (c), p));
                bool clean = true; for (int k = 1; k < 3; ++k) for (int c = 0; c < 4; ++c) { model (r, c, (m + k) % 3); for (int p = 3; p < 9; ++p) { const int d = r.s->handDest (mini::laneAt (c), p); clean = clean && d >= 0 && r.s->handTrim (d) == 0.0; r.s->handTurn (d, r.s->handAt (d) > 0.5f ? -0.1f : 0.1f); } }
                const bool most = r.s->handTrims() == 4 * (5 + 18); bool back = true;
                for (int c = 0; c < 4; ++c) { model (r, c, m); for (int p = 0; p < 11; ++p) back = back && r.s->handTrim (r.s->handDest (mini::laneAt (c), p)) == had[(size_t) c][(size_t) p]; }
                for (int k = 0; k < 40; ++k) r.s->turnSnapKnob (kFirst + k % 4, (float) (k % 7) / 6.0f);
                check (full && clean && most && back && r.s->handTrims() == 92, juce::String (models[m]) + ": forty-four on at once; the other two instruments begin with none of them and have their own; back, each is what it was (ninety-two kept)");
            }
        }
        check (right && fresh, "The eleven are the same names in the same places on every track, each that instrument's own, in hits and in notes " + wrong);
        check (round && alone, "Every turn moves that and nothing else (" + juce::String (turns) + " of them), and SND B goes round to GATE");
        check (cells, "A bank's sixteen are the eleven in the same order, then LEVEL, one of its instrument's own, and the EQ");
        Play r; model (r, 2, 0); bool kinds = false; for (auto& sp : r.e.setupParams ({ 0, mini::laneAt (2), 0 })) if (sp.id == "sp_envamt") kinds = sp.kind == Kind::Bipolar;
        check (kinds && r.s->handBipolar (r.s->handDest (mini::laneAt (2), 5)) && ! r.s->handBipolar (r.s->handDest (mini::laneAt (2), 4)) && r.s->handBipolar (r.s->handDest (mini::laneAt (2), 8)), "A sampler's ENV goes both ways, as its editor has it, and so does TUNE");
    }
    // ---- what a tap shows
    for (const bool running : { true, false })
    {
        Play r; r.s->trimClockForTests = 1000.0; auto& p = *r.panel; if (! running) r.stopped(); const int c = 1, l = mini::laneAt (c);
        for (int i = 0; i < 11; ++i) r.s->handSet (r.s->handDest (l, i), 0.08f + 0.085f * (float) i);
        auto lit = [&] (juce::uint32 at) { std::array<float, 11> v {}; for (int i = 0; i < 11; ++i) v[(size_t) i] = p.ringAt (c, i, at); return v; };
        auto live = [&] { std::array<float, 11> v {}; for (int i = 0; i < 11; ++i) v[(size_t) i] = hand::arc (p.value (c), p.bipolar (c), i); return v; };
        auto dot = [&] (juce::uint32 at, int n) { const auto v = lit (at); bool ok = true; for (int i = 0; i < 11; ++i) ok = ok && v[(size_t) i] == (i == n ? 1.0f : 0.0f); return ok; };
        auto same = [] (const std::array<float, 11>& a, const std::array<float, 11>& b) { float m = 0; for (size_t i = 0; i < 11; ++i) m = std::max (m, std::abs (a[i] - b[i])); return m < 1.0e-5f; };
        enter (r, c); const bool entry = same (lit (r.now), live());
        for (int i = 0; i < 9; ++i) { tap (r, c); r.now += 700; p.tick (r.now); }        // (to SND A, and at rest)
        bool row = p.param (c) == 9; tap (r, c); row = row && dot (r.now, 10); r.now += 80; tap (r, c); row = row && dot (r.now, 0) && p.param (c) == 0;
        for (int i = 0; i < 10; ++i) { r.now += 80; tap (r, c); row = row && dot (r.now, i + 1); }  r.now += 80; tap (r, c); row = row && dot (r.now, 0);
        const auto t0 = r.now; const auto to0 = live(); const auto at499 = dot (t0 + 499, 0), at500 = dot (t0 + 500, 0);
        const auto half = lit (t0 + 550); bool equal = true; for (int i = 0; i < 11; ++i) equal = equal && std::abs (half[(size_t) i] - 0.5f * ((i == 0 ? 1.0f : 0.0f) + to0[(size_t) i])) < 1.0e-5f;
        const bool over = same (lit (t0 + 600), live()) && same (lit (t0 + 10000), live());
        check (entry && row && at499 && at500 && equal && over, juce::String (running ? "Playing" : "Stopped") + ": it shows its value as it is come to; tapped 120 ms apart, one light after another with nothing between, SND B to GATE; the last alone at 499 and 500 ms, half and half at 550, the value at 600 and ten seconds on");
        // in the fade another tap; turned early, and in the fade; at an end; and out from a middle
        r.now = t0 + 560; tap (r, c); const bool again = dot (r.now, 1) && dot (r.now + 499, 1);
        bool cut = true; for (const int after : { 50, 550 }) for (int at = 0; at < 3; ++at)
        {
            to (r, c, 1); tap (r, c); const int d = p.control (c); r.s->handSet (d, at == 0 ? 0.5f : at == 1 ? 1.0f : 0.0f); r.now += (juce::uint32) after; const float was = r.s->handAt (d); p.turn (c, at == 2 ? -0.1f : 0.1f, r.now);
            const float want = juce::jlimit (0.0f, 1.0f, was + (at == 2 ? -0.1f : 0.1f)); if (running) for (int i = 0; i < 40; ++i) r.block();
            cut = cut && p.param (c) == 2 && std::abs (r.s->handAt (d) - want) < 1.0e-5f; for (const int x : { 0, 1, 20, 400, 480, 530, 5000 }) cut = cut && same (lit (r.now + (juce::uint32) x), live());
        }
        check (again && cut, "A tap in the fade begins a new light; a turn, at 50 ms and at 550, at the middle and at both ends, is the new one's from its first movement, and the light never comes back");
        // the value moves under it: a stack swept, a hand's own on it, and put back
        to (r, c, 3); tap (r, c); const int d = p.control (c); bool follows = true; r.s->handTrimBack (d);
        for (int i = 0; i < 30; ++i) { r.s->turnSnapKnob (kFirst, (float) i / 29.0f); if (running) r.block(); const auto ms = (juce::uint32) (i * 40); const float w = hand::turned (ms); const auto a = lit (r.now + ms), b = live(); for (int k = 0; k < 11; ++k) follows = follows && std::abs (a[(size_t) k] - ((1 - w) * (k == 4 ? 1.0f : 0.0f) + w * b[(size_t) k])) < 1.0e-5f; }
        const bool plain = p.keyGlow (c, 800) == 1.0f; r.now += 2000; p.tick (r.now); p.turn (c, r.s->handAt (d) > 0.5f ? -0.2f : 0.2f, r.now); if (running) for (int i = 0; i < 40; ++i) r.block(); tap (r, c);
        for (int i = 0; i < 10; ++i) { tap (r, c); r.now += 20; }
        const bool only = p.param (c) == 4 && dot (r.now, 4) && p.keyGlow (c, 800) < 0.31f && p.keyGlow (c, 0) == 1.0f && p.keyGlow (c, 800) > 0.25f;
        p.knob (c, true, r.now); r.now += 40; p.knob (c, false, r.now); r.now += 100; p.knob (c, true, r.now); r.now += 40; p.knob (c, false, r.now);
        bool eases = p.mode (c) == MiniPanel::parameter && p.param (c) == 4 && same (lit (r.now), live()); for (int i = 0; i < 10; ++i) { r.s->trimClockForTests += 10.0; r.s->trimTick(); if (running) r.block(); eases = eases && same (lit (r.now + (juce::uint32) (i * 10)), live()); }
        check (follows && plain && only && eases && r.s->handTrim (d) == 0.0 && p.keyGlow (c, 800) == 1.0f, "The fade goes to where the value is by then, with a stack sweeping it; what a hand added breathes in the key and nowhere else; put back during a light, the light is over and the way back is seen");
    }
    {
        // four columns, each by its own clock; the mode left and come back to; another module; the clock going round to nothing
        Play r; auto& p = *r.panel; for (int c = 0; c < 4; ++c) enter (r, c); r.now = 0xffffffffu - 300u; std::array<juce::uint32, 4> at {}; bool own = true;
        for (int c = 0; c < 4; ++c) { tap (r, c); at[(size_t) c] = r.now; r.now += 90; }
        for (int x = 0; x < 1000; x += 7) for (int c = 0; c < 4; ++c) { const auto t = r.now + (juce::uint32) x; own = own && p.marked (c, t) == std::min (t - at[(size_t) c], (juce::uint32) 600); }
        p.fader (0, 0.4f); r.s->turnSnapKnob (kFirst, 0.4f); const bool still = p.marked (0, r.now) < 600; p.turn (1, 0.02f, r.now); const bool one = p.marked (1, r.now) == 600 && p.marked (0, r.now) < 600 && p.marked (2, r.now) < 600;
        p.tick (r.now + 900); const bool over = p.marked (0, r.now) == 600;       // (and once over, it is over, whatever the clock says)
        tap (r, 0); const int seq = p.markSeq (0); press (r, 0); const bool left = p.markSeq (0) != seq; for (int i = 0; i < 2; ++i) press (r, 0); const bool back = p.mode (0) == MiniPanel::parameter && p.marked (0, r.now) == 600;
        tap (r, 0); r.s->moduleNew ("ELSEWHERE"); const bool gone = p.marked (0, r.now) == 600;
        // a held key, a pair of keys, a held encoder: not a tap, and nothing chosen
        const int was = p.param (2), was0 = p.param (0); p.key (2, true, r.now); r.now += 300; p.tick (r.now); p.key (2, false, r.now); const bool held = p.param (2) == was && p.marked (2, r.now) == 600; r.now += 100;
        p.key (0, true, r.now); p.key (1, true, r.now + 20); r.now += 500; p.tick (r.now); const bool tempo = p.tempoUp() && p.ringAt (2, 0, r.now) == (p.figure (2) > 0 ? 1.0f : 0.0f); p.key (0, false, r.now); p.key (1, false, r.now); const bool none = p.param (0) == was0 && p.marked (0, r.now) == 600;
        check (own && still && one && over, "Four lights by four clocks, over the round of the milliseconds' count; a fader or a stack is no matter to them, a turn puts out its own and no other's");
        check (left && back && gone && held && tempo && none, "Another mode or another module puts one out, and coming back does not bring it back; a held key, the tempo's pair: nothing chosen, no light (" + juce::String ((int) left) + juce::String ((int) back) + juce::String ((int) gone) + juce::String ((int) held) + juce::String ((int) tempo) + juce::String ((int) none) + ")");
    }
    // ---- the sampler's three: a push, and the value under it as the set has it
    {
        Play a, b; const int l = mini::laneAt (2); const Engine::Target t { 0, l, 0 }; auto both = [&] (auto f) { f (a); f (b); };
        both ([&] (Play& r) { r.s->trimClockForTests = 1000.0; model (r, 2, 0); r.run(); });
        double worst = 0.0; bool kept = true, heard = true, back = true; juce::int64 one[2] {}, two[2] {};
        both ([&] (Play& r) { auto& s = *r.s; const size_t i = &r == &a ? 0 : 1; const float x[3] { 0.35f, 0.2f, 0.4f }, y[3] { 0.7f, 0.6f, 0.75f };
            for (int k = 0; k < 3; ++k) s.setupByHand (t, Session::handCfgId (s.handDest (l, 3 + k)), x[k]); one[i] = s.take(); for (int k = 0; k < 3; ++k) s.setupByHand (t, Session::handCfgId (s.handDest (l, 3 + k)), y[k]); two[i] = s.take(); s.recall (one[i]);
            auto& kn = s.knobs[(size_t) kFirst]; kn.clearSnaps(); s.stackAdd (kFirst, one[i], 1u << l); s.stackAdd (kFirst, two[i], 1u << l); auto& mk = s.knobs[1]; mk.links.clear(); mk.cfg.clear(); MacroKnob::CfgLink c; c.kind = 0; c.lane = lanes()[(size_t) l].slug; c.id = "sp_cutoff"; c.amount = 0.1f; mk.cfg.push_back (c); mk.depth = 1.0f; });
        const float by[3] { 0.15f, -0.08f, 0.12f }; for (int k = 0; k < 3; ++k) a.s->handTurn (a.s->handDest (l, 3 + k), by[k]);
        auto see = [&] { both ([] (Play& r) { for (int i = 0; i < 30; ++i) r.block(); }); for (int k = 0; k < 3; ++k) { const int d = a.s->handDest (l, 3 + k); const auto* id = Session::handCfgId (d);
            worst = std::max (worst, std::abs ((double) a.s->handAt (d) - juce::jlimit (0.0, 1.0, (double) b.s->handAt (d) + by[k]))); kept = kept && std::abs (a.e.cfgGet (t, id) - b.e.cfgGet (t, id)) < 1.0e-6f;
            heard = heard && std::abs (a.e.cfgPush (t, id) - b.e.cfgPush (t, id) - by[k]) < 1.0e-4f; } };
        see(); for (const float v : { 0.4f, 0.5f, 0.8f, 1.0f, 0.75f, 0.3f, 0.0f }) { both ([&] (Play& r) { r.s->turnSnapKnob (kFirst, v); }); see(); }
        both ([] (Play& r) { r.s->turnSnapKnob (1, 1.0f); }); see(); const int cut = a.s->handDest (l, 3); const double with = a.s->handAt (cut);
        both ([] (Play& r) { (void) r.s->macroNext (1); }); see(); const bool parked = std::abs (a.s->handAt (cut) - with) < 1.0e-5; both ([] (Play& r) { (void) r.s->macroNext (1); r.s->turnSnapKnob (1, 0.0f); }); see();
        both ([] (Play& r) { r.s->turnSnapKnob (kFirst, 0.6f); }); see();
        check (worst < 1.0e-4 && kept && heard && parked, "A sampler's CUT, RES and ENV: through a stack of two and back, a macro on one of them, up and parked, each stays on as much, once; the engine plays it so, and the values themselves are the set's (" + num (worst) + ")");
        // at the ends; put on its own page; written down; and back
        const auto state = juce::JSON::toString (a.s->stateVar()); a.s->handTurn (cut, 2.0f); a.s->handTurn (cut, 0.5f); const bool top = a.s->handAt (cut) == 1.0f; a.s->handTurn (cut, -0.1f); const bool in = std::abs (a.s->handAt (cut) - 0.9f) < 1.0e-5f;
        const auto now = a.e.cfgGet (t, "sp_cutoff"); a.s->handTrimBack (cut); double last = a.s->handTrim (cut); for (int i = 0; i < 9; ++i) { a.s->trimClockForTests += 10.0; a.s->trimTick(); const double x = a.s->handTrim (cut); back = back && std::abs (x) <= std::abs (last) + 1.0e-9; last = x; }
        for (int i = 0; i < 30; ++i) a.block(); back = back && a.s->handTrim (cut) == 0.0 && a.e.cfgGet (t, "sp_cutoff") == now && std::abs (a.e.cfgPush (t, "sp_cutoff")) < 1.0e-6f && a.s->handTrims() == 2;
        a.s->handTurn (cut, 0.1f); a.s->handSet (cut, 0.42f); const bool put = std::abs (a.s->handAt (cut) - 0.42f) < 1.0e-5f && a.s->handTrim (cut) == 0.0; both ([] (Play& r) { r.s->turnSnapKnob (1, 0.5f); }); a.s->handSet (cut, 0.6f); const bool over = std::abs (a.s->handAt (cut) - 0.6f) < 1.0e-5f;
        a.s->handTurn (cut, 0.1f); model (a, 2, 1); for (int i = 0; i < 30; ++i) a.block(); const bool away = std::abs (a.e.cfgPush (t, "sp_cutoff") - b.e.cfgPush (t, "sp_cutoff")) < 0.06f && a.s->handTrim (a.s->handDest (l, 3)) == 0.0; model (a, 2, 0); const bool home = std::abs (a.s->handTrim (cut) - 0.1) < 1.0e-6;
        a.s->moduleNew ("ANOTHER"); a.block(); const bool none = a.s->handTrims() == 0;
        check (top && in && back && put && over && away && home && none && state.isNotEmpty(), "Turned past its end, nothing is stored up; it eases back; put to a place on the bank it is there, a macro's push and all; it waits while another instrument is in, and is gone with the module");
    }
    // ---- a send is its own track's
    {
        Play a, b; const int s2 = a.s->handDest (mini::laneAt (1), 10), s1 = a.s->handDest (mini::laneAt (0), 10); a.s->trimClockForTests = 1000.0; to (a, 1, 10); a.panel->turn (1, a.s->handAt (s2) > 0.5f ? -0.3f : 0.3f, a.now); const double by = a.s->handTrim (s2);
        bool only = true; for (const float v : { 0.2f, 0.9f, 0.5f, 0.0f, 0.4f }) { for (int k = 0; k < 4; ++k) { a.s->turnSnapKnob (kFirst + k, v); b.s->turnSnapKnob (kFirst + k, v); } only = only && std::abs (a.s->handAt (s1) - b.s->handAt (s1)) < 1.0e-6f && std::abs (a.s->handAt (s2) - juce::jlimit (0.0, 1.0, b.s->handAt (s2) + by)) < 1.0e-4; }
        a.panel->knob (1, true, a.now); a.now += 40; a.panel->knob (1, false, a.now); a.now += 100; a.panel->knob (1, true, a.now); a.now += 40; a.panel->knob (1, false, a.now); a.s->trimClockForTests += 200.0; a.s->trimTick();
        check (only && a.s->handTrim (s2) == 0.0 && std::abs (a.s->handAt (s2) - b.s->handAt (s2)) < 1.0e-6f && a.panel->param (1) == 10, "SND B on track 2 stays on through the stacks and is on no other track; two presses put it back");
    }
    // ---- the colours
    {
        bool apart = true; for (int i = 0; i < 11; ++i) for (int k = 0; k < i; ++k) { int d = 0; for (int x = 0; x < 3; ++x) d += std::abs (hand::colour (i)[x] - hand::colour (k)[x]); apart = apart && d > 40; }
        check (apart && hand::colour (0)[0] == 255 && hand::colour (10)[2] == 155 && hand::colour (200) == hand::colour (10) && hand::colour (-3) == hand::colour (0), "Eleven colours, no two alike, and a number out of range is still one of them");
    }
    std::printf (bad == 0 ? "THE ELEVEN: ALL CHECKS PASSED\n" : "THE ELEVEN: %d FAILED\n", bad);
    return bad;
}
