// Three whole instruments and the mixer in one program, each on a pretended interface of its own, joined by Link: --mixcheck.
// Then the mixer's box, worked by a pretended board; and a Mini-J with no interface at all.
#include "PretendRig.h"
#include "PretendBoard.h"
#include "MixBox.h"
#include "Box.h"
#include <ableton/LinkAudio.hpp>

namespace sf0
{
#if JUCE_LINUX || JUCE_MAC
namespace
{
// a third player, as light as can be (three whole instruments and a mixer are more than two cores can play): a short tone on
// every beat, handed to Link as an instrument hands over its mix
struct Ticker : juce::Thread
{
    Ticker (const char* n, double skew) : juce::Thread (n), link (LinkSync::nobodysTempo(), n), sink (link, "Mix", 512), each (128.0 / 48.0 * skew)
    { link.enableStartStopSync (true); link.enableLinkAudio (true); if (! startRealtimeThread (RealtimeOptions().withPriority (5))) startThread (Priority::highest); }
    ~Ticker() override { stopThread (2000); link.enable (false); }
    void run() override
    {
        const double t0 = juce::Time::getMillisecondCounterHiRes(); double next = -1.0e9, was = 0.0; int tone = 1 << 20;
        for (juce::int64 k = 0; ! threadShouldExit(); ++k)
        {
            const double due = t0 + (double) k * each, left = due - juce::Time::getMillisecondCounterHiRes();
            if (left > 0.05) std::this_thread::sleep_for (std::chrono::microseconds ((juce::int64) (left * 1000.0)));
            const auto st = link.captureAudioSessionState(); const double off = (double) link.clock().micros().count() - juce::Time::getMillisecondCounterHiRes() * 1000.0;
            double b = st.beatAtTime (std::chrono::microseconds ((juce::int64) (due * 1000.0 + off)), 4.0); if (std::abs (b - next) < 0.001) b = next;
            const double per = st.tempo() / 60.0 / 48000.0; next = b + 128.0 * per;
            ableton::LinkAudioSink::BufferHandle h (sink); const bool ok = (bool) h;
            for (int i = 0; i < 128; ++i)
            {
                const double x = b + i * per; if (std::floor (x) != std::floor (was) && std::abs (x - was) < 0.5) { tone = 0; const juce::ScopedLock g (lock); at.push_back (due + i / 48.0 + 128.0 / 48.0); } was = x;
                const float v = tone < 2400 ? 0.7f * std::cos (0.13f * (float) tone) * std::exp (-0.002f * (float) tone) : 0.0f; ++tone;
                if (ok) h.samples[2 * i] = h.samples[2 * i + 1] = (juce::int16) (v * 32767.0f);
            }
            if (ok) h.commit (st, b, 4.0, 128, 2, 48000);
        }
    }
    std::vector<double> kicks (double from, double forMs) { const juce::ScopedLock g (lock); std::vector<double> o; for (double t : at) if (t >= from && t < from + forMs) o.push_back (t); return o; }
    bool runs() const { return link.captureAppSessionState().isPlaying(); }
    double tempo() const { return link.captureAppSessionState().tempo(); }
    ableton::LinkAudio link; ableton::LinkAudioSink sink; const double each; juce::CriticalSection lock; std::vector<double> at;
};
// the mixer's own interface: 5 ms out, a crystal of its own, what it played kept
struct Desk : juce::Thread
{
    explicit Desk (LinkMix& x) : juce::Thread ("desk"), m (x) { m.prepare (48000.0, 128); tape.reserve (48000 * 200); tapeR.reserve (48000 * 200); if (! startRealtimeThread (RealtimeOptions().withPriority (6))) startThread (Priority::highest); }
    ~Desk() override { stopThread (2000); }
    void run() override
    {
        std::vector<float> l (128), r (128); t0 = juce::Time::getMillisecondCounterHiRes();
        for (juce::int64 k = 0; ! threadShouldExit(); ++k)
        {
            const double due = t0 + (double) k * each, left = due - juce::Time::getMillisecondCounterHiRes();
            late = std::max (late, -left); if (left > 0.05) std::this_thread::sleep_for (std::chrono::microseconds ((juce::int64) (left * 1000.0)));
            m.render (l.data(), r.data(), 128, due + 128.0 / 48.0 + 5.0);
            const juce::ScopedLock g (lock); tape.insert (tape.end(), l.begin(), l.end()); tapeR.insert (tapeR.end(), r.begin(), r.end());
        }
    }
    double heard (double i) const { return t0 + i / 128.0 * each + 128.0 / 48.0 + 5.0; }
    std::vector<double> kicks (double from, double forMs)
    {
        std::vector<double> out; const juce::ScopedLock g (lock); int still = 0;
        for (size_t i = 0; i < tape.size(); ++i)
        {
            const double t = heard ((double) i);
            if (std::abs (tape[i]) > 0.05f) { if (still > 4000 && t >= from && t < from + forMs) out.push_back (t); still = 0; } else ++still;
        }
        return out;
    }
    std::vector<float> cut (double from, double ms) { const juce::ScopedLock g (lock); std::vector<float> o; const auto a = (juce::int64) ((from - t0 - 128.0 / 48.0 - 5.0) / each * 128.0); for (juce::int64 i = a; i < a + (juce::int64) (ms * 48.0); ++i) o.push_back (i >= 0 && i < (juce::int64) tape.size() ? tape[(size_t) i] : 0.0f); return o; }
    float loud (double lastMs) { const juce::ScopedLock g (lock); double s = 0.0; const auto n = (size_t) (lastMs * 48.0); for (size_t i = tape.size() > n ? tape.size() - n : 0; i < tape.size(); ++i) s += (double) tape[i] * tape[i]; return (float) std::sqrt (s / (double) n); }
    LinkMix& m; const double each = 128.0 / 48.0 * 0.99995; double t0 = 0.0, late = 0.0; juce::CriticalSection lock; std::vector<float> tape, tapeR;
};
}
#endif

int mixCheck()
{
    int bad = 0;
   #if JUCE_LINUX || JUCE_MAC
    auto check = [&] (bool ok, const juce::String& s) { std::printf ("  %s  %s\n", ok ? "ok  " : "FAIL", s.toRawUTF8()); std::fflush (stdout); if (! ok) ++bad; };
    auto wait = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };
    auto until = [&] (std::function<bool()> f, int ms) { const auto t = juce::Time::getMillisecondCounter(); while (! f()) { if (juce::Time::getMillisecondCounter() - t > (juce::uint32) ms) return false; wait (10); } return true; };
    auto nowMs = [] { return juce::Time::getMillisecondCounterHiRes(); };
    const auto home = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("minij-mixcheck-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt()));
    home.createDirectory();
    {
        auto mix = std::make_unique<LinkMix> ("Mixer"); auto desk = std::make_unique<Desk> (*mix);
        wait (7000);                                    // (it has been there a while, alone)
        auto ap = std::make_unique<Rig> ("Mini-J A", true, 4.0f, 1.0), bp = std::make_unique<Rig> ("Mini-J B", true, 23.0f, 1.0001); Rig& a = *ap; Rig& b = *bp; Ticker c ("Mini-J C", 0.9999);
        Rig* rigs[2] = { &a, &b };
        for (auto* r : rigs) for (int l = 1; l < kLanes; ++l) r->ses->userSet (cx::lane (l, cx::kMute), 1.0f);
        const double bpm = a.e->tempo();
        a.link->setOn (true); wait (800); b.link->setOn (true); wait (800); c.link.enable (true);
        check (until ([&] { return mix->most() == 3; }, 10000), "The mixer finds three, and gives each a channel");
        check (std::abs (a.e->tempo() - bpm) < 0.05 && std::abs (c.tempo() - bpm) < 0.05 && std::abs (mix->tempo() - bpm) < 0.05, "Though it was there first, the tempo is theirs (" + juce::String (mix->tempo(), 1) + ")");
        wait (1000); mix->run (true);
        check (until ([&] { return a.e->isRunning() && b.e->isRunning() && c.runs(); }, 1500), "RUN on the mixer starts everyone");
        wait (5000);
        // (this machine plays four instruments at once: until it has found how long it must wait for them all)
        { int m = -1; for (int k = 0; k < 8 && m != mix->missed(); ++k) { m = mix->missed(); wait (5000); } }
        check (mix->heldMs() < 80.0f, "It finds how long that must be (" + juce::String (mix->heldMs(), 0) + " ms)");
        mix->holdAtLeast (60.0f); wait (3000);         // (and for what is measured here, room for whatever else the machine is doing)
        const int miss0 = mix->missed(); const float held = mix->heldMs();
        // each alone, and when it is heard beside when its own interface would have played it
        std::array<double, 3> behind {}; bool each = true; juce::String says;
        for (int s = 0; s < 3; ++s)
        {
            mix->solo (s, true); wait (300); const double t = nowMs(); wait (4000);
            Rig* r = nullptr; for (auto* x : rigs) if (mix->nameOf (s) == juce::String (x->getThreadName())) r = x;
            const auto own = r != nullptr ? r->kicks (t, 3600.0) : c.kicks (t, 3600.0), here = desk->kicks (t, 4000.0); double lo = 1e9, hi = -1e9; int n = 0;
            for (double o : own) for (double h : here) if (h - o > 0.0 && h - o < 200.0) { lo = std::min (lo, h - o); hi = std::max (hi, h - o); ++n; }
            each = each && n >= 5 && hi - lo < 0.5; behind[(size_t) s] = 0.5 * (hi + lo); says << (s ? ", " : "") << juce::String (behind[(size_t) s], 2);
            mix->solo (s, false);
        }
        const auto mm = std::minmax_element (behind.begin(), behind.end());
        check (each && *mm.second - *mm.first < 0.6, "All three are held back alike: " + says + " ms behind their own interfaces, and steady");
        check (mix->missed() == miss0, "Nothing came too late in all that time (held " + juce::String (held, 0) + " ms; " + juce::String (miss0) + " as they arrived)");
        {
            // what comes out is what went in: A alone, laid beside its own tape
            int sa = 0; for (int s = 0; s < 3; ++s) if (mix->nameOf (s) == "Mini-J A") sa = s;
            mix->solo (sa, true); wait (600); const auto ks = desk->kicks (nowMs() - 600.0, 600.0); const double t = ks.empty() ? nowMs() : ks.back() - 5.0; wait (600);
            const auto out = desk->cut (t, 100.0); std::vector<float> in; { const juce::ScopedLock g (a.lock); const double off = (t - behind[(size_t) sa] - a.heard (0.0)) * 48.0; for (int i = -400; i < 5200; ++i) { const auto at = (juce::int64) off + i; in.push_back (at >= 0 && at < (juce::int64) a.tape.size() ? a.tape[(size_t) at] : 0.0f); } }
            double best = 0.0; for (int lag = 0; lag < 800; ++lag) { double xy = 0, xx = 0, yy = 0; for (int i = 0; i < 4800; ++i) { const double x = in[(size_t) (i + lag)], y = out[(size_t) i]; xy += x * y; xx += x * x; yy += y * y; } best = std::max (best, xy / std::sqrt (xx * yy + 1e-12)); }
            check (best > 0.998, "And it is their sound, whole (" + juce::String (best, 5) + " alike)");
            wait (1900); const float plain = desk->loud (1818.18);
            mix->set (sa, LinkMix::bass, 0.0f); wait (2200); const float thin = desk->loud (1818.18); mix->set (sa, LinkMix::bass, 0.5f);
            mix->set (sa, LinkMix::filter, 1.0f); wait (2200); const float up = desk->loud (1818.18); mix->set (sa, LinkMix::filter, 0.5f);
            mix->set (sa, LinkMix::level, 0.4f); wait (2200); const float quiet = desk->loud (1818.18); mix->set (sa, LinkMix::level, 0.8f);
            check (thin < 0.6f * plain && up < 0.4f * plain && std::abs (quiet / plain - 0.25f) < 0.05f, "BASS, FILTER and LEVEL do what they say (" + juce::String (thin / plain, 2) + ", " + juce::String (up / plain, 2) + ", " + juce::String (quiet / plain, 2) + " of it)");
            mix->solo (sa, false);
        }
        {
            double most = 0.0; for (int s = 0; s < 3; ++s) mix->set (s, LinkMix::level, 1.0f);
            wait (4000); { const juce::ScopedLock g (desk->lock); for (size_t i = desk->tape.size() - 48000 * 3; i < desk->tape.size(); ++i) most = std::max (most, (double) std::max (std::abs (desk->tape[i]), std::abs (desk->tapeR[i]))); }
            for (int s = 0; s < 3; ++s) mix->set (s, LinkMix::level, 0.8f);
            check (most > 0.6 && most < 0.8905, "All of them at the top, it does not go over (" + juce::String (20.0 * std::log10 (most), 1) + " dB)");
        }
        {
            for (int s = 0; s < 3; ++s) mix->mute (s, true);
            const bool waited = mix->muteWaits (0); wait (700); const bool now = ! mix->muteWaits (0); wait (1800); const float none = desk->loud (909.09);
            for (int s = 0; s < 3; ++s) mix->mute (s, false); wait (1500);
            check (waited && now && none < 1.0e-4f && desk->loud (909.09) > 0.01f, "Muted on the beat, and back");
        }
        {
            int sc = 0; for (int s = 0; s < 3; ++s) if (mix->nameOf (s) == "Mini-J C") sc = s;
            mix->set (sc, LinkMix::echo, 0.5f); const int m0 = mix->missed();
            c.link.enable (false); const bool went = until ([&] { return ! mix->there (sc); }, 8000); wait (1500);
            const bool rest = desk->loud (909.09) > 0.01f; c.link.enable (true); const bool back = until ([&] { return mix->there (sc); }, 8000); wait (2500);
            check (went && rest && back && mix->nameOf (sc) == "Mini-J C" && mix->get (sc, LinkMix::echo) == 0.5f && mix->missed() - m0 <= 2, "One unplugged takes nothing from the others; plugged in again it has its own channel, as it was");
        }

        for (int s = 0; s < 3; ++s) mix->set (s, LinkMix::echo, 0.0f);
        // ---- its box (the two heavy ones gone, so the hands are not kept waiting)
        ap = nullptr; bp = nullptr; mix->run (true); until ([&] { return c.runs() && mix->most() >= 1; }, 5000); wait (1500);
        int at = 0; for (int s = 0; s < 3; ++s) if (mix->there (s)) at = s;
        PretendBoard hw; for (int k = 0; k < 4; ++k) hw.slide (k, 0.8f); juce::Thread::sleep (50);
        Unit::Setup su; su.ports = { hw.name }; su.findUsb = false; su.logs = home.getChildFile ("logs");
        auto box = std::make_unique<MixBox> (*mix, su); bool switched = false; box->onSwitch = [&] { switched = true; };
        auto tap = [&] (int k) { hw.press (k, true); wait (40); hw.press (k, false); wait (40); };
        const bool up = until ([&] { return box->linked(); }, 5000); wait (1500);
        hw.slide (0, 0.5f); wait (120);
        check (up && std::abs (mix->get (0, LinkMix::level) - 0.5f) < 0.01f && std::abs (mix->get (1, LinkMix::level) - 0.8f) < 0.01f, "On the control board: a fader is its player's level");
        hw.slide (0, 0.8f); hw.click (1, -8); wait (80); const float f0 = mix->get (1, LinkMix::filter); tap (1); hw.click (1, 8); wait (80); const float e0 = mix->get (1, LinkMix::echo);
        hw.press (1, true); wait (600); hw.press (1, false); wait (60);
        if (! (std::abs (f0 - 0.25f) < 0.01f && std::abs (e0 - 0.25f) < 0.01f)) std::printf ("    (filter %.3f echo %.3f mode %d now %.3f)\n", f0, e0, (int) box->mode (1), mix->get (1, LinkMix::echo));
        check (std::abs (f0 - 0.25f) < 0.01f && std::abs (e0 - 0.25f) < 0.01f && box->mode (1) == MixBox::echo && mix->get (1, LinkMix::echo) == 0.0f, "An encoder: FILTER, pressed ECHO, held back to none");
        tap (4 + at); const bool m2 = mix->muted (at); wait (700); const auto foot = hw.light (mjl::ringLight (at, 11)); tap (4 + at);
        hw.press (4 + at, true); wait (350); const bool s1 = mix->soloed (at); hw.press (4 + at, false); wait (60);
        check (m2 && foot[0] > 150 && foot[1] < 20 && ! mix->muted (at) && s1 && ! mix->soloed (at), "A key: tapped it mutes, its foot red; held it is that one only");
        wait (1700); int green = 0; for (int i = 0; i < 60; ++i) { green = std::max (green, hw.light (mjl::ringLight (at, 2))[1]); wait (10); }
        if (green <= 80) std::printf ("    (green %d, level %.2f, muted %d, there %d, loud %.3f, meter %.3f, page %d)\n", green, mix->get (at, LinkMix::level), (int) mix->muted (at), (int) mix->there (at), desk->loud (500.0), mix->meter (at), box->page());
        check (green > 80 && hw.light (mjl::ringLight (3, 2))[1] == 0, "Its ring is how loud it is; where no one is, it is dark");
        hw.press (4, true); wait (30); hw.press (5, true); wait (60); hw.click (2, 1); wait (400);
        { const double t0 = mix->tempo(); juce::String shown; for (int c0 = 0; c0 < 4; ++c0) { int n = 0; for (int i = 0; i < 11; ++i) n += hw.light (mjl::ringLight (c0, i))[0] > 60; shown << n; }
          hw.click (1, 1); wait (300); check (std::abs (c.tempo() - t0 - 10.0) < 0.05 && shown == juce::String (juce::roundToInt (t0 * 10.0)), "The left two keys: everyone's tempo, on the rings (" + shown + ") and by the encoders (" + juce::String (c.tempo(), 1) + ")"); }
        hw.press (4, false); hw.press (5, false); wait (80);
        hw.press (4, true); wait (30); hw.press (7, true); wait (80); hw.press (4, false); hw.press (7, false);
        check (until ([&] { return ! c.runs(); }, 1500) && ! mix->muted (0), "The two outer keys stop everyone");
        for (int k = 4; k < 8; ++k) hw.press (k, true); wait (2400); for (int k = 4; k < 8; ++k) hw.press (k, false);
        check (switched, "The four keys held ask for the other instrument");
        box = nullptr; desk = nullptr;
    }
    {
        // ---- a Mini-J with nothing plugged in
        Engine e; Session ses (e, false); juce::AudioDeviceManager none;
        Unit::Setup su; su.findUsb = false; su.devices = &none; su.sound = &e; su.logs = home.getChildFile ("logs");
        auto box = std::make_unique<Box> (e, ses, su);
        const bool alone = until ([&] { return box->withoutCard(); }, 6000);
        if (none.getCurrentAudioDevice() == nullptr)
        {
            LinkSync link (e, true, "Alone"); link.setOn (true); LinkMix mix ("Mixer"); Desk desk (mix);
            const bool met = until ([&] { return mix.most() == 1; }, 8000); mix.run (true); wait (2500);
            const auto c0 = e.cbCalls.load(); const double p0 = e.songPos(), t0 = nowMs(); wait (4000); const double s = (nowMs() - t0) / 1000.0;
            const double rate = (double) (e.cbCalls.load() - c0) * 128.0 / s, bpm = (e.songPos() - p0) / s * 60.0;
            check (alone && met && std::abs (rate / 48000.0 - 1.0) < 0.01 && std::abs (bpm - e.tempo()) < 1.0 && desk.loud (909.09) > 0.01f, "A Mini-J with no interface plays on by itself (" + juce::String (rate, 0) + " samples a second, " + juce::String (bpm, 1) + " bpm), and is heard through the mixer");
        }
        else std::printf ("  (there is a sound card here: the check with none is left out)\n");
        box = nullptr;
    }
    home.deleteRecursively();
    if (bad == 0) std::printf ("THE MIXER: ALL CHECKS PASSED\n"); else std::printf ("THE MIXER: %d CHECK(S) FAILED\n", bad);
   #endif
    return bad;
}
}
