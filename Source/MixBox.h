#pragma once
// The mixer in a Mini-J's box (Unit.h, LinkMix.h): the same control board, another job. Each column is one player.
//   fader      its level                            encoder   turned: FILTER (white), ECHO (blue) or BASS (orange); pressed: the next of
//   key, tap   mute, on the beat                              the three; held: back to where it does nothing
//   key, held  only this one, for as long as it is held
//   1 and 4    everyone starts, or stops            2 and 3   the next four players
//   1 and 2    held together: everyone's TEMPO, as on a Mini-J (the rings its figures; encoder 2 tens, 3 ones, 4 tenths;
//              key 4 tapped along)
//   ring       how loud it is; what the encoder is set to while it is turned
#include "Unit.h"
#include "LinkMix.h"

namespace sf0
{
class MixBox : public Unit
{
public:
    MixBox (LinkMix&, Setup);
    ~MixBox() override                  { stop(); }
    enum Mode { filter = 0, echo, bass, kModes };
    int page() const                    { return page_; }
    Mode mode (int c) const             { return cols[(size_t) c].mode; }
    static constexpr float kClick = 1.0f / 32.0f;

private:
    void knob (int c, bool down, juce::uint32 now) override;
    void key (int c, bool down, juce::uint32 now) override;
    void turned (int c, int clicks) override;
    void faderTo (int c, float to) override;
    void faderAtStart (int c, float at, bool first) override;
    void boardGone() override;
    void tick (juce::uint32 now) override;
    void lights (juce::uint8* rgb, juce::uint32 now) override;
    juce::int64 soundCalls() override   { return mix.calls(); }
    void logMore (juce::DynamicObject&) override;
    int at (int c) const                { return page_ * 4 + c; }
    int ctl (int c) const               { static constexpr int k[kModes] = { LinkMix::filter, LinkMix::echo, LinkMix::bass }; return k[cols[(size_t) c].mode]; }

    LinkMix& mix; int page_ = 0;
    struct Col { Mode mode = filter; bool kDown = false, kSpent = false, down = false, spent = false; juce::uint32 kAt = 0, downAt = 0, shownAt = 0; float fader = 0.0f, level = 0.0f; bool holds = true; };
    std::array<Col, 4> cols; juce::uint32 pageAt = 0; int missedSaid = 0;
    bool tempoIn = false; double bpm = 120.0; int taps = 0; juce::uint32 tapFirst = 0, tapLast = 0;
    void tempoTo (double v) { bpm = std::round (juce::jlimit (60.0, 200.0, v) * 10.0) / 10.0; mix.setTempo (bpm); }
};
}
