#pragma once
// SF-000: THE BRIDGE (the hundred and seventy-sixth and seventy-seventh builds).
//
// How a tool outside the instrument works with it while it runs. Two things:
//
//   Authoring   the drafts. A draft is a copy of a snapshot and a module, worked on in the second rig (CueRig.h) so that
//               it is heard as the instrument would play it and nothing of the set that is playing is touched. This owns
//               the draft's document (what it began from, what has been asked of it since), asks the rig, and puts what
//               comes of it into the library through the exchange (Exchange.cpp): whole or not at all.
//   Bridge      the door. An HTTP service on this computer alone (127.0.0.1), with the pages of the reference tool, that
//               says what a tool sends as calls on Authoring and the session. Nothing is done for a caller it has not let
//               in: a secret made here for one use, exchanged for a token.
//
// The public description is docs/authoring/PROTOCOL.md; this is what it describes. Authoring is the message thread's.
// The bridge has threads of its own, and nothing of the session or the rig is touched on them: each call goes over to the
// message thread and its answer comes back.
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace sf0
{
class Engine;
class Session;
class CueRig;

class Authoring : private juce::Timer
{
public:
    Authoring (Engine&, Session&, CueRig&, const juce::File& draftsDir);
    ~Authoring() override;

    using Then = std::function<void (const juce::var&)>;
    static constexpr int kApiVersion = 1;
    const juce::String serverEpoch;                 // this run of the instrument: what a tool held from another run is not this one's

    juce::var capabilities() const;
    // ---- drafts (one at a time)
    juce::var drafts() const;                       // { active, recoverable }
    juce::var draftInfo() const;                    // the active one as a tool sees it (void: none)
    void open (const juce::var& request, const juce::String& client, Then);
    void close (const juce::String& id, const juce::String& lease, bool keep, Then);
    void takeover (const juce::String& id, const juce::String& client, Then);
    void command (const juce::String& id, const juce::String& lease, const juce::var& body, Then);
    void audition (const juce::String& id, const juce::String& lease, const juce::var& body, Then);
    void addSnapshots (const juce::String& id, const juce::String& lease, const juce::var& body, Then);
    void save (const juce::String& id, const juce::String& lease, const juce::var& body, Then);
    void exportDraft (const juce::String& id, const juce::String& lease, const juce::var& body, Then);
    void catalog (const juce::String& id, const juce::var& filter, Then);
    juce::var operation (const juce::String& requestId) const;     // what a save or an import that was asked for came to (void: not known)
    void remember (const juce::String& requestId, const juce::var& result);
    // a caller is there (it asked something, or its events are open): a draft whose owner has gone quiet stops sounding
    void seen (const juce::String& client);
    void rigChanged();                              // the second rig came up or went
    std::function<void (const juce::var& event)> onEvent;

    static juce::var error (const char* code, const juce::String& message, const juce::var& details = {}, bool recoverable = true);

private:
    struct Draft
    {
        juce::String id, lease, owner, sourceUid, sourceName, moduleId, moduleName, moduleSpec, state { "preparing" }, reason, route;
        juce::int64 source = 0;
        juce::var checkpoint;
        std::vector<juce::var> commands;            // what has been asked of it and changed it, in order: { op, args }
        int rev = 0, rigRev = 0, heardRev = 0, rigMs = 0;
        int moduleRev = 0;                          // the revision the library had of the draft's module when the draft last read or wrote it (0: it had none)
        bool playing = false, learning = false, replaying = false, fileStale = false;
        int learningFader = 0;
        juce::uint32 seenAt = 0, staleAt = 0;
        std::map<juce::String, int> gestures;       // a gesture's last sequence number taken
    };
    void timerCallback() override;
    void say (const char* type, const juce::var& more = {});
    juce::var auditionVar() const;
    bool own (const juce::String& id, const juce::String& lease, const Then&);     // false: answered with why
    void begin (bool replay, Then);
    void replayNext (size_t at, Then);
    void runOp (const juce::String& op, const juce::var& args, bool record, const juce::String& gesture, Then);
    void record (const juce::String& op, const juce::var& args, const juce::var& result, const juce::String& gesture);
    void stopSound();
    juce::File fileOf (const juce::String& id, const char* what) const;
    void writeCommands();
    void keepSaves();

    Engine& engine;
    Session& ses;
    CueRig& rig;
    juce::File draftsDir;
    std::unique_ptr<Draft> draft;
    std::vector<std::pair<juce::String, juce::var>> results;       // what the last saves and imports came to, by request id
    double askLast = 0.0, askMean = 0.0, askMost = 0.0; int asks = 0;      // how long the rig takes to answer one thing asked of it (ms): the last, on average, at the most
    JUCE_DECLARE_WEAK_REFERENCEABLE (Authoring)
    JUCE_DECLARE_NON_COPYABLE (Authoring)
};

class Bridge
{
public:
    // runtimeDir: where bridge.json is written (where it listens, and the secret a program on this computer lets itself in with)
    Bridge (Engine&, Session&, CueRig&, const juce::File& runtimeDir, int preferredPort = 47800);
    ~Bridge();
    bool up() const                                 { return port > 0; }
    int portNow() const                             { return port; }
    juce::String url() const                        { return "http://127.0.0.1:" + juce::String (port) + "/"; }
    juce::String launchUrl();                       // the reference tool's page, with a secret good for one use and a minute
    bool openInBrowser();
    juce::String says() const;                      // one line for SET UP
    Authoring& authoring()                          { return *host; }
    juce::String nativeSecretForTests() const       { return nativeSecret; }
    juce::String issueLaunchSecret();

    struct Request { juce::String method, path, query; juce::StringPairArray headers; juce::MemoryBlock body; };
    struct Reply { int status = 200; juce::String type { "application/json" }; juce::MemoryBlock body; bool events = false; juce::String client; };

private:
    class Listener;
    class Conn;
    struct Token { juce::String kind; juce::uint32 madeAt = 0, seenAt = 0; };
    using Finish = std::function<void (Reply)>;
    Reply handle (const Request&, Conn&);
    Reply staticFile (const juce::String& path) const;
    void api (const Request&, const juce::String& route, const juce::String& client, Finish);      // message thread
    juce::String authorised (const Request&, Reply& refusal);      // the caller's token's name ("": refused, and why is in refusal)
    void broadcast (const juce::var& event);
    static Reply json (const juce::var&, int status = 0);
    static Reply refuse (int status, const char* code, const juce::String& message);

    Engine& engine;
    Session& ses;
    CueRig& rig;
    std::unique_ptr<Authoring> host;
    juce::File runtimeDir;
    int port = 0;
    juce::String nativeSecret;
    juce::CriticalSection lock;                     // tokens, secrets, connections
    std::map<juce::String, Token> tokens;
    std::map<juce::String, juce::uint32> launchSecrets;
    std::unique_ptr<Listener> listener;
    juce::OwnedArray<Conn> conns;
    std::atomic<juce::int64> eventSeq { 0 };
    JUCE_DECLARE_WEAK_REFERENCEABLE (Bridge)
    JUCE_DECLARE_NON_COPYABLE (Bridge)
};
} // namespace sf0
