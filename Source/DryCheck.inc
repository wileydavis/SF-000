// (StackCheck.cpp) DRY and the macros' shapes, held to what FORMAT.md and issue #3 say of them: Mini-J --drycheck
struct Taps : Engine::RecSink
{
    // every buffer's: each lane as it goes to the mix, the returns, the bus's difference; its two ways in and their gains; what the master is given
    std::vector<std::vector<float>> t { (size_t) Engine::kRecTracks }, master { 1 }, bus { 1 }; std::vector<std::vector<float>> direct { (size_t) kLanes };
    struct G { float dWas, dNow, bWas, bNow; }; std::vector<std::vector<G>> gains { (size_t) kLanes }; bool on = true;
    void begin (int) noexcept override {}
    void end (int) noexcept override {}
    bool wantsMore() const noexcept override { return true; }
    static void add (std::vector<float>& v, const float* l, const float* r, int n) { for (int i = 0; i < n; ++i) { v.push_back (l[i]); v.push_back (r[i]); } }
    void track (int i, const float* l, const float* r, int n) noexcept override { if (on) add (t[(size_t) i], l, r, n); }
    void also (int w, const float* l, const float* r, int n) noexcept override { if (on && w == kMasterIn) add (master[0], l, r, n); if (on && w == kBusOut) add (bus[0], l, r, n); }
    void lanePaths (int lane, const float* l, const float* r, int n, float a, float b, float c, float d) noexcept override
    {
        if (! on) return; gains[(size_t) lane].push_back ({ a, b, c, d });
        for (int i = 0; i < n; ++i) { const float g = a + (b - a) * (float) i / (float) n; direct[(size_t) lane].push_back (l[i] * g); direct[(size_t) lane].push_back (r[i] * g); }
    }
    void clear() { for (auto* v : { &t, &master, &bus, &direct }) for (auto& x : *v) x.clear(); for (auto& x : gains) x.clear(); }
};
static double rms (const std::vector<float>& v, size_t from = 0) { double q = 0; for (size_t i = from; i < v.size(); ++i) q += (double) v[i] * v[i]; return v.size() > from ? std::sqrt (q / (double) (v.size() - from)) : 0.0; }
static double most (const std::vector<float>& a, const std::vector<float>& b, size_t from = 0, float by = 1.0f) { double m = a.size() == b.size() ? 0.0 : 9.0; for (size_t i = from; i < std::min (a.size(), b.size()); ++i) m = std::max (m, std::abs ((double) a[i] * by - b[i])); return m; }

struct Heard : Rig
{
    Taps taps; int kick = mini::laneAt (0), other = mini::laneAt (1);
    explicit Heard (int block = 128) : Rig (48000.0, block)
    {
        e.setOffline (true); auto& q = *s; q.moduleNew ("DRY");
        for (int l : { kick, other }) { Pattern p = q.pattern (l); for (int i = 0; i < p.length; ++i) { auto& st = p.steps[(size_t) i]; st = Step(); st.on = i % 2 == 0; st.vel = 0.9f; st.gate = 0.4f; } q.setPattern (l, p); q.userSet (cx::lane (l, cx::kSendA), 0.6f); q.userSet (cx::lane (l, cx::kSendB), 0.7f); }
        q.userSet (dry (kick), 1.0f); e.setRecSink (&taps);
    }
    ~Heard() { e.setRecSink (nullptr); }
    static int dry (int l) { return cx::lane (l, cx::kDry); }
    void on() { e.setRunning (true); }
    const std::vector<float>& lane (int l) const { return taps.t[(size_t) (1 + l)]; }
    const std::vector<float>& ret (int i) const  { return taps.t[(size_t) (1 + kLanes + i)]; }
};

int dryCheck()
{
    int bad = 0; auto check = [&bad] (bool ok, const juce::String& what) { std::printf ("  %s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); std::fflush (stdout); if (! ok) ++bad; };
    auto num = [] (double v) { return juce::String (v, 6); }; auto db = [] (double r) { return juce::String (20.0 * std::log10 (std::max (1.0e-12, r)), 2); };
    using S = MacroShape;
    auto shape = [] (const char* json) { S s; const auto why = S::read (juce::JSON::parse (json), s); if (why.isNotEmpty()) std::printf ("    (%s: %s)\n", json, why.toRawUTF8()); return s; };

    // ================================================================================ DRY, as it sounds
    for (const int block : { 64, 128, 512 })
    {
        const auto at = " (" + juce::String (block) + " samples)";
        Heard a (block), h (block), z (block); const int k = a.kick, d = Heard::dry (k);
        h.s->userSet (d, 0.5f); z.s->userSet (d, 0.0f);
        for (auto* r : { &a, &h, &z }) { r->on(); r->seconds (0.25); r->taps.clear(); r->seconds (1.5); }
        const double full = rms (a.lane (k)), half = rms (h.lane (k)), none = rms (z.lane (k));
        check (full > 0.001 && std::abs (20.0 * std::log10 (half / full) + 6.0206) < 0.01 && most (a.lane (k), h.lane (k), 0, 0.5f) < 1.0e-6, "Half is " + db (half / full) + " dB, sample for sample" + at);
        check (none == 0.0 && rms (z.taps.direct[(size_t) k]) == 0.0, "None is silence on the lane's stem and on its way to the mix" + at);
        check (rms (a.ret (0)) > 1.0e-5 && rms (a.ret (1)) > 1.0e-5 && most (a.ret (0), z.ret (0)) == 0.0 && most (a.ret (1), z.ret (1)) == 0.0 && most (a.ret (1), h.ret (1)) == 0.0, "Both returns are fed the same, to the last bit" + at);
        check (most (a.lane (a.other), z.lane (z.other)) == 0.0, "The other lanes are as they were" + at);
        // what the master is given is all of its parts and nothing twice: the direct ways, the drum bus as it leaves it, the returns
        for (auto* r : { &a, &h, &z })
        {
            std::vector<float> sum = r->ret (0); for (size_t i = 0; i < sum.size(); ++i) { sum[i] += r->ret (1)[i]; if (i < r->taps.bus[0].size()) sum[i] += r->taps.bus[0][i]; for (int l = 0; l < kLanes; ++l) sum[i] += r->taps.direct[(size_t) l][i]; }
            const double off = most (sum, r->taps.master[0]);
            check (rms (r->taps.master[0]) > 1.0e-4 && off < 2.0e-5, "The mix is its parts, DRY at " + juce::String (r == &a ? "1" : r == &h ? "a half" : "0") + ": off by " + num (off) + at);
        }
        // the way there: no step in it, the same time whatever the buffer, exactly there at the end; and turned back half way
        auto& g = a.taps.gains[(size_t) k]; g.clear(); a.s->userSet (d, 0.0f); a.seconds (0.024); const float early = g[(size_t) (0.012 * 48000 / block)].dNow + g[(size_t) (0.012 * 48000 / block)].bNow; a.s->userSet (d, 1.0f); a.seconds (0.012); a.s->userSet (d, 0.3f); a.seconds (0.03); a.s->userSet (d, 0.0f); a.seconds (0.3); const auto zero = g.back(); a.s->userSet (d, 1.0f); a.seconds (0.3);
        bool whole = true; float jump = 0.0f; for (size_t i = 1; i < g.size(); ++i) { whole = whole && g[i].dWas == g[i - 1].dNow && g[i].bWas == g[i - 1].bNow; jump = std::max (jump, std::abs (g[i].dNow + g[i].bNow - g[i].dWas - g[i].bWas) * 64.0f / (float) block); }
        check (whole && jump < 0.13f && early < 0.45f && early > 0.1f && zero.dNow == 0.0f && zero.bNow == 0.0f && g.back().dNow + g.back().bNow == 1.0f, "It is slid to, back and forth, with no step in it, and lands on 0 and on 1 exactly (at 12 ms " + num (early) + ")" + at);
        // a throw held with it at none, a return soloed, the lane on the drum bus and off it again
        for (auto* r : { &h, &z }) { r->taps.clear(); r->s->userSet (cx::kRetMS + 3, 1.0f); r->seconds (0.3); }
        check (rms (h.lane (k), h.lane (k).size() / 2) == 0.0 && most (h.ret (1), z.ret (1)) == 0.0 && rms (h.ret (1)) > 1.0e-5, "SPACE soloed: no lane's direct sound (" + num (rms (h.lane (k), h.lane (k).size() / 2)) + "), and SPACE as it was (off by " + num (most (h.ret (1), z.ret (1))) + ")" + at);
        for (auto* r : { &h, &z }) { r->s->userSet (cx::kRetMS + 3, 0.0f); r->s->userSet (cx::lane (k, cx::kMute), 1.0f); r->seconds (0.3); r->taps.clear(); r->seconds (0.2); }
        check (rms (h.lane (k)) < 1.0e-6 && most (h.ret (0), z.ret (0)) == 0.0, "Muted, the lane is silent (" + num (rms (h.lane (k))) + ") and sends nothing new (off by " + num (most (h.ret (0), z.ret (0))) + "), whatever DRY is" + at);
    }
    {
        // the pockets on and off: they work before it, and hear the lane as they did
        for (const float amount : { 0.0f, 1.0f })
        {
            Heard a, z; for (auto* r : { &a, &z }) r->s->userSet (cx::kPkG, amount); z.s->userSet (Heard::dry (z.kick), 0.0f);
            for (auto* r : { &a, &z }) { r->on(); r->seconds (1.2); }
            check (most (a.lane (a.other), z.lane (z.other)) == 0.0 && most (a.ret (1), z.ret (1)) == 0.0, juce::String ("POCKETS ") + (amount > 0 ? "on" : "off") + ": the other lanes and the returns do not change with one lane's DRY");
        }
    }
    // ================================================================================ DRY, on the set
    {
        Rig r; auto& s = *r.s; const int l = mini::laneAt (0), d = Heard::dry (l);
        check (s.reachOf (d) == MacroKnob::rSends && r.e.control (d).morph && r.e.control (d).snapshot && r.e.control (d).def == 1.0f && r.e.control (d).id.endsWith (".dry") && r.e.find (r.e.control (d).id) == d, "It is one of a stack's SENDS, a macro reaches it, and it stands at full");
        // a stack of steps only leaves it alone, one by one and together; a snapshot that says nothing of it too
        for (const bool together : { false, true })
        {
            Rig q; furnish (q, true, MacroKnob::kNotes); auto& t = *q.s; t.setStacksTogether (together);
            for (int k = kFirst; k < kFirst + 4; ++k) t.stackReach (k, MacroKnob::rSteps);
            t.userSet (d, 0.8f); t.knobs[0].links = { { d, -0.5f } }; t.knobs[0].cfg.clear(); t.turnSnapKnob (0, 1.0f); const float was = q.e.target (d);
            float off = 0.0f; for (int i = 0; i <= 20; ++i) for (int k = kFirst; k < kFirst + 4; ++k) { t.turnSnapKnob (k, (float) i / 20.0f); q.tick(); off = std::max (off, std::abs (q.e.target (d) - was)); }
            t.turnSnapKnob (0, 0.0f); check (std::abs (was - 0.3f) < 1.0e-5f && off < 1.0e-5f && std::abs (q.e.target (d) - 0.8f) < 1.0e-5f, juce::String (together ? "Together" : "One by one") + ": stacks that reach only steps leave a faded lane where it is (" + num (off) + ")");
        }
        s.moduleNew ("A"); s.userSet (d, 0.7f); auto silent = s.capture (true); silent.values[(size_t) d] = -1.0f; silent.id = 9100001; silent.hasPlayed = false; s.library.push_back (silent); s.recall (silent.id);
        check (std::abs (r.e.target (d) - 0.7f) < 1.0e-5f, "A snapshot from before there was one leaves it as it is");
        auto says = s.capture (true); says.id = 9100002; says.hasPlayed = false; s.library.push_back (says); s.userSet (d, 0.2f); s.recall (says.id); check (std::abs (r.e.target (d) - 0.7f) < 1.0e-5f, "One that says it brings it back");
        // another module, after a fade by a macro up, one parked, and a base of its own that was not full
        s.userSet (d, 0.9f); s.knobs[0].links = { { d, -1.0f } }; s.turnSnapKnob (0, 1.0f); s.bank[1][1].knob.links = { { d, -0.3f } }; s.bank[1][1].at = 1.0f; s.turnSnapKnob (0, s.value (cx::kSnap)); const float gone = r.e.target (d);
        const int was = s.moduleIndex(); s.moduleNew ("B"); check (gone == 0.0f && r.e.target (d) == 1.0f, "Another module begins with every lane heard, however the last one had faded it (" + num (gone) + ", then " + num (r.e.target (d)) + ")");
        s.moduleLoad (was); check (r.e.target (d) == 1.0f, "and the first, come back to, with its macros at rest");
    }
    // a stack swung by MOTION: what it is told to leave alone its wave leaves alone too, on the audio thread, changed while it goes
    for (const bool together : { false, true })
    {
        Heard h; auto& s = *h.s; const int k = h.kick, d = Heard::dry (k); const auto lane = 1u << k;
        auto stop = [&] (float dry, juce::int64 id) { auto sn = s.capture (true); sn.values[(size_t) d] = dry; sn.id = id; sn.hasPlayed = false; s.library.push_back (sn); s.stackAdd (kFirst, id, lane); };
        stop (0.0f, 9200001); stop (1.0f, 9200002); s.setStacksTogether (together); s.stackReach (kFirst, MacroKnob::rSteps); s.userSet (d, 1.0f); s.knobs[0].links = { { d, -1.0f } }; s.knobs[0].cfg.clear(); s.turnSnapKnob (0, 1.0f); s.turnSnapKnob (kFirst, 0.75f);
        auto choose = [&] (int c, const char* name) { const auto& q = h.e.control (c); for (int i = 0; i < q.steps(); ++i) if (q.choices[i] == name) s.userSet (c, (float) i / (float) (q.steps() - 1)); };
        choose (cx::mot (0, 0), "SINE"); s.userSet (cx::mot (0, 2), (float) kFirst / 15.0f); s.userSet (cx::mot (0, 3), 0.7f); s.turnSnapKnob (0, 1.0f); h.on(); h.seconds (0.3);
        auto most_ = [&] (double secs) { float m = 0.0f, sw = 0.0f; h.taps.clear(); for (double t = 0; t < secs; t += h.n / h.sr) { h.block(); m = std::max (m, std::abs (h.e.motionPush (d))); sw = std::max (sw, std::abs (h.e.motionPush (cx::kSnap + kFirst))); } return std::pair<float, float> { m, sw }; };
        const auto out = most_ (2.0); const double quiet = rms (h.lane (k)); s.stackReach (kFirst, MacroKnob::rAll); h.seconds (0.1); const auto in = most_ (2.0); s.stackReach (kFirst, MacroKnob::rSteps); h.seconds (0.1); const auto again = most_ (2.0); const double quiet2 = rms (h.lane (k));
        s.stackReach (kFirst, MacroKnob::rAll); s.knobs[(size_t) kFirst].spared = { d }; s.turnSnapKnob (0, 1.0f); h.seconds (0.1); const auto spare = most_ (1.0);
        check (out.second > 0.05f && out.first == 0.0f && quiet == 0.0 && in.first > 0.02f && again.first == 0.0f && quiet2 == 0.0 && spare.first == 0.0f, juce::String (together ? "Together" : "One by one") + ": swung by MOTION, a stack that reaches only steps never brings a faded lane back; told to reach everything it does (" + num (in.first) + "), and told not to again, or to spare it, it does not");
    }
    // ================================================================================ shapes: the sum itself
    {
        juce::Random rnd (3); double legacy = 0.0; bool same = true;
        for (int i = 0; i < 20000; ++i) { const float dep = 2.0f * rnd.nextFloat(), am = 2.0f * rnd.nextFloat() - 1.0f, v = rnd.nextFloat(); same = same && S().scaled (dep).push (dep * am, v) == dep * am * v; }
        check (same, "Every assignment there was is what it was, to the last bit (20000)");
        bool ends = true, holds = true, order = true;
        for (auto* c : { "linear", "slow-start", "slow-end", "smooth" })
        {
            const auto s = shape (("{\"in\":[0.25,0.75],\"from\":-0.2,\"curve\":\"" + juce::String (c) + "\"}").toRawUTF8());
            ends = ends && s.push (0.6f, 0.25f) == -0.2f && s.push (0.6f, 0.75f) == 0.6f; holds = holds && s.push (0.6f, 0.0f) == -0.2f && s.push (0.6f, 1.0f) == 0.6f;
            for (int i = 1; i <= 100; ++i) order = order && s.push (0.6f, i / 100.0f) >= s.push (0.6f, (i - 1) / 100.0f) - 1.0e-6f;
            const float mid = s.push (0.6f, 0.375f), want = juce::String (c) == "linear" ? 0.25f : juce::String (c) == "slow-start" ? 0.0625f : juce::String (c) == "slow-end" ? 0.4375f : 0.15625f; legacy = std::max (legacy, (double) std::abs (mid - (-0.2f + 0.8f * want)));
        }
        const auto hill = shape (R"({"curve":"points","points":[[0,0],[0.3,1],[0.6,0.2],[1,0.5]]})");
        check (ends && holds && order && legacy < 1.0e-6 && std::abs (hill.push (1.0f, 0.3f) - 1.0f) < 1.0e-6f && std::abs (hill.push (1.0f, 0.45f) - 0.6f) < 1.0e-6f && std::abs (hill.push (1.0f, 1.0f) - 0.5f) < 1.0e-6f, "Each curve: both ends exact, held outside its stretch, never back on itself; points go where they are put, up and down");
        const char* const wrong[] = { "[]", "{\"in\":7}", "{\"in\":[0.5,0.5]}", "{\"in\":[0.9,0.1]}", "{\"in\":[0,2]}", "{\"in\":[0]}", "{\"in\":[\"a\",1]}", "{\"from\":1.5}", "{\"from\":\"x\"}", "{\"curve\":\"bouncy\"}", "{\"curve\":\"points\"}", "{\"points\":[[0,0],[1,1]]}",
            "{\"curve\":\"points\",\"points\":[[0,0]]}", "{\"curve\":\"points\",\"points\":[[0,0],[0.5,2],[1,1]]}", "{\"curve\":\"points\",\"points\":[[0,0],[0.5,0.1],[0.4,0.2],[1,1]]}", "{\"curve\":\"points\",\"points\":[[0.1,0],[1,1]]}", "{\"curve\":\"points\",\"points\":[[0,0],[0.1,0],[0.2,0],[0.3,0],[0.4,0],[0.5,0],[0.6,0],[0.7,0],[0.8,0],[0.85,0],[0.9,0],[0.95,0],[1,1]]}", "{\"out\":[0,1]}" };
        int refused = 0; for (auto* w : wrong) { S s; s.from = 0.5f; if (S::read (juce::JSON::parse (w), s).isNotEmpty() && s.plain()) ++refused; else std::printf ("    (taken: %s)\n", w); }
        check (refused == (int) std::size (wrong), "Eighteen shapes that cannot be are each refused, with a reason, and leave a plain line");
        const auto back = shape (juce::JSON::toString (hill.toVar()).toRawUTF8()); check (back == hill && S().toVar().getDynamicObject()->getProperties().isEmpty(), "Written and read again it is the same; a plain one is nothing to write");
    }
    // ================================================================================ shapes, on the set
    {
        Rig r; auto& s = *r.s; s.moduleNew ("GROOVE TO ROOM"); const int l = mini::laneAt (0), d = Heard::dry (l), b = cx::lane (l, cx::kSendB), cut = cx::lane (l, kSoundKnobs + 2);
        s.userSet (d, 1.0f); s.userSet (b, 0.0f); s.userSet (cut, 0.5f); auto& kn = s.knobs[0]; kn.cfg.clear();
        kn.links = { { d, -1.0f, shape (R"({"curve":"points","points":[[0,0],[0.25,0.05],[0.5,0.25],[0.75,0.65],[1,1]]})") }, { b, 1.0f, shape (R"({"curve":"points","points":[[0,0],[0.25,0.35],[0.5,0.7],[0.75,0.95],[1,1]]})") } };
        s.knobs[1].links = { { b, 0.2f }, { cut, -0.4f, shape (R"({"in":[0.6,1]})") } }; s.knobs[1].cfg.clear();
        const float wd[] = { 1.0f, 0.95f, 0.75f, 0.35f, 0.0f }, wb[] = { 0.0f, 0.35f, 0.70f, 0.95f, 1.0f }; float off = 0.0f; juce::String table;
        for (int i = 0; i <= 4; ++i) { s.turnSnapKnob (0, i * 0.25f); off = std::max ({ off, std::abs (r.e.target (d) - wd[i]), std::abs (r.e.target (b) - wb[i]) }); table << (i ? ", " : "") << juce::String (r.e.target (d), 2) << "/" << juce::String (r.e.target (b), 2); }
        check (off < 1.0e-5f, "GROOVE to ROOM at 0, 25, 50, 75 and 100: direct/SEND B " + table);
        s.turnSnapKnob (0, 0.25f); s.turnSnapKnob (1, 1.0f); const bool two = std::abs (r.e.target (b) - 0.55f) < 1.0e-5f && std::abs (r.e.target (cut) - 0.1f) < 1.0e-5f; s.turnSnapKnob (1, 0.6f); const bool late = r.e.target (cut) == 0.5f && std::abs (r.e.target (b) - 0.47f) < 1.0e-5f; s.turnSnapKnob (1, 0.8f); const bool part = std::abs (r.e.target (cut) - 0.3f) < 1.0e-5f;
        check (two && late && part, "With another macro on the same send: both are there, each by its own shape; one that begins at 60 does nothing before");
        s.turnSnapKnob (1, 0.0f); s.turnSnapKnob (0, 1.0f); s.userSet (b, r.e.target (b)); s.turnSnapKnob (0, 0.0f); check (r.e.target (d) == 1.0f && r.e.target (b) == 0.0f && r.e.target (cut) == 0.5f, "Back at nothing, the mix is what it was, exactly");
        // two of its assignments on one control, each its own; a start that is not nothing, up and parked; pressed in at full; never twice
        kn.links = { { cut, 0.2f }, { cut, 0.2f, shape (R"({"in":[0.5,1],"curve":"slow-start"})") } }; s.turnSnapKnob (0, 0.75f); const bool pair_ = std::abs (r.e.target (cut) - (0.5f + 0.15f + 0.05f)) < 1.0e-5f; s.turnSnapKnob (0, 0.0f);
        kn.links = { { cut, 0.3f, shape (R"({"from":-0.2})") } }; s.turnSnapKnob (0, s.value (cx::kSnap)); const bool starts = std::abs (r.e.target (cut) - 0.3f) < 1.0e-5f; s.turnSnapKnob (0, 1.0f); const bool full = std::abs (r.e.target (cut) - 0.8f) < 1.0e-5f;
        s.pressSnapKnob (0); const bool pressed = std::abs (r.e.target (cut) - 0.8f) < 1.0e-5f; s.turnSnapKnob (0, 1.0f); const bool on = std::abs (r.e.target (cut) - 1.0f) < 1.0e-5f; s.turnSnapKnob (0, 0.0f); s.userSet (cut, 0.3f);
        s.macroToSlot (0, 1); s.turnSnapKnob (0, s.value (cx::kSnap)); const bool parked = std::abs (r.e.target (cut) - 0.3f) < 1.0e-5f; s.macroToSlot (0, 0);
        const int here = s.moduleIndex(); s.moduleNew ("PLAIN"); const float away = r.e.target (cut); for (int i = 0; i < 5; ++i) { s.moduleLoad (here); s.moduleLoad (here + 1); } const float after = r.e.target (cut); s.moduleLoad (here);
        check (pair_ && starts && full && pressed && on && parked && std::abs (away - 0.5f) < 1.0e-5f && std::abs (after - away) < 1.0e-5f && std::abs (r.e.target (cut) - 0.3f) < 1.0e-5f, "Two on one control keep their own shapes; one that starts from something adds it at rest, up or parked; pressed in at full, or gone to and from ten times, it is never there twice (" + num (away) + ", " + num (after) + ")");
        // LEARN on one that has a shape: at full it is where the hand left it, and the shape is kept
        kn.links = { { cut, 0.2f, shape (R"({"curve":"smooth"})") } }; s.turnSnapKnob (0, s.value (cx::kSnap)); s.userSet (cut, 0.4f); s.learnBegin (0); s.userSet (cut, 0.75f); s.learnKeep(); const bool learnt = std::abs (r.e.target (cut) - 0.75f) < 1.0e-4f && kn.links.size() == 1 && kn.links[0].shape.curve == S::smooth; s.turnSnapKnob (0, 0.5f); check (learnt && std::abs (r.e.target (cut) - 0.575f) < 1.0e-4f, "LEARN on one with a shape: at full it is where the hand put it, and it keeps its shape");
        s.turnSnapKnob (0, 0.0f);
    }
    {
        // the audio thread's: CONFIG, a step's velocity, a macro swung by MOTION, each what the screen says it is
        Rig r; auto& s = *r.s; s.moduleNew ("PARITY"); const int l = mini::laneAt (0); auto& kn = s.knobs[0]; kn.links.clear(); kn.cfg.clear();
        const auto sh = shape (R"({"in":[0.2,0.9],"from":-0.1,"curve":"points","points":[[0,0],[0.4,0.9],[0.7,0.3],[1,1]]})"); Engine::SetupParam p; const Engine::Target t { 0, l, 0 }; juce::String id;
        for (auto& q : r.e.setupParamsAll (t)) { int ex = -1; if (r.e.cfgParam (t, q.id, ex) >= 0) { id = q.id; break; } }
        auto c = s.cfgLinkOf (t, id); c.amount = 0.5f; c.shape = sh; MacroKnob::CfgLink v; v.kind = MacroKnob::kStepVel; v.lane = lanes()[(size_t) l].slug; v.slot = 3; v.id = "vel"; v.amount = 0.5f; v.shape = sh; kn.cfg = { c, v }; kn.depth = 0.8f;
        auto pat = s.pattern (l); pat.steps[3].on = true; pat.steps[3].vel = 0.4f; s.setPattern (l, pat); r.e.setRunning (true); double cfgOff = 0.0, velOff = 0.0, parkOff = 0.0;
        for (int i = 0; i <= 20; ++i)
        {
            const float at = i / 20.0f, want = 0.8f * sh.push (0.5f, at); s.turnSnapKnob (0, at); r.seconds (0.06); cfgOff = std::max (cfgOff, (double) std::abs (r.e.cfgPush (t, id) - want)); velOff = std::max (velOff, (double) std::abs (s.stepVelPlayed (l, 3) - juce::jlimit (0.0f, 1.0f, 0.4f + want)));
        }
        s.turnSnapKnob (0, 0.0f); s.macroToSlot (0, 2); s.turnSnapKnob (0, s.value (cx::kSnap)); r.seconds (0.05); parkOff = std::max (std::abs (r.e.cfgPush (t, id) + 0.08f), std::abs (s.stepVelPlayed (l, 3) - 0.32f)); s.macroToSlot (0, 0);
        check (id.isNotEmpty() && cfgOff < 2.0e-3 && velOff < 1.0e-5 && parkOff < 1.0e-4, "CONFIG (" + id + ") and a step's velocity follow the same shape, at every place and parked (" + num (cfgOff) + ", " + num (velOff) + ", " + num (parkOff) + ")");
        const int cut = cx::lane (l, kSoundKnobs + 2); kn.cfg.clear(); kn.depth = 1.0f; s.userSet (cut, 0.5f); kn.links = { { cut, 0.4f, sh }, { cut, -0.1f } }; s.turnSnapKnob (0, 0.5f);
        Engine::KnobLaw law; for (auto& k : kn.links) { Engine::KnobLaw::Row w; w.ctl = k.ctl; w.link = k.amount; w.shape = k.shape; law.rows.push_back (w); }
        auto choose = [&] (int c2, const char* name) { const auto& k = r.e.control (c2); for (int i = 0; i < k.steps(); ++i) if (k.choices[i] == name) s.userSet (c2, (float) i / (float) (k.steps() - 1)); };
        choose (cx::mot (0, 0), "SINE"); s.userSet (cx::mot (0, 2), 0.0f); s.userSet (cx::mot (0, 3), 0.8f); s.turnSnapKnob (0, s.value (cx::kSnap)); double mot = 0.0, moved = 0.0;
        for (int i = 0; i < 1500; ++i) { r.block(); const float swung = r.e.motionPush (cx::kSnap); float want = 0.0f; for (auto& w : law.rows) want += law.at (w, 0.5f + swung) - law.at (w, 0.5f); if (i > 100) { mot = std::max (mot, (double) std::abs (r.e.motionPush (cut) - want)); moved = std::max (moved, (double) std::abs (want)); } }
        check (moved > 0.05 && mot < 1.0e-3, "Swung by MOTION, it goes by the same shapes on the audio thread (as far as " + num (moved) + ", off by " + num (mot) + ")");
    }
    // ================================================================================ shapes, kept
    {
        Rig r; auto& s = *r.s; s.moduleNew ("KEPT"); const int l = mini::laneAt (1), d = Heard::dry (l); const auto sh = shape (R"({"in":[0.1,0.8],"from":0.05,"curve":"slow-end"})");
        auto& kn = s.knobs[0]; kn.links = { { d, -0.7f, sh } }; MacroKnob::CfgLink v; v.kind = MacroKnob::kStepVel; v.lane = lanes()[(size_t) l].slug; v.slot = 1; v.id = "vel"; v.amount = 0.5f; v.shape = sh; kn.cfg = { v }; s.bank[0][3].knob = kn; s.bank[0][3].knob.name = "PARKED";
        const auto text = juce::JSON::toString (s.knobVarAt (0)); auto k2 = s.knobFrom (juce::JSON::parse (text)); check (k2.links.size() == 1 && k2.links[0].shape == sh && k2.cfg.size() == 1 && k2.cfg[0].shape == sh && text.contains ("\"slow-end\""), "A macro's shapes, and its bank's, are in what is kept of it");
        const int at = s.moduleIndex(); s.moduleNew ("OTHER"); s.moduleLoad (at); check (s.knobs[0].links.size() == 1 && s.knobs[0].links[0].shape == sh && s.bank[0][3].knob.links.size() == 1 && s.bank[0][3].knob.links[0].shape == sh && s.bank[0][3].knob.cfg[0].shape == sh, "and come back with the module");
        auto bent = juce::JSON::parse (text); bent["links"][0].getDynamicObject()->setProperty ("shape", juce::JSON::parse (R"({"curve":"from the future"})")); const auto k3 = s.knobFrom (bent); const auto again = juce::JSON::toString (s.knobVar (k3)); check (k3.links.empty() && k3.linksKept.size() == 1 && again.contains ("from the future"), "One with a shape this build cannot read does nothing, and is carried whole");
        // the example other people's tools are shown: read whole, and it does what it says
        if (const auto f = juce::File (__FILE__).getSiblingFile ("../authoring/examples/groove-to-room.json"); f.existsAsFile())
        {
            const auto eg = s.knobFrom (juce::JSON::parse (f)); Rig q; q.s->moduleNew ("EG"); const int dk = q.e.find ("kick.dry"), bk = q.e.find ("kick.send_b"); q.s->userSet (dk, 1.0f); q.s->userSet (bk, 0.0f); q.s->knobs[0] = eg; q.s->turnSnapKnob (0, 0.5f);
            check (eg.links.size() == 3 && eg.cfg.size() == 1 && eg.linksKept.isEmpty() && eg.cfgKept.isEmpty() && std::abs (q.e.target (dk) - 0.75f) < 1.0e-5f && std::abs (q.e.target (bk) - 0.7f) < 1.0e-5f, "authoring/examples/groove-to-room.json is read whole, and does what it says");
        }
        // out to a file and into another rig; and a file whose shape is wrong
        juce::String error; auto* ro = new juce::DynamicObject(); ro->setProperty ("kind", "module"); ro->setProperty ("id", s.modules[(size_t) at].id);
        const auto bundle = s.exchangeExport (juce::Array<juce::var> { juce::var (ro) }, error); const auto said = juce::JSON::toString (bundle); Rig o; const auto plan = o.s->exchangePlan (bundle, {}, {});
        check (error.isEmpty() && said.contains ("macro.shapes.v1") && plan.getProperty ("errors", juce::var()).size() == 0, "A module sent out says it needs shapes, and another Mini-J would take it" + error);
        const auto no = juce::JSON::toString (o.s->exchangePlan (juce::JSON::parse (said.replace ("slow-end", "sideways")), {}, {}));
        check (no.contains ("shape cannot be used") && no.contains (".shape"), "One whose shape is wrong is refused, and says where");
        // the end of a shaped tie, as it is written: panel, CONFIG and velocity, up and in a slot
        int caught = 0, wanted = 0;
        for (const auto& value : { juce::var (-2.0), juce::var ("far"), juce::var(), juce::var (1.01) }) for (const bool slot : { false, true }) for (auto* key : { "links", "cfg" })
        {
            auto w = juce::JSON::parse (said); auto knob = w["native"]["modules"][0]["knobs"][0]; juce::String path = "native.modules[0].knobs[0]"; if (slot) { knob = knob["bank"]["slots"][3]["knob"]; path << ".bank.slots[3].knob"; }
            auto* tie = knob[key][0].getDynamicObject(); ++wanted; if (tie == nullptr) continue; if (value.isVoid()) tie->removeProperty ("d"); else tie->setProperty ("d", value);
            const auto p = o.s->exchangePlan (w, {}, {}); if (auto* es = p.getProperty ("errors", juce::var()).getArray()) for (auto& e : *es) if (e.getProperty ("code", "").toString() == "INVALID_TARGET" && juce::JSON::toString (e).contains (path + "." + key + "[0].d")) { ++caught; break; }
        }
        auto zero = juce::JSON::parse (said); zero["native"]["modules"][0]["knobs"][0]["links"][0].getDynamicObject()->setProperty ("d", 0);
        check (caught == wanted && wanted == 16 && o.s->exchangePlan (zero, {}, {}).getProperty ("errors", juce::var()).size() == 0, "A shaped tie whose end is missing, no number or out of range is refused at its place (" + juce::String (caught) + " of " + juce::String (wanted) + "); an end at nothing with a start that is not is taken");
    }
    std::printf (bad == 0 ? "DRY AND THE SHAPES: ALL CHECKS PASSED\n" : "DRY AND THE SHAPES: %d FAILED\n", bad); return bad;
}
