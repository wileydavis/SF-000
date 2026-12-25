#pragma once
// A whole instrument on a pretended interface of its own (another delay out, another crystal), joined to the others by Link
// as it would be over a cable, and what it played kept with when it was heard. For the checks (LinkCheck.cpp, MixCheck.cpp).
#include "LinkSync.h"
#include "Session.h"
#include <thread>

namespace sf0
{
struct Rig : juce::Thread
{
    Rig (const char* name, bool keeps, float outMs, double skew) : juce::Thread (name), crystal (skew), delay (outMs)
    {
        e = std::make_unique<Engine>(); e->prepare (48000.0, kN); ses = std::make_unique<Session> (*e, false);
        e->setOutputDelayForTests (outMs);
        link = std::make_unique<LinkSync> (*e, keeps, name);
        tape.reserve (48000 * 200); pos.reserve (400 * 200);
        if (! startRealtimeThread (RealtimeOptions().withPriority (5))) startThread (Priority::highest);
    }
    ~Rig() override { stopThread (2000); link = nullptr; }
    void run() override
    {
        juce::AudioBuffer<float> b (2, kN);
        t0 = juce::Time::getMillisecondCounterHiRes(); const double dur = kN / 48.0 * crystal;
        for (juce::int64 k = 0; ! threadShouldExit(); ++k)
        {
            const double due = t0 + (double) k * dur, left = due - juce::Time::getMillisecondCounterHiRes();
            if (left > 0.0) std::this_thread::sleep_for (std::chrono::microseconds ((juce::int64) (left * 1000.0))); else late = std::max (late, -left);
            const double w0 = juce::Time::getMillisecondCounterHiRes(); b.clear(); e->wallForTests (due); e->render (b); used += 0.01 * ((juce::Time::getMillisecondCounterHiRes() - w0) / dur - used);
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
    const double crystal, delay; double t0 = 0.0, late = 0.0, used = 0.0;
    juce::CriticalSection lock; std::vector<float> tape; std::vector<double> pos;
};
}
