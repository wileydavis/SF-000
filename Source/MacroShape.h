#pragma once
// The shape of one of a macro's assignments: which stretch of the macro's travel it answers to, where it starts and ends, and
// the way between. FORMAT.md, "A shape". Every place that asks what a macro adds asks here: the screen, the message thread's
// sums, the audio thread's rows, the offline render. Plain old data, so the audio thread can read it as it lies.
#include <juce_core/juce_core.h>
#include <array>
#include <cmath>

namespace sf0
{
struct MacroShape
{
    enum Curve : juce::uint8 { straight = 0, slowStart, slowEnd, smooth, points, kCurves };
    static constexpr int kPointsMost = 12;
    static const char* name (int c)  { static const char* const n[kCurves] = { "linear", "slow-start", "slow-end", "smooth", "points" }; return n[juce::jlimit (0, kCurves - 1, c)]; }

    float in0 = 0.0f, in1 = 1.0f;       // the macro's place where it begins, and where it is there (0 to 1; outside them it holds)
    float from = 0.0f;                  // what it adds at the beginning (-1 to 1 of the target's travel). At the end: the assignment's amount
    juce::uint8 curve = straight, count = 0;
    std::array<float, kPointsMost> px {}, py {};        // points: across (0 to 1, the first at 0, the last at 1), and how far from the start to the end (0 to 1)

    bool plain() const               { return curve == straight && in0 == 0.0f && in1 == 1.0f && from == 0.0f; }
    bool operator== (const MacroShape& o) const
    {
        if (in0 != o.in0 || in1 != o.in1 || from != o.from || curve != o.curve) return false;
        if (curve == points) { if (count != o.count) return false; for (int i = 0; i < count; ++i) if (px[(size_t) i] != o.px[(size_t) i] || py[(size_t) i] != o.py[(size_t) i]) return false; }
        return true;
    }
    bool operator!= (const MacroShape& o) const { return ! (*this == o); }

    // how far from its start to its end, with the macro at v
    float way (float v) const
    {
        const float x = juce::jlimit (0.0f, 1.0f, (v - in0) / juce::jmax (1.0e-6f, in1 - in0));
        switch (curve)
        {
            case slowStart: return x * x;
            case slowEnd:   return x * (2.0f - x);
            case smooth:    return x * x * (3.0f - 2.0f * x);
            case points:
            {
                if (count < 2) return x;
                int i = 0; while (i < count - 2 && x >= px[(size_t) i + 1]) ++i;
                const float w = px[(size_t) i + 1] - px[(size_t) i];
                return py[(size_t) i] + (py[(size_t) i + 1] - py[(size_t) i]) * (w > 0.0f ? juce::jlimit (0.0f, 1.0f, (x - px[(size_t) i]) / w) : 1.0f);
            }
            default: return x;
        }
    }
    // What it adds with the macro at v. to: what it adds at its end. (A plain one is to * v, as every assignment was before
    // there were shapes, to the last bit; and an end is an end exactly.)
    float push (float to, float v) const
    {
        if (plain()) return to * v;
        const float w = way (v);
        return w <= 0.0f ? from : w >= 1.0f ? to : from + (to - from) * w;
    }
    MacroShape scaled (float by) const { auto s = *this; s.from *= by; return s; }      // (a macro's DEPTH: both its ends, by as much)

    // ---- as a file has it: beside the assignment's "d". Nothing is written for a plain one.
    juce::var toVar() const
    {
        auto* o = new juce::DynamicObject(); const juce::var v (o);
        if (in0 != 0.0f || in1 != 1.0f) o->setProperty ("in", juce::Array<juce::var> { in0, in1 });
        if (from != 0.0f) o->setProperty ("from", from);
        if (curve != straight) o->setProperty ("curve", name (curve));
        if (curve == points) { juce::Array<juce::var> a; for (int i = 0; i < count; ++i) a.add (juce::Array<juce::var> { px[(size_t) i], py[(size_t) i] }); o->setProperty ("points", a); }
        return v;
    }
    // Empty: it is read, whole. Else what is wrong with it, and it is left plain. (Nothing said is a plain one.)
    static juce::String read (const juce::var& v, MacroShape& to)
    {
        to = {}; if (v.isVoid()) return {};
        if (v.getDynamicObject() == nullptr) return "a shape is an object";
        auto number = [] (const juce::var& n, float lo, float hi, float& x)
        { if (! (n.isDouble() || n.isInt() || n.isInt64())) return false; const double d = (double) n; if (! std::isfinite (d) || d < lo || d > hi) return false; x = (float) d; return true; };
        for (auto& p : v.getDynamicObject()->getProperties()) if (const auto n = p.name.toString(); n != "in" && n != "from" && n != "curve" && n != "points") return "a shape has no \"" + n.substring (0, 24) + "\" here";
        MacroShape s;
        if (v.hasProperty ("in"))
        {
            const auto in = v["in"];
            if (! in.isArray() || in.size() != 2 || ! number (in[0], 0.0f, 1.0f, s.in0) || ! number (in[1], 0.0f, 1.0f, s.in1)) return "\"in\" is two numbers from 0 to 1";
            if (s.in1 - s.in0 < 0.001f) return "\"in\" has to go up: its second number above its first";
        }
        if (v.hasProperty ("from") && ! number (v["from"], -1.0f, 1.0f, s.from)) return "\"from\" is a number from -1 to 1";
        if (v.hasProperty ("curve"))
        {
            int c = 0; while (c < kCurves && v["curve"].toString() != name (c)) ++c;
            if (c == kCurves) return "\"curve\" is linear, slow-start, slow-end, smooth or points";
            s.curve = (juce::uint8) c;
        }
        if ((s.curve == points) != v.hasProperty ("points")) return "\"points\" goes with the curve \"points\", and only with it";
        if (s.curve == points)
        {
            const auto pts = v["points"];
            if (! pts.isArray() || pts.size() < 2 || pts.size() > kPointsMost) return "\"points\" is 2 to " + juce::String (kPointsMost) + " points";
            s.count = (juce::uint8) pts.size();
            for (int i = 0; i < s.count; ++i)
            {
                if (! pts[i].isArray() || pts[i].size() != 2 || ! number (pts[i][0], 0.0f, 1.0f, s.px[(size_t) i]) || ! number (pts[i][1], 0.0f, 1.0f, s.py[(size_t) i])) return "each of \"points\" is two numbers from 0 to 1";
                if (i > 0 && s.px[(size_t) i] - s.px[(size_t) i - 1] < 0.0005f) return "\"points\" go from left to right, no two at one place";
            }
            if (s.px[0] != 0.0f || s.px[(size_t) s.count - 1] != 1.0f) return "\"points\" begin at 0 and end at 1";
        }
        to = s; return {};
    }
    juce::String print() const       { return plain() ? juce::String() : juce::JSON::toString (toVar(), true); }
};
}
