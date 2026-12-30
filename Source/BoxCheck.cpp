// The box put through its paces with no box: the board's own firmware code (box/board/core.h, the same lines the RP2350B runs)
// with pretended pins, on a pretended wire (a pty), against the real engine, panel and Box. --boxcheck [seconds of soak]
#include "Box.h"
#include "Midi.h"
#include "PretendBoard.h"
namespace sf0
{
// --boxtake FILE [samples a buffer] [seconds]: the module Mini-J comes with, two of its faders brought up on the way, as raw
// stereo floats at 48000: for laying one machine's sound beside another's.
int boxTake (const juce::File& to, int buffer, double seconds)
{
    Engine e; e.prepare (48000.0, buffer);
    Session ses (e, false);
    e.setRunning (true);
    juce::AudioBuffer<float> b (2, buffer);
    juce::MemoryBlock out;
    const int total = (int) (seconds * 48000.0);
    for (int at = 0; at < total; at += buffer)
    {
        if (at % 48000 < buffer) { const float v = juce::jlimit (0.0f, 1.0f, (float) (at / 48000) / 10.0f); ses.userSet (cx::kSnap + 0, v); ses.userSet (cx::kSnap + 2, v); for (int k = 0; k < 4; ++k) ses.userSet (cx::kSnap + Session::kMacroKnobs + k, juce::jlimit (0.0f, 1.0f, (at / 48000 < 15 ? 1.0f : -1.0f) * (float) (at / 48000 - (at / 48000 < 15 ? 0 : 30)) / (12.0f + k))); }
        b.clear(); e.render (b);
        for (int i = 0; i < buffer; ++i) { const float v[2] = { b.getSample (0, i), b.getSample (1, i) }; out.append (v, sizeof (v)); }
    }
    return to.replaceWithData (out.getData(), out.getSize()) ? 0 : 1;
}
#if JUCE_LINUX || JUCE_MAC
namespace
{
// the sound card's place: buffers asked for at the pace of the sound
struct PretendCard : juce::Thread
{
    explicit PretendCard (Engine& en) : juce::Thread ("pretend card"), e (en) { startThread (Priority::highest); }
    ~PretendCard() override { stopThread (2000); }
    void run() override
    {
        std::vector<float> l (256), r (256); float* outs[2] = { l.data(), r.data() };
        double next = juce::Time::getMillisecondCounterHiRes();
        while (! threadShouldExit())
        {
            e.audioDeviceIOCallbackWithContext (nullptr, 0, outs, 2, 128, {});
            next += 128.0 / 48.0;
            const double left = next - juce::Time::getMillisecondCounterHiRes();
            if (left > 1.0) wait ((int) left); else if (left < -200.0) next = juce::Time::getMillisecondCounterHiRes();
        }
    }
    Engine& e;
};
}
int boxCheck()
{
    int badN = 0;
    auto check = [&] (bool ok, const juce::String& what) { std::printf ("  %s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); std::fflush (stdout); if (! ok) ++badN; };
    auto wait = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };
    auto until = [&] (std::function<bool()> f, int ms) { const auto t0 = juce::Time::getMillisecondCounter(); while (! f()) { if ((int) (juce::Time::getMillisecondCounter() - t0) > ms) return false; wait (2); } return true; };

    // ---- the wire's frames, and a new firmware's own checks
    {
        juce::Random r (3); mjl::Reader in; bool all = true; int wrong = 0;
        for (int i = 0; i < 20000; ++i)
        {
            uint8_t p[mjl::kMaxPayload], w[mjl::kMaxWire + 8]; const int n = r.nextInt (mjl::kMaxPayload + 1);
            for (int k = 0; k < n; ++k) p[k] = i % 3 == 0 ? (uint8_t) 0 : i % 3 == 1 ? (uint8_t) (1 + r.nextInt (255)) : (uint8_t) r.nextInt (256);
            const int len = mjl::encode (w, 9, (uint8_t) i, p, n);
            for (int k = 0; k + 1 < len; ++k) all = all && w[k] != 0;
            const bool hurt = i % 5 == 4; if (hurt) w[r.nextInt (len - 1)] ^= (uint8_t) (1 << r.nextInt (8));
            bool got = false; for (int k = 0; k < len; ++k) got = in.byte (w[k]) || got;
            if (! hurt) all = all && got && in.type == 9 && in.seq == (uint8_t) i && in.size == n && memcmp (in.payload, p, (size_t) n) == 0;
            else if (got && (in.size != n || memcmp (in.payload, p, (size_t) n) != 0)) ++wrong;
        }
        check (all && wrong == 0, "20,000 frames of every length over the wire: whole ones arrive as sent, damaged ones are dropped");
        std::vector<bool> used (52, false); bool once = true;
        for (int c = 0; c < 4; ++c) { for (int i = 0; i < 12; ++i) { const int l = mjl::ringLight (c, i); once = once && ! used[(size_t) l]; used[(size_t) l] = true; } const int l = mjl::keyLight (c); once = once && ! used[(size_t) l]; used[(size_t) l] = true; }
        check (once && mjl::ringLight (0, 0) == 0 && mjl::ringLight (0, 5) == 7 && mjl::ringLight (0, 11) == 1 && mjl::keyLight (0) == 51, "Every one of the 52 lights has one place, by the board's own layout");
    }
    // ---- its current
    {
        mjb::Lights l; memset (l.want, 255, sizeof (l.want)); l.work (false, 1);
        check (l.ma <= mjb::Lights::kBudgetMa, "Every light asked for at full white: held to " + juce::String (l.ma) + " mA");
        for (juce::uint32 t = 200; t < 2000; t += 200) l.work (true, t);
        check (l.dim < 60 && l.ma < 60, "The supply complaining brings them down (to " + juce::String (l.ma) + " mA)");
        for (juce::uint32 t = 8000; t < 80000; t += 210) l.work (false, t);
        check (l.dim == 255, "And they come up again once it has stopped");
    }

    const auto home = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("minij-boxcheck-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt()));
    home.createDirectory();
    Engine e; e.prepare (48000.0, 128);
    Session ses (e, false);
    ses.userSet (cx::kGlide, 0.0f);
    PretendCard card (e);
    PretendBoard hw;
    ses.userSet (cx::kSnap + 0, 0.9f); ses.userSet (cx::kSnap + 1, 0.0f);            // (as a last session left them)
    hw.slide (0, 0.25f); hw.slide (1, 0.7f);
    juce::Thread::sleep (50);
    // a firmware newer than the board's, big enough to be cut in pieces
    juce::MemoryBlock fw (41003, true);
    { juce::Random r (11); auto* d = (uint8_t*) fw.getData(); for (size_t i = 0; i < fw.getSize(); ++i) d[i] = (uint8_t) r.nextInt (256); mjb::Tag t = mjb::kTag; t.version = 7; memcpy (d + 20000, &t, sizeof (t)); }
    home.getChildFile ("new.bin").replaceWithData (fw.getData(), fw.getSize());

    Box::Setup su; su.ports = { hw.name }; su.findUsb = false; su.firmware = home.getChildFile ("new.bin"); su.logs = home.getChildFile ("logs");
    auto box = std::make_unique<Box> (e, ses, su);
    hw.noise = 0.0004f;                                     // (a bad wire while it is at it)
    check (until ([&] { return box->boardVersion() == 7 && ! box->updating(); }, 40000), "The board is given its new firmware over the wire, on a line that damages one byte in 2500 (one chunk in ten), and starts again as version 7");
    check (hw.written.size() == fw.getSize() && memcmp (hw.written.data(), fw.getData(), fw.getSize()) == 0, "And what it was given is the file, byte for byte");
    hw.noise = 0.0f; wait (300);
    check (box->linked(), "The link is up");
    check (! e.isRunning(), "It comes up stopped");
    check (std::abs (e.target (cx::kSnap + 0) - 0.25f) < 0.01f && std::abs (e.target (cx::kSnap + 1) - 0.7f) < 0.01f && e.target (cx::kSnap + 2) == 0.0f && box->picked (0) && box->picked (1),
           "Its macros start where its faders stand, whatever the last session left");

    auto& p = box->panel;
    auto tap = [&] (int k) { hw.press (k, true); wait (40); hw.press (k, false); wait (40); };
    const int st = cx::kSnap + MiniPanel::stackOf (0);
    const float s0 = e.target (st);
    for (int i = 0; i < 4; ++i) { hw.click (0, 1); wait (330); }
    check (std::abs (ses.stackAt (MiniPanel::stackOf (0)) - s0 - 4.0 / MiniPanel::kFine) < 1.0e-6, "Four slow clicks of the first encoder move its stack by four parts of a thousand and twenty-four");
    for (int i = 0; i < 4; ++i) { hw.click (0, -1); wait (330); }
    check (std::abs (ses.stackAt (MiniPanel::stackOf (0)) - s0) < 1.0e-6, "And four back bring it home");
    for (int i = 0; i < 24; ++i) { hw.click (0, 1); wait (20); }
    { const float far = e.target (st) - s0; check (far > 12.0f / 48.0f && far <= 24.0f / 48.0f + 0.001f, "Spun, the same encoder takes it more than ten times as far a click (24 clicks: " + juce::String (far, 3) + " of its travel)"); }
    ses.userSet (st, s0); wait (320);
    tap (1);
    check (p.mode (1) == MiniPanel::level, "An encoder pressed, bounce and all, goes one mode on and not two");
    hw.press (1, true); wait (600); hw.press (1, false); wait (60);
    {
        const auto foot = hw.light (mjl::ringLight (1, 11));
        check (p.muted (1) && p.mode (1) == MiniPanel::level && foot[0] > 200 && foot[1] == 0 && hw.light (mjl::ringLight (1, 0))[2] < 60, "Held, its lane is muted: its ring faint, its foot red");
    }
    tap (1);
    check (! p.muted (1) && p.mode (1) == MiniPanel::level, "And a press brings it back, in the mode it was in");
    tap (1); tap (1);
    hw.press (2, true); { const juce::ScopedLock g (hw.lock); hw.turn[2] += 1; } wait (30); { const juce::ScopedLock g (hw.lock); hw.turn[2] -= 1; } hw.press (2, false); wait (40);
    check (p.mode (2) == MiniPanel::level, "A press that rocks the encoder a quarter of a click is still a press");
    tap (2); tap (2);
    {
        // a stack that travels, taken and let go of by the encoder pressed and turned: down, clicks and up in one word from the
        // board, and each in a word of its own
        const int k = MiniPanel::stackOf (2); Travel t; t.set = true; t.to = 1.0; t.length = 400.0; t.backOver = 2.0; t.bars = false; const float was = e.target (cx::kSnap + k); ses.travelSet (k, t); ses.travelStart (k); wait (60);
        { const juce::ScopedLock g (hw.lock); auto& h = hw.b->hands; h.st.edges[2] = (uint8_t) (h.st.edges[2] + 2); h.st.turn[2] = (int16_t) (h.st.turn[2] + 8); h.changed = true; }
        const bool one = until ([&] { return ses.travelOwn (k) == TravelRun::manual; }, 1000); wait (40); const bool still = p.mode (2) == MiniPanel::stack && ! p.waits (2) && ! p.muted (2); const double at = ses.stackAt (k);
        wait (700); const bool steady = ses.stackAt (k) == at; { const juce::ScopedLock g (hw.lock); hw.turn[2] += 4; } const bool free = until ([&] { return ses.stackAt (k) > at; }, 500) && std::abs (ses.stackAt (k) - at - 1.0 / 1024.0) < 1.0e-6;
        const auto l0 = hw.light (mjl::ringLight (2, 0))[0]; wait (300); const auto l1 = hw.light (mjl::ringLight (2, 0))[0];
        check (one && still && steady && free && l0 == l1 && l0 > 100, "Down, two clicks and up in one word from the board: its stack is latched, no press comes of it, its ring is steady, and the next click is a fine one");
        hw.press (2, true); wait (40); { const juce::ScopedLock g (hw.lock); hw.turn[2] -= 4; } wait (40); hw.press (2, false); wait (40);
        const bool back = ses.travelOwn (k) == TravelRun::returning && p.mode (2) == MiniPanel::stack; int lo = 255, hi = 0; for (int i = 0; i < 110; ++i) { const int v = hw.light (mjl::ringLight (2, 0))[0]; lo = std::min (lo, v); hi = std::max (hi, v); wait (10); }
        check (back && lo < 60 && hi > 160, "Pressed and turned again, one after the other: it is on its way back, and its ring pulses");
        ses.travelSet (k, Travel()); ses.turnSnapKnob (k, was); wait (30);
    }

    hw.slide (0, 0.6f); wait (80); hw.slide (0, 0.6f); wait (40);
    ses.userSet (cx::kSnap + 0, 0.3f); wait (60);
    hw.slide (0, 0.8f); wait (60);
    check (std::abs (e.target (cx::kSnap + 0) - 0.3f) < 0.001f && ! box->picked (0), "A fader away from its macro does nothing: no jump");
    int blinks = 0, lastOn = -1; for (int i = 0; i < 80; ++i) { const int on = hw.light (mjl::keyLight (0))[0] > 90; blinks += lastOn >= 0 && on != lastOn; lastOn = on; wait (10); }
    check (blinks >= 3, "Its light blinks while it waits");
    for (float v = 0.8f; v > 0.2f; v -= 0.02f) { hw.slide (0, v); wait (6); }
    wait (40);
    check (box->picked (0) && std::abs (e.target (cx::kSnap + 0) - 0.21f) < 0.02f, "Brought through where the macro is, it takes hold and leads it");
    hw.slide (0, 0.0f); wait (60);
    check (e.target (cx::kSnap + 0) == 0.0f, "Its end is nought");
    hw.slide (0, 1.0f); wait (60);
    check (e.target (cx::kSnap + 0) == 1.0f, "And its other end is all of it");
    hw.slide (0, 0.0f); wait (60);

    const int slot3 = p.slot (3);
    tap (7);
    check (p.slot (3) != slot3, "A tap of a key brings up the fader's next macro");
    tap (7);
    // (as on Jumbo-J: the macro coming up is at the fader, the one it was goes to nought)
    for (float v = 0.0f; v < 0.66f; v += 0.05f) { hw.slide (3, v); wait (6); }
    wait (40);
    {
        const int was = p.slot (3); const float at = e.target (cx::kSnap + 3);
        tap (7);
        check (at > 0.6f && p.slot (3) != was && std::abs (e.target (cx::kSnap + 3) - at) < 0.001f && ses.slotAt (3, was) == 0.0f && box->picked (3), "With the fader up, the next macro is there at once at the fader's place, and the one before it is at nought");
        hw.slide (3, 0.3f); wait (60);
        check (std::abs (e.target (cx::kSnap + 3) - 0.3f) < 0.01f, "And the fader leads it from there");
        tap (7); hw.slide (3, 0.0f); wait (60);
    }
    hw.press (5, true); wait (320); const bool fx = e.punch.want[Punch::kImpact].load(); hw.press (5, false); wait (60);
    check (fx && ! e.punch.want[Punch::kImpact].load(), "Held, it is its live effect, until it is let go");
    hw.press (4, true); wait (30); hw.press (7, true); wait (60); hw.press (4, false); hw.press (7, false); wait (60);
    check (e.isRunning(), "The two outer keys start it");
    check (until ([&] { return e.peakL.load() > -40.0f; }, 6000), "And it is heard: the module it comes with plays");

    // ---- how long a hand takes to be heard of: from the pin to the engine
    {
        double sum = 0.0, most = 0.0; const int n = 60;
        for (int i = 0; i < n; ++i)
        {
            const float was = e.target (st); const double t0 = juce::Time::getMillisecondCounterHiRes();
            hw.click (0, i % 2 ? -1 : 1);
            while (e.target (st) == was && juce::Time::getMillisecondCounterHiRes() - t0 < 500.0) wait (1);
            const double took = juce::Time::getMillisecondCounterHiRes() - t0; sum += took; most = std::max (most, took);
        }
        check (sum / n < 12.0, "A click is in the engine in " + juce::String (sum / n, 1) + " ms on average, " + juce::String (most, 1) + " at most (this machine, its wire pretended)");
    }
    // ---- lights
    {
        e.setMixFader (mini::laneAt (1), 1.0f); while (p.mode (1) != MiniPanel::level) tap (1);
        wait (60);
        bool full = true; for (int i = 0; i < mjl::kArc; ++i) full = full && hw.light (mjl::ringLight (1, i))[2] > 100;
        e.setMixFader (mini::laneAt (1), 0.5f); wait (60);
        check (full && hw.light (mjl::ringLight (1, 0))[2] > 100 && hw.light (mjl::ringLight (1, 10))[2] == 0, "A level at full lights its whole ring blue on the board, and at half, half");
        int lo = 255, hi = 0; for (int i = 0; i < 120; ++i) { const int v = hw.light (mjl::ringLight (0, 11))[0]; lo = std::min (lo, v); hi = std::max (hi, v); wait (10); }
        check (hi - lo > 80, "The light at the foot of a ring beats with the music");
    }
    // ---- a wire that damages a byte in 250: nothing is lost and nothing is made up
    {
        hw.noise = 0.004f;
        while (p.mode (3) != MiniPanel::level) tap (3);
        const int l3 = mini::laneAt (3); const float l3was = e.mixFader (l3); e.setMixFader (l3, 0.0f);
        while (p.mode (2) != MiniPanel::parameter) tap (2);
        const int slotWas = p.param (2);
        for (int i = 0; i < 28; ++i) { hw.click (3, 1); wait (25); }
        for (int i = 0; i < 7; ++i) { hw.press (4 + 2, true); wait (35); hw.press (4 + 2, false); wait (35); }
        wait (200); hw.noise = 0.0f; wait (150);
        check (std::abs (e.mixFader (l3) - 28 * MiniPanel::kClick) < 0.001f && p.param (2) == (slotWas + 7) % MiniPanel::kParams, "On a wire damaging bytes all the while, twenty-eight clicks are twenty-eight and seven taps are seven (" + juce::String (box->badFrames()) + " frames dropped here)");
        e.setMixFader (l3, l3was); while (p.mode (3) != MiniPanel::stack) tap (3);
    }
    // ---- the wire cut while a key is held
    {
        const int mute = cx::lane (mini::laneAt (1), cx::kMute);
        hw.press (5, true); wait (320); const bool out = e.target (mute) > 0.5f;
        hw.cut = true; wait (900);
        check (out && ! box->linked() && e.target (mute) < 0.5f && e.isRunning(), "The wire cut with a key held: what it held is let go, and the music goes on");
        wait (1200);
        int red = 0; { const juce::ScopedLock g (hw.lock); for (int i = 0; i < 48; ++i) red += hw.b->lights.want[i * 3] > 40 && hw.b->lights.want[i * 3 + 1] == 0; }
        check (red == 4, "The board, alone, says so with a red light going round each knob");
        hw.press (5, false); hw.cut = false; wait (500);
        const float a = e.target (st); hw.click (0, 2); wait (60);
        check (box->linked() && e.target (st) - a > 1.5 / MiniPanel::kFine && e.target (st) - a < 2.1 / MiniPanel::kQuick && e.target (mute) < 0.5f, "Joined again, it is played as before");
    }
    // ---- the board starting again by itself, in the middle
    {
        const float a = e.target (st);
        ses.userSet (cx::kSnap + 2, 0.4f); wait (60);
        { const juce::ScopedLock g (hw.lock); hw.make(); }
        wait (400);
        check (e.target (st) == a && std::abs (e.target (cx::kSnap + 2) - 0.4f) < 0.001f && e.isRunning(), "The board starting again changes nothing in the music, nor a macro its fader is away from");
        hw.click (0, 1); wait (60);
        check (std::abs (e.target (st) - a - 1.0 / MiniPanel::kFine) < 1.0e-5, "And its next click is one click");
    }
    // ---- modules, from another Mini-J's app to this one on a stick
    {
        const auto maker = home.getChildFile ("maker"), sticks = home.getChildFile ("sticks"), stick = sticks.getChildFile ("sda1"), two = sticks.getChildFile ("sdb1");
        maker.createDirectory(); stick.createDirectory();
        juce::String why; bool made = true;
        Engine e2; e2.prepare (48000.0, 128);
        Session s2 (e2, false);
        s2.moduleNew ("NIGHT"); s2.userSet (cx::kTempo, 0.3f); { const auto id = s2.take(); s2.knobs[(size_t) Session::kMacroKnobs].add (id); s2.knobs[(size_t) Session::kMacroKnobs].name = "RISE"; }
        made = made && s2.moduleExport (maker.getChildFile ("NIGHT.sf000"), why);
        s2.moduleNew ("DAWN"); s2.knobs[(size_t) Session::kMacroKnobs].add (s2.library.back().id);
        made = made && s2.moduleExport (maker.getChildFile ("DAWN.sf000"), why);
        check (made, "A module is exported as a file, with what it needs" + (why.isNotEmpty() ? " (" + why + ")" : juce::String()));
        Box::Setup sb = su; sb.sticks = sticks; sb.logs = juce::File(); sb.firmware = juce::File();
        box = nullptr; e.setRunning (true);
        const int n0 = (int) ses.modules.size();
        box = std::make_unique<Box> (e, ses, sb);
        maker.getChildFile ("NIGHT.sf000").copyFileTo (stick.getChildFile ("NIGHT.sf000")); maker.getChildFile ("DAWN.sf000").copyFileTo (stick.getChildFile ("DAWN.sf000"));
        stick.getChildFile ("._NIGHT.sf000").replaceWithText ("a Mac's"); stick.getChildFile ("notes.txt").replaceWithText ("x");
        wait (2300);
        const bool held = (int) ses.modules.size() == n0;
        e.setRunning (false);
        check (held && until ([&] { return box->stickGood() == 2; }, 8000) && box->stickBad() == 0 && (int) ses.modules.size() == n0 + 2 && ses.moduleName() == "DAWN", "A stick with two modules is read once the music is stopped, both are added, and the first is loaded");
        wait (100);
        check (hw.light (mjl::ringLight (2, 3))[1] > 90 && hw.light (mjl::ringLight (2, 3))[0] < 20, "Every ring says so in green");
        const auto was = ses.moduleName(); hw.press (5, true); wait (30); hw.press (6, true); wait (60); hw.press (5, false); hw.press (6, false); wait (80);
        check (ses.moduleName() != was, "The two inner keys go to the next of them");
        // the same module again, changed
        stick.deleteRecursively(); wait (1300);
        s2.moduleLoad ([&] { for (size_t i = 0; i < s2.modules.size(); ++i) if (s2.modules[i].name == "NIGHT") return (int) i; return 0; }());
        s2.knobs[(size_t) Session::kMacroKnobs].name = "FALL"; s2.touch();
        made = s2.moduleExport (maker.getChildFile ("NIGHT.sf000"), why);
        stick.createDirectory(); maker.getChildFile ("NIGHT.sf000").copyFileTo (stick.getChildFile ("NIGHT.sf000"));
        const bool took = until ([&] { return box->stickGood() == 1; }, 8000); int nights = 0; for (auto& m : ses.modules) nights += m.name.startsWith ("NIGHT");
        check (made && took && nights == 1 && ses.moduleName() == "NIGHT" && ses.knobs[(size_t) Session::kMacroKnobs].name == "FALL", "A newer version of a module takes the place of the older");
        // a whole set in place of what is there; and a file that is not one
        two.getChildFile ("REPLACE").createDirectory(); maker.getChildFile ("DAWN.sf000").copyFileTo (two.getChildFile ("REPLACE/DAWN.sf000"));
        check (until ([&] { return ses.modules.size() == 1; }, 8000) && ses.moduleName() == "DAWN", "A folder called REPLACE takes the place of every module there was");
        two.deleteRecursively(); wait (1300); two.createDirectory(); two.getChildFile ("BAD.sf000").replaceWithText ("nothing");
        const bool bad = until ([&] { return box->stickBad() == 1; }, 8000); wait (60);
        check (bad && ses.modules.size() == 1 && hw.light (mjl::ringLight (0, 3))[0] > 90 && hw.light (mjl::ringLight (0, 3))[1] < 20, "A file that cannot be read says so in red, and changes nothing");
        box = nullptr;
        // ---- someone else's clock
        Midi midi (e, ses);
        sb.midi = &midi; sb.sticks = juce::File();
        box = std::make_unique<Box> (e, ses, sb);
        wait (1300);
        std::atomic<bool> ticking { true };
        struct Clock : juce::Thread { Clock (Midi& mm, std::atomic<bool>& t) : juce::Thread ("clock"), m (mm), on (t) { startThread (Priority::highest); } ~Clock() override { stopThread (1000); }
            void run() override { double next = juce::Time::getMillisecondCounterHiRes(); while (! threadShouldExit()) { if (start.exchange (false)) say (0xFA); if (stop.exchange (false)) say (0xFC); if (on) say (0xF8); next += 60000.0 / (24.0 * 140.0); const double w = next - juce::Time::getMillisecondCounterHiRes(); if (w > 0) wait ((int) std::ceil (w)); } }
            void say (juce::uint8 b) { m.clockFrom (this, "other", b, juce::Time::getMillisecondCounterHiRes()); }
            Midi& m; std::atomic<bool>& on; std::atomic<bool> start { false }, stop { false }; } other (midi, ticking);
        const bool follows = until ([&] { return midi.followsClock(); }, 4000);
        other.start = true; const bool ran = until ([&] { return e.isRunning(); }, 2000); wait (2500);
        const double p0 = e.songPos(); const double t0 = juce::Time::getMillisecondCounterHiRes(); wait (3000);
        const double bpm = (e.songPos() - p0) / ((juce::Time::getMillisecondCounterHiRes() - t0) / 60000.0);
        check (follows && ran && std::abs (bpm - 140.0) < 4.0, "Stopped, with another's clock coming in, it follows: its start, and its tempo (" + juce::String (bpm, 1) + " of 140)");
        other.stop = true; check (until ([&] { return ! e.isRunning(); }, 2000), "And its stop");
        ticking = false; check (until ([&] { return ! midi.followsClock(); }, 5000), "When that clock has gone, it has its own again");
        e.setRunning (true); wait (300); ticking = true; wait (1500);
        check (! midi.followsClock(), "While it plays by its own clock, another's does not take it over");
        ticking = false; wait (100);
    }
    // ---- played hard for a while
    const int soak = juce::jmax (0, juce::SystemStats::getEnvironmentVariable ("MINIJ_SOAK", "10").getIntValue());
    if (soak > 0)
    {
        juce::Random r (5); const auto t0 = juce::Time::getMillisecondCounter(); const int bad0 = box->badFrames(); const auto calls = e.cbCalls.load();
        while (juce::Time::getMillisecondCounter() - t0 < (juce::uint32) soak * 1000u)
        {
            const int c = r.nextInt (4);
            switch (r.nextInt (5)) { case 0: hw.click (c, r.nextInt (9) - 4); break; case 1: hw.slide (c, r.nextFloat()); break; case 2: tap (c); break; case 3: hw.press (4 + c, true); wait (r.nextInt (400)); hw.press (4 + c, false); break; default: break; }
            wait (r.nextInt (30));
        }
        wait (300);
        check (box->linked() && box->badFrames() == bad0 && e.cbCalls.load() > calls, juce::String (soak) + " seconds of hands all over it: the link whole, the sound going on");
    }
    box = nullptr; wait (100);
    {
        int dark = 0; { const juce::ScopedLock g (hw.lock); for (auto v : hw.b->lights.want) dark += v != 0; }
        check (dark == 0, "Shut down, its lights go out");
        const auto logs = home.getChildFile ("logs").findChildFiles (juce::File::findFiles, false, "*.jsonl");
        int lines = 0, good = 0, temps = 0; if (! logs.isEmpty()) for (auto& l : juce::StringArray::fromLines (logs[0].loadFileAsString())) if (l.isNotEmpty()) { ++lines; const auto v = juce::JSON::parse (l); good += v.isObject(); temps += v.hasProperty ("temp"); }
        check (lines > 10 && good == lines && temps > 5, "It kept a log: " + juce::String (lines) + " lines");
        if (juce::SystemStats::getEnvironmentVariable ("MINIJ_KEEPLOG", {}).isNotEmpty() && ! logs.isEmpty()) logs[0].copyFileTo (juce::File (juce::SystemStats::getEnvironmentVariable ("MINIJ_KEEPLOG", {})));
    }
    home.deleteRecursively();
    std::printf (badN == 0 ? "THE BOX: ALL CHECKS PASSED\n" : "THE BOX: %d CHECK(S) FAILED\n", badN);
    return badN;
}
#else
int boxCheck() { std::printf ("the box's checks need Linux or a Mac\n"); return 0; }
#endif
}
