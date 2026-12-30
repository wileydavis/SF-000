// Mini-J's own checks, with no screen and no sound device: the four lanes and nothing of the other seven, and the front
// panel's behaviour as the board will drive it (MiniPanel.h).    Mini-J --minicheck    (or, of the SF-000 build: --mini --minicheck)
#include "MiniPanel.h"
#include "Engine.h"
#include <cstdio>

namespace sf0
{
int miniCheck()
{
    int bad = 0;
    auto check = [&bad] (bool ok, const char* what) { std::printf ("  %s  %s\n", ok ? "ok  " : "FAIL", what); if (! ok) ++bad; };
    if (! mini::on) { std::printf ("--minicheck is Mini-J's: run it with --mini\n"); return 1; }

    // ---- which lanes
    check (juce::String (lanes()[(size_t) mini::laneAt (0)].slug) == "kick" && juce::String (lanes()[(size_t) mini::laneAt (1)].slug) == "closed_hat"
           && juce::String (lanes()[(size_t) mini::laneAt (2)].slug) == "bass" && juce::String (lanes()[(size_t) mini::laneAt (3)].slug) == "lead", "The four lanes are the kick, the hat and two that play notes");
    check (laneNumber (mini::laneAt (0)) == 1 && laneNumber (mini::laneAt (3)) == 4 && laneAtNumber (2) == mini::laneAt (1), "They are numbered 1 to 4");
    bool every = true;
    for (int n = 1; n <= kLanes; ++n) every = every && laneAtNumber (n) >= 0 && laneNumber (laneAtNumber (n)) == n;
    check (every, "Every lane, shown or not, still has one number and one only");
    check (Session::bankOf (mini::laneAt (0)) == 0 && Session::bankOf (mini::laneAt (1)) == 0 && Session::bankOf (mini::laneAt (2)) == 1 && Session::bankOf (mini::laneAt (3)) == 1, "Two of them are the left bank's and two the right's");
    check (Session::homeDir().getFileName() == "Mini-J" && Session::usualRecordingsDir().getFileName() == "Mini-J", "Its library and its recordings are in folders of its own");

    // ---- what is played
    Engine e;
    e.prepare (48000.0, 256);
    Session ses (e, false);
    juce::AudioBuffer<float> b (2, 256);
    auto run = [&] (int blocks) { float pk = 0.0f; for (int i = 0; i < blocks; ++i) { b.clear(); e.render (b); pk = std::max (pk, b.getMagnitude (0, 256)); } return pk; };
    e.setRunning (true);
    const float loud = run (1500);
    bool silent = true, heard = true;
    for (int l = 0; l < kLanes; ++l)
    {
        const bool any = e.mixDb[(size_t) l].load() > -90.0f;
        if (mini::hides (l)) silent = silent && ! any; else heard = heard && any;
    }
    check (loud > 0.01f && heard, "All four lanes sound as it comes up");
    check (silent, "None of the other seven makes a sound");
    e.set (cx::lane (laneAtNumber (5), cx::kSolo), 1.0f, 0.0);
    check (run (400) > 0.01f, "A solo left on a lane it does not have silences nothing");
    e.set (cx::lane (laneAtNumber (5), cx::kSolo), 0.0f, 0.0);
    for (auto& s : ses.library) { ses.recall (s.id); run (40); }
    check (run (400) > 0.01f, "Recalling every snapshot leaves it playing");

    // ---- the panel
    juce::uint32 now = 1000;
    int runs = 0, nexts = 0;
    {
        MiniPanel p (ses);
        p.onRun = [&] { ++runs; }; p.onNextModule = [&] { ++nexts; };
        auto press = [&] (int c, juce::uint32 ms) { p.knob (c, true, now); now += ms; p.tick (now); p.knob (c, false, now); now += 50; };
        auto tap = [&] (int c, juce::uint32 ms) { p.key (c, true, now); now += ms; p.tick (now); p.key (c, false, now); now += 50; };
        ses.userSet (cx::kGlide, 0.0f);

        bool stacks = true, second = true;
        for (int c = 0; c < 4; ++c) { stacks = stacks && ses.knobLive (MiniPanel::stackOf (c)) && ses.knobLive (c); second = second && ses.slotHolds (c, 1); }
        check (stacks && second, "The module it comes with has a stack and two macros in every column");
        const int l3 = mini::laneAt (2);
        const float s0 = e.target (cx::kSnap + MiniPanel::stackOf (2));
        p.turn (2, 0.5f);
        check (p.mode (2) == MiniPanel::stack && std::abs (e.target (cx::kSnap + MiniPanel::stackOf (2)) - s0 - 0.5f) < 1.0e-4f, "An encoder begins on its stack, and turns it");
        press (2, 80);
        const float m0 = e.mixFader (l3);
        p.turn (2, -0.1f);
        check (p.mode (2) == MiniPanel::level && std::abs (e.mixFader (l3) - (m0 - 0.1f)) < 1.0e-4f, "Pressed, it is the lane's level");
        press (2, 80);
        bool params = p.mode (2) == MiniPanel::parameter;
        const char* const want[] = { "GATE", "DENS", "FILT", "CUT", "RES", "ENV", "CHAR", "DRIVE", "TUNE", "SND A", "SND B" };
        for (int i = 0; i < MiniPanel::kParams; ++i)
        {
            const int ctl = p.control (2);
            const float v0 = ctl >= 0 ? e.target (ctl) : 0.0f, by = v0 > 0.5f ? -0.2f : 0.2f;
            p.turn (2, by);
            params = params && ctl >= 0 && p.says (2) == want[i] && std::abs (e.target (ctl) - v0 - by) < 1.0e-4f;
            tap (2, 60);
        }
        check (params && p.param (2) == 0, "Pressed again, its key steps it through the eleven, GATE to SND B, and round");
        for (int k = 0; k < 4 && p.mode (0) != MiniPanel::parameter; ++k) press (0, 80);
        check (p.says (0) == "GATE" && p.detail (0) == "DECAY", "On a drum the first is GATE as well, and is its DECAY");
        for (int k = 0; k < 6; ++k) tap (0, 60);
        check (p.says (0) == "CHAR" && p.detail (0) == "CHARACTER", "On KICK FORGE the seventh is its CHARACTER");
        press (2, 80);
        check (p.mode (2) == MiniPanel::stack, "A third press is the stack again");
        // ---- held: its lane out on the beat, and a press brings it back on one
        {
            const int m0 = MiniPanel::muteOf (0), m3 = MiniPanel::muteOf (3);
            auto to = [&] (double in) { int k = 0; do { run (1); p.tick (now); } while (++k < 5000 && std::abs (e.songPos() - std::floor (e.songPos()) - in) > 0.02); };      // (to that much of a beat past one)
            auto when = [&] (int ctl, bool on) { for (int k = 0; k < 5000; ++k) { if ((e.target (ctl) > 0.5f) == on) { p.tick (now); return e.songPos(); } run (1); } return -1.0; };
            const double aBlock = 256.0 / 48000.0 * 3.0;       // (a buffer in beats, at 180 at the most)
            const auto mode = p.mode (0);
            to (0.3); const double beat = std::floor (e.songPos()) + 1.0;
            press (0, 600);
            const bool waits = p.waits (0) && ! p.muted (0) && e.target (m0) < 0.5f;
            const double at = when (m0, true);
            check (waits && std::abs (at - beat) <= 3.0 * aBlock && p.muted (0) && ! p.waits (0) && p.mode (0) == mode, "Held, an encoder mutes its lane on the next beat, and its mode stays as it was");
            run (600);
            check (e.mixDb[(size_t) mini::laneAt (0)].load() < -60.0f && e.mixDb[(size_t) mini::laneAt (3)].load() > -60.0f, "It is out, and the others play on");
            press (3, 600); (void) when (m3, true);
            const float s3 = e.target (cx::kSnap + MiniPanel::stackOf (3)); p.turn (3, s3 > 0.5f ? -0.2f : 0.2f);
            check (std::abs (std::abs (e.target (cx::kSnap + MiniPanel::stackOf (3)) - s3) - 0.2f) < 1.0e-4f && p.muted (3), "A muted lane's encoder still turns, and it stays out");
            to (0.2); const double back = std::floor (e.songPos()) + 1.0;
            p.knob (0, true, now); now += 60; run (12); p.knob (3, true, now); p.knob (0, false, now); p.knob (3, false, now);
            const bool still = p.muted (0) && p.muted (3);
            const double b0 = when (m0, false), b3 = when (m3, false);
            check (still && b0 == b3 && std::abs (b0 - back) <= 3.0 * aBlock && p.mode (0) == mode, "Two of them pressed inside a beat come back together on the next, with no change of mode");
            run (600);
            check (e.mixDb[(size_t) mini::laneAt (0)].load() > -60.0f, "And it is heard again");
            to (0.2); press (0, 600); press (0, 60); run (600);
            check (e.target (m0) < 0.5f && ! p.waits (0), "Pressed again before its beat comes, it is not muted after all");
            to (0.2); press (0, 600); e.setRunning (false); run (4); p.tick (now);
            check (p.muted (0) && ! p.waits (0), "Stopped before the beat came, it is muted all the same");
            press (0, 60);
            check (! p.muted (0), "And stopped, a press brings it back at once");
            e.setRunning (true); run (20);
        }
        p.knob (1, true, now); p.turn (1, 0.01f); now += 700; p.tick (now); p.knob (1, false, now);
        check (p.mode (1) == MiniPanel::stack, "Turned while it is down, it is a turn and not a press");

        p.fader (3, 0.6f);
        check (std::abs (e.target (cx::kSnap + 3) - 0.6f) < 1.0e-4f, "A fader is its macro");
        tap (3, 60);
        check (p.slot (3) == 1 && ses.knobs[3].name == "SPACE", "A tap of its key brings up the next macro");
        tap (3, 60);
        check (p.slot (3) == 0, "And the next tap comes round to the first");
        p.fader (3, 0.0f);

        p.key (1, true, now); now += 250; p.tick (now);
        const bool fx = e.punchOn (1) || e.punch.want[Punch::kImpact].load();
        p.key (1, false, now);
        check (fx && ! e.punch.want[Punch::kImpact].load() && p.slot (1) == 0, "Held on the stack, a key is its live effect, and letting go is not a tap");
        press (3, 80);
        const int mute = cx::lane (mini::laneAt (3), cx::kMute);
        p.key (3, true, now); now += 250; p.tick (now);
        const bool out = e.target (mute) > 0.5f;
        p.key (3, false, now);
        check (out && e.target (mute) < 0.5f, "Held on the level, a key drops the lane out and lets it back");
        ses.userSet (mute, 1.0f);
        p.key (3, true, now); now += 250; p.tick (now); p.key (3, false, now);
        check (e.target (mute) > 0.5f, "A lane that was muted already is left muted");
        ses.userSet (mute, 0.0f);

        p.key (0, true, now); now += 60; p.key (3, true, now); now += 400; p.tick (now); p.key (0, false, now); p.key (3, false, now);
        check (runs == 1 && nexts == 0 && ! e.punch.want[Punch::kRiser].load() && p.slot (3) == 0, "The two outer keys together run and stop it, and do nothing else");
        p.key (2, true, now); now += 60; p.key (1, true, now); p.key (2, false, now); p.key (1, false, now);
        check (runs == 1 && nexts == 1, "The two inner keys together bring the next module");

        // ---- the tempo
        {
            const int c4 = p.slot (3); const auto m1 = p.mode (1); const float f2 = e.target (cx::kSnap + MiniPanel::stackOf (1)); const auto hand = e.tempoHand.load();
            ses.userSet (cx::kTempo, tempoToValue (132.0));
            p.key (0, true, now); now += 60; p.key (1, true, now); now += 400; p.tick (now);
            auto shown = [&] { juce::String s; for (int c = 0; c < 4; ++c) { int n = 0; for (int i = 0; i < MiniPanel::kRing; ++i) n += p.ringAt (c, i) > 0.5f; s << n; } return s; };
            const bool figures = p.tempoUp() && shown() == "1320" && ! e.punch.want[Punch::kRiser].load() && ! e.punch.want[Punch::kImpact].load();
            p.turn (2, 3 * MiniPanel::kClick); const auto a = shown(); p.turn (1, -MiniPanel::kClick); const auto b2 = shown(); p.turn (3, 4 * MiniPanel::kClick); const auto c2 = shown();
            for (int k = 0; k < 12; ++k) p.turn (2, 0.25f * MiniPanel::kClick); const auto d2 = shown();
            for (int k = 0; k < 40; ++k) p.turn (1, MiniPanel::kClick); const bool most = std::abs (e.tempo() - 200.0) < 0.05;
            press (2, 80); p.turn (0, 0.5f);
            check (figures && a == "1350" && b2 == "1250" && c2 == "1254" && d2 == "1284" && most, "The left two keys together: the rings are the tempo's figures, and the encoders turn it by tens, ones and tenths");
            for (int k = 0; k < 6; ++k) { p.key (3, true, now); p.key (3, false, now + 40); now += 480 + (k % 2 ? 6 : -6); }
            check (std::abs (e.tempo() - 125.0) < 1.6, "Key 4 tapped along sets it");
            p.key (0, false, now); p.key (1, false, now); now += 50;
            check (! p.tempoUp() && p.slot (3) == c4 && p.slot (0) == 0 && p.slot (1) == 0 && p.mode (1) == m1 && e.target (cx::kSnap + MiniPanel::stackOf (1)) == f2 && e.tempoHand.load() != hand, "Let go, everything is as it was, and nothing else has moved");
        }
        // ---- whose tempo it is
        {
            e.setRunning (false); run (4);
            const int first = ses.moduleIndex(); ses.userSet (cx::kTempo, tempoToValue (128.0));
            ses.moduleNew ("SLOW"); ses.userSet (cx::kTempo, tempoToValue (96.0)); const int slow = ses.moduleIndex();
            ses.moduleLoad (first); const bool back = std::abs (e.tempo() - 128.0) < 0.05; ses.moduleLoad (slow); const bool there = std::abs (e.tempo() - 96.0) < 0.05;
            e.setRunning (true); run (4); ses.moduleLoad (first); const bool kept = std::abs (e.tempo() - 96.0) < 0.05;
            ses.tempoIsModules = false; ses.userSet (cx::kTempo, tempoToValue (150.0)); const bool own = std::abs (ses.moduleTempo() - 128.0) < 0.05; ses.tempoIsModules = true;
            const float s1 = e.target (cx::kSnap + MiniPanel::stackOf (0));
            for (int k = 0; k <= 10; ++k) { ses.userSet (cx::kSnap + MiniPanel::stackOf (0), 0.1f * (float) k); run (6); }
            for (auto& s : ses.library) { ses.recall (s.id); run (6); }
            check (back && there && kept, "A module brings its tempo with the music stopped, and leaves it alone while it plays");
            check (std::abs (e.tempo() - 150.0) < 0.05 && own, "No stack and no snapshot moves it; set on the box, it is no module's");
            ses.userSet (cx::kSnap + MiniPanel::stackOf (0), s1); ses.moduleRemove (slow);
        }
        // ---- the four tracks are alike
        {
            auto model = [&] (int c, int m) { e.setSetup ({ 0, mini::laneAt (c), 0 }, "model", (float) m * 0.5f); run (60); };
            auto db = [&] (int c, float depth) { e.setSetup ({ 0, mini::laneAt (c), 0 }, "pocket_depth", depth); e.setSetup ({ 0, mini::laneAt (c), 0 }, "pocket_shape", 1.0f); };
            const bool opens = e.keyLane.load() == mini::laneAt (0);
            model (3, 2); model (0, 1); const bool moved = e.keyLane.load() == mini::laneAt (3) && ! e.lanePlaysNotes (mini::laneAt (3));
            e.synthPatchForTests (mini::laneAt (0), "ACID 303"); run (60); const bool notes = e.lanePlaysNotes (mini::laneAt (0)) && juce::String (e.control (cx::lane (mini::laneAt (0), kSoundKnobs)).label) == "GATE";
            // track 1 plays held notes, track 4 is the kick: how much its level moves with the kick, ducking and not
            for (int c = 1; c < 3; ++c) ses.userSet (cx::lane (mini::laneAt (c), cx::kMute), 1.0f);
            Pattern q = e.pattern (mini::laneAt (0)); q.length = 16; for (int i = 0; i < kMaxSteps; ++i) { auto& s = q.steps[(size_t) i]; s = Step(); s.on = i < 16; s.note = i % 12; s.octave = 3; s.vel = 0.9f; } e.setPattern (mini::laneAt (0), q);
            Pattern k = e.pattern (mini::laneAt (3)); k.length = 16; for (int i = 0; i < kMaxSteps; ++i) { auto& s = k.steps[(size_t) i]; s = Step(); s.on = i < 16 && i % 4 == 0; s.octave = 3; } e.setPattern (mini::laneAt (3), k);
            // (its own sound alone, by SOLO: the energy of it, the same steps on track 3 beside it)
            auto level = [&] (int c, float depth) { db (c, depth); ses.userSet (cx::lane (mini::laneAt (c), cx::kSolo), 1.0f); run (600); double sum = 0.0; for (int i = 0; i < 1500; ++i) { b.clear(); e.render (b); for (int k = 0; k < 256; ++k) sum += (double) b.getSample (0, k) * b.getSample (0, k); } ses.userSet (cx::lane (mini::laneAt (c), cx::kSolo), 0.0f); return std::sqrt (sum / 1500.0 / 256.0); };
            e.synthPatchForTests (mini::laneAt (2), "ACID 303"); e.setPattern (mini::laneAt (2), q); ses.userSet (cx::lane (mini::laneAt (2), cx::kMute), 0.0f); run (60);
            const double usual = level (2, 1.0f) / level (2, 0.0f);
            const double open = level (0, 0.0f), ducked = level (0, 1.0f);
            check (opens && moved, "The kick the others duck under is the track that has KICK FORGE, whichever it is");
            check (notes, "A track given a synth that plays notes holds them for GATE, as any other does");
            check (open > 1.0e-3 && ducked < 0.9 * open && std::abs (ducked / open - usual) < 0.05, juce::String ("And track 1 ducks under it as track 3 does (" + juce::String (ducked / open, 2) + " and " + juce::String (usual, 2) + " of their levels)").toRawUTF8());
            model (3, 1); e.synthPatchForTests (mini::laneAt (3), "ACID 303"); run (60);
            check (e.keyLane.load() == -1, "With four tracks of notes there is no kick, and nothing ducks");
            for (int c = 1; c < 3; ++c) ses.userSet (cx::lane (mini::laneAt (c), cx::kMute), 0.0f);
        }

        bool ring = true;
        while (p.mode (0) != MiniPanel::level) press (0, 80);
        e.setMixFader (mini::laneAt (0), 1.0f);
        for (int i = 0; i < MiniPanel::kRing; ++i) ring = ring && p.ringAt (0, i) > 0.99f;
        e.setMixFader (mini::laneAt (0), 0.5f);
        ring = ring && p.ringAt (0, 0) > 0.99f && p.ringAt (0, MiniPanel::kRing - 1) < 0.01f;
        check (ring, "Its ring fills as far round as the value is");
        p.key (0, true, now);
        while (p.mode (0) != MiniPanel::stack) press (0, 80);
        now += 300; p.tick (now);
    }
    bool off = true;
    for (int k = 0; k < Punch::kKinds; ++k) off = off && ! e.punch.want[(size_t) k].load();
    check (off, "A panel that goes away lets go of what it was holding");

    // ---- what it costs, against the eleven
    {
        const int n = 3000;
        auto secs = [&] { const auto t0 = juce::Time::getHighResolutionTicks(); run (n); return juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0); };
        const double four = secs();
        mini::on = false;
        const double all = secs();
        mini::on = true;
        std::printf ("  the engine, of one core of this machine: %.1f %% with four lanes, %.1f %% with eleven\n", 100.0 * four / (n * 256.0 / 48000.0), 100.0 * all / (n * 256.0 / 48000.0));
        check (four < all, "Four lanes cost less than eleven");
    }
    std::printf (bad == 0 ? "MINI-J: ALL CHECKS PASSED\n" : "MINI-J: %d CHECK(S) FAILED\n", bad);
    return bad;
}
}
