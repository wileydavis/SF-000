#pragma once
// Link's own thread carries the sound: it goes before everything but the thread that makes the sound (SoundThread.h), so a busy machine does not hold it up.
#include <ableton/LinkAudio.hpp>
#if JUCE_LINUX || JUCE_MAC
 #include <pthread.h>
#endif
namespace sf0
{
inline void raiseLinkThread (ableton::LinkAudio& link)
{
   #if JUCE_LINUX || JUCE_MAC
    link.callOnLinkThread ([] { sched_param p {}; const int lo = sched_get_priority_min (SCHED_RR), hi = sched_get_priority_max (SCHED_RR); p.sched_priority = lo + (hi - lo) * 7 / 10; pthread_setschedparam (pthread_self(), SCHED_RR, &p); });
   #else
    juce::ignoreUnused (link);
   #endif
}
}
