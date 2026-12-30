#pragma once
// SF-000 session (message thread): what the screens edit. The base scene, the snapshot library,
// the sixteen snapshot knobs and their morph, the armed generators, and the file it is all kept in.
#include "Engine.h"
#include "HandTable.h"
#include "Travel.h"
#include <set>
#include <mutex>
#include <unordered_map>
#include "Profile.h"
#include <functional>

namespace sf0
{
struct Snapshot
{
    struct RabbitState {
        int from=-1;
        std::array<float,10> xy{{0,.5f,0,1,1,1,.375f,.25f,1,1}};
        int pattern=0;
        std::string asset;
        juce::var models;
        bool gate=false;
    };
    std::array<RabbitState,kLanes> rabbitLanes{};
    juce::int64 id = 0;
    juce::String name;
    juce::Time time;
    std::vector<float> values;                              // one per control; below 0 = not stored
    std::array<Pattern, kLanes> patterns;
    std::array<std::array<int, kSlots>, kLanes> inserts {};
    std::array<int, kLanes> gen {};
    // what CONFIG sets: each lane's model and other setup, each insert's, the two returns'
    bool hasSetup = false;
    std::array<Engine::SetupState, kLanes> setup;
    std::array<std::array<Engine::SetupState, kSlots>, kLanes> insSetup;
    std::array<Engine::SetupState, 2> retSetup;
    // the drum bus's CONFIG (its four knobs are among the values). Snapshots from before there was one say nothing: the bus stays as it is.
    bool hasBus = false;
    Engine::SetupState busSetup;
    // the files each insert holds (a convolution's impulse responses). Snapshots from before this was kept say nothing.
    bool hasInsFiles = false;
    std::array<std::array<std::vector<Engine::FileRef>, kSlots>, kLanes> insFiles;
    // What each lane was playing that its own steps do not say: the notes that came in from
    // outside on its channel over the bars before it was taken, as steps (heardOn: some did),
    // and whether the lane's own sequencer was muted then (its steps were not sounding). The
    // notes themselves are kept as they came: [[beat in the loop, length in beats, note, velocity], ...].
    // Snapshots from before this was kept say nothing: a recall gives a lane its own steps, as it always did.
    bool hasPlayed = false;
    std::array<bool, kLanes> heardOn {}, seqMuted {};
    std::array<Pattern, kLanes> heard;
    std::array<juce::var, kLanes> heardNotes;
    // the audio file each lane held (a sample, a phrase); empty: none. Snapshots from before these were kept say nothing.
    bool hasFiles = false;
    std::array<juce::String, kLanes> laneFiles;
    // what it sounded like when it was taken, worked out from the bars kept with it (has: false if
    // nothing was playing, or it was taken before profiles were kept)
    Profile profile;
    // Its name everywhere, for good: this library's own id, then the snapshot's (FORMAT.md).
    juce::String uid;
    // What it was made with: the build, and the print of each lane, effect and return (Engine::defs).
    juce::var made;
    // As it was read from the session file, whole. A snapshot in the library is written back as it
    // was read, so whatever a newer build or another tool put in it is carried, at any depth. Only
    // its name changes here; anything else that comes to change one has to change this too.
    juce::var kept;
};

constexpr int kMorphEnd = cx::kRetMS;      // lanes, returns and the drum bus: what a snapshot knob can reach
constexpr juce::int64 kCleanSlateId = 999;
constexpr juce::int64 kCueNowId = 998;       // (in a cue's rig only: the first rig as it stood when the cue was asked for)
constexpr juce::int64 kInitId = 1000;         // INIT, the rig as it first came up; 1001 to 1005 are the five pushes made from it

// A snapshot knob: 2 to 10 snapshots in sweep order. Turning it moves every knob that differs
// among them, as an offset from the base scene, so knobs stack.
// It can also be tied straight to knobs (LEARN): each link is a knob and how far the full turn
// takes it, in that knob's own travel (-1 to 1). The two add up on a knob that has both.
struct MacroKnob
{
    struct Link { int ctl = -1; float amount = 0.0f; MacroShape shape {}; bool gone() const { return std::abs (amount) < 0.004f && std::abs (shape.from) < 0.004f; } };      // (shape: MacroShape.h. amount: what it adds at its end)
    // (the hundred and sixty-first build) a tie to a CONFIG value: a lane's instrument, one of its inserts, a return, the drum
    // bus or the master's compressor (kind as Engine::Target's), by the lane's name and the value's id, with what has to be
    // there for it to reach (fx: an insert's effect, SPACE's model). Kept as it is told even where nothing here matches it:
    // it waits, and reaches when that is there again.
    // (the hundred and seventieth build) kind kStepVel: a step's velocity, by the lane's name and the step (slot, from 0; id
    // "vel"). Added to the step's own, which the pattern keeps; a step whose velocity comes to nothing is not played.
    struct CfgLink { int kind = 0; juce::String lane; int slot = 0; juce::String fx, id; float amount = 0.0f; MacroShape shape {}; bool gone() const { return std::abs (amount) < 0.004f && std::abs (shape.from) < 0.004f; } };
    static constexpr int kStepVel = 5;
    juce::String name;
    std::vector<juce::int64> snaps;
    std::vector<Link> links;
    std::vector<CfgLink> cfg;
    int ties() const                            { return (int) links.size() + (int) cfg.size(); }     // (the panel's knobs, then CONFIG's)
    bool tied() const                           { return ties() > 0 || linksKept.size() > 0 || cfgKept.size() > 0; }
    float depth = 1.0f;
    // A stack knob's snapshots each say which of the rig's parts they take (a bit each: the lanes
    // in order, then the returns, the drum bus, the master; all of them where this says nothing).
    std::vector<juce::uint32> lanes;
    static constexpr juce::uint32 kAll = 0xffffffffu;
    juce::uint32 lanesAt (size_t i) const       { return i < lanes.size() ? lanes[i] : kAll; }
    // One more key, the one after those: N, its notes. Lit, the knob coming to that snapshot brings what its lanes were
    // playing, as a part of the arrangement with N lit does. It is lit by hand only: where nothing is said, it is out.
    static constexpr juce::uint32 kNotes = 1u << (kLanes + 3), kParts = kNotes - 1u;
    // And one after N: M, its models and samples. Lit, a knob turned toward that snapshot blends each lane it takes from the
    // instrument that is playing to the snapshot's (its model, its sample, the rest of its CONFIG), both sounding, by how far
    // the knob has come: as a recall with GLIDE crosses them over, with the knob for the clock. Out, as where nothing is
    // said: the lanes keep the instruments they have, and the sound knobs alone follow the turn.
    static constexpr juce::uint32 kBlend = 1u << (kLanes + 4);
    juce::uint32 keysAt (size_t i) const        { const auto m = lanesAt (i); return m == kAll ? kParts : (m & (kParts | kNotes | kBlend)); }      // (its parts, its N and its M, as they are kept)
    bool notesAt (size_t i) const               { return (keysAt (i) & kNotes) != 0; }
    bool blendAt (size_t i) const               { return (keysAt (i) & kBlend) != 0; }
    void setLanes (size_t i, juce::uint32 m)    { if (i >= snaps.size()) return; if (lanes.size() <= i) lanes.resize (i + 1, kAll); lanes[i] = m; }
    void add (juce::int64 id, juce::uint32 m = kAll) { if (m != kAll || ! lanes.empty()) { lanes.resize (snaps.size(), kAll); lanes.push_back (m); } snaps.push_back (id); }
    void dropAt (size_t i)                      { if (i >= snaps.size()) return; snaps.erase (snaps.begin() + (long) i); if (i < lanes.size()) lanes.erase (lanes.begin() + (long) i); }
    void swapAt (size_t a, size_t b)            { if (a >= snaps.size() || b >= snaps.size()) return; const auto la = lanesAt (a), lb = lanesAt (b); std::swap (snaps[a], snaps[b]); if (la != lb) { setLanes (a, lb); setLanes (b, la); } }
    void drop (juce::int64 id)                  { for (size_t i = snaps.size(); i-- > 0;) if (snaps[i] == id) dropAt (i); }
    void clearSnaps()                           { snaps.clear(); lanes.clear(); }
    juce::int64 picked = 0;             // a stack knob: the one it was last on (0: none come to yet)
    int going = 0;                      // a stack knob: the way it was last turned (1 up its stack, -1 down, 0 not yet). Not kept in the file
    float sweptAt = 0.0f;               // a stack knob while CUE is lit: where it stood before it was used to choose
    // (the hundred and forty-seventh build) a stack knob's OFF: the sound as it was when the knob last left the bottom of its turn
    // (or, since a recall, when it was next turned). Turned all the way down, the set goes back to it. Not kept in the file.
    std::shared_ptr<const Snapshot> origin;
    // ---- (Mini-J) a stack knob's travel, and what of the rig it reaches. A stack that says nothing of these is as it always was.
    Travel travel;
    enum Between { gates = 1, stepLocks = 2 };      // what else of a step goes with its velocity on the way to a snapshot whose N is lit
    juce::uint32 between = 0;
    enum Reach { rSound = 1, rFilter = 2, rLevel = 4, rSends = 8, rEq = 16, rEffects = 32, rSteps = 64, rInstrument = 128, rAll = 255 };
    juce::uint32 reach = rAll;
    std::vector<int> spared;            // single controls it leaves alone, in order
    bool spares (int ctl) const         { return ! spared.empty() && std::binary_search (spared.begin(), spared.end(), ctl); }
    double at = 0.0; float atSaid = -1.0f;          // where it stands, in full, and the figure the engine was given for that
    juce::uint32 originAt = 0;                      // (Session::changes as it was when OFF was kept and it last moved)
    juce::NamedValueSet more;           // what the file says of it that this build does not know: carried
    juce::Array<juce::var> cfgKept;     // (the same of its CONFIG ties: one whose shape this build cannot read)
    juce::Array<juce::var> linksKept;   // links to knobs this build does not have, as the file had them: carried
};

// A stack made in the web library and brought down by LOAD: a named pile of snapshots, in an
// order (kind "song": parts in a line). The library screen shows one at a time.
struct Stack
{
    juce::String id, name, kind;        // (id: the web library's own for it; one kept here has an id of its own)
    std::vector<juce::int64> snaps;
    std::vector<juce::uint32> lanes;    // the parts of the rig each snapshot takes, in the same order (none: every one takes everything)
    bool here = false;                  // made on the instrument (KEEP, in the designer), not in the web library
    juce::String mark;                  // its line (Session::stackPrint) as the web library and this one last agreed it was. Empty: they never have
    juce::var kept;                     // as the file had it: what this build does not know of it is carried
    juce::uint32 lanesAt (size_t i) const { return i < lanes.size() ? lanes[i] : 0xffffffffu; }
    juce::uint32 keysAt (size_t i) const  { const auto m = lanesAt (i); return m == 0xffffffffu ? MacroKnob::kParts : (m & (MacroKnob::kParts | MacroKnob::kNotes | MacroKnob::kBlend)); }     // (with its N: MacroKnob::kNotes)
};

// A knob kept by itself, off the module: a macro knob (what it is tied to) or a stack knob (its snapshots in order, each
// with its parts), to be put on a place of any module later.
struct KeptKnob
{
    juce::String id;
    bool stack = false;
    juce::var knob;                     // as the session file keeps a knob (its name is in it)
    juce::var more;                     // (the hundred and seventy-fifth build) what else its wrapper held in the file: a tool's notes, its "rev"; carried
    juce::String name() const           { return knob.getProperty ("name", "").toString(); }
};

// A module: the snapshot module's knobs as a set (four macro knobs, ten stack knobs), kept under a name. The rig carries
// one at a time, chosen from those kept here: a set's worth of knobs for each set.
struct Module
{
    juce::String id, name;
    juce::var knobs;                    // sixteen, each as the session file keeps a knob
    juce::var motion;                   // MOTION on its knobs: each of MOTION's controls by its id
    juce::var more;                     // (the hundred and seventy-fifth build) what else its wrapper held in the file: a tool's notes, its "rev"; carried
};

class Session : private juce::Timer
{
public:
    explicit Session (Engine&, bool useDisk = true);
    ~Session() override;

    Engine& engine;

    // Who last moved each control from outside, and when (the millisecond counter): 1 a hand on
    // the controller (the E16), 2 something on another port (a sequencer playing it). The 3D
    // stage's eye goes to the first and not to the second. Written from the MIDI thread.
    std::array<std::atomic<juce::uint32>, cx::kCount> movedAt;
    std::array<std::atomic<juce::uint8>, cx::kCount> movedBy;
    // (the hundred and fifty-sixth build) a pattern's LENGTH changed from a controller (the EF44 held and turned in SEQ): its tag on
    // the stage for a moment, as a knob's
    std::atomic<int> lenLane { -1 };
    std::atomic<juce::uint32> lenAt { 0 };
    void lengthBy (int lane) { lenLane = lane; lenAt = juce::Time::getMillisecondCounter(); }
    void moved (int ctl, int by) { if (ctl >= 0 && ctl < cx::kCount) { movedBy[(size_t) ctl] = (juce::uint8) by; movedAt[(size_t) ctl] = juce::Time::getMillisecondCounter(); } }

    // ---- what the screens show
    int activeLane = 7;
    // (the hundred and fortieth build) Two banks, each its own hand on the rig, neither the other's. The surface's order (its
    // faders, its banks, the lane columns on the screen) is not the lanes' own: RUMBLE stands beside KICK (Wiley, Dec 8: "It
    // might also be helpful to put rumble on lane 2 next to kick, as I often fade them out together."). LEFT holds the
    // surface's first six, KICK RUMBLE CLOSED HAT OPEN HAT CLAP PERC; RIGHT the other five, BASS LEAD CHORD PAD VOICE, and
    // MASTER. A lane keeps its own number everywhere else (its MIDI channel, its place in a snapshot). Each bank has the lane
    // (or MASTER) it is on, its CONFIG page, and whether its EN16 plays PERFORM or that page; every change to what a bank is
    // on is a new revision, so a gesture begun under one is not carried into another. A bank is never given a lane of the
    // other's: that is refused, whoever asks.
    static constexpr int kBanks = 2, kMasterTarget = kLanes, kLeftLanes = 6;
    // the lanes in the surface's order (slot 0 is fader 1), and where a lane stands in it
    static const std::array<int, kLanes>& surfaceOrder()  { return laneOrder(); }     // (the lanes' numbers: Rig.h)
    static int surfaceSlot (int lane)   { for (int k = 0; k < kLanes; ++k) if (surfaceOrder()[(size_t) k] == lane) return k; return -1; }
    // (the hundred and forty-third build) inspect: what the bank's CONFIG panel is open on, its lane's instrument or one of
    // its inserts (MASTER: the mix, the returns, the drum bus or the master's compressor). Its own, beside the lane: an
    // insert looked at does not change what the bank's EN16 plays on PERFORM.
    // (the hundred and sixty-second build) and SEQ, the one state of it the screen's banks and the EN16s both read and change:
    // whether the bank's sixteen are its lane's steps, which sixteen (seqPage), and the step chosen (seqChosen; -1 none). "One
    // authoritative state" (the handoff of Dec 13, 11.4): it was the Grid's own, and the screen could not see it or change it.
    // Personal assignment IDs. Deliberately outside snapshots and arrangements.
    juce::StringPairArray jumboPins;
    struct Bank { int target = 0, page = 0; bool config = false; juce::uint32 revision = 0; Engine::Target inspect; bool seq = false; int seqPage = 0, seqChosen = -1; };
    std::array<Bank, kBanks> banks { { { surfaceOrder()[0], 0, false, 0, { 0, surfaceOrder()[0], 0 } },
                                       { surfaceOrder()[(size_t) kLeftLanes], 0, false, 0, { 0, surfaceOrder()[(size_t) kLeftLanes], 0 } } } };
    // (the hundred and sixty-eighth build) THE RIG's one EQ: the bank it is of, and whether it is up. The screen keeps both; an
    // EF44's press reads them (a lane chosen already, pressed while the EQ is the other bank's: the EQ, and not SEQ)
    int eqBank = 0; bool eqBankUp = false;
    int seqBank = -1;                   // the bank whose step of a lane of notes was touched last: what NOTE and OCTAVE move
    // ---- SEQ, from either hand (the EN16's or the mouse's). A cell is one of the sixteen (row-major); its step is the page's.
    int seqLane (int bank) const;                       // the lane a bank is the steps of (-1: not in SEQ, or not on a lane)
    int seqStepAt (int bank, int cell) const;           // the step under that cell (-1: past LENGTH)
    void seqSet (int bank, bool on);                    // SEQ on or off (off: the bank is its knobs again, never CONFIG)
    bool seqTapAt (int bank, int step, bool erase); // absolute step, also available outside SEQ
    bool seqTap (int bank, int cell, bool twice);       // a tap as it is let go: chooses, lights, or (twice) puts out / unties. False: refused
    bool seqTie (int bank, int fromStep, int cell);     // a step held and a later one pressed: the tie. False: refused
    bool seqTurn (int bank, int cell, float by);        // a turn: chooses the step; a lit one's velocity by that. False: refused
    bool seqPageBy (int bank, int by);                  // the next or the last sixteen. False: there are none
    bool seqLengthBy (int bank, int by);                // LENGTH, 1 to 128. False: no change
    int seqCycle (int f);                               // the PBF4's TAPE STOP (2, NOTE) or STUTTER (3, OCTAVE) tapped: 1 done, 0 not SEQ's, -1 refused
    int seqNoteBank() const;                            // the bank NOTE and OCTAVE go to now (-1: none)
    // the chosen step's fields, by the screen's keys: 0 NOTE (a semitone), 1 OCTAVE, 2 VELOCITY (a twentieth), 3 GATE (a quarter of a
    // step; from a whole step, a step), 4 RATCHET. False: no step chosen, it is dark, the lane plays no notes (NOTE, OCTAVE), refused
    bool seqEdit (int bank, int field, int by);
    static Engine::Target lanePanelOf (int target)  { return target == kMasterTarget ? Engine::Target { Engine::kMixPage, 0, 0 } : Engine::Target { 0, target, 0 }; }
    static bool bankMayInspect (int target, Engine::Target t)
    {
        if (target == kMasterTarget) return t.kind == Engine::kMixPage || t.kind == 2 || t.kind == 3 || t.kind == 4;
        return (t.kind == 0 || t.kind == 1) && t.lane == target && t.slot >= 0 && t.slot < kSlots;
    }
    bool inspectBank (int bank, Engine::Target t)   // false: not of the bank's lane (or MASTER's)
    {
        if (bank < 0 || bank >= kBanks || ! bankMayInspect (banks[(size_t) bank].target, t)) return false;
        auto& b = banks[(size_t) bank];
        if (b.inspect.kind != t.kind || b.inspect.lane != t.lane || b.inspect.slot != t.slot) { b.inspect = t; b.page = 0; ++b.revision; touch(); }
        return true;
    }
    static bool bankMayHold (int bank, int target)
    {
        if (target == kMasterTarget) return bank == 1;
        const int slot = surfaceSlot (target);
        if (slot < 0) return false;
        return bank == 0 ? slot < kLeftLanes : bank == 1 && slot >= kLeftLanes;
    }
    static int bankOf (int target)      { return target == kMasterTarget ? 1 : surfaceSlot (target) < 0 ? -1 : surfaceSlot (target) < kLeftLanes ? 0 : 1; }
    bool selectTarget (int bank, int target)        // false: not this bank's to hold
    {
        if (! bankMayHold (bank, target)) return false;
        auto& b = banks[(size_t) bank];
        if (b.target != target) { b.target = target; b.inspect = lanePanelOf (target); b.page = 0; ++b.revision; touch(); }
        return true;
    }
    void setBankPage (int bank, int page, bool config)
    {
        if (bank < 0 || bank >= kBanks) return;
        auto& b = banks[(size_t) bank];
        if (b.page != page || b.config != config) { b.page = juce::jlimit (0, 63, page); b.config = config; ++b.revision; touch(); }
    }
    void bankMoved (int bank)           { if (bank >= 0 && bank < kBanks) ++banks[(size_t) bank].revision; }
    int selStep = 6;                    // the selected step of the active lane; -1 none
    // ---- a step's LOCK (Sequencer.h, StepLock; the eighty-eighth build). Every step has a switch of three places:
    // OFF (the step plays at the lane's settings; what it learnt is kept), LEARN (the lane goes on playing as it is
    // set, and its knobs show and set what this step plays: a knob turned is written to the step as its difference
    // from where the lane's knob stands), LOCKED (the knobs are the lane's again, and the step plays what it learnt).
    // One step is at LEARN at a time. It ends (the step is then LOCKED) when another step is put there, a snapshot is
    // recalled, another lane is chosen or the pattern is nudged.
    std::atomic<int>& lockLane = engine.teachLane;      // (the engine keeps it: the MIDI thread reads it, and the stage's, which draws the knobs in 3D)
    int lockStep = -1;
    std::array<std::atomic<float>, cx::kGen>& lockDiff = engine.teachDiff;      // the step at LEARN's differences, as the knobs are drawn
    bool lockFull = false;                              // the last knob turned at LEARN found the pattern holding all it can
    enum { lkOff = 0, lkLearn = 1, lkLocked = 2 };
    int stepLock (int lane, int step) const;
    void setStepLock (int lane, int step, int state);
    bool lockTeaches (int ctl) const;                        // a knob of the lane at LEARN, of the kind a step can hold
    float lockShown (int ctl) const;                    // where such a knob stands for the step, or -1
    float handValue (int ctl) const     { const float v = lockShown (ctl); return v >= 0.0f ? v : engine.target (ctl); }     // where a hand finds a knob
    void lockForget (int ctl);                          // the step at LEARN forgets that knob
    void lockClear (int lane, int step);                // a step forgets all it learnt, and its switch is OFF (its note is left)
    void lockDone()                     { if (lockLane.load() >= 0) { lockLane = -1; if (onChange) onChange(); } }
    int page = 0;                       // which 16 steps are shown
    std::array<int, kLanes> genType;    // the armed generator per lane; -1 none

    // ---- what is in front: the module the hands are on. A controller turns to its page and the
    // 3D stage's eye goes to it. A lane in front is the active lane; an insert in front is one of
    // the active lane's three.
    enum { fLane = 0, fInsert, fReturns, fMaster, fSeq, fSnap };
    struct Front
    {
        int kind = fLane, slot = 0;
        bool operator== (const Front& o) const { return kind == o.kind && (kind != fInsert || slot == o.slot); }
        bool operator!= (const Front& o) const { return ! (*this == o); }
    };
    Front front;
    juce::uint32 frontAt = 0;           // when something last came to the front, or the pointer last moved
    int frontBy = 0;                    // what brought it: 0 the mouse, 1 the keyboard, 2 a controller
    int frontCount = 0;                 // (a number that is different after every one of those)
    void bringLane (int lane, int by);  // a lane to the front: it is the active lane
    void bring (Front, int by);         // an insert, the returns, the master, the sequencer strip, the snapshot knobs
    // The stops of the pointer (a controller's wheel; TAB on the keyboard), in order: a lane, then
    // those of its three inserts that have an effect in them, then the next lane and its inserts;
    // after the lanes, the snapshot knobs, the returns, the master, the sequencer strip.
    struct Stop
    {
        int kind = fLane, lane = 0, slot = 0;
        bool operator== (const Stop& o) const { return kind == o.kind && ((kind != fLane && kind != fInsert) || lane == o.lane) && (kind != fInsert || slot == o.slot); }
        bool operator!= (const Stop& o) const { return ! (*this == o); }
    };
    std::vector<Stop> stops() const;
    Stop stopNow() const;               // what is in front, as a stop
    static int stopIndex (const std::vector<Stop>&, Stop);     // where it is among them (an empty insert: its lane's place); -1: nowhere
    void bringStop (Stop, int by);
    juce::String stopName (Stop) const;
    // Which panel of the screen a stop is: the lanes' eleven and the snapshot knobs' in the order
    // the screen has them (0 to 11), the three inserts' (12 to 14), the returns', the master's,
    // the sequencer strip's (15, 16, 17).
    static constexpr int kPlaces = kLanes + 7;
    static int placeOf (Stop);
    // The pointer: where a controller's wheel is, while it is in use. Nothing comes to the front
    // for it: that is for the press that ends it. While it is on a lane or one of a lane's
    // inserts, the insert panels show that lane's.
    bool pointing = false;
    Stop pointAt;
    void point (Stop);
    void pointOff();
    int shownLane() const               { return pointing && (pointAt.kind == fLane || pointAt.kind == fInsert) ? pointAt.lane : activeLane; }

    // ---- CONFIG: the setup panel, and what it is open on. The screen draws it; a controller can
    // open it and turn what is on it. It keeps to what is in front: a lane or an insert brought
    // to the front takes it along, and something that has no CONFIG shuts it.
    Engine::Target cfg;
    bool cfgOpen = false;
    void openConfig (Engine::Target);   // (on what it is already open on: it shuts)
    bool configOfFront (int by);        // open on what is in front, or shut (the returns: A, then B, then shut). False: what is in front has none
    std::vector<Engine::SetupParam> configList() const;     // its controls, in the order the panel has them
    void setConfig (int index, int value7);                 // one of them, from a controller (0 to 127; a list: its share of that; a switch: the upper half is on)
    int cfgE16Page = -1;                // the page of CONFIG the E16 is on (its twelve are the panel's top three rows), or -1: it is not on one
    juce::String cfgTouched;            // the control of CONFIG's a controller last turned (the panel shows its value)
    // ---- POCKETS: the master's page (showing 3). While it is up, a controller's CONFIG pages hold
    // its knobs, twelve to a page: the eleven lanes' HOME and AMOUNT; their WIDTH and CLEAR; their
    // YIELD and SPEED; their HOLD and RETURNS (configList and setConfig then mean these).
    static constexpr int kPocketList = 4 * (kLanes + 1);
    static int pocketControl (int index);       // the control in that place of the list (-1: none)
    static const char* pocketPageName (int page);       // HOME, WIDTH, YIELD, HOLD
    // AUTO: every lane that has been sounding gets its HOME and WIDTH from what it has been
    // playing (see Pockets::place). They travel there over the GLIDE time. How many were placed.
    int pocketsAuto();
    void pocketsReset();                // every lane's pocket back to where the rig starts it (AMOUNT and the rest stay)
    // ---- which screen is up (0 the main one, 1 the library, 2 the macro designer, 3 POCKETS), and the one a
    // controller asks for (-1: none): the screen takes it up
    int showing = 0, wantShowing = -1;
    bool pocketsUp() const              { return wantShowing == 3 || (showing == 3 && wantShowing < 0); }      // POCKETS is up, or has just been asked for
    // The macro designer (showing 2) is where MOTION's knobs are. While it is up, a controller's
    // CONFIG pages hold them: one page, a row for each MOTION (WAVE, SPEED, KNOB, AMOUNT).
    // motionUp: it was asked for from a controller for those knobs, and that is the page the
    // controller is sent to (otherwise it stays on the snapshot knobs, as it did).
    bool macrosUp() const               { return wantShowing == 2 || (showing == 2 && wantShowing < 0); }
    bool motionUp = false;

    // ---- controls
    // A knob or key moved by hand. sounding: the engine already has the value (a controller's knob,
    // set from the MIDI thread the moment it came); only the session's record of it is brought up.
    void userSet (int i, float v, bool sounding = false);
    void selectLane (int lane);         // the active lane, from outside the screen (a controller's page)
    float value (int i) const           { return engine.target (i); }
    // ---- (Mini-J, the hands' offsets) What a hand adds to one of a track's parameters from its encoder. It lies on top of the
    // scene and of what the macros add, so stacks, travels and faders go on moving what is under it and it stays on as much. It is
    // this playing's only: in no snapshot's origin, no file and no module, and gone with another module or a restart.
    void handTurn (int ctl, float by);                      // turned by that much of its travel
    double handTrim (int ctl) const;                        // how much is on it now (0: nothing)
    bool handTrimEases (int ctl) const;                     // it is on its way back to nothing
    void handTrimBack (int ctl);                            // back to nothing, over kTrimBackMs
    void handTrimsOff();                                    // all of them, at once
    int handTrims() const               { return trims; }
    static constexpr double kTrimBackMs = 80.0;
    // What a hand on Mini-J turns: a control of the engine's, or (from kHandCfg on) one of the SAMPLER's three that are in its CONFIG
    // and on no knob of the panel: CUTOFF, RESONANCE and ENV AMOUNT. Every one of these takes either; -1 is nothing.
    static constexpr int kHandCfgs = 3, kHandCfg = cx::kCount, kHandEnd = kHandCfg + kLanes * kHandCfgs;
    static bool isHandCfg (int d)       { return d >= kHandCfg && d < kHandEnd; }
    static const char* handCfgId (int d);                   // the parameter it is
    static Engine::Target handCfgOf (int d) { return { 0, (d - kHandCfg) / kHandCfgs, 0 }; }
    int handDest (int lane, int param) const;               // what one of the eleven (HandTable.h) is on a lane, with the instrument it has now
    int handCell (int lane, int cell) const;                // and one of its bank's sixteen
    juce::String handCellSays (int lane, int cell) const;   // that cell's name
    float handAt (int d) const;                             // where it is to be, everything added
    float handShown (int d) const;                          // where it is
    bool handBipolar (int d) const;
    float handHome (int d) const;                           // where it starts
    juce::String handLabel (int d) const;                   // its own name, as the editor has it
    void handSet (int d, float v);                          // put there, as a knob on the screen puts it (what was added is in it)
    void trimTick();                                        // (its timer's; and a check's)
    double trimClockForTests = -1.0;                        // (milliseconds; below 0: the machine's own)

    // ---- snapshots
    std::vector<Snapshot> library;
    std::array<MacroKnob, 16> knobs;
    juce::int64 baseId = 0;             // the snapshot last recalled or taken
    juce::String lastTakenAt { "NONE YET" };
    int takes = 0;                      // snapshots taken since the session opened (the key, S, the E16's 13 and 16 together): the screen says each one
    juce::String takenName;             // ... and the last one's name
    // The bars a snapshot was taken over, kept beside the session as a small compressed clip.
    juce::File clipFile (juce::int64 id) const;
    // The lanes of a snapshot's bars, kept beside its clip: each thing the mix was made of (a lane
    // by its slug, the returns "dub" and "space", "bus": what the drum bus did), as it went into
    // the mix. Only those that sounded are there. only: those RECALL's scope takes (nullptr: all).
    juce::File stemsFile (juce::int64 id) const;
    struct Stems { double rate = 0.0; int bars = 0; std::vector<std::pair<juce::String, juce::AudioBuffer<float>>> parts; };
    struct Scope;
    bool readStems (juce::int64 id, Stems&, const Scope* only = nullptr) const;
    static juce::String stemKey (int index);        // 0 .. Engine::kStems - 1
    static juce::String madeBy();                   // this build: its version and the commit it is built from
    static juce::String hashOf (const juce::String& text);       // a text's SHA-256, in hex
    static juce::String hashOf (const void* data, size_t bytes);
    // The same bars without loss, kept beside those for the library to be studied from (the instrument itself plays the
    // Ogg): the output ("mix") and each stem that sounded, each a FLAC file of 24 bits, in one file. A part that ran over
    // full scale was written quieter by a power of two, and says by how much; read back, it is as it was.
    juce::File losslessFile (juce::int64 id) const;
    struct Lossless { double rate = 0.0; int bars = 0, bits = 0; std::vector<std::pair<juce::String, juce::AudioBuffer<float>>> parts; std::vector<float> gains; };
    static bool readLossless (const juce::File&, Lossless&);
    static void writeLossless (const juce::File&, const juce::AudioBuffer<float>& mix, const std::vector<juce::AudioBuffer<float>>* stems, double rate, int bars);
    bool keepLossless = true;           // (whether a snapshot taken keeps them: the tests of other things turn it off)
    // ---- the log: what is done with the chips, a line for each thing done, for the library to learn from (FORMAT.md, The
    // log). A chip heard, recalled, taken, put in a pile or taken out of one, a part of the arrangement reached, the clock
    // started or stopped. Written beside the session (log/<year>-<month>.jsonl) by a thread of its own and sent by ONLINE;
    // nothing here reads it. What ONLINE or a LOAD does to the library is not the player's, and is not logged.
    void logAction (const char* what, juce::int64 chip = 0, const juce::NamedValueSet& more = {});
    void idleWatch();                           // (the idle watch: see Session.cpp)
    // (the hundred and twenty-first build) THE FAULT WATCH: a processor reset by the guard (NaN, or held at its ceiling) is
    // logged ("fault": where, which, how many times) and FAULT lit for ten seconds from it
    void faultWatch();
    bool faultLit() const                       { return juce::Time::getMillisecondCounter() < faultUntil; }
    std::map<const void*, int> faultsSeen, clampsSeen;
    juce::uint32 faultUntil = 0;
    juce::String idleSaid;                      // the last thing heard with the clock stopped 20 s, as INFO says it (empty: none)
    juce::File logDir() const;
    void waitForLog();                  // until what was logged is on the disk (tests; quitting)
    juce::StringArray logTail;          // (the last lines logged, the newest last: the checks read them)
    int logQuiet = 0;                   // (above 0: what is done now is not the player's own, or is one step of something already logged)
    struct Quiet { Session& s; explicit Quiet (Session& x) : s (x) { ++s.logQuiet; } ~Quiet() { --s.logQuiet; } };
    juce::String uidOf (juce::int64 id) const;      // a chip's name everywhere ("": none, or it has none)
    void waitForClips();                // until the clips being written are on the disk (tests; quitting)
    // ---- finding snapshots by their sound (those that have one kept)
    // The map: four rows of energy (0 calm .. 3 peak) by four columns of brightness (0 dark .. 3 bright).
    static int energyRow (const Profile& p)  { return juce::jlimit (0, 3, (int) (p.energy * 4.0f)); }
    static int brightCol (const Profile& p)  { return juce::jlimit (0, 3, (int) (p.bright * 4.0f)); }
    std::vector<juce::int64> mapCell (int row, int col) const;          // the snapshots in that square, calmest first
    std::vector<juce::int64> recent (int most) const;                   // newest first
    enum class Fit { like, more, less };
    // like: nearest in sound first. more, less: a step up or down in energy from it, nearest step
    // first, keeping to the ones nearest it in colour when there are more than fit.
    std::vector<juce::int64> fitting (const Profile& now, Fit, int most) const;
    const Profile& heardNow();          // what is playing, profiled (worked out again at most every second and a half)

    // Cue: a snapshot's clip in the headphones, apart from the set (0, or one with no clip: silence).
    // The rig itself is not touched.
    bool cue (juce::int64 id);          // false: that snapshot has no sound kept
    // The cue of that snapshot is to be only what this scope takes of it: its lanes, the returns,
    // the drum bus (from its stems; a scope that takes all of them is the clip itself, as it was
    // heard through the master). If it is playing, it changes now. id 0: every cue is whole again.
    // notes: whether the recall this cue stands for would bring the snapshot's notes (a stack knob's N, a part's N).
    // -1: as NOTES is set. It matters only to a cue that is the rig (below); a clip has the notes it was taken with.
    void cueWith (juce::int64 id, const Scope&, int notes = -1);
    juce::int64 cueing() const          { return cueId; }
    // ---- a cue that is the rig (CueRig.h): a second rig, in a process of its own, is made what this one is now and
    // then given the recall the cue stands for, and its sound is what plays in the headphones.
    // Set by whoever runs one. play: that snapshot, with the parts of the rig (as a stack's keys: lanes, R, B, K) and
    // the notes its recall would take; false: there is no second rig now, and the cue is the snapshot's clip as it
    // always was. stop: none is wanted.
    std::function<bool (juce::int64 id, juce::uint32 lanes, bool notes)> cueRigPlay;
    std::function<void()> cueRigStop;
    bool cueIsRig() const               { return cueByRig; }        // the cue playing is the second rig's
    // What a second rig needs to be this one: all the file holds as it stands, but of the library only two
    // snapshots, the rig as it is now with what every lane is playing (kCueNowId), and the one to be heard.
    juce::var cueState (juce::int64 target);
    // The second rig's own side: made what `state` says, given what every lane was playing, and then the recall.
    void cueRigTake (const juce::var& state, juce::int64 target, juce::uint32 lanes, bool notes);
    // A second rig has no folders of its own to settle: it reads the samples where the first one's library is.
    static void placeForRig (const juce::File& libraryDir);
    juce::uint32 changes = 0;           // counts up with everything that changes what the file would hold
    // The snapshot a stack knob last came to with CUE lit that has no sound kept with it (taken with the clock stopped,
    // or one of the rig's own): there is nothing of it to play in the headphones. 0: none, or the last one had its sound.
    juce::int64 cueLacked = 0;
    // The parts of the rig the snapshot in the headphones is narrowed to (nullptr: it is not narrowed, or that one is not it)
    const Scope* cueNarrowed (juce::int64 id) const;
    void turnSnapKnob (int k, float v);
    // ---- (Mini-J) A STACK'S TRAVEL (Travel.h): the knob turned by itself, over bars or over time played. Its place is worked
    // out from the song each time and the set is brought there as a hand would bring it. Message thread; the audio thread has
    // no part in it but to count.
    double stackAt (int k) const;                           // where a stack knob stands, in full
    void travelSet (int k, const Travel&);                  // (an edit, kept with the module)
    void travelStart (int k); void travelStop (int k);
    bool travels (int k) const                              { return k >= 0 && k < 16 && runs[(size_t) k].state == TravelRun::going; }
    int  travelState (int k) const                          { return runs[(size_t) juce::jlimit (0, 15, k)].state; }
    // The latch (Mini-J: an encoder pressed and turned a click). Whether a stack has a journey to be latched or let go of; and the
    // one or the other done: what it is now (TravelRun::manual, returning or itself)
    bool travelTakes (int k) const;
    int  travelLatch (int k);
    int  travelOwn (int k) const                            { return runs[(size_t) juce::jlimit (0, 15, k)].own; }
    bool travelTimerRuns() const                            { return travelTimer.isTimerRunning(); }
    double travelLeft (int k) const;                        // of the leg it is on, in its own unit
    void travelTick();                                      // a hundred times a second while any is under way
    void stackReach (int k, juce::uint32 reach); void stackBetween (int k, juce::uint32 what);
    static juce::uint32 reachOf (int ctl);                  // which of MacroKnob::Reach a lane's control is (0: no lane's)
    // The module's stacks TOGETHER: each adds what it does to the ground under all of them, so where they all stand is what is
    // heard, whichever moved last or how. Otherwise, as ever, a stack draws the set toward its own snapshots from wherever it is.
    bool stacksTogether = false;
    void setStacksTogether (bool);
    int  ownerOf (int lane, juce::uint32 reach) const;      // (together: a lane's steps, effects, EQ bands and instrument are one stack's, the first that reaches them)
    // ---- The snapshot module's sixteen knobs are of two kinds, by where they are.
    // Knobs 1 to 4 are MACRO knobs: each is tied to knobs of the rig (LEARN) and turns them.
    // Knobs 5 to 12, 14 and 15 are STACK knobs: each holds an ordered list of snapshots, one at each of even
    // steps along its turn (one alone: at the top). How a stack knob is played is CUE's to say:
    //  - CUE out: a turn morphs the set itself, from wherever it is toward the next snapshot in
    //    the direction of the turn, by as much of the way as the knob has gone of its way there;
    //    at that snapshot's place the set is that snapshot, and the turn goes on to the next. It
    //    never jumps: it starts from what is playing. A press goes all the way to the nearest.
    //  - CUE lit: a turn goes through the stack in the headphones and the set is not touched;
    //    a press morphs the set to the one the knob is on, over the GLIDE time.
    // Each snapshot of a stack takes only the parts of the rig its own lanes say.
    static constexpr int kMacroKnobs = 4;
    static constexpr int kStackKnobs = 10;
    // 13 and 16 are no knob of the module: on the E16 they are two of the four corners every page has (13 the lane
    // wheel, 16 OPEN), and a stack knob there would need its press for itself. So: 1 to 4 macro, 5 to 12 and 14, 15 stack.
    static bool isCorner (int k)        { return k == 12 || k == 15; }
    static bool isMacro (int k)         { return k >= 0 && k < kMacroKnobs; }
    static bool isStack (int k)         { return k >= kMacroKnobs && k < 16 && ! isCorner (k); }
    // ---- (the hundred and fifty-first build) each macro knob's BANK: up to four macros on each of the PBF4's faders. "per
    // fader macro bank so i can mix and match. and i'd make it so that if a fader is up and the button is pressed, it switches
    // immediately to the new macro at the fader position." knobs[f] is the macro up; the others are parked at zero (the
    // hundred and fifty-third build: switched away from, a macro goes to zero; 'at' is kept in the file, and is 0). Kept in the set and in each module, as the
    // macro knob's "bank" (FORMAT.md).
    static constexpr int kBankSlots = 4;          // ("4 per fader is enough": sixteen in all)
    struct Parked { MacroKnob knob; float at = 0.0f; };
    std::array<std::array<Parked, kBankSlots>, kMacroKnobs> bank;
    std::array<int, kMacroKnobs> bankUp {};
    bool slotHolds (int f, int s) const;                    // something in it: a name or a tie
    const MacroKnob& slotKnob (int f, int s) const          { return s == bankUp[(size_t) f] ? knobs[(size_t) f] : bank[(size_t) f][(size_t) s].knob; }
    float slotAt (int f, int s) const;                      // where it stands (the one up: where its fader is)
    int  slotsHeld (int f) const;                           // how many hold something
    // The next macro that holds something, up on that fader at once at the fader's place (the one that was up stays
    // where it was left). Its slot, or -1: no other holds anything (or the fader is being taught).
    int  macroNext (int f);
    // That slot up, whether it holds anything or not (the screen: an empty one to tie knobs to). False: no such, or taught now.
    bool macroToSlot (int f, int s);
    juce::var knobVarAt (int k) const;                      // a knob as the file keeps it, with its bank if it is a macro knob that has one
    bool banksFromMore (bool atRest);                       // the banks out of the macro knobs as the file had them (atRest: all at 0). True: a parked one adds something
    bool stackCue = false;
    void setStackCue (bool on);
    // ---- (the hundred and forty-sixth build) THE CUE STACK and TAKE CUE (the spec's 9.3).
    // The snapshot module's prepared CUE STACK: one stack knob's snapshots, copied as they were when it was prepared (each
    // with its lanes and its N), so a knob rearranged later does not move a set that is running. PREVIOUS and NEXT stand on
    // the one before or after (clamped at the ends) and play it in the headphones; nothing is recalled.
    // The READY cue is the snapshot last asked for in the headphones from anywhere (PREVIOUS or NEXT, a stack knob turned
    // with CUE lit, the library), with the lanes and notes its recall would take; the headphones stopped: none.
    // TAKE CUE: the ready cue recalled, its lanes and notes as they were asked for, over the GLIDE time as it is when TAKE is
    // pressed: on the next bar line while the clock runs (shown, and a second TAKE before it gives it up), at once while it is
    // stopped. A pending TAKE keeps what it was given whatever is cued after; STOP, a session loaded and a module loaded give
    // it up. While NOTE REC holds a lane, a TAKE that would bring notes to it is refused (FINISH OR CANCEL FIRST).
    struct CueEntry { juce::int64 id = 0; juce::uint32 lanes = kAllLanes; bool notes = false; };
    std::vector<CueEntry> cueStack;
    int cueCursor = -1, cueStackKnob = -1;
    juce::String cueStackName;                              // (where it was copied from: the knob's name when it was prepared)
    bool prepareCueStack (int k, bool told = true);         // from that stack knob (false: it holds nothing). told: an edit, saved
    bool prepareCueStackNext (bool told = true);            // from the next stack knob after this one's that holds anything
    bool cueStep (int by);                                  // PREVIOUS (-1), NEXT (+1): false at an end or with none prepared
    const Snapshot* cueStackAt (int i) const;               // the snapshot at that place of the stack, if it is still here
    struct ReadyCue { juce::int64 id = 0; juce::uint32 lanes = kAllLanes; bool notes = false; };
    ReadyCue readyCue;
    bool cueReady() const                                   { return readyCue.id != 0 && findSnap (readyCue.id) != nullptr; }
    enum TakeSaid { tkNone = 0, tkTaken, tkQueued, tkGivenUp, tkNothingReady, tkRecording };
    int takeCue();                                          // what came of it (TakeSaid)
    void cancelTake();
    struct PendingTake { juce::int64 id = 0; juce::uint32 lanes = kAllLanes; bool notes = false; double glide = 0.0, at = -1.0; };
    PendingTake pendingTake;                                // id 0: none
    bool takePending() const                                { return pendingTake.id != 0; }
    int takeSaid = tkNone; juce::uint32 takeSaidAt = 0;     // (the last thing TAKE CUE said, and when, for the screen)
    void takeTick();                                        // (the timer: a pending TAKE made inside the beat before its line)
    void takeTickNow (bool now);
    static constexpr juce::uint32 kAllLanes = (1u << (kLanes + 3)) - 1u;
    // (a stack's snapshot has one key more than the parts of the rig: N, whether it brings its notes. kAllKeys: all of them as kept)
    // Which lists of models, and which knobs of theirs, a snapshot is written on ("lists" in it; absent: 1, every build
    // before the seventy-ninth). Session.cpp, fromListsBefore.
    static constexpr int kListsNow = 10;      // (10: menus and MOTION's TARGETS by name, the hundred and twenty-fourth build: Engine::namedOf. 9: a lane MOTION read on the list of controls it was taken on, the hundred and twenty-third build: Engine::motionRead. 8: every insert has MIX in its seventh place and LEVEL, where it has one, in its eighth, the hundred and sixth build. 3: the PERC lane has SAMPLE after its objects. 4: WAVETABLE has POSITION and TWIST in the first two places of BASS, LEAD, CHORD and PAD. 5: TABLE SAMPLE's LEVELS has two choices where FROM SAMPLE had three. 6: SYNTH is last on every lane's list of models, and KICK FORGE after it on every lane but KICK, the hundred and second build. 7: every lane is one instrument, SAMPLE, SYNTH and KICK FORGE its only models, the hundred and third)
    static constexpr juce::uint32 kNotesKey = MacroKnob::kNotes, kBlendKey = MacroKnob::kBlend, kAllKeys = kAllLanes | kNotesKey | kBlendKey;
    static Scope scopeOf (juce::uint32 lanes);
    static int mixCellOf (int type);                        // an effect's MIX among its eight knobs, or -1 (effects(): Rig.h)
    static juce::uint32 lanesOf (const Scope&);
    struct Held { const Snapshot* s = nullptr; juce::int64 id = 0; juce::uint32 lanes = kAllLanes; bool notes = false, blend = false; };       // (notes: its N is lit. blend: its M)
    std::vector<Held> held (int k) const;                   // a knob's snapshots that are here, in order, each with its lanes
    // (the hundred and forty-seventh build) a stack knob's snapshots stand above the bottom of its turn, which is OFF: the
    // first at 1/n, the last at the top (Wiley, Dec 9: "turning it all the way counterclockwise essentially turns it off")
    static float placeOf (int i, int n)  { return n <= 1 ? 1.0f : (float) (i + 1) / (float) n; }
    static constexpr float kKnobOff = 0.6f / 127.0f;        // (the bottom of a turn, to within a click of a controller's pot)
    mutable std::array<bool, 16> glideSent {};             // (which knobs a glide under way was sent by: knobGliding)
    bool knobGliding (int k) const;                         // what that snapshot knob moves is still gliding to where it was sent
    void takeFromGlide (int k);                             // (a hand on it: what it moves is where it was going, at once)
    int nearest (int k, float v) const;                     // the index (in held) of the snapshot nearest that place of the knob; -1: none
    juce::int64 pickAt (int k) const;                       // the snapshot a stack knob stands on (0: it holds none)
    void sweepKnob (int k, double from, double to);           // CUE out: the set, morphed as that turn of the knob has it
    // A snapshot's notes into the lanes it takes, as a recall with its notes brings them: what each lane was playing into its
    // sequencer (on the next bar line while the clock runs), its generator and that generator's knobs, its sequencer's mute.
    // A stack knob that comes to a snapshot whose N is lit does this; its sound has come with the turn.
    void bringNotes (const Snapshot&, const Scope&);
    // Where a stack knob stands among its snapshots, for the screen to say while it is turned: the one it is going toward
    // (the way it was last turned), the one behind it, how far it is from that one to this (0 to 1), and whether it
    // stands on one (within a click of a controller's knob). to < 0: it holds none.
    // (at: the knob's own place, 0 to 127, a figure for each click of the E16's knob and the same whichever way the knob came:
    // the figure to come back to. count: how many snapshots the knob holds, each at placeOf (i, count) of the turn.)
    struct StackWay { int from = -1, to = -1, on = -1; float part = 0.0f; juce::String fromName, toName; bool notes = false; int at = 0, count = 0; };
    StackWay stackWay (int k, float v) const;
    // A press. Knob 4 (the top right of the module, here and on the E16): CUE, on or off.
    // A stack knob: the set goes to the snapshot the knob is nearest (the parts of the rig that
    // snapshot takes), over the GLIDE time; the knob stands on its place. A macro knob (1 to 3):
    // the nearer end of its turn is kept (past half way, what it has pushed is where those knobs
    // now stand), and the knob goes home.
    static constexpr int kCueKnob = 3;
    void pressSnapKnob (int k);
    // What a stack knob holds, changed by hand (the designer): a snapshot added (with the lanes it takes), one taken out,
    // two exchanged, one's lanes set. Nothing sounds different for it: the set moves when the knob is turned or pressed.
    static constexpr int kStackMost = 128;
    bool stackAdd (int k, juce::int64 id, juce::uint32 lanes = kAllLanes);
    void stackDrop (int k, int index);
    void stackSwap (int k, int a, int b);
    void stackMove (int k, int from, int to);       // one of its snapshots to another place among them, its parts with it
    bool stackInsert (int k, int at, juce::int64 id, juce::uint32 lanes = kAllLanes);       // as stackAdd, at that place
    void stackLanes (int k, int index, juce::uint32 lanes);
    void stackSettle (int k, juce::int64 on);
    void stacksLeft (int but);
    std::vector<float> knobsBroughtOver (const std::array<MacroKnob, 16>& read, const std::array<bool, 16>& stepped, bool twoKinds = false);
    void knobClear (int k, bool told = true);               // the knob holds nothing (a macro: what it pushed is let go of). told: the web library is to hear of it
    // Knobs a session from before the two kinds had that found no slot of their kind (more than four macros, more than
    // twelve stacks): kept as the file had them, for ONLINE to send to the library as modules off the chassis.
    juce::Array<juce::var> knobsAside;
    juce::var asideBody (int i, bool& whole) const;         // one of them as the library takes a module (whole: every snapshot of it has a uid)
    // Modules of the web library's chassis whose knob was emptied here: each by its id there and the knob it was on, for
    // ONLINE to take off the chassis there (it stays in the library).
    juce::Array<juce::var> knobsUnseated;
    static bool moduleFits (int k, const juce::var& module);    // a module of the chassis is of the kind that knob takes
    bool knobLive (int k) const;        // it does something: two snapshots or more, or a knob it is tied to
    // MOTION (the engine's three: cx::mot): which of them are on that knob, as a bit each (a wave chosen and an amount set)
    std::vector<float> macrosAtRest() const;
    int motionOn (int k) const;
    static bool reaches (const Engine&, int ctl);      // a snapshot knob can move it: a lane's sound knobs, sends and EQ, the returns' knobs

    // ---- LEARN: a snapshot knob tied to knobs by showing it. learnBegin puts the knob at its full
    // turn; every knob moved from then on (on the screen, on a controller) is what the full turn
    // does. learnKeep ties them to it and leaves the rig sounding as it does, the knob at full:
    // turned back, they go back to where they were. learnDrop puts them back and forgets.
    // A knob turned back to where it was is not tied (and one that was tied is let go).
    int learning = -1;                  // the knob being taught; -1: none
    void learnBegin (int k);
    void learnKeep();
    void learnDrop();
    // (the hundred and sixty-first build) a CONFIG value set by hand while a knob is being taught: where it stood is kept, the
    // first time, and KEEP ties the knob to how far it has gone (setupByHand calls it)
    void learnTouch (Engine::Target, const juce::String& id);
    void timerCallbackForTests()        { timerCallback(); }
    // the CONFIG ties of the macro knobs, as the engine adds them each block (from applyMorph, and the timer: an insert put in
    // or taken out wakes a tie or puts it to sleep). Sent only when they have changed.
    void cfgLaws();
    // a CONFIG tie: where it reaches now (false: nothing here it can reach, it waits), and what it is called on the screen
    bool cfgTarget (const MacroKnob::CfgLink&, Engine::Target&) const;
    void sweepNotes (const Snapshot&, const Scope&, double f, juce::uint32 between = 0);        // (the hundred and seventy-third build: a stack knob's way, in the steps' velocities)
    static constexpr float kSeqWake = 0.08f;                         // (how far a dark step's knob is turned up before it comes in)
    int seqWakeLane = -1, seqWakeStep = -1; float seqWakeSum = 0.0f; juce::uint32 seqWakeAt = 0;
    float stepVelPush (int lane, int step) const;           // (the hundred and seventieth build) what the macro knobs add to a step's velocity now
    float stepVelPlayed (int lane, int step) const;         // ... and the velocity it is played at (0: silent, or dark)
    juce::String cfgName (const MacroKnob::CfgLink&) const;
    MacroKnob::CfgLink cfgLinkOf (Engine::Target, const juce::String& id) const;
    bool learnMoved (int ctl) const;    // it has been moved since LEARN was pressed
    int learnMoves() const;             // how many have
    // Recall the nth (1 the first) of the snapshots a snapshot knob holds, as a recall from the
    // library is: an arrangement's way in, from a sequencer. False: it holds no such one.
    bool recallFromKnob (int k, int n);
    Snapshot capture (bool underHand = false) const;     // (underHand: without what the hands have added, for what the set goes back to)
    juce::int64 take();                 // the SNAPSHOT key
    // A new track: the rig as it starts. CLEAN SLATE whole and at once, its empty steps too whatever NOTES says (no steps,
    // no effects in the racks, every knob where the rig starts it, every generator let go); and what a snapshot leaves
    // alone that was the last track's: every MUTE and SOLO out, the macro knobs at rest, nothing cued, the notes heard
    // from outside forgotten. TEMPO, GLIDE, the master, the snapshot module's knobs and the library stay as they are.
    void newTrack();
    // A lane whose model is SAMPLE, set to play its sample as it was recorded: everything of the lane that shapes the sound
    // put where it does nothing (the filter open, no layer and no crossover, the whole note, no drive, the lane's EQ flat),
    // and, where the lane plays a sample at the pitch of the note, TUNE set so that its first lit step plays it at its own.
    // LEVEL, the sends and the lane's insert effects are left. What it did, in words (empty: the lane plays no sample).
    bool playsSample (int lane) const;
    struct SampleSays { bool has = false; juce::String root; float peakDb = 0.0f; bool pitched = false; int rootNote = 60; double seconds = 0.0; juce::uint64 serial = 0; };      // (serial: which sample, SampleData's)
    // LOOP on a lane's sample: how many bars it is taken for now and the tempo it was made at ("8 BARS AT 131.1"); nothing with LOOP off
    juce::String loopSays (int lane, const SampleSays&) const;
    SampleSays sampleSays (int lane) const;         // what the lane's file is heard to be (its root, its loudest point)
    // A CONFIG control set by hand, from the panel or a controller: the engine's, and where a lane's MODEL brings sound
    // knobs of its own the session's knobs stand where those start.
    void setupByHand (Engine::Target, const juce::String& id, float v);
    juce::String samplePlain (int lane);
    // RESAMPLE: the last four bars the rig played (from a bar line, as they left the master; its last seconds where no
    // clock ran) become this lane's sample: written as a file into the library's samples (RESAMPLE and the time) and
    // loaded as LOAD would. What the rig just played is then something to slice, loop and make grains of. What it did,
    // in a few words (they are shown on one line).
    juce::String resampleInto (int lane);
    // (the hundred and thirty-second build) RESAMPLE takes this lane alone: Wiley, Dec 2: "for resample, it seems to capture
    // all the lanes, when it should probably just capture thae lane and ny effects on that lane." Its last four bars as it
    // went into the mix (its instrument, inserts, EQ and fader; not the returns or the master). RECORD: Wiley, Dec 2:
    // "also, let's add a way to record directly into the sampler." What came in at the inputs, from when RECORD was
    // pressed to when it was pressed again, cut to whole bars of the rig as the player heard them (if it ran), becomes
    // the lane's sample, kept in the library as RECORD and the time.
    juce::String recordInto (int lane);
    juce::String sampleFrom (int lane, juce::AudioBuffer<float>& audio, double rate, const juce::String& name);       // (written, kept and loaded: what went wrong, or empty)
    // A snapshot's sound is the bars the rig held its state through. Taken while something had just
    // moved (or was still travelling), it waits for four such bars; this looks whether they have
    // come. If the rig moves on first it takes what was held, or failing that the bars it was taken
    // over. all: do not wait any longer. (The timer calls it; so do the checks.)
    void finishTakes (bool all = false);
    int takesWaiting() const            { return (int) waiting.size(); }
    void recall (juce::int64 id);       // it becomes the base scene; sound knobs travel by GLIDE
    void recallOver (juce::int64 id, double beats, bool notes, juce::uint32 lanes = kAllLanes);     // the same, travelling over that long whatever GLIDE says (and only those parts of the rig)

    // ---- the arrangement: snapshots in a line. Each part is a snapshot, how many bars it lasts,
    // and how long the way into it takes from its first bar (its MORPH: the GLIDE list's own
    // lengths, CUT to 256 bars, and never longer than the part). Played, each is recalled so as
    // to set off on its bar line: the knobs travel over the morph, patterns change on the bar,
    // and what cannot travel is crossed over, as in any recall. Printed, the whole of it is
    // rendered to files faster than it plays, the same every time.
    struct ArrPart
    {
        juce::int64 snap = 0;
        int bars = 8;
        int morph = 0;
        juce::uint32 lanes = kAllLanes; // the parts of the rig it takes from its snapshot (the others stay as they are when it comes in)
        // It is come into with the TRANSITION: a lead-in that ends on the part's bar line (transIn) and a hit that lands with the
        // part (transHit). Each: 0 not, 1 with what the bar's plates say, 2 with a file of the part's own (inFile, hitFile).
        int transIn = 0, transHit = 0;
        juce::String inFile, hitFile;
        // (the hundred and eighteenth build) how loud each is, beside the TRANSITION's LEVEL: dB, -24 to +12 (nought: as it is)
        int inDb = 0, hitDb = 0;
        bool notes = true;              // it brings its snapshot's notes (its own key, N: not the library's NOTES, which is for recalls made by hand)
        bool edited = false;            // its snapshot was made for it by EDIT (and is written over by the next, if nothing else uses it)
        // (the hundred and seventeenth build) a BREAK: no snapshot, its length in quarters of a bar. Nothing of the lanes' steps is
        // played through it, and the tails of what came before pass through. It ends on the bar line the next part begins on:
        // its whole bars are its own (bars), and a quarter, a half, three quarters are taken from the end of the part before.
        int breakQ = 0;
        bool isBreak() const            { return breakQ > 0; }
        // (the hundred and thirty-sixth build) a FILL into it: the beats before its bar line (0 none, 1, 2 or 4: a quarter, a
        // half or the whole of the bar before), the rig playing each lane's FILL through them
        int fillQ = 0;
        juce::NamedValueSet more;       // what the file says of it that this build does not know: carried
    };
    std::vector<ArrPart> arrangement;
    static constexpr int kArrMost = 64, kArrMaxBars = 256;
    static juce::String morphName (int morph);          // CUT, 1/4 BAR ... 256 BARS
    int arrBarsBefore (int part) const;                 // the bars before that part begins
    int arrBars() const                 { return arrBarsBefore ((int) arrangement.size()); }
    double arrMorphBars (int part) const;               // its morph in bars, as it will be played (no longer than the part)
    double arrSeconds() const           { return (double) arrBars() * 4.0 * 60.0 / engine.tempo(); }
    bool arrAdd (juce::int64 snap, int before = -1, juce::uint32 lanes = kAllLanes);    // at the end, or before that part, taking those parts of the rig; false: there is no room, or no such snapshot
    void arrRemove (int part);
    void arrMove (int part, int by);                    // earlier (-1) or later (1)
    void arrTransSet (int part, int in, int hit);       // a part's lead-in and hit: 0 not, 1 the bar's, 2 its own file (if it has one)
    void arrTransStep (int part, int slot);             // the lead-in (0) or the hit (1) stepped: its own file (if it has one), the bar's, not
    bool arrTransFile (int part, int slot, const juce::File&);     // a file of the part's own for it, which it then plays
    void arrNotes (int part, bool on);                  // a part that brings its snapshot's notes, or leaves the sequencers as they are
    void arrSet (int part, int bars, int morph);        // (either below 0: as it is)
    void arrLanes (int part, juce::uint32 lanes);       // the parts of the rig it takes from its snapshot
    void arrTransDb (int part, int slot, int db);       // a part's lead-in (slot 0) or hit (1) made louder or softer: dB, -24 to +12
    int arrAddBreak (int after, int quarters = 1);      // a BREAK after that part (-1: at the end); its place, or -1: no room
    void arrSetBreak (int part, int quarters);          // a BREAK's length, in quarters of a bar (1 to 64)
    void arrFillStep (int part);                        // a part's FILL into it stepped: none, 1/4, 1/2, 1 bar, none (the first part has none)
    static juce::String fillName (int quarters);        // "FILL", "FILL 1/4" ...
    static juce::String breakName (int quarters);       // "1/4 BAR", "1 1/2 BARS"
    // Playing it. From stopped: its first part (or `from`) is recalled at once and the clock sets
    // off from the top. While the clock runs: that part comes in on the next bar line. At its end
    // the clock stops. RUN stopped by hand puts the arrangement down.
    void arrPlay (int from = 0);
    void arrStop();
    // The rig as the arrangement has it once that part has arrived: what every part before it left, in order, each with
    // the parts of the rig it takes and its notes or not, over the rig as it stands now. notes: the lanes whose sequencer
    // some part up to it gives (the others' stay as they are). arrBring makes the rig that, over that many beats.
    Snapshot arrStateAt (int part, std::array<bool, kLanes>& notes) const;
    void arrBring (int part, double beats = 0.0);
    // ---- EDIT: a part changed in the main view, and its snapshot left as it is.
    // arrEditBegin: the arrangement and the clock stop, the rig is made what the arrangement has at that part, and it
    // plays. arrEditKeep: the rig as it then stands is a new snapshot in the library, named after the part's, and takes
    // its place in the part; the part's keys are what they were and those of whatever part of the rig was changed
    // meanwhile (N, if a lane's notes were). A snapshot an EDIT made for this part before, that nothing else uses, goes:
    // the new one has its name. arrEditDrop: nothing is kept (the rig stays as it is). Playing or printing the
    // arrangement, or changing its parts, drops it too.
    int arrEdit = -1;                                   // the part being edited (-1: none)
    bool arrEditBegin (int part);
    juce::int64 arrEditKeep();                          // the new snapshot (0: nothing was being edited, or none could be taken)
    void arrEditDrop();
    // (the hundred and fifth build) COPY BEFORE / COPY AFTER: the part again, beside it on that side, with its snapshot, bars,
    // morph, keys and N (no lead-in or hit: those are for the part they were put on), and the copy straight into EDIT. KEEP
    // makes it its own snapshot; DROP before anything is kept takes the copy out again. The new part's place (-1: no room).
    int arrCopy (int part, bool after);
    bool arrEditCopy = false;                           // the part being edited is a copy not yet kept: DROP takes it out
    bool usedBesides (juce::int64 snap, int part) const;    // a snapshot that something other than that part of the arrangement holds: another part, a knob, a stack, a knob or a module kept
    // TO STACK: the arrangement as a stack in the rack, its parts' snapshots in order, each with the parts of the rig its
    // part takes. Where it is in the rack (-1: the arrangement is empty). arrOpenParts: how many parts have a key out
    // (those lean on what came before, on a knob as here).
    int arrToStack();
    int arrOpenParts() const;
    bool arrPlaying() const             { return arrOn; }
    int arrPart() const                 { return arrOn ? arrAt : -1; }      // the part playing (-1: none yet, or not playing)
    double arrPos() const;              // where it is, in beats from the arrangement's start (below 0: it has not come in yet)
    void arrTick();                     // (the timer's while it plays; the checks')
    // ---- the arrangements kept. The one on the page IS one of them (arrAtId), as the module in the chassis is one of the
    // modules kept: what is changed on the page changes it, and nothing is kept by hand. NEW makes another, empty, and puts
    // it on the page; COPY keeps the one on the page again under another name, and the page holds the copy; LOAD puts
    // another on the page, whole, and the one that was there is kept as it stood. A snapshot that has left the library has
    // left every arrangement's parts, when that arrangement is next on the page. No network is asked.
    struct KeptArr { juce::String id, name; juce::var parts; juce::var more; };      // (more: what else its wrapper held in the file, carried)
    // (the hundred and seventy-fifth build) THE EXCHANGE (Exchange.cpp, docs/authoring): things of the library as one file a
    // tool can read and write, and taken in whole or not at all.
    std::vector<juce::var> performances;                    // each { "id", "name", "rev", "moduleId", "arrangementId"?, "initialSnapshotUid"?, ... }: kept and carried, read by tools
    juce::var exchangeExport (const juce::var& roots, juce::String& error);            // roots: [ { "kind", "id" } ]. void and an error: not made
    juce::var exchangePlan (const juce::var& bundle, const juce::File& assetsRoot, const juce::var& options) const;     // what taking it in would do; nothing is changed
    juce::var exchangeImport (const juce::var& bundle, const juce::File& assetsRoot, const juce::var& options);         // the plan, carried out if it can be whole
    const Snapshot* exchangeSnapByUid (const juce::String& uid) const;                 // (what a plan asks of the library)
    juce::var exchangeThing (const juce::String& kind, const juce::String& id) const;  // a thing here as a plan compares it (void: none)
    juce::String exchangeLibraryId() const   { return libraryId; }
    static juce::StringArray exchangeCapabilities();       // what an exchange file may say it needs that this build can do
    static int kExchangeFormat()             { return kFormat; }
    // ---- AUTHORING (the hundred and seventy-fifth build; Authoring.cpp, docs/authoring): what a tool may read of this rig and
    // ask of it, by name. The catalog: every control and CONFIG value there is now, what each is and may do. authoringDo: one
    // named operation, done by the panel's own functions; { ok, changed, result } or { ok: false, error }.
    struct AuthorCtl { int index = -1, lane = -1, slot = -1, ret = -1; juce::String domain, binding; };
    struct AuthorTarget { int what = 0, ctl = -1, lane = -1, step = -1; Engine::Target place; juce::String cfgId, binding; };       // what: 1 a control, 2 a CONFIG value, 3 a step's velocity
    juce::var authoringCatalog (bool values, const juce::var& filter = {}) const;
    juce::var authoringDo (const juce::String& op, const juce::var& args);
    static juce::var authoringDoneWith (const juce::var& read);
    juce::String authoringLaneModel (int lane) const;
    juce::String authoringBinding (int kind, int lane, int slot) const;
    // (the hundred and seventy-seventh build) what a thing a macro reaches is called, in full: the place it belongs to (a lane
    // by its number and name, a return, the master), what of that place it is part of (an insert and its effect, a CONFIG
    // group, the EQ), its own name, and the three together as one line a person can read with nothing else beside it.
    struct AuthorName { juce::String place, section, label, full; };
    static juce::String authoringDot();
    static AuthorName authoringNamed (const juce::String& place, const juce::String& section, const juce::String& label);
    AuthorName authoringNameCtl (int i) const;
    AuthorName authoringNameCfg (Engine::Target, const juce::String& group, const juce::String& label, const juce::String& fxWas = {}) const;
    AuthorName authoringNameTie (const MacroKnob::CfgLink&) const;
    static juce::String cfgGrouped (const juce::String& group, const juce::String& label);
    // (the hundred and seventy-eighth build) a CONFIG value by what it is called, whichever MOTION its page shows: its group
    // and its name; a MOTION's amount to one of its targets by that target (MOTION 4, ROUTE 3 TO PITCH SPREAD). false: what
    // it is of is not there now, and the name is its id.
    bool cfgNamed (Engine::Target, const juce::String& id, juce::String& group, juce::String& name) const;
    AuthorCtl authoringCtl (int i) const;
    juce::var authoringCtlVar (int i, bool values) const;
    juce::var authoringCfgVar (Engine::Target, const Engine::SetupParam&, bool values) const;
    std::vector<Engine::Target> authoringPlaces() const;
    bool authoringTarget (const juce::String& id, AuthorTarget&, juce::var& error) const;
    bool authoringMask (const juce::var& stop, juce::uint32& mask, juce::var& error) const;
    static juce::var authoringScope (juce::uint32 mask, bool stackKeys);
    juce::var authoringMacro (int fader, int slot) const;
    bool stepVelSet (int lane, int step, float v);          // a step's velocity said outright (seqTurn: by a turn)
    // a draft's rig (CueRig.h, Bridge.h): what it is given to begin from, its beginning, and snapshots given to it later
    juce::var draftState (juce::int64 source, const juce::String& moduleSpec, const juce::String& newName, bool asCopy, juce::String& moduleIdOut, juce::String& error);
    void draftBegin (const juce::var& state, juce::int64 source);
    juce::var draftSnapshots (const juce::StringArray& uids, juce::String& error) const;
    int draftTake (const juce::var& list);
    juce::int64 takeIdNext = 0;                             // (the next snapshot taken has this id, if it is free: a draft made again)
    static juce::String libraryLockName (const juce::File& libraryDir);        // one writer to a library at a time (Authoring.cpp)
    // (a rig with no file of its own, given a library's: --authoring, and a draft's rig. It is that library's by name too, so
    // what it lists, and a snapshot taken in it, say the library they are of)
    void takeStateForRead (const juce::var& root)
    {
        // (a rig that has been played, given a state: what its macro knobs were adding is let go of first. The state's base is
        // the sound under the knobs, and is read as that; left in, what the knobs were adding before would be taken off it.)
        std::fill (offset.begin(), offset.end(), 0.0f);
        takeState (root);
        const auto id = root.getProperty ("libraryId", "").toString();
        if (id.length() == 16 && id.containsOnly ("0123456789abcdef")) libraryId = id;
    }
    juce::var exchangeList() const;                                                    // what the library holds, for a tool to choose from
    bool exchangeWriteZip (const juce::var& bundle, const juce::File& to, juce::String& error) const;                    // the file and the audio it needs
    // (the hundred and seventy-sixth build) a plan in the instrument's own words, for the panel that asks before a file dropped
    // on the instrument is taken in; and what was taken in, for the top bar
    struct ExchangeSays { juce::String title, text; bool ok = false, nothingNew = false, conflictsOnly = false; };
    static ExchangeSays exchangePlanSays (const juce::var& plan);
    static juce::String exchangeDoneSays (const juce::var& result);
    static bool exchangeNamed (const juce::File& f)        { const auto n = f.getFileName().toLowerCase(); return n.endsWith (".sf000") || n.endsWith (".sf000.zip") || n.endsWith (".sf000.json"); }
    // (the exchange files named in what another start of the instrument, or the Finder, hands over: each a whole path, in quotes where it has a space)
    static juce::Array<juce::File> exchangeFilesIn (const juce::String& commandLine)
    {
        juce::Array<juce::File> out;
        for (auto& arg : juce::StringArray::fromTokens (commandLine, true))
        {
            const auto path = arg.unquoted();
            if (path.startsWith ("--") || ! juce::File::isAbsolutePath (path)) continue;
            if (const juce::File f (path); f.existsAsFile() && exchangeNamed (f)) out.add (f);
        }
        return out;
    }
    static juce::var exchangeReadFile (const juce::File& from, juce::File& assetsRoot, juce::String& error);            // a .sf000.json or .sf000.zip (unpacked to a place of its own)
    static juce::var normalSnapshot (const juce::var& snap, const Engine&);            // a snapshot's JSON as this build writes it back, without its id, name and notes: what two are compared by
    static juce::var wrapperMore (const juce::var& wrapper, std::initializer_list<const char*> known);                  // a wrapper's keys this build does not read
    static void wrapperPut (juce::DynamicObject& o, const juce::var& more);      // parts: an arrangement as the session file keeps one (arrToVar)
    std::vector<KeptArr> arrs;
    juce::String arrAtId;                                   // the id of the one on the page
    void arrsReady();                                       // there is at least one, and the one on the page is among them (a session from before them: its arrangement is ARRANGEMENT 1)
    int arrsIndex() const;                                  // the place among `arrs` of the one on the page
    juce::String arrsName() const;
    int arrsNew (const juce::String& name = {});            // an empty one, kept, and put on the page. Its place
    int arrsCopy (const juce::String& name = {});           // the one on the page kept again under another name: the page holds the copy from then on. Its place
    bool arrsLoad (int index);                              // that one onto the page, whole. False: no such one, it is the one there, or a print is being made
    void arrsRename (int index, const juce::String&);
    bool arrsRemove (int index);                            // out of those kept. The one on the page: the one before it (or after) takes the page first. False: it is the only one
    juce::String arrsSays (int index) const;                // what it holds, in a line
    // ---- TRANSITION: a lead-in that ends on a bar line and a hit that starts on it (Engine::trans), fired by hand.
    // FIRE sets them off for the next line (every 4, 8 or 16 bars). ARM: lit, the next recall, mute or solo does not
    // happen at once: it sets the transition off and happens on the line the transition lands on, with whatever else
    // is asked for meanwhile; ARM then goes out. With the clock stopped nothing waits: FIRE is the hit, at once.
    int transBars = 8;
    bool transArmed = false;
    double transAt = -1.0;                              // the line the last firing lands on, in beats of the song
    void transFire();
    void transArm();                                    // lit, or put out (put out: what was waiting happens at once)
    bool transWaits() const                             { return ! transPend.empty(); }
    int transWaiting() const                            { return (int) transPend.size(); }
    double transBeatsLeft() const;                      // until that line (0: none is on its way)
    void transTick();                                   // (the timer's while something waits; the checks')
    enum { tBars, tLevel, tLead, tHit, tDub, tSpace };
    void transStep (int what);                          // a setting, stepped to its next value
    // FINISH: the master's stage before its limiter (suite/modules/Finish.cpp). Five places, from OFF to all of it; kept with
    // the set. finishHeld: the most any of its bands is being held, dB (for the screen).
    int finishAt = 0;
    void finishStep();
    void loadedByHand (Engine::Target);     // a file put on a lane by hand: a lane on WAVETABLE takes it as its table
    void trimHold (bool on, float db = 1000.0f);        // the limiter's trim learnt and held (at what the last minute asks for, or that figure), or let go
    void finishSet (int place);
    int finishPct() const;
    juce::String finishSays() const;
    juce::String transSays (int what) const;
    bool transLoad (int slot, const juce::File&);       // a file for the lead-in (0) or the hit (1)
    // Printing it: to a folder of its own under `root`, the set (24-bit) and every lane, return
    // and the drum bus as a take has them. The audio must be stopped while it runs: audioPause
    // and audioResume are called for that (the app sets them; a check has no device). printBegin
    // returns what is wrong, or nothing; then printStep is called until it says no more.
    std::function<void()> audioPause, audioResume;
    juce::String printBegin (const juce::File& root);
    bool printStep (double msToSpend);                  // false: it is over (finished, or it failed: printNote says)
    void printCancel();
    bool printing() const               { return print != nullptr; }
    float printDone() const;                            // 0 to 1
    juce::String printNote;                             // the last thing worth telling: where it went, how loud it is, why it stopped
    juce::File printFolder;                             // the last print's folder
    int printJoined = 0;                                // in the last print: lanes that went into the mix both ways and are one stem (the drum bus did nothing)
    juce::uint32 arrEditLit = 0;                        // the last KEEP: the keys it lit on the part that were out (tests, and the page's note)
    // (a tool's: a print that writes nothing and keeps the time each bar took to render, as a share of the time the bar
    // lasts: its blocks' mean, and its slowest block. To find where a set asks more of the processor than it has.)
    static inline bool printTimeOnly = false;
    std::vector<std::pair<float, float>> printTimes;
    // A recall of part of it: the lanes that are chosen, the returns, the drum bus, the key come
    // from the snapshot; whatever is not chosen stays as it is now. (master: the key. The tempo,
    // GLIDE and the master's three knobs are the rig's and no snapshot's.)
    // notes: the lanes' sequencers are given what each lane was playing (see recallNotes). Out:
    // every sequencer stays as it is, and the recall is the sound alone.
    struct Scope
    {
        std::array<bool, kLanes> lane; bool returns = true, bus = true, master = true, notes = true;
        Scope() { lane.fill (true); }
        bool all() const { for (bool b : lane) if (! b) return false; return returns && bus && master && notes; }
    };
    void recall (juce::int64 id, const Scope&);
    // NOTES: whether a recall brings a snapshot's notes. Lit (as it starts): each lane's sequencer
    // is given what the lane was playing when the snapshot was taken, its own steps and the notes
    // that were coming in from outside together, and plays them (its sequencer's mute is set to
    // match: off where there are notes to play). Out: a recall changes the sound and leaves every
    // sequencer, its steps and its mute, exactly as it is. Kept with the session. Every recall
    // goes by it: a tap in the library, a snapshot knob's press, a sequencer's RECALL.
    bool recallNotes = true;
    void setRecallNotes (bool on)       { if (on != recallNotes) { recallNotes = on; touch(); if (onChange) onChange(); } }
    // LANE OUT (the hundred and twenty-seventh build): where each lane's notes also go. The session's, and no snapshot's: a
    // set's lanes are wired to the same gear whatever it recalls. device: a MIDI output's name (empty: none); channel 1 to
    // 16; octave -4 to 4; only: the lane's own sound is not heard; the CCs 0 (none) or 1 to 119 (Engine::setLaneOut).
    struct LaneOut
    {
        juce::String device; int channel = 1, octave = 0; bool only = false; int velCc = 0, m1Cc = 0, m2Cc = 0;
        bool operator== (const LaneOut& o) const { return device == o.device && channel == o.channel && octave == o.octave && only == o.only && velCc == o.velCc && m1Cc == o.m1Cc && m2Cc == o.m2Cc; }
    };
    const LaneOut& laneOut (int lane) const     { return laneOuts[(size_t) juce::jlimit (0, kLanes - 1, lane)]; }
    void setLaneOut (int lane, const LaneOut&);
    std::function<void (const std::array<juce::String, kLanes>&)> onLaneDevices;     // (the app's: to Midi)
    void applyLaneOuts();
    static juce::var laneOutsToVar (const std::array<LaneOut, kLanes>&);
    static std::array<LaneOut, kLanes> laneOutsFromVar (const juce::var&);
    // LANE IN (the hundred and thirty-sixth build): what comes in, played live through a lane in its instrument's place. The
    // session's, as LANE OUT is. src 0 OFF, 1 IN 1, 2 IN 2, 3 IN 1+2; gate: only while the lane holds a note; db -36 to +24.
    struct LaneIn
    {
        int src = 0; bool gate = false; int db = 0;
        bool operator== (const LaneIn& o) const { return src == o.src && gate == o.gate && db == o.db; }
    };
    const LaneIn& laneIn (int lane) const       { return laneIns[(size_t) juce::jlimit (0, kLanes - 1, lane)]; }
    void setLaneIn (int lane, const LaneIn&);
    void applyLaneIns();
    static juce::var laneInsToVar (const std::array<LaneIn, kLanes>&);
    static std::array<LaneIn, kLanes> laneInsFromVar (const juce::var&);
    // What a recall with notes gives a lane's sequencer: its own steps as the snapshot holds
    // them; or, if notes were coming in from outside, those as steps (over its own steps where
    // both were sounding, alone if its own sequencer was muted).
    static Pattern played (const Snapshot&, int lane);
    static juce::var testPatternVar (const Pattern&);                // (a pattern as a file has it, and read again: for the checks)
    static Pattern testPatternFrom (const juce::var&, int octave);
    // The notes from outside, taken from the engine and kept for the last bars. What a lane was
    // being played over the bars before now, as steps: as many bars as the part takes to come
    // round (one, two, four or eight), or the last eight if it does not. False: nothing came.
    void pullHeard();
    bool heardPattern (int lane, Pattern&, juce::var* notes = nullptr) const;
    const Snapshot* findSnap (juce::int64 id) const;
    int indexOf (juce::int64 id) const;
    void remove (juce::int64 id);
    void rename (juce::int64 id, const juce::String&);
    // ---- LOAD: what the web library's tray holds (its GET /api/load), brought here. Message thread.
    std::vector<Stack> stacks;
    // A snapshot as the web library keeps it: one this library has (by uid) is only given the name
    // it has there; one it lacks is added whole, with the definitions it names. Its id here, or 0.
    juce::int64 takeFromLibrary (const juce::var& snapshot, const juce::String& name, const juce::var& defs);
    // (the hundred and thirty-eighth build) SONG: a song file the analysis made of a track's stems (analysis --song): each of its
    // chips is the rig as it stands with the song's notes (a lane the chip says nothing of is given no steps; its sounds are the
    // rig's), put in the library; the song's parts, in a line, are a new arrangement named for it; the tempo is the song's.
    // What it did, to say; or why not.
    juce::String importSong (const juce::File& file);
    int songsImported = 0;
    // The tray itself: its stacks replace the stacks loaded before; a macro goes on its knob if the
    // knob holds nothing (or holds that macro already); a song becomes the arrangement if there is
    // none. Nothing here is ever taken away by it. Says what it did.
    // ---- a knob as the web library keeps one (a module). LOAD makes the sixteen knobs what the
    // library's chassis says: Online first sends up whatever a knob holds that the library has
    // not got, so nothing is lost, and then tells takeTray what may be done with each knob.
    bool knobHolds (int k) const;
    juce::String knobPrint (int k) const;                   // what it holds, in a line: two knobs with the same line hold the same
    juce::var knobBody (int k, bool& whole) const;          // as the library takes a module. whole: every snapshot of it has a uid
    bool knobIs (int k, const juce::var& module) const;     // it holds what that module of the chassis is (name and depth too)
    struct KnobPlan { enum What { leave, take, clear }; What what = leave; juce::String lib; };      // (lib: the module the knob is now known to be)
    // A stack knob taken to another stack knob, one that holds nothing: all it is goes with it (its snapshots and their
    // parts, its name, where it stands, which module of the library it is), and MOTION follows it. LOAD makes room so.
    bool knobMove (int from, int to);
    // The rack: stacks kept on the instrument, off the knobs (and those LOAD brought for the library screen).
    // A stack knob's stack kept: a copy, each snapshot with the parts it takes, as a new stack under a name of its own
    // (the hundred and forty-eighth build: a name is never written over). Gives its place among the stacks, or -1.
    int stackKeep (int k);
    // A stack of the rack put onto a stack knob: its snapshots, each with its parts, at the end of what the knob
    // holds (a knob that held nothing takes the stack's name too). False: not a stack knob, or no room for them all.
    bool stackOnto (int index, int k);
    void stackForget (int index);       // out of the rack (and, once ONLINE has said so there, out of the web library's rack for the instrument)
    // A stack of its own, made and changed with no knob: a collection of snapshots under a name, to find them by.
    // (A song is the web library's to arrange and is never changed here. An empty one is the instrument's alone
    // until it holds something: the web library is not told of it.)
    int  rackNew (const juce::String& name = {});           // an empty one, kept here; where it is
    bool rackCanChange (int index) const;
    bool rackAdd (int index, juce::int64 id, juce::uint32 lanes = kAllLanes);
    void rackDrop (int index, int at);
    void rackSwap (int index, int a, int b);
    void rackMove (int index, int from, int to);
    bool rackInsert (int index, int at, juce::int64 id, juce::uint32 lanes = kAllLanes);
    int  freeStackKnob() const;                             // the first stack knob's place that holds nothing (-1: none is free)
    int  rackOntoFree (int index);                          // the stack onto that place, whole (-1: none is free, or it holds nothing)
    void rackLanes (int index, int at, juce::uint32 lanes);
    void rackRename (int index, const juce::String& name);
    int  rackCopy (int index);                              // that stack kept again under another name (its own, the instrument's); where it is, or -1
    int  rackIndex (const juce::String& id) const;          // -1: no such stack
    // ---- the knobs kept: a collection of macro knobs and stack knobs, each a copy, to put on a place of whatever module is
    // in the chassis. No network is asked.
    std::vector<KeptKnob> keptKnobs;
    // That knob, as it is, kept: a new one under a name of its own (SAVE COPY), or, update, written over the knob kept it
    // came from (keptFrom: UPDATE, named; a knob that came from none is kept new). Its place, or -1: it holds nothing.
    // (Before the hundred and forty-eighth build a knob of its kind kept under the same name was written over.)
    int knobKeep (int k, bool update = false);
    int keptFrom (int k) const;                             // the knob kept that place's knob was put from or last kept as; -1: none
    enum PutSays { putDone, putWrongKind, putHolds, putNothing };
    PutSays knobPut (int index, int k);                     // a kept knob onto that place: only one of the place's kind, and only where the knob holds nothing
    void knobForget (int index);
    void keptRename (int index, const juce::String& name);  // a kept knob's name
    int  keptOntoFree (int index);                          // a kept knob onto the first place of its kind that holds nothing; that place, or -1 (none is free, or it has nothing to put)
    juce::String keptSays (int index) const;                // what it is, in a line
    // ---- modules. The sixteen knobs here ARE the module in the chassis (moduleAt), and it is always one of the kept
    // ones: what is changed while playing changes that module. LOAD puts another in its place, whole, and the one that
    // was there is kept as it stood. Nothing is heard to change when one is loaded: what the macro knobs were adding
    // stays in the scene, and the new module's knobs start at rest. No network is asked.
    std::vector<Module> modules;
    juce::String moduleAt;                                  // the id of the module in the chassis
    void modulesReady();                                    // there is at least one, and the one in the chassis is among them (a session from before modules: its knobs are MODULE 1)
    bool moduleExport (const juce::File& to, juce::String& why) const;      // the module in the chassis, with everything it needs, as a .sf000
    int moduleIndex() const;                                // the place among `modules` of the one in the chassis
    juce::String moduleName() const;
    int moduleNew (const juce::String& name = {});          // an empty module, kept, and put in the chassis. Its place
    int moduleCopy (const juce::String& name = {});         // the one in the chassis kept again under another name: the chassis holds the copy from then on. Its place
    bool moduleLoad (int index);                            // that module into the chassis, whole. False: no such one, or it is the one there
    void moduleTempo (double bpm); double moduleTempo() const; void takeModuleTempo();       // (Mini-J) its own (0: none)
    // (Mini-J) A module's own room (SessionRoom.inc): SPACE's reverb, how it is set, and the files given to it
    juce::var moduleRoom (int index) const;                 // as it is kept (void: it has none, and plays in the one it finds)
    void roomBind();                                        // the module in the chassis is given the room it is heard in
    bool roomSettle (int ms);                               // a room on its way: in, if it is ready within so long
    bool roomComing() const                                 { return roomWait; }
    juce::String roomSays() const                           { return roomWhy; }      // why its room is not in (empty: it is)
    struct Need { juce::String file, what; juce::int64 bytes = 0; };                 // (bytes -1: it is not there)
    std::vector<Need> moduleNeeds (int index) const;        // every audio file a module needs, and for what
    juce::String moduleNeedsSay (int index) const;
    bool tempoIsModules = true;                                                                // (the box: a tempo set there is the player's, and changes no module)
    std::function<bool()> othersPlay;                                                          // whether anyone else on the network is playing
    void moduleRename (int index, const juce::String&);
    bool moduleRemove (int index);                          // out of the kept ones. Never the one in the chassis
    juce::String moduleSays (int index) const;              // what it holds, in a line
    // ---- (the hundred and forty-eighth build) the workbench: what LIBRARY and ARRANGE do with the things they hold, alike
    // on both. ARCHIVE puts a chip, a stack, a knob kept, a module or an arrangement out of the way of browsing (it is
    // listed only under ARCHIVED), and changes nothing else: it is whole, still plays, and still is wherever it was used.
    // Deleting is a separate act, only of a chip that is archived and that nothing uses (USED BY says what does). A
    // chip can be a FAVOURITE. SAVE COPY makes a new one under a name of its own and does not put it in play; nothing
    // is ever written over because a name is the same. Kept with the set, by the chips' uids and the things' ids.
    std::set<juce::int64> favs, chipsArchived;
    std::set<juce::String> thingsArchived;                  // stacks', knobs kept's, modules', arrangements' ids
    bool isFav (juce::int64 id) const                       { return favs.count (id) != 0; }
    bool isArchived (juce::int64 id) const                  { return chipsArchived.count (id) != 0; }
    bool isArchived (const juce::String& thing) const       { return thing.isNotEmpty() && thingsArchived.count (thing) != 0; }
    void setFav (juce::int64 id, bool on);
    void setArchived (juce::int64 id, bool on);
    void setArchived (const juce::String& thing, bool on);  // (never the module in the chassis or the arrangement on the page)
    juce::StringArray usedBy (juce::int64 id) const;        // everything that holds the chip, in words: empty when nothing does
    juce::StringArray usedByThing (const juce::String& thing) const;     // the same, of a stack, a knob kept, a module or an arrangement
    bool deleteForGood (juce::int64 id, juce::String& why); // a chip archived and used by nothing, gone with its sound. why: what stopped it
    int keptSaveCopy (int index);                           // a knob kept, again, under a name of its own. Its place, or -1
    int moduleSaveCopy (int index);                         // a module, kept again under a name of its own, not put in the chassis
    int arrsSaveCopy (int index);                           // an arrangement, kept again, not put on the page
    // A CUE STACK prepared from anything with chips in an order (a stack, a knob's pile, a module's knob, an arrangement's
    // parts): copied, with where it came from, so that changing the source later does not move it.
    bool prepareCueFrom (const std::vector<CueEntry>&, const juce::String& from, const juce::String& fromId = {});
    juce::String cueFromId;                                 // the stack, knob kept or arrangement it was prepared from (a knob of the module: none)
    // (the hundred and forty-eighth build) NOTE REC's lane is the take's: nothing else writes its steps while a take is
    // armed or under way (a recall's notes, an arrangement's, a stack knob's N, TAKE, the generator, a hand). What would
    // have is left out of that lane alone, and said (recRefused, the lane: the screen shows RECORDING).
    bool laneRecHeld (int lane) const;
    std::atomic<int> recRefusedLane { -1 };
    std::atomic<juce::uint32> recRefusedAt { 0 };
    void recRefused (int lane)                              { recRefusedLane = lane; recRefusedAt = juce::Time::getMillisecondCounter(); }
    // (the hundred and forty-eighth build) the set's own layout version, apart from the snapshots' lists (kListsNow) and
    // the file's format (kFormat). A set from before it is copied aside for good (session-before-workspace-2.json) the
    // first time this build opens it, and what moved is said once (migrationNote).
    static constexpr int kWorkspace = 2;
    int workspaceWas = kWorkspace;
    juce::String migrationNote;
    juce::String workspaceReport() const;
    // ---- the rack and the web library. ONLINE keeps the two the same, each way: a stack kept here goes there (lit for
    // the instrument, off its module), and one made, changed, unlit or removed there is so here. Where both have changed
    // the instrument's stands. Nothing is sent that names a snapshot the library lacks; nothing is taken until every
    // snapshot it names is here. Session decides (rackPlan) and does its own part (rackDone); Online asks the library.
    juce::Array<juce::var> stacksGone;                      // stacks put out of the rack here that the library is still to be told of: { id, mark, here }
    juce::String stackPrint (const Stack&) const;           // what it is, in a line: two with the same line are the same stack
    juce::String stackPrintOf (const juce::var& there, const std::set<juce::String>& none) const;      // the same of one as the library gives it (none: uids no library has any more)
    juce::var stackBody (const Stack&, bool& whole) const;  // its snapshots as the library takes them. whole: every one has a uid
    struct RackStep
    {
        enum Net { none, post, patch, unlight, removeThere, restore };      // what the library is asked
        enum Here { nothing, setMark, take, drop };                         // what is done here once it has said yes (with none: at once)
        Net net = none; Here here = nothing;
        juce::String id, was, mark;     // was: the stack's line here when this was decided (done only if that still holds). mark: the line the two agree on after
        juce::var body, there;          // body: what is sent. there: the library's stack (take)
        bool gone = false;              // it settles one of stacksGone
    };
    // What is to be done, given every stack the library has (GET /api/stacks). lacking: the uids its stacks for the
    // instrument name that are not here and not in `none`: such a stack is left out of the plan until they are.
    std::vector<RackStep> rackPlan (const juce::var& stacksThere, const std::set<juce::String>& none, juce::StringArray& lacking) const;
    juce::var knobVar (const MacroKnob&) const;             // a knob as the session file keeps one
    MacroKnob knobFrom (const juce::var&) const;            // ... and read back (a snapshot that is gone is left out, a tie to a knob this rig lacks is carried)
    juce::var moduleKnobsNow() const;                       // the sixteen as they stand
    // ---- what a kept thing holds, for the rack to show it
    juce::var moduleKnob (int module, int k) const;         // that knob of a kept module as the file keeps one (the one in the chassis: as it stands)
    struct PartSeen { juce::int64 snap = 0; int bars = 0; };
    std::vector<PartSeen> arrsParts (int index) const;      // a kept arrangement's parts, in order (the one on the page: as it stands)
    int stacksHolding (juce::int64 id, juce::StringArray* names = nullptr) const;   // the stacks that hold that snapshot (a snapshot may be in many)
    // ---- a pile, wherever it is kept: a stack of the rack, a stack knob kept by itself, a stack knob of a module (the one in
    // the chassis: the knob itself, as it plays). The same things are done to each: a chip put in at a place, moved, taken
    // out, and the parts of the rig it takes there (N among them).
    struct PileAt { int what = 0, index = -1, knob = -1; };      // what: 0 none, 1 a stack (index), 2 a knob kept (index), 3 a module's knob (index: the module, knob)
    bool pileIs (const PileAt&) const;                      // there is such a pile
    bool pileCan (const PileAt&) const;                     // and it is changed here (a stack that is the web library's is changed there)
    juce::String pileName (const PileAt&) const;
    std::vector<juce::int64> pileSnaps (const PileAt&) const;
    juce::uint32 pileKeysAt (const PileAt&, int i) const;   // the parts it takes there, and its N
    bool pileInsert (const PileAt&, int at, juce::int64 id, juce::uint32 keys = kAllLanes);     // (at below 0, or past the end: last). False: it cannot be changed, there is no such chip, or it is full
    void pileMove (const PileAt&, int from, int to);
    void pileDrop (const PileAt&, int i);
    void pileKeys (const PileAt&, int i, juce::uint32 keys);
    // ---- a macro knob's ties, where it is kept or stands (PileAt: 2 a knob kept, 3 a knob of a module): each a knob of the
    // rig and how far the macro knob's full turn takes it, in hundredths of that knob's travel. A tie is never nothing:
    // asked for none, it is the nearest of one hundredth either way to where it was (taking it out is how a tie goes).
    // The knob in the chassis is changed as it plays; a knob kept, or a module's that is not in the chassis, where it is kept.
    bool tieIs (const PileAt&) const;                       // there is such a macro knob
    std::vector<MacroKnob::Link> ties (const PileAt&) const;
    bool tieSet (const PileAt&, int i, int hundredths);     // False: no such tie, the knob is being taught, or it is that already
    bool tieShape (const PileAt&, int i, const MacroShape&, float amount);      // (its shape and its end, together. False: no such tie, nothing left of it, or as it is)
    bool tieDrop (const PileAt&, int i);
    juce::var moduleMotionNow() const;
    bool rackDone (const RackStep&);                        // the step's part here. False: the stack changed meanwhile (next time)
    void rackOrder (const juce::var& stacksThere);          // the library's order; those it has not got after
    // A stack knob holding a snapshot the web library is never given (the rig's own: CLEAN SLATE, INIT and its pushes;
    // or one that is gone): such a knob can never be sent there.
    bool knobStaysHere (int k) const;
    juce::String takeTray (const juce::var& tray, const std::array<KnobPlan, 16>* plan = nullptr);
    // Audio files a snapshot names that are not on this computer (a sample only the machine it was taken on has).
    int filesMissing (juce::int64 id) const;
    std::vector<int> knobScope (int k) const;   // the controls a snapshot knob moves

    // ---- patterns and inserts
    Pattern pattern (int lane) const    { return engine.pattern (lane); }
    void setPattern (int lane, const Pattern&);
    void pressGenerator (int lane, int type);
    // ---- the chosen step, as knobs (a controller's SEQ page). STEP goes through the pattern's
    // steps and chooses one; the others are what that step holds, by the laws the screen has:
    // velocity 15 to 100 hundredths, a gate up to the step's edge at the knob's middle and on to
    // the next lit step (and a little past it: legato) at its top, one to four hits, a note, an
    // octave. VEL and GATE light a step that is out, as dragging it does.
    enum { stPos = 0, stVel, stGate, stRatchet, stNote, stOctave, kStepKnobs };
    int stepKnob (int which, int has = -1) const;       // where that knob stands, 0 to 127 (a knob of shares: `has` if that is already in the right share). -1: nothing to say
    void setStepKnob (int which, int value7);
    void stepPress();                                   // the chosen step lit; lit, put out (it forgets what it held)
    // KEY and the steps. Parts are written in C, and a lane that follows the key plays them moved by
    // it (up as far as F, down from F#: the suite's own law). What a step SAYS is the note that
    // sounds, and a step newly lit is the key's own note (with no key set: C, as written).
    int keyRoot() const;                                // KEY as a note, C = 0; -1: none is set
    int keyMoves (int lane) const;                      // the semitones the lane's steps sound from where they are written (0: no key, or the lane does not follow it)
    void lightStep (int lane, Step&) const;             // a step as it is first lit: everything as new, its note the key's
    juce::String noteSays (int lane, const Step& s) const   { return noteSays (s, keyMoves (lane)); }     // "A0": the step's note as it sounds
    static juce::String noteSays (const Step&, int moves);
    juce::String stepSays() const;                      // the chosen step in a few letters: "7 D#3", "12", or nothing
    void nudgeLane (int lane, int dir);
    void stepInsert (int lane, int slot);
    void setInsert (int lane, int slot, int type);         // (the ninety-first build) the slot made that effect outright (-1: empty)

    // ---- disk (the file's layout and the rules it keeps to: FORMAT.md)
    static constexpr int kFormat = 1;   // rises only for a change an older build could not read past
    // Why nothing is written to the disk this time: the session file is from a newer SF-000, in a
    // format this build cannot read, and is left exactly as it is. Empty: all is kept as usual.
    juce::String notSavingWhy;
    std::atomic<bool> saving { false };
    bool libraryApart = false;                  // (stateVar for saveSoon: the library's place left for its text)
    static constexpr const char* kLibraryApart = "@@SF000-THE-LIBRARY-IS-WRITTEN-HERE@@";
    std::unordered_map<juce::int64, std::pair<juce::var, juce::String>> savedText;     // (the save's thread's: each snapshot read from the file, as text)
    std::atomic<int> saveResult { 0 };          // (the save's thread: 1 written, -1 not; 0 nothing new)
    void saveTaken();
    juce::ThreadPool savePool { 1 };
    bool writeApart (const juce::var& root, const std::vector<Snapshot>& lib, const juce::File& f);
    juce::String saveFault;                     // (the hundred and thirty-seventh build) the last save failed: why, and where (said on the screen)
    juce::uint32 recGenSeen = 0;                // (REC's writes to the steps, taken as edits: saved)
    juce::String libraryId;             // this library's own id: every snapshot's uid begins with it
    void touch()                        { dirty = true; ++changes; }
    void save();
    // (the hundred and fifty-second build) the same, on a thread of its own (the screen's waits a few milliseconds, not the
    // library's whole text): what the timer uses. One at a time; save waits for one under way.
    void saveSoon();
    bool load();
    juce::var stateVar (bool withChips = true);     // all the file holds, as it stands (without its chips and the definitions: what ONLINE sends of the session itself)
    void takeState (const juce::var&);  // made what that says
    bool printRig = false;              // this is a print's own rig: its parts bring their notes, and the print says when it ends
    static juce::File stateFile();
    static inline juce::File stateFileForTests;     // tests: the session is kept here instead
    void tickForTests()                             { savedAt = 0; timerCallback(); for (int i = 0; i < 5000 && saving.load(); ++i) juce::Thread::sleep (2); saveTaken(); }     // (and its save, made on its own thread, waited for)      // (the hundred and thirty-seventh build) the session's look, as its timer makes it, a save due
    bool dirtyForTests() const                      { return dirty; }
    // ---- where things are kept
    // home: this machine's own settings (audio, MIDI, the look, the online address), always in
    // the system's place for them. library: all the instrument needs to be itself, in one folder
    // (session.json, clips/, samples/, backups/): home, unless another folder is chosen in SETUP.
    // recordings: where takes go, Music/SF-000 unless chosen. What is chosen is kept in
    // places.json, in home. A library chosen is taken up at the next start (settlePlaces, before
    // anything is read): if there is no library in that folder yet, the one in use is copied
    // there. A chosen library that is not there at a start (its drive is not plugged in) is left
    // chosen, and home is used that time.
    struct Places { juce::String library, next, recordings; bool libraryMissing = false; juce::String note; };
    static juce::File homeDir();
    static juce::File homeFile (const juce::String& name)   { return homeDir().getChildFile (name); }
    static juce::File libraryDir();
    static juce::File recordingsDir();
    static juce::File usualRecordingsDir();
    static const Places& places();
    static void settlePlaces (bool again = false);      // once a run (again: a test's next "start")
    static juce::File libraryFolderFor (const juce::File& chosen);   // the folder a choice comes to: itself if a library is in it (or it is empty, or named SF-000), else SF-000 inside it
    static juce::String chooseLibrary (const juce::File&);           // what will happen, to say
    static juce::String chooseRecordings (const juce::File&);
    static inline juce::File homeForTests;                           // tests: home is here (and places.json is read)
    // ---- the samples. Every audio file the rig is given (a lane's sample or phrase, an insert's
    // or SPACE's impulse responses) is copied into samples/ in the library folder, and read from
    // there: the library holds what it needs, and goes with its folder. A copy keeps its name, in
    // a folder named for what is in it (samples/3fa9c2e1/kick.wav), so the same file given twice
    // is kept once. The session lists the copies it made and where each came from. In the file a
    // copy is written from the library folder down; a path written whole, by a build from before
    // this, is read as its copy if one was made from it. A copy that nothing holds any more (no
    // lane, insert or return, no snapshot) is removed: when a snapshot is deleted, and a moment
    // after another sample is given. It is deleted if the file it came from is still where it
    // was (nothing is lost), and put in the Trash if not.
    struct Sample { juce::String file, from, hash; juce::int64 bytes = 0; };
    std::vector<Sample> samples;
    juce::String keepSample (const juce::String& path);         // the copy's full path (the path itself if it is one already, or cannot be copied)
    static juce::String refOf (const juce::String& fullPath);   // as written in the file
    juce::String pathOf (const juce::String& ref) const;        // what is written, as a full path
    juce::String cameFrom (const juce::String& fullPath) const; // where a copy was copied from (itself, if it is not one)
    int sweepSamples();                                         // copies nothing holds: gone. How many
    bool samplesMoved = false;
    static void backUp();               // a dated copy of the session as it was found, the last twenty kept
    std::function<void()> onChange;
    std::array<LaneOut, kLanes> laneOuts;
    std::array<LaneIn, kLanes> laneIns;
    // ---- for the online library (the message thread, or with its lock)
    std::function<void()> onLibrary;                    // a snapshot was taken or renamed
    juce::var written (const Snapshot&) const;          // a snapshot as the session file holds it
    juce::var definition (const juce::String& print) const;    // void: not one this session knows

private:
    void timerCallback() override;
    void applyMorph (double glideBeats);
    bool tieChange (const PileAt&, const std::function<bool (MacroKnob&)>&);        // (a macro knob's ties changed, where it is kept or as it plays)
    // MOTION on the snapshot knobs: the laws of the knobs it is on, written down for the audio
    // thread whenever one of those knobs, or what MOTION is on, has changed (and only then).
    void motionLaws();
    juce::uint64 lawsSig = 0;
    // notes: the lanes whose sequencers are given what the snapshot was playing (nullptr: all of them)
    void applySnapshot (const Snapshot&, double glideBeats, const std::array<bool, kLanes>* notes = nullptr);
    void recallWhole (juce::int64 id);
    struct HeardEv { double on = 0.0, len = -1.0; int note = 0, vel = 0; };      // len below 0: still held
    std::array<std::vector<HeardEv>, kLanes> heardLog;
    double heardFrom = 0.0;             // nothing before this song position is known (the clock set off there, or the log reaches no further back)
    bool laneJumps (const Snapshot&, int lane) const;           // its instrument is to change in a way that cannot travel
    bool insertStays (const Snapshot&, int lane, int slot) const;
    // ---- a slot of a lane's rack, between two snapshots (a stack knob pressed between two, or turned with CUE out)
    // The effect in a slot and its knobs, as a snapshot has them or as the rig stands (from: whose CONFIG and files
    // the effect has if it is to be put in; nullptr: the rig's own, as they are).
    struct SlotSide { int type = -1; std::array<float, kCells> cells; const Snapshot* from = nullptr; SlotSide() { cells.fill (-1.0f); } };
    SlotSide slotOf (const Snapshot*, int lane, int slot) const;        // nullptr: the rig as it stands
    static SlotSide slotBetween (const SlotSide& a, const SlotSide& b, float f);
    void slotTo (int lane, int slot, const SlotSide&, double glideBeats);
    void sweepSlots (const Held& toward, double f, float g0, float g1);
    // The lanes' EQs with a knob's turn: a band's frequency, gain and width go that much of the way; what kind it is, is
    // the snapshot's from half way on.
    void sweepEq (const Held& toward, double f, float g0, float g1);
    static std::array<Engine::EqBand, Engine::kEqBands> eqOf (const Snapshot&, int lane);      // a lane's EQ as a snapshot has it (as it starts, where it says nothing)
    // ---- a lane's instrument between two snapshots (a stack knob turned toward one whose M is lit, with CUE out)
    // What of a lane's instrument cannot travel on a knob: its sample, its CONFIG (its model among it), a menu or a switch.
    bool instrumentDiffers (const Snapshot&, int lane) const;               // from the one the lane has now
    void bringInstrument (const Snapshot&, int lane, std::vector<std::pair<int, float>>* was);      // onto the lane's instrument (was: the menus and switches it changed, as they stood)
    // A lane the knob holds between two: the snapshot it left (0: none) and the one it is going to, whose instrument the
    // one that arrived has; and the menus and switches as they stood, to be put back if the knob comes back.
    struct LaneHold { juce::int64 behind = 0, ahead = 0; std::vector<std::pair<int, float>> was; };
    std::array<LaneHold, kLanes> laneHold;
    std::array<std::pair<juce::int64, int>, kLanes> laneAlike {};       // (sweepInstruments: which snapshot was found to have the instrument the lane has, and how many looks that is good for)
    void sweepInstruments (const Held& toward, juce::int64 behind, float g1, bool arrived);
    void settleHolds();                 // the set is going somewhere by another way: each held lane settles on the one that arrived
    void regenerate (int lane);
    void makeFactory();
    void ensureCleanSlate();
    void warmInserts();                 // every file-holding insert the library's snapshots name, read ahead
    void findLibraryId (const juce::String& fromFile);
    void sign();                        // a snapshot with no uid is given its own
    juce::var madeNow (const Snapshot&) const;
    // carried through a save: what the file held that this build does not know
    juce::NamedValueSet rootMore, controlsMore;
    // the arrangement, playing
    bool arrOn = false, arrWait = false;
    int arrAt = -1, arrStarts = 0, arrTicks = 0;
    int arrTransFor = -1;                               // (the part the TRANSITION was last set off for, while the arrangement plays)
    int arrBreakFor = -1;                               // (the part whose BREAK, and any straight after it, the engine was last given)
    int arrFillFor = -1;                                // (the part whose FILL the engine was last given)
    double arrFillFrom = -1.0e18, arrFillTo = -1.0e18;  // (the hundred and thirty-seventh build) and its beats as given, or none
    void arrFillAhead();
    void arrBreakAhead();                               // the next BREAK given to the engine, in the song's beats, if it is not yet
    struct TransPend { int kind = 0; juce::int64 id = 0; Scope scope; int ctl = -1; float v = 0.0f; bool sounding = true, onAudio = false; };
    std::vector<TransPend> transPend;                   // what waits for the line: recalls (kind 0) and controls set (1)
    bool transDoing = false;
    int transLevelAt = 3, transDubAt = 0, transSpaceAt = 2;
    std::array<juce::String, 2> transRef;               // (a slot's file as the set's file said it, when it could not be found: kept, and written back)
    bool transDefer (TransPend);
    void transApply();
    void finishApply();
    juce::var transToVar() const;
    void transFromVar (const juce::var&);
    double arrZero = 0.0;               // the song position at which the arrangement's first bar begins
    double glideOver = -1.0;            // a recall travelling over a time of its own (below 0: by GLIDE)
    Snapshot arrEditWas;                // EDIT: the rig as it was brought, to tell what was changed
    bool arrBringNext = false;          // FROM HERE while the clock runs: the part that comes in is brought with all that came before it
    double recallGlide() const          { return glideOver >= 0.0 ? glideOver : glideBeats(); }
    void arrRecall (int part, double beats);
    double arrNotesCap (int part) const;        // (how long after its line a part's notes may wait for its MORPH: a bar before its end)
    double notesCap = -1.0;             // (an arrangement's part being recalled: its notes at its morph's end, but no later than this many beats
                                        // after its line, a bar before the part ends; -1: a recall by hand, at the morph's end. The hundred and twentieth build)
    juce::var arrToVar() const;
    void arrFromVar (const juce::var&);
    juce::NamedValueSet arrMore;
    struct Print;
    std::shared_ptr<Print> print;       // (shared: it is let go where it is not known in full)
    void printEnd (bool keep, const juce::String& why);
    std::vector<std::pair<juce::String, juce::var>> defsKept;      // every definition the file has held, by print
    juce::String idInFile;
    std::array<Engine::SetupState, 2> retInit;
    Engine::SetupState busInit;
    Engine::SetupState masterCompInit;      // the master's compressor as it opens (its CONFIG is kept with the set, not with a snapshot)
    void compStart (Engine::Target t, int which);      // a compressor's START FROM chosen by hand: its times, ratio, knee and filter go there
    double glideBeats() const;

    std::vector<float> base, offset;
    // What a stack moves is kept in full beside the figure it is written down as: a turn far finer than that figure can say is
    // not lost, and hours of them come to what they should. Each holds only while the figure is still the one it was written as.
    std::vector<double> fine;                               // base's
    double fineOf (int i) const         { const double d = fine[(size_t) i]; return (float) d == base[(size_t) i] ? d : (double) base[(size_t) i]; }
    void baseTo (int i, double v)       { fine[(size_t) i] = v; base[(size_t) i] = (float) v; }
    struct Fine { double d = 0.0; float said = -1.0e9f; double of (float now) const { return now == said ? d : (double) now; } void is (double v, float written) { d = v; said = written; } };
    struct FineStep { double vel = 0.0, gate = 0.0; Step said; bool ours = false; };
    std::array<std::array<FineStep, kMaxSteps>, kLanes> fineSteps;
    std::array<std::map<int, Fine>, kLanes> fineLocks;      // (by step * 256 + control)
    std::array<std::array<std::array<Fine, 3>, Engine::kEqBands>, kLanes> fineEq;
    std::vector<Fine> fineCells;                            // (the inserts' knobs, by control)
    std::array<TravelRun, 16> runs;
    bool byTravel = false;                                  // (the turn being made is a travel's)
    void stackTo (int k, double v);
    bool sweepLocks (int lane, Pattern&, const Pattern& to, double f);
    float cellDown (int lane, int slot, int cell, float now, double by);
    void travelBegin (int k);
    void travelTo (int k, double p);
    void stackMoreFrom (MacroKnob&, const juce::var&) const;
    static bool takesControl (const Scope&, int ctl);       // whether a snapshot of a stack, with those parts chosen for it, takes that control
    void travelsNew();                                      // other knobs in the chassis: every travel as it starts
    void togetherApply(); void togetherGround();
    std::vector<double> ground, groundSaid;
    // (a hand's: of a lane, and of one of its shared controls (k) or of an instrument's own parameter by its name, wherever the
    // instrument that is in has it; at: the control that is now, or -1 while that instrument is not in)
    struct Trim { int lane = 0, k = 0, cfg = -1; const char* id = nullptr; int at = -1; double by = 0.0; bool eases = false; double from = 0.0, since = 0.0; };
    static constexpr int kTrimsMost = 96;                   // (every one there can be: four tracks, five shared and six of each of three instruments, and those not in keep theirs)
    std::array<Trim, kTrimsMost> trim; int trims = 0;
    std::vector<float> trimNow;                             // by control, for applyMorph
    int trimPlace (const Trim&) const;
    int trimOf (int ctl) const;                             // which of them is on a control (-1: none)
    void trimDrop (int n);
    double handUnder (int d) const;                         // where it would be with nothing added, as far past an end as that goes
    void trimsPlace();                                      // each to the control it is of now
    void trimWatch();
    double trimClock() const { return trimClockForTests >= 0.0 ? trimClockForTests : juce::Time::getMillisecondCounterHiRes(); }
    float lands (int i) const { return juce::jlimit (0.0f, 1.0f, base[(size_t) i] + offset[(size_t) i] + trimNow[(size_t) i]); }      // where a sound knob is to be: the scene, the macros, the hand
    struct TrimTimer : juce::Timer { explicit TrimTimer (Session& x) : s (x) {} void timerCallback() override { s.trimTick(); } Session& s; };
    TrimTimer trimTimer { *this };
    struct TravelTimer : juce::Timer { explicit TravelTimer (Session& x) : s (x) {} void timerCallback() override { s.travelTick(); } Session& s; };
    TravelTimer travelTimer { *this };
    struct RoomTimer : juce::Timer { explicit RoomTimer (Session& x) : s (x) {} void timerCallback() override { s.roomSettle (0); } Session& s; };
    RoomTimer roomTimer { *this };
    bool roomWait = false; Engine::Room roomNext; juce::String roomWhy;
    void moduleRoomPut (int index, const juce::var& room);
    juce::var roomNow() const, roomPlain() const, roomSamples (int index) const;
    void roomEdited (const juce::String& id, float v), roomKept(), roomLoad();
    void travelWatch();                                     // the timer on or off
    std::vector<float> learnBase;       // the scene under the knobs as it stood when LEARN was pressed
    struct CfgTouched { Engine::Target t; juce::String id; float from = 0.0f; };
    std::vector<std::array<float, kMaxSteps>> learnVel;     // (the hundred and seventieth build) every lane's steps' velocities as LEARN began (a dark step: -1)
    std::vector<std::array<bool, kMaxSteps>> learnVelHit;   // (and which of them a hand has turned since: only those are taught)
    void learnVelNow();
public:
    void learnVelTouch (int lane, int step) { if (learning >= 0 && lane >= 0 && lane < (int) learnVelHit.size() && step >= 0 && step < kMaxSteps) learnVelHit[(size_t) lane][(size_t) step] = true; }
private:
    std::vector<CfgTouched> learnCfg;   // (the hundred and sixty-first build) the CONFIG values set by hand since LEARN, where each stood
    std::vector<Engine::CfgRow> cfgRowsSent; static constexpr int kHandRow = -2;
    bool cfgSent = false;
    float learnWas = 0.0f;              // where the knob being taught stood
    bool dirty = false, useDisk = true;
    juce::ThreadPool clipWriter { 1 };
    juce::ThreadPool logWriter { 1 };
    juce::String logRun;                // (this run's own mark in a line's name)
    int logCount = 0;
    bool logRunWas = false;             // (the clock as the log last saw it)
    const char* logFrom = nullptr;      // (what a recall about to be made is from: a stack knob's press)
    int logKnob = -1;
    bool cueDo (juce::int64 id);
    juce::int64 cueId = 0;
    juce::int64 cueScopeFor = 0; Scope cueScope;                // (the scope a cue of that snapshot is narrowed to)
    int cueNotesWish = -1;                                      // (and whether its recall would bring its notes: -1 as NOTES is set)
    bool cueByRig = false;
    Profile nowProfile;
    juce::uint32 nowAt = 0;
    // the clips handed to the engine: each kept until a second after it was replaced
    std::vector<std::pair<std::unique_ptr<Engine::CueClip>, juce::uint32>> cueKept;
    void pruneCues();
    void keepClip (juce::int64 id, const Engine::Heard&);
    struct Waiting { juce::int64 id = 0; juce::uint32 stamp = 0; bool hasBefore = false; Engine::Heard before; };
    std::vector<Waiting> waiting;       // snapshots whose sound has not settled yet
    void settle (juce::int64 id, const Engine::Heard&, bool steady);
    juce::uint32 savedAt = 0;
};
int authoringCli (const juce::StringArray& args);     // SF-000 --authoring ...: Authoring.cpp, docs/authoring/CLI.md
} // namespace sf0
