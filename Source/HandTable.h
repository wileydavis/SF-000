#pragma once
// (Mini-J) The eleven parameters an encoder steps through in PARAMETER: their order, the short name each has wherever Mini-J is
// played, and its colour. The one place these are written down: the box, the stage, both banks and the remotes read them here (the
// phone's page has a copy, held against this by --remotecheck). What each of them turns is Session::handDest.
// Nothing of the engine or of JUCE is in here, so the remote can have it.
#include <cmath>
#include <cstdint>

namespace sf0::hand
{
constexpr int kParams = 11, kArc = 11, kCells = 16;         // (as many as a ring has lights; and a bank's cells: the eleven, then LEVEL, the instrument's own, and the EQ's three)
struct Param { const char* label; uint8_t rgb[3]; };
inline constexpr Param params[kParams] = {
    { "GATE",  { 255, 0, 0 } },     { "DENS",  { 255, 95, 0 } },   { "FILT",  { 255, 200, 0 } },  { "CUT",   { 0, 255, 40 } },
    { "RES",   { 0, 255, 145 } },   { "ENV",   { 0, 235, 255 } },  { "CHAR",  { 0, 140, 255 } },  { "DRIVE", { 40, 65, 255 } },
    { "TUNE",  { 110, 50, 255 } },  { "SND A", { 185, 45, 255 } }, { "SND B", { 255, 40, 155 } } };
constexpr int within (int p) { return p < 0 ? 0 : p >= kParams ? kParams - 1 : p; }        // (a number from a wire is never an index as it comes)
constexpr const uint8_t* colour (int p) { return params[within (p)].rgb; }
constexpr const char* label (int p) { return params[within (p)].label; }

// ---- the ring. A key tapped: one light, the place of the parameter now chosen, for half a second; then over a tenth of a second
// what it stands at, and that from then on.
constexpr uint32_t kDotMs = 500, kFadeMs = 100, kShownMs = kDotMs + kFadeMs;
constexpr float limit (float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }
constexpr float arc (float value, bool bipolar, int i)      // light i of a value (bipolar: out from the middle)
{
    const float v = limit (value) * (float) (kArc - 1), at = (float) i;
    if (bipolar)
    {
        const float mid = (float) (kArc - 1) * 0.5f, lo = v < mid ? v : mid, hi = v > mid ? v : mid;
        return limit (1.0f - (lo - at > at - hi ? lo - at : at - hi));
    }
    return i == 0 ? 1.0f : limit (v - at + 1.0f);
}
constexpr float turned (uint32_t ms)                        // how much of it is the value, so long after the tap
{
    if (ms <= kDotMs) return 0.0f;
    if (ms >= kShownMs) return 1.0f;
    const float t = (float) (ms - kDotMs) / (float) kFadeMs;
    return t * t * (3.0f - 2.0f * t);
}
constexpr uint32_t kBreathMs = 1600;                        // (a key, while a hand has added something to its parameter: never out, and never the ring)
inline float breath (uint32_t now) { return 0.65f + 0.35f * std::cos ((float) (now % kBreathMs) / (float) kBreathMs * 6.2831853f); }
constexpr float light (float value, bool bipolar, int param, uint32_t ms, int i)
{
    const float w = turned (ms);
    return (1.0f - w) * (i == param ? 1.0f : 0.0f) + w * arc (value, bipolar, i);
}
}
