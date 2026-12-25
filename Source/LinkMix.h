#pragma once
// Everyone's sound in one place: every Link Audio channel on the network (each Mini-J offers its mix as one, LinkSync.h) is
// taken in, laid on the shared song by the place in it that each piece of sound says it is from, and mixed. No screen and no
// controls of its own: what turns it is MixBox (the control board) or, one day, a window.
//
// All are held back by the same time, so they are together with each other however unevenly they come. That time starts short
// and grows by a little whenever something came too late for it.
#include "Engine.h"

namespace sf0
{
int mixCheck();         // three instruments and a mixer, listened to (MixCheck.cpp): --mixcheck

class LinkMix : public juce::AudioIODeviceCallback, private juce::Timer
{
public:
    static constexpr int kSlots = 8;
    explicit LinkMix (const juce::String& name);
    ~LinkMix() override;

    // ---- who is there (message thread). One that goes and comes again has the place it had
    bool there (int s) const                { return strips[(size_t) s]->there.load(); }
    juce::String nameOf (int s) const       { return strips[(size_t) s]->name; }
    int most() const;                       // the places in use, up to the last
    int others() const;                     // on Link, sound or none

    // ---- a place's controls (any thread), 0 to 1
    enum Knob { level = 0, filter, echo, bass, kKnobs };
    static float neutral (int k)            { return k == echo ? 0.0f : k == level ? 0.8f : 0.5f; }
    void set (int s, int k, float v)        { strips[(size_t) s]->knob[(size_t) k] = juce::jlimit (0.0f, 1.0f, v); }
    float get (int s, int k) const          { return strips[(size_t) s]->knob[(size_t) k].load(); }
    void mute (int s, bool on)              { strips[(size_t) s]->muteWant = on; }         // on the next beat, while the music runs
    bool muted (int s) const                { return strips[(size_t) s]->muteWant.load(); }
    bool muteWaits (int s) const            { return strips[(size_t) s]->muteWant.load() != strips[(size_t) s]->muteNow.load(); }
    void solo (int s, bool on)              { strips[(size_t) s]->solo = on; }
    bool soloed (int s) const               { return strips[(size_t) s]->solo.load(); }
    float meter (int s)                     { return strips[(size_t) s]->peak.exchange (0.0f); }     // the loudest since it was last asked

    // ---- the song everyone shares
    void run (bool);                        // everyone starts, on the next bar; everyone stops
    void setTempo (double bpm);             // everyone's
    bool running() const                    { return playing.load(); }
    double beat() const                     { return beatNow.load(); }
    double tempo() const                    { return bpmNow.load(); }

    float heldMs() const                    { return hold.load(); }
    void  holdAtLeast (float ms)            { hold = juce::jmax (hold.load(), juce::jlimit (5.0f, 120.0f, ms)); }
    int   missed() const                    { return misses.load(); }       // times a sound was not there when it was wanted
    juce::int64 calls() const               { return called.load(); }
    double cpu() const                      { return load.load(); }
    double master() const                   { return outPeak.load(); }
    std::function<void (const juce::String&)> onSay;

    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override {}
    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const* out, int numOut, int n, const juce::AudioIODeviceCallbackContext&) override;
    // (for whoever asks for the sound with no device: heardMs is when its first sample is heard, on Time::getMillisecondCounterHiRes)
    void prepare (double rate, int most);
    void render (float* left, float* right, int n, double heardMs);

private:
    void timerCallback() override;
    void listen (int s);                    // ask that one for its sound
    static constexpr int kRing = 1 << 15;   // two thirds of a second
    static constexpr int kTaps = 16, kPhases = 256;
    struct Impl; std::unique_ptr<Impl> im;
    struct Strip
    {
        // the network's thread writes, the audio thread reads
        std::vector<float> l = std::vector<float> ((size_t) kRing), r = std::vector<float> ((size_t) kRing);
        std::atomic<juce::int64> written { 0 };
        std::atomic<bool> there { false }, solo { false }, muteWant { false }, muteNow { false };
        std::array<std::atomic<float>, kKnobs> knob { neutral (level), neutral (filter), neutral (echo), neutral (bass) };
        std::atomic<float> peak { 0.0f };
        juce::String name;                  // (message thread)
        // the audio thread's own
        bool on = false; double pos = 0.0; float gain = 0.0f; juce::int64 lastWritten = 0; double cameAt = 0.0;
        std::array<float, kKnobs> now { neutral (level), neutral (filter), neutral (echo), neutral (bass) };
        float muteG = 1.0f, low[2] {}, ic1[2] {}, ic2[2] {};
    };
    std::array<std::unique_ptr<Strip>, kSlots> strips;
    std::vector<float> sinc, bufL, bufR, echoL, echoR, sendL, sendR;
    double sr = 48000.0, outMs = 0.0, devMs = 0.0, wallMs = 0.0; bool wallOk = false;
    bool mapped = false; double map = 0.0, beatWas = 0.0, moreAt = 0.0; juce::int64 echoAt = 0; double echoLen = 0.0; float echoLp[2] {}, echoHp[2] {};
    static constexpr int kLook = 64; std::vector<float> lookL, lookR, need, held; juce::int64 lookAt = 0; double boxSum = 0.0; float rel = 1.0f;
    std::atomic<float> hold { 20.0f }; std::atomic<int> misses { 0 }; std::atomic<juce::int64> called { 0 };
    std::atomic<bool> playing { false }; std::atomic<double> beatNow { 0.0 }, bpmNow { 120.0 }, load { 0.0 }, outPeak { 0.0 };
    juce::uint32 freshAt = 0; float holdSaid = 0.0f;
};
}
