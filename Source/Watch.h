#pragma once
// (the hundred and sixtieth build) What the message thread is doing, for the start watch (Main.cpp): the first two minutes
// after the instrument opens are watched, and each time the screen's thread is held up, or the sound runs late, it is
// written down with what was going on. Wiley, Dec 13: "it's still doing the stutter laggy thing when it starts up
// sometimes." Kept beside the session as start.log.
#include <atomic>

namespace sf0
{
namespace watch
{
inline std::atomic<const char*>& doing() { static std::atomic<const char*> d { nullptr }; return d; }
// Put at the head of a piece of the message thread's work: while it runs, the watch says that is what held it.
struct Doing
{
    explicit Doing (const char* what) : was (doing().exchange (what)) {}
    ~Doing() { doing().store (was); }
    Doing (const Doing&) = delete;
    Doing& operator= (const Doing&) = delete;
    const char* was;
};
}
}
