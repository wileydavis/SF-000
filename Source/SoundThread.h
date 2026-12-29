#pragma once
// (Mini-J in its box) The thread that makes the sound, on a Pi that has nothing more important to do: before every other thread,
// Link's among them, on a core kept for it (box/pi/install.sh: isolcpus=3), with none of the program's memory ever put out.
// Called by whichever thread asks for sound, each time; it does something once.
#include <atomic>
#if defined (__linux__)
 #include <pthread.h>
 #include <sched.h>
 #include <sys/mman.h>
 #include <sys/resource.h>
 #include <time.h>
#endif
namespace sf0
{
struct SoundThread
{
    static inline std::atomic<bool> box { false };          // (only in the box: the app on a desk leaves its machine as it is)
    static inline std::atomic<int> priority { -1 }, core { -1 };        // what it was given, for the log
    static void here() noexcept
    {
       #if defined (__linux__)
        static thread_local bool done = false;
        if (done || ! box.load (std::memory_order_relaxed)) return;
        done = true;
        sched_param p {}; p.sched_priority = 90;
        if (pthread_setschedparam (pthread_self(), SCHED_FIFO, &p) == 0) priority = 90; else priority = 0;
        cpu_set_t one; CPU_ZERO (&one); CPU_SET (3, &one);
        core = pthread_setaffinity_np (pthread_self(), sizeof (one), &one) == 0 ? 3 : -1;
       #endif
    }
    static void begin()
    {
       #if defined (__linux__)
        box = true;
        ::mlockall (MCL_CURRENT | MCL_FUTURE);
       #endif
    }
    struct Seen { long faults = 0, switches = 0; };         // memory it had to wait to be given; times it was put aside for another
    static Seen seen() noexcept
    {
       #if defined (__linux__)
        rusage u {}; getrusage (RUSAGE_THREAD, &u); return { u.ru_minflt + u.ru_majflt, u.ru_nivcsw };
       #else
        return {};
       #endif
    }
    // how long this thread itself has worked, in seconds: not what it was kept waiting
    static double own() noexcept
    {
       #if defined (__linux__)
        timespec t {}; clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t); return (double) t.tv_sec + (double) t.tv_nsec * 1.0e-9;
       #else
        return 0.0;
       #endif
    }
};
}
