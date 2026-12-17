#pragma once
// A cue that is the rig (DECISIONS 595 on). What plays in the headphones for a snapshot was the
// four bars recorded when it was taken: that day's notes and tempo, all of the rig whatever keys
// were out, the master as it stood. This is a second rig, made what the first is now and then
// given the recall the cue stands for, and its own sound is what plays.
//
// It runs in a process of its own (this same program, started with a flag): it has its own
// memory, its own copy of the suite's bus, and its own core. Nothing it does can reach the set:
// if it is slow, late or gone, the headphones fall silent or go back to the clips, and the first
// rig's audio thread has done nothing but read a block of shared memory (CueShared.h).
//
//   CueRig     in the instrument: starts the second process, hands it each cue, knows if it is there
//   CueWorker  in the second process: the rig, and the thread that renders it in step with the first
#include <juce_events/juce_events.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <functional>
#include <memory>
#include <map>
#include "CueShared.h"

namespace sf0
{
class Engine;
class Session;

// The shared block: made under a name by the instrument, opened by that name in the second process.
class CueMemory
{
public:
    CueMemory() = default;
    ~CueMemory();
    bool create();                                  // a new one, cleared
    bool open (const juce::String& name);
    void forgetName();                              // (the maker's: once the other side has it open the name is no longer needed, and nothing is left behind)
    CueShared* get() const                          { return data; }
    const juce::String& name() const                { return shmName; }

private:
    CueShared* data = nullptr;
    juce::String shmName;
    bool named = false;
    JUCE_DECLARE_NON_COPYABLE (CueMemory)
};

class CueRig : private juce::ChildProcessCoordinator,
               private juce::Timer
{
public:
    CueRig (Engine&, Session&);
    ~CueRig() override;

    // Starts the second process (the audio must be prepared: it is told the rate). Nothing waits for it: until it
    // answers, up() is false and a cue is a clip.
    void start();
    void stop();
    bool up() const                                 { return state == ready; }
    // A cue: that snapshot as its recall would leave the rig now. False: no second rig (the caller plays the clip).
    bool play (juce::int64 id, juce::uint32 lanes, bool notes);
    void quiet();
    // One line for SET UP: whether it is there, how long its last cue took to be ready, what it costs.
    juce::String says() const;
    int lastReadyMs() const                         { return readyMs; }
    int cuesPlayed() const                          { return played; }
    std::function<void()> onChange;                 // it came up, went, or a cue fell back to its clip

    // ---- A DRAFT (the hundred and seventy-sixth build; Bridge.h, docs/authoring): the second rig held for a tool's draft.
    // It is given a state to begin from (Session::draftState) and then asked things one at a time (Session::authoringDo and
    // a few of its own: transport, checkpoint, restore, status, addSnapshots), each answered. While a draft holds it, a
    // snapshot's cue is its clip (play() says no): the rig is one thing's at a time, and whose is said, not left to which
    // asked last. Nothing here waits: an answer comes to `then` on the message thread, or an error if the rig goes.
    using Then = std::function<void (const juce::var& answer)>;
    bool draftHeld() const                          { return draftOn; }
    bool leftOff() const                            { return state == gone && starts >= 4; }       // it went, and is not being tried again
    bool idle() const                               { return state == off; }                       // it is not running, and nothing is starting it
    void draftOpen (const juce::var& state, juce::int64 source, Then then);       // takes the rig for a draft (started if it is not up)
    void draftAsk (const juce::String& op, const juce::var& args, Then then);
    void draftHear (bool on);                       // its sound to the headphones (and wherever the engine sends the cue), or not
    bool draftHeard() const                         { return draftOn && hearing; }
    void draftClose();                              // the rig is a cue's again
    int draftSerial() const                         { return draftOn ? serial : 0; }
    float load() const                              { auto* f = mem != nullptr ? mem->get() : nullptr; return f != nullptr ? f->load.load() : 0.0f; }
    std::function<void (const juce::String& why)> onDraftLost;     // the rig went while a draft held it (it is started again; the draft is whoever's to give back)

    static juce::String uid()                       { return "sf000cue"; }
    void killForTests();                            // the second process dies where it stands

private:
    void handleMessageFromWorker (const juce::MemoryBlock&) override;
    void handleConnectionLost() override;
    void timerCallback() override;
    void took (const juce::String& text);
    void lost (const juce::String& why);
    void send (const juce::var&);
    void endWorker();                               // the second process is told to go, and made to if it does not

    Engine& engine;
    Session& ses;
    enum State { off, starting, ready, gone } state = off;
    std::unique_ptr<CueMemory> mem;
    std::vector<std::unique_ptr<CueMemory>> retired;        // (blocks the audio thread may still be reading: kept until this object goes)
    double openedRate = 0.0;
    int serial = 0, awaiting = 0, readyMs = 0, played = 0, fellBack = 0, starts = 0, workerPid = 0;
    juce::uint32 sentAt = 0, startedAt = 0, goneAt = 0;
    juce::int64 lastId = 0; juce::uint32 lastLanes = 0, lastChanges = 0, lastStamp = 0; bool lastNotes = false;
    bool skipOnce = false;
    juce::String why;
    bool draftOn = false, hearing = false;
    int asked = 0;
    std::map<int, Then> waiting;                    // what has been asked and not answered, by its number
    juce::var draftPending; juce::int64 draftPendingSource = 0; Then draftPendingThen;     // a draft asked for before the rig was up
    void draftSend();
    void draftFail (const juce::String& code, const juce::String& message);
    JUCE_DECLARE_WEAK_REFERENCEABLE (CueRig)
    JUCE_DECLARE_NON_COPYABLE (CueRig)
};

class CueWorker : private juce::ChildProcessWorker,
                  private juce::Thread
{
public:
    CueWorker();
    ~CueWorker() override;
    // Is this process to be the second rig (the flag the instrument starts it with is on its command line)?
    static bool wanted (const juce::String& commandLine);
    bool begin (const juce::String& commandLine);

private:
    void handleMessageFromCoordinator (const juce::MemoryBlock&) override;
    void handleConnectionLost() override;
    void run() override;
    void took (const juce::String& text);
    void say (const juce::var&);
    void rest();                                    // the render thread is between buffers and stays there until play is set again

    static constexpr int kBlock = 128;
    CueMemory mem;
    std::unique_ptr<Engine> engine;
    std::unique_ptr<Session> ses;
    double rate = 48000.0;
    std::atomic<bool> play { false }, resting { true };
    std::atomic<int> serialNow { 0 }, arrived { 0 };
    // a draft's: how many things asked of it have changed it, and how many of those the rendering has had a buffer of since
    std::atomic<int> revDone { 0 }, revHeard { 0 };
    bool drafting = false;
    std::map<juce::String, juce::var> kept;         // a draft's checkpoints: the whole rig, by name
    juce::var doOwn (const juce::String& op, const juce::var& args, bool& own);
    JUCE_DECLARE_WEAK_REFERENCEABLE (CueWorker)
    JUCE_DECLARE_NON_COPYABLE (CueWorker)
};
} // namespace sf0
