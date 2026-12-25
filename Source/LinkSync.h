#pragma once
// Playing with others over a network: Ableton Link (third_party/link). Alone on it, nothing is changed: the rig goes by its
// own clock, and Link is told where it is. With anyone else there, the audio thread is told at each buffer which stretch of
// the shared song it is to render, so that what leaves the speakers is together; PLAY waits for the next bar everyone shares;
// PLAY, STOP and the tempo are shared. The mix is offered as a Link Audio channel (Live 12.4 and later has it as an input).
#include "Engine.h"

namespace sf0
{
int linkCheck();        // two of them, listened to (LinkCheck.cpp): --linkcheck
class LinkSync : public Engine::Lead, private juce::Timer
{
public:
    // keepsTempo: while the others play, the tempo here is theirs, and a module or a snapshot does not change it (the box,
    // which has no tempo control). Else a tempo set here is everyone's, as Link has it.
    LinkSync (Engine&, bool keepsTempo, const juce::String& name);
    ~LinkSync() override;

    void setOn (bool);
    bool isOn() const;
    int  others() const;                // how many there are besides this one (0 when it is off)
    bool withOthers() const             { return others() > 0; }
    double tempo() const;
    // What one that has no tempo of its own (the mixer) comes with: a figure no one sets by hand. Meeting it, a tempo that is
    // somebody's is kept.
    static double nobodysTempo()        { return 60.0e6 / 500026.0; }

    Told block (const Now&) noexcept override;
    void sound (const float* left, const float* right, int n, double rate) noexcept override;

private:
    void timerCallback() override;
    struct Impl; std::unique_ptr<Impl> im;
    Engine& eng; const bool keeps;

    // the audio thread's
    bool mapped = false; double map = 0.0;              // Link's clock against ours, in microseconds
    bool were = false, mine = false, seen = false;      // others were there; the transport as it was left; as the others last had it
    double settleUntil = 0.0, metUs = 0.0, saidAt = 0.0, toldBpm = -1.0, off = 0.0, soundBeat = 0.0, soundNext = -1.0e9;
    bool aligned = false, soundOk = false;
    bool left = false, leftPlaying = false, phased = false; double leftBpm = 0.0, foreignAt = 0.0;      // alone: Link as it was last left
    std::atomic<bool> playing { false };
    juce::uint32 freshAt = 0;                           // (message thread)
};
}
