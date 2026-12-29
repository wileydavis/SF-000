#pragma once
// The Mini-J as it is printed (remote/minij.mesh: the case's own parts, colours and lettering), lit, in OpenGL 3.2. It draws
// and it says what the pointer is on; it knows nothing of the network. Measures are the case's: millimetres, x to the right,
// y away from the player, z up; the lid's face is at z 12.
#include <juce_opengl/juce_opengl.h>
#include <array>
#include <functional>
#include <memory>

namespace sf0
{
class View : public juce::Component
{
public:
    View();
    ~View() override;

    struct Look
    {
        std::array<float, 4> knob {}, fader {}, key {};         // turned (degrees), where (0 to 1), how far down (0 to 1)
        std::array<juce::uint8, 52 * 3> lights {};              // by the board's own numbers
        float awake = 1.0f;                                     // 0: nobody is there: the whole of it dim
        bool operator== (const Look& o) const { return knob == o.knob && fader == o.fader && key == o.key && lights == o.lights && awake == o.awake; }
    };
    void set (const Look&);

    enum What { nothing, aKnob, aFader, aKey };
    struct Hit { What what = nothing; int c = 0; };
    Hit at (juce::Point<float>) const;
    float faderPlace (juce::Point<float>) const;                // how far along the slots the pointer is, in fader travels
    float columnX (int c) const;                                // where that column's front is across the window

    // the eye: round it (degrees), up (90: straight down), and how near (1: all of it in the window)
    struct Eye { float turn = 0.0f, tilt = 66.0f, near_ = 1.0f; };
    void setEye (Eye); Eye eye() const { return e; }

    void resized() override { setEye (e); }
    juce::Image picture (int timeoutMs = 20000);                // (checks) the next frame, as drawn
    juce::String trouble() const;                               // it could not be drawn, and why

    static float colX (int c) { return 12.0f + 80.0f / 3.0f * (float) c; }

private:
    struct Impl; std::unique_ptr<Impl> impl;
    Eye e; Look look;
};
}
