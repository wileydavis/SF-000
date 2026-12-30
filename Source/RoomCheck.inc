// (StackCheck.cpp) A module's own room, and the room heard again by the room.
//   Mini-J --roomcheck                                   every check, in libraries of its own
//   Mini-J --roombind IN.sf000 OUT.sf000 ROOM.wav [NAME] gives a module a convolution of that file, and puts REGEN and DAMPING on its SPACE macro
//                                                       (REVERB or GALAXY for the file: that reverb, and its macros as they are)
//   Mini-J --roomplay IN.sf000 OUTDIR [SCORE]            plays a module as a listening test does, the room alone beside the whole
struct Library      // a library of its own, on disk, with the instrument that has it open
{
    explicit Library (const juce::File& at, int block = 128) : dir (at), n (block)
    {
        dir.createDirectory(); Session::stateFileForTests = dir.getChildFile ("session.json");
        e.prepare (48000.0, block); s = std::make_unique<Session> (e, true); s->userSet (cx::kGlide, 0.0f); b.setSize (2, block); wet.setSize (2, block); e.spaceTapForTests = &wet;
    }
    ~Library() { here(); s = nullptr; }
    void here() { Session::stateFileForTests = dir.getChildFile ("session.json"); }
    void play (double secs, juce::AudioBuffer<float>* all = nullptr, juce::AudioBuffer<float>* room = nullptr, int at = 0)
    {
        for (int i = 0, k = juce::roundToInt (secs * 48000.0 / n); i < k; ++i)
        {
            b.clear(); wet.clear(); const double t = threadMs(); e.render (b); const double d = threadMs() - t; ms += d; if (d > most) { most = d; mostAt = blocks * n / 48000.0; } times.push_back ((float) d); ++blocks;
            owed += n / 48000.0; if (owed >= 0.01) { owed = std::fmod (owed, 0.01); s->travelTick(); }
            for (int c = 0; c < 2; ++c) { if (all != nullptr) all->copyFrom (c, at + i * n, b, c, 0, n); if (room != nullptr) room->copyFrom (c, at + i * n, wet, c, 0, n); }
            if (real) juce::Thread::sleep (1);
        }
    }
    bool take (const juce::File& f, juce::String& why, const char* how = "copy")
    {
        here(); juce::File assets; const auto bundle = Session::exchangeReadFile (f, assets, why); auto* o = new juce::DynamicObject(); const juce::var opt (o); o->setProperty ("onConflict", how);
        got = bundle.isObject() ? s->exchangeImport (bundle, assets, opt) : juce::var(); if (assets.getFileName().startsWith ("sf000-exchange-")) assets.deleteRecursively();
        if (auto* er = got.getProperty ("errors", juce::var()).getArray(); er != nullptr && er->size() > 0) why = (*er)[0].getProperty ("message", "").toString();
        return (bool) got.getProperty ("applied", false);
    }
    bool settle() { return s->roomSettle (8000); }
    int named (const juce::String& nm) const { for (int i = 0; i < (int) s->modules.size(); ++i) if (s->modules[(size_t) i].name == nm) return i; return -1; }
    const std::vector<Engine::FileRef>& places() const { return e.heldFiles ({ 2, 0, 1 }); }
    float cfg (const char* id) const { for (auto& kv : e.getSetup ({ 2, 0, 1 })) if (kv.first == id) return kv.second; return -1.0f; }
    juce::File dir; int n; Engine e; std::unique_ptr<Session> s; juce::AudioBuffer<float> b, wet; juce::var got; double owed = 0.0, ms = 0.0, most = 0.0, mostAt = 0.0; std::vector<float> times; int blocks = 0; bool real = false;
};

static void writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, int bits = 24)
{
    f.deleteFile(); f.getParentDirectory().createDirectory(); juce::WavAudioFormat w;
    if (auto* os = f.createOutputStream().release()) { std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (os, 48000.0, (unsigned) b.getNumChannels(), bits, {}, 0)); if (wr != nullptr) wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
}
static juce::AudioBuffer<float> noiseRoom (int seed, double secs, double falls, int chans = 2)
{
    juce::Random r (seed); juce::AudioBuffer<float> b (chans, juce::roundToInt (secs * 48000.0));
    for (int c = 0; c < chans; ++c) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, (r.nextFloat() - 0.5f) * (float) std::exp (-falls * i / 48000.0));
    b.setSample (0, 0, 0.9f); return b;
}
static double levelOf (const juce::AudioBuffer<float>& b, double from, double to)
{
    double m = 0.0; const int a = juce::roundToInt (from * 48000.0), z = std::min (b.getNumSamples(), juce::roundToInt (to * 48000.0));
    for (int c = 0; c < 2; ++c) m = std::max (m, (double) b.getRMSLevel (c, a, std::max (1, z - a))); return 20.0 * std::log10 (m + 1.0e-10);
}

static int roomBindTool (const juce::StringArray& a)
{
    auto at = [] (const juce::String& p) { return juce::File::getCurrentWorkingDirectory().getChildFile (p.unquoted()); };
    if (a.size() < 3) { std::printf ("--roombind IN.sf000 OUT.sf000 ROOM.wav|REVERB|GALAXY [NAME]\n"); return 1; }
    const auto tmp = juce::File::createTempFile ("room"); int bad = 0;
    {
        Library l (tmp); juce::String why; auto& s = *l.s;
        if (! l.take (at (a[0]), why)) { std::printf ("It cannot be read: %s\n", why.toRawUTF8()); return 2; }
        s.moduleLoad ((int) s.modules.size() - 1); l.settle();
        if (a.size() > 3) s.moduleCopy (a[3].unquoted());                 // (another module: the one it was made from is left as it is, wherever both are taken in)
        // (or one of the reverbs by its name, for a module that is played on that)
        int model = 1; bool plain = false; for (int m = 0; m < kSpaceModels; ++m) if (a[2].unquoted() == spaceModelName (m)) { model = m; plain = true; }
        if (plain) s.setupByHand ({ 2, 0, 1 }, "__model", (float) model / (float) (kSpaceModels - 1));
        else if (! l.e.loadFiles ({ 2, 0, 1 }, juce::StringArray (at (a[2]).getFullPathName()))) { std::printf ("The room cannot be read.\n"); return 2; }
        // (a module's own settings for it, from the first of its snapshots that was made on a convolution)
        for (auto& k : s.knobs) { bool done = false; for (auto id : k.snaps) if (const auto* sn = s.findSnap (id); sn != nullptr && sn->hasSetup && ! done) { l.e.applySetup ({ 2, 0, 1 }, sn->retSetup[1]); for (int q = 0; q < 4; ++q) s.userSet (cx::space (model, q), sn->values[(size_t) cx::space (model, q)]); done = true; } if (done) break; }
        s.loadedByHand ({ 2, 0, 1 });
        for (int k = 0; k < Session::kMacroKnobs; ++k)
            if (! plain && s.knobs[(size_t) k].name.containsIgnoreCase ("SPACE"))
                for (auto* id : { "regen", "damping" })
                {
                    bool has = false; for (auto& c : s.knobs[(size_t) k].cfg) has = has || c.id == id;
                    if (! has) { MacroKnob::CfgLink c; c.kind = 2; c.slot = 1; c.fx = "CONVOLUTION"; c.id = id; c.amount = 1.0f; s.knobs[(size_t) k].cfg.push_back (c); }
                }
        const auto out = at (a[1]); out.deleteFile();
        if (! s.moduleExport (out, why)) { std::printf ("Not exported: %s\n", why.toRawUTF8()); bad = 2; }
        else std::printf ("%s\n%s\n", s.moduleName().toRawUTF8(), s.moduleNeedsSay (s.moduleIndex()).toRawUTF8());
    }
    tmp.deleteRecursively(); return bad;
}

// the smallest whole one there is: a room, a sample of its own on track 2, a macro on SPACE and a stack of two
static int roomExampleTool (const juce::StringArray& a)
{
    auto at = [] (const juce::String& p) { return juce::File::getCurrentWorkingDirectory().getChildFile (p.unquoted()); };
    if (a.size() < 2) { std::printf ("--roomexample OUT.sf000 ROOM.wav\n"); return 1; }
    const auto tmp = juce::File::createTempFile ("room"); int bad = 0;
    {
        const auto tick = tmp.getSiblingFile (tmp.getFileName() + "-media").getChildFile ("TICK.wav");
        { juce::Random r (7); juce::AudioBuffer<float> b (1, 9600); for (int i = 0; i < 9600; ++i) b.setSample (0, i, (float) ((0.5 * std::sin (i * 0.42) + 0.5 * (r.nextFloat() - 0.5)) * std::exp (-i / 700.0))); writeWav (tick, b, 16); }
        Library l (tmp); auto& s = *l.s; juce::String why; s.moduleNew ("ROOM EXAMPLE"); l.settle(); s.moduleTempo (126.0);
        l.e.loadFiles ({ 2, 0, 1 }, juce::StringArray (at (a[1]).getFullPathName())); s.loadedByHand ({ 2, 0, 1 });
        const int two = mini::laneAt (1); l.e.loadFile (two, tick); s.loadedByHand ({ 0, two, 0 });
        for (auto& sp : l.e.setupParams ({ 0, two, 0 })) if (sp.id == "model") if (const int k = sp.choices.indexOf ("SAMPLE"); k >= 0) { s.setupByHand ({ 0, two, 0 }, "model", (float) k / (float) (sp.choices.size() - 1)); break; }
        for (int i = 0; i < 2; ++i) { s.userSet (cx::lane (two, cx::kSendB), i == 0 ? 0.35f : 0.7f); s.stackAdd (kFirst, s.take(), Session::kAllLanes); }
        auto& kn = s.knobs[0]; kn.name = "SPACE"; kn.depth = 1.0f; kn.cfg.clear();
        for (auto* id : { "regen", "damping" }) { MacroKnob::CfgLink c; c.kind = 2; c.slot = 1; c.fx = "CONVOLUTION"; c.id = id; c.amount = 1.0f; kn.cfg.push_back (c); }
        const auto out = at (a[0]); out.deleteFile();
        if (! s.moduleExport (out, why)) { std::printf ("Not exported: %s\n", why.toRawUTF8()); bad = 2; } else std::printf ("%s\n", s.moduleNeedsSay (s.moduleIndex()).toRawUTF8());
        tick.getParentDirectory().deleteRecursively();
    }
    tmp.deleteRecursively(); return bad;
}

//   Mini-J --roomsweep IN.sf000 [SECONDS] [MACRO ...]       one control of the room moved at a time, at the pace music has, and each
//   buffer timed: the time this thread itself worked, so a busy machine does not count. x N: what a Pi 5 takes to this machine's 1
static int roomSweepTool (const juce::StringArray& a)
{
    if (a.isEmpty()) { std::printf ("--roomsweep IN.sf000 [SECONDS] [MACRO ...]\n"); return 1; }
    const auto tmp = juce::File::createTempFile ("sweep"); const double secs = a.size() > 1 && a[1].getDoubleValue() > 0 ? a[1].getDoubleValue() : 12.0; const double pi = juce::SystemStats::getEnvironmentVariable ("MINIJ_PI", "1").getDoubleValue();
    {
        Library l (tmp); juce::String why; auto& s = *l.s;
        if (! l.take (juce::File::getCurrentWorkingDirectory().getChildFile (a[0].unquoted()), why)) { std::printf ("It cannot be read: %s\n", why.toRawUTF8()); return 2; }
        s.moduleLoad ((int) s.modules.size() - 1); l.settle(); for (auto& k : s.knobs) k.travel = Travel(); l.e.profile = true; l.e.setRunning (true);
        const Engine::Target space { 2, 0, 1 }; const double due = l.n / 48.0; const double t0 = juce::Time::getMillisecondCounterHiRes(); juce::int64 done = 0;
        std::vector<float> all, ret;
        auto run = [&] (double seconds, const std::function<void (float)>& move)
        {
            all.clear(); ret.clear(); const int n = juce::roundToInt (seconds * 48000.0 / l.n); int last = -1;
            for (int i = 0; i < n; ++i)
            {
                const double at = i * l.n / 48000.0; if (move != nullptr) if (const int step = (int) (at * 100.0); step != last) { last = step; const double p = std::fmod (at, 4.0) / 4.0; move ((float) (p < 0.5 ? 2.0 * p : 2.0 - 2.0 * p)); }
                l.b.clear(); const double r0 = l.e.profRet, t = threadMs(); l.e.render (l.b); all.push_back ((float) (threadMs() - t)); ret.push_back ((float) ((l.e.profRet - r0) * 1000.0));
                ++done; while (juce::Time::getMillisecondCounterHiRes() - t0 < (double) done * due - 4.0) juce::Thread::sleep (1);        // (the room is built again by the clock on the wall)
            }
        };
        auto say = [&] (const juce::String& what, unsigned swaps)
        {
            auto v = all; std::sort (v.begin(), v.end()); auto w = ret; std::sort (w.begin(), w.end()); double sum = 0; for (float x : v) sum += x; int late = 0, hot = 0; for (float x : v) { late += x * pi > due; hot += x * pi > 0.8 * due; }
            auto q = [&] (const std::vector<float>& z, double p) { return 100.0 * pi * z[(size_t) juce::jlimit (0, (int) z.size() - 1, (int) (p * (double) z.size()))] / due; };
            // (the buffer the reverb's block line falls in comes every 32nd: what the returns take there, a slow one of a few of them, clear of a stray hold-up)
            double line = 0.0; const int per = std::max (1, 4096 / l.n); for (int p = 0; p < per; ++p) { std::vector<float> z; for (size_t i = (size_t) p; i < ret.size(); i += (size_t) per) z.push_back (ret[i]); std::sort (z.begin(), z.end()); if (! z.empty()) line = std::max (line, 100.0 * pi * z[z.size() * 8 / 10] / due); }
            std::printf ("%-12s returns' heaviest buffer %5.1f %%   mean %5.1f %%  1 in 100 %5.1f  1 in 1000 %5.1f  longest %6.1f %%   returns 1 in 1000 %5.1f   over 80 %%: %4d  over: %4d   new rooms %4.1f a second\n", what.toRawUTF8(), line, 100.0 * pi * sum / (double) v.size() / due, q (v, 0.99), q (v, 0.999), 100.0 * pi * v.back() / due, q (w, 0.999), hot, late, swaps / secs);
            std::fflush (stdout);
        };
        auto sweep = [&] (const juce::String& what, const std::function<void (float)>& move, float back) { run (1.5, nullptr); const auto s0 = sf::Convolver::swaps.load(); run (secs, move); say (what, sf::Convolver::swaps.load() - s0); if (move != nullptr) move (back); };
        for (int k = 0; k < 16; ++k) if (s.knobs[(size_t) k].name.equalsIgnoreCase ("SPACE")) s.turnSnapKnob (k, 0.6f);
        std::printf ("%s, SPACE is %s, %d samples a buffer, %.0f s each\n", s.moduleName().toRawUTF8(), l.e.spaceModel() == 1 ? "CONVOLUTION" : "another", l.n, secs);
        run (3.0, nullptr); sweep ("(nothing)", nullptr, 0.0f);
        for (int i = 2; i < a.size(); ++i) for (int k = 0; k < 16; ++k) if (s.knobs[(size_t) k].name.equalsIgnoreCase (a[i])) sweep (a[i], [&, k] (float v) { s.turnSnapKnob (k, v); }, a[i].equalsIgnoreCase ("SPACE") ? 0.6f : 0.0f);
        for (auto* id : { "ret.conv_dark", "ret.conv_size", "ret.conv_decay", "ret.conv_duck" }) if (const int c = l.e.find (id); c >= 0) { const float was = l.e.target (c); sweep (juce::String (id).fromFirstOccurrenceOf ("conv_", false, false).toUpperCase(), [&, c] (float v) { s.userSet (c, v); }, was); s.userSet (c, was); }
        for (auto* id : { "regen", "damping", "lo_cut", "width" }) { const float was = l.cfg (id); sweep (juce::String (id).toUpperCase(), [&, id] (float v) { l.e.setSetup (space, id, v); }, was); l.e.setSetup (space, id, was); }
    }
    tmp.deleteRecursively(); return 0;
}

static int roomPlayTool (const juce::StringArray& a)
{
    auto at = [] (const juce::String& p) { return juce::File::getCurrentWorkingDirectory().getChildFile (p.unquoted()); };
    if (a.size() < 2) { std::printf ("--roomplay IN.sf000 OUTDIR [rise|throw|slow|edge|long|kill]\n"); return 1; }
    const auto tmp = juce::File::createTempFile ("room"), out = at (a[1]); const juce::String score = a.size() > 2 ? a[2] : juce::String ("rise"); const bool noRegen = a.contains ("noregen");
    {
        Library l (tmp); juce::String why; auto& s = *l.s;
        if (! l.take (at (a[0]), why)) { std::printf ("It cannot be read: %s\n", why.toRawUTF8()); return 2; }
        s.moduleLoad ((int) s.modules.size() - 1); l.settle(); if (s.roomSays().isNotEmpty()) std::printf ("%s\n", s.roomSays().toRawUTF8());
        for (auto& k : s.knobs) if (noRegen) k.cfg.erase (std::remove_if (k.cfg.begin(), k.cfg.end(), [] (const auto& c) { return c.id == "regen" || c.id == "damping"; }), k.cfg.end());
        auto to = [&] (const char* nm, float v) { for (int k = 0; k < 16; ++k) if (s.knobs[(size_t) k].name.equalsIgnoreCase (nm)) s.turnSnapKnob (k, v); };
        l.play (0.4); l.e.setRunning (true);
        for (auto* st : { "TIDE", "FIELD", "ROLL" }) to (st, 0.5f);
        to ("WEIGHT", 0.85f); to ("FLUX", 0.32f); to ("RIDE", 0.18f); to ("GRAIN", 0.80f); to ("SPACE", 0.20f);
        const double bar = 240.0 / l.e.tempo(); const int bars = score == "long" ? juce::roundToInt (660.0 / bar) : 44; const double step = bar / 16.0;
        const int total = juce::roundToInt (bars * bar * 48000.0) + 48000; juce::AudioBuffer<float> all (2, total), room (2, total); all.clear(); room.clear();
        std::array<float, 4> sends {}; int pos = 0;
        auto ramp = [] (double x, double a0, double a1, double v0, double v1) { return (float) (v0 + (v1 - v0) * juce::jlimit (0.0, 1.0, (x - a0) / (a1 - a0))); };
        l.ms = l.most = 0.0; l.blocks = 0; l.times.clear();
        for (int i = 0; i < bars * 16; ++i)
        {
            const double b = i / 16.0; float sp = 0.2f;
            if (score == "rise")  sp = b < 4 ? 0.2f : b < 12 ? ramp (b, 4, 12, 0.2, 0.75) : b < 16 ? ramp (b, 12, 16, 0.75, 1.0) : b < 32 ? 1.0f : 0.0f;
            if (score == "throw") sp = std::fmod (b, 8.0) >= 6.0 && std::fmod (b, 8.0) < 7.0 ? 1.0f : 0.1f;
            if (score == "slow")  sp = b < 36 ? ramp (b, 0, 36, 0.0, 1.0) : ramp (b, 36, 40, 1.0, 0.0);
            if (score == "edge")  sp = b < 40 ? 0.94f + 0.05f * (float) std::sin (b * 1.3) : 0.0f;
            if (score == "long" || score == "kill")  sp = b < bars - 8 ? 1.0f : 0.0f;
            to ("SPACE", sp);
            if (score == "rise") { to ("RIDE", b < 18 ? 0.18f : b < 22 ? ramp (b, 18, 22, 0.18, 1.0) : ramp (b, 22, 24, 1.0, 0.18)); to ("GRAIN", b < 20 ? 0.8f : (float) (0.5 + 0.45 * std::sin ((b - 20) * 1.6))); }
            if (score == "long") { to ("RIDE", (float) (0.6 + 0.4 * std::sin (b * 0.7))); to ("GRAIN", (float) (0.5 + 0.5 * std::sin (b * 0.33))); }
            // (the three that feed it are put out for eight bars, the kick left dry)
            const bool out3 = (score == "rise" && b >= 24 && b < 32) || (score == "long" && b >= bars - 24 && b < bars - 8);
            for (int c = 1; c < 4; ++c) { const int m = cx::lane (mini::laneAt (c), cx::kMute); if ((l.e.target (m) > 0.5f) != out3) s.userSet (m, out3 ? 1.0f : 0.0f); }
            if (score == "kill" && b >= 24 && b < 24.05) l.e.clearTails = true;
            l.play (step, &all, &room, pos); pos += juce::roundToInt (step * 48000.0 / l.n) * l.n;
        }
        writeWav (out.getChildFile (score + (noRegen ? "_before" : "") + ".wav"), all); writeWav (out.getChildFile (score + (noRegen ? "_before" : "") + "_room_only.wav"), room);
        std::printf ("%s: SPACE is %s; sound %.1f %% of the time there is, the longest block %.0f %% of its own, at %.1f s; one in a thousand is over %.0f %%\n", score.toRawUTF8(), l.e.spaceModel() == 1 ? "CONVOLUTION" : "another", 100.0 * l.ms / (l.blocks * 128 / 48.0), 100.0 * l.most / (128 / 48.0), l.mostAt, [&] { std::sort (l.times.begin(), l.times.end()); return 100.0 * l.times[l.times.size() * 999 / 1000] / (128 / 48.0); }());
    }
    tmp.deleteRecursively(); return 0;
}

int roomCheck()
{
    int bad = 0;
    auto check = [&bad] (bool ok, const juce::String& what) { std::printf ("  %s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); std::fflush (stdout); if (! ok) ++bad; };
    const auto top = juce::File::createTempFile ("rooms"); top.createDirectory();
    const Engine::Target space { 2, 0, 1 };
    // three files, two of them by one name and not the same
    const auto hall = top.getChildFile ("media/one/ROOM.wav"), cave = top.getChildFile ("media/two/ROOM.wav"), other = top.getChildFile ("media/PLATE.wav"), hit = top.getChildFile ("media/HIT.wav");
    writeWav (hall, noiseRoom (1, 2.0, 3.0)); writeWav (cave, noiseRoom (2, 1.2, 5.0)); writeWav (other, noiseRoom (3, 0.8, 9.0)); writeWav (hit, noiseRoom (4, 0.3, 30.0));
    const auto file = top.getChildFile ("A.sf000"), fileB = top.getChildFile ("B.sf000");
    juce::String why;
    {
        Library l (top.getChildFile ("maker")); auto& s = *l.s;
        s.moduleNew ("HALL"); l.settle(); const int A = s.moduleIndex();
        check (s.moduleRoom (A).isObject() && l.e.spaceModel() == 0 && l.places().empty(), "A new module has a room of its own, and it is the plain one");
        l.e.loadFiles (space, juce::StringArray (hall.getFullPathName())); s.loadedByHand (space); l.play (0.3);
        s.userSet (cx::space (1, 1), 0.62f); s.setupByHand (space, "width", 0.7f);
        const auto kept = l.places();
        check (l.e.spaceModel() == 1 && kept.size() == 1 && s.moduleRoom (A).getProperty ("space", "").toString() == "CONVOLUTION" && std::abs ((float) s.moduleRoom (A).getProperty ("setup", juce::var()).getProperty ("width", 0.0) - 0.7f) < 1.0e-4f, "A file put on SPACE is the module's room, and what is turned there after is kept with it");
        // a second: two places, by the same name, and another reverb after
        s.moduleNew ("CAVE"); l.settle(); const int B = s.moduleIndex();
        check (l.e.spaceModel() == 0 && l.places().empty(), "The next new one does not have the first one's room");
        s.setupByHand (space, "__model", 0.5f); s.setupByHand (space, "place", 2.0f / 7.0f); l.e.loadFiles (space, juce::StringArray (cave.getFullPathName())); s.loadedByHand (space);
        s.setupByHand (space, "place", 4.0f / 7.0f); l.e.loadFiles (space, juce::StringArray (other.getFullPathName())); s.loadedByHand (space);
        s.setupByHand (space, "bands", 1.0f); s.setupByHand (space, "b1_place", 3.0f / 8.0f); s.setupByHand (space, "b3_place", 5.0f / 8.0f); s.roomBind(); l.play (0.5);
        const auto two = l.places();
        s.moduleNew ("STARS"); l.settle(); s.setupByHand (space, "__model", 1.0f); const int G = s.moduleIndex(); l.play (0.2);
        check (l.e.spaceModel() == 2, "A third is on GALAXY");
        // ---- there and back
        s.moduleLoad (A); const bool now = ! s.roomComing(); l.settle(); l.play (0.2);
        check (l.e.spaceModel() == 1 && l.places() == kept && std::abs (l.e.target (cx::space (1, 1)) - 0.62f) < 1.0e-5f && std::abs (l.cfg ("width") - 0.7f) < 1.0e-4f && l.cfg ("bands") < 0.5f, juce::String ("The first again, from GALAXY: its reverb, its file, its knobs and its CONFIG") + (now ? " (at once)" : ""));
        s.moduleLoad (B); l.settle(); l.play (0.2);
        check (l.places() == two && l.cfg ("bands") > 0.5f && std::abs (l.cfg ("place") - 4.0f / 7.0f) < 1.0e-4f && std::abs (l.cfg ("b1_place") - 3.0f / 8.0f) < 1.0e-4f, "The second: both its places, and its bands from each");
        // ---- another asked for while one is on its way, with the music on
        s.moduleLoad (G); l.settle(); l.e.setRunning (true); l.play (0.2); s.moduleLoad (A); s.moduleLoad (B); s.moduleLoad (G); s.moduleLoad (A); check (l.settle() && l.places() == kept && s.moduleIndex() == A, "Four asked for in a row: the last of them is what is in");
        s.moduleLoad (B); const bool waits = s.roomComing(); l.play (0.05); const bool old = ! waits || l.places() == kept; l.settle(); check (waits && old && l.places() == two, "While one is read the last goes on in its own"); l.e.setRunning (false);
        // ---- started before it is ready: the first note waits for it
        s.moduleLoad (G); l.settle(); s.moduleLoad (A); l.e.setRunning (true); check (! s.roomComing() && l.e.spaceModel() == 1 && l.places() == kept, "RUN pressed at once: the room is in before the first note"); l.e.setRunning (false);
        // ---- kept while it is not in
        s.moduleLoad (G); l.settle(); s.save(); s.tickForTests(); l.play (0.1);
        check (juce::File (kept[0].files[0]).existsAsFile() && juce::File (two[0].files[0]).existsAsFile() && kept[0].files[0] != two[0].files[0], "The files of modules that are not in are kept, two by one name apart");
        // ---- what a player does to it is not the module's
        s.moduleLoad (A); l.settle(); const auto before = juce::JSON::toString (s.moduleRoom (A)); auto& kn = s.knobs[0]; kn.name = "WASH"; { MacroKnob::CfgLink c; c.kind = 2; c.slot = 1; c.fx = "CONVOLUTION"; c.id = "regen"; c.amount = 1.0f; kn.cfg = { c }; }
        s.turnSnapKnob (0, 0.9f); l.play (0.2); s.moduleLoad (G); l.settle(); check (juce::JSON::toString (s.moduleRoom (A)) == before && l.cfg ("regen") < 0.0f, "A macro turned up on it is not written into it");
        s.moduleLoad (A); l.settle(); s.turnSnapKnob (0, 0.0f);
        // ---- a copy, a duplicate, and what it says it needs
        const int dup = s.moduleSaveCopy (A); s.moduleLoad (G); l.settle(); s.moduleLoad (dup); l.settle(); check (l.places() == kept, "A copy of it has the room too");
        s.moduleLoad (A); l.settle(); { const int c = s.moduleCopy ("AGAIN"); check (juce::JSON::toString (s.moduleRoom (c)) == juce::JSON::toString (s.moduleRoom (A)), "And SAVE AS"); s.moduleLoad (A); l.settle(); }
        const auto needs = s.moduleNeeds (B); check (needs.size() == 2 && needs[0].bytes > 1000, "What a module needs is told before it is sent: " + s.moduleNeedsSay (B).fromLastOccurrenceOf ("\n", false, false));
        // ---- out: the one that is in, and one that is not
        check (s.moduleExport (file, why), "The one in is sent out " + why);
        { auto* o = new juce::DynamicObject(); o->setProperty ("kind", "module"); o->setProperty ("id", s.modules[(size_t) B].id); juce::Array<juce::var> r; r.add (juce::var (o)); const auto bundle = s.exchangeExport (r, why); auto* as = bundle.getProperty ("assets", juce::var()).getArray();
          check (why.isEmpty() && as != nullptr && as->size() == 2 && (*as)[0].getProperty ("for", "").toString().contains ("place 3") && s.exchangeWriteZip (bundle, fileB, why), "One that is not in is sent with its own two files, each saying what it is for"); }
        { juce::File assets; const auto bundle = Session::exchangeReadFile (file, assets, why); const auto plan = s.exchangePlan (bundle, assets, juce::var()); check ((bool) plan.getProperty ("ok", false) && plan.getProperty ("objects", juce::var())[0].getProperty ("action", "").toString() == "reuse", "Taken in again where it came from, there is nothing new in it");
          s.setupByHand (space, "width", 0.3f); const auto p2 = s.exchangePlan (bundle, assets, juce::var()); check (! (bool) p2.getProperty ("ok", true), "With the room changed since, it is not the same module"); s.setupByHand (space, "width", 0.7f); assets.deleteRecursively(); }
    }
    // ---- the originals gone, another machine
    top.getChildFile ("media").deleteRecursively(); top.getChildFile ("maker").moveFileTo (top.getChildFile ("gone"));
    {
        Library l (top.getChildFile ("taker")); auto& s = *l.s;
        check (l.take (file, why) && l.take (fileB, why), "Both are taken in by an empty library " + why);
        s.moduleLoad (l.named ("HALL")); l.settle(); l.play (0.3);
        check (l.e.spaceModel() == 1 && l.places().size() == 1 && l.places()[0].files[0].startsWith (l.dir.getFullPathName()) && std::abs (l.e.target (cx::space (1, 1)) - 0.62f) < 1.0e-5f && s.roomSays().isEmpty(), "The first is in its room, from this library's own copy");
        s.moduleLoad (l.named ("CAVE")); l.settle(); l.play (0.1); check (l.places().size() == 2 && l.cfg ("bands") > 0.5f, "The second in its two");
        const auto out = top.getChildFile ("C.sf000"); check (s.moduleExport (out, why), "And it is sent on"); s.save();
        { Library m (top.getChildFile ("third")); check (m.take (out, why), "To a third library " + why); m.s->moduleLoad (m.named ("CAVE")); m.settle(); check (m.places().size() == 2, "Where it is whole again"); }
        l.here();
        // a file lost: what plays stays, and it is said which
        s.moduleLoad (l.named ("HALL")); l.settle(); const auto hallIs = l.places(); const juce::String lost = s.moduleRoom (l.named ("CAVE")).getProperty ("places", juce::var())[0].getProperty ("files", juce::var())[0].toString(); juce::File (s.pathOf (lost)).deleteFile();
        s.moduleLoad (l.named ("CAVE")); l.settle(); check (l.places() == hallIs && s.roomSays().contains ("PLACE 3") && s.roomSays().contains ("ROOM.wav"), "A file lost: the room that plays stays, and it is said: " + s.roomSays());
        s.moduleLoad (l.named ("HALL")); l.settle(); s.save();
    }
    {
        Library l (top.getChildFile ("taker")); check (l.e.spaceModel() == 1 && l.places().size() == 1 && l.s->moduleName() == "HALL", "Closed and opened: it is in its room");
        // put away the moment a module was chosen, its room still being read
        l.s->moduleNew ("BARE"); l.settle(); l.s->moduleLoad (l.named ("HALL")); const bool w = l.s->roomComing(); l.s->save(); l.s = nullptr; { Library again (l.dir); check (w && again.e.spaceModel() == 1 && again.places().size() == 1 && again.s->moduleName() == "HALL", "Closed while its room was still on the way: opened, it is in it"); } l.s = std::make_unique<Session> (l.e, true);
        // a file that has been cut short is refused whole
        juce::File assets; auto bundle = Session::exchangeReadFile (fileB, assets, why); Library m (top.getChildFile ("fourth")); const int had = (int) m.s->modules.size();
        for (auto& f : assets.findChildFiles (juce::File::findFiles, true, "*.wav")) f.replaceWithText ("no");
        const auto r = m.s->exchangeImport (bundle, assets, juce::var()); auto* er = r.getProperty ("errors", juce::var()).getArray();
        check (! (bool) r.getProperty ("applied", true) && (int) m.s->modules.size() == had && er != nullptr && (*er)[0].getProperty ("message", "").toString().contains ("CAVE"), "A damaged file is refused and nothing is half in: " + (er != nullptr ? (*er)[0].getProperty ("message", "").toString() : juce::String()));
        assets.deleteRecursively();
        // one from before there were rooms: it plays where it is, and nothing is guessed
        juce::File a2; bundle = Session::exchangeReadFile (file, a2, why); auto* mo = bundle.getProperty ("native", juce::var()).getProperty ("modules", juce::var())[0].getDynamicObject(); mo->removeProperty ("room"); mo->setProperty ("id", "from-before"); mo->setProperty ("name", "OLD ONE"); bundle.getDynamicObject()->setProperty ("assets", juce::Array<juce::var>());
        auto& s = *m.s; m.here(); s.setupByHand (space, "__model", 1.0f); const bool in = (bool) s.exchangeImport (bundle, a2, juce::var()).getProperty ("applied", false); s.moduleLoad (m.named ("OLD ONE")); m.settle();
        check (in && m.e.spaceModel() == 2 && ! s.moduleRoom (s.moduleIndex()).isObject() && s.moduleNeedsSay (s.moduleIndex()).contains ("NO ROOM OF ITS OWN"), "A module from before has no room, takes the one it finds, and says so");
        s.moduleNew ("AFTER"); m.settle(); s.moduleLoad (m.named ("OLD ONE")); m.settle(); const bool still = ! s.moduleRoom (s.moduleIndex()).isObject(); s.roomBind(); check (still && s.moduleRoom (s.moduleIndex()).isObject(), "Until it is given one"); a2.deleteRecursively();
    }

    // ------------------------------------------------------------------------------------- REGEN in the instrument
    writeWav (hall, noiseRoom (1, 3.0, 2.0));
    auto wash = [&] (int block, float regen, const std::function<void (Library&, int)>& at, juce::AudioBuffer<float>& room)
    {
        const auto dir = top.getChildFile ("wash" + juce::String (block) + juce::String (juce::Random::getSystemRandom().nextInt (1 << 30)));
        { Library l (dir, block); auto& s = *l.s; l.real = false; s.moduleNew ("WASH"); l.settle(); l.e.loadFiles (space, juce::StringArray (hall.getFullPathName())); s.loadedByHand (space); juce::Thread::sleep (400); l.play (0.3); juce::Thread::sleep (300); l.play (0.3);
          s.setupByHand (space, "regen", regen); s.setupByHand (space, "damping", regen);
          for (int c = 0; c < 4; ++c) s.userSet (cx::lane (mini::laneAt (c), cx::kSendB), c == 0 ? 0.0f : 0.7f);
          l.e.setRunning (true); room.setSize (2, 48000 * 25); room.clear(); for (int i = 0; i < 24; ++i) { at (l, i); l.play (1.0, nullptr, &room, i * 48000); } }
        dir.deleteRecursively();
    };
    auto stopAt = [] (Library& l, int i) { if (i == 10) for (int c = 0; c < 4; ++c) l.s->userSet (cx::lane (mini::laneAt (c), cx::kMute), 1.0f); };
    juce::AudioBuffer<float> off, low, full, big;
    wash (128, 0.0f, stopAt, off); wash (128, 0.70f, stopAt, low); wash (128, 1.0f, stopAt, full);
    check (levelOf (off, 20, 24) < -80.0 && levelOf (low, 20, 24) < -80.0, "The notes stopped: with REGEN under its foot the room dies as it always did (" + juce::String (levelOf (off, 20, 24), 0) + " and " + juce::String (levelOf (low, 20, 24), 0) + " dB)");
    check (levelOf (full, 20, 24) > -45.0 && levelOf (full, 5, 24) < -10.0 && full.getMagnitude (0, full.getNumSamples()) < 0.95f, "Right up, what it holds goes on (" + juce::String (levelOf (full, 20, 24), 1) + " dB), and is held (" + juce::String (levelOf (full, 5, 10), 1) + " dB while they play)");
    {
        // (the loop alone, to the bit; and in the instrument, whose players do not fall on the same samples with other blocks, as loud over the whole)
        juce::Random r (9); std::vector<float> in (48000 * 6); for (size_t i = 0; i < in.size(); ++i) in[i] = i % 12000 < 2400 && i < 48000 * 3 ? 0.3f * (r.nextFloat() - 0.5f) : 0.0f;
        const auto ir = noiseRoom (1, 1.0, 5.0); const juce::dsp::FFT f (16); const auto cal = sf::RoomLoop::calibrate (ir.getReadPointer (0), ir.getReadPointer (1), ir.getNumSamples(), 48000.0, [&f] (float* w, int) { f.performRealOnlyForwardTransform (w, true); });
        std::vector<std::vector<float>> outs;
        for (int n : { 256, 128, 37 })
        {
            sf::Convolver c; c.prepare (48000); auto fl = sf::makeIrFilter (ir.getReadPointer (0), ir.getReadPointer (1), ir.getNumSamples()); c.offer (fl.get()); sf::RoomLoop lp; lp.prepare (48000.0);
            std::vector<float> m (256), l (in.size()), q (in.size());
            for (size_t p = 0; p < in.size(); p += (size_t) n) { const int k = (int) std::min ((size_t) n, in.size() - p); std::copy_n (in.begin() + (long) p, k, m.begin()); lp.ask (1.0f, 1.0f, cal, false); lp.feed (m.data(), k); c.process (m.data(), l.data() + p, q.data() + p, k); lp.take (l.data() + p, q.data() + p, k); }
            c.releaseAll(); outs.push_back (l);
        }
        check (outs[0] == outs[1] && outs[1] == outs[2] && *std::max_element (outs[0].begin(), outs[0].end()) > 0.01f, "The loop is the same to the bit in blocks of 256, 128 and 37");
        wash (512, 1.0f, stopAt, big); const double d = levelOf (big, 3, 23) - levelOf (full, 3, 23); check (std::abs (d) < 1.5, "In the instrument, with blocks of 512, it is as loud (" + juce::String (d, 2) + " dB)");
    }
    wash (128, 1.0f, [&] (Library& l, int i) { stopAt (l, i); if (i == 14) l.e.clearTails = true; }, big); check (levelOf (big, 15, 24) < -100.0, "KILL: none of it comes back (" + juce::String (levelOf (big, 15, 24), 0) + " dB)");
    wash (128, 1.0f, [&] (Library& l, int i) { stopAt (l, i); if (i == 14) l.s->setupByHand ({ 2, 0, 1 }, "regen", 0.0f); }, big); check (levelOf (big, 22, 24) < -75.0 && levelOf (big, 14, 15) < levelOf (big, 13, 14) + 1.0, "Brought down it dies away as the room does (" + juce::String (levelOf (big, 22, 24), 0) + " dB)");
    wash (128, 1.0f, [&] (Library& l, int i) { stopAt (l, i); if (i == 13) l.s->setupByHand ({ 2, 0, 1 }, "freeze", 1.0f); if (i == 16) l.s->setupByHand ({ 2, 0, 1 }, "freeze", 0.0f); }, big); check (levelOf (big, 14, 16) > -45.0 && levelOf (big, 22, 24) < levelOf (big, 14, 16) - 25.0, "FREEZE holds it by itself, and let go does not bring the old wash back (" + juce::String (levelOf (big, 14, 16), 0) + ", then " + juce::String (levelOf (big, 22, 24), 0) + " dB)");
    wash (128, 1.0f, [&] (Library& l, int i) { if (i == 0) l.e.setRunning (false); }, big); check (levelOf (big, 2, 24) < -150.0, "From silence, silence (" + juce::String (levelOf (big, 2, 24), 0) + " dB)");

    Session::stateFileForTests = juce::File(); top.deleteRecursively();
    std::printf (bad == 0 ? "A MODULE'S ROOM: ALL CHECKS PASSED\n" : "A MODULE'S ROOM: %d FAILED\n", bad); return bad;
}

int roomCommand (const juce::StringArray& args)
{
    auto after = [&] (const char* w) { juce::StringArray r (args); r.removeRange (0, args.indexOf (w) + 1); return r; };
    if (args.contains ("--roombind")) return roomBindTool (after ("--roombind"));
    if (args.contains ("--roomexample")) return roomExampleTool (after ("--roomexample"));
    if (args.contains ("--roomsweep")) return roomSweepTool (after ("--roomsweep"));
    if (args.contains ("--roomplay")) return roomPlayTool (after ("--roomplay"));
    return roomCheck();
}
