#pragma once
// Where a box's sound goes, as chosen from the page or the remote and kept: whatever USB interface there is, one of them by
// name with a pair of its outputs, or Bluetooth headphones.
//
// Bluetooth is the system's (bluetoothctl, and bluealsa with aplay: box/pi/install.sh puts them in). The engine plays to the
// clock of the machine as it does with no interface at all, on the same thread, and what it makes is left in a buffer; a thread
// of its own, that may wait, hands it to aplay. So nothing Bluetooth does can hold up the sound's thread, and none of it is in
// this program. Programs are started with posix_spawn and never by a copy of this one (Unit.cpp: Pi).
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <deque>
#include <vector>

namespace sf0
{
struct SoundWish
{
    enum How { any = 0, interface_, bluetooth };
    int how = any;
    juce::String name;          // the interface's; or the headphones', to be shown
    juce::String mac;           // theirs
    int pair = 0;               // which two of an interface's outputs (0: 1 and 2)
    float level = 0.6f;         // how loud the headphones are sent it, 0 to 1
    static SoundWish read (const juce::File&);
    void write (const juce::File&) const;
};

// What a program says, or what became of it, with no shell in between
juce::String saidBy (const juce::StringArray& command, int waitMs, const std::atomic<bool>* stop = nullptr);

class Bluetooth : private juce::Thread
{
public:
    struct Device { juce::String mac, name; bool paired = false, connected = false, sound = false; };
    Bluetooth();
    ~Bluetooth() override;

    // ---- any thread
    bool there() const                  { return has.load(); }          // the system has it, and it is on
    bool looking() const                { return scanning.load(); }
    bool playing() const                { return sounding.load(); }     // it is going out to them
    std::vector<Device> devices() const;
    juce::String word() const;                                          // what it is doing, or why it could not
    void look();                                                        // for headphones that can be paired
    void use (const juce::String& mac);                                 // paired if they are not, joined, and joined again whenever they are gone (empty: no one's)
    void forget (const juce::String& mac);
    juce::StringArray happened();                                       // since it was last asked: for the unit's log
    void setLevel (float v)             { level = v; }
    static bool isMac (const juce::String&);

    // ---- the sound's thread: two channels at 48 kHz. Never waits
    void give (const float* l, const float* r, int n);

private:
    void run() override;                                                // the talk with bluetoothctl
    struct Pump : juce::Thread { explicit Pump (Bluetooth& o) : juce::Thread ("Mini-J headphones"), b (o) {} ~Pump() override { stopThread (3000); } void run() override; Bluetooth& b; };
    juce::String ctl (const juce::StringArray&, int waitMs);
    void refresh();
    void say (const juce::String&);
    void note (const juce::String& s)   { const juce::ScopedLock g (lock); if (notes.size() < 50) notes.add (s); }
    juce::StringArray notes; std::atomic<bool> rejoin { false };        // (rejoin: they are joined, and yet take nothing)
    juce::String btctl, aplay;
    std::atomic<bool> has { false }, scanning { false }, sounding { false }, wantsLook { false }, joined { false };
    std::atomic<float> level { 0.6f };
    mutable juce::CriticalSection lock; std::vector<Device> list; juce::String words, wanted, dropped; juce::String joinedTo;
    juce::StringArray known;                                            // (looked up already)
    static constexpr int kRoom = 1 << 14;                               // frames: a third of a second
    std::vector<juce::int16> ring = std::vector<juce::int16> ((size_t) kRoom * 2);
    std::atomic<juce::uint32> in { 0 }, out { 0 };
    std::unique_ptr<Pump> pump;
};
}
