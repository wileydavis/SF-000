#pragma once
// A box with the control board for its face and a Raspberry Pi 5 inside, whatever it is: Mini-J (Box.h) or the mixer
// (MixBox.h). This is what they share: the wire to the board (box/link/minij_link.h) and its firmware, the hands put in order,
// the lights sent, the USB audio interface found and found again (or none: it goes on without), and the log.
#include "BoxSound.h"
#include "Engine.h"
#include "../box/board/core.h"
#include <deque>
#include <set>

namespace sf0
{
class Midi;
class LinkSync;

class Unit : private juce::Timer, private juce::AsyncUpdater, private juce::Thread
{
public:
    struct Setup
    {
        juce::StringArray ports { "/dev/ttyAMA0" };     // the wire; and the board's own USB, on the bench, is looked for by name
        bool findUsb = true;
        juce::File firmware;                            // what the board should have in it (none: it is left as it is)
        juce::File logs;                                // a folder (none: nothing is written)
        juce::AudioDeviceManager* devices = nullptr;    // looked after: opened again when an interface comes back
        juce::AudioIODeviceCallback* sound = nullptr;   // who makes the sound: with no interface it is asked for it all the same (none: it is not)
        int buffer = 128;
        Midi* midi = nullptr;                           // whose clock is followed when there is one
        LinkSync* link = nullptr;                       // others on the network, played with when there are any
        int remote = 0;                                 // where Mini-J Remote is listened for (0: it is not; -1: any port, for the checks)
        int web = 0;                                    // and where the page of it is served (RemoteHost)
        juce::File soundFile;                           // where it is kept which way the sound goes (none: any interface, and nothing kept)
        juce::File hereFor, updates;                    // its updates (box/update/minij-update): the folder where it says how it is and what is wanted, and the file that says how they are (none: there are none)
        juce::File sticks;                              // where USB sticks are mounted, each in a folder of its own (none: not looked for)
    };
    explicit Unit (Setup);
    ~Unit() override;
    static void endWhenTold();              // the program ends in order when the system says so
    static inline std::atomic<int> askedRun { 0 }, askedNext { 0 };      // RUN, and the next module, asked of the program from outside (USR1, USR2: box/pi/play), for a unit with no board yet

    // ---- how it is (any thread)
    bool linked() const                 { return juce::Time::getMillisecondCounter() - heardAt.load() < 500 && heardAt.load() != 0; }
    int  boardVersion() const           { return version.load(); }
    int  badFrames() const              { return bad.load(); }
    bool updating() const               { return upState.load() != upNone; }
    bool withoutCard() const            { return alone.load(); }
    // ---- where its sound goes (message thread)
    void soundTo (SoundWish);
    const SoundWish& soundWish() const  { return wish; }
    bool heard() const                  { return ! alone.load() || (blue != nullptr && blue->playing()); }
    juce::StringArray interfaces (bool lookAgain);                                 // those that are plugged in now
    int  pairs() const;                                                            // how many pairs of outputs the one in use has (0: none in use)
    juce::String soundSays() const;                                                // in words, for the page
    Bluetooth* bluetooth();                                                        // (made when it is first asked for)
    void say (const juce::String&);                                                // a line in the log
    std::function<void (const mjl::State&)> onState;                               // (checks)
    std::function<void()> onSwitch;                                                // the four keys held for two seconds

protected:
    // Whoever is one of these calls begin() last as it is made, and stop() as it is put away, before anything of its own goes.
    void begin();
    void stop();
    // ---- the hands (message thread). A fader is 0 to 1; a turn is in whole clicks
    virtual void knob (int c, bool down, juce::uint32 now) = 0;
    virtual void key (int c, bool down, juce::uint32 now) = 0;
    virtual void turned (int c, int clicks) = 0;
    virtual void faderTo (int c, float to) = 0;
    virtual void faderAtStart (int c, float at, bool first) = 0;    // the board has just started (first: so has this)
    virtual void boardGone() = 0;                                   // whatever was held is let go
    virtual void tick (juce::uint32 now) = 0;                       // 60 times a second
    virtual void lights (juce::uint8* rgb, juce::uint32 now) = 0;   // all 52, three bytes each, dark as they come
    virtual juce::int64 soundCalls() = 0;                           // how many buffers it has been asked for (any thread)
    virtual void logMore (juce::DynamicObject&) = 0;                // (the wire's thread, once a second)
    const Setup set;
    float boardTemp() const;                                        // the Pi's processor (0: not known)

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
    void show();
    void updateTick (juce::uint32 now);
    void updateAck (juce::uint32 next, int how, juce::uint32 now);
    void audioTick();
    void logTick();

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
    bool wasLinked = false; juce::uint32 allAt = 0;

    // a new firmware
    juce::MemoryBlock image; int imageVersion = -1; bool updateTried = false;
    juce::uint32 upAt = 0, upNext = 0; int upTries = 0;

    // how it is doing
    std::unique_ptr<juce::FileOutputStream> log; juce::CriticalSection logLock;
    double logT0 = 0.0; juce::uint32 loggedAt = 0, audioAt = 0, audioMovedAt = 0; juce::int64 audioCalls = -1; juce::int64 loggedCalls = -1;
    std::array<std::atomic<int>, 12> handled {};         // how often each control was used since the last line
    SoundWish wish; std::unique_ptr<Bluetooth> blue; juce::StringArray cardsNow; juce::String cardsListed; bool cardsLooked = false;
    struct NoCard; std::unique_ptr<NoCard> noCard; std::atomic<bool> alone { false }; juce::String cardsThen;
    struct Pi; std::unique_ptr<Pi> pi;      // its temperature, its supply: read on a thread that may wait
};
}
