#pragma once
// The control board with no board: its own firmware code (box/board/core.h, the same lines the RP2350B runs) with pretended
// pins, on a pretended wire (a pty). For the checks (BoxCheck.cpp, MixCheck.cpp).
#include "Unit.h"
#if JUCE_LINUX || JUCE_MAC
 #include <fcntl.h>
 #include <stdlib.h>
 #include <termios.h>
 #include <unistd.h>
#endif


#if JUCE_LINUX || JUCE_MAC
namespace sf0
{
struct PretendFlash
{
    std::vector<uint8_t> mem = std::vector<uint8_t> (mjb::Updater<PretendFlash>::kMost + 4096, 0x55);
    bool erase (uint32_t at)                        { std::fill_n (mem.begin() + at, 4096, (uint8_t) 0xff); juce::Thread::sleep (4); return true; }
    bool write (uint32_t at, const uint8_t* page)   { for (int i = 0; i < 256; ++i) mem[at + (uint32_t) i] &= page[i]; return memcmp (mem.data() + at, page, 256) == 0; }     // (flash only clears bits: an erase forgotten is found out)
    const uint8_t* read() const                     { return mem.data(); }
};
struct PretendBoard : juce::Thread
{
    PretendBoard() : juce::Thread ("pretend board")
    {
        fd = ::posix_openpt (O_RDWR | O_NOCTTY | O_NONBLOCK); ::grantpt (fd); ::unlockpt (fd); name = ::ptsname (fd);
        hold = ::open (name.toRawUTF8(), O_RDWR | O_NOCTTY);        // (kept open, so the pty lives while the other end comes and goes)
        termios t {}; ::tcgetattr (hold, &t); ::cfmakeraw (&t); ::tcsetattr (hold, TCSANOW, &t);
        make(); startThread (Priority::high);
    }
    ~PretendBoard() override { stopThread (2000); ::close (hold); ::close (fd); }
    void make() { b = std::make_unique<mjb::Board<PretendFlash>> (flash); b->boot = ++boots; b->version = version; b->id = 0xb0a4d; }
    void run() override
    {
        juce::Random r (7);
        while (! threadShouldExit())
        {
            const auto ms = juce::Time::getMillisecondCounter();
            const juce::ScopedLock g (lock);
            // the hands as pins: an encoder a quarter at a time through its four states
            for (int k = 0; k < 4; ++k)
            {
                uint8_t ab = 0;
                for (int c = 0; c < 4; ++c)
                {
                    if (turn[c] != 0) { const int d = turn[c] > 0 ? 1 : -1; phase[c] = (phase[c] + d) & 3; turn[c] -= d; }
                    static const uint8_t at[4] = { 0b11, 0b10, 0b00, 0b01 };       // (both open at a click; A closes first, clockwise. Bit 0 is A)
                    ab |= (uint8_t) (at[phase[c]] << (2 * c));
                }
                b->hands.encoders (ab);
            }
            b->hands.switches ((uint8_t) (down ^ (bounce > 0 && --bounce % 2 ? bounceBit : 0)), ms);
            uint16_t f[4]; for (int c = 0; c < 4; ++c) f[c] = (uint16_t) juce::jlimit (0, 4095, fader[c] + r.nextInt (5) - 2);
            b->hands.faders (f);
            auto send = [&] (const uint8_t* p, int n)
            {
                if (cut) return;
                std::vector<uint8_t> w (p, p + n);
                for (auto& x : w) if (noise > 0.0f && r.nextFloat() < noise) x ^= (uint8_t) (1 << r.nextInt (8));
                (void) ! ::write (fd, w.data(), w.size());
            };
            uint8_t in[2048];
            const auto n = ::read (fd, in, sizeof (in));
            for (int i = 0; i < (int) n; ++i) { if (cut) continue; uint8_t x = in[i]; if (noise > 0.0f && r.nextFloat() < noise) x ^= (uint8_t) (1 << r.nextInt (8)); b->byte (0, x, ms, send); }
            b->tick (ms, send);
            if (b->lightsDue (ms)) { b->lights.work (fault, ms); ++frames; }
            if (b->update.go)
            {
                const int v = mjb::versionIn (flash.read(), b->update.size);
                written.assign (flash.mem.begin(), flash.mem.begin() + b->update.size);
                version = (uint16_t) v; make();             // (it starts again as the new one)
            }
            const juce::ScopedUnlock u (lock);
            wait (1);
        }
    }
    void click (int c, int n)       { const juce::ScopedLock g (lock); turn[c] += n * 4; }
    void press (int k, bool d)      { const juce::ScopedLock g (lock); if (d) down |= (uint8_t) (1 << k); else down &= (uint8_t) ~(1 << k); bounceBit = (uint8_t) (1 << k); bounce = 5; }
    void slide (int c, float v)     { const juce::ScopedLock g (lock); fader[c] = juce::roundToInt (v * 4095.0f); }
    std::array<int, 3> light (int i){ const juce::ScopedLock g (lock); const auto* w = b->lights.want + i * 3; return { w[0], w[1], w[2] }; }

    PretendFlash flash; std::unique_ptr<mjb::Board<PretendFlash>> b;
    juce::CriticalSection lock; juce::String name; int fd = -1, hold = -1;
    int turn[4] {}, phase[4] {}, fader[4] {}, bounce = 0; uint8_t down = 0, bounceBit = 0, boots = 0; uint16_t version = mjb::kVersion;
    std::atomic<float> noise { 0.0f }; std::atomic<bool> cut { false }, fault { false }; std::atomic<int> frames { 0 };
    std::vector<uint8_t> written;
};
}
#endif
