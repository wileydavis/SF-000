#pragma once
// Mini-J in its box: the engine with no screen, on the Raspberry Pi 5 (--box). The control board is its panel, over four
// wires (box/link/minij_link.h); the sound goes to the USB audio interface, the clock to every USB MIDI port (Midi.cpp);
// and it writes down how it is doing, so that a closed box that fails has said why.
#include "MiniPanel.h"
#include "../box/board/core.h"
#include <deque>
#include <set>

namespace sf0
{
class Midi;
class LinkSync;
int boxTake (const juce::File&, int buffer, double seconds);     // (BoxCheck.cpp)
int boxCheck();         // the board's own code against all of this, over a pretended wire (BoxCheck.cpp): --boxcheck

class Box : private juce::Timer, private juce::AsyncUpdater, private juce::Thread
{
public:
    struct Setup
    {
        juce::StringArray ports { "/dev/ttyAMA0" };     // the wire; and the board's own USB, on the bench, is looked for by name
        bool findUsb = true;
        juce::File firmware;                            // what the board should have in it (none: it is left as it is)
        juce::File logs;                                // a folder (none: nothing is written)
        juce::AudioDeviceManager* devices = nullptr;    // looked after: opened again when an interface comes back
        int buffer = 128;
        Midi* midi = nullptr;                           // whose clock is followed when there is one
        LinkSync* link = nullptr;                       // others on the network, played with when there are any
        juce::File sticks;                              // where USB sticks are mounted, each in a folder of its own (none: not looked for)
    };
    Box (Engine&, Session&, Setup);
    ~Box() override;
    static void endWhenTold();              // the program ends in order when the system says so

    MiniPanel panel;

    // ---- how it is (any thread)
    bool linked() const                 { return juce::Time::getMillisecondCounter() - heardAt.load() < 500 && heardAt.load() != 0; }
    int  boardVersion() const           { return version.load(); }
    int  badFrames() const              { return bad.load(); }
    bool updating() const               { return upState.load() != upNone; }
    bool picked (int c) const           { return faders[(size_t) c].picked; }      // (message thread)
    void say (const juce::String&);                                                // a line in the log
    int stickGood() const { return shownGood; } int stickBad() const { return shownBad; }      // of the last stick: files taken in, files that could not be
    std::function<void (const mjl::State&)> onState;                               // (checks)

    // ---- how far a click goes: the ring's whole travel in 48 clicks (two turns) on a stack, 32 on the rest
    static constexpr float kStackClick = 1.0f / 48.0f, kClick = 1.0f / 32.0f;

private:
    struct Port { juce::String name; int fd = -1; mjl::Reader in; juce::uint32 goodAt = 0, triedAt = 0; };
    enum UpState { upNone = 0, upBegin, upData, upGo, upWait };

    void run() override;                    // the wire's thread: what comes in, and a new firmware going out
    void timerCallback() override;          // 60 times a second: holds, lights
    void handleAsyncUpdate() override;      // what the hands did, at once
    void frame (Port&, juce::uint32 now);
    void openPorts (juce::uint32 now);
    void send (juce::uint8 type, const juce::uint8* p, int n);
    void hands (const mjl::State&, juce::uint32 now);
    void fader (int c, int raw, bool take = false);
    void lights();
    void updateTick (juce::uint32 now);
    void updateAck (juce::uint32 next, int how, juce::uint32 now);
    void audioTick();
    void clockTick (juce::uint32 now);
    void stickTick();
    void takeStick (const juce::File&);
    void logTick();

    Engine& eng; Session& ses; const Setup set;

    // the wire (its thread's, but for what is said)
    std::vector<std::unique_ptr<Port>> ports;
    juce::CriticalSection portLock; Port* live = nullptr; juce::uint8 seq = 0;
    std::atomic<juce::uint32> heardAt { 0 };
    std::atomic<int> version { -1 }, bad { 0 }, upState { upNone };
    mjl::Health health; juce::CriticalSection healthLock;
    juce::CriticalSection qLock; std::deque<std::pair<mjl::State, juce::uint32>> q;

    // the hands (message thread)
    bool known = false; mjl::State was;
    std::array<int, 4> clicks {};
    struct Fader { float at = -1.0f, sent = -1.0f; bool picked = false; };
    std::array<Fader, 4> faders;
    bool wasLinked = false;
    std::set<juce::String> sticksSeen; juce::uint32 stickAt = 0, shownAt = 0; int shownGood = 0, shownBad = 0;
    juce::uint32 ranAt = 0, clockAt = 0; int withN = 0;
    juce::uint32 moduleShownAt = 0; bool moduleShown = false; int moduleShownN = 0;

    // a new firmware
    juce::MemoryBlock image; int imageVersion = -1; bool updateTried = false;
    juce::uint32 upAt = 0, upNext = 0; int upTries = 0;

    // how it is doing
    std::unique_ptr<juce::FileOutputStream> log; juce::CriticalSection logLock;
    double logT0 = 0.0; juce::uint32 loggedAt = 0, audioAt = 0, audioMovedAt = 0; juce::int64 audioCalls = -1; int overs = 0; juce::int64 loggedCalls = -1;
    std::array<std::atomic<int>, 12> handled {};         // how often each control was used since the last line
    struct Pi; std::unique_ptr<Pi> pi;      // its temperature, its supply: read on a thread that may wait
};
}
