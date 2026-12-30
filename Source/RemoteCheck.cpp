// Mini-J Remote's own wire code (remote/Client.cpp) against the real box program over this machine's network: --remotecheck
#include "LinkSync.h"
#include <ableton/LinkAudio.hpp>
#include "Box.h"
#include <cstdio>
#include <thread>
#if JUCE_LINUX || JUCE_MAC
#include "../remote/Client.cpp"

namespace sf0
{
int remoteCheck()
{
    int bad = 0;
    auto check = [&bad] (bool ok, const juce::String& what) { std::printf ("  %s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); std::fflush (stdout); if (! ok) ++bad; };
    auto wait = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };
    auto until = [&] (std::function<bool()> f, int ms) { const auto t0 = juce::Time::getMillisecondCounter(); while (! f()) { if ((int) (juce::Time::getMillisecondCounter() - t0) > ms) return false; wait (5); } return true; };

    // ---- the words, there and back; and none of them longer than a frame
    {
        uint8_t w[mjl::kMaxPayload * 2]; rl::Col k; k.mode = 2; k.param = 3; k.knobLive = k.muted = true; k.knob = 0.25f; k.fader = 1.0f; k.knobSays = juce::String::repeatedString (juce::String::fromUTF8 ("\xc3\xa9"), 90); k.faderSays = "FALL"; k.shows = k.added = true; k.mark = 200; k.left = 350;
        const int n = rl::put (w, 2, k); int c = -1; rl::Col o; const bool ok = rl::get (w, n, c, o);
        rl::Face f; f.run = true; f.tempo = 132.4f; f.module = 3; f.modules = 9; f.name = juce::String::repeatedString ("M", 300); uint8_t v[mjl::kMaxPayload * 2]; const int m = rl::put (v, f); rl::Face q; const bool ok2 = rl::get (v, m, q);
        bool safe = true; for (int cut = 0; cut < n; ++cut) { rl::Col x; int y; safe = safe && (rl::get (w, cut, y, x) == (cut == n - 4)) && ! x.shows; }        // (four short is one from before the eleven, and is taken as that)
        safe = safe && o.shows && o.added && ! o.both && ! o.held && o.mark == 200 && o.left == 350;
        check (ok && ok2 && c == 2 && o.mode == 2 && o.muted && ! o.travels && std::abs (o.knob - 0.25f) < 1.0e-4f && o.fader == 1.0f && o.knobSays.length() == 30 && o.faderSays == "FALL" && n <= mjl::kMaxPayload && m <= mjl::kMaxPayload && std::abs (q.tempo - 132.4f) < 0.01f && q.name.length() == 100 && safe, "What the box says comes out as it went in; cut short, it is refused");
    }
    Engine e; e.prepare (48000.0, 256); Session ses (e, false); ses.userSet (cx::kGlide, 0.0f);
    std::atomic<bool> playing { true }; std::thread sound ([&] { juce::AudioBuffer<float> b (2, 256); while (playing) { b.clear(); e.render (b); juce::Thread::sleep (4); } });
    Unit::Setup su; su.ports.clear(); su.findUsb = false; su.remote = -1;
    auto box = std::make_unique<Box> (e, ses, su); const int port = box->remotePort();
    const int st = cx::kSnap + MiniPanel::stackOf (0);
    {
        RemoteClient a ("127.0.0.1", port);
        check (port > 0 && until ([&] { return a.state() == RemoteClient::joined && a.face().name.isNotEmpty(); }, 5000) && a.unit() == juce::SystemStats::getComputerName().substring (0, 60) && until ([&] { return a.units().size() == 1; }, 5000), "It is found by asking, joined, and says its name (" + a.unit() + ", this is " + juce::SystemStats::getComputerName() + "; " + a.units().joinIntoString (", ") + ")");
        check (a.face().name == ses.moduleName() && a.face().modules == (int) ses.modules.size() && std::abs (a.face().tempo - (float) e.tempo()) < 0.06f, "And its module and tempo");
        {
            const bool none = until ([&] { return a.face().gaps == 0; }, 2000); wait (4600); e.overCount.fetch_add (3); const bool three = until ([&] { return a.face().gaps == 3; }, 2500);
            check (none && three, "Three buffers late are three dropouts there");
            const int ctl = [&] { while (box->panel.mode (2) != MiniPanel::parameter) { a.knob (2, true); a.knob (2, false); wait (600); } return box->panel.control (2); }(); a.turn (2, ses.value (ctl) > 0.5f ? -0.15 : 0.15);
            const bool added = until ([&] { return ses.handTrim (ctl) != 0.0 && a.col (2).knobSays.endsWith ("15"); }, 1500); a.knob (2, true); a.knob (2, false); wait (150); a.knob (2, true); a.knob (2, false);
            const bool back = until ([&] { return ses.handTrim (ctl) == 0.0 && a.col (2).mode == MiniPanel::parameter; }, 1500); a.knob (2, true); a.knob (2, false); wait (600);
            check (added && back, "What a hand adds to a parameter is said there, and two presses there put it back");
        }
        {
            // PARAMETER on a remote: the key's tap, its light and its fade, drawn there as the box draws them; and one called off stays off
            for (int i = 0; i < 4 && box->panel.mode (2) != MiniPanel::parameter; ++i) { a.knob (2, true); a.knob (2, false); wait (600); }
            const int from = box->panel.param (2); a.key (2, true); wait (30); a.key (2, false); const int to = (from + 1) % hand::kParams;
            auto near_ = [&] (int column, int most) { const auto& x = a.lights(); for (int i = 0; i < hand::kArc; ++i) { const float v = box->panel.ringAt (column, i, juce::Time::getMillisecondCounter()) * 0.7f * box->panel.ringLevel (column); for (int k = 0; k < 3; ++k) if (std::abs ((float) hand::colour (box->panel.param (column))[k] * v - (float) x[(size_t) (mjl::ringLight (column, i) * 3 + k)]) > (float) most) return false; } return true; };
            const bool came = until ([&] { return a.col (2).param == to; }, 1000); const bool dot = came && until ([&] { return near_ (2, 3) && box->panel.marked (2, juce::Time::getMillisecondCounter()) < 400; }, 390); wait (700); const bool live = until ([&] { return near_ (2, 6); }, 300);
            a.key (2, true); wait (30); a.key (2, false); until ([&] { return a.col (2).param == (to + 1) % hand::kParams; }, 1000); a.turn (2, 0.05); const bool cut = until ([&] { return box->panel.marked (2, juce::Time::getMillisecondCounter()) == hand::kShownMs; }, 500); const bool off = until ([&] { return near_ (2, 6); }, 400);
            box->panel.key (2, true, juce::Time::getMillisecondCounter()); box->panel.key (2, false, juce::Time::getMillisecondCounter()); const bool other = until ([&] { return a.col (2).param == box->panel.param (2) && near_ (2, 3); }, 500);
            rl::Mark m; rl::Col k; k.shows = true; k.mark = 7; k.left = 600; m.hears (k, 1000); const bool on = m.ago (1000) == 0 && m.ago (1550) == 550; k.left = 100; m.hears (k, 1100); const bool same = m.ago (1100) == 100; m.on = false; k.left = 400; m.hears (k, 1200); const bool stale = m.ago (1200) == 600; k.mark = 8; k.left = 0; m.hears (k, 1300); const bool none = m.ago (1300) == 600; k.mark = 9; k.left = 250; m.hears (k, 0xffffff80u); const bool late = m.ago (0xffffff80u) == 350 && m.ago (100) == 578 && m.ago (400) == 600 && m.ago (0xffffff80u) == 600;
            check (dot && live && cut && off && other, "PARAMETER's light, its fade and its value are drawn there as on the box, and a turn there puts the light out" + (dot && live && cut && off && other ? juce::String() : " (" + juce::String ((int) dot) + juce::String ((int) live) + juce::String ((int) cut) + juce::String ((int) off) + juce::String ((int) other) + ")"));
            check (on && same && stale && none && late, "A light is begun once for each tap: the same said again, or late, does not begin it again, and one called off stays off");
            const auto page = juce::File (__FILE__).getSiblingFile ("../remote/web/index_remote.html").loadFileAsString(); juce::String want ("const HAND=["); for (int i = 0; i < hand::kParams; ++i) want << (i ? "," : "") << "'#" << juce::String::toHexString (hand::colour (i), 3, 0).toUpperCase() << "'";
            check (page.isEmpty() || page.contains (want + "];"), "The page's eleven colours are the box's");
            while (box->panel.mode (2) != MiniPanel::stack) { a.knob (2, true); a.knob (2, false); wait (600); }
        }
        wait (100); const auto lit = a.lights(); int on = 0; for (auto v : lit) on += v > 0; check (on > 20, "Its lights come");
        a.turn (0, 0.3); check (until ([&] { return std::abs (ses.stackAt (MiniPanel::stackOf (0)) - 0.3) < 1.0e-5; }, 1000), "An encoder turned there turns the stack here");
        for (int i = 0; i < 1500; ++i) a.turn (0, 0.0002); const bool sum = until ([&] { return std::abs (ses.stackAt (MiniPanel::stackOf (0)) - 0.6) < 1.0e-4; }, 3000); check (sum, "Fifteen hundred turns of a five-thousandth, all at once, add up (" + juce::String (ses.stackAt (MiniPanel::stackOf (0)), 6) + ")");
        a.fader (1, 0.75f); check (until ([&] { return std::abs (e.target (cx::kSnap + 1) - 0.75f) < 0.001f && std::abs (a.col (1).fader - 0.75f) < 0.001f; }, 1000), "A fader goes where it is put, at once, and the box says so back");
        a.knob (0, true); wait (60); a.knob (0, false); check (until ([&] { return box->panel.mode (0) == MiniPanel::level && a.col (0).mode == MiniPanel::level && a.col (0).knobSays == "LEVEL"; }, 1000) && until ([&] { const auto* q = a.lights().data() + mjl::ringLight (0, 0) * 3; return q[2] > 100 && q[0] < 20; }, 1000), "An encoder pressed changes its mode, and its ring is blue there too");
        {
            // its stack taken over from there, and let go of; and a finger that was taken away is not a press
            const int k = MiniPanel::stackOf (0); box->panel.knob (0, true, 1); box->panel.knob (0, false, 9); box->panel.knob (0, true, 20); box->panel.knob (0, false, 29);
            Travel t; t.set = true; t.to = 1.0; t.length = 300.0; t.bars = false; t.backOver = 1.0; ses.travelSet (k, t); ses.travelStart (k); const bool can = until ([&] { return a.col (0).takes && a.col (0).own == 0; }, 1000); const double p0 = ses.stackAt (k);
            a.takeOver (0); const bool mine = until ([&] { return a.col (0).own == 1; }, 1000) && ses.travelOwn (k) == TravelRun::manual && ses.stackAt (k) == p0 && box->panel.mode (0) == MiniPanel::stack;
            a.takeOver (0); const bool given = until ([&] { return ses.travelOwn (k) != TravelRun::manual; }, 1000); ses.travelSet (k, Travel());
            check (can && mine && given && until ([&] { return ! a.col (0).takes; }, 1000) && box->panel.mode (0) == MiniPanel::stack, "A stack is taken from its journey from there, and let go of");
            a.knob (0, true); wait (40); a.knobGone (0); wait (60); check (box->panel.mode (0) == MiniPanel::stack && ! box->panel.waits (0), "A finger taken away from a knob is not a press");
        }
        {
            // a fader with no macro does nothing, and stays where it was put
            const auto kept = ses.knobs[2]; ses.knobs[2] = MacroKnob(); a.fader (2, 0.6f); wait (700);
            check (! a.col (2).faderLive && std::abs (a.col (2).fader - 0.6f) < 0.001f, "A fader with no macro stays where it is put");
            ses.knobs[2] = kept;
        }
        a.key (1, true); wait (50); a.key (1, false); check (until ([&] { return box->panel.slot (1) == 1; }, 1000), "A key tapped brings its next macro");
        a.key (0, true); a.key (3, true); wait (40); a.key (0, false); a.key (3, false); check (until ([&] { return e.isRunning() && a.face().run; }, 1500), "The outer two keys start it");
        a.run(); check (until ([&] { return ! e.isRunning(); }, 1000), "RUN stops it"); a.run(); until ([&] { return e.isRunning(); }, 1000);
        a.knob (2, true); check (until ([&] { return box->panel.muted (2) || box->panel.waits (2); }, 2000) && until ([&] { return a.col (2).muted; }, 2500), "An encoder held mutes its track"); a.knob (2, false);
        const int n = ses.moduleIndex(); if (ses.modules.size() < 2) { ses.moduleNew ("SECOND"); ses.moduleLoad (n); } a.run(); until ([&] { return ! e.isRunning(); }, 1000); a.next(); check (until ([&] { return ses.moduleIndex() != n && a.face().name == ses.moduleName(); }, 3000), "NEXT MODULE, and its name comes with it");
        check (until ([&] { return a.modules().size() == (int) ses.modules.size() && a.modules()[n] == ses.modules[(size_t) n].name; }, 2000), "It has the names of all its modules"); a.pick (n); check (until ([&] { return ses.moduleIndex() == n; }, 1000), "One picked by name is the one it plays"); a.next(); until ([&] { return ses.moduleIndex() != n; }, 1000);
        // ---- a module sent
        {
            const auto dir = juce::File::createTempFile ("sent"); dir.createDirectory(); const auto f = dir.getChildFile ("NIGHT WALK.sf000"); juce::String why;
            { Engine e2; e2.prepare (48000.0, 256); Session s2 (e2, false); s2.moduleNew ("NIGHT WALK"); s2.moduleTempo (119.0); check (s2.moduleExport (f, why), "(a module made elsewhere)"); }
            using S = RemoteClient::Sending; const auto had = ses.modules.size();
            check (a.send (f) && until ([&] { return a.sending().how == S::taken; }, 8000) && ses.modules.size() == had + 1 && ses.moduleName() == "NIGHT WALK" && until ([&] { return a.face().name == "NIGHT WALK" && std::abs (a.face().tempo - 119.0f) < 0.1f; }, 1500), "A module sent from there is taken in here, and is the one it plays, at its own tempo (" + a.sending().words + ")");
            a.run(); until ([&] { return e.isRunning(); }, 1000);
            const bool waits = a.send (f) && until ([&] { return a.sending().how == S::waits; }, 5000); wait (400); const bool still = ses.modules.size() == had + 1 && a.sending().how == S::waits; a.run();
            check (waits && still && until ([&] { return a.sending().how == S::taken; }, 5000), "Sent while it plays, it waits for the music to stop"); 
            ses.moduleLoad (n); wait (50);
            const auto big = dir.getChildFile ("BIG.sf000"); { juce::MemoryBlock b; juce::Random r (9); b.setSize (12000000); r.fillBitsRandomly (b.getData(), b.getSize()); big.replaceWithData (b.getData(), b.getSize()); }
            const auto count = ses.modules.size(); const auto t0 = juce::Time::getMillisecondCounterHiRes(); double worst = 0; std::vector<double> each; bool sentOne = a.send (big); int i = 0;
            while (a.sending().how == S::going && juce::Time::getMillisecondCounterHiRes() - t0 < 60000.0) { const float to = i++ % 2 ? 0.2f : 0.8f; const double t1 = juce::Time::getMillisecondCounterHiRes(); a.fader (1, to); until ([&] { return std::abs (e.target (cx::kSnap + 1) - to) < 0.01f; }, 1000); each.push_back (juce::Time::getMillisecondCounterHiRes() - t1); }
            std::sort (each.begin(), each.end()); if (! each.empty()) worst = each[each.size() * 9 / 10];      // (one of them meets the box while it reads what has come: that one waits)
            const double took = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
            check (sentOne && until ([&] { return a.sending().how == S::refused; }, 5000) && ses.modules.size() == count && a.sending().words.isNotEmpty() && a.state() == RemoteClient::joined, "Twelve megabytes that are no module: refused, and it says why (" + a.sending().words + "), and nothing is changed");
            check (worst < 60.0 && i > 3, "And the hands were not kept waiting by it: nine in ten within " + juce::String (worst, 0) + " ms (" + juce::String (took, 1) + " s, " + juce::String (i) + " moves)");
            const auto txt = dir.getChildFile ("notes.txt"); txt.replaceWithText ("hello"); check (a.send (txt) && until ([&] { return a.sending().how == S::refused; }, 3000), "A file that is not called a module is not asked for");
            wait (100); check (juce::File::getSpecialLocation (juce::File::tempDirectory).findChildFiles (juce::File::findDirectories, false, "minij-remote*").isEmpty(), "Nothing is left lying about"); dir.deleteRecursively();
            ses.moduleLoad (n);
        }
        // two at once
        RemoteClient b ("127.0.0.1", port); check (until ([&] { return b.state() == RemoteClient::joined; }, 4000), "A second remote joins it as well");
        a.fader (3, 0.4f); if (ses.knobLive (3)) check (until ([&] { return std::abs (b.col (3).fader - 0.4f) < 0.001f; }, 1000), "What one does the other sees");
        // a hand that goes while it holds a key
        b.key (2, true); check (until ([&] { return box->panel.holding (2); }, 1500), "A key held there is held here");
    }
    check (until ([&] { return ! box->panel.holding (2) && ! box->panel.keyDown (2); }, 3000), "The remote gone in the middle of it, the key is let go");
    // ---- the wrong things at the door
    {
        juce::Random r (4); for (int k = 0; k < 20; ++k) { juce::StreamingSocket s; if (! s.connect ("127.0.0.1", port, 500)) continue; std::vector<uint8_t> j ((size_t) r.nextInt (3000) + 1); for (auto& v : j) v = (uint8_t) r.nextInt (256); s.write (j.data(), (int) j.size()); if (k % 4 == 0) s.write ("GET / HTTP/1.1\r\n\r\n", 18); }
        {
            // good frames of nonsense, from one that has said hello
            juce::StreamingSocket s; s.connect ("127.0.0.1", port, 500); uint8_t w[mjl::kMaxWire], p[mjl::kMaxPayload]; mjl::Put h { p }; h.u8 (rl::kSpeaks); rl::putText (h, "X", 5); s.write (w, mjl::encode (w, rl::rHello, 0, p, h.n));
            for (int i = 0; i < 1500; ++i) { const int n = r.nextInt (12); for (int k = 0; k < n; ++k) p[k] = (uint8_t) r.nextInt (256); int t = r.nextInt (256); if (t == rl::rRun || t == rl::rNext) t = rl::rKnob; s.write (w, mjl::encode (w, (uint8_t) t, (uint8_t) i, p, n)); }
            wait (300);
        }
        wait (300); RemoteClient a ("127.0.0.1", port); check (until ([&] { return a.state() == RemoteClient::joined; }, 5000) && std::isfinite (e.target (st)), "Nonsense at the door, and nonsense from inside it, and it goes on");
        // the box ends and starts again
        box = nullptr; const bool lost = until ([&] { return a.state() != RemoteClient::joined; }, 6000);
        su.remote = port; box = std::make_unique<Box> (e, ses, su); check (lost && box->remotePort() == port && until ([&] { return a.state() == RemoteClient::joined; }, 8000), "The box goes and comes back: the remote sees it gone, and joins it again by itself");
        // how long a hand takes
        std::vector<double> ms; for (int i = 0; i < 60; ++i) { const float to = i % 2 ? 0.2f : 0.8f; const double t0 = juce::Time::getMillisecondCounterHiRes(); a.turn (0, to - e.target (st)); while (std::abs (e.target (st) - to) > 0.01f && juce::Time::getMillisecondCounterHiRes() - t0 < 500.0) juce::MessageManager::getInstance()->runDispatchLoopUntil (1); ms.push_back (juce::Time::getMillisecondCounterHiRes() - t0); wait (7); }
        std::sort (ms.begin(), ms.end()); check (ms[30] < 10.0, "From a hand there to the control here: " + juce::String (ms[30], 1) + " ms, one in twenty over " + juce::String (ms[56], 1) + " (this machine to itself)");
    }
    box = nullptr; playing = false; sound.join();
   #if JUCE_LINUX          // (the box is a Linux machine: a Mac has sound of its own, and no bluetoothctl)
    // ---- where the sound goes: with a pretended bluetoothctl and aplay, which do what the real ones are written to do
    {
        const auto dir = juce::File::createTempFile ("blue"); dir.createDirectory(); const auto at = dir.getFullPathName();
        auto script = [&] (const char* name, const juce::String& text) { const auto f = dir.getChildFile (name); f.replaceWithText ("#!/bin/sh\nD='" + at + "'\n" + text, false, false, "\n"); f.setExecutePermission (true); return f.getFullPathName(); };
        const auto ctl = script ("ctl", R"(echo "$@" >> $D/asked
while [ "${1#--}" != "$1" ]; do shift 2; done
P=AA:BB:CC:00:11:22
case "$1" in
 list) echo "Controller 11:22:33:44:55:66 pi [default]";;
 power) echo "Changing power on succeeded";;
 scan) touch $D/found; exec sleep 3;;
 devices) if [ -f $D/found ]; then echo "Device $P Good Phones"; echo "Device AA:BB:CC:00:11:33 A Lamp"; echo "Device AA:BB:CC:00:11:44 AA-BB-CC-00-11-44"; fi;;
 info) echo "Device $2"; [ "$2" = $P ] && echo "	Icon: audio-headphones"; [ -f $D/paired ] && echo "	Paired: yes" || echo "	Paired: no"; [ -f $D/on ] && echo "	Connected: yes" || echo "	Connected: no";;
 pair) if [ -f $D/refuse ]; then echo "Failed to pair: org.bluez.Error.AuthenticationFailed"; exit 1; fi; touch $D/paired; echo "Pairing successful";;
 trust) echo "trust succeeded";;
 connect) if [ -f $D/away ]; then echo "Failed to connect: org.bluez.Error.Failed"; exit 1; fi; touch $D/on; echo "Connection successful";;
 disconnect) rm -f $D/on; echo "Successful disconnected";;
 remove) rm -f $D/paired $D/on $D/found; echo "Device has been removed";;
esac
)");
        const auto play = script ("play", "echo \"$@\" > $D/how\nexec cat >> $D/heard\n");
        ::setenv ("MINIJ_BTCTL", ctl.toRawUTF8(), 1); ::setenv ("MINIJ_APLAY", play.toRawUTF8(), 1);
        Engine e2; e2.prepare (48000.0, 128); Session s2 (e2, false); juce::AudioDeviceManager dm; Unit::Setup u2; u2.ports.clear(); u2.findUsb = false; u2.remote = -1; u2.devices = &dm; u2.sound = &e2; u2.soundFile = dir.getChildFile ("sound.json");
        // (and its mix, to Link: with someone listening the whole way through)
        LinkSync link (e2, true, "Sound check"); link.setOn (true); ableton::LinkAudio ear (120.0, "Ear"); ear.enableLinkAudio (true); ear.enable (true);
        std::atomic<int> frames { 0 }; std::unique_ptr<ableton::LinkAudioSource> src;
        auto toLink = [&] { frames = 0; const double t = juce::Time::getMillisecondCounterHiRes(); wait (2500); return frames / ((juce::Time::getMillisecondCounterHiRes() - t) * 48.0); };
        auto unit = std::make_unique<Box> (e2, s2, u2); RemoteClient a ("127.0.0.1", unit->remotePort()); until ([&] { return a.state() == RemoteClient::joined; }, 5000);
        auto keep = juce::uint32 (0); auto ask = [&] { if (juce::Time::getMillisecondCounter() - keep > 1000) { keep = juce::Time::getMillisecondCounter(); a.soundDo (rl::dTell); } };
        auto phones = [&]() -> const rl::Out* { for (auto& o : a.sound().outs) if (o.blue) return &o; return nullptr; };
        check (until ([&] { ask(); return a.sound().bluetooth && a.sound().says.startsWith ("No USB interface"); }, 6000) && a.sound().outs.empty(), "The page is told there is no interface, and that there is Bluetooth");
        a.soundDo (rl::dHeadphones, 0, "AA:BB:CC:00:11:22; reboot"); a.soundDo (rl::dInterface, 0, "nothing"); wait (300); check (a.sound().how == SoundWish::any, "Somewhere that is not there is not gone to");
        std::vector<ableton::LinkAudio::Channel> ch; until ([&] { ch = ear.channels(); return ! ch.empty(); }, 9000);
        if (! ch.empty()) src = std::make_unique<ableton::LinkAudioSource> (ear, ch[0].id, [&] (ableton::LinkAudioSource::BufferHandle h) { frames += (int) h.info.numFrames; });
        until ([&] { return frames > 0; }, 9000); const double linkBefore = toLink();
        a.soundDo (rl::dLook); check (until ([&] { return a.sound().looking; }, 1500) && until ([&] { ask(); return phones() != nullptr; }, 6000) && a.sound().outs.size() == 1 && phones()->name == "Good Phones" && ! phones()->paired, "Looked for, headphones are found, and what is not for listening to is left out");
        dir.getChildFile ("refuse").create(); a.soundDo (rl::dHeadphones, 0, "AA:BB:CC:00:11:22"); check (until ([&] { ask(); return a.sound().says.startsWith ("They did not pair"); }, 9000) && ! unit->heard(), "If they will not pair, it says so");
        dir.getChildFile ("refuse").deleteFile(); a.soundDo (rl::dHeadphones, 0, "AA:BB:CC:00:11:22"); s2.userSet (cx::kGlide, 0.0f); e2.setRunning (true);
        const bool ok = until ([&] { ask(); return a.sound().heard && a.sound().says == "Playing to Good Phones"; }, 15000);
        const auto h = dir.getChildFile ("heard"); const auto n0 = h.getSize(); const double t0 = juce::Time::getMillisecondCounterHiRes(); wait (4000); const double rate = (double) (h.getSize() - n0) / 4.0 / (juce::Time::getMillisecondCounterHiRes() - t0) * 1000.0;
        juce::MemoryBlock mb; h.loadFileAsData (mb); int loud = 0; for (size_t i = 0; i + 1 < mb.getSize(); i += 2) loud = std::max (loud, std::abs ((int) *(const juce::int16*) ((const char*) mb.getData() + i)));
        check (ok && std::abs (rate - 48000.0) < 700.0 && loud > 500 && dir.getChildFile ("how").loadFileAsString().contains ("bluealsa:DEV=AA:BB:CC:00:11:22,PROFILE=a2dp"), "Paired, joined and played to: " + juce::String (rate, 0) + " frames a second reach them, and it is the music (" + juce::String (loud) + ")");
        // aplay stopping in the middle, still there and taking nothing: begun again by itself
        dir.getChildFile ("play").replaceWithText ("#!/bin/sh\nhead -c 300000 >> '" + at + "/heard'\necho 'a word of its own' >&2\nexec sleep 1000\n", false, false, "\n");  dir.getChildFile ("play").setExecutePermission (true);
        dir.getChildFile ("on").deleteFile(); dir.getChildFile ("asked").deleteFile(); wait (4500); const auto z0 = h.getSize(); wait (9000); const auto z1 = h.getSize();
        const bool rejoined = until ([&] { return dir.getChildFile ("asked").loadFileAsString().contains ("disconnect "); }, 15000);
        dir.getChildFile ("play").replaceWithText ("#!/bin/sh\nexec cat >> '" + at + "/heard'\n", false, false, "\n"); dir.getChildFile ("play").setExecutePermission (true);
        until ([&] { ask(); const auto z = h.getSize(); wait (1500); const auto y = h.getSize(); wait (1500); return y - z > 200000 && h.getSize() - y > 200000; }, 25000);      // (twice running: the last one that stops takes a second and a half's worth first)
        const auto z2 = h.getSize(); wait (2000); const auto z3 = h.getSize();
        check (z1 - z0 >= 600000 && rejoined && z3 - z2 > 300000, "Headphones that stop taking sound are begun again, and joined again if that is no help (" + juce::String ((z1 - z0) / 300000) + " times in nine seconds" + (rejoined ? "" : "; not joined again") + "; then " + juce::String ((z3 - z2) / 2000) + " bytes a millisecond)");
        const double linkAfter = toLink(); check (linkBefore > 0.95 && linkAfter > 0.95, "The mix goes on to Link when the sound is sent elsewhere: " + juce::String (100.0 * linkBefore, 1) + " % before, " + juce::String (100.0 * linkAfter, 1) + " % with headphones");
        a.soundDo (rl::dLevel, 0); wait (700); const auto n1 = h.getSize(); wait (500); mb.reset(); h.loadFileAsData (mb); int quiet = 0; for (size_t i = (size_t) n1; i + 1 < mb.getSize(); i += 2) quiet = std::max (quiet, std::abs ((int) *(const juce::int16*) ((const char*) mb.getData() + i)));
        check (mb.getSize() > (size_t) n1 && quiet == 0, "Their level turned down to nothing is nothing"); a.soundDo (rl::dLevel, 55); wait (100);
        dir.getChildFile ("away").create(); dir.getChildFile ("on").deleteFile(); const bool lost = until ([&] { ask(); return ! a.sound().heard && a.sound().says.startsWith ("Waiting for Good Phones"); }, 9000) && e2.isRunning();
        dir.getChildFile ("away").deleteFile(); check (lost && until ([&] { ask(); return a.sound().heard; }, 15000), "They go out of reach and the music goes on without them; back, they are joined again by themselves");
        unit = nullptr; unit = std::make_unique<Box> (e2, s2, u2); check (unit->soundWish().how == SoundWish::bluetooth && std::abs (unit->soundWish().level - 0.55f) < 0.001f && until ([&] { return unit->heard(); }, 15000), "Turned off and on, it plays to them again");
        RemoteClient b ("127.0.0.1", unit->remotePort()); until ([&] { return b.state() == RemoteClient::joined; }, 5000); b.soundDo (rl::dForget, 0, "AA:BB:CC:00:11:22");
        check (until ([&] { return unit->soundWish().how == SoundWish::any && ! dir.getChildFile ("paired").exists() && unit->withoutCard(); }, 8000), "Forgotten, they are, and the sound goes where it did before");
        src = nullptr; unit = nullptr; ::unsetenv ("MINIJ_BTCTL"); ::unsetenv ("MINIJ_APLAY"); dir.deleteRecursively();
    }
   #endif
    std::printf (bad == 0 ? "THE REMOTE: ALL CHECKS PASSED\n" : "THE REMOTE: %d FAILED\n", bad);
    return bad == 0 ? 0 : 1;
}
}
#else
namespace sf0 { int remoteCheck() { return 0; } }
#endif
