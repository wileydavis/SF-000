// GROOVE, AMOUNT, LIFE (the hundred and thirty-third build): how a lane's steps are played, swept through a table of
// grooves as a wavetable is. Wiley, Dec 4: "what if we analyzed all the known grooves and created almost something like a
// wavetable of grooves we could sweep through? This is for the built in sequencer."
//
// The table (GrooveTable.h) is real drummers, from the Groove MIDI Dataset, and the drum machines' 16th swing; ordered so
// that each frame is like the ones beside it, the subtle first and the wild last. A lane takes its role's row of a frame
// (its FEEL: the kick's, the snare's, the hats', or all of them together): for each 16th of the bar, how early or late,
// how hard, and how much each varied as it was played. Between two frames it is both, in proportion: a time between two
// times, a weight between two weights.
//   AMOUNT: how much of it (0 to 150 %, 100 % as it was played).
//   LIFE: how much it wanders from bar to bar, by as much as the drummer did there. Not a fresh throw of the dice for each
//   note: a slow drift shared by every lane (a player, not eleven), most of it, and a little of each note's own. Nought: the
//   same every bar.
// It is worked out from the song's place alone, so the same bar plays the same way every time it is played from the top.
#pragma once
#include <juce_core/juce_core.h>
#include <cmath>
#include <cstdint>
#include "GrooveTable.h"

namespace grv
{
constexpr int kRoles = 4;                   // KICK, SNARE, HATS, ALL
constexpr float kMost = 0.45f;              // the furthest a note is moved, in 16ths: never past the middle of its neighbour's
constexpr float kAmountMost = 1.5f, kLifeMost = 1.5f;
constexpr float kSdFloor = 0.035f, kSvFloor = 0.07f;   // LIFE on a frame that did not vary (a machine): as a drummer would

inline const char* roleName (int r) { static const char* const n[kRoles] = { "KICK", "SNARE", "HATS", "ALL" }; return n[juce::jlimit (0, kRoles - 1, r)]; }

// where the knob's value lands in the table
inline float place (float v)                { return juce::jlimit (0.0f, 1.0f, v) * (float) (kFrames - 1); }
inline int nearest (float v)                { return juce::jlimit (0, kFrames - 1, (int) std::lround (place (v))); }
inline const char* label (float v)          { return frames[nearest (v)].label; }

// One role's row, between the two frames the knob is between
struct Shape { float d[16] {}, v[16] {}, sd[16] {}, sv[16] {}; };
inline void shapeAt (float v, int role, Shape& s)
{
    const float p = place (v);
    const int a = juce::jlimit (0, kFrames - 1, (int) std::floor (p)), b = std::min (kFrames - 1, a + 1);
    const float t = p - (float) a;
    const int r = juce::jlimit (0, kRoles - 1, role);
    const auto& A = frames[a]; const auto& B = frames[b];
    for (int i = 0; i < 16; ++i)
    {
        s.d[i] = A.d[r][i] + (B.d[r][i] - A.d[r][i]) * t;
        s.v[i] = A.v[r][i] + (B.v[r][i] - A.v[r][i]) * t;
        s.sd[i] = A.sd[r][i] + (B.sd[r][i] - A.sd[r][i]) * t;
        s.sv[i] = A.sv[r][i] + (B.sv[r][i] - A.sv[r][i]) * t;
    }
}

// a number from -1 to 1 for a whole number and a stream, the same every time
inline float hashUnit (uint64_t x)
{
    x += 0x9E3779B97F4A7C15ull; x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull; x = (x ^ (x >> 27)) * 0x94D049BB133111EBull; x ^= x >> 31;
    return (float) ((double) (x >> 11) * (1.0 / 9007199254740992.0)) * 2.0f - 1.0f;
}
// The drift: as much in each of six octaves of time, from a beat to eight bars (the more slowly a thing wanders, the further,
// as a player's time does), each a smooth line through a value every so often. About one either side at most, its spread
// near a half: scaled to one (kDriftScale, measured by the test).
constexpr float kDriftScale = 1.0f / 0.489f;
inline float drift (double beats, int stream)
{
    float sum = 0.0f;
    for (int o = 0; o < 6; ++o)
    {
        const double per = (double) (1 << o);
        const double x = beats / per;
        const double c = std::floor (x);
        const float f = (float) (x - c), sm = f * f * (3.0f - 2.0f * f);
        const auto ci = (int64_t) c;
        const float a = hashUnit ((uint64_t) ci * 1315423911ull + (uint64_t) (o * 97 + stream * 7919));
        const float b = hashUnit ((uint64_t) (ci + 1) * 1315423911ull + (uint64_t) (o * 97 + stream * 7919));
        sum += a + (b - a) * sm;
    }
    return sum / std::sqrt (6.0f) * kDriftScale;
}
// each note's own little part (a third of the wander's spread, as a fifth of its power)
inline float own (int64_t step, int lane, int stream)
{
    return hashUnit ((uint64_t) step * 2654435761ull + (uint64_t) (lane * 40503 + stream * 977 + 13)) * 1.7320508f;     // (uniform: spread one)
}

// A lane's groove for one block, as the engine sets it from its knobs
struct Lane
{
    bool on = false;
    float amt = 0.0f, life = 0.0f;
    int lane = 0;
    Shape s;
    // step k of the song (a 16th): how far it moves (in beats) and what its velocity is multiplied by
    void at (int64_t k, double& dBeats, float& velMul) const
    {
        dBeats = 0.0; velMul = 1.0f;
        if (! on || k < 0) return;
        const int i = (int) (k % 16);
        const double beats = (double) k * 0.25;
        float d = amt * s.d[i], m = 1.0f + amt * (s.v[i] - 1.0f);
        if (life > 0.0f)
        {
            const float nt = 0.894f * drift (beats, 1) + 0.447f * own (k, lane, 1);
            const float nv = 0.894f * drift (beats, 2) + 0.447f * own (k, lane, 2);
            d += life * std::max (s.sd[i], kSdFloor) * nt;
            m *= 1.0f + life * std::max (s.sv[i], kSvFloor) * nv;
        }
        dBeats = (double) juce::jlimit (-kMost, kMost, d) * 0.25;
        velMul = juce::jlimit (0.05f, 2.5f, m);
    }
    double earliest() const { return on ? (double) kMost * 0.25 : 0.0; }     // how far ahead of a step its note may be struck (in beats)
};
} // namespace grv
