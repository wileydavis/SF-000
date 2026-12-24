// Two whole instruments in one program, each on a pretended interface of its own (another delay out, another crystal), joined
// by Link as they would be over a cable: --linkcheck. What is measured is when each is heard.
#include "LinkSync.h"
#include "Session.h"
#include <ableton/LinkAudio.hpp>

namespace sf0
{
namespace
{
struct Rig : juce::Thread
{
    Rig (const char* name, bool keeps, float outMs, double skew) : juce::Thread (name), crystal (skew), delay (outMs)
    {
        e = std::make_unique<Engine>(); e->prepare (48000.0, kN); ses = std::make_unique<Session> (*e, false);
        e->setOutputDelayForTests (outMs);
        link = std::make_unique<LinkSync> (*e, keeps, name);
        tape.reserve (48000 * 200); pos.reserve (400 * 200);
        startThread (Priority::highest);
    }
    ~Rig() override { stopThread (2000); link = nullptr; }
    void run() override
    {
        juce::AudioBuffer<float> b (2, kN);
        t0 = juce::Time::getMillisecondCounterHiRes(); const double dur = kN / 48.0 * crystal;
        for (juce::int64 k = 0; ! threadShouldExit(); ++k)
        {
            const double due = t0 + (double) k * dur, left = due - juce::Time::getMillisecondCounterHiRes();
            if (left > 0.0) juce::Thread::sleep (juce::jmax (1, (int) left)); else late = std::max (late, -left);
            b.clear(); e->wallForTests (due); e->render (b);
            const juce::ScopedLock g (lock);
            for (int i = 0; i < kN; ++i) tape.push_back (b.getSample (0, i));
            pos.push_back (e->songPos());
        }
    }
    // when sample i of the tape is heard (the interface: one buffer, and its delay)
    double heard (double i) const { return t0 + i / 48.0 * crystal + kN / 48.0 + delay; }
    // the kicks heard from then on, for that long: where the sound first passes a tenth, after a quiet
    std::vector<double> kicks (double from, double forMs)
    {
        std::vector<double> out; const juce::ScopedLock g (lock); double quiet = 1.0e9; int still = 0;
        for (size_t i = 0; i < tape.size(); ++i)
        {
            const double t = heard ((double) i); const float a = std::abs (tape[i]);
            if (a > 0.05f) { if (still > 4000 && t >= from && t < from + forMs) out.push_back (t); still = 0; } else ++still;
        }
        juce::ignoreUnused (quiet); return out;
    }
    double songAt()     { const juce::ScopedLock g (lock); return pos.empty() ? 0.0 : pos.back(); }
    double biggestStep (size_t from)       // between two buffers, in beats
    { const juce::ScopedLock g (lock); double m = 0.0; for (size_t i = std::max ((size_t) 1, from); i < pos.size(); ++i) m = std::max (m, std::abs (pos[i] - pos[i - 1])); return m; }
    size_t count()      { const juce::ScopedLock g (lock); return pos.size(); }
    static constexpr int kN = 128;
    std::unique_ptr<Engine> e; std::unique_ptr<Session> ses; std::unique_ptr<LinkSync> link;
    const double crystal, delay; double t0 = 0.0, late = 0.0;
    juce::CriticalSection lock; std::vector<float> tape; std::vector<double> pos;
};
}

int linkCheck()
{
    int bad = 0;
    auto check = [&] (bool ok, const juce::String& s) { std::printf ("  %s  %s\n", ok ? "ok  " : "FAIL", s.toRawUTF8()); std::fflush (stdout); if (! ok) ++bad; };
    auto wait = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };
    auto until = [&] (std::function<bool()> f, int ms) { const auto t = juce::Time::getMillisecondCounter(); while (! f()) { if (juce::Time::getMillisecondCounter() - t > (juce::uint32) ms) return false; wait (10); } return true; };
    auto nowMs = [] { return juce::Time::getMillisecondCounterHiRes(); };
    Rig a ("Mini-J A", true, 4.0f, 1.0), b ("Mini-J B", true, 23.0f, 1.0001);
    // only the kick, short, so that its beginnings can be found
    for (auto* r : { &a, &b }) for (int l = 1; l < kLanes; ++l) r->ses->userSet (cx::lane (l, cx::kMute), 1.0f);
    a.link->setOn (true); wait (12500);             // (it has been there a while, standing still: it must not matter)
    a.e->setRunning (true); wait (3000);
    size_t from = a.count(); const double bpmA = a.e->tempo();
    // how far the two are apart, kick by kick
    auto apart = [&] (double since, double forMs, int& n) { const auto x = a.kicks (since, forMs), y = b.kicks (since, forMs); double worst = 0.0; n = 0; for (double t : x) { double best = 1.0e9; for (double u : y) best = std::abs (u - t) < std::abs (best) ? u - t : best; if (std::abs (best) < 200.0) { ++n; if (std::abs (best) > std::abs (worst)) worst = best; } else if (t > since + 600.0 && t < since + forMs - 600.0) return 999.0; } return worst; };

    b.ses->userSet (cx::kTempo, tempoToValue (100.0)); wait (200);
    b.link->setOn (true);
    check (until ([&] { return a.link->others() == 1 && b.link->others() == 1; }, 8000), "Two on one network find each other");
    wait (2500);
    check (a.e->isRunning() && ! b.e->isRunning() && a.biggestStep (from) < 0.02 && std::abs (a.e->tempo() - bpmA) < 0.01, "One that comes changes nothing for the one that plays (" + juce::String (a.biggestStep (from), 4) + " of a beat in one buffer at most)");
    check (std::abs (b.e->tempo() - bpmA) < 0.05, "It takes the other's tempo (" + juce::String (b.e->tempo(), 1) + ")");
    double press = nowMs(); b.e->setRunning (true); wait (120); const double early = b.songAt(); wait (5500);
    int n = 0; double off = apart (press + 2200.0, 3000.0, n);
    check (early < 0.0 || early < 0.4, "PLAY pressed, it waits for the bar");
    const double phase = std::fmod (std::abs (a.songAt() - b.songAt()) + 0.5, 4.0) - 0.5;
    check (std::abs (phase) < 0.12, "Its bars are the other's (" + juce::String (phase, 3) + " of a beat between them)");
    check (n >= 4 && std::abs (off) < 1.0, "Its kicks are heard with the other's, through interfaces 19 ms apart: " + juce::String (off, 2) + " ms at most over " + juce::String (n));
    double t = nowMs(); wait (15000); off = apart (t, 14000.0, n);
    check (n >= 20 && std::abs (off) < 1.0, "And stay so, their crystals 100 parts in a million apart: " + juce::String (off, 2) + " ms at most over " + juce::String (n));

    b.ses->userSet (cx::kTempo, tempoToValue (150.0)); wait (600);
    check (std::abs (a.e->tempo() - bpmA) < 0.05 && std::abs (b.e->tempo() - bpmA) < 0.05, "A module of another tempo does not change it for everyone");
    b.e->setRunning (false);
    check (until ([&] { return ! a.e->isRunning(); }, 1000), "STOP on either stops both");
    wait (300); b.ses->userSet (cx::kTempo, tempoToValue (125.0));
    check (until ([&] { return std::abs (a.e->tempo() - 125.0) < 0.05; }, 1500), "While they stand still the tempo follows the last one changed");
    wait (300); press = nowMs(); a.e->setRunning (true);
    check (until ([&] { return b.e->isRunning(); }, 1000), "PLAY on either starts both");
    wait (6000); off = apart (press, 5800.0, n); const double d = a.songAt() - b.songAt();
    check (n >= 6 && std::abs (off) < 1.0 && std::abs (d) < 0.12, "From the same bar, together: " + juce::String (off, 2) + " ms at most over " + juce::String (n) + ", " + juce::String (d, 3) + " of a beat between them");
    {
        // the mix on the network
        ableton::LinkAudio ear (120.0, "Ear"); ear.enableLinkAudio (true); ear.enable (true);
        std::vector<ableton::LinkAudio::Channel> ch;
        const bool listed = until ([&] { ch = ear.channels(); return ch.size() == 2; }, 8000);
        std::atomic<int> frames { 0 }, gaps { 0 }; std::atomic<float> peak { 0.0f }; std::atomic<juce::int64> last { -1 };
        double got = 0.0;
        if (listed)
        {
            ableton::LinkAudioSource src (ear, ch[0].id, [&] (ableton::LinkAudioSource::BufferHandle h)
            {
                frames += (int) h.info.numFrames; if (last >= 0 && (juce::int64) h.info.count != last + 1) ++gaps; last = (juce::int64) h.info.count;
                float p = peak; for (size_t i = 0; i < h.info.numFrames * h.info.numChannels; ++i) p = std::max (p, std::abs ((float) h.samples[i] / 32768.0f)); peak = p;
            });
            until ([&] { return frames > 0; }, 4000); frames = 0; gaps = 0; const double t1 = nowMs(); wait (4000); got = frames / ((nowMs() - t1) * 48.0);
        }
        check (listed && std::abs (got - 1.0) < 0.03 && gaps == 0 && peak > 0.1f, "The mix of each is a channel others can listen to: " + juce::String (100.0 * got, 1) + "% of it arrived, " + juce::String (gaps.load()) + " gaps, peak " + juce::String (peak.load(), 2));
    }
    from = b.count(); a.link->setOn (false); wait (3000);
    check (b.e->isRunning() && a.e->isRunning() && b.link->others() == 0 && b.biggestStep (from) < 0.02, "The other gone, each goes on alone without a jump");
    b.e->setRunning (false); wait (300); a.link->setOn (true);
    until ([&] { return b.link->others() == 1; }, 8000); wait (2500);
    check (a.e->isRunning() && ! b.e->isRunning(), "Joined again while one plays, the other waits to be told");
    std::printf ("  (latest a buffer began: %.1f and %.1f ms)\n", a.late, b.late);
    if (bad == 0) std::printf ("LINK: ALL CHECKS PASSED\n"); else std::printf ("LINK: %d CHECK(S) FAILED\n", bad);
    return bad;
}
}
