#pragma once
// The box's side of Mini-J Remote (RemoteLink.h): who is playing it from the network, what their hands did, and the lights and
// words sent back. The sockets have a thread of their own; hands come out on the message thread. Nothing here waits for anyone:
// a remote that does not take what it is sent is let go.
#include "RemoteLink.h"
#include <juce_events/juce_events.h>
#include <array>
#include <atomic>
#include <deque>
#include <functional>
#include <string>
#include <vector>

namespace sf0
{
class RemoteHost : private juce::Thread, private juce::AsyncUpdater
{
public:
    explicit RemoteHost (int port = rl::kPort, int webPort = 0);     // (webPort: where the page is served: 0 it is not, -1 any)
    ~RemoteHost() override;
    int port() const                    { return at.load(); }          // (0: it could not be had)
    int webPort() const                 { return webAt.load(); }
    int players() const                 { return joined.load(); }

    // ---- the hands (message thread)
    std::function<void (int c, bool down)> onKnob, onKey;
    std::function<void (int c)> onKnobGone;             // (whoever had it down is gone: it is up, and that was no press)
    std::function<void (int c, float by)> onTurn;
    std::function<void (int c, float to)> onFader;
    std::function<void()> onRun, onNext;
    std::function<void (int, const juce::String&)> onPick, onDrop;
    // a module's file, whole: it is the owner's now, in a folder of its own, to be put away with the folder. Say what became of it with fileIs
    std::function<void (const juce::File&, int who)> onFile;
    void fileIs (int who, rl::FileIs, const juce::String& words);
    std::function<void (int what, int figure, const juce::String&)> onSound;           // rl::SoundDo
    std::function<void (int what, bool hidden, const juce::String& ssid, const juce::String& word)> onNet;      // rl::NetDo
    void logsIn (const juce::File& f)     { const juce::ScopedLock g (showLock); logs = f; }        // what /report is made of
    std::function<void (int what)> onUpdate;            // rl::UpdateDo
    std::function<void (const juce::String&)> onSay;

    // ---- what it shows (message thread, as often as it likes: only what has changed goes out)
    void lights (const uint8_t* rgb);
    void face (const rl::Face&);
    void col (int c, const rl::Col&);
    void modules (const juce::StringArray&);
    void sound (const rl::Sound&);
    void update (const rl::Update&);
    void net (const rl::Net&);

private:
    struct Ev { uint8_t type; int c; float v; int who; juce::String text, more {}; };
    struct Player
    {
        int fd = -1, id = 0; mjl::Reader in; std::vector<uint8_t> out; juce::uint32 heard = 0, spoke = 0; bool met = false; uint8_t seq = 0; juce::String name;
        juce::uint32 windowAt = 0; int inWindow = 0;
        // a browser: first it asks for something (http), and one that asks to stay speaks in WebSocket frames
        enum Way { wire, http, ws } way = wire; std::string asked; bool ends = false;
        struct { int have = 0; uint8_t head[14] {}; juce::uint64 left = 0; uint8_t mask[4] {}; int op = 0; juce::uint32 at = 0; } fr;
        std::unique_ptr<juce::FileOutputStream> file; juce::uint32 fileLeft = 0, fileCrc = 0, crcNow = 0; bool busy = false;      // (busy: one is being sent, or waits)
        ~Player() { if (file != nullptr) { const auto d = file->getFile().getParentDirectory(); file = nullptr; d.deleteRecursively(); } }
    };
    void run() override;
    juce::File logs; juce::MemoryBlock report() const;
    juce::uint32 addressOf (const Player&) const; std::vector<std::pair<juce::uint32, juce::uint32>> shown;      // (who has been on the page, and when last)
    void browser (Player&, const char*, int n, juce::uint32 now);
    void answer (Player&);
    void handleAsyncUpdate() override;
    void take (Player&, juce::uint32 now);
    void send (Player&, uint8_t type, const uint8_t*, int n);
    void everything (Player&);
    void letGo (int who);
    void event (Ev);
    void sendUpdate (Player&); void sendNet (Player&);
    void refuse (Player&, const juce::String& why);
    void wake();

    std::atomic<int> at { 0 }, joined { 0 };
    std::atomic<int> webAt { 0 };
    int web = -1, listener = -1, asks = -1, pipes[2] { -1, -1 }, nextId = 1;
    std::vector<std::unique_ptr<Player>> players_;
    juce::CriticalSection showLock; std::array<uint8_t, mjl::kLights * 3> rgb {}; rl::Face faceNow; std::array<rl::Col, 4> cols; juce::StringArray names;
    struct Answer { int who; rl::FileIs how; juce::String words; }; std::vector<Answer> answers;
    bool rgbNew = false, faceNew = false, namesNew = false, soundNew = false; bool updateNew = false, netNew = false; rl::Net netNow; rl::Update updateNow; rl::Sound soundNow; std::array<bool, 4> colNew {};
    juce::CriticalSection evLock; std::deque<Ev> evs;
    std::vector<std::array<int, 3>> held;       // (message thread) who, 0 a knob or 1 a key, which
};
}
