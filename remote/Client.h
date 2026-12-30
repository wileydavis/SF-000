#pragma once
// Mini-J Remote's end of the wire (Source/RemoteLink.h): it looks for units on the network, joins one, and goes on looking
// when it is gone. Everything is said to its owner on the message thread.
#include "../Source/RemoteLink.h"
#include <juce_events/juce_events.h>
#include <array>
#include <atomic>
#include <functional>
#include <map>
#include <vector>

namespace sf0
{
class RemoteClient : private juce::AsyncUpdater
{
public:
    enum State { looking, joined, otherVersion };
    explicit RemoteClient (juce::String where = {}, int port = rl::kPort);      // (where: that address and no other; none: whoever answers, and minij.local)
    ~RemoteClient() override;
    std::function<void()> onChange;                     // something below is another

    // ---- what it knows (message thread)
    State state() const                 { return now.state; }
    juce::String unit() const           { return now.name; }
    juce::StringArray units() const     { return now.units; }      // every one that has answered lately
    void choose (const juce::String& name);
    // (as they are at this moment: a parameter's ring and key are worked out here, RemoteLink.h: paint)
    const std::array<uint8_t, mjl::kLights * 3>& lights();
    const std::array<uint8_t, mjl::kLights * 3>& lightsSaid() const { return now.rgb; }
    const rl::Face& face() const        { return now.face; }
    const rl::Col& col (int c) const    { return now.cols[(size_t) c]; }
    const juce::StringArray& modules() const { return now.modules; }
    const rl::Sound& sound() const      { return now.sound; }          // (where its sound can go: said for some seconds after soundDo (dTell))
    void soundDo (rl::SoundDo what, int figure = 0, const juce::String& s = {}) { uint8_t w[mjl::kMaxPayload]; mjl::Put o { w }; o.u8 (what); o.u8 ((uint8_t) figure); rl::putText (o, s, 120); say (rl::rSoundDo, w, o.n); }
    // a module on its way there: how much of it has gone (0 to 1), and what became of the last one
    struct Sending { enum How { none, going, waits, taken, refused } how = none; float part = 0.0f; juce::String file, words; juce::uint32 at = 0; };
    const Sending& sending() const      { return now.sending; }
    bool send (const juce::File&);      // (false: it cannot be read, or one is on its way)

    // ---- the hands
    void knob (int c, bool down)        { const uint8_t w[2] = { (uint8_t) c, down }; say (rl::rKnob, w, 2); }
    void knobGone (int c)               { const uint8_t w[2] = { (uint8_t) c, 2 }; say (rl::rKnob, w, 2); }       // (up, and it was no press)
    // its stack taken from its journey or let go of: the encoder pressed and turned a hair (Source/MiniPanel.h)
    void takeOver (int c)               { knob (c, true); const uint8_t w[5] = { (uint8_t) c, 1, 0, 0, 0 }; say (rl::rTurn, w, 5); knob (c, false); }
    void key (int c, bool down)         { const uint8_t w[2] = { (uint8_t) c, down }; say (rl::rKey, w, 2); }
    void turn (int c, double by);
    void fader (int c, float to);
    void run()                          { say (rl::rRun, nullptr, 0); }
    void next()                         { say (rl::rNext, nullptr, 0); }
    void pick (int module);

private:
    struct Known { State state = looking; juce::String name; juce::StringArray units; std::array<uint8_t, mjl::kLights * 3> rgb {}; rl::Face face; std::array<rl::Col, 4> cols; juce::StringArray modules; rl::Sound sound; Sending sending; };
    struct Wire;
    void handleAsyncUpdate() override;
    void say (uint8_t type, const uint8_t*, int n);

    std::array<rl::Mark, 4> marks; std::array<uint8_t, mjl::kLights * 3> lit {};
    Known now, coming; juce::CriticalSection lock;
    std::unique_ptr<Wire> wire;
    std::array<double, 4> owed {};              // (a turn smaller than the wire can say, kept)
};
}
