#pragma once
// Mini-J's front panel, as behaviour and nothing else: four encoders, four faders and four keys in, and what its lights
// show out. It draws nothing and knows no screen and no wire, so the 3D Mini-J on the stage and the board in the box
// (through its serial link, on the Pi) are the same panel, played the same way.
//
//   A fader        its macro, always.
//   An encoder     what its column's mode says. Pressed, the next mode: STACK (the column's snapshot stack is morphed),
//                  LEVEL (the lane's level in the mix), PARAMETER (one of the lane's eleven: HandTable.h).
//                  Held, its lane is muted on the next beat, and stays so with the hand gone. Then a press, in any mode, is
//                  what brings it back, on the next beat: as many as are pressed inside one beat come back together.
//                  Turned while it is muted, it is turned as ever. (Stopped, both are at once.)
//                  Pressed and turned a click, in STACK, on a stack that travels by itself: it is latched where it stands,
//                  and the hand's until the same is done again; then it comes back to its journey. Once a press, never more,
//                  and what turned it is not also a turn.
//                  In PARAMETER, what a turn adds stays on that parameter, on top of whatever the stacks, their travels and the
//                  faders do under it (Session::handTurn). Pressed twice, quickly, it goes back to nothing and the encoder stays in
//                  PARAMETER; the first press is the next mode at once, as ever. While something is added, the key breathes.
//   A key          tapped: the fader's next macro; in PARAMETER, the encoder's next parameter of the eleven: for half a second its
//                  ring is one light, at that one's place, and then what it stands at. Turned, it is that at once.
//                  Held: in STACK, its live effect (riser, impact, tape stop, stutter) for as long as it is held; in LEVEL
//                  and PARAMETER, the lane drops out for as long as it is held.
//   Two keys       the outer two together: run or stop. The inner two together: the next module.
//   The left two   held together: the TEMPO. The four rings are its figures (hundreds, tens, ones, tenths: as many lights as
//                  the figure), encoder 2 turns it by tens, 3 by ones, 4 by tenths, and key 4 is tapped along to the music.
//
// Nothing here is saved: a mode is where the hand is, not part of the music. Called from one thread (the message thread).
#include "Session.h"
#include "HandTable.h"
#include <array>
#include <functional>

namespace sf0
{
int miniCheck();        // the checks of all this (MiniCheck.cpp): --mini --minicheck
int roomsCheck (const juce::StringArray&);    // a module's own room, and a convolution's REGEN (RoomCheck.inc): --roomcheck, --roombind, --roomplay
int dryShapeCheck();     // DRY, and the shapes of a macro's assignments (DryCheck.inc): --drycheck
int offsetsCheck (const juce::File&);     // what a hand adds to a parameter, kept whatever moves (OffsetCheck.inc): --offsetcheck [a module to play it on], and in --stackcheck
int elevensCheck();     // PARAMETER's eleven (ElevenCheck.inc): --elevencheck, and in --stackcheck
int stackCheck();       // the stacks' fine travel and their travels by themselves (StackCheck.cpp): --stackcheck
int stackBench (double minutes, const juce::String& how); int stackMake (const juce::File&); int moduleCost (const juce::File&, double minutes);
class MiniPanel
{
public:
    static constexpr int kCols = mini::kLanesUp, kRing = hand::kArc, kParams = hand::kParams;
    static constexpr juce::uint32 kTwiceMs = 280, kTwiceFarMs = 450;           // (a press let go, and the next begun: on the box; by a mouse, whose press is two clicks, or over a network)
    static constexpr juce::uint32 kKeyHoldMs = 200, kPressHoldMs = 450;        // (the key's: Grid::kFxHoldMs, as on a PBF4)
    enum Mode { stack = 0, level, parameter, kModes };

    explicit MiniPanel (Session& s) : ses (s), eng (s.engine) {}
    ~MiniPanel() { letGo(); }

    std::function<void()> onRun, onNextModule, onChange;      // (the program's own ways of doing these)
    std::function<void (const juce::String&)> onSay;
    static constexpr double kSlow = 60.0, kFast = 200.0;

    // ---- how far a click of an encoder goes on a stack: by how fast the clicks come. Slow, the whole of its travel is 1024
    // of them; at an ordinary pace 256; as fast as a hand spins it, 48 (two turns), as it always was. Between the three it
    // is a smooth line, so there is no pace at which it changes gear.
    static constexpr double kFine = 1024.0, kUsual = 256.0, kQuick = 48.0;
    static double clicksFor (double perSecond)
    {
        constexpr double slow = 4.0, mid = 12.0, fast = 40.0;                  // clicks a second
        auto way = [] (double v, double a, double b) { const double u = juce::jlimit (0.0, 1.0, std::log (v / a) / std::log (b / a)); return u * u * (3.0 - 2.0 * u); };
        if (perSecond <= mid) return kFine * std::pow (kUsual / kFine, way (std::max (0.01, perSecond), slow, mid));
        return kUsual * std::pow (kQuick / kUsual, way (perSecond, mid, fast));
    }
    void turnClicks (int c, int clicks, juce::uint32 now)
    {
        if (! col (c) || clicks == 0) return;
        if (pressTurn (c, now)) return;
        if (tempoUp() || mode (c) != stack) { turn (c, (float) clicks * kClick, now); return; }
        auto& p = pace[(size_t) c];
        const int way = clicks > 0 ? 1 : -1;
        const juce::uint32 gap = now - p.at;
        const double rate = 1000.0 * std::abs (clicks) / std::max (1.0, (double) gap);
        // (a pause, or the other way: a new movement, and a careful one until it shows otherwise)
        p.rate = p.way != way || gap > 300 ? std::min (rate, 4.0) : p.rate + 0.5 * (rate - p.rate);
        p.way = way; p.at = now;
        turn (c, (float) (clicks / clicksFor (p.rate)), now);
    }
    // A turn, or a mouse's drag, while the encoder is down: whether it was that press's to take (then it is not a turn). The
    // same for a hand on the box, a mouse and a remote.
    bool pressTurn (int c, juce::uint32 now)
    {
        if (! col (c)) return false;
        elsewhere (c);
        auto& k = cols[(size_t) c];
        if (! k.down || tempoUp()) return false;
        if (k.took) return true;
        if (k.spent || k.turned || k.mode != stack || ! ses.travelTakes (stackOf (c))) return false;
        if (now - k.downAt >= kPressHoldMs) { k.spent = true; mute (c, true); return false; }      // (it was a hold already: only nobody had looked)
        k.took = k.turned = true;
        pace[(size_t) c] = Pace();
        const int own = ses.travelLatch (stackOf (c));
        k.flashAt = now; k.flash = true;
        say (ses.knobs[(size_t) stackOf (c)].name + juce::String (juce::CharPointer_UTF8 (own == TravelRun::manual ? " \xc2\xb7 MANUAL" : own == TravelRun::returning ? " \xc2\xb7 RETURNING" : " \xc2\xb7 TRAVELLING")));
        changed();
        return true;
    }

    // ---- what the hand does (now: milliseconds)
    void turn (int c, float by)                                { turn (c, by, juce::Time::getMillisecondCounter()); }
    void turn (int c, float by, juce::uint32 now)              // by: how much of the whole travel
    {
        if (! col (c) || pressTurn (c, now)) return;
        cols[(size_t) c].twice = -1; unmark (c);
        cols[(size_t) c].turned = true;                        // (turned while it was down: letting go is not a press)
        if (tempoUp())
        {
            // (the board gives whole clicks of kClick; a mouse gives parts of them, kept until they are one)
            auto& p = part[(size_t) c]; p += by / kClick;
            const int n = (int) (p + (p < 0.0f ? -0.01f : 0.01f)); p -= (float) n;
            static constexpr double step[kCols] = { 0.0, 10.0, 1.0, 0.1 };
            if (n != 0 && step[c] > 0.0) setTempo (eng.tempo() + n * step[c]);
            return;
        }
        const int l = mini::laneAt (c);
        switch (cols[(size_t) c].mode)
        {
            case stack:
                if (! ses.knobLive (stackOf (c))) { say ("NOTHING ON STACK " + juce::String (c + 1)); return; }
                put (cx::kSnap + stackOf (c), by);
                break;
            case level:
                ses.setupByHand ({ Engine::kMixPage, 0, 0 }, Engine::mixId (l), juce::jlimit (0.0f, 1.0f, eng.mixFader (l) + by));
                break;
            default: if (const int ctl = control (c); ctl >= 0) ses.handTurn (ctl, by); break;
        }
        changed();
    }
    void knob (int c, bool down, juce::uint32 now, juce::uint32 within = kTwiceMs)
    {
        if (! col (c)) return;
        auto& k = cols[(size_t) c];
        if (down)
        {
            if (k.down) return;                                 // (a switch that bounced, or another hand on the same one)
            k.down = true; k.turned = k.took = false; k.spent = tempoUp(); k.downAt = now; k.module = ses.moduleIndex();
            k.again = k.twice >= 0 && ! k.spent && k.twiceModule == k.module && now - k.twiceAt <= within;
            if (! k.again) k.twice = -1;
            if (k.spent) return;
            // (at the press, not at the letting go: a hand that is on time is on time)
            if (muted (c) || k.wants >= 0) { k.spent = true; mute (c, false); }
            return;
        }
        elsewhere (c);
        if (k.took) pace[(size_t) c] = Pace();                  // (what comes after it starts carefully)
        if (k.down && ! k.turned && ! k.spent && now - k.downAt >= kPressHoldMs) { k.spent = true; mute (c, true); }
        if (k.down && ! k.turned && ! k.spent)
        {
            if (k.again && k.twice >= 0)
            {
                // (the second of two: the parameter the first was on, and what was added to it goes back)
                k.mode = parameter; unmark (c); say (juce::String (hand::label (k.param)) + " BACK"); ses.handTrimBack (k.twice); k.twice = -1;
            }
            else
            {
                const int ctl = k.mode == parameter ? control (c) : -1;
                k.twice = ctl >= 0 && ses.handTrim (ctl) != 0.0 && ! ses.handTrimEases (ctl) ? ctl : -1; k.twiceAt = now; k.twiceModule = ses.moduleIndex();
                k.mode = (Mode) (((int) k.mode + 1) % (int) kModes); unmark (c);
            }
            changed();
        }
        else k.twice = -1;
        k.down = k.took = k.again = false;
    }
    void leave (int c)                                          // up again, and it was not a press (a mouse that moved)
    {
        if (col (c)) { auto& k = cols[(size_t) c]; k.down = k.took = k.again = false; k.twice = -1; }
    }
    void fader (int c, float v)
    {
        if (! col (c)) return;
        if (ses.knobLive (c)) ses.userSet (cx::kSnap + c, juce::jlimit (0.0f, 1.0f, v));
        changed();
    }
    void key (int c, bool down, juce::uint32 now)
    {
        if (! col (c)) return;
        auto& k = keys[(size_t) c];
        if (down)
        {
            if (k.down) return;
            cols[(size_t) c].twice = -1;
            k = Key(); k.down = true; k.at = now;
            if (tempoUp()) { k.spent = true; if (c == kCols - 1) tapTempo (now); changed(); return; }
            if (c < 2 && keys[(size_t) (1 - c)].down && ! keys[(size_t) (1 - c)].fired && ! keys[(size_t) (1 - c)].spent)
            {
                k.spent = keys[(size_t) (1 - c)].spent = true; tempoIn = true; taps = 0; part.fill (0.0f);
                say ("TEMPO " + juce::String (eng.tempo(), 1)); changed();
                return;
            }
            // two together, the first of them not yet at its effect: the pair's, and neither key's own
            const int other = kCols - 1 - c;
            if (auto& o = keys[(size_t) other]; o.down && ! o.fired && ! o.spent)
            {
                k.spent = o.spent = true;
                if (c == 0 || other == 0) { if (onRun) onRun(); }
                else if (onNextModule) onNextModule();
            }
            changed();
            return;
        }
        if (! k.down) return;
        const bool tapped = ! k.fired && ! k.spent;
        if (k.fired) endHold (c);
        k = Key();
        if (c < 2) tempoIn = false;
        if (tapped)
        {
            auto& cl = cols[(size_t) c];
            if (cl.mode == parameter) { cl.param = (cl.param + 1) % kParams; cl.dot = true; cl.dotAt = now; cl.dotModule = ses.moduleIndex(); ++cl.dotSeq; }
            else if (ses.macroNext (c) < 0) say ("NO OTHER MACRO ON FADER " + juce::String (c + 1));
        }
        changed();
    }
    void tick (juce::uint32 now)
    {
        for (int c = 0; c < kCols; ++c)
        {
            auto& cl = cols[(size_t) c];
            elsewhere (c);
            if (cl.dot && marked (c, now) >= hand::kShownMs) unmark (c);
            if (cl.down && ! cl.turned && ! cl.spent && now - cl.downAt >= kPressHoldMs) { cl.spent = true; mute (c, true); }
            if (cl.wants >= 0)
            {
                // (made: it is what was wanted. Stopped before its beat came: made now)
                if ((eng.target (muteOf (c)) > 0.5f) == (cl.wants == 1)) { cl.wants = -1; changed(); }
                else if (! eng.isRunning()) { eng.unsetAt (muteOf (c)); ses.userSet (muteOf (c), (float) cl.wants); cl.wants = -1; changed(); }
            }
            auto& k = keys[(size_t) c];
            if (k.down && ! k.fired && ! k.spent && now - k.at >= kKeyHoldMs) { k.fired = true; beginHold (c); changed(); }
        }
    }
    void letGo()                                               // every key and encoder up (the window lost, the link broken)
    {
        for (int c = 0; c < kCols; ++c)
        {
            if (keys[(size_t) c].fired) endHold (c);
            keys[(size_t) c] = Key();
            leave (c);
        }
        tempoIn = false;
    }

    // ---- the tempo
    static constexpr float kClick = 1.0f / 32.0f;
    bool tempoUp() const             { return tempoIn; }
    void setTempo (double bpm)
    {
        bpm = std::round (juce::jlimit (kSlow, kFast, bpm) * 10.0) / 10.0;
        ses.userSet (cx::kTempo, tempoToValue (bpm)); changed();
    }
    int figure (int c) const         // that ring's figure of it
    {
        const int t = juce::roundToInt (eng.tempo() * 10.0); static constexpr int by[kCols] = { 1000, 100, 10, 1 };
        return t / by[c] % 10;
    }

    // ---- what it shows (while the tempo is up, every ring is as in STACK, plain white)
    Mode mode (int c) const          { return tempoIn ? stack : cols[(size_t) c].mode; }
    int  param (int c) const         { return cols[(size_t) c].param; }
    bool keyDown (int c) const       { return keys[(size_t) c].down; }
    bool holding (int c) const       { return keys[(size_t) c].fired; }
    bool muted (int c) const         { return ! keys[(size_t) c].muted && eng.target (muteOf (c)) > 0.5f; }      // (not a key's drop-out, which is only while it is held)
    bool waits (int c) const         { return cols[(size_t) c].wants >= 0; }       // for its beat, to go or to come back
    static int muteOf (int c)        { return cx::lane (mini::laneAt (c), cx::kMute); }
    static int stackOf (int c)       { return Session::kMacroKnobs + c; }
    // What its encoder has in PARAMETER (Session's: a control of the engine's, or one of a sampler's CONFIG; -1, nothing), and what
    // that is called in the editor. On the panel it has its short name, whatever instrument is in.
    int control (int c) const        { return ses.handDest (mini::laneAt (c), cols[(size_t) c].param); }
    juce::String detail (int c) const { return ! tempoIn && cols[(size_t) c].mode == parameter ? ses.handLabel (control (c)) : juce::String(); }
    // How long ago its key chose the parameter it is on, up to kShownMs, where the ring is only its value (and with no tap, that)
    juce::uint32 marked (int c, juce::uint32 now) const
    {
        const auto& k = cols[(size_t) c];
        return k.dot && ! tempoIn && k.mode == parameter && k.dotModule == ses.moduleIndex() ? std::min (now - k.dotAt, (juce::uint32) hand::kShownMs) : hand::kShownMs;
    }
    int markSeq (int c) const        { return cols[(size_t) c].dotSeq; }           // (another with every tap, and with every tap called off)
    double added (int c) const       { const int ctl = ! tempoIn && cols[(size_t) c].mode == parameter ? control (c) : -1; return ctl >= 0 ? ses.handTrim (ctl) : 0.0; }     // what a hand has on the parameter it is on
    // Something added: the key, which has the parameter's own light, breathes. Not the ring (its place is the value's), nor its foot.
    float keyGlow (int c, juce::uint32 now) const
    {
        return added (c) == 0.0 ? 1.0f : hand::breath (now);
    }
    juce::String shows (int c) const                 // what it is on, and how much is added, where there is room for words
    {
        const double a = added (c); if (a == 0.0) return says (c);
        const int n = std::max (1, juce::roundToInt (std::abs (a) * 100.0));
        return says (c) + (a > 0.0 ? " +" : " -") + juce::String (n);
    }
    bool live (int c) const          { return tempoIn || cols[(size_t) c].mode != stack || ses.knobLive (stackOf (c)); }
    float value (int c) const
    {
        if (tempoIn) return (float) figure (c) * 0.1f;
        switch (cols[(size_t) c].mode)
        {
            case stack:  return ses.knobLive (stackOf (c)) ? eng.shown (cx::kSnap + stackOf (c)) : 0.0f;
            case level:  return eng.mixFader (mini::laneAt (c));
            default:     return ses.handShown (control (c));
        }
    }
    bool bipolar (int c) const       { return ! tempoIn && cols[(size_t) c].mode == parameter && ses.handBipolar (control (c)); }
    // How bright each of the eleven round its ring is, 0 to 1, from the lower left round to the lower right (thirty degrees apart,
    // as the board has them). The twelfth light, at the foot between the two ends, is the beat's.
    float ringAt (int c, int i, juce::uint32 now) const
    {
        if (! live (c)) return 0.0f;
        if (tempoIn) return i < figure (c) ? 1.0f : 0.0f;
        return hand::light (value (c), bipolar (c), cols[(size_t) c].param, marked (c, now), i);
    }
    float ringAt (int c, int i) const                { return ringAt (c, i, juce::Time::getMillisecondCounter()); }
    // The light at the foot of every ring: the beat, the bar's first the brightest; out while it is stopped.
    float beat() const
    {
        if (! eng.isRunning()) return 0.0f;
        const double p = eng.songPos(), in = p - std::floor (p);
        return (float) std::exp (-in * 5.0) * (((int) std::floor (p) & 3) == 0 ? 1.0f : 0.45f);
    }
    // Muted, a ring is faint and its foot is red and steady; waiting for its beat, the foot blinks red.
    float ringLevel (int c) const                    { return muted (c) && ! tempoIn ? 0.22f : 1.0f; }
    // Whose its stack is, said by how bright the ring is and never by where it stands: breathing slowly while it travels by
    // itself, steady in the hand, quicker while it comes back. A change of that: dark, light and dark, wherever it stands.
    float breath (int c, juce::uint32 now) const
    {
        const auto& k = cols[(size_t) c];
        if (tempoIn || k.mode != stack || ! ses.knobLive (stackOf (c))) return 1.0f;
        if (k.flash && now - k.flashAt < 420) return (now - k.flashAt) / 140 == 1 ? 1.0f : 0.0f;
        const int own = ses.travelOwn (stackOf (c));
        if (own == TravelRun::manual || (own == TravelRun::itself && ! ses.travels (stackOf (c)))) return 1.0f;
        const float ms = own == TravelRun::returning ? 1000.0f : 3000.0f, low = own == TravelRun::returning ? 0.25f : 0.55f;
        return low + (1.0f - low) * (0.5f + 0.5f * std::cos ((float) (now % (juce::uint32) ms) / ms * juce::MathConstants<float>::twoPi));
    }
    juce::String travelWord (int c) const            // and in a word, where there is room for one
    {
        const int k = stackOf (c), own = ses.travelOwn (k);
        return ! ses.travelTakes (k) ? juce::String() : own == TravelRun::manual ? "MANUAL" : own == TravelRun::returning ? "RETURNING" : ses.travelState (k) == TravelRun::done ? "THERE" : ses.travelState (k) == TravelRun::taken ? "YOURS" : "TRAVELLING";
    }
    bool redFoot (int c) const                       { return ! tempoIn && (muted (c) || waits (c)); }
    float footAt (int c, juce::uint32 now) const     { return waits (c) ? (now / 90 % 2 ? 1.0f : 0.05f) : 1.0f; }
    int slot (int c) const           { return ses.bankUp[(size_t) c]; }            // which of its four macros the fader has
    juce::String says (int c) const                                                // what its encoder is on
    {
        static const char* const by[kCols] = { "TEMPO", "TENS", "ONES", "TENTHS" };
        if (tempoIn) return by[c];
        switch (cols[(size_t) c].mode)
        {
            case stack:  return ses.knobLive (stackOf (c)) ? ses.knobs[(size_t) stackOf (c)].name : juce::String();
            case level:  return "LEVEL";
            default:     return hand::label (cols[(size_t) c].param);
        }
    }

private:
    struct Col { Mode mode = stack; int param = 0; bool dot = false; juce::uint32 dotAt = 0; int dotModule = -1; juce::uint8 dotSeq = 0; bool down = false, turned = false, spent = false, took = false, flash = false; juce::uint32 downAt = 0, flashAt = 0; int wants = -1, module = -1; int twice = -1, twiceModule = -1; juce::uint32 twiceAt = 0; bool again = false; };      // (wants: 1 muted, 0 back, on the beat to come; -1 nothing. twice: the control a second press would put back; again: this is that press)
    struct Pace { juce::uint32 at = 0; int way = 0; double rate = 0.0; };
    std::array<Pace, kCols> pace {};
    struct Key { bool down = false, fired = false, spent = false, effect = false, muted = false; juce::uint32 at = 0; };
    Session& ses;
    Engine& eng;
    std::array<Col, kCols> cols {};
    std::array<Key, kCols> keys {};
    bool tempoIn = false; std::array<float, kCols> part {}; int taps = 0; juce::uint32 tapFirst = 0, tapLast = 0;

    // Tapped along to: the length of all the taps so far over how many there are. A wait of more than a second and a half is
    // a new start, and so is a tap that is not where the others say one is.
    void tapTempo (juce::uint32 now)
    {
        const double gap = (double) (now - tapLast);
        if (taps > 0 && (gap > 1500.0 || (taps > 2 && std::abs (gap - (double) (tapLast - tapFirst) / (taps - 1)) > 0.3 * gap))) taps = 0;
        if (taps == 0) tapFirst = now;
        ++taps; tapLast = now;
        if (taps > 1) if (const double bpm = 60000.0 * (taps - 1) / (double) (tapLast - tapFirst); bpm >= kSlow - 5.0 && bpm <= kFast + 5.0) setTempo (bpm);
    }

    // (another module came while it was down: that press is over, and does nothing more)
    void elsewhere (int c)                     { if (cols[(size_t) c].down && cols[(size_t) c].module != ses.moduleIndex()) leave (c); }
    void unmark (int c)                        { auto& k = cols[(size_t) c]; if (k.dot) { k.dot = false; ++k.dotSeq; } }
    static bool col (int c)                    { return c >= 0 && c < kCols; }
    void changed()                             { if (onChange) onChange(); }
    void say (const juce::String& s)           { if (onSay) onSay (s); }
    void put (int ctl, float by)               { ses.userSet (ctl, juce::jlimit (0.0f, 1.0f, ses.value (ctl) + by)); }
    void mute (int c, bool on)
    {
        auto& k = cols[(size_t) c];
        const int ctl = muteOf (c);
        if (on) keys[(size_t) c].muted = false;                 // (a key that was dropping it out: it is this one's now)
        if (k.wants >= 0) eng.unsetAt (ctl);
        k.wants = -1;
        if ((eng.target (ctl) > 0.5f) != on)
        {
            const double p = eng.songPos(), next = std::floor (p) + 1.0;
            // (a beat all but here is still taken: the engine makes it in the buffer it is in)
            if (eng.isRunning() && eng.setAt (ctl, on ? 1.0f : 0.0f, next)) k.wants = on ? 1 : 0;
            else ses.userSet (ctl, on ? 1.0f : 0.0f);
        }
        changed();
    }
    void beginHold (int c)
    {
        auto& k = keys[(size_t) c];
        if (cols[(size_t) c].mode == stack) { k.effect = true; eng.punchHold (c, true, ses.transBars); return; }
        // (a lane that was muted already stays as it was found)
        const int ctl = cx::lane (mini::laneAt (c), cx::kMute);
        if (eng.target (ctl) < 0.5f) { k.muted = true; ses.userSet (ctl, 1.0f); }
    }
    void endHold (int c)
    {
        auto& k = keys[(size_t) c];
        if (k.effect) eng.punchHold (c, false);
        if (k.muted) ses.userSet (cx::lane (mini::laneAt (c), cx::kMute), 0.0f);
    }
};
}
