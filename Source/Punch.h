// SF-000 (the hundred and fifty-first build): the PBF4's held effects, punched in and cut as the button is let go.
// "I'd rather have the effects be press and hold the button. Could even make the punch in effects stop when a button is
// released. thats more performative and lets me use parts of risers etc."
//
//   RISER     the TRANSITION's lead-in (its built-in riser or its file) from its start, rising over the TRANSITION's BARS
//   IMPACT    the TRANSITION's hit (built-in or its file) from its start
//   TAPE STOP the whole mix slows to a stop over two beats, and stays stopped while held
//   STUTTER   the eighth note of the mix before it began, again and again
//
// Each comes in on the next sixteenth while the clock runs (at once while it is stopped), and is cut, with a short fade,
// the moment its button is let go. RISER and IMPACT are added where the TRANSITION's sounds are (with its LEVEL, DUB and
// SPACE); TAPE STOP and STUTTER work on the whole mix, returns and all, before the master's chain.
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>
#include "Transition.h"

namespace sf0
{
struct Punch
{
    enum Kind { kRiser = 0, kImpact, kTape, kStutter, kKinds };

    // ---- said by the message thread: held or not
    std::array<std::atomic<bool>, kKinds> want {};
    // ---- said by the audio thread: sounding (or waiting for its sixteenth)
    std::array<std::atomic<bool>, kKinds> on {};

    void prepare (double rate)
    {
        sr = rate;
        int len = 1;
        while (len < (int) (rate * 5.0)) len <<= 1;                 // (five seconds of the mix: two beats at 40 bpm and more)
        for (auto& ch : ring) ch.assign ((size_t) len, 0.0f);
        mask = len - 1;
        written = 0;
        for (auto& s : st) s = State();
        for (auto& o : on) o.store (false);
    }

    // RISER and IMPACT: added to l and r. False: nothing sounded.
    bool renderSounds (const Transition& t, float* l, float* r, int n, bool run, double ppq, double beats, int bars) noexcept
    {
        bool any = false;
        const double spb = beats > 1.0e-9 ? (double) n / beats : sr * 60.0 / 132.0;
        const float g = t.level.load();
        for (int k : { (int) kRiser, (int) kImpact })
        {
            auto& s = st[(size_t) k];
            int from = 0;
            if (! advance (k, n, run, ppq, spb, from)) continue;
            any = true;
            if (s.fresh)
            {
                s.fresh = false; s.pos = 0.0; s.ph = 0.0f; s.lp = 0.0f; s.svf[0][0] = s.svf[0][1] = s.svf[1][0] = s.svf[1][1] = 0.0f;
                s.kind = k == kRiser ? t.leadKind.load() : t.hitKind.load();
                s.smp = k == kRiser ? t.leadSmp.load() : t.hitSmp.load();
                s.span = std::max (1.0, (double) bars * 4.0) * spb;          // (the riser's whole rise, in samples)
            }
            for (int i = from; i < n; ++i)
            {
                const float e = envelope (s);
                if (e <= 0.0f && s.cut) { s.phase = State::idle; break; }
                float yl = 0.0f, yr = 0.0f;
                if (s.kind == Transition::kFile && s.smp != nullptr)
                {
                    const double step = s.smp->sr / sr;
                    if (s.pos + 2.0 < (double) s.smp->length()) { yl = s.smp->read (0, s.pos, step); yr = s.smp->read (1, s.pos, step); s.pos += step; }
                }
                else if (s.kind == Transition::kBuilt && k == kRiser)
                {
                    // the built-in riser: noise through a band rising from 180 Hz to 9 kHz, growing as the square of the way
                    const float x = (float) std::min (1.0, s.pos / s.span), amp = x * x * 0.7f;
                    const float fc = 180.0f * std::pow (50.0f, x);
                    const float gs = std::tan (juce::MathConstants<float>::pi * std::min (fc, (float) sr * 0.45f) / (float) sr);
                    const float a1 = 1.0f / (1.0f + gs * (gs + 0.7f)), a2 = gs * a1, a3 = gs * a2;
                    float out[2];
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        const float in = noise();
                        const float v3 = in - s.svf[ch][1], v1 = a1 * s.svf[ch][0] + a2 * v3, v2 = s.svf[ch][1] + a2 * s.svf[ch][0] + a3 * v3;
                        s.svf[ch][0] = 2.0f * v1 - s.svf[ch][0]; s.svf[ch][1] = 2.0f * v2 - s.svf[ch][1];
                        out[ch] = v1 * amp;
                    }
                    yl = out[0]; yr = out[1];
                    s.pos += 1.0;
                }
                else if (s.kind == Transition::kBuilt)
                {
                    // the built-in impact: a sine falling from 120 Hz to 42 under a burst of dark noise
                    const float tt = (float) (s.pos / sr);
                    s.ph += (42.0f + 80.0f * std::exp (-tt / 0.09f)) / (float) sr; if (s.ph >= 1.0f) s.ph -= 1.0f;
                    s.lp += 0.28f * (noise() - s.lp);
                    const float y = std::sin (juce::MathConstants<float>::twoPi * s.ph) * std::exp (-tt / 0.7f) * 0.5f * std::min (1.0f, tt / 0.002f)
                                    + s.lp * std::exp (-tt / 0.16f) * 0.4f;
                    yl = yr = y;
                    s.pos += 1.0;
                }
                l[i] += yl * e * g; r[i] += yr * e * g;
            }
        }
        return any;
    }

    // TAPE STOP and STUTTER: on the whole mix, in place, before the master's chain
    void processMix (float* L, float* R, int n, bool run, double ppq, double beats) noexcept
    {
        if (ring[0].empty()) return;
        // the mix as it came, kept: what both play from
        for (int i = 0; i < n; ++i) { const auto w = (size_t) ((written + i) & mask); ring[0][w] = L[i]; ring[1][w] = R[i]; }
        const double spb = beats > 1.0e-9 ? (double) n / beats : sr * 60.0 / 132.0;
        auto& tp = st[(size_t) kTape];
        auto& su = st[(size_t) kStutter];
        int fromT = n, fromS = n;
        const bool tape = advance (kTape, n, run, ppq, spb, fromT);
        const bool stut = advance (kStutter, n, run, ppq, spb, fromS);
        if (! tape && ! stut) { written += n; return; }
        if (stut && su.fresh)
        {
            su.fresh = false;
            su.span = std::max (64.0, 0.5 * spb);                             // (an eighth note)
            su.start = written + fromS - (juce::int64) su.span;               // (the eighth before it began)
            su.pos = 0.0;
        }
        if (tape && tp.fresh)
        {
            tp.fresh = false;
            tp.span = std::max (64.0, 2.0 * spb);                              // (two beats to a stop)
            tp.read = (double) (written + fromT);
            tp.pos = 0.0;
        }
        for (int i = 0; i < n; ++i)
        {
            const float dl = L[i], dr = R[i];
            float wl = dl, wr = dr;
            if (stut && i >= fromS && su.phase != State::idle)
            {
                const float e = envelope (su);
                const double len = su.span, at = std::fmod (su.pos, len);
                const auto a = (size_t) ((su.start + (juce::int64) at) & mask);
                // (the loop's two ends faded, three milliseconds, so it does not click)
                const double edge = std::min (len * 0.5, 0.003 * sr);
                const float w = (float) std::min (1.0, std::min (at, len - at) / edge);
                wl = dl + (ring[0][a] * w - dl) * e; wr = dr + (ring[1][a] * w - dr) * e;
                su.pos += 1.0;
                if (e <= 0.0f && su.cut) su.phase = State::idle;
            }
            if (tape && i >= fromT && tp.phase != State::idle)
            {
                const float e = envelope (tp);
                const double rate = std::max (0.0, 1.0 - tp.pos / tp.span);
                float tl = 0.0f, tr = 0.0f;
                if (rate > 0.0)
                {
                    const auto i0 = (juce::int64) std::floor (tp.read);
                    const float f = (float) (tp.read - (double) i0);
                    const auto a = (size_t) (i0 & mask), b = (size_t) ((i0 + 1) & mask);
                    const float fade = (float) std::min (1.0, rate / 0.15);    // (the last of it faded, so the stop does not click)
                    tl = (ring[0][a] + (ring[0][b] - ring[0][a]) * f) * fade;
                    tr = (ring[1][a] + (ring[1][b] - ring[1][a]) * f) * fade;
                    tp.read += rate;
                }
                wl = wl + (tl - wl) * e; wr = wr + (tr - wr) * e;
                tp.pos += 1.0;
                if (e <= 0.0f && tp.cut) tp.phase = State::idle;
            }
            L[i] = wl; R[i] = wr;
        }
        written += n;
        for (int k : { (int) kTape, (int) kStutter }) if (st[(size_t) k].phase == State::idle) on[(size_t) k].store (false);
    }

private:
    struct State
    {
        enum Phase { idle, waiting, playing } phase = idle;
        double startBeat = 0.0;
        bool fresh = false, cut = false;
        float env = 0.0f;
        double pos = 0.0, span = 1.0, read = 0.0;
        juce::int64 start = 0;
        int kind = Transition::kBuilt;
        const sf::SampleData* smp = nullptr;
        float ph = 0.0f, lp = 0.0f;
        float svf[2][2] {};
    };

    // What the button says, against where the kind is: held, it waits for the next sixteenth (with the clock running) and
    // plays from 'from' in this block; let go, it is cut (the fade). False: nothing of it in this block.
    bool advance (int k, int n, bool run, double ppq, double spb, int& from) noexcept
    {
        auto& s = st[(size_t) k];
        const bool held = want[(size_t) k].load();
        from = 0;
        if (held && s.phase == State::idle)
        {
            s.phase = State::waiting; s.cut = false; s.env = 0.0f;
            s.startBeat = run ? std::ceil (ppq / 0.25 - 1.0e-9) * 0.25 : ppq;
            on[(size_t) k].store (true);
        }
        if (! held && s.phase == State::waiting) { s.phase = State::idle; on[(size_t) k].store (false); return false; }
        if (! held && s.phase == State::playing) s.cut = true;
        if (held && s.phase == State::playing) s.cut = false;            // (held again while its fade ran: on again)
        if (s.phase == State::waiting)
        {
            const double into = run ? (s.startBeat - ppq) * spb : 0.0;
            if (into >= (double) n) return false;
            from = juce::jlimit (0, n - 1, (int) std::llround (std::max (0.0, into)));
            s.phase = State::playing; s.fresh = true;
        }
        if (s.phase == State::idle) { on[(size_t) k].store (false); return false; }
        return true;
    }

    // 3 ms in, 15 ms out (once let go)
    float envelope (State& s) noexcept
    {
        if (s.cut) s.env = std::max (0.0f, s.env - 1.0f / (0.015f * (float) sr));
        else s.env = std::min (1.0f, s.env + 1.0f / (0.003f * (float) sr));
        if (s.cut && s.env <= 0.0f) on[(size_t) (&s - st.data())].store (false);
        return s.env;
    }

    float noise() noexcept { rng = rng * 1664525u + 1013904223u; return (float) (juce::int32) rng * (1.0f / 2147483648.0f); }

    double sr = 48000.0;
    std::array<std::vector<float>, 2> ring;
    juce::int64 mask = 0, written = 0;
    std::array<State, kKinds> st;
    juce::uint32 rng = 0x51F15EEDu;
};
} // namespace sf0
