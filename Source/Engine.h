#pragma once
#include <bitset>
#include "Rabbit.h"
// SF-000 engine: one clock, eleven lanes of the suite's instruments, three inserts a lane, two
// returns, a built-in lane EQ and master chain, in one fixed graph with delay compensation.
// Every screen control is a Control with a stable id and a value from 0 to 1; the engine glides
// values on the audio thread and hands them to the suite's processors.
#include "core/Module.h"     // (SF-000: sf::Reach)
#include "core/Motion.h"     // (the hundred and fifty-ninth build: sf::MotionPoint)
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include <map>
#include <memory>
#include "Rig.h"
#include "Sequencer.h"
#include "Pockets.h"
#include "SecondHand.h"
#include "Transition.h"
#include "Punch.h"
#include "CueShared.h"
#include "MacroShape.h"

class SFProcessor;
namespace sf { struct FinishSays; }

namespace sf0
{
enum class Kind { Knob, Bipolar, List, Toggle, Hold };

struct Control
{
    juce::String id, label;
    Kind kind = Kind::Knob;
    juce::StringArray choices;      // List: the names, in order
    float def = 0.0f;
    bool used = true;               // false: an empty place (an insert cell with nothing in it)
    bool snapshot = true;           // stored in snapshots
    bool morph = false;             // a snapshot knob may move it (sound knobs only)
    bool glides = false;            // a move of it travels over the GLIDE time: every sound knob, an insert's knobs too
    int steps() const               { return choices.size(); }
};

// Where every control sits in the engine's table.
namespace cx
{
    constexpr int kSendA = kLaneKnobs, kSendB = kSendA + 1, kEqLow = kSendB + 1, kEqMid = kEqLow + 1, kEqHigh = kEqMid + 1;
    constexpr int kIns = kEqHigh + 1;                       // kSlots * kCells insert cells
    constexpr int kGen = kIns + kSlots * kCells;            // HITS, ROTATE, ACCENTS, SEED
    constexpr int kMute = kGen + 4, kSolo = kMute + 1;      // the lane's MUTE and SOLO
    constexpr int kInsMS = kSolo + 1;                       // MUTE and SOLO for each insert slot
    constexpr int kSeqMute = kInsMS + kSlots * 2;           // the lane's own sequencer muted: its steps stay, unplayed
    constexpr int kPk = kSeqMute + 1;                       // its pocket: HOME, WIDTH, HOLD, YIELD
    constexpr int kGr = kPk + kPkLane;                       // (the hundred and thirty-third build) GROOVE, AMOUNT, LIFE, FEEL
    constexpr int kGrLane = 4;
    constexpr int kFl = kGr + kGrLane;                      // (the hundred and thirty-sixth build) FILL: what the lane does in a fill
    constexpr int kDry = kFl + 1;                           // (Mini-J) DRY: how much of the lane goes straight to the mix, after its sends
    constexpr int kPerLane = kDry + 1;
    constexpr int kRet = kLanes * kPerLane;                 // 4 knobs for A, 4 for B as REVERB, 4 for B as CONVOLUTION
    constexpr int kRetKnobs = 4 + 4 * kSpaceModels;
    constexpr int kBus = kRet + kRetKnobs;                  // the drum bus's four knobs: DRIVE, CRUNCH, PUNCH, BOOM
    constexpr int kPkG = kBus + kBusKnobs;                  // POCKETS, for the whole rig: AMOUNT, CLEAR, SPEED, RETURNS
    constexpr int kRetMS = kPkG + kPkGlobals;               // A MUTE, A SOLO, B MUTE, B SOLO
    constexpr int kMaster = kRetMS + 4;                     // TAPE, COMP, LIMIT, and GAIN: the whole mix's level into them
    constexpr int kGain = kMaster + 3, kClip = kMaster + 4;     // (CLIP: how hard the limiter's clipper takes the peaks before it)
    constexpr int kTempo = kMaster + 5, kKey = kTempo + 1, kGlide = kKey + 1;
    // MOTION on the snapshot knobs: three of them, each a WAVE, a SPEED, the KNOB it is on and an AMOUNT
    constexpr int kMotUnits = 3, kMotKnobs = 4;
    constexpr int kMot = kGlide + 1;
    constexpr int kSnap = kMot + kMotUnits * kMotKnobs;     // the 16 snapshot knobs
    constexpr int kCount = kSnap + 16;
    inline int mot (int unit, int k)            { return kMot + unit * kMotKnobs + k; }  // 0 WAVE, 1 SPEED, 2 KNOB, 3 AMOUNT
    inline bool isMot (int i)                   { return i >= kMot && i < kSnap; }
    inline int lane (int l, int k)              { return l * kPerLane + k; }
    inline int ins (int l, int slot, int cell)  { return l * kPerLane + kIns + slot * kCells + cell; }
    inline int gen (int l, int k)               { return l * kPerLane + kGen + k; }
    inline int insMute (int l, int slot)        { return l * kPerLane + kInsMS + slot * 2; }
    inline int insSolo (int l, int slot)        { return insMute (l, slot) + 1; }
    inline int space (int model, int k)         { return kRet + 4 + model * 4 + k; }      // return B's knob k on that model
    inline int pk (int l, int k)                { return l * kPerLane + kPk + k; }        // a lane's pocket: 0 HOME, 1 WIDTH, 2 HOLD, 3 YIELD
    inline bool isPk (int i)                    { return i < kRet ? (i % kPerLane) >= kPk && (i % kPerLane) < kGr : (i >= kPkG && i < kPkG + kPkGlobals); }
    inline int gr (int l, int k)                { return l * kPerLane + kGr + k; }        // a lane's groove: 0 GROOVE, 1 AMOUNT, 2 LIFE, 3 FEEL
    inline bool isGr (int i)                    { return i < kRet && (i % kPerLane) >= kGr && (i % kPerLane) < kGr + kGrLane; }
    inline int fl (int l)                       { return l * kPerLane + kFl; }            // a lane's FILL: NONE, ROLL, DOUBLE, STUTTER, DROP
}

double glideBarsFor (float v);      // the GLIDE list: OFF, 1/4 bar ... 256 bars
double tempoFor (float v);          // 60..200 bpm
float tempoToValue (double bpm);

class Engine : public juce::AudioIODeviceCallback, private juce::AudioPlayHead
{
public:
    rabbit::Control rh[kLanes];
    juce::var rhModels[4];
    std::map<std::string,std::shared_ptr<rabbit::Bank>> rhBanks;
    rabbit::History& rhHistory(int l){return rhVoice[l].stream.tape;}
    bool openRh(int l,const std::string& id);
    bool saveRh(int l,std::shared_ptr<rabbit::Bank> bank);
    rabbit::Profile rhProfile[4];
    juce::String rhNames[4] {"Atmosphere","Scatter","Orbit","Drive"};
    bool loadRhProfile(int, const juce::var&);
    Engine();
    ~Engine() override;

    // What this build's lanes, effects and returns are, each written out in full with a print of it
    // (a hash of the definition). A snapshot says which prints it was made with, and the session
    // file keeps the definitions, so a stored value can always be read for what it meant.
    // Message thread; worked out once.
    struct Defs
    {
        juce::StringArray slots;                                    // the lanes' slugs, in order
        std::array<juce::String, kLanes> lane;                      // each lane's print
        std::vector<std::pair<juce::String, juce::String>> fx;      // each effect: its name, its print
        juce::String dub, space, conv, galaxy, bus, pockets, chassis;
        std::vector<std::pair<juce::String, juce::var>> all;        // every definition by its print (the sound engines' too)
    };
    const Defs& defs() const;

    // Message thread, with the audio stopped (the device callback does it before it starts).
    void prepare (double sampleRate, int maxBlock);
    // One block: out has 2 channels and at most maxBlock samples. The audio thread, or a test.
    void render (juce::AudioBuffer<float>& out);

    // ---- controls (message thread)
    const Control& control (int i) const        { return controls[(size_t) i]; }
    int find (const juce::String& id) const;
    float shown (int i) const                   { return shownV[(size_t) i].load(); }     // what sounds now
    float target (int i) const                  { return targetV[(size_t) i].load(); }    // where it is going
    // A step at LEARN (Session, a step's LOCK), for whatever draws a knob, on whatever thread: the lane whose knobs are
    // that step's just now (or -1), and what the step adds to each of them. The session writes these; the flat screen
    // and the stage's own thread read them, so a knob is drawn where the step has it on both.
    std::atomic<int> teachLane { -1 };
    std::array<std::atomic<float>, cx::kGen> teachDiff {};
    bool teaches (int i) const                  { const int l = teachLane.load(); return l >= 0 && i >= 0 && i < cx::kRet && i / cx::kPerLane == l && i % cx::kPerLane < cx::kGen && controls[(size_t) i].used && controls[(size_t) i].glides; }
    bool teachHolds (int i) const               { return teaches (i) && teachDiff[(size_t) (i % cx::kPerLane)].load() != 0.0f; }      // the step holds a difference on it
    float handShown (int i) const               { return teaches (i) ? juce::jlimit (0.0f, 1.0f, target (i) + teachDiff[(size_t) (i % cx::kPerLane)].load()) : shown (i); }     // where a knob is drawn
    float stands (int i) const                  { return baseV[(size_t) i].load(); }      // where it stands or has travelled to: what sounds, less MOTION's push
    void set (int i, float v, double glideBeats = 0.0);
    // (the hundred and seventeenth build) an arrangement's BREAK: from one place in the song to another (beats, as songPos
    // counts them), no lane's steps are played and what they hold ends; the tails pass through. Any thread.
    void setBreak (double from, double to)      { brkFrom.store (from); brkTo.store (to); }
    void clearBreak()                           { brkTo.store (-1.0e18); brkFrom.store (-1.0e18); }
    // (SF-000, the hundred and thirteenth build) A module's display dragged (SYNTH's SHAPE, its filter's point, its envelope):
    // where what it moves is one of the panel's knobs, the knob is turned, by this (the session's hand: LEARN, the snapshot
    // knobs and the rest see it as the knob turned), so the knob, the display and what a snapshot keeps are one. Unset,
    // the knob is set here. Message thread.
    std::function<void (int ctl, float v)> handSet;
    juce::String valueText (int i) const;

    // ---- transport
    void setRunning (bool r)                    { if (r && beforeRun) beforeRun(); running = r; }
    std::function<void()> beforeRun;            // (Mini-J) the session's: a room on its way is in before the first note
    bool isRunning() const                      { return running.load(); }
    double songPos() const                      { return ppqShown.load(); }
    // How long it has played, in seconds: counted in samples, so it is the same at any rate and with any buffer.
    double ranSeconds() const                   { return ranBefore.load() + (double) ranSamples.load() / std::max (1.0, sr); }
    // (checks only, with nothing rendering: the song put at a beat, and so many seconds played)
    void clockForTests (double beats, double seconds)   { ppqShown = beats; ranBefore = 0.0; ranSamples = (juce::int64) std::llround (seconds * sr); }
    double tempo() const                        { return tempoFor (target (cx::kTempo)); }
    void synthPatchForTests (int l, const char* patch);
    std::atomic<int> keyLane { 0 };                  // (Mini-J) the lane the others duck under (-1: none)
    std::atomic<juce::uint32> tempoHand { 0 };       // counts each time a hand sets it (not a module, nor the others on the network)
    void panic();
    std::atomic<bool> clearTails{false}, holdTails{false};
    std::atomic<juce::uint32> rhMissing{0};     // (R7) lanes whose Rabbit Hole bank a recall could not find (a bit a lane): told on the screen, then cleared

    // ---- patterns
    Pattern pattern (int lane) const;
    // onBarLine: while the clock runs the lane takes it up at the next bar line (a recall). Otherwise at once (an edit).
    // onBarLine: taken up on the next bar line while the clock runs. afterBeats (with it): not before a move that sets off
    // on the next beat and takes that long has ended (a recall's notes come in when its glide is over).
    void setPattern (int lane, const Pattern&, bool onBarLine = false, double afterBeats = 0.0);
    // An edit to a pattern that is waiting for its bar line, and goes on waiting (none waiting: at once).
    void editPattern (int lane, const Pattern&);
    // A pitch wheel on a lane's channel (-1 to 1): it adds to the lane's TUNE, kBendSemis either way at its ends. The
    // note lanes, RUMBLE and VOICE follow it while a note sounds; a drum takes it as each hit starts. Any thread.
    static constexpr float kBendSemis = 2.0f;
    void bendIn (int lane, float v)             { if (lane >= 0 && lane < kLanes) bendWant[(size_t) lane] = juce::jlimit (-1.0f, 1.0f, v); }
    float bend (int lane) const                 { return lane >= 0 && lane < kLanes ? bendWant[(size_t) lane].load() : 0.0f; }
    // ---- what the master is doing, as its limiter itself says it (dB; a reduction is a positive figure)
    std::atomic<float> limGr { 0.0f }, clipGr { 0.0f }, autoTrim { 0.0f }, trimWanted { 0.0f }, truePeak { -100.0f };
    // HOLD: the limiter's automatic trim put where the last minute's loudest asks for it (or at db, if given) and held
    // there; off, it rides again from where it was held. Kept with the set by the session. Message thread.
    void setHold (bool on, float db = 1000.0f);
    bool hold() const;
    float heldDb() const;
    // ---- each lane's short-term loudness as it reaches the mix (LUFS; -70: silent)
    std::array<std::atomic<float>, kLanes> laneLufs;
    // ---- THE MIX (the ninety-fifth build). Wiley, Nov 20: "Would it make sense to have a master mixing panel? A knob and
    // meter for each lane post inserts. Maybe as a config for the master Module."; "faders not part of the snapshot. and
    // it's like in ableton where an instrument has its own volume knob, but the track has a level."; "i'd add an eq to
    // the master mix is well for any final fine tuning. below the mix page. and a lufs readout".
    // A fader for each lane, after its inserts, its EQ and its pocket and before its sends and the drum bus; one for each
    // return and one for the drum bus, as each goes into the mix. As it comes (kMixUnity) a fader changes nothing, to the
    // bit; right up it is +6 dB; at its foot it is silence. Not a snapshot's: kept with the set, as the master's
    // compressor is. Its CONFIG page is Target { kMixPage, 0, 0 }: the faders, then the master's EQ (lane kLanes to
    // eqBand and the rest).
    static constexpr int kMixFaders = kLanes + 3, kMixDub = kLanes, kMixSpace = kLanes + 1, kMixBus = kLanes + 2;
    static constexpr int kMixPage = 5;
    static constexpr float kMixUnity = 0.75f;
    static float mixGainOf (float place)        { const float p = juce::jlimit (0.0f, 1.0f, place); if (p <= kMixUnity) { const float x = p / kMixUnity; return x * x * x; } return std::pow (10.0f, (p - kMixUnity) / (1.0f - kMixUnity) * 6.0f * 0.05f); }
    static juce::String mixText (float place);          // "-6.0 DB", "OFF"
    static juce::String mixId (int fader);              // "mix_kick" ... "mix_dub", "mix_space", "mix_bus"
    static juce::String mixName (int fader);
    static int mixOfId (const juce::String& id);        // (-1: not a fader's)
    // (the hundred and forty-eighth build) a fader moved with a glide travels there over that many beats, as a knob does: what is
    // shown and kept is where it was sent (mixFader); what sounds walks to it on the audio thread. Without one: at once, as before
    float mixFader (int fader) const            { return fader >= 0 && fader < kMixFaders ? mixTo[(size_t) fader].load() : kMixUnity; }
    void setMixFader (int fader, float place, double glideBeats = 0.0) { if (fader >= 0 && fader < kMixFaders) sendMix (fader, place, glideBeats); }
    bool mixGliding (int fader) const           { return fader >= 0 && fader <= kMixFaders && mgOnA[(size_t) fader].load(); }     // (kMixFaders: MASTER)
    // (the hundred and fortieth build) MASTER: the final output's own fader, after the whole master chain (EQ, drive, TAPE,
    // COMP, LIMIT, its last guard), which it does not touch. Its law: place p is gain p cubed, nought silence, the top unity,
    // nothing above. Smoothed over 20 ms. The set's (with the mix), never a snapshot's. Where it reaches: the outputs and the
    // REC key's whole mix (a fade played is recorded); not the stems, the tape a snapshot takes its audio from, a print (at
    // unity), or the headphones' cue (PHONES' left ear is the main as it leaves, after it). Not DUB, which is fader 11.
    static constexpr const char* kOutputMasterId = "output.master";
    float outputMaster() const                  { return mixTo[(size_t) kMixFaders].load(); }
    void setOutputMaster (float place, double glideBeats = 0.0) { sendMix (kMixFaders, place, glideBeats); }
    static float outputGainOf (float place)     { const float p = juce::jlimit (0.0f, 1.0f, place); return p * p * p; }
    std::array<std::atomic<float>, kMixFaders> mixDb;   // each as it goes into the mix: its peak, held and let fall (dB; -100: nothing)
    // (SF-000, the hundred and fourteenth build) THE IDLE WATCH. Wiley, Nov 24: "While sitting at idle, the sf-000
    // occasionally omits a pulse of audio. I haven'y tracked down what lane/lanes its coming from". With the clock stopped
    // for 20 s or more (every tail long gone), the loudest each lane, return, the drum bus and the whole mix reach,
    // in dB (-100: nothing); the session reads them, logs what sounded, and puts them back to -100. idleMaster: the mix out.
    std::array<std::atomic<float>, kMixFaders> idleDb;
    std::atomic<float> idleMaster { -100.0f };
    std::atomic<double> brkFrom { -1.0e18 }, brkTo { -1.0e18 };
    std::atomic<int> idleNotesIn { 0 };                      // notes played in from outside since the session last looked
    static constexpr double kIdleSeconds = 20.0;
    // the master's loudness, with the short-term figure lufs is: momentary (400 ms) and integrated (since RUN, or since asked)
    std::atomic<float> lufsM { -70.0f }, lufsI { -70.0f };
    void lufsReset()                            { lufsResetAsk = true; }
    // ---- what a lane's EQ costs: its level after the EQ against before it, over the last seconds (dB), for the lane
    // being watched (-1: none, and nothing is measured)
    // (the hundred and forty-fifth build) two at once, a slot each: THE BANKS has a CONFIG panel open on each side
    void watchEq (int lane, int slot = 0)       { if (slot == 0 || slot == 1) eqWatch[(size_t) slot] = lane; }
    float eqCost (int slot = 0) const           { return slot == 0 || slot == 1 ? eqCostDb[(size_t) slot].load() : 0.0f; }
    int eqWatched (int slot = 0) const          { return slot == 0 || slot == 1 ? eqWatch[(size_t) slot].load() : -1; }
    int lowWatched() const                      { return lowWatch.load(); }
    // a lane's pocket as it is set: 0 its depth, 1 its shape, 2 whether it is made after the lane's effects (0: no pocket there)
    float pocketNow (int lane, int which) const;
    // ---- the low end across the bar: each lane's level under 200 Hz as it reaches the mix, kLowBins to the bar, and the
    // pocket the watched lane is given (its gain, 1: untouched). Measured only while a lane is being watched (-1: none).
    static constexpr int kLowBins = 192;
    void watchLow (int lane)                    { lowWatch = lane; }
    float lowSeen (int lane, int bin) const     { return lowBins[(size_t) lane][(size_t) bin].load (std::memory_order_relaxed); }
    float lowPocket (int bin) const             { return lowPk[(size_t) bin].load (std::memory_order_relaxed); }
    // ---- GROOVE (the hundred and twenty-ninth build): every lane and both returns across the bar, finely, while its page
    // is up: each row's loudest in each bin (all of it, and under 200 Hz) as it reaches the mix, kGrooveBins to the bar
    // (a little over a millisecond at 132), the bar going on and the one before it; and where each lane's notes were
    // struck, by the bar, as they went into its instrument. Rows: the lanes, then DUB and SPACE.
    static constexpr int kGrooveRows = kLanes + 2, kGrooveBins = 1536, kGrooveHits = 512;
    void watchGroove (bool on)                  { grooveOn = on; }
    bool grooveWatched() const                  { return grooveOn.load(); }
    void moveForTests (double beats)            { ppq += beats; }      // (the song's place moved between blocks, as a followed clock or a jump moves it)
    juce::uint32 grooveDone() const             { return grSeq.load() / 2u; }  // bars finished since the start: one more each bar
    struct GrooveCopy
    {
        juce::int64 bar = -1;                   // which bar of the song (from nought at RUN)
        double barMs = 0.0;                     // how long it was
        std::array<std::array<float, kGrooveBins>, kGrooveRows> full {}, low {};
    };
    bool grooveTake (GrooveCopy& into) const;   // the bar last finished; false if a bar finished while it was copied
    // (the hundred and thirty-first build) the bar going on, as far as it has got (the bins not reached yet are nought), and
    // how far that is (0 to 1); false if a bar finished while it was copied
    bool grooveNow (GrooveCopy& into, double& place) const;
    double groovePlace() const                  { return grPlace.load(); }     // where in it the sound has got to: bar and place, as a number
    struct GrooveHit { double at = 0.0; float vel = 0.0f; };   // a note struck: its bar and its place in it, as a number (one on a bar line may come a sample under it: floor it with a ten-thousandth added); its velocity
    int grooveHits (int row, GrooveHit* into, int most) const; // the last of a lane's (most at most), the oldest first
    // Whether a lane has a pocket, and its two: the ids of its DEPTH and SHAPE (nullptr: none)
    static const char* pocketDepthId (int lane);
    // GAIN: what the whole mix is turned by on its way into the master chain (dB, 24 either way; 0 in the middle)
    static float gainDb (float v)               { return (juce::jlimit (0.0f, 1.0f, v) - 0.5f) * 48.0f; }
    static Pattern defaultPattern (int lane);

    // ---- MIDI in: notes for the lanes, a lane's place in lanes() plus one its channel here (a device plays a lane on its
    //      NUMBER's channel, Rig.h: Midi puts that right as the message comes in). Any thread.
    // arrivedMs: juce::Time::getMillisecondCounterHiRes() when it came. It sounds one block later, at
    // the place in the block that matches when it came, so notes keep their spacing to the sample.
    void noteIn (const juce::MidiMessage&, double arrivedMs);
    void noteInAt (const juce::MidiMessage&, int sampleInNextBlock);     // tests: exactly there
    // (the hundred and thirty-sixth build) FILLS. Wiley, Dec 6: "build #1 and 2 (live input and fills. Will also need a way
    // to add the fills to arrangements." Each lane has a FILL (NONE, ROLL, DOUBLE, STUTTER, DROP: what it plays through a
    // fill, from its own steps). A fill is held (the whole rig's, or one lane's: from the next sixteenth until let go, to the
    // next sixteenth after), or an arrangement's (from one place in the song to another). Any thread.
    enum { fillNone = 0, fillRoll, fillDouble, fillStutter, fillDrop, kFillStyles };
    static const char* fillName (int style);
    // (the hundred and thirty-seventh build) each hand its own hold: who 0 is a controller's (CC 29, CC 96), 1 the screen's. A
    // FILL sounds while either holds it, and letting go lets go only of that hand's.
    // (the hundred and fortieth build) any number of hands, each its own: who is an owner, 0 to 31 (holdOwner gives one to each
    // control of each controller that holds; 0 and 1 are kept as before). A FILL sounds while any owner holds it; letting go
    // lets go of that owner's alone, and an owner gone (a controller unplugged, a module lost) lets go of all of its at once.
    enum { fillByController = 0, fillByScreen = 1, kHoldOwners = 32 };
    void fillHoldRig (bool on, int who = fillByController)          { holdBit (fillRigM, on, who); }
    void fillHoldLane (int l, bool on, int who = fillByController)  { if (l >= 0 && l < kLanes) holdBit (fillLaneM[(size_t) l], on, who); }
    bool fillHeldRig() const                    { return fillRigM.load() != 0; }
    bool fillHeldLane (int l) const             { return l >= 0 && l < kLanes && fillLaneM[(size_t) l].load() != 0; }
    void releaseOwner (int who)
    {
        if (who < 0 || who >= kHoldOwners) return;
        const uint32_t m = ~(1u << who);
        fillRigM.fetch_and (m); for (auto& a : fillLaneM) a.fetch_and (m);
        for (auto& r : throwM) for (auto& a : r) a.fetch_and (m);
    }
    uint32_t fillOwnersLane (int l) const       { return l >= 0 && l < kLanes ? fillLaneM[(size_t) l].load() : 0u; }
    bool fillSounding (int l) const             { return l >= 0 && l < kLanes && fillNowA[(size_t) l].load(); }    // (a fill playing on the lane now)
    void setArrFill (double from, double to)    { arrFillFrom.store (from); arrFillTo.store (to); }
    void clearArrFill()                         { arrFillTo.store (-1.0e18); arrFillFrom.store (-1.0e18); }
    // (the hundred and forty-fifth build) A LANE'S THROWS: the spec's 5.3, the PBF4's DUB THROW LEFT and SPACE THROW RIGHT.
    // Held by any owner (as FILL is), one lane's sound goes into a return (0 DUB, 1 SPACE) at full send, whatever its SEND
    // is and whatever the return's INPUT is (THROW ONLY admits it alone); the other lanes' sends stay as they are. A lane's
    // most with its own send, not added to it: max (its send through the return's input as it stands, full), so a THROW of
    // the whole return also held does not count it twice. FREEZE wins: nothing new goes into a frozen return. Let go, it
    // leaves over a few blocks; what is already echoing goes on. Any thread.
    static constexpr float kThrowGain = 1.0f;       // (a send's travel, all the way: its gain, as a send's is its square)
    void throwHoldLane (int ret, int l, bool on, int who = fillByController)
    {
        if (ret >= 0 && ret < 2 && l >= 0 && l < kLanes) holdBit (throwM[(size_t) ret][(size_t) l], on, who);
    }
    uint32_t throwOwnersLane (int ret, int l) const { return ret >= 0 && ret < 2 && l >= 0 && l < kLanes ? throwM[(size_t) ret][(size_t) l].load() : 0u; }
    float throwInForTests (int ret, int l) const    { return ret >= 0 && ret < 2 && l >= 0 && l < kLanes ? throwWas[(size_t) ret][(size_t) l] : 0.0f; }
    // (the hundred and forty-fifth build) LIVE INPUT (the spec's 8.3 and 8.4): whether notes played in from outside sound
    // through a lane (open, as they always did) or not. Shut, what it is playing from outside is let go and nothing more
    // comes through (the take's own bookkeeping still hears the releases). NOTE REC opens it as it arms; a kept take shuts it
    // where the loop begins to play (LOOP, LIVE INPUT OFF), so an arpeggio still running outside does not play over its own
    // loop; a take given up or empty, or undone, puts it back as it was. LIVE INPUT pressed opens it again.
    // FOLLOW (SETUP: notes in on one channel that follows the take): the lane they go to, outside a take the one LIVE INPUT
    // last named, during one the take's own. Message thread, but read from any.
    bool liveInput (int l) const                { return l >= 0 && l < kLanes && ! liveShutA[(size_t) l].load(); }
    void setLiveInput (int l, bool on)          { if (l < 0 || l >= kLanes) return; liveCloseAtA[(size_t) l].store (-1.0); liveShutA[(size_t) l].store (! on); }
    bool liveClosing (int l) const              { return l >= 0 && l < kLanes && liveCloseAtA[(size_t) l].load() >= 0.0; }
    void wallForTests (double ms)               { wallMs = ms; }      // (the next block is at this time on the wall: notes in by noteIn land in it)
    int liveHeldForTests (int l) const          { return l >= 0 && l < kLanes ? (int) liveHeld[(size_t) l].count() : 0; }
    void setFollowMode (bool on)                { followModeA.store (on); }
    bool followMode() const                     { return followModeA.load(); }
    int followLane() const                      { return recStateA.load() != recIdle ? recLaneA.load() : followTargetA.load(); }
    int followTarget() const                    { return followTargetA.load(); }
    void setFollowTarget (int l)                { followTargetA.store (l >= 0 && l < kLanes ? l : -1); }
    // LIVE INPUT pressed for a lane: on FIXED channels its own opens or shuts; on FOLLOW it names the lane (open) or, named
    // and open already, shuts it. False: refused (FOLLOW, while another lane's take has the notes in: BUSY).
    bool liveInputPress (int l);
    // LANE IN (the hundred and thirty-sixth build): what comes in, played live through a lane in its instrument's place (its
    // inserts, EQ, pocket, fader and sends after it). src 0 OFF, 1 IN 1, 2 IN 2, 3 IN 1+2 (the inputs chosen in SETUP);
    // gate: only while the lane holds a note (its steps, or notes played in), or always; db: its level. Any thread.
    void setLaneIn (int l, int src, bool gate, float db)
    {
        if (l < 0 || l >= kLanes) return;
        laneInSrc[(size_t) l].store (juce::jlimit (0, 3, src)); laneInGate[(size_t) l].store (gate); laneInDb[(size_t) l].store (juce::jlimit (-36.0f, 24.0f, db));
    }
    int laneInSource (int l) const              { return l >= 0 && l < kLanes ? laneInSrc[(size_t) l].load() : 0; }
    void setLiveInputForTests (const float* l, const float* r) { liveL = l; liveR = r; liveFixed = true; }
    float laneLevelDb (int l) const             { return l >= 0 && l < kLanes ? juce::Decibels::gainToDecibels (laneBlockPeak[(size_t) l], -120.0f) : -120.0f; }   // (the last block's peak, into the mix)
    // (the hundred and thirty-fourth build) STEP REC: what is played into a lane from outside (the OXI One, its arpeggiator,
    // a keyboard) taken as one turn of the lane's sequence, put on its sixteenths, and looped. Wiley, Dec 5: "I'd like the
    // abilit ot record midi from the oxi one while playing live as a quantized loop. That way I can improvise riffs using
    // the oxi as a keyboard" and "especially useful using tyhe appregiator on the oxi."
    // recPress (message thread): idle, it arms the lane (its steps go quiet; the take begins at the next turn of its
    // sequence, from where it is heard, and lasts one turn); armed, it gives up (the steps come back); taking, it stops and
    // keeps what was played. A take with nothing in it leaves the steps as they were.
    enum { recIdle = 0, recArmed = 1, recTaking = 2 };
    // (the hundred and fortieth build) NOTE REC's commands, each to the take it names, queued in order and none lost: two
    // banks (and the screen) can each work their own lane without one press ending another's take. recArm gives the take
    // its number at once (BUSY, said back, while another take is under way); recCancel and recFinish act only on the take
    // they name; recUndo puts back the steps a lane had before its last kept take, refused (NOT TOP) once the lane's steps
    // have been changed since. recPress, the screen's key, is these by the state of the lane it is pressed for: idle, arm;
    // armed, cancel; taking, finish; another lane's take, arm (and so BUSY).
    enum RecSaid { rsNone = 0, rsArmed, rsKept, rsEmpty, rsCancelled, rsBusy, rsUndone, rsNotTop };
    int recArm (int lane);
    // (the hundred and forty-eighth build) a take that goes round while NOTE REC is held: each turn played into is the take
    // from then on, a turn with nothing played changes nothing; recFinish (let go) ends it at the end of the turn being played
    // into, or at once if nothing has been played in it yet. "when I hold down encoder 16 to record, it keeps looping and
    // overwriting as long as I'm holding the knob down"
    int recArmLoop (int lane);
    void recCancel (int take)                   { recCmd ({ 1, -1, take }); }
    void recFinish (int take)                   { recCmd ({ 2, -1, take }); }
    void recUndo (int lane, int take = 0)       { recCmd ({ 3, lane, take }); }
    void recPress (int lane);
    int recTake() const                         { return recTakeA.load(); }     // the take under way (0: none)
    int recSaid() const                         { return recSaidA.load(); }     // what the recorder last said (RecSaid), of which take, and how many times it has spoken
    int recSaidTake() const                     { return recSaidTakeA.load(); }
    int recSaidCount() const                    { return recSaidN.load(); }
    int recSaidLane() const                     { return recSaidLaneA.load(); }   // (the lane of the take it said it of)
    bool recCanUndo (int lane) const            { return recUndoLaneA.load() == lane; }
    int recState() const                        { return recStateA.load(); }
    int recLane() const                         { return recLaneA.load(); }
    double recStartBeats() const                { return recStartA.load(); }   // where the take begins and ends (song beats, as heard)
    double recEndBeats() const                  { return recEndA.load(); }
    double recHeardBeats() const                { return recHeardA.load(); }   // where the song is heard now (as the take counts it)
    int recDone() const                         { return recDoneA.load(); }    // (counts takes ended)
    int recDoneNotes() const                    { return recDoneNotesA.load(); } // notes in the last (0: nothing played, the steps kept)
    int recDoneLane() const                     { return recDoneLaneA.load(); }
    double recLagMs() const;                    // how late a note played in time lands, which the take takes off
    double ppqForTests() const                  { return ppq; }
    juce::int64 quietToForTests (int l) const   { return (juce::int64) lane[(size_t) l].player.quietTo; }      // (STEP REC: where a lane's quiet steps end)
    float notesLateMs() const                   { return lateMs.load(); }   // incoming notes against the sixteenths, averaged (+ late)
    int notesHeard() const                      { return lateCount.load(); }
    // The notes that came in from outside while the clock ran, each at the song position it was
    // played at: a snapshot takes what every lane was being played from these. kind: 0 a note's
    // end, 1 its start, 2 the clock set off again (what came before it is another run's), 3 some
    // were lost (nobody took them for too long). The message thread takes them, oldest first.
    struct HeardNote { double ppq = 0.0; juce::uint8 lane = 0, note = 0, vel = 0, kind = 0; };
    int takeHeardNotes (HeardNote* into, int most);

    // ---- MIDI clock out: START, 24 ticks a beat while it runs, STOP, for whatever follows this rig. The clock
    // runs ahead of the sound by two blocks and LEAD, so a follower's notes are back here in time
    // to sound on the beat; RUN waits that long (a few ms) before the first sound.
    struct ClockMsg { double dueMs = 0.0; juce::int64 sample = 0; juce::uint8 byte = 0; };
    void setClockOut (bool on, float leadMs)    { clockOn = on; clockLead = juce::jlimit (0.0f, 60.0f, leadMs); }
    bool clockOut() const                       { return clockOn.load(); }
    float clockLeadMs() const                   { return clockLead.load(); }
    bool nextClock (ClockMsg&);                 // the sender's thread: the oldest one waiting

    // ---- LANE OUT (the hundred and twenty-seventh build): a lane's notes, after its sequencer (its steps as they play: GLIDE's
    // and an arrangement's notes, ratchets, NUDGE, a BREAK), sent to gear outside on a MIDI channel, each at the moment the
    // lane's own sound would be heard. MUTE and SOLO hold back its notes as they do its sound. channel 0: not sent. octave:
    // moved by so many octaves. only: the lane's own instrument is not heard (it still plays, unheard, so its MOTION and
    // NOTE ENV run). velCc: each note's velocity also as that CC, just before it (for a CV). m1Cc, m2Cc: the lane's MOTION
    // 1 and 2 as those CCs, nought to 127 as the SOURCE moves, whatever its TARGET and DEPTH. Which device a lane's notes
    // go to is the sender's (Midi); the lane is named in each message. None while printing.
    struct OutMsg { double dueMs = 0.0; juce::uint8 lane = 0, b0 = 0, b1 = 0, b2 = 0; };
    void setLaneOut (int lane, int channel, int octave, bool only, int velCc, int m1Cc, int m2Cc);
    void setOutTrim (float ms)                  { outTrim = juce::jlimit (-40.0f, 60.0f, ms); }
    float outTrimMs() const                     { return outTrim.load(); }
    bool nextOut (OutMsg&);                     // the sender's thread: the oldest one waiting
    bool anyLaneOut() const                     { for (auto& o : outSet) if (o.ch.load() > 0) return true; return false; }

    // ---- following an outside clock (the OXI One on INT): its ticks, START, CONTINUE and STOP.
    // Any thread; arrivedMs as for noteIn. While follow is on and ticks come in, the tempo and the
    // transport are the sender's. This rig's own steps are not played ahead (the usual way: they
    // are heard with the notes the sender plays into it, which cannot be played ahead), or are
    // played ahead of that clock by the time the rig takes to sound (onBeat: they are heard on the
    // sender's beat, with gear it plays directly). trimMs moves them either way from there. With no ticks it runs on
    // its own clock, at the tempo it last had. It sends no clock while it follows.
    void clockIn (juce::uint8 byte, double arrivedMs);
    void setFollow (bool on, bool onBeat, float trimMs)   { followOn = on; followBeat = onBeat; followTrim = juce::jlimit (-40.0f, 40.0f, trimMs); }
    bool follows() const                        { return followOn.load(); }
    bool following() const                      { return locked.load(); }       // ticks are coming in and it is on them
    float followedBpm() const                   { return followBpm.load(); }
    // How long after a note from outside arrives it is heard, in ms, and that time's three parts:
    // the wait for the next buffer, the way out through the interface, the look-ahead inside (the
    // lanes' and the master's).
    float soundsAfterMs() const                 { return waitMs.load() + outMs.load() + insideMs.load(); }
    float waitPartMs() const                    { return waitMs.load(); }
    float outPartMs() const                     { return outMs.load(); }
    float insidePartMs() const                  { return insideMs.load(); }
    void setOutputDelayForTests (float ms)      { outMs = ms; }

    // ---- RECORD (the hundred and thirty-second build): what comes in at the inputs (SETUP: an input pair), taken into a lane's
    // sampler. Started and stopped by hand; while it runs the bar lines are marked as the player heard them, so the take
    // can be cut to whole bars of what was played along to them: the sound's way out to the ear (the wait, the interface,
    // the look-ahead) and the way back in (the interface's input) are both allowed for.
    static constexpr double kTakeMostSec = 120.0;
    bool takeStart();                            // message thread: false if nothing comes in (no input open)
    void takeStop()                             { takeOn = false; }
    bool taking() const                         { return takeOn.load(); }
    bool takeFull() const                       { return takeEnded.load() && ! takeOn.load() && takeLen.load() > 0; }      // (it stopped itself: as long as a take can be)
    double takeSeconds() const                  { return (double) takeLen.load() / takeRate; }
    bool takeWasCut() const                     { return takeCut.load(); }      // (the hundred and thirty-seventh build: the device stopped under it)
    int inputsOpen() const                      { return inOpen.load(); }
    float inputPeak()                           { return inPeak.exchange (0.0f); }      // the loudest in since it was last asked
    struct Take { juce::AudioBuffer<float> audio; double sampleRate = 48000.0; int bars = 0; };
    bool takeGet (Take& into);                  // message thread, once stopped: whole bars of it where the rig ran, else as it came
    void setInputLatencyForTests (int samples)  { inLat = samples; }
    void takeInputForTests (const float* l, const float* r, int n) { takeIn (l, r, n, 0); devCount += n; }
    void setInputsForTests (int open)           { inOpen = open; }
    std::vector<juce::int64> takeBarsForTests() const { std::vector<juce::int64> v; for (int k = 0; k < takeBarN.load(); ++k) v.push_back (takeBars[(size_t) k].load()); return v; }

    // ---- the last bars as they were heard: a snapshot takes its sound and its profile from here.
    // The output is kept on a tape that goes round (some twenty seconds), with where the bar lines
    // fell and how much of each lane and return there was.
    struct Heard
    {
        juce::AudioBuffer<float> audio;         // the output: whole bars from a bar line, if the clock was running
        double sampleRate = 48000.0, bpm = 0.0;
        int bars = 0;                           // 0: no bar lines to go by (the last seconds, as they were)
        int most = 4;                           // as many bars as the tape can hold at the tempo it was going (four, unless an outside clock is slower than 60)
        std::array<float, kLanes> laneDb {};    // each lane's level into the mix over those bars (-100: silent or not known)
        std::array<float, 2> retDb {};          // the two returns'
        float mixDb = -100.0f;                  // all of them together: what the master chain was given
        // If asked for: the same bars of each thing the mix is made of, as it went into the mix
        // (kStems of them: the lanes, the two returns, what the drum bus did). Together they are
        // what the master chain was given; the output above is that after the master.
        std::vector<juce::AudioBuffer<float>> stems;
    };
    static constexpr int kStems = kLanes + 2 + 1 + 1;       // (the last: TRANSITION's lead-in and hit, as they go into the mix)
    bool lastHeard (Heard&, int bars = 4, bool stems = false) const;      // message thread. false: there was nothing but silence
    // The sound's state: a number that moves whenever anything a snapshot holds is changed (a knob,
    // a step, an effect, a model, a file), or a lane is muted or soloed. Two moments with the same
    // number are the same rig.
    juce::uint32 stateStamp() const             { return stateStampV.load(); }
    juce::uint32 recGen() const                 { return recGenV.load(); }      // (the hundred and thirty-seventh build) REC wrote a lane's steps: the session to be saved
    juce::uint64 blocksDone() const             { return blockCount.load(); }       // buffers rendered so far
    // The latest whole bars over which the rig held that state: nothing changed in them, nothing was
    // still travelling, and a bar had passed since it last did (for the tails of what went before).
    // Up to `bars` of them, the newest; h.bars says how many. False: none (or they are off the tape).
    bool heldHeard (Heard& h, juce::uint32 stamp, int bars = 4, bool stems = false) const;

    // ---- cue: a clip played to the headphones (outputs 3 and 4), apart from the set. While the
    // clock runs it plays in time: its bars on the rig's bars, at the rig's tempo (so its pitch
    // moves with the tempo's ratio to its own). Stopped, it plays as it was kept. A change of clip
    // fades over 10 ms each way.
    struct CueClip { juce::AudioBuffer<float> audio; int bars = 0; double rate = 0.0; };       // rate: the one it was kept at (0: taken to be the engine's)
    // Message thread. The clip must outlive its use: keep it a second past replacing it (nullptr: silence).
    void setCue (const CueClip* c)              { cueWant = c; }
    // Silence at once, and the audio thread has let go of every clip when this returns (before clips are destroyed).
    void dropCue()                              { const juce::SpinLock::ScopedLockType g (cueLock); cueWant = nullptr; cueNow = nullptr; cueGain = 0.0f; }
    bool hasCueOutput() const                   { return cueOuts.load(); }       // the device has outputs 3 and 4 open
    // PHONES: one pair of outputs, and headphones on it. While a cue plays, the set is on the left
    // ear (both its sides) and the cue on the right; with none playing the set is as it always
    // is. Only what goes to outputs 1 and 2 changes: a recording, the meters and a snapshot's
    // bars are the set itself.
    void setPhones (bool on)                    { phonesOn = on; }
    bool phones() const                         { return phonesOn.load(); }
    bool cueIsHeard() const                     { return cueOuts.load() || phonesOn.load(); }
    void phonesSplit (float* left, float* right, int n);        // this buffer's outputs 1 and 2, in place (the device callback; tests)
    const juce::AudioBuffer<float>& cueBlock() const { return cueBuf; }          // the last buffer's cue (the device callback; tests)

    // ---- the cue's rig (CueRig.h): a second process renders the rig as a recall would leave it, and its sound comes
    // back through shared memory to the headphones in place of a clip. The block is this rig's to write its clock into
    // and read the sound from; nullptr: there is no second rig, and a cue is a clip as it always was. The audio thread
    // never waits on it: frames that are not there in time are silence, and counted.
    void setCueFeed (CueShared* s)              { cueFeed = s; }
    // Message thread: the cue wanted from the second rig (the serial its sound will carry), 0 for none. The one
    // playing fades over 10 ms, and the wanted one comes in when the second rig has it.
    void cueRigWant (int serial)                { cueRigSerial = serial; }
    int cueRigWanted() const                    { return cueRigSerial.load(); }
    bool cueRigHeard() const                    { return cueRigOn.load(); }      // the wanted cue's sound is in the headphones now
    int cueRigGaps() const                      { return cueRigMissed.load(); }  // buffers it was wanted for and not there, since the audio started
    // (the hundred and seventy-sixth build) AUDITION ON THE MAIN PAIR: the cue (the second rig's sound) added to outputs 1 and
    // 2 as it is, both its sides, for a device with one pair of outputs and no wish for PHONES' split. A way of listening,
    // asked for by whoever is listening and theirs to let go: nothing kept says it, and no knob of the mix is moved for it.
    // The set goes on under it. With PHONES lit the split has the cue already, and this adds nothing.
    void setAuditionMain (bool on)              { auditionMain = on; }
    bool auditionOnMain() const                 { return auditionMain.load(); }
    void auditionMix (float* left, float* right, int n);       // this buffer's outputs 1 and 2, in place (the device callback; tests)
    // ---- a rig led by another's clock (the second rig itself): the song position its next buffer starts at and
    // ends at, and the tempo. Called by whoever renders it, before each render, on that thread. Off: its own clock.
    void ledBy (double from, double end, double bpm) { ledFrom = from; ledEnd = end; ledBpm = bpm; ledOn = true; }
    void ledOff()                               { ledOn = false; }
    // ---- a rig that plays with others (LinkSync.h): asked at the top of each buffer, on the audio thread, what to render.
    // fromMs to toMs: when this buffer's stretch of the song is heard, on the clock of Time::getMillisecondCounterHiRes;
    // soundMs: when the first sample handed over is. ppq: where the song is now. on: it is led, from and to those places.
    struct Lead
    {
        struct Now { double nowMs = 0.0, fromMs = 0.0, toMs = 0.0, soundMs = 0.0, ppq = 0.0, bpm = 0.0; bool running = false, starting = false; };
        struct Told { bool on = false, run = false, setsTempo = false; double from = 0.0, end = 0.0, bpm = 0.0, tempo = 0.0; };
        virtual ~Lead() = default;
        virtual Told block (const Now&) noexcept = 0;
        virtual void sound (const float* left, const float* right, int n, double rate) noexcept = 0;      // what the buffer came to
    };
    void setLead (Lead* l)                      { const juce::SpinLock::ScopedLockType g (leadLock); lead = l; }      // (the buffer under way is finished with the old one first)

    // ---- recording: what the audio thread hands on, a buffer at a time. Track 0 is the set (the
    // output), 1 to 11 the lanes, each as it leaves its strip, then the two returns as they go into
    // the mix, then what the drum bus does to the lanes that play through it (their sum as the bus
    // makes it, less their sum as it came: silence while the bus is at rest). Together, what the
    // master chain is given. begin and end bracket each buffer. Nothing in a sink may wait or allocate.
    static constexpr int kRecTracks = 1 + kStems;
    struct RecSink
    {
        virtual ~RecSink() = default;
        virtual void begin (int n) noexcept = 0;
        virtual void track (int index, const float* l, const float* r, int n) noexcept = 0;
        virtual void end (int n) noexcept = 0;
        // More of the same buffer, for a sink that asks for it (a print does, for stems a mastering engineer can use):
        // each lane's two ways into the mix, which are the lane's own buffer by a gain ramped across it (what goes there
        // direct, and what goes through the drum bus); the drum bus as it leaves it; the mix as the master chain is given
        // it (the stems together); and the mix as the master's last stage, the limiter, is given it.
        enum { kBusOut, kMasterIn, kLimiterIn };
        virtual bool wantsMore() const noexcept { return false; }
        virtual bool takesOutputMaster() const noexcept { return false; }      // (the REC key's: its track 0 is the mix after MASTER)
        virtual void lanePaths (int lane, const float* l, const float* r, int n, float directWas, float directNow, float busWas, float busNow) noexcept { juce::ignoreUnused (lane, l, r, n, directWas, directNow, busWas, busNow); }
        virtual void also (int which, const float* l, const float* r, int n) noexcept { juce::ignoreUnused (which, l, r, n); }
    };
    // Message thread. Returns once the audio thread has let go of the sink there was (nullptr: none).
    // (A sink is fed at the rate the engine had when it was given. If the audio starts again at another, the engine lets go of it there and then.)
    void setRecSink (RecSink* s)                { const juce::SpinLock::ScopedLockType g (recLock); recSink = s; recSinkRate = sr; }
    bool hasRecSink() const                     { const juce::SpinLock::ScopedLockType g (recLock); return recSink != nullptr; }
    int masterLatency() const                   { return masterLat.load(); }      // samples the master chain holds the set back
    int masterLatencyBeforeLast() const         { return masterLatBefore.load(); } // and by how many of them before its last stage (the limiter)
    int laneLatency() const                     { return maxLat.load(); }         // samples every lane is held back, to keep them in step
    // How many times the clock has set off, as the audio thread has seen it: after RUN is pressed,
    // the song position is the new run's once this has moved.
    int starts() const                          { return startsV.load(); }
    // A print: every module renders as in a bounce (what it would build on another thread, it builds
    // there and then, so a render is the same every time). Message thread, with the audio stopped.
    void setOffline (bool);
    bool isOffline() const                      { return offline; }

    // ---- inserts: -1 empty, else an index into effects()
    int insertType (int lane, int slot) const   { return insType[(size_t) lane][(size_t) slot]; }
    using SetupState = std::vector<std::pair<juce::String, float>>;
    // setup: the effect's CONFIG as it should be from its first sound (a snapshot's), else as it comes
    // fadeBeats: the effect that was there leaves, and this one arrives, over that long (a recall's
    // GLIDE). 0: over a fiftieth of a second, enough not to click.
    // cells: the eight knobs' values for the new effect (below 0: as the slot's knob stands). They are
    // given to the new effect alone: the one leaving keeps its own to the end.
    void setInsertType (int lane, int slot, int type, bool defaults = true, const SetupState* setup = nullptr, double fadeBeats = 0.0, const float* cells = nullptr);
    // A lane's instrument is about to change in a way that cannot travel: its model or another of
    // CONFIG's settings, a menu, a switch. The one playing carries on exactly as it is and fades out
    // over fadeBeats; a copy of it takes its place, to be changed. Knobs that travel move both.
    void forkVoice (int lane, double fadeBeats);
    // ---- a model's own sound knobs (Rig.h, ModelKnobs)
    // The knobs a lane has now: its usual ones, or its model's own in the eight sound places.
    const KnobDef& laneKnob (int lane, int k) const;

    // ---- the lane EQ: eight bands on every lane, after its inserts. A band is OFF, a BELL, a LOW or HIGH SHELF, a LOW or
    // HIGH CUT (12 dB an octave; two of them for 24) or a NOTCH, at a frequency, with a gain (bell and shelves) and a
    // width (Q). Three of the bands are the panel's LOW, MID and HIGH knobs (bands 1, 4 and 7: a shelf at 200 Hz, a wide
    // bell at 700, a shelf at 2.5 kHz, as the three-knob EQ always was): their gain is the knob's, and is not set here;
    // their kind, frequency and width are. The other five start OFF. Kept in a lane's setup (eq1_type ... eq8_q), so in
    // snapshots, and listed in CONFIG, so on the E16.
    static constexpr int kEqBands = 8;
    enum EqType { eqOff = 0, eqBell, eqLowShelf, eqHighShelf, eqLowCut, eqHighCut, eqNotch, kEqTypes };
    struct EqBand { int type = eqOff; float hz = 1000.0f, db = 0.0f, q = 0.70710678f; };
    static const char* eqTypeName (int type);
    static EqBand eqDefault (int band);
    static int eqKnobOf (int band)              { return band == 0 ? 0 : band == 3 ? 1 : band == 6 ? 2 : -1; }      // LOW, MID, HIGH, or none
    static bool eqHasGain (int type)            { return type == eqBell || type == eqLowShelf || type == eqHighShelf; }
    EqBand eqBand (int lane, int band) const;                   // (a knob band's db: what its knob says now)
    void setEqBand (int lane, int band, EqBand);                // (a knob band's db is left to its knob)
    bool eqIsDefault (int lane) const;                          // (but for the three knobs)
    void eqReset (int lane);
    // What the EQ does at a frequency, dB: for the graph. One band's alone, or (band -1) all of them.
    float eqResponse (int lane, float hz, int band = -1) const;
    // A band's control as CONFIG has it, 0 to 1: kinds along their list, 20 Hz to 20 kHz, -18 to +18 dB, a Q of 0.3 to 12.
    static float eqHzPlace (float hz)           { return juce::jlimit (0.0f, 1.0f, std::log (std::max (1.0f, hz) / 20.0f) / std::log (1000.0f)); }
    static float eqHzOf (float v)               { return 20.0f * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, v)); }
    static float eqQPlace (float q)             { return juce::jlimit (0.0f, 1.0f, std::log (std::max (0.01f, q) / 0.3f) / std::log (40.0f)); }
    static float eqQOf (float v)                { return 0.3f * std::pow (40.0f, juce::jlimit (0.0f, 1.0f, v)); }
    static float eqDbPlace (float db)           { return juce::jlimit (0.0f, 1.0f, (db + 18.0f) / 36.0f); }
    static float eqDbOf (float v)               { return -18.0f + 36.0f * juce::jlimit (0.0f, 1.0f, v); }
    static float eqKnobDb (float v)             { return v < 0.5f ? -24.0f * (1.0f - 2.0f * v) : 9.0f * (2.0f * v - 1.0f); }   // a LOW, MID or HIGH knob's
    static float eqKnobPlace (float db)         { return db < 0.0f ? 0.5f * (1.0f + std::max (-24.0f, db) / 24.0f) : 0.5f + 0.5f * std::min (9.0f, db) / 9.0f; }
    // "eq3_hz" and the like: which band (0 to 7) and which of its four (0 type, 1 hz, 2 gain, 3 q); false: not one of them
    static bool eqId (const juce::String& id, int& band, int& what);
    static juce::String eqIdOf (int band, int what);
    unsigned int lanePlate (int lane) const;        // its model's own faceplate colour (ARGB), or 0: the lane's usual
    // The lane's model may have changed: its knobs reach what that model's knobs are, and are named for them. fresh: a
    // place whose meaning changed starts where that control starts (a model chosen by hand); else every place keeps the
    // value it has (a snapshot or a file is being put back, and brings its own). True if the knobs changed.
    bool remapLane (int lane, bool fresh);
    // (SF-000, the hundred and second build) a SYNTH patch put on a lane's instrument: every sy_ control as it opens, then
    // the patch's, and the panel's knobs where SYNTH is the model and they reach them
    void synthPatch (int lane, SFProcessor& p, int patch);
    // A lane held between two instruments (a stack knob standing between two snapshots whose lane is another model or
    // another sample): the one playing carries on as it is, a copy takes its place to be changed, as forkVoice; but
    // nothing fades by the clock. Both sound, played the same notes, mixed as blendVoice says (how much of the one
    // that arrived, 0 to 1), for as long as the knob stands between them. endHold settles on one of the two: the other
    // goes to nothing over a fiftieth of a second and is let go. holdVoice false: no audio is running, there is nothing
    // to hold (what follows simply changes the lane). A recall's forkVoice on a held lane ends the hold at once.
    bool holdVoice (int lane);
    void blendVoice (int lane, float share);
    void endHold (int lane, bool onTheOneThatArrived);
    bool holding (int lane) const               { return heldLane[(size_t) lane]; }
    bool holdEnding (int lane) const            { return heldLane[(size_t) lane] && this->lane[(size_t) lane].holdEnd.load() != 0; }
    // Message thread, now and then: lets go of the effects and instruments that have finished leaving.
    void tidy()                                 { collectRetired (false); for (int l = 0; l < kLanes; ++l) playsMoved (l); }      // (and the ninth knobs named for PLAYS, whatever turned it)
    // How far a lane's fades have got: 1 when nothing is leaving. stage: 0 to kSlots - 1 an insert, kSlots the instrument.
    float fadeShown (int lane, int stage) const { return this->lane[(size_t) lane].fadeAt[stage].load(); }
    bool isPrepared() const                     { return prepared; }
    int blockSize() const                       { return maxBlock; }              // the largest block it was prepared for
    int leaving() const;                        // instruments and effects still on their way out (or waiting to be let go)

    // ---- what a CONFIG panel, a dropped file or a setup change is aimed at
    struct Target { int kind = 0, lane = 0, slot = 0; };    // kind 0 a lane's instrument, 1 one of its inserts, 2 return A (slot 0) or B (slot 1), 3 the master's drum bus, 4 the master's compressor
    static const KnobDef* masterCompKnob();                // (the master's COMP: the one knob of its compressor that is on the panel)
    // ---- the drum bus (in the master): the lanes its CONFIG names play through it together
    bool laneOnBus (int lane) const             { return busIn[(size_t) lane] != nullptr && busIn[(size_t) lane]->load() > 0.5f; }

    // ---- POCKETS (in the master): each lane's place in the spectrum, and who gives way to whom.
    // What it sees and does, band by band, for the screen (and for AUTO, which places the pockets
    // from what is playing). watch: it looks even with AMOUNT at nought, while the screen shows it.
    void pocketsSeen (Pockets::Seen& s) const   { pockets.seen (s); }
    void watchPockets (bool on)                 { pkWatch = on; }
    bool pocketsWatched() const                 { return pkWatch.load(); }
    Pockets::Set pocketSet (bool shownNow = true) const;        // its knobs as they sound now (or as they are set: where a glide is going)
    const Pockets& pocketsForTests() const      { return pockets; }

    // ---- return B (SPACE) is one of two reverbs: 0 REVERB, 1 CONVOLUTION. Both stay built, so the
    // places a convolution holds are still there when it comes back; only the chosen one runs.
    int spaceModel() const                      { return spaceWant.load(); }
    void setSpaceModel (int model);

    // ---- dropped audio files, for a lane, insert or return whose module takes them. A convolution
    // keeps eight places: the files go to the place its PLACE is on (several fill the next ones).
    // Asked of every audio file the rig is given, before it is read: the path to read it from in
    // its place (the session keeps its own copy of each: see Session::keepSample). Unset: as given.
    std::function<juce::String (const juce::String& path)> keepFile;
    struct FileRef
    {
        int place = 0, type = -1;               // type: the insert effect they were given to
        int how = -1;                           // (Mini-J) the IMPORT choice they were read by (-1: not said)
        juce::StringArray files;
        bool operator== (const FileRef& o) const { return place == o.place && type == o.type && files == o.files; }
    };
    bool acceptsFiles (Target) const;
    bool loadFiles (Target, const juce::StringArray& paths);
    bool loadFile (int lane, const juce::File& f)   { return loadFiles ({ 0, lane, 0 }, juce::StringArray (f.getFullPathName())); }
    juce::String laneFile (int lane) const      { return files[(size_t) lane]; }
    // (the hundred and sixtieth build) the sample a lane's instrument plays now, as it holds it (null: none): never a file read
    std::shared_ptr<const sf::SampleData> laneSample (int lane) const;
    const std::vector<FileRef>& heldFiles (Target) const;
    // A session opening: a return reads them at once, an insert when that effect is next in the slot.
    void setHeldFiles (Target, const std::vector<FileRef>&);
    // An insert's files travel with snapshots. What the effect in a slot holds now (none if it takes
    // none); whether it is this effect holding exactly these; and an effect made ready ahead of
    // time with its files read, so that a recall puts it in without going to the disk.
    std::vector<FileRef> insertFiles (int lane, int slot) const;
    bool insertHolds (int lane, int slot, int type, const std::vector<FileRef>&) const;
    void warmInsert (int lane, int slot, int type, const std::vector<FileRef>&);
    // (Mini-J) A module's room: which reverb SPACE is, its CONFIG, its four knobs and the places given to it. Read to one side
    // (roomStage), and put in whole when it is ready (roomReady: 1), so that what plays goes on in the room it is in.
    struct Room { int model = 0; SetupState setup; std::array<float, 4> knobs { { -1.0f, -1.0f, -1.0f, -1.0f } }; std::vector<FileRef> files; };
    void roomStage (const Room&);
    int roomReady (const Room&, juce::String& why) const;
    void roomTake (const Room&);
    juce::AudioBuffer<float>* spaceTapForTests = nullptr;     // (checks: what SPACE alone gives, a block at a time)
    const SFProcessor& spaceForTests() const { return *space[(size_t) spaceNow]; }
    void expectInsertFiles (int lane, int slot, const std::vector<FileRef>&);    // what the next effect put in that slot is to hold (nothing is read)

    // ---- setup: every parameter of a hosted module that the performance screen does not show
    // group: the box it is drawn in (controls of one group follow one another). ownRow: its box starts a row of its own.
    // section: 0 what the sound is (MODEL and what only that model has, LAYER, the knobs a model's own put away), which
    // changes with the model and is given rows of its own; 1 what is always there; 2 what comes and goes at the foot
    // (a sample's controls, a convolution's bands). A control that brings others or takes them away is before them.
    // grid, cell (the ninety-fourth build): where it stands. A CONFIG page is six grids of four by four, shown two at a
    // time (kCfgGrids, setupPage); cell is 0 to 15, a row at a time. A control has one cell on every page that has it, and
    // nothing else is ever put in a cell that is its own. The EQ's are not in a grid (-1): the screen draws its graph.
    // (the hundred and thirty-ninth build) A lane's CONFIG is four pages, 1 SETUP, 2 SOURCE, 3 SHAPE, 4 MOTION, each eight cells
    // across and four rows down: page, row, col, and w, the cells it takes across (a menu one to three, a row of choices two to
    // four). grid and cell say the same of it in the old way (grid: page * 2 + col / 4; cell: row * 4 + col % 4, its first),
    // for what reads them. seg: its choices side by side as keys (else, a list, a menu). onPanel: on the lane's main panel too
    // (a green dot). inGraph: drawn and dragged in a graph of its page (SYNTH's wave envelope), not a cell of its own.
    struct SetupParam { juce::String id, name, text, group; Kind kind = Kind::Knob; juce::StringArray choices; float value = 0.0f, def = 0.0f; bool ownRow = false; int section = 1; int grid = -1, cell = -1;
                        int page = -1, row = 0, col = 0, w = 1; bool seg = false, onPanel = false, inGraph = false;
                        bool away = false; };      // (away: what SETUP's choices leave out, kept in its place and not drawn)
    // A cell whose control is not on the page now: on the main panel for the time being (onMain), or not this model's or
    // this setting's (a sample's with no sample playing, a band's with BANDS off). Drawn, not turned: its place is kept.
    struct SetupGhost { int grid = 0, cell = 0; juce::String id, name; Kind kind = Kind::Knob; bool onMain = false; };
    static constexpr int kCfgGrids = 12;     // (the hundredth build: a fourth view, only where SAMPLE and KICK FORGE both play on KICK; the hundred and second: up to a sixth, SYNTH having four grids, each view only where it has something)
    // A CONFIG page whole. list: what setupParams gives, the live controls a grid at a time and then the EQ's. title: each
    // grid's name (none: the page has no such grid); says: what stands beside it (the model a MODEL grid is of); rowTag:
    // a word at the left of a row that needs one (MOTION's 1 and 2, a convolution's LOW, MID and HIGH).
    // Lanes: LANE, SOUND | MODEL, LAYER | SAMPLE, MOTION. Effects and returns: EFFECT, TIME | none | BANDS, MOTION.
    struct SetupPage
    {
        std::vector<SetupParam> list;
        std::vector<SetupGhost> ghosts;
        juce::String title[kCfgGrids], says[kCfgGrids], note[kCfgGrids], rowTag[kCfgGrids][4];        // (note: what an empty grid says of itself)
        int unplaced = 0;           // (for the checks: controls that had no cell of their own and were given a free one; none)
        // (the hundred and thirty-ninth build) a lane's: four pages of eight by four. band: a row's section name over the cells it
        // spans; graph: a drawing over cells that is dragged (kind 0: SYNTH's wave envelope, WT and WP; 1: MOTION's NOTE ENVELOPE)
        bool paged = false;
        struct Band { int page = 0, row = 0, col = 0, w = 1; juce::String name; };
        struct Graph { int page = 0, row = 0, col = 0, w = 4, kind = 0; };
        std::vector<Band> bands;
        std::vector<Graph> graphs;
        static constexpr int kPages = 4, kCols = 8, kRows = 4;
        bool hasView (int v) const { return v >= 0 && v < kCfgGrids / 2 && (title[v * 2].isNotEmpty() || title[v * 2 + 1].isNotEmpty()); }
    };
    SetupPage setupPage (Target, int motionAs = -1) const;      // (motionAs: the page as it would be with that MOTION chosen, 0 to 3; -1, the one that is)
    // MOTION: the two modulators every instrument has (the suite's own): a wave, a speed, one of
    // the instrument's knobs to move, and how far. Set in a lane's CONFIG, kept in snapshots.
    static bool isMotionId (const juce::String& id);
    // (the hundred and fifty-ninth build) a MOTION's PATTERN in a setup (isPatternId, patternId: its points as named values),
    // written from a processor and read into one; and set whole, from the editor
    static bool isPatternId (const juce::String& id);
    static juce::String patternId (int k, int point, char what);
    static void patternWrite (const SFProcessor&, SetupState&);
    static void patternRead (SFProcessor&, const SetupState&);
    void setMotionPattern (Target t, int k, const std::vector<sf::MotionPoint>& pts);
    // (the hundred and sixtieth build) which of a lane's four MOTIONs its CONFIG page and editor have chosen (not kept: a view)
    int motionSel (int lane) const          { return lane >= 0 && lane < kLanes ? motSel[(size_t) lane] : 0; }
    void setMotionSel (int lane, int k)     { if (lane >= 0 && lane < kLanes) motSel[(size_t) lane] = juce::jlimit (0, 3, k); }
    std::vector<sf::MotionPoint> motionPattern (Target t, int k) const;
    // What MOTION's RANDOM, DRIFT and STEPS are drawn from, for a place in the rig: a lane, an
    // insert's slot, a return. Always the same there, so a snapshot's random wave is the same
    // wave when it is recalled, after a voice has crossed over, and after the app has been shut.
    static juce::uint32 motionSeedFor (Target t)    { return 1u | (0x9E3779B1u * (juce::uint32) (17 + t.kind * 1000 + t.lane * 10 + t.slot)); }
    SetupState motionOff (Target) const;        // the two of them as they are when never set: a snapshot from before they could be set means this
    // MOTION's TARGET through the builds. A state holds it as a place along the list of what the module's MOTION can move,
    // and that list grows when a module gains a knob: a place kept on a shorter list then falls on something else. So a
    // snapshot is written with the parameter itself beside the place (`m1_to`: its number in the module, less one, over
    // 1024; 0: OFF), which is what is read; and one from before that is told by when it was taken and by which of the
    // lengths the list has had its place falls on. (Before the eighty-fifth build a place was read on whatever the list
    // had become: from the seventy-ninth on, most targets of older snapshots were one to five parameters out.)
    static const std::vector<int>& motionParamsOf (const juce::String& module);
    static float motionTo (const juce::String& module, float place);                            // what is kept beside a place of now
    static float motionPlaceOfTo (const juce::String& module, float to);                        // and its place now
    static float motionPlaceFrom (const juce::String& module, float place, juce::int64 takenMs, int lists); // a place kept with no `to`, as a place of now (lists: the snapshot's own mark of which build's lists it was taken on)
    static void motionWrite (SetupState&, const juce::String& module);                          // a state as it is written: `to` beside each TARGET
    static void motionRead (SetupState&, const juce::String& module, juce::int64 takenMs, int lists);   // and as it is read: each TARGET a place of now
    // (the hundred and twenty-fourth build) A snapshot names what it means: a menu's choice by its name ("DIODE"), a MOTION's
    // TARGET by the control it moves ("sy_sustain"), so that a menu or a list grown or reordered leaves it meaning the same.
    // namedOf: how a value is written; fromName: read back (false: no such choice or control now, nor one it was renamed from)
    static juce::var namedOf (const juce::String& module, const juce::String& id, float v);
    static bool fromName (const juce::String& module, const juce::String& id, const juce::String& name, float& v);
    static juce::String aliasOf (const juce::String& module, const juce::String& id, const juce::String& name);      // (a name it was once called by: what it is called now)
    // The controls the seventy-ninth build added (GRANULAR's own, a sample's slices, loop and starts, the kick FORGE's),
    // each where it changes nothing: a snapshot from before them means this, whatever the lane was left at.
    SetupState newerOff (Target) const;
    SetupState laterOff (Target) const;     // what came after that: the same, for any snapshot that does not name them
    // Whether a lane's state has it on that model (its MODEL or its LAYER MODEL; where the state names neither, the lane as it stands)
    bool setupPlays (Target, const SetupState&, const juce::String& model) const;
    float moduleSays (Target, int what) const;      // a figure the module there reports (sf::Module::meter); 0 where there is none
    bool isCompressor (Target) const;               // the module there is the compressor (an insert's, or the master's)
    float plainPlace (Target, const juce::String& id, float plain) const;  // a control of the module there: the place (0 to 1) of a value in its own units, or -1
    // A menu that has grown by one (BASS's and LEAD's MODEL and LAYER MODEL: WAVETABLE, second to last). A setup keeps a
    // menu's place as how far down the list it is; one kept from before the list grew is told by where it falls, and is
    // given as the same entry of the list as it is now.
    SetupState grown (Target, SetupState) const;
    SetupState sampleOwnOff (Target) const;
    // ---- TRANSITION (Transition.h): a lead-in that ends on a bar line, a hit that starts on it
    Transition trans;
    // (the hundred and fifty-first build) the PBF4's held effects: RISER, IMPACT, TAPE STOP, STUTTER (Punch.h). Held: in on the
    // next sixteenth; let go: cut. RISER rises over 'bars' (the TRANSITION's BARS, as it was when it was pressed)
    Punch punch;
    std::atomic<int> punchBars { 8 };
    void punchHold (int kind, bool held, int bars = 8) { if (kind < 0 || kind >= Punch::kKinds) return; if (held) punchBars = bars; punch.want[(size_t) kind].store (held); }
    bool punchOn (int kind) const               { return kind >= 0 && kind < Punch::kKinds && punch.on[(size_t) kind].load(); }
    bool transLoad (int slot, const juce::File&);       // a file for the lead-in (0) or the hit (1), which then plays it (a file that cannot be read: false, nothing changed)
    juce::String transFile (int slot) const             { return transFiles[(size_t) juce::jlimit (0, 1, slot)]; }
    // FIRE: the lead-in from now to the next line that many bars apart (the one after, if this one is under a beat away), the
    // hit on it. That line, in beats of the song; or -1 with the clock stopped, when the hit plays at once.
    // FINISH, the master's stage before its limiter (Finish.cpp): how much of it, 0 to 1 (0: not there)
    void setFinish (float amount);
    float finish() const;
    const sf::FinishSays* finishSays() const;           // what it says of itself (Registry.h), or null
    SFProcessor* masterStage (const juce::String& module);      // one of the master's stages by its module ("LIMIT"), or null (tools)
    double transFire (int bars);
    // The same, for a line that is given (the arrangement's: a part's own bar line), and with what it plays if that is not what
    // the two slots say (a kind of -1: the slot's; Transition::kOff; or kFile with a file from transAsset).
    double transFireTo (double atPpq, int leadKind = -1, const sf::SampleData* lead = nullptr, int hitKind = -1, const sf::SampleData* hit = nullptr,
                        float leadGain = 1.0f, float hitGain = 1.0f);      // (gains: an arrangement's part's own levels, the hundred and eighteenth build)
    const sf::SampleData* transAsset (const juce::String& path);       // a file read once and held (an arrangement part's own lead-in or hit); nullptr: it cannot be read
    // A control set on a line of the song, made by the audio thread a block or two before the one the line falls in (ARM's
    // mutes and solos: on time whatever the screen's thread is doing). A few at a time: false, there was no room. With the
    // clock stopped they are let go (the session then makes them itself).
    bool setAt (int ctl, float v, double atPpq);
    void unsetAt (int ctl);                     // what is waiting for that control is not made after all
    void clearSetsAt();     // a sample's own controls (GAIN, NORMALISE, PLAY, ENVELOPE) as they open: the same, for a snapshot from before them
    SFProcessor* processorFor (Target) const;
    std::array<int, kLanes> motSel {};
    // (the hundred and twenty-first build) every processor in the rig, with where it is, for the fault watch (message thread)
    struct ProcAt { SFProcessor* proc; juce::String where; };
    std::vector<ProcAt> allProcessors() const;
    // (the hundred and twenty-fifth build) MOTION's RISE and FALL set off again in every processor of the rig: from the next
    // bar line (a snapshot come), or now (PLAY). Any thread: nothing is made.
    void restartMotions (bool now) const;
    juce::String faultSaid;                     // (message thread) the fault watch's last, as SETUP says it (Session::faultWatch)
    // (SF-000) how a change of a lane instrument's parameter reaches a note that is sounding, on the model the lane has
    // now (the suite's Module.h, Reach). Not the lane's instrument's (an effect's, the mix's): LIVE.
    sf::Reach reachOf (int lane, const juce::String& id) const;
    bool laneFollowsKey (int lane) const;       // its KEY FOLLOW, in CONFIG, is on (false: the lane has none, or it is off)
    bool lanePlaysNotes (int lane) const;       // its PLAYS, in CONFIG, is NOTES: its steps' notes are played (the hundred and twelfth build; any thread)
    void playsMoved (int lane);                 // PLAYS turned: the ninth knob is named for what it now is (DECAY, GATE)
    std::vector<SetupParam> setupParams (Target) const;
    // (the hundred and seventy-eighth build) every CONFIG value of a place, whichever MOTION its page shows now: a lane's page
    // lists the chosen MOTION's pair and the chosen one's routes, and the other MOTIONs' are as real, are taught to macro
    // knobs, and have to be named. And one of them by its id, named and grouped as its page would have it.
    std::vector<SetupParam> setupParamsAll (Target) const;
    bool setupParamOf (Target, const juce::String& id, SetupParam& out) const;
    // a MOTION's amount to one of its targets (m2_r3_amt): which MOTION (0 to 3), which route (from 1), and the id of that route's TARGET
    static bool motionRouteAmount (const juce::String& id, int& motion, int& route, juce::String& targetId);
    void setSetup (Target, const juce::String& id, float v);
    SetupState getSetup (Target) const;
    void applySetup (Target, const SetupState&);
    const SetupState& initialSetup (int lane) const { return initSetup[(size_t) lane]; }
    const SetupState& initialSpace (int model) const { return initSpace[(size_t) model]; }     // (Mini-J) each of SPACE's reverbs, as it opens
    // (on its way under GLIDE. What MOTION adds to a knob is not travel: it is left out.)
    bool isGliding (int i) const                { return glideV[(size_t) i].load() > 0.0f && std::abs (baseV[(size_t) i].load() - targetV[(size_t) i].load()) > 1e-4f; }

    // ---- MOTION on the snapshot knobs. A snapshot knob moves many knobs, each by a law of its
    // own: a line through what each of its snapshots says of that knob, and a slope for a knob it
    // is tied to. The session writes those laws down for the audio thread, which swings the
    // snapshot knob in time with the clock and moves what it moves, exactly as a hand turning it
    // would, with nothing waiting on the screen. What the knobs show is what sounds.
    struct KnobLaw
    {
        static constexpr int kNodes = 16;
        static constexpr float kNone = 1.0e9f;          // (that snapshot says nothing of this control)
        struct Row { int ctl = -1; float link = 0.0f; MacroShape shape; std::array<float, kNodes> node {}; };      // (a macro's assignments: a row each, with its own shape)
        int nodes = 0;                                  // how many snapshots it sweeps (0: it is only tied to knobs)
        float centre = -1.0f;                           // where its swing is about, if not where the knob stands (a stack knob while CUE is lit: where it was left)
        std::vector<Row> rows;                          // every control it moves
        // how far the snapshot knob at v has that control from where the base scene has it
        float at (const Row& r, float v) const
        {
            float f = r.shape.push (r.link, v);
            if (nodes >= 2)
            {
                const float p = v * (float) (nodes - 1);
                const int a = std::min (nodes - 2, (int) p);
                const float na = r.node[(size_t) a], nb = r.node[(size_t) a + 1];
                if (na < kNone * 0.5f && nb < kNone * 0.5f) f += na + (nb - na) * (p - (float) a);
            }
            return f;
        }
    };
    struct KnobLaws { std::array<KnobLaw, 16> knob; };
    void setKnobLaws (std::unique_ptr<KnobLaws>);       // message thread. Nothing: no MOTION is on anything
    // (the hundred and sixty-first build) MACRO KNOBS TAUGHT CONFIG. A row: a place's CONFIG value (by parameter index) moved by
    // a macro knob's turn (knob 0..15: where it stands now, MOTION's swing on it included) or by a fixed amount (a macro
    // parked in a bank, where it was left). expect: what must be at the place for it to reach (an insert's effect, SPACE's
    // model; -1: anything). The audio thread adds them up each block and hands each place's to its processor.
    struct CfgRow { int place = -1, param = -1, knob = -1, expect = -1; float amt = 0.0f, fixed = 0.0f; MacroShape shape; };
    // (the hundred and seventieth build) a row for a step's velocity: its place is kVelPlace and the lane, its param the step
    static constexpr int kVelPlace = 100000;
    struct CfgLaws { std::vector<CfgRow> rows; };
    void setCfgLaws (std::unique_ptr<CfgLaws>);         // message thread. Nothing: no macro reaches CONFIG
    static constexpr int kCfgPlaces = kLanes * (1 + kSlots) + 4;
    static constexpr int kExtMax = 1536;                // (SFProcessor::kExtMax: how many values of a place may be tied)
    static int cfgPlace (Target);                       // -1: a place with no CONFIG values to tie
    // The parameter a CONFIG value is at this place now, if a macro knob may be taught it: a value that turns (not a menu or a
    // switch, not a panel knob's own, not a model, a file or a pattern). expect: what must be there for it to reach. -1: none.
    int cfgParam (Target, const juce::String& id, int& expect) const;
    float cfgGet (Target, const juce::String& id) const;            // where it stands (normalised), -1 if it is not there
    float cfgHome (Target, const juce::String& id) const;           // where it starts
    float cfgPush (Target, const juce::String& id) const;           // what the macro knobs add to it now (the checks, the screen)
    static juce::StringArray motionWaves();             // WAVE's choices
    static juce::StringArray motionSpeeds();            // SPEED's: the suite's own rates
    float motionPush (int i) const              { return shownV[(size_t) i].load() - baseV[(size_t) i].load(); }      // how far MOTION has that control from where it stands, now

    // ---- what the screen reads
    std::atomic<float> peakL { -100.0f }, peakR { -100.0f }, gainRed { 0.0f }, lufs { -70.0f };
    std::atomic<bool> clipL { false }, clipR { false }, fault { false };
    std::atomic<double> cpu { 0.0 };
    // A buffer that takes longer to make than it lasts leaves a gap in the sound (a click; many of them, a crackle). Counted
    // since the audio started, with the most a buffer took of its own time lately (it falls back over some seconds), so
    // that a crackle heard can be told from one that is in the sound. The FAULT lamp lights for three seconds after one.
    std::atomic<double> cpuMost { 0.0 };
    std::atomic<int> overCount { 0 };
    std::atomic<int> overOwn { 0 };                          // (in the box) those of them that took so long by the engine's own work, and not by being kept waiting
    std::atomic<juce::uint32> overAt { 0 };
    bool overLately() const                     { return overCount.load() > 0 && juce::Time::getMillisecondCounter() - overAt.load() < 3000; }
    std::array<std::atomic<float>, kLanes> laneDb;           // each lane's level as it reaches the mix (dB, falling)
    double idleFor = 0.0;                                    // (seconds the clock has been stopped: audio thread)
    void idleSaw (std::atomic<float>& a, float db)          { if (idleFor >= kIdleSeconds && db > a.load (std::memory_order_relaxed)) a.store (db, std::memory_order_relaxed); }
    std::array<double, kLanes> laneSq {};                    // sum of squares since the start (tests)
    std::array<float, kLanes> laneMax {};                    // highest sample since the start (tests)
    std::atomic<int> solo { -1 };                            // tests: only this lane reaches the mix
    // tests: where a block's time goes, in seconds summed, while profile is on
    bool profile = false;
    std::array<double, kLanes> profLane {}, profIns {};
    double profCtl = 0.0, profNotes = 0.0, profPre = 0.0;     // (the knobs taken up; the notes gathered; all there is before the first lane)
    // (in the box) the slowest buffer since it was last asked for: how long the engine itself worked on it, and on what (ms)
    struct Slowest { float own = 0.0f, wall = 0.0f; std::array<float, 14> at {}; int faults = 0, switches = 0; };
    juce::SpinLock slowLock; Slowest slowest;
    // (in the box) every buffer that was late, for the log: when, where in the song, on what, and which tracks were crossing from one
    // instrument to another. One thread writes, one reads; more than there is room for between two looks are counted and not kept
    struct Late { double ms = 0.0, beat = 0.0; Slowest was; juce::uint32 crossing = 0; int notes = 0; };
    static constexpr juce::uint32 kLates = 64;
    std::array<Late, kLates> lates {}; std::atomic<juce::uint32> lateIn { 0 }, lateOut { 0 }; std::atomic<int> lateLost { 0 };
    bool takeLate (Late& l)                     { const auto o = lateOut.load (std::memory_order_relaxed); if (o == lateIn.load (std::memory_order_acquire)) return false; l = lates[o % kLates]; lateOut.store (o + 1, std::memory_order_release); return true; }
    juce::uint32 crossNow = 0; int notesNow = 0;             // (audio thread) this buffer's
    Slowest takeSlowest()                       { const juce::SpinLock::ScopedLockType g (slowLock); auto s = slowest; slowest = {}; return s; }
    std::array<double, 14> profNow() const;
    double profRet = 0.0, profMaster = 0.0, profAll = 0.0, profPockets = 0.0;
    double sampleRate() const                   { return sr; }
    // (the hundred and sixty-second build) what the device's callback has asked for, for the audio log: how many times it has
    // started, and the shortest, longest and last buffer it handed over since it last did
    std::atomic<int> devStarts { 0 }, cbMin { 0 }, cbMax { 0 }, cbLast { 0 };
    std::atomic<juce::int64> cbCalls { 0 };
    juce::int64 framesForDevice() const         { return devCount.load(); }       // every frame rendered for the device
    // (the hundred and sixty-third build) A device that runs at another rate than it reports (AirPods Max with their microphone
    // in use: 24,000 frames a second, reported as 48,000). The rate measured for it is kept beside its name and the rate it
    // reported, and is the one the engine is prepared at whenever that device starts reporting that again.
    void followRate (const juce::String& device, double reported, double real);      // (real 0: as reported again)
    double rateFor (const juce::String& device, double reported) const;
    double reportedRate() const                 { return devReported.load(); }
    juce::String deviceName() const             { const juce::SpinLock::ScopedLockType g (realLock); return devName; }
    int latencySamples() const                  { return maxLat.load(); }

    // ---- the audio device
    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const*, int, int, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override;
    // (a unit's, given before any sound is asked for: SecondHand.h)
    std::unique_ptr<SecondHand> second;

private:
    juce::Optional<PositionInfo> getPosition() const override;

    struct Bind
    {
        std::atomic<float>* raw = nullptr;
        juce::RangedAudioParameter* param = nullptr;
        float lo = 0.0f, hi = 1.0f;
        int n = 0;                              // > 0: a menu or switch with n positions
        int pi = -1;                            // which of the module's parameters (two instruments' binds mean the same if this is the same)
    };
    struct InsertInst
    {
        std::unique_ptr<SFProcessor> proc;
        Bind bind[kCells];
        int type = -1, mixCell = -1;
        int lane = -1, slot = -1;                   // where it was made for
        std::vector<FileRef> files;                 // the files it holds (a convolution's places)
        std::atomic<float>* dryRaw = nullptr;       // the effect's own DRY switch, if it has one
        float dryWas = 1.0f, gWas = 1.0f;
        bool soloOn = false;
        InsertInst();
        ~InsertInst();
    };
    struct Biquad
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1[2] = { 0, 0 }, z2[2] = { 0, 0 };
        float tick (float x, int ch) { const float y = b0 * x + z1[ch]; z1[ch] = b1 * x - a1 * y + z2[ch]; z2[ch] = b2 * x - a2 * y; return y; }
    };
    // A lane's instrument: the processor, and what each of the lane's twelve knobs moves in it.
    struct Voice
    {
        std::unique_ptr<SFProcessor> proc;
        // Its knobs' binds: the lane's usual twelve (0), then one set for each model with sound knobs of its own (Rig.h,
        // ModelKnobs). All are made once, when the voice is; `map` says which the knobs reach now, and only that changes
        // afterwards (the message thread sets it as the model changes, the audio thread reads it).
        std::vector<std::array<Bind, kLaneKnobs>> maps;
        std::atomic<int> map { 0 };
        const Bind& bind (int k) const          { return maps[(size_t) map.load (std::memory_order_relaxed)][(size_t) k]; }
        // its pocket's switch (made after the lane's effects), depth and shape, where the instrument has a pocket
        std::atomic<float>* pkPost = nullptr; std::atomic<float>* pkDepth = nullptr; std::atomic<float>* pkShape = nullptr;
        std::atomic<float>* model = nullptr;
        std::atomic<float>* plays = nullptr;       // (the hundred and twelfth build: PLAYS, 0 HITS, 1 NOTES)
        Voice();
        ~Voice();
    };
    static constexpr int kStages = kSlots + 1;      // the three inserts, then the instrument
    // An EQ of eight bands (see eqBand): what is wanted, set by the message thread, and what the audio thread has made of
    // it. Each lane is one; the master's, on the whole mix, is another (the ninety-fifth build: masterEq, lane kLanes to
    // eqBand and the rest).
    struct EqStrip
    {
        std::atomic<int> eqType[kEqBands];
        std::atomic<float> eqHz[kEqBands], eqGain[kEqBands], eqQ[kEqBands];
        Biquad eq[kEqBands];
        float eqDb[kEqBands] = {}, eqHzNow[kEqBands] = {}, eqQNow[kEqBands] = {};
        float eqSet[kEqBands], eqHzSet[kEqBands] = {}, eqQSet[kEqBands] = {};
        int eqTypeSet[kEqBands];
        bool eqLive[kEqBands] = {};
    };
    struct Lane : EqStrip
    {
        // What plays, and what is leaving: at each stage one may be on its way out while another
        // takes its place. Only the message thread changes these; the audio thread reads them and
        // says when a fade is done (fadeDone), and the message thread then lets the old one go.
        std::atomic<Voice*> voice { nullptr }, voiceOut { nullptr };
        std::atomic<InsertInst*> ins[kSlots], out[kSlots];
        std::atomic<juce::uint32> fadeSeq[kStages], fadeDone[kStages];
        std::atomic<uint64_t> fadeDoneAt[kStages];      // the buffer a fade ended in: after it, the one that left is not touched again
        std::atomic<float> fadeBeats[kStages], fadeAt[kStages];
        // audio thread
        juce::uint32 fadeSeen[kStages] = {};
        double fadeStart[kStages] = {}, fadeLen[kStages] = {};
        float fadeG[kStages];
        bool fading[kStages] = {};
        std::atomic<juce::uint32> knobsMoved { 0 };     // the model's knobs are others now (remapLane): the audio thread applies them all
        juce::uint32 knobsSeen = 0;                     // audio thread
        // the instrument held between two by a knob (holdVoice). holdG: how much of the one that arrived (below 0: no hold).
        // holdEnd: 1 settling on the one that arrived, 2 on the one that was playing. holdBack: the audio thread says the
        // one that arrived is at nothing (the fade's number), and the message thread then gives the lane back.
        std::atomic<float> holdG { -1.0f };
        std::atomic<int> holdEnd { 0 };
        std::atomic<juce::uint32> holdBack { 0 };
        bool holdingNow = false;                // audio thread
        float slotG[kSlots];                    // an insert's MUTE, as it stood last block
        Voice* voiceSeen = nullptr;
        LanePlayer player;
        juce::MidiBuffer midi;
        // (the lane EQ: EqStrip, which a lane is)
        float sendWas[2] = { 0, 0 }, dryIs = -1.0f, gainWas = 1.0f, hold = -100.0f;
        bool seqOff = false;                    // audio thread: its sequencer was muted last block
        std::vector<float> dl[2];
        int dlPos = 0;
        std::atomic<int> delay { 0 };
        Pattern shared;                         // under patLock
        bool recSync = false;                               // (STEP REC: the take's steps still to be given to the screen's copy)
        bool stopReq = false;                               // (the hundred and thirty-seventh build) what it sounds let go in this block, once its MIDI is made
        std::atomic<bool> patDirty { true }, patWait { false };    // patWait: taken up at the next bar line
        std::atomic<bool> restrike { false };
        bool inBreak = false;                                       // (audio thread: within an arrangement's BREAK, what it held stopped)                       // (the hundred and fifteenth build: what the pattern holds struck again, next block)
        std::atomic<float> patAfter { 0.0f }; std::atomic<bool> patFresh { false }; double patDue = -1.0e18;      // (not before this bar line: setPattern's afterBeats)
        int insLat = 0;                         // what its inserts delay it by
        float lowZ[2] = { 0.0f, 0.0f }, lowAcc = 0.0f; int lowBin = -1;      // the low end across the bar: its low-pass, and the bin being filled
        float lowEnv = 0.0f;
        Lane();
        ~Lane();
    };

    std::unique_ptr<SFProcessor> makeProc (const char* module, const std::vector<Fixed>& fixed);
    Bind makeBind (SFProcessor&, const KnobDef&, Control* describe);
    static float readBind (const Bind&);
    static void applyBind (const Bind&, float v);
    void advanceControls (double beats, int n);
    static void eqCoefs (int type, double hz, double db, double q, double sr, double c[5]);
    void setEq (EqStrip&, int band, int type, float hz, float db, float q);
    void updateLatency();
    void collectRetired (bool all);

    std::vector<Control> controls;
    mutable std::unique_ptr<Defs> defsMade;
    std::array<Bind, cx::kCount> bind {};
    std::array<std::atomic<float>, cx::kCount> targetV, shownV, glideV;
    std::array<std::atomic<float>, cx::kCount> baseV;         // where each stands or has travelled to, without MOTION's push
    std::array<std::atomic<uint32_t>, cx::kCount> seqV;
    // audio thread
    // cur: where each control stands (travelling under GLIDE). snd: what sounds, which is cur and
    // MOTION's push on it (mOff). Everything the render reads is snd.
    std::array<float, cx::kCount> cur {}, gFrom {}, gTo {}, applied {}, snd {}, mOff {}, curSaid {};
    bool mOn = false;
    double motPpq = 0.0;
    // A step's lock (Sequencer.h), as it plays: what each lane's locked steps add to its knobs now (stepPush, by control;
    // lkOn: any of it is not nought). Per lane: where the push is going from and to, since when and over how long (in
    // beats of the song), and when the step that set it lets go.
    struct LockPlay { std::array<float, cx::kGen> now {}, from {}, to {}; double start = 0.0, len = 0.0, holdEnd = 0.0, lastEnd = -1.0; bool up = false, busy = false; };
    std::array<LockPlay, kLanes> lockPlay;
    std::array<float, cx::kCount> stepPush {};
    bool lkOn = false;
    void stepLocks (double beats);
    struct MotState;
    std::unique_ptr<MotState> motState;
    std::atomic<KnobLaws*> knobLaws { nullptr };
    std::vector<std::pair<KnobLaws*, uint64_t>> retiredLaws;
    void knobMotion (double beats, int n);
    void cfgApply();                                    // (audio thread) the macro knobs' CONFIG rows, added up for this block
    std::atomic<CfgLaws*> cfgLaws { nullptr };
    std::vector<std::pair<CfgLaws*, uint64_t>> retiredCfg;
    CfgLaws* cfgSeen = nullptr;                          // (audio thread) the rows last added up
    bool velPushedAny = false;                           // (audio thread) a lane's steps have something added to their velocities
    std::vector<float> extArr = std::vector<float> ((size_t) kCfgPlaces * (size_t) kExtMax, 0.0f);
    const float* extFor (int place) const               { return place >= 0 && place < kCfgPlaces ? extArr.data() + (size_t) place * (size_t) kExtMax : nullptr; }
    std::array<double, cx::kCount> gStart {}, gLen {};
    std::array<uint32_t, cx::kCount> seen {};
    std::array<bool, cx::kCount> gliding {};

    std::array<Lane, kLanes> lane;
    // ---- the mix (the ninety-fifth build)
    EqStrip masterEq;                                           // the master's EQ: on the whole mix, before GAIN and the master's chain
    std::array<std::atomic<float>, kMixFaders> mixPlace;        // each fader, as its knob stands (kMixUnity: as it comes)
    // (the hundred and forty-eighth build) the faders and MASTER (the last) sent with a glide: where to, over how long; the
    // audio thread's walk there (advanceMix)
    static constexpr int kMixGl = kMixFaders + 1;
    std::array<std::atomic<float>, kMixGl> mixTo, mixLenA;
    std::array<std::atomic<std::uint32_t>, kMixGl> mixSeqA;
    std::array<std::atomic<bool>, kMixGl> mgOnA;
    float mgFrom[kMixGl] {}, mgDest[kMixGl] {}; double mgStart[kMixGl] {}, mgLen[kMixGl] {}; bool mgOn[kMixGl] {}; std::uint32_t mgSeen[kMixGl] {};
    std::atomic<float>& mixPlaceRef (int f)         { return f == kMixFaders ? outPlace : mixPlace[(size_t) f]; }
    void sendMix (int f, float place, double glideBeats);
    void advanceMix (double beats);
    std::atomic<float> outPlace { 1.0f };                       // MASTER, the final output's (1: unity)
    float outGainNow = 1.0f;                                    // (audio thread: where its gain has got to)
    bool liveOut = false;                                       // (audio thread: render is feeding the device, and MASTER applies)
    juce::AudioBuffer<float> postBuf;                           // (the output after MASTER, for the device and the REC key)
    float mixNow[kMixFaders], mixWas[kMixFaders];               // audio thread: its gain on its way, and as the last block left it
    float mixHold[kMixFaders];                                  // audio thread: the returns' and the bus's peaks, held and let fall
    std::atomic<bool> lufsResetAsk { false };
    bool lufsRan = false;
    EqStrip& eqOf (int l)                                       { return l >= kLanes ? masterEq : static_cast<EqStrip&> (lane[(size_t) l]); }
    const EqStrip& eqOf (int l) const                           { return l >= kLanes ? masterEq : static_cast<const EqStrip&> (lane[(size_t) l]); }
    bool eqUpdate (EqStrip&, int knobLane, const float* snd);   // audio thread: the bands brought to what is wanted; is any of them in?
    void eqList (int l, std::vector<SetupParam>& out) const;    // an EQ's bands as CONFIG lists them (l: a lane, or kLanes for the master's)
    std::array<std::array<int, kSlots>, kLanes> insType {};
    std::unique_ptr<SFProcessor> retA;
    std::unique_ptr<SFProcessor> busProc;                    // the drum bus
    std::array<std::atomic<float>*, kLanes> busIn {};        // its CONFIG's LANE switches
    std::array<float, kLanes> busWas {};                     // audio thread: whether each lane was on the bus last block
    std::array<std::unique_ptr<SFProcessor>, kSpaceModels> space;
    std::atomic<int> spaceWant { 0 };
    int spaceNow = 0, spaceHold = 0;                         // audio thread: the one that runs; samples it stays silent after a change
    std::vector<FileRef> spaceFiles;
    std::array<std::array<std::vector<FileRef>, kSlots>, kLanes> insFiles;
    void replayFiles (SFProcessor&, const std::vector<FileRef>&);
    // Message thread: file-holding inserts that were taken out, or made ahead for a snapshot. They
    // keep their places loaded, so they go back in with the right room from the first block.
    std::vector<InsertInst*> parked;
    InsertInst* takeParked (int lane, int slot, int type, const std::vector<FileRef>&);
    void park (InsertInst*);
    static void applySetupTo (SFProcessor&, const std::vector<std::string>& bound, const SetupState&);
    std::vector<std::unique_ptr<SFProcessor>> master;
    std::vector<std::pair<InsertInst*, uint64_t>> retired;
    std::vector<std::pair<Voice*, uint64_t>> retiredVoices;
    int mapOf (int lane, SFProcessor&) const;           // which set of knobs that instrument's model has (0: the lane's usual)
    void bindVoice (int lane, Voice&);                  // every set, made
    static float startOf (const Bind&);                 // where a bound control starts, as its knob's value
    std::array<bool, kLanes> heldLane {};               // message thread: the lanes held between two instruments
    std::array<juce::String, kLanes> heldFile;          // the file each was playing before the one that arrived was given another
    void dropHold (int lane);
    bool fadeStep (Lane&, int stage, double beats, float& g0, float& g1);
    juce::MidiBuffer ghostMidi;
    juce::SpinLock patLock;

    double sr = 48000.0;
    std::unique_ptr<rabbit::Plan> rhPlan = std::make_unique<rabbit::Plan>();
    std::unique_ptr<rabbit::Voice[]> rhVoice = std::make_unique<rabbit::Voice[]>(kLanes);
    juce::AudioBuffer<float> rhTap;
    int maxBlock = 512;
    bool prepared = false;
    juce::AudioBuffer<float> buf, mix, sendA, sendB, work, pre, ghost, busBuf, busDry, transBuf;
    std::array<juce::String, 2> transFiles;
    std::map<juce::String, std::shared_ptr<const sf::SampleData>> transAssets;      // (the message thread's)
    struct SetAt { std::atomic<int> state { 0 }; int ctl = 0; float v = 0.0f; double at = 0.0; };       // (state: 0 free, 1 being written, 2 waiting)
    std::array<SetAt, 32> setsAt;
    std::vector<std::shared_ptr<const sf::SampleData>> transKept;      // (every file a slot has had: the audio thread may still hold one)
    juce::AudioBuffer<float> laneBuf;                        // every lane's strip, side by side (two channels each): POCKETS sees them all before any reaches the mix
    Pockets pockets;
    std::atomic<bool> pkWatch { false };
    std::array<SetupState, kLanes> initSetup;
    std::array<SetupState, kSpaceModels> initSpace;
    std::array<juce::String, kLanes> files;
    std::vector<std::string> boundIds (Target) const;
    static std::vector<int> shownParams (SFProcessor&, const std::vector<std::string>& bound, const std::vector<SetupParam>& listed);     // the instrument's controls the panel or CONFIG shows now
    std::vector<int> motionOrder (Target, SFProcessor&, const std::vector<int>& seen, int keep, juce::StringArray* names = nullptr) const;       // TARGET's choices as CONFIG lists them: the panel's own knobs first
    float dryMixWas = 1.0f, retGainWas[2] = { 1.0f, 1.0f };
    // (the hundred and seventh build) DUB TO SPACE: how much of the DUB return goes on into SPACE, a place 0..1 (in DUB's
    // CONFIG, kept in its setup, so in snapshots with the returns). The audio thread's own, as it last was.
    std::atomic<float> dubToSpace { 0.0f };
    float toSpaceWas = 0.0f;
public:
    static constexpr const char* kToSpaceId = "to_space";
    static float toSpaceGain (float place)      { return place * place; }       // (0 dB at full: what DUB sounds is what SPACE gets)
    float dubToSpacePlace() const               { return dubToSpace.load(); }
private:
    float mixGainWas = 1.0f;            // GAIN, at the last block's end
    std::array<std::atomic<int>, 2> eqWatch { { -1, -1 } };
    std::atomic<int> lowWatch { -1 };
    // GROOVE: the two bars' bins ([which][row][bin]), which is the bar going on, the count of bars finished; each row's own
    // as the audio thread fills a bin; this block's bin and bar for each sample; each lane's notes struck (a ring)
    std::atomic<bool> grooveOn { false };
    // (the bins and the notes on the heap: in place they made an engine 400 KB bigger, too big for the tests' stacks)
    struct GrooveStore
    {
        std::array<std::array<std::array<std::atomic<float>, kGrooveBins>, kGrooveRows>, 2> full {}, low {};
        std::array<std::array<std::atomic<double>, kGrooveHits>, kLanes> hitAt {};
        std::array<std::array<std::atomic<float>, kGrooveHits>, kLanes> hitVel {};
    };
    std::unique_ptr<GrooveStore> gr { std::make_unique<GrooveStore>() };
    std::atomic<int> grCur { 0 };
    std::atomic<juce::uint32> grSeq { 0 };
    std::array<std::atomic<juce::int64>, 2> grBarOf {};
    std::array<std::atomic<double>, 2> grMsOf {};
    std::atomic<double> grPlace { 0.0 };
    struct GrRt { float z[2] = { 0.0f, 0.0f }; int bin = -1, buf = 0; float accF = 0.0f, accL = 0.0f; };
    std::array<GrRt, kGrooveRows> grRt;
    std::vector<int> grBinOf, grBufOf;
    juce::int64 grBarNow = std::numeric_limits<juce::int64>::min();
    bool grTurned = false, grLive = false;
    std::array<std::atomic<juce::uint32>, kLanes> grHitN {};
    void grooveMeasure (int row, const float* a, const float* b, float gain, int n);
    std::array<std::atomic<float>, 2> eqCostDb {};
    std::array<int, 2> eqCostLane { { -1, -1 } }; std::array<double, 2> eqPre {}, eqPost {};
    std::array<std::array<std::atomic<float>, kLowBins>, kLanes> lowBins {};
    std::array<std::atomic<float>, kLowBins> lowPk {};
    int lowPkBin = -1; float lowPkMin = 1.0f;
    void postPocket (int l, juce::AudioBuffer<float>& b2, int n, bool probe);
    std::array<std::atomic<float>, kLanes> bendWant {}; std::array<float, kLanes> bendNow {};      // the pitch wheels: where each is, and where its lane's pitch has come to
    juce::MidiBuffer noMidi;

    // MIDI in and clock out (audio thread, but for the queues' other ends)
    struct NoteEv { juce::uint8 b[3] = { 0, 0, 0 }; double ms = 0.0; int at = -1; };
    static constexpr int kNoteQ = 1024, kClockQ = 512;
    juce::AbstractFifo noteFifo { kNoteQ }, clockFifo { kClockQ };
    std::array<NoteEv, kNoteQ> noteQ;
    std::array<ClockMsg, kClockQ> clockQ;
    juce::SpinLock noteWrite;
    std::array<NoteEv, 128> noteKept;           // came after this block's start: for the next one
    int noteKeptN = 0;
    // FILLS (the hundred and thirty-sixth build)
    static void holdBit (std::atomic<uint32_t>& m, bool on, int who) { if (who < 0 || who >= kHoldOwners) return; if (on) m.fetch_or (1u << who); else m.fetch_and (~(1u << who)); }
    std::atomic<uint32_t> fillRigM { 0 };
    std::array<std::atomic<uint32_t>, kLanes> fillLaneM {};
    std::array<std::array<std::atomic<uint32_t>, kLanes>, 2> throwM {};
    std::array<std::array<float, kLanes>, 2> throwWas {};      // (audio thread) what each lane's throw put in, last block
    juce::AudioBuffer<float> heldBuf[2];                       // the lanes thrown into each return, this block
    void returnGate (int ret, float& gate, bool& frozen) const; // a return's INPUT as it stands (THROW ONLY, its THROW, FREEZE)
    std::array<std::atomic<bool>, kLanes> liveShutA {};
    std::array<std::atomic<double>, kLanes> liveCloseAtA {};
    std::array<std::bitset<128>, kLanes> liveHeld {};          // (audio thread) the notes from outside sounding through a lane
    std::array<bool, kLanes> liveWasOpen {};
    std::atomic<bool> followModeA { false };
    std::atomic<int> followTargetA { -1 };
    std::array<std::atomic<bool>, kLanes> fillNowA {};
    std::atomic<double> arrFillFrom { -1.0e18 }, arrFillTo { -1.0e18 };
    struct FillWin { double from = -1.0e18, to = -1.0e18; bool active (double at) const { return to > at - 1.0e-9; } };
    FillWin rigHold;                                        // (audio thread)
    std::array<FillWin, kLanes> laneHold {};
    bool rigHeldWas = false;
    std::array<bool, kLanes> laneHeldWas {};
    double fillAtWas = -1.0e18; bool fillRunWas = false;    // (the hundred and thirty-seventh build: the song started again, or sent back)
    void fillTick();                                        // each block: the holds, and each lane's window for its player
    // LANE IN (the hundred and thirty-sixth build)
    std::array<std::atomic<int>, kLanes> laneInSrc {};
    std::array<std::atomic<bool>, kLanes> laneInGate {};
    std::array<std::atomic<float>, kLanes> laneInDb {};
    std::array<float, kLanes> laneInEnv {}, laneInGainWas {};
    std::array<int, kLanes> laneInHeld {};                  // (how many keys of the lane are down: each its own count, below)
    std::array<std::array<juce::uint8, 128>, kLanes> laneKeys {};      // (the hundred and thirty-seventh build) each key's notes down
    std::atomic<bool> laneKeysClear { false };              // (the device stopped: no key is down when it starts again)
    void laneInPocket (int l, juce::AudioBuffer<float>& b2, int n);     // LANE IN, through the lane's pocket where it is before its effects
    std::array<float, kLanes> laneBlockPeak {};
    const float* liveL = nullptr; const float* liveR = nullptr;     // (this block's inputs, from the device: or none)
    bool liveFixed = false;
    // STEP REC (audio thread; the hundred and thirty-fourth build)
    std::atomic<int> recStateA { 0 }, recLaneA { -1 }, recDoneA { 0 }, recDoneNotesA { 0 }, recDoneLaneA { -1 };
    struct RecCmd { int kind = 0, lane = -1, take = 0; };       // kind 0 arm, 1 cancel, 2 finish, 3 undo, 4 arm going round
    std::array<RecCmd, 64> recQ;
    juce::AbstractFifo recFifo { 64 };
    juce::SpinLock recQLock;
    void recCmd (RecCmd c)                      { const juce::SpinLock::ScopedLockType g (recQLock); const auto w = recFifo.write (1); if (w.blockSize1 > 0) recQ[(size_t) w.startIndex1] = c; }
    std::atomic<int> recNextTake { 1 }, recTakeA { 0 }, recSaidA { 0 }, recSaidTakeA { 0 }, recSaidN { 0 }, recUndoLaneA { -1 }, recSaidLaneA { -1 };
    void recSay (int said, int take, int ln = -2) { recSaidLaneA.store (ln == -2 ? srec.lane : ln); recSaidA.store (said); recSaidTakeA.store (take); recSaidN.fetch_add (1); }
    struct TakeKept { int take = 0, lane = -1; Pattern before, after; bool liveShutBefore = false; } lastKept;     // (audio thread: the last kept take, to undo)
    std::atomic<double> recStartA { 0.0 }, recEndA { 0.0 }, recHeardA { 0.0 };
    struct Rec
    {
        int state = 0, lane = -1, len = 16, notes = 0, take = 0;
        bool startSet = false, tail = false;              // tail: the take is over, the notes still held in it are let go when they are
        bool liveShutWas = false;                         // (LIVE INPUT as it was when it armed: put back if nothing is kept)
        int64_t start = 0;
        Pattern backup;
        bool loop = false, loopEnd = false, havePass = false;   // (going round: let go, ending at this turn's end; a turn kept)
        int passNotes = 0;
        Pattern lastPass;                                        // (the last turn played into, while going round)
        std::array<double, kMaxSteps> firstAt {};          // (heard, in steps) the first note put on each step of the take
        std::array<int, kMaxSteps> hits {};                 // how many at different times (a ratchet), a chord counted once
        std::array<double, 128> openAt {};                  // a note held: where it began (-1: not held), and its step
        std::array<int, 128> openStep {};
    } srec;
    void recTick (double spb, int n, bool run);             // a press, the take's beginning and end
    void recNote (const juce::uint8* b, double q);          // a note placed at song position q (engine's time)
    void recEnd (bool keep);
    void recNextTurn();                                     // (going round: the turn just over kept if played into, the next begun)
    void recWrite (int lane);                               // the lane's steps, as the take has them, to the screen's copy
    juce::MidiBuffer liveMidi;
    void gatherNotes (int n, double spb);
    static constexpr int kHeardQ = 8192;
    juce::AbstractFifo heardFifo { kHeardQ };
    std::array<HeardNote, kHeardQ> heardQ;
    bool heardLost = false;                     // audio thread: the queue was full
    void pushHeard (const HeardNote&);
    void pushClock (juce::uint8 byte, double dueMs, juce::int64 sample);
    struct ClockIn { double ms = 0.0; juce::uint8 byte = 0; };
    juce::AbstractFifo clockInFifo { kNoteQ };
    std::array<ClockIn, kNoteQ> clockInQ;
    juce::SpinLock clockInWrite;
    std::atomic<bool> followOn { false }, followBeat { false }, locked { false };
    std::atomic<float> followTrim { 0.0f }, followBpm { 0.0f }, waitMs { 0.0f }, outMs { 0.0f }, insideMs { 0.0f };
    std::atomic<int> masterLat { 0 }, masterLatBefore { 0 };
    // The sender's clock as a line through its ticks: each tick's time filtered by a delay-locked
    // loop, so a millisecond of jitter on a tick moves the line by a small part of it.
    struct Follow
    {
        bool have = false;                      // ticks are coming in
        bool rolling = false;                   // the sender's transport runs: its ticks are counted
        bool arm = false, top = false;          // START (top) or CONTINUE came: it rolls from the next tick
        double t0 = 0.0, t1 = 0.0, per = 0.0, lastArr = -1.0e12, bpmSlow = 0.0, bpmSaid = 0.0;
        juce::int64 idx = 0;                    // the tick at t0, counted from START
        int count = 0, big = 0;
    } fol;
    bool followClock (double aheadMs);
    std::atomic<bool> clockOn { false };
    std::atomic<float> clockLead { 0.0f }, lateMs { 0.0f };
    // LANE OUT: as set (any thread), the queue to the sender, and the audio thread's own: what each lane has sent on, the
    // note each key went out as (so a key let go after OCTAVE is turned lets go of the note it struck), MOTION's last CCs
    struct LaneOutSet { std::atomic<int> ch { 0 }, oct { 0 }, velCc { 0 }, m1Cc { 0 }, m2Cc { 0 }; std::atomic<bool> only { false }; };
    std::array<LaneOutSet, kLanes> outSet;
    std::atomic<float> outTrim { 0.0f };
    static constexpr int kOutQ = 4096;
    juce::AbstractFifo outFifo { kOutQ };
    std::array<OutMsg, kOutQ> outQ;
    struct LaneOutRt { int ch = 0; std::array<juce::int8, 128> sent; int ccSent[2] = { -1, -1 }; double ccAt[2] = { -1.0e12, -1.0e12 }; float g = 1.0f; LaneOutRt() { sent.fill (-1); } };
    std::array<LaneOutRt, kLanes> outRt;
    struct OutPend { int at = 0; OutMsg m; };
    std::array<OutPend, 1024> outBlk;           // this block's, all lanes': sent in time order
    int outBlkN = 0;
    void laneOut (int l, const juce::MidiBuffer& midi, bool heard, float m1, float m2, double nowMs);
    std::atomic<int> lateCount { 0 };
    double wallMs = -1.0, virtualMs = 0.0, blockMs = 0.0, prevBlockMs = 0.0, lastDurMs = 0.0, clkPpq = 0.0;
    bool clkWas = false;                // the clock was being sent in the block before this one
    bool wallValid = false;

    std::atomic<bool> running { false }, panicNow { false };
    std::atomic<int> startsV { 0 };
    bool offline = false;
    bool wasRunning = false;
    double ppq = 0.0, gClock = 0.0, blockBpm = 132.0;
    double devBufMs = 0.0;                      // the device's buffer; 0 with no device (a test: the block it renders)
    // RECORD: the take (made room for when it starts), how much of it there is, where it started and where the bar lines
    // fell (in samples the device has played since it started), the inputs open and their loudest
    std::vector<float> takeL, takeR;
    std::atomic<juce::int64> takeLen { 0 }, takeFrom { -1 };
    double takeRate = 48000.0; int takeInLat = 0;          // (the hundred and thirty-seventh build) the rate it is made at, and the way back in then
    std::atomic<bool> takeCut { false };
    std::atomic<bool> takeOn { false }, takeEnded { false };
    static constexpr int kTakeBars = 1024;
    std::array<std::atomic<juce::int64>, kTakeBars> takeBars {};
    std::atomic<int> takeBarN { 0 };
    std::atomic<int> inOpen { 0 }, inLat { 0 };
    std::atomic<float> inPeak { 0.0f };
    std::atomic<juce::int64> devCount { 0 };    // samples rendered for the device (or a test) since it started
    mutable juce::SpinLock realLock;
    juce::String realDevice, devName; double realReported = 0.0, realRate = 0.0;
    std::atomic<double> devReported { 0.0 };
    std::array<std::pair<float, int>, kLanes> grShapeOf { [] { std::array<std::pair<float, int>, kLanes> a; a.fill ({ -1.0f, -1 }); return a; }() };     // (audio thread, the hundred and thirty-third build: the groove shape each lane has, from where and whose)
    void takeIn (const float* l, const float* r, int n, int at);       // audio thread
    int64_t samplesDone = 0;
    std::atomic<double> ppqShown { 0.0 };
    std::atomic<double> ranBefore { 0.0 }; std::atomic<juce::int64> ranSamples { 0 };
    std::atomic<uint64_t> blockCount { 0 };
    std::atomic<int> maxLat { 0 };
    int holdLat = 0;                            // what every lane is held to, whatever is on it
    // The tape: the last sixteen seconds and a little more of the set, whatever the rate (four bars at 60, the slowest). Its length is a power of two.
    static constexpr int kMarks = 64;
    int kTape = 1 << 20;
    std::array<std::vector<float>, 2> tape;
    std::vector<std::array<std::vector<float>, 2>> stemTape;      // the same stretch of each stem, before the master (so the master's delay ahead of the tape above)
    juce::int64 tapePos = 0;                    // audio thread
    std::atomic<juce::int64> tapeEnd { 0 };
    // steady, stamp: of the bar that ended at this line (steady: it was held, see heldHeard)
    struct Mark { juce::int64 sample = 0; int run = 0; std::array<double, kLanes + 2> sq {}; juce::uint32 stamp = 0; bool steady = false; };
    std::array<Mark, kMarks> marks;             // the bar lines, where their sound leaves on the tape
    std::atomic<int> markCount { 0 };
    int runCount = 0;
    std::atomic<juce::uint32> stateStampV { 1 };
    std::atomic<juce::uint32> recGenV { 0 };
    void stateMoved()                           { stateStampV.fetch_add (1); }
    bool heard (Heard&, int bars, bool heldOnly, juce::uint32 stamp, bool stems) const;
    // A stem as it goes into the mix (1 to kStems, as the recorder numbers them): onto its own
    // tape, and to the recorder if one is listening.
    void stemOut (RecSink*, int index, const float* l, const float* r, int n) noexcept;
    // audio thread: whether the bar being played has been held so far
    juce::uint32 stampSeen = 0;
    bool barMoved = true, settling = true, glidingNow = false;
    int movedFor = 0;                           // samples a change still colours (the lanes' hold, the master's)
    std::array<double, 2> retSq {};
    std::atomic<const CueClip*> cueWant { nullptr };
    const CueClip* cueNow = nullptr;            // audio thread
    double cuePos = 0.0;
    float cueGain = 0.0f;
    juce::AudioBuffer<float> cueBuf;
    std::atomic<bool> cueOuts { false }, phonesOn { false };
    float splitGain = 0.0f;                     // audio thread: how far the split is in
    std::atomic<bool> auditionMain { false };
    float auditionGain = 0.0f;                  // audio thread: how far the cue is into the main pair
    juce::SpinLock cueLock;
    void renderCue (int n, bool run, double ppq0, double beats);
    std::atomic<CueShared*> cueFeed { nullptr };
    std::atomic<int> cueRigSerial { 0 }, cueRigMissed { 0 };
    std::atomic<bool> cueRigOn { false };
    float cueRigGain = 0.0f;                    // audio thread: how far the second rig's sound is in
    int cueRigPlaying = 0;                      // audio thread: the serial that gain is of
    int devBlock = 0;                           // the device's buffer in samples (0: none, a test: the block rendered)
    void renderCueRig (CueShared&, int n);
    bool ledOn = false;                         // (the rendering thread's own)
    Lead* lead = nullptr; juce::SpinLock leadLock; bool leadLed = false;
    double ledFrom = 0.0, ledEnd = 0.0, ledBpm = 132.0;
    mutable juce::SpinLock recLock;
    RecSink* recSink = nullptr;
    double recSinkRate = 0.0;
    juce::AudioBuffer<float> recBuf;
    struct Loud;
    std::unique_ptr<Loud> loud;
    float peakHold[2] = { -100.0f, -100.0f };
};
} // namespace sf0
