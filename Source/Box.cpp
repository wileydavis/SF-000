#include "Box.h"
#include "Midi.h"
#include "LinkSync.h"
#if JUCE_LINUX || JUCE_MAC
 #include <fcntl.h>
 #include <poll.h>
 #include <signal.h>
 #include <termios.h>
 #include <unistd.h>
#endif

namespace sf0
{
using namespace mjl;

// ==================================================================================== the Pi's own state
// Read every two seconds by a thread that may be kept waiting for it: the processor's temperature and speed, and what the
// firmware says of the supply (vcgencmd get_throttled: bit 0 too low a voltage now, 1 slowed, 2 throttled, 3 too hot; the same,
// sixteen higher, since it started).
struct Box::Pi : juce::Thread
{
    Pi() : juce::Thread ("Mini-J watch") { startThread (juce::Thread::Priority::low); }
    ~Pi() override { stopThread (4000); }
    void run() override
    {
        const bool asks = juce::File ("/usr/bin/vcgencmd").existsAsFile();
        while (! threadShouldExit())
        {
            tempC = (float) juce::File ("/sys/class/thermal/thermal_zone0/temp").loadFileAsString().getIntValue() / 1000.0f;
            mhz = juce::File ("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq").loadFileAsString().getIntValue() / 1000;
            if (asks)
            {
                juce::ChildProcess p;
                if (p.start ("/usr/bin/vcgencmd get_throttled") && p.waitForProcessToFinish (1500))
                    throttled = p.readAllProcessOutput().fromFirstOccurrenceOf ("0x", false, true).getHexValue32();
            }
            wait (2000);
        }
    }
    std::atomic<float> tempC { 0.0f }; std::atomic<int> mhz { 0 }, throttled { -1 };
};

// The power button, or the system shutting down, asks the program to end (SIGTERM): it is ended in order, its session saved.
static std::atomic<bool> told { false };

// ==================================================================================== made and put away
Box::Box (Engine& e, Session& s, Setup su) : juce::Thread ("Mini-J wire"), panel (s), eng (e), ses (s), set (std::move (su))
{
    logT0 = juce::Time::getMillisecondCounterHiRes();
    if (set.logs != juce::File() && set.logs.createDirectory())
    {
        auto old = set.logs.findChildFiles (juce::File::findFiles, false, "box-*.jsonl");
        old.sort();
        for (int i = 0; i < old.size() - 30; ++i) old[i].deleteFile();
        log = set.logs.getNonexistentChildFile ("box-" + juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S"), ".jsonl", false).createOutputStream();
        if (log != nullptr) pi = std::make_unique<Pi>();
    }
    if (set.firmware.existsAsFile() && set.firmware.loadFileAsData (image)) imageVersion = mjb::versionIn ((const uint8_t*) image.getData(), (uint32_t) image.getSize());
    for (auto& p : set.ports) { auto n = std::make_unique<Port>(); n->name = p; ports.push_back (std::move (n)); }

    panel.onSay = [this] (const juce::String& w) { say (w); };
    panel.onRun = [this] { eng.setRunning (! eng.isRunning()); say (eng.isRunning() ? "RUN" : "STOP"); };
    panel.onNextModule = [this]
    {
        const int n = (int) ses.modules.size(), at = ses.moduleIndex();
        for (int i = 1; i < n; ++i)
            if (ses.moduleLoad ((at + i) % n)) { say ("MODULE " + ses.moduleName()); break; }
        moduleShown = true; moduleShownAt = juce::Time::getMillisecondCounter(); moduleShownN = juce::jmax (0, ses.moduleIndex());       // (one module only: its own number again)
    };
    say ("started; the firmware here is " + (imageVersion < 0 ? juce::String ("none") : juce::String (imageVersion)));
    startThread (juce::Thread::Priority::high);
    startTimerHz (60);
}

Box::~Box()
{
    stopTimer();
    signalThreadShouldExit(); stopThread (3000);
    cancelPendingUpdate();
    panel.letGo();
    // (dark as it goes, so a box that has been shut down looks it)
    uint8_t none[kLights * 3] {};
    send (tLights, none, sizeof (none));
   #if JUCE_LINUX || JUCE_MAC
    for (auto& p : ports) if (p->fd >= 0) { ::tcdrain (p->fd); ::close (p->fd); }
   #endif
    say ("ended");
    pi = nullptr;
}

void Box::endWhenTold()
{
   #if JUCE_LINUX || JUCE_MAC
    for (int s : { SIGTERM, SIGINT, SIGHUP }) ::signal (s, [] (int) { told = true; });
   #endif
}

void Box::say (const juce::String& what)
{
    const juce::ScopedLock g (logLock);
    if (log == nullptr) return;
    auto* o = new juce::DynamicObject();
    o->setProperty ("t", juce::roundToInt ((juce::Time::getMillisecondCounterHiRes() - logT0) / 10.0) / 100.0);
    o->setProperty ("say", what);
    log->writeText (juce::JSON::toString (juce::var (o), true) + "\n", false, false, nullptr);
    log->flush();
}

// ==================================================================================== the wire
void Box::openPorts (juce::uint32 now)
{
   #if JUCE_LINUX || JUCE_MAC
    if (set.findUsb)
        for (auto& f : juce::File ("/dev/serial/by-id").findChildFiles (juce::File::findFiles, false, "*Mini-J*"))
        {
            bool have = false;
            for (auto& p : ports) have = have || p->name == f.getFullPathName();
            if (! have) { auto n = std::make_unique<Port>(); n->name = f.getFullPathName(); const juce::ScopedLock g (portLock); ports.push_back (std::move (n)); }
        }
    for (auto& p : ports)
    {
        if (p->fd >= 0 || (p->triedAt != 0 && now - p->triedAt < 1000)) continue;
        p->triedAt = now;
        const int fd = ::open (p->name.toRawUTF8(), O_RDWR | O_NOCTTY | O_NONBLOCK);
        if (fd < 0) continue;
        termios t {};
        if (::tcgetattr (fd, &t) == 0)
        {
            ::cfmakeraw (&t);
            t.c_cflag |= CLOCAL | CREAD; t.c_cflag &= ~(tcflag_t) (CSTOPB | CRTSCTS);
           #if JUCE_LINUX
            ::cfsetspeed (&t, B1000000);
           #else
            ::cfsetspeed (&t, B115200);     // (the bench, over USB: any speed is the same)
           #endif
            ::tcsetattr (fd, TCSANOW, &t);
            ::tcflush (fd, TCIOFLUSH);
        }
        { const juce::ScopedLock g (portLock); p->fd = fd; if (live == nullptr) live = p.get(); }
        say ("opened " + p->name);
        uint8_t w[8]; const int n = encode (w, tAsk, 0, nullptr, 0);
        (void) ! ::write (fd, w, (size_t) n);
    }
   #else
    juce::ignoreUnused (now);
   #endif
}

void Box::send (juce::uint8 type, const juce::uint8* p, int n)
{
   #if JUCE_LINUX || JUCE_MAC
    const juce::ScopedLock g (portLock);
    if (live == nullptr || live->fd < 0) return;
    uint8_t w[kMaxWire];
    const int len = encode (w, type, seq++, p, n);
    // (all of it or none: what the port has no room for now is dropped, and the next says it all again)
    int done = 0;
    for (int tries = 0; done < len && tries < 20; ++tries)
    {
        const auto k = ::write (live->fd, w + done, (size_t) (len - done));
        if (k > 0) { done += (int) k; continue; }
        if (done == 0) return;
        pollfd f { live->fd, POLLOUT, 0 }; ::poll (&f, 1, 2);
    }
   #else
    juce::ignoreUnused (type, p, n);
   #endif
}

void Box::run()
{
   #if JUCE_LINUX || JUCE_MAC
    uint8_t in[1024];
    while (! threadShouldExit())
    {
        auto now = juce::Time::getMillisecondCounter();
        openPorts (now);
        std::vector<pollfd> f; std::vector<Port*> who;
        for (auto& p : ports) if (p->fd >= 0) { f.push_back ({ p->fd, POLLIN, 0 }); who.push_back (p.get()); }
        if (f.empty()) wait (50); else ::poll (f.data(), (nfds_t) f.size(), 20);
        now = juce::Time::getMillisecondCounter();
        for (size_t i = 0; i < f.size(); ++i)
        {
            auto& p = *who[i];
            if ((f[i].revents & POLLIN) != 0)
            {
                const auto n = ::read (p.fd, in, sizeof (in));
                for (int k = 0; k < (int) n; ++k) if (p.in.byte (in[k])) frame (p, now);
            }
            if ((f[i].revents & (POLLERR | POLLHUP | POLLNVAL)) != 0)       // (a USB lead pulled out)
            {
                const juce::ScopedLock g (portLock);
                ::close (p.fd); p.fd = -1; p.triedAt = now;
                if (live == &p) { live = nullptr; for (auto& o : ports) if (o->fd >= 0) live = o.get(); }
                say ("lost " + p.name);
            }
        }
        int b = 0; for (auto& p : ports) b += (int) p->in.bad;
        bad = b;
        updateTick (now);
        if (now - loggedAt >= 1000) { loggedAt = now; logTick(); }
    }
   #endif
}

void Box::frame (Port& p, juce::uint32 now)
{
    const auto& r = p.in;
    if (r.type >= 16) return;                                               // (its own words back: a wire joined to itself)
    p.goodAt = now;
    { const juce::ScopedLock g (portLock); if (live != &p && (live == nullptr || now - live->goodAt > 300)) live = &p; if (live != &p) return; }
    heardAt = now == 0 ? 1 : now;
    if (r.type == tState)
    {
        State s; if (r.size != kStateSize || ! get (r.payload, r.size, s)) return;
        { const juce::ScopedLock g (qLock); if (q.size() > 256) q.pop_front(); q.push_back ({ s, now }); }
        triggerAsyncUpdate();
    }
    else if (r.type == tHello)
    {
        Hello h; if (! get (r.payload, r.size, h)) return;
        if (h.protocol != kProtocol) say ("the board speaks another version of the link (" + juce::String (h.protocol) + ")");
        if (version.exchange (h.version) != h.version || upState == upWait) say ("board " + juce::String::toHexString ((int) h.id) + ", firmware " + juce::String (h.version));
        if (upState == upWait) { if (h.version == imageVersion) { upState = upNone; say ("the board has its new firmware"); } }
        else if (upState == upNone && ! updateTried && imageVersion >= 0 && h.version != imageVersion && juce::Time::getMillisecondCounterHiRes() - logT0 < 20000.0)
        {
            updateTried = true; upTries = 0; upNext = 0; upAt = now - 1000; upState = upBegin;      // (once, as it starts, and never in the middle of a set)
            say ("giving the board firmware " + juce::String (imageVersion));
        }
    }
    else if (r.type == tHealth) { const juce::ScopedLock g (healthLock); get (r.payload, r.size, health); }
    else if (r.type == tUpdateAck) { Get g { r.payload, r.size }; const auto next = g.u32(); const int how = g.u8(); if (g.ok) updateAck (next, how, now); }
}

// ==================================================================================== a new firmware
void Box::updateAck (juce::uint32 next, int how, juce::uint32 now)
{
    const int st = upState.load();
    if (st == upNone || st == upWait) return;
    if (how == uBad) { upState = upNone; say ("the board refused the firmware: it keeps the one it has"); return; }
    if (how == uWriting) { upState = upWait; upAt = now; return; }
    if (how == uGood) { upState = upGo; upTries = 0; upAt = now - 1000; updateTick (now); return; }
    if (st == upBegin && how != uReady) return;                 // (an answer to something older)
    if (st == upData && next == upNext && how == uReady) return;
    upState = upData; upNext = next; upTries = 0; upAt = now - 1000;
    updateTick (now);
}
void Box::updateTick (juce::uint32 now)
{
    const int st = upState.load();
    if (st == upNone) return;
    if (st == upWait) { if (now - upAt > 15000) { upState = upNone; say ("the board has not come back with its new firmware"); } return; }
    if (now - upAt < 600) return;
    if (++upTries > 12) { upState = upNone; say ("the board stopped answering: its firmware is the one it had"); return; }
    upAt = now;
    uint8_t p[kMaxPayload]; Put w { p };
    const auto* d = (const uint8_t*) image.getData(); const auto size = (uint32_t) image.getSize();
    if (st == upBegin) { w.u32 (size); w.u32 (crc32 (d, size)); send (tUpdateBegin, p, w.n); }
    else if (st == upData)
    {
        const uint32_t n = juce::jmin ((uint32_t) kChunk, size - juce::jmin (size, upNext));
        w.u32 (upNext); memcpy (p + 4, d + upNext, n); send (tUpdateData, p, 4 + (int) n);
    }
    else send (tUpdateGo, nullptr, 0);
}

// ==================================================================================== the hands
void Box::handleAsyncUpdate()
{
    std::deque<std::pair<State, juce::uint32>> got;
    { const juce::ScopedLock g (qLock); got.swap (q); }
    for (auto& s : got) hands (s.first, s.second);
    if (! got.empty()) lights();
}
void Box::hands (const State& s, juce::uint32 now)
{
    if (onState) onState (s);
    if (! known || s.boot != was.boot)          // a board that has just started: where its knobs and faders are, and nothing done
    {
        const bool first = ! known;
        if (known) panel.letGo();
        known = true; was = s; clicks.fill (0);
        for (int c = 0; c < 4; ++c) { faders[(size_t) c] = Fader(); fader (c, s.fader[c], first); }        // (as the box comes up, its macros are where its faders stand)
        return;
    }
    // Downs, then turns, then ups. A switch that changed more than once since the last word is played through, so that a
    // tap that fell between two words, or whose words were lost, is still a tap.
    std::array<int, kButtons> n {}; std::array<bool, kButtons> down {};
    auto act = [&] (int k, bool d) { if (k < 4) panel.knob (k, d, now); else panel.key (k - 4, d, now); if (d) ++handled[(size_t) (k < 4 ? k : k + 4)]; };
    for (int k = 0; k < kButtons; ++k)
    {
        n[(size_t) k] = (uint8_t) (s.edges[k] - was.edges[k]);
        down[(size_t) k] = (was.buttons >> k & 1) != 0;
        const bool end = (s.buttons >> k & 1) != 0;
        if (((n[(size_t) k] & 1) != 0) != (end != down[(size_t) k])) n[(size_t) k] = end != down[(size_t) k] ? 1 : 0;       // (they do not agree: where it is now, is what counts)
        if (n[(size_t) k] > 6) n[(size_t) k] = 4 + (n[(size_t) k] & 1);
    }
    for (int k = 0; k < kButtons; ++k) if (n[(size_t) k] > 0 && ! down[(size_t) k]) { act (k, true); down[(size_t) k] = true; --n[(size_t) k]; }
    for (int c = 0; c < 4; ++c)
    {
        auto& at = clicks[(size_t) c];
        at += (int16_t) (s.turn[c] - was.turn[c]);
        int by = 0;
        while (at >= 3) { at -= 4; ++by; }      // (whole clicks: at rest between two it does not flicker, and a press that rocks the knob is not a turn)
        while (at <= -3) { at += 4; --by; }
        if (by != 0) { panel.turn (c, (float) by * (panel.mode (c) == MiniPanel::stack ? kStackClick : kClick)); handled[(size_t) c] += std::abs (by); }
    }
    for (int k = 0; k < kButtons; ++k) while (n[(size_t) k] > 0) { down[(size_t) k] = ! down[(size_t) k]; act (k, down[(size_t) k]); --n[(size_t) k]; }
    for (int c = 0; c < 4; ++c) if (s.fader[c] != was.fader[c]) { fader (c, s.fader[c]); ++handled[(size_t) (4 + c)]; }
    was = s;
}
// As the box comes up its faders are the truth: each one's macro goes to where the fader stands (take). After that a fader
// stands where the hand left it, whatever its macro has come to since (another module). It
// takes hold when it comes to where the macro is, and until then its light blinks: nothing ever jumps.
void Box::fader (int c, int raw, bool take)
{
    auto& f = faders[(size_t) c];
    const float to = (float) juce::jlimit (0, kFaderMax, raw) / (float) kFaderMax, from = f.at;
    f.at = to;
    if (! ses.knobLive (c)) { f.picked = false; return; }
    const float is = ses.value (cx::kSnap + c);
    if (f.picked && std::abs (is - f.sent) > 0.004f) f.picked = false;
    if (! f.picked) f.picked = std::abs (to - is) < 0.02f || (from >= 0.0f && (from - is) * (to - is) <= 0.0f);
    f.picked = f.picked || take;
    if (f.picked) { panel.fader (c, to); f.sent = ses.value (cx::kSnap + c); }
}

// ==================================================================================== the lights, and the clock of it all
void Box::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounter();
    if (told.load()) { stopTimer(); say ("told to stop"); if (auto* app = juce::JUCEApplicationBase::getInstance()) app->systemRequestedQuit(); return; }
    const bool up = linked();
    if (up != wasLinked) { wasLinked = up; say (up ? "the board is here" : "the board is gone"); if (! up) panel.letGo(); }
    panel.tick (now);
    for (int c = 0; c < 4; ++c)
    {
        auto& f = faders[(size_t) c];
        if (! ses.knobLive (c)) f.picked = false;
        else if (const float is = ses.value (cx::kSnap + c); std::abs (is - f.sent) > 0.004f) { f.picked = f.at >= 0.0f && std::abs (f.at - is) < 0.02f; if (f.picked) f.sent = is; }
    }
    if (upState == upNone) lights();
    clockTick (now);
    if (now - stickAt >= 1000) { stickAt = now; stickTick(); }
    if (now - audioAt >= 500) { audioAt = now; audioTick(); }
}
void Box::lights()
{
    if (upState != upNone) return;
    static constexpr uint8_t warm[3] = { 255, 214, 160 }, blue[3] = { 0, 120, 255 };
    static constexpr uint8_t slot[4][3] = { { 255, 0, 0 }, { 255, 95, 0 }, { 255, 200, 0 }, { 0, 255, 40 } };      // red, orange, yellow, green
    const auto now = juce::Time::getMillisecondCounter();
    uint8_t w[kLights * 3] {};
    auto put = [&] (int light, const uint8_t* rgb, float v) { v = juce::jlimit (0.0f, 1.0f, v); for (int k = 0; k < 3; ++k) w[light * 3 + k] = (uint8_t) ((float) rgb[k] * v + 0.5f); };
    if (moduleShown && now - moduleShownAt > 1000) moduleShown = false;
    if (shownAt != 0 && now - shownAt > 2000) shownAt = 0;
    const float beat = panel.beat();
    const bool led = (set.midi != nullptr && set.midi->followsClock()) || (set.link != nullptr && set.link->withOthers());
    for (int c = 0; c < 4; ++c)
    {
        if (shownAt != 0)       // a stick has been read: every light green, or red if any of its files could not be
        {
            for (int i = 0; i < 12; ++i) put (ringLight (c, i), slot[shownBad > 0 ? 0 : 3], 0.5f);
            continue;
        }
        const auto mode = panel.mode (c);
        const auto* ink = mode == MiniPanel::parameter ? slot[panel.param (c)] : mode == MiniPanel::level ? blue : warm;
        for (int i = 0; i < kArc; ++i) put (ringLight (c, i), ink, moduleShown ? (i <= moduleShownN % kArc ? 0.8f : 0.0f) : panel.ringAt (c, i) * 0.7f * panel.ringLevel (c));
        if (panel.redFoot (c)) put (ringLight (c, kArc), slot[0], panel.footAt (c, now));
        else put (ringLight (c, kArc), ink, eng.isRunning() ? 0.12f + 0.88f * beat : led ? 0.6f : 0.12f);
        const auto* mine = mode == MiniPanel::parameter ? slot[panel.param (c)] : slot[panel.slot (c)];
        const bool waits = mode != MiniPanel::parameter && ! faders[(size_t) c].picked && ses.knobLive (c);
        put (keyLight (c), mine, panel.holding (c) ? 1.0f : waits ? (now / 160 % 2 ? 0.7f : 0.08f) : ses.knobLive (c) || mode == MiniPanel::parameter ? 0.7f : 0.0f);
    }
    send (tLights, w, sizeof (w));
}

// Whose clock. Its own, sent to every MIDI port while it runs; until another's arrives while it stands still: then it follows
// that one (its start, its stop, its tempo), and goes back to its own two seconds after the other's has gone. Only while it
// stands still, because one that follows Mini-J may send Mini-J's own clock back to it.
void Box::clockTick (juce::uint32 now)
{
    if (eng.isRunning()) ranAt = now;
    if (now - clockAt < 100) return;
    clockAt = now;
    // others on the network come before a MIDI clock
    const int n = set.link != nullptr ? set.link->others() : 0;
    if (n != withN) { withN = n; say (n > 0 ? "playing with " + juce::String (n) + " on the network, at " + juce::String (set.link->tempo(), 1) : juce::String ("no one else on the network")); }
    if (set.midi == nullptr) return;
    if (n > 0) { if (set.midi->followsClock()) set.midi->setFollowsClock (false); return; }
    const double age = set.midi->clockAgeMs();
    if (! set.midi->followsClock()) { if (! eng.isRunning() && now - ranAt > 1000 && age < 200.0) { set.midi->setOnBeat (true); set.midi->setFollowsClock (true); say ("following the clock from outside"); } }
    else if (age > 2000.0) { set.midi->setFollowsClock (false); say ("its own clock again"); }
}

// Modules from a USB stick. The system mounts it to be read only (box/pi/install.sh), so it can be pulled out at any time.
// Every module file at its top is added to what is here; or, if it has a folder called REPLACE, that folder's take the place
// of everything here. Then the first of them is loaded. Only while the music is stopped: a stick put in before is taken then.
void Box::stickTick()
{
    if (set.sticks == juce::File()) return;
    std::set<juce::String> there;
    for (auto& d : set.sticks.findChildFiles (juce::File::findDirectories, false)) if (d.getNumberOfChildFiles (juce::File::findFilesAndDirectories) > 0) there.insert (d.getFullPathName());
    for (auto it = sticksSeen.begin(); it != sticksSeen.end();) it = there.count (*it) ? std::next (it) : sticksSeen.erase (it);
    if (eng.isRunning()) return;
    for (auto& d : there) if (sticksSeen.insert (d).second) { takeStick (juce::File (d)); return; }
}
void Box::takeStick (const juce::File& dir)
{
    const auto instead = dir.getChildFile ("REPLACE");
    const bool replace = instead.isDirectory();
    juce::Array<juce::File> files;
    for (auto& f : (replace ? instead : dir).findChildFiles (juce::File::findFiles, false)) if (Session::exchangeNamed (f) && ! f.getFileName().startsWithChar ('.')) files.add (f);      // (not a Mac's ._ files)
    files.sort();
    if (files.isEmpty()) { say ("a USB stick with no modules on it"); return; }
    shownGood = shownBad = 0;
    juce::StringArray ids;
    auto place = [&] (const juce::String& id) { for (size_t i = 0; i < ses.modules.size(); ++i) if (id.isNotEmpty() && ses.modules[i].id == id) return (int) i; return -1; };
    for (auto& f : files)
    {
        juce::File assets; juce::String why; juce::var got;
        const auto bundle = Session::exchangeReadFile (f, assets, why);
        if (bundle.isObject())
            for (const char* how : { "fail", "copy" })
            {
                auto* o = new juce::DynamicObject(); const juce::var options (o);
                o->setProperty ("onConflict", how);
                got = ses.exchangeImport (bundle, assets, options);
                if ((bool) got.getProperty ("applied", false)) break;
            }
        if (assets.getFileName().startsWith ("sf000-exchange-")) assets.deleteRecursively();
        const bool ok = (bool) got.getProperty ("applied", false);
        ++(ok ? shownGood : shownBad);
        say (juce::String (ok ? "took in " : "could not take in ") + f.getFileName() + (why.isNotEmpty() ? ": " + why : juce::String()));
        if (auto* a = got.getProperty ("objects", juce::var()).getArray(); ok && a != nullptr)
            for (auto& x : *a)
                if (x.getProperty ("kind", juce::var()).toString() == "module")
                {
                    const auto id = x.getProperty ("id", juce::var()).toString(), made = x.getProperty ("newId", juce::var()).toString();
                    ids.addIfNotAlreadyThere (made.isNotEmpty() ? made : id);
                    // (the same module, changed since: the stick's takes the place and the name of the one here)
                    if (const int was = place (id), now = place (made); made.isNotEmpty() && was >= 0 && now >= 0)
                    {
                        const auto name = ses.modules[(size_t) was].name;
                        if (ses.moduleIndex() == was) ses.moduleLoad (now);
                        ses.moduleRemove (was); ses.moduleRename (place (made), name);
                    }
                }
    }
    if (! ids.isEmpty() && place (ids[0]) >= 0)
    {
        ses.moduleLoad (place (ids[0]));
        // (only when every one of them came in: a stick half read never empties the box)
        if (replace && shownBad == 0) for (int i = (int) ses.modules.size(); --i >= 0;) if (! ids.contains (ses.modules[(size_t) i].id)) ses.moduleRemove (i);
    }
    ses.save();
    shownAt = juce::Time::getMillisecondCounter();
}

// The sound: a USB interface if there is one, before the Pi's own HDMI. If the interface goes (its lead pulled), the engine
// stops being asked for sound; that is seen, and it is looked for until it is back.
void Box::audioTick()
{
    if (set.devices == nullptr) return;
    const auto now = juce::Time::getMillisecondCounter();
    if (const auto calls = eng.cbCalls.load(); calls != audioCalls) { audioCalls = calls; audioMovedAt = now; return; }
    if (now - audioMovedAt < 1500) return;
    audioMovedAt = now;                                         // (looked for again in a second and a half, not at once)
    auto& dm = *set.devices;
    if (dm.getCurrentAudioDevice() != nullptr) { say ("the sound stopped: " + dm.getCurrentAudioDevice()->getName()); dm.closeAudioDevice(); }
    for (auto* type : dm.getAvailableDeviceTypes())
    {
        type->scanForDevices();
        const auto names = type->getDeviceNames (false);
        int best = -1, how = 0;
        for (int i = 0; i < names.size(); ++i)
        {
            const auto& n = names[i];
            if (n.containsIgnoreCase ("hdmi") || n.containsIgnoreCase ("dummy")) continue;
            const int v = n.containsIgnoreCase ("usb") ? 2 : 1;
            if (v > how) { how = v; best = i; }
        }
        if (best < 0) continue;
        dm.setCurrentAudioDeviceType (type->getTypeName(), true);
        juce::AudioDeviceManager::AudioDeviceSetup su;
        su.outputDeviceName = names[best]; su.inputDeviceName = {}; su.sampleRate = 48000.0; su.bufferSize = set.buffer;
        su.useDefaultInputChannels = false; su.inputChannels.clear(); su.useDefaultOutputChannels = true;
        const auto err = dm.setAudioDeviceSetup (su, true);
        if (auto* d = dm.getCurrentAudioDevice(); err.isEmpty() && d != nullptr)
            say ("sound on " + d->getName() + ", " + juce::String (d->getCurrentBufferSizeSamples()) + " samples at " + juce::String (d->getCurrentSampleRate(), 0));
        else say ("could not open " + names[best] + ": " + err);
        return;
    }
}

// A line a second: what a closed box would otherwise keep to itself.
void Box::logTick()
{
    const juce::ScopedLock g (logLock);
    if (log == nullptr) return;
    auto* o = new juce::DynamicObject();
    auto num = [&] (const char* k, double v, double unit = 100.0) { o->setProperty (k, std::round (v * unit) / unit); };
    num ("t", (juce::Time::getMillisecondCounterHiRes() - logT0) / 1000.0);
    num ("temp", pi->tempC); o->setProperty ("mhz", pi->mhz.load()); o->setProperty ("power", pi->throttled.load());
    num ("cpu", eng.cpu.load(), 1000.0); num ("cpu_most", eng.cpuMost.load(), 1000.0);
    const int ov = eng.overCount.load(); o->setProperty ("late", ov - overs); overs = ov;
    o->setProperty ("run", eng.isRunning()); num ("peak", juce::jmax (eng.peakL.load(), eng.peakR.load()), 10.0);
    { const auto calls = eng.cbCalls.load(); o->setProperty ("sound", calls != loggedCalls); loggedCalls = calls; }        // (asked for sound since the last line: an interface is there)
    o->setProperty ("board", linked()); o->setProperty ("bad", bad.load());
    { const juce::ScopedLock h (healthLock); o->setProperty ("board_bad", health.badFrames); num ("board_temp", health.tempC10 / 10.0, 10.0); o->setProperty ("light_ma", health.lightMa); o->setProperty ("light_fault", health.lightFault != 0); o->setProperty ("dim", health.dim); o->setProperty ("board_slowest_us", health.slowestUs); }
    juce::String h; for (auto& n : handled) h << n.exchange (0) << " ";
    if (h.containsAnyOf ("123456789")) o->setProperty ("hands", h.trim());
    log->writeText (juce::JSON::toString (juce::var (o), true) + "\n", false, false, nullptr);
    log->flush();
}
}
