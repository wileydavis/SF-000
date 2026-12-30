#pragma once
// Mini-J in its box: the engine with no screen, on the Raspberry Pi 5 (--box). The control board is its panel, over four
// wires (box/link/minij_link.h); the sound goes to the USB audio interface, the clock to every USB MIDI port (Midi.cpp);
// and it writes down how it is doing, so that a closed box that fails has said why.
#include "MiniPanel.h"
#include "Unit.h"
#include "RemoteHost.h"

namespace sf0
{
int boxTake (const juce::File&, int buffer, double seconds);     // (BoxCheck.cpp)
int remoteCheck();      // Mini-J Remote against all of this (RemoteCheck.cpp): --remotecheck
int boxCheck();         // the board's own code against all of this, over a pretended wire (BoxCheck.cpp): --boxcheck

class Box : public Unit
{
public:
    Box (Engine&, Session&, Setup);
    ~Box() override;

    MiniPanel panel;
    bool picked (int c) const           { return faders[(size_t) c].picked; }      // (message thread)
    int stickGood() const { return shownGood; } int stickBad() const { return shownBad; }      // of the last stick: files taken in, files that could not be

private:
    void knob (int c, bool d, juce::uint32 now) override    { panel.knob (c, d, now); }
    void key (int c, bool d, juce::uint32 now) override     { panel.key (c, d, now); }
    void turned (int c, int clicks) override;
    void faderTo (int c, float to) override                 { fader (c, to); }
    void faderAtStart (int c, float at, bool first) override{ faders[(size_t) c] = Fader(); fader (c, at, first); }     // (as the box comes up, its macros are where its faders stand)
    void boardGone() override                               { panel.letGo(); }
    void tick (juce::uint32 now) override;
    void lights (juce::uint8*, juce::uint32 now) override;
    juce::int64 soundCalls() override                       { return eng.cbCalls.load(); }
    void logMore (juce::DynamicObject&) override;
    void fader (int c, float to, bool take = false);
    void clockTick (juce::uint32 now);
    void stickTick();
    void takeStick (const juce::File&);
    void takeFiles (const juce::Array<juce::File>&, bool replace); juce::String tookWhy;
    std::vector<std::pair<juce::File, int>> sent;       // (files from a remote, waiting for the music to stop; and whose)

    void remoteTick (const juce::uint8* rgb);
    // its updates: another program does them (docs/UPDATES.md). This one says how it is, passes on what is asked, and shows how it goes
    void updateTick (juce::uint32 now); void updateDo (int what); void wish (const juce::var&, const char* name = "wish"); void netDo (int what, bool hidden, const juce::String& ssid, const juce::String& word);
    juce::uint32 updateAt = 0, upSince = 0, stoppedAt = 0; juce::int64 callsThen = 0; int callsMoved = 0, build = 0; juce::Time updatesRead, netRead; rl::Update up; rl::Net net;
    std::array<float, 4> parked {};                 // where a remote left a fader that has no macro: there it stays, as a real one would
    void soundDo (int what, int figure, const juce::String&); void soundTell(); juce::uint32 soundAskedAt = 0, soundToldAt = 0, litAt = 0;

    Engine& eng; Session& ses;
    std::unique_ptr<RemoteHost> remote; juce::uint32 facedAt = 0; rl::Face face;      // (Mini-J Remote, on another machine of this network)
public:
    int remotePort() const { return remote != nullptr ? remote->port() : 0; } int webPort() const { return remote != nullptr ? remote->webPort() : 0; }
private:
    struct Fader { float at = -1.0f, sent = -1.0f; bool picked = false; };
    std::array<Fader, 4> faders;
    std::set<juce::String> sticksSeen; juce::uint32 stickAt = 0, shownAt = 0; int shownGood = 0, shownBad = 0;
    juce::uint32 ranAt = 0, clockAt = 0; int withN = 0;
    juce::uint32 moduleShownAt = 0; bool moduleShown = false; int moduleShownN = 0;
    int overs = 0; int oversOwn = 0;
    juce::CriticalSection nameLock; juce::String logName;      // (the module that is on: the message thread says it, the log's thread writes it down)
    void dropModule (int i, const juce::String& name);
    void gapTick (juce::uint32 now); std::atomic<int> gaps { 0 }, dries { 0 }; int gapLate = 0, gapDry = 0, gapStarts = -1, gapsWrote = 0, driesWrote = 0, gapModule = -2, gapsThen = 0; juce::uint32 gapAt = 0, gapQuiet = 0;
};
}
