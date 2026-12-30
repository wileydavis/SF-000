#pragma once
// (Mini-J) TERROIR's REGEN: the room heard again by the room. What the convolution gives, in mono, goes back into it after a
// short delay of its own: low cut, darkened, and watched. Nothing here makes a sound of its own: from silence it is silent.
//
// What keeps a loop from whistling, in the order it acts:
//   1. each response is measured when it is built (calibrate): what it does to every quarter octave, at its strongest. The
//      bands that would run away first are evened out, and the whole is set so that the same REGEN means the same thing in
//      any room.
//   2. the delay drifts by a few milliseconds, so nothing goes round twice at quite the same pitch.
//   3. a band that stands above its neighbours for longer than a note's front is turned down inside the loop, quickly, and let
//      up again slowly; so is everything above 1.1 kHz together, if it grows brighter than the body of the sound.
//   4. the loop's level is held under a ceiling, its peaks are rounded, and below a floor it dies away.
//
// Sample by sample, with its decisions every 64 samples of its own count: the same however the host cuts its blocks. No
// allocation and no locks after prepare.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace sf
{
class RoomLoop
{
public:
    static constexpr int kBands = 20;                   // a quarter of an octave each, from 130 Hz to 3.5 kHz
    static constexpr int kHop = 64;                     // decisions
    static constexpr int kChunk = 256;                  // the most that may be asked for at once: always shorter than the delay
    using Cal = std::array<float, kBands + 1>;          // each band's own trim, then the whole's gain. (All 0: not measured, and nothing goes round)

    static double centre (int k) { return 130.0 * std::pow (2.0, 0.25 * k); }

    // ---- what the two controls ask for
    // REGEN: nothing under three quarters; an answer from there; near to holding at 90 to 97 %; past that it holds by itself.
    static float loopFor (float regen)
    {
        static constexpr float x[] = { 0.75f, 0.80f, 0.90f, 0.97f, 1.0f }, y[] = { 0.0f, 0.34f, 0.72f, 0.96f, 1.30f };
        if (! (regen > x[0])) return 0.0f;
        for (int i = 0; i < 4; ++i) if (regen <= x[i + 1]) { const float t = (regen - x[i]) / (x[i + 1] - x[i]); return y[i] + (y[i + 1] - y[i]) * t; }
        return y[4];
    }
    // DAMPING: nothing under a half; from there the wet sound closes, and the loop inside it closes further
    static float darkFor (float damping) { const float t = std::clamp ((damping - 0.5f) * 2.0f, 0.0f, 1.0f); return t * (1.4f - 0.4f * t); }
    static float wetHz (float damping)   { return 18000.0f * std::pow (3000.0f / 18000.0f, darkFor (damping)); }
    static float loopHz (float damping)  { return 4200.0f * std::pow (1600.0f / 4200.0f, darkFor (damping)); }

    // ---- a response measured (never on the audio thread). l, r: as it will play.
    template <typename Fft> static Cal calibrate (const float* l, const float* r, int n, double rate, Fft&& forward)
    {
        constexpr int N = 65536;
        // (folded on itself: the transform of the fold is the whole response's own, at every bin it has)
        std::vector<float> w ((size_t) (2 * N), 0.0f);
        for (int i = 0; i < n; ++i) w[(size_t) (i & (N - 1))] += 0.5f * (l[i] + r[i]);
        forward (w.data(), N);
        Cal c {}; std::array<double, kBands> top {}, mean {};
        for (int k = 0; k < kBands; ++k)
        {
            const double f0 = centre (k) * std::pow (2.0, -0.125), f1 = centre (k) * std::pow (2.0, 0.125);
            const int a = std::max (1, (int) std::ceil (f0 * N / rate)), b = std::min (N / 2, (int) std::floor (f1 * N / rate));
            double sum = 0.0, hi = 0.0; int many = 0;
            for (int i = a; i <= b; ++i) { const double p = (double) w[(size_t) (2 * i)] * w[(size_t) (2 * i)] + (double) w[(size_t) (2 * i + 1)] * w[(size_t) (2 * i + 1)]; sum += p; hi = std::max (hi, p); ++many; }
            // (between its strongest and its middle: the drift keeps the loop from sitting on the one, and it is never as gentle as the other)
            mean[(size_t) k] = std::sqrt (sum / std::max (1, many)); top[(size_t) k] = std::pow (hi, 0.25) * std::sqrt (mean[(size_t) k]);
        }
        double low = 1.0e30;
        for (int k = 0; k < kBands; ++k) if (centre (k) < 1300.0) low = std::min (low, std::max (top[(size_t) k], 1.0e-9));
        double strongest = 0.0;
        for (int k = 0; k < kBands; ++k)
        {
            c[(size_t) k] = (float) std::clamp (2.0 * low / std::max (top[(size_t) k], 1.0e-9), 0.08, 1.0);       // (a band up to twice the weakest is left as it is)
            strongest = std::max (strongest, top[(size_t) k] * c[(size_t) k]);
        }
        c[kBands] = strongest > 1.0e-6 ? (float) (1.0 / strongest) : 0.0f;
        return c;
    }

    void prepare (double rate)
    {
        sr = rate;
        size_t len = 1; while ((double) len < 0.1 * rate) len <<= 1;
        line.assign (len, 0.0f); mask = (int) len - 1;
        base = 0.030 * rate;
        for (int k = 0; k < kBands; ++k)
        {
            // two band-passes of unit gain at the same centre: a narrow one that listens, and one wide enough to reach a note that
            // lies half way to the next (by a narrow one that is hardly touched), which cuts
            for (int wide = 0; wide < 2; ++wide)
            {
                const double w = 6.283185307179586 * std::min (centre (k), 0.4 * rate) / rate, al = std::sin (w) * std::sinh (0.5 * 0.6931471805599453 * (wide ? 0.62 : 0.34) * w / std::sin (w)), a0 = 1.0 + al;
                (wide ? cut : bp)[(size_t) k] = { (float) (al / a0), (float) (-2.0 * std::cos (w) / a0), (float) ((1.0 - al) / a0) };
            }
        }
        gStep = ease (0.012); darkUp = ease (0.9); darkDown = ease (0.05);
        fastE = hop (0.060); reset();
    }
    void reset()
    {
        std::fill (line.begin(), line.end(), 0.0f); at = 0; count = 0; phase1 = phase2 = 0.0;
        for (auto& s : bz) s = {}; for (auto& s : cz) s = {};
        power.fill (0.0f); acc.fill (0.0f); toned.fill (0); toneDb.fill (0.0f); ownDb.fill (0.0f); band.fill (1.0f); bandTo.fill (1.0f);
        accAll = all = 0.0f; brightDb = levelDb = 0.0f; brightFor = 0; lowGate = held = 1.0f; gain = 0.0f; gate = 0.0f; dark = 0.0f; darkMix = 0.0f;
        hp1 = hp2 = lp1 = lp2 = lp3 = 0.0f; level = 1.0f; for (auto& t : tone) t = {};
        lim = 1.0f; limited = 0.0f;
    }

    // Before a block: what is asked for. `quiet`: nothing is to go round (FREEZE holds, or the room is changing).
    void ask (float regen, float damping, const Cal& cal, bool quiet)
    {
        want = loopFor (regen); damp = damping; now = cal; shut = quiet;
        if (want <= 0.0f && damping <= 0.5f && gain < 1.0e-5f && dark < 1.0e-3f && darkMix <= 0.0f) { if (awake) { awake = false; reset(); } }
        else awake = true;
    }
    bool on() const { return awake; }                   // (off: the room is exactly what it was without any of this)

    // Into the convolution's input, up to kChunk samples.
    void feed (float* mono, int n)
    {
        const float to = shut ? 0.0f : 1.0f, target = want * now[kBands];
        for (int i = 0; i < n; ++i)
        {
            gate += (to > gate ? gStep * 0.05f : gStep) * (to - gate);
            gain += gStep * (target - gain);
            const double wob = 0.0030 * sr * std::sin (phase1) + 0.0011 * sr * std::sin (phase2);
            phase1 += 6.283185307179586 * 0.13 / sr; if (phase1 > 6.283185307179586) phase1 -= 6.283185307179586;
            phase2 += 6.283185307179586 * 0.37 / sr; if (phase2 > 6.283185307179586) phase2 -= 6.283185307179586;
            const double back = base + wob; const int whole = (int) back; const float f = 1.0f - (float) (back - whole);
            // (four points: a straight line between two would darken it a little more each time round, by where it stood)
            const int p = at + i - whole - 1;
            const float y0 = line[(size_t) ((p - 1) & mask)], y1 = line[(size_t) (p & mask)], y2 = line[(size_t) ((p + 1) & mask)], y3 = line[(size_t) ((p + 2) & mask)];
            const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            const float back1 = ((c3 * f + c2) * f + c1) * f + y1;
            mono[i] += back1 * gain * gate;
        }
    }

    // What the convolution gave for those samples: kept for the next time round, then darkened and held for the ear.
    void take (float* l, float* r, int n)
    {
        const float d0 = darkFor (damp);
        for (int i = 0; i < n; ++i)
        {
            if (count == 0) decide();
            count = (count + 1) & (kHop - 1);
            dark += (d0 > dark ? darkDown : darkUp) * (d0 - dark);
            // ---- the loop
            float x = 0.5f * (l[i] + r[i]);
            if (! std::isfinite (x)) { x = 0.0f; hurt = true; }
            hp1 += kHp * (x - hp1); x -= hp1; hp2 += kHp * (x - hp2); x -= hp2;
            lp1 += kLp * (x - lp1); lp2 += kLp * (lp1 - lp2); x = lp2;
            accAll += x * x;
            float out = x;
            for (int k = 0; k < kBands; ++k)
            {
                { auto& z = bz[(size_t) k]; const auto& b = bp[(size_t) k]; const float y = b.b * x + z.a; z.a = z.c - b.a1 * y; z.c = -b.b * x - b.a2 * y; acc[(size_t) k] += y * y; }
                band[(size_t) k] += 0.002f * (bandTo[(size_t) k] - band[(size_t) k]);
                // (one after another: two bands cut side by side never take away more than there is)
                { auto& z = cz[(size_t) k]; const auto& b = cut[(size_t) k]; const float y = b.b * out + z.a; z.a = z.c - b.a1 * y; z.c = -b.b * out - b.a2 * y; out -= (1.0f - band[(size_t) k]) * y; }
            }
            held += gStep * (level * lowGate - held); out *= held;       // (here, and not where it is given back: sample by sample, however the blocks fall)
            out = soft (out * 2.0f) * 0.5f;              // (peaks past a quarter of full scale are rounded; what that adds above is taken off again)
            lp3 += kLp * (out - lp3);
            line[(size_t) at] = shut ? 0.0f : lp3; at = (at + 1) & mask;
            // ---- the ear
            darkMix = std::clamp (darkMix + (d0 > 0.0f || dark > 0.004f ? 1.0f : -1.0f) * mixStep, 0.0f, 1.0f);
            for (int c = 0; c < 2; ++c)
            {
                float& s = (c == 0 ? l : r)[i]; auto& t = tone[(size_t) c];
                if (! std::isfinite (s)) { s = 0.0f; hurt = true; }
                t[0] += kWet * (s - t[0]); t[1] += kWet * (t[0] - t[1]);
                s += darkMix * (t[1] - s);
            }
            // (its own ceiling, both sides together: the master's limiter is not asked to hold a room)
            const float pk = std::max (std::fabs (l[i]), std::fabs (r[i])), top = pk > kCeil ? kCeil / pk : 1.0f;
            lim += (top < lim ? 0.02f : relStep) * (top - lim); limited = std::max (limited * 0.99999f, 1.0f - lim);
            for (float* s : { l, r }) { const float v = s[i] * lim; s[i] = std::fabs (v) <= kCeil ? v : std::copysign (kCeil + 0.1f * std::tanh ((std::fabs (v) - kCeil) * 10.0f), v); }
        }
    }

    // ---- what it is doing (for the display and the tests)
    float loopGain() const { return gain * gate; }
    float brightCut() const { return brightDb; }
    float levelCut() const { return levelDb; }
    float toneCut() const { float m = 0.0f; for (float d : toneDb) m = std::min (m, d); return m; }
    float limiter() const { return limited; }
    bool  wasHurt() { const bool h = hurt; hurt = false; return h; }

private:
    struct Bp { float b, a1, a2; };
    struct Z { float a = 0.0f, c = 0.0f; };
    static constexpr float kCeil = 0.80f;
    static float soft (float x) { return x > 0.5f || x < -0.5f ? std::copysign (0.5f + 0.5f * std::tanh ((std::fabs (x) - 0.5f) * 2.0f), x) : x; }
    float ease (double s) const { return (float) (1.0 - std::exp (-1.0 / (s * sr))); }
    float hop (double s) const { return (float) (1.0 - std::exp (-(double) kHop / (s * sr))); }
    float pole (float hz) const { return (float) (1.0 - std::exp (-6.283185307179586 * std::min ((double) hz, 0.45 * sr) / sr)); }
    static float db (float p) { return 10.0f * std::log10 (p + 1.0e-12f); }

    void decide()
    {
        kHp = pole (85.0f); kLp = pole (1.55f * loopOf()); kWet = pole (1.4f * wetOf());       // (two poles each: where the pair is 3 dB down)
        mixStep = (float) (1.0 / (0.05 * sr)); relStep = ease (0.25);
        const double secs = kHop / sr;
        for (int k = 0; k < kBands; ++k) { power[(size_t) k] += fastE * (acc[(size_t) k] / (float) kHop - power[(size_t) k]); acc[(size_t) k] = 0.0f; }
        all += fastE * (accAll / (float) kHop - all); accAll = 0.0f;
        const bool heard = db (all) > -62.0f;           // (under this there is nothing that could hurt)
        float hi = 0.0f, body = 0.0f;
        for (int k = 0; k < kBands; ++k) (centre (k) > 1100.0 ? hi : body) += power[(size_t) k];
        for (int k = 0; k < kBands; ++k)
        {
            // against the four bands around it that its own skirts do not fill
            float near = 0.0f; int many = 0;
            for (int o : { -4, -3, -2, 2, 3, 4 }) if (k + o >= 0 && k + o < kBands) { near += power[(size_t) (k + o)]; ++many; }
            const float over = db (power[(size_t) k]) - db (near / (float) many + 1.0e-7f);
            toned[(size_t) k] = heard && over > stands (k) - (toneDb[(size_t) k] < -0.5f ? 3.0f : 0.0f) ? std::min (toned[(size_t) k] + 1, 1 << 20) : 0;
            const bool act = toned[(size_t) k] * secs > 0.14;
            const float to = act ? std::max (-24.0f, toneDb[(size_t) k] - 0.5f * (over - stands (k) + 4.0f)) : 0.0f;
            toneDb[(size_t) k] += (act ? hop (0.12) : toned[(size_t) k] > 0 ? 0.0f : hop (4.0)) * (to - toneDb[(size_t) k]);
        }
        const float overBody = db (hi) - db (body + 1.0e-7f) + 9.0f;
        brightFor = heard && overBody > (brightDb < -0.5f ? -2.0f : 0.0f) ? brightFor + 1 : 0;
        { const bool act = brightFor * secs > 0.10; brightDb += (act ? hop (0.15) : hop (3.0)) * ((act ? std::max (-24.0f, brightDb - 0.7f * (overBody + 2.0f)) : 0.0f) - brightDb); }
        // (the whole: turned down by as much as it is over, so that it settles and does not swing: the way round is long)
        const float overAll = db (all) - kLoopDb, allTo = std::max (-30.0f, -1.2f * std::max (0.0f, overAll));
        levelDb += hop (allTo < levelDb ? 0.08 : 0.7) * (allTo - levelDb);
        // Each band is held on its own, under a place of its own that falls away with pitch. (Held only as one, the strongest
        // takes all the room there is, and what is left is a single note: each to its own, and what was played goes on as a chord.)
        // At the very top the room holds what it was given: a band that has something is helped back up towards its place, and
        // never one that is only the noise beside the notes, nor anything out of the quiet.
        float loudest = 0.0f; for (float p : power) loudest = std::max (loudest, p);
        const float holds = std::clamp ((want - 0.96f) * 4.0f, 0.0f, 1.0f), loudDb = db (loudest);
        for (int k = 0; k < kBands; ++k)
        {
            const float at = db (power[(size_t) k]), place = placeOf (k), above = at - place; auto& d = ownDb[(size_t) k];
            if (above > -6.0f) { const float to = std::max (-30.0f, -1.2f * (above + 6.0f)); d += hop (to < d ? 0.08 : 0.7) * (to - d); }
            else
            {
                const float mine = std::clamp ((at - loudDb + 22.0f) * 0.2f, 0.0f, 1.0f) * std::clamp ((at + 62.0f) * 0.2f, 0.0f, 1.0f);
                d += hop (0.7) * (kHelpDb * holds * mine * std::clamp ((-above - 6.0f) * 0.2f, 0.0f, 1.0f) - d);
            }
        }
        lowGate += hop (0.2) * ((db (all) > -78.0f ? 1.0f : 0.4f) - lowGate);
        for (int k = 0; k < kBands; ++k)
        {
            // (a whistle its own band cannot be rid of sits between two: those beside it are closed with it. Not the whole loop:
            // a lead that is played high is such a thing too, and the room goes on answering under it.)
            float beside = 0.0f;
            for (int o = -2; o <= 2; ++o) if (const int j = k + o; o != 0 && j >= 8 && j < kBands && k >= 7) beside = std::max (beside, -8.0f - toneDb[(size_t) j]);
            bandTo[(size_t) k] = now[(size_t) k] * std::pow (10.0f, 0.05f * (toneDb[(size_t) k] - 1.5f * beside + ownDb[(size_t) k] + (centre (k) > 1100.0 ? brightDb : 0.0f)));
        }
        level = std::pow (10.0f, 0.05f * levelDb);
        for (auto& b : bandTo) b = std::max (b, 0.02f);
        for (int k = 0; k < kBands; ++k) if (! std::isfinite (power[(size_t) k])) { hurt = true; power[(size_t) k] = 0.0f; bz[(size_t) k] = {}; cz[(size_t) k] = {}; }
    }
    // (how far a band may stand over those around it: low, it is a note of the drone; past 1 kHz it is a whistle)
    static float stands (int k) { return k <= 8 ? 13.0f : k >= 13 ? 7.0f : 13.0f - 1.2f * (float) (k - 8); }
    // where a band is held: level to 450 Hz, then 9 dB lower with every octave
    static float placeOf (int k) { return kPlaceDb - (k <= 7 ? 0.0f : 2.2f * (float) (k - 7)); }
    float loopOf() const { return 4200.0f * std::pow (1600.0f / 4200.0f, dark); }
    float wetOf() const  { return 18000.0f * std::pow (3000.0f / 18000.0f, dark); }

    double sr = 48000.0, base = 1440.0, phase1 = 0.0, phase2 = 0.0;
    std::vector<float> line; int mask = 0, at = 0, count = 0;
    std::array<Bp, kBands> bp {}, cut {}; std::array<Z, kBands> bz {}, cz {};
    std::array<float, kBands> power {}, acc {}, toneDb {}, ownDb {}, band {}, bandTo {};
    std::array<int, kBands> toned {};
    std::array<std::array<float, 2>, 2> tone {};
    Cal now {};
    float want = 0.0f, damp = 0.0f, gain = 0.0f, gate = 0.0f, dark = 0.0f, darkMix = 0.0f, level = 1.0f, lowGate = 1.0f, held = 1.0f;
    float accAll = 0.0f, all = 0.0f, brightDb = 0.0f, levelDb = 0.0f, lim = 1.0f, limited = 0.0f;
    float hp1 = 0.0f, hp2 = 0.0f, lp1 = 0.0f, lp2 = 0.0f, lp3 = 0.0f;
    float gStep = 0.001f, darkUp = 0.001f, darkDown = 0.001f, fastE = 0.1f, kHp = 0.01f, kLp = 0.3f, kWet = 0.9f, mixStep = 0.001f, relStep = 0.001f;
    int brightFor = 0; bool shut = false, awake = false, hurt = false;
public:
    static constexpr float kPlaceDb = -22.0f;
    static constexpr float kLoopDb = -14.0f, kHelpDb = 9.0f;       // the most the whole may stand at before the loop gives way; and how far a band may be helped at the top
};
} // namespace sf
