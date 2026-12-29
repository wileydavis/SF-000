#pragma once
// (Mini-J in its box) Another core for a synth with many notes ringing (suite/modules/SynthEngine.h: Hand). A note is a sum of its own
// with nothing in it of another's, so the sound's thread and this one each take the next that nobody has taken, until there are
// none. If this one has not begun by then it is told not to, and is not waited for.
#include "../suite/modules/SynthEngine.h"
#include <atomic>
#if defined (__linux__)
 #include <pthread.h>
 #include <sched.h>
 #include <semaphore.h>
#endif
namespace sf0
{
#if defined (__linux__)
class SecondHand : public sf::SynthEngine::Hand, juce::Thread
{
public:
    SecondHand() : juce::Thread ("Mini-J second hand") { sem_init (&bell, 0, 0); sf::SynthEngine::hand = this; if (! startRealtimeThread (RealtimeOptions().withPriority (8))) startThread (Priority::highest); }
    ~SecondHand() override { if (sf::SynthEngine::hand == this) sf::SynthEngine::hand = nullptr; signalThreadShouldExit(); sem_post (&bell); stopThread (2000); sem_destroy (&bell); }
    // ---- the sound's thread, always both, in this order
    void offer (void (*work) (void*), void* what) noexcept override { fn = work; arg = what; state.store (offered, std::memory_order_release); sem_post (&bell); }
    void finish() noexcept override
    {
        int was = offered;
        if (state.compare_exchange_strong (was, none, std::memory_order_acq_rel)) { alone.fetch_add (1, std::memory_order_relaxed); return; }
        while (state.load (std::memory_order_acquire) != done) pause();
        state.store (none, std::memory_order_relaxed); shared.fetch_add (1, std::memory_order_relaxed);
    }
    std::atomic<juce::uint32> shared { 0 }, alone { 0 };        // how often it was taken up, and how often not
private:
    enum { none, offered, taken, done };
    static void pause() noexcept
    {
       #if defined (__aarch64__)
        __asm__ __volatile__ ("yield");
       #elif defined (__x86_64__)
        __builtin_ia32_pause();
       #endif
    }
    void run() override
    {
        // (below the sound's own thread and above everything else's, on the core before its; not on that one)
        sched_param p {}; p.sched_priority = 88; pthread_setschedparam (pthread_self(), SCHED_FIFO, &p);
        cpu_set_t one; CPU_ZERO (&one); CPU_SET (2, &one); pthread_setaffinity_np (pthread_self(), sizeof (one), &one);
        while (! threadShouldExit())
        {
            while (sem_wait (&bell) != 0) {}
            int was = offered;
            if (! state.compare_exchange_strong (was, taken, std::memory_order_acq_rel)) continue;
            { const juce::ScopedNoDenormals quick; fn (arg); }
            state.store (done, std::memory_order_release);
        }
    }
    sem_t bell; std::atomic<int> state { none };
    void (*fn) (void*) = nullptr; void* arg = nullptr;
};
#else
class SecondHand : public sf::SynthEngine::Hand { public: void offer (void (*)(void*), void*) noexcept override {} void finish() noexcept override {} std::atomic<juce::uint32> shared { 0 }, alone { 0 }; };
#endif
}
