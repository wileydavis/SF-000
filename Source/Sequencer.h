#pragma once
// SF-000 sequencer. One pattern per lane, 1 to 128 steps of a sixteenth. Every step holds a
// velocity, a gate (in steps), a ratchet count and, on a pitched lane, a note. A gate of 1 is the
// whole step and stops there. Dragged past the step's edge it runs on: through unlit steps as a held
// note, and into the next lit step as legato (the notes overlap: a slide on ACID, a glide on the
// mono models); onto the same note it is a tie (one note, held, no new attack).
// The audio thread turns a pattern into MIDI on the sample.
#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include "Groove.h"

namespace sf0
{
constexpr int kMaxSteps = 128;
constexpr double kStepBeats = 0.25;      // a sixteenth
constexpr float kLegatoOver = 0.05f;     // how far past the next lit step a gate must reach to be legato into it

struct Step
{
    bool on = false;
    float vel = 0.75f;      // 0..1; high is the accent on ACID
    float gate = 1.0f;      // steps: 1 is the whole step
    int ratchet = 1;        // 1..4 hits in the step
    int note = 0;           // 0..11, C..B
    int octave = 3;         // C3 = MIDI 60, as the suite counts
    bool lock = false;      // its LOCK is on: what the step learnt plays (Pattern::locks)
};

// (SF-000, the hundred and fortieth build) two patterns the same, step for step and lock for lock
inline bool identicalPattern (const struct Pattern& a, const struct Pattern& b);
// A step put out forgets everything it held.
inline void clearStep (Step& s, int octave) { s = Step(); s.octave = octave; }

// A step's lock (the eighty-eighth build): what the step learnt, as differences from where the lane's knobs stand.
// One entry is one knob on one step: ctl is the control's place in its lane (cx::lane (l, ctl): the twelve knobs, the
// sends, LOW MID HIGH, the inserts' knobs), off what is added to it while the step plays. They play where the step's
// own switch (Step::lock) is on, for the step's gate, and a step need not be lit to hold one. A pattern holds
// kMaxLocks of them among all its steps.
constexpr int kMaxLocks = 96;
struct StepLock { uint8_t step = 255, ctl = 0; float off = 0.0f; };      // (step 255: a free place)

struct Pattern
{
    std::array<Step, kMaxSteps> steps {};
    int length = 16;
    std::array<StepLock, kMaxLocks> locks {};
};

inline bool identicalPattern (const Pattern& a, const Pattern& b)
{
    if (a.length != b.length) return false;
    for (size_t i = 0; i < a.steps.size(); ++i)
    {
        const Step& x = a.steps[i]; const Step& y = b.steps[i];
        if (x.on != y.on || x.vel != y.vel || x.gate != y.gate || x.ratchet != y.ratchet || x.note != y.note || x.octave != y.octave || x.lock != y.lock) return false;
    }
    for (size_t i = 0; i < a.locks.size(); ++i) if (a.locks[i].step != b.locks[i].step || a.locks[i].ctl != b.locks[i].ctl || a.locks[i].off != b.locks[i].off) return false;
    return true;
}
inline float lockOff (const Pattern& p, int step, int ctl)
{
    for (auto& k : p.locks) if (k.step == step && k.ctl == ctl) return k.off;
    return 0.0f;
}
inline int locksOf (const Pattern& p, int step) { int n = 0; for (auto& k : p.locks) if (k.step == step) ++n; return n; }
// A knob's difference on a step: set, or (next to nothing) taken away. False: the pattern holds as many as it can.
inline bool setLockOff (Pattern& p, int step, int ctl, float off)
{
    if (step < 0 || step >= kMaxSteps || ctl < 0 || ctl > 254) return false;
    StepLock* free = nullptr;
    for (auto& k : p.locks)
    {
        if (k.step == step && k.ctl == ctl) { if (std::abs (off) < 0.002f) k = StepLock(); else k.off = off; return true; }
        if (k.step == 255 && free == nullptr) free = &k;
    }
    if (std::abs (off) < 0.002f) return true;
    if (free == nullptr) return false;
    *free = { (uint8_t) step, (uint8_t) ctl, off };
    return true;
}
inline void clearLocks (Pattern& p, int step) { for (auto& k : p.locks) if (k.step == step) k = StepLock(); }
// A step put out by hand: its note, and what it learnt.
// (SF-000, the hundred and seventy-third build) a step put out by a hand is at rest: silent, and what it held (its note,
// octave, gate, ratchet and velocity) is kept for when it is lit again, or brought up by a macro knob or a stack knob. What
// it learnt (its lock) goes, as it did.
inline void putOut (Pattern& p, int step, int octave) { juce::ignoreUnused (octave); p.steps[(size_t) step].on = false; p.steps[(size_t) step].lock = false; clearLocks (p, step); }
// whether a dark step holds something a hand left there (what a step put out for good, or never lit, does not)
inline bool restHolds (const Step& s) { const Step fresh; return ! s.on && (s.vel != fresh.vel || s.gate != fresh.gate || s.ratchet != fresh.ratchet || s.note != fresh.note); }

// ---------------------------------------------------------------------------------------------
// Generators. Seeded: the same knobs always give the same pattern. Rhythm only: a step keeps the
// note it holds.
struct GenParams
{
    int type = -1;          // -1 none, 0 RANDOM, 1 EUCLID (the knobs are armed while >= 0)
    float hits = 0.31f, rotate = 0.5f, accents = 0.2f, seed = 0.0f;   // knob positions 0..1
};

inline float seqHash (int a, int b)
{
    uint32_t h = (uint32_t) (a + 1) * 374761393u + (uint32_t) (b + 1) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float) ((double) (h ^ (h >> 16)) / 4294967296.0);
}

// SEED has 128 places, one for every place a controller's knob has, and each is a pattern of its
// own. The sixteen it had before (at fifteenths of the knob) keep the patterns they had then, so a
// snapshot from before still says what it plays.
inline int seedAt (float v)
{
    const int at = juce::jlimit (0, 127, (int) std::lround (v * 127.0f)), old = juce::jlimit (0, 15, (int) std::lround (v * 15.0f));
    return (int) std::lround ((float) old / 15.0f * 127.0f) == at ? old : 16 + at;
}

inline void generate (Pattern& p, const GenParams& g)
{
    const int len = juce::jlimit (1, kMaxSteps, p.length);
    const int H = juce::jlimit (0, len, (int) std::lround (g.hits * (float) len));
    const int R = (int) std::lround ((g.rotate - 0.5f) * 16.0f);
    const int seed = seedAt (g.seed);
    const int A = juce::jlimit (0, H, (int) std::lround (g.accents * (float) H));
    bool hit[kMaxSteps] = {}, acc[kMaxSteps] = {};
    if (g.type == 1)
    {
        int h = 0;
        for (int i = 0; i < len; ++i)
            if (H > 0 && (i * H) % len < H) { hit[i] = true; acc[i] = A > 0 && (h * A) % H < A; ++h; }
    }
    else
    {
        // Every step has a seeded rank, leaning to the beat; HITS takes the top of the ranking, so
        // turning it adds and removes hits without moving the others.
        std::array<std::pair<float, int>, kMaxSteps> order;
        for (int i = 0; i < len; ++i)
            order[(size_t) i] = { seqHash (seed, i) * 0.7f + (i % 4 == 0 ? 0.3f : i % 2 == 0 ? 0.15f : 0.05f), i };
        std::stable_sort (order.begin(), order.begin() + len, [] (auto& a, auto& b) { return a.first > b.first; });
        std::array<std::pair<float, int>, kMaxSteps> hits;
        for (int k = 0; k < H; ++k) { const int i = order[(size_t) k].second; hit[i] = true; hits[(size_t) k] = { seqHash (seed + 97, i), i }; }
        std::stable_sort (hits.begin(), hits.begin() + H, [] (auto& a, auto& b) { return a.first > b.first; });
        for (int k = 0; k < A; ++k) acc[hits[(size_t) k].second] = true;
    }
    for (int i = 0; i < len; ++i) { auto& s = p.steps[(size_t) i]; s.on = false; s.vel = 0.75f; s.gate = 1.0f; s.ratchet = 1; }
    for (int i = 0; i < len; ++i)
        if (hit[i])
        {
            auto& s = p.steps[(size_t) ((((i + R) % len) + len) % len)];
            s.on = true; s.vel = acc[i] ? 1.0f : 0.75f;
        }
}

// Is the rhythm the same: which steps are lit, and each lit step's velocity, gate and hits? (Notes
// are not rhythm: a generator leaves them where they are.)
inline bool sameRhythm (const Pattern& a, const Pattern& b)
{
    if (a.length != b.length) return false;
    for (int i = 0; i < juce::jlimit (1, kMaxSteps, a.length); ++i)
    {
        const auto& x = a.steps[(size_t) i]; const auto& y = b.steps[(size_t) i];
        if (x.on != y.on || (x.on && (x.vel != y.vel || x.gate != y.gate || x.ratchet != y.ratchet))) return false;
    }
    return true;
}

// The whole pattern one step earlier (-1) or later (+1), notes and all.
inline void nudge (Pattern& p, int dir)
{
    const int len = juce::jlimit (1, kMaxSteps, p.length);
    std::array<Step, kMaxSteps> head = p.steps;
    for (int i = 0; i < len; ++i) p.steps[(size_t) ((((i + dir) % len) + len) % len)] = head[(size_t) i];
    for (auto& k : p.locks) if (k.step < len) k.step = (uint8_t) ((((k.step + dir) % len) + len) % len);       // (what a step learnt goes with it)
}

// Steps from i to the next lit step, going round (the pattern's length if i is the only one).
inline int stepsToNext (const Pattern& p, int i)
{
    const int len = juce::jlimit (1, kMaxSteps, p.length);
    for (int d = 1; d < len; ++d) if (p.steps[(size_t) ((i + d) % len)].on) return d;
    return len;
}

// ---- SEQ's ties and colours (the hundred and fifty-fifth build, in Grid.cpp; here since the hundred and sixty-second, the
// screen's banks being SEQ too)
namespace seqx
{
    constexpr int kMinor[7] = { 0, 2, 3, 5, 7, 8, 10 };                    // the key's notes: natural minor up from KEY
    constexpr int kHueOfInterval[12] = { 0, 7, 1, 2, 8, 3, 9, 4, 5, 10, 6, 11 };     // the seven ROYGBIV, the five between them
    constexpr int kWhite = 12;
    // the steps past its own that a lit step's gate covers: up to the next lit step, never over it
    inline int coveredBy (const Pattern& p, int i)
    {
        const auto& s = p.steps[(size_t) i];
        if (! s.on || s.ratchet > 1) return 0;
        return juce::jlimit (0, stepsToNext (p, i) - 1, (int) std::ceil (s.gate - 1.0e-3f) - 1);
    }
    // the lit step whose tie covers dark step i (-1: none)
    inline int tieOver (const Pattern& p, int i)
    {
        const int len = juce::jlimit (1, kMaxSteps, p.length);
        for (int d = 1; d < len; ++d)
            if (const int j = (i - d + len) % len; p.steps[(size_t) j].on) return coveredBy (p, j) >= d ? j : -1;
        return -1;
    }
    // the lit step that is tied into lit step i: the one before it, its gate reaching past i's edge (legato: the note runs on
    // into i's, a slide on ACID, a glide on the synth). -1: none.
    inline int tiedInto (const Pattern& p, int i)
    {
        const int len = juce::jlimit (1, kMaxSteps, p.length);
        if (i < 0 || i >= len || ! p.steps[(size_t) i].on) return -1;
        for (int d = 1; d < len; ++d)
            if (const int j = (i - d + len) % len; p.steps[(size_t) j].on)
                return p.steps[(size_t) j].ratchet == 1 && p.steps[(size_t) j].gate >= (float) d + kLegatoOver ? j : -1;
        return -1;
    }
    // a step's colour: a place in ROYGBIV (twelve hues), its interval up from the key; 2 (yellow) on a lane that plays no notes
    inline int hueOf (const Step& s, int keyRoot, bool follows, bool pitched)
    {
        if (! pitched) return 2;
        const int n = juce::jlimit (0, 11, s.note);
        return kHueOfInterval[(size_t) (follows || keyRoot < 0 ? n : (n - keyRoot + 12) % 12)];
    }
    // the key's notes (natural minor up from KEY; no KEY: all twelve): the next note up from n, wrapping
    inline int nextNoteUp (int n, int keyRoot, bool follows)
    {
        n = juce::jlimit (0, 11, n);
        if (keyRoot < 0) return (n + 1) % 12;
        const int root = follows ? 0 : keyRoot;
        const int i = (n - root + 12) % 12;
        for (int d : kMinor) if (d > i) return (root + d) % 12;
        return root;
    }
}

// ---------------------------------------------------------------------------------------------
// One lane's player (audio thread). Events are kept by song position and sent on their sample.
struct LanePlayer
{
    Pattern pat;
    // (SF-000, the hundred and seventieth build) what the macro knobs add to each step's velocity this block (the engine's,
    // each block: Engine::cfgApply). A lit step whose velocity comes to nothing is not played: kVelSilent.
    std::array<float, kMaxSteps> velPush {};
    bool velPushed = false;
    static constexpr float kVelSilent = 0.005f;
    // the step's velocity as it is played; false: it is silent
    // (the hundred and seventy-third build) a dark step is a step at no velocity: what the knobs add can bring it up, with
    // the note it holds. It is given back lit where it is played.
    bool velPlayed (int i, Step& st) const
    {
        float v = st.on ? st.vel : 0.0f;
        if (velPushed) v = juce::jlimit (0.0f, 1.0f, v + velPush[(size_t) i]);
        else if (! st.on) return false;
        if (v < kVelSilent) return false;
        st.vel = v; st.on = true;
        return true;
    }
    bool pitched = false;
    bool selfTie = true;        // the only lit step, longer than the sequence, is tied to itself and held (a drone); false: struck every time round
    int drumNote = 60;

    // (the hundred and thirty-third build) each event knows the step it is of: with GROOVE a step is looked at before its
    // time (its note may be struck early), and what a step to come has already put here is not the past's to end
    struct Ev { double ppq = 0; int note = 0, vel = 0; bool on = false, live = false, tieable = false; int64_t step = -1; };
    std::array<Ev, 96> q {};
    grv::Lane groove;                       // (the engine sets it each block from the lane's GROOVE, AMOUNT, LIFE and FEEL)
    double scanned = 0.0, lastEnd = -1.0e18;    // how far the steps have been looked at, and where the last block ended
    int64_t stepNow = -1;                   // the step being put in (push tags its events with it)
    int64_t quietFrom = 0, quietTo = 0;     // (STEP REC, the hundred and thirty-fourth build) the steps [from, to) are not played: a take is being made of them
    // (the hundred and thirty-sixth build) a FILL: from one place to another (beats), what the lane plays of its steps: ROLL
    // (every sixteenth struck, rising in ratchets and in weight), DOUBLE (every sixteenth struck, the lit ones as they are, the
    // others softer), STUTTER (the fill's first two sixteenths again and again), DROP (nothing, and what sounds ends). ramp: the
    // length a ROLL rises over (a held fill's, whose end is not known: two beats).
    struct Fill { int style = 0; double from = -1.0e18, to = -1.0e18, ramp = 2.0; } fill;
    // (the hundred and thirty-seventh build) where each step was put, as it was put (GROOVE as it was then): a step's LOCK comes
    // on there, not where GROOVE as it is now would put it. Turned between the two, the note was struck where it had been
    // put and its lock came where it would now be, and the note was heard without it. epoch: a new one where the steps are
    // looked at afresh (the song sent elsewhere, or stopped); what an older one put is not looked at.
    struct Put { int64_t step = -1; double ppq = 0.0; juce::uint32 epoch = 0; };
    std::array<Put, 16> put {};             // (a step is looked at no more than a block and a ninth of a beat before its lock is)
    juce::uint32 epoch = 1;
    bool putAt (int64_t k, double& tq) const
    {
        const auto& p = put[(size_t) (k & 15)];
        if (p.step != k || p.epoch != epoch) return false;
        tq = p.ppq; return true;
    }

    void push (double ppq, int note, int vel, bool on, bool tieable = false)
    {
        for (auto& e : q) if (! e.live) { e = { ppq, note, vel, on, true, tieable, stepNow }; return; }
    }
    // (the hundred and twenty-sixth build) a note and its release go in together or not at all: a full queue took the strike
    // and lost the release, and the key was held for good
    bool room (int k) const { int f = 0; for (auto& e : q) f += e.live ? 0 : 1; return f >= k; }
    void pair (double on, double off, int note, int vel, bool tieable = false)
    {
        if (! room (2)) return;
        push (on, note, vel, true); push (off, note, 0, false, tieable);
    }

    // Every sounding note off now; nothing left waiting.
    void stop (juce::MidiBuffer& out, int sample)
    {
        for (auto& e : q)
        {
            if (e.live && ! e.on) out.addEvent (juce::MidiMessage::noteOff (1, e.note), sample);
            e.live = false;
        }
        lastEnd = -1.0e18;      // (and the next block looks at its steps afresh)
        ++epoch;
    }

    // (SF-000, the hundred and fifteenth build) What the pattern holds over the moment ppq that is not sounding, struck now:
    // a step that began before it and whose note reaches past it (a drone, above all, whose time round may be bars away).
    // restrike: what sounds is let go first and struck again (the lane's PLAYS turned, or a setting heard from the next
    // note changed under a held one). Wiley, Nov 24: "on the chord lane, while playing I added a sustained not but no
    // sound played until i stopped and started transport", "also hapoens when I switch from notes to hits and back, sound
    // stops playing on that lane", "and switching the chord mode while playing results in no change as well."
    void chase (double ppq, bool restrike, juce::MidiBuffer& out)
    {
        if (restrike) stop (out, 0);
        const int len = juce::jlimit (1, kMaxSteps, pat.length);
        const double round = (double) len * kStepBeats;
        std::array<bool, 128> held {};
        for (int i = 0; i < len; ++i)
        {
            Step st = pat.steps[(size_t) i];
            if (! velPlayed (i, st)) continue;
            const double at = (double) i * kStepBeats;
            const double tq = std::floor ((ppq - at) / round + 1e-9) * round + at;      // (its last start at or before ppq)
            const int note = pitched ? juce::jlimit (0, 127, 12 * (st.octave + 2) + st.note) : drumNote;
            if (st.ratchet > 1) { if (tq < ppq + 1e-9 && ppq < tq + kStepBeats) held[(size_t) note] = true; continue; }
            const int dist = stepsToNext (pat, i);
            const bool reaches = (dist < len || selfTie) && st.gate >= (float) dist + kLegatoOver;
            const double end = reaches ? tq + (dist + 0.12) * kStepBeats : tq + juce::jlimit (0.05, (double) dist, (double) st.gate) * kStepBeats;
            if (end <= ppq + 1.0e-6 || tq < 0.0) continue;
            held[(size_t) note] = true;
            if (tq >= ppq - 1e-9) continue;                                            // (struck at its own time)
            bool sounding = false;
            for (auto& e : q) if (e.live && ! e.on && e.note == note && e.ppq > ppq) { sounding = true; break; }
            if (sounding) continue;
            stepNow = (int64_t) std::floor (tq / kStepBeats + 0.5);
            pair (ppq, end, note, juce::jlimit (1, 127, (int) std::lround (st.vel * 127.0f)), reaches);
        }
        // a note sounding that the pattern no longer holds here (its step taken out, or given another note) ends now; not one
        // of a step still to come, put here early (GROOVE looks ahead)
        const auto stepAt = (int64_t) std::floor (ppq / kStepBeats + 1e-9);
        auto toCome = [stepAt] (const Ev& e) { return e.step > stepAt; };
        for (auto& e : q) if (e.live && ! e.on && e.ppq > ppq && ! toCome (e) && ! held[(size_t) juce::jlimit (0, 127, e.note)]) { e.ppq = ppq; e.tieable = false; }
        // (the hundred and twenty-sixth build) and what it was still to strike is not struck: a ratchet taken out after its first
        // hit kept its other strikes waiting, while their releases had just been sent. Each struck a key that nothing let go,
        // and a MOTION on GATE struck that key again every time round, with the transport stopped.
        for (auto& e : q) if (e.live && e.on && e.ppq > ppq && ! toCome (e) && ! held[(size_t) juce::jlimit (0, 127, e.note)]) e.live = false;
    }

    // The events of [q0, q1), in a block of n samples at spb samples a beat that starts at block
    // (q0 itself, unless the block is rendered in two parts round a bar line).
    // (the hundred and thirty-third build) With GROOVE a step's note may be struck before the step: the steps are looked at
    // that far ahead (to q1 + groove.earliest(), but never past upTo: a pattern taken up on a bar line is not looked into
    // before it is there), and each is put where GROOVE plays it.
    void render (double q0, double q1, double spb, int n, juce::MidiBuffer& out, double block, double upTo = 1.0e18)
    {
        const int len = juce::jlimit (1, kMaxSteps, pat.length);
        // where to look from: where the last look ended, if the song has gone straight on from the last block; else here
        const bool goesOn = std::abs (q0 - lastEnd) < 1.0e-6;
        if (! goesOn) ++epoch;
        const double from = goesOn ? std::max (q0, scanned) : q0;
        const double to = std::max (from, std::min (q1 + groove.earliest(), std::max (q1, upTo)));
        lastEnd = q1;
        scanned = to;
        if (fill.style == 4 && fill.from >= q0 - 1.0e-9 && fill.from < q1 - 1.0e-9)
        {
            // DROP: what sounds ends where the fill begins, and nothing put in early for its steps is struck
            for (auto& e : q)
            {
                if (! e.live) continue;
                if (e.on && e.ppq >= fill.from - 1.0e-9 && e.ppq < fill.to) e.live = false;
                else if (! e.on && e.ppq > fill.from) { e.ppq = fill.from; e.tieable = false; }
            }
        }
        auto timeOf = [this] (int64_t k, double& t, float& vm) { double d; groove.at (k, d, vm); t = (double) k * kStepBeats + d; };
        const auto first = (int64_t) std::ceil (from / kStepBeats - 1e-9);
        for (int64_t k = first; (double) k * kStepBeats < to - 1e-12; ++k)
        {
            if (k < 0) continue;
            if (k >= quietFrom && k < quietTo) continue;
            stepNow = k;
            int i = (int) (k % len);
            Step st = pat.steps[(size_t) i];
            st.on = velPlayed (i, st);          // (silent: as a dark one, to a fill too; a dark one the knobs bring up: lit)
            double tq; float vm;
            timeOf (k, tq, vm);
            put[(size_t) (k & 15)] = { k, tq, epoch };
            if (fill.style > 0)
            {
                const double gq = (double) k * kStepBeats;
                if (gq >= fill.from - 1.0e-9 && gq < fill.to - 1.0e-9)
                {
                    const double r = juce::jlimit (0.0, 1.0, (gq - fill.from) / std::max (kStepBeats, fill.ramp - kStepBeats));      // (0 on its first sixteenth, 1 on its last)
                    if (fill.style == 4) continue;                      // DROP
                    if (fill.style == 3)                                // STUTTER: its first two sixteenths again and again
                    {
                        const auto f0 = (int64_t) std::ceil (fill.from / kStepBeats - 1.0e-9);
                        i = (int) (((f0 + (k - f0) % 2) % len + len) % len);
                        st = pat.steps[(size_t) i];
                        if (! velPlayed (i, st)) continue;
                        st.gate = std::min (st.gate, 0.9f);
                        if (r >= 0.75) st.ratchet = std::max (st.ratchet, 2);
                    }
                    else                                                // ROLL, DOUBLE: every sixteenth
                    {
                        if (! st.on)
                        {
                            // (an empty one takes the lit one before it: its note, softer)
                            int src = -1;
                            for (int b = 1; b <= len && src < 0; ++b)
                            {
                                const int at = ((i - b) % len + len) % len;
                                Step was = pat.steps[(size_t) at];
                                if (velPlayed (at, was)) src = at;
                            }
                            if (src < 0) continue;
                            st = pat.steps[(size_t) src];
                            velPlayed (src, st);
                            st.vel *= fill.style == 1 ? 0.85f : 0.6f;
                        }
                        st.gate = std::min (st.gate, 0.6f);
                        if (fill.style == 1)
                        {
                            st.ratchet = r < 0.25 ? 1 : r < 0.5 ? 2 : r < 0.8 ? 3 : 4;
                            st.vel *= (float) (0.45 + 0.55 * r);
                        }
                        else if (r >= 0.75) st.ratchet = std::max (st.ratchet, 2);
                    }
                }
                else if (! st.on) continue;
            }
            else if (! st.on) continue;
            const int note = pitched ? juce::jlimit (0, 127, 12 * (st.octave + 2) + st.note) : drumNote;
            const int vel = juce::jlimit (1, 127, (int) std::lround (st.vel * vm * 127.0f));
            const int r = juce::jlimit (1, 4, st.ratchet);
            if (r > 1)
            {
                const double sub = kStepBeats / r, g = juce::jlimit (0.05, 1.0, (double) st.gate) * sub;
                for (int j = 0; j < r; ++j) pair (tq + j * sub, tq + j * sub + g, note, vel);
                continue;
            }
            const int dist = stepsToNext (pat, i);
            // past the next lit step's edge: legato into it. Up to the edge: the note ends there and the next one strikes.
            // (The ninety-fourth build: the only lit step, longer than the sequence, reaches its own next time round and
            // is tied to it: struck once and held for good. That is a drone, and the rig's pad is written so. But a sample
            // that plays once was then never heard again, and one whose gate was a sequence long stopped for good when the
            // sequence was made shorter. Wiley, Nov 20: "why does shortening the sequence lemngth on pad make a sample stop
            // playimg". So only where a held note goes on sounding (selfTie: the engine asks the lane's instrument, and no
            // drum is): otherwise it ends as the sequence comes round and is struck again.)
            // (With GROOVE a legato note reaches the next lit step where GROOVE puts that one.)
            const bool reaches = (dist < len || selfTie) && st.gate >= (float) dist + kLegatoOver;
            double next = 0.0; float nvm;
            if (reaches) timeOf (k + dist, next, nvm);
            const double end = reaches ? std::max (tq + 0.05 * kStepBeats, next + 0.12 * kStepBeats)
                                       : tq + juce::jlimit (0.05, (double) dist, (double) st.gate) * kStepBeats;
            // A tie: the note before reached this step and is the same note: it carries on.
            // (the hundred and fifteenth build: not a lone step's own note come round, where it no longer holds as a drone: it
            // was tied when the lane's sound sustained, and is struck again now that it dies away)
            bool tied = false;
            if (dist < len || selfTie)
                for (auto& e : q)
                    if (e.live && ! e.on && e.tieable && e.note == note && e.ppq > tq) { e.ppq = end; e.tieable = reaches; e.step = k; tied = true; break; }
            if (tied) continue;
            for (auto& e : q) if (e.live && ! e.on && e.note == note && e.ppq > tq) { e.ppq = tq; e.tieable = false; }      // (the same note still held: it ends as this one strikes, not after)
            pair (tq, end, note, vel, reaches);
        }
        // Send what is due, offs before ons on the same sample.
        for (int pass = 0; pass < 2; ++pass)
            for (;;)
            {
                Ev* best = nullptr;
                for (auto& e : q) if (e.live && e.on == (pass == 1) && e.ppq < q1 && (best == nullptr || e.ppq < best->ppq)) best = &e;
                if (best == nullptr) break;
                const int s = juce::jlimit (0, std::max (0, n - 1), (int) std::floor ((best->ppq - block) * spb + 1e-6));
                if (best->on) out.addEvent (juce::MidiMessage::noteOn (1, best->note, (juce::uint8) best->vel), s);
                else          out.addEvent (juce::MidiMessage::noteOff (1, best->note), s);
                // a sent off stays known until its time has passed, so a tie can still find it
                best->live = false;
            }
    }
};
} // namespace sf0
