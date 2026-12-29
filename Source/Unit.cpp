#include "Unit.h"
#include <thread>
#if JUCE_LINUX || JUCE_MAC
 #include <fcntl.h>
 #include <poll.h>
 #include <signal.h>
 #include <spawn.h>
 #include <sys/wait.h>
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
struct Unit::Pi : juce::Thread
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
                if (const auto s = asked ("/usr/bin/vcgencmd", "get_throttled"); s.contains ("0x"))
                    throttled = s.fromFirstOccurrenceOf ("0x", false, true).getHexValue32();
            }
            wait (2000);
        }
    }
    // What a program says, started without a copy of this one being made for it (as fork, and so juce::ChildProcess, makes):
    // after a copy every page of memory the sound writes to has to be given to it again, some two hundred of them, at the
    // moment it needs them. On a Pi 5 that was a buffer four milliseconds late every two seconds.
    static juce::String asked (const char* what, const char* arg)
    {
        juce::String said;
       #if JUCE_LINUX || JUCE_MAC
        int p[2]; if (::pipe (p) != 0) return said;
        posix_spawn_file_actions_t f; posix_spawn_file_actions_init (&f);
        posix_spawn_file_actions_adddup2 (&f, p[1], 1); posix_spawn_file_actions_addclose (&f, p[0]); posix_spawn_file_actions_addclose (&f, p[1]);
        char* const argv[] = { const_cast<char*> (what), const_cast<char*> (arg), nullptr }; char* const env[] = { nullptr };
        pid_t pid = 0; const bool ok = ::posix_spawn (&pid, what, &f, nullptr, argv, env) == 0;
        posix_spawn_file_actions_destroy (&f); ::close (p[1]);
        if (ok)
        {
            char b[256]; pollfd q { p[0], POLLIN, 0 }; const auto t0 = juce::Time::getMillisecondCounter();
            while (juce::Time::getMillisecondCounter() - t0 < 1500 && ::poll (&q, 1, 1500) > 0) { const auto n = ::read (p[0], b, sizeof (b)); if (n <= 0) break; said << juce::String::fromUTF8 (b, (int) n); }
            int how = 0; if (::waitpid (pid, &how, WNOHANG) == 0) { juce::Thread::sleep (20); if (::waitpid (pid, &how, WNOHANG) == 0) { ::kill (pid, SIGKILL); ::waitpid (pid, &how, 0); } }
        }
        ::close (p[0]);
       #else
        juce::ignoreUnused (what, arg);
       #endif
        return said;
    }
    std::atomic<float> tempC { 0.0f }; std::atomic<int> mhz { 0 }, throttled { -1 };
};

// The power button, or the system shutting down, asks the program to end (SIGTERM): it is ended in order, its session saved.
static std::atomic<bool> told { false };

// ==================================================================================== no interface
// A sound card that is not there: the same calls at the same pace, by the system's clock, and what comes back is let go.
struct Unit::NoCard : juce::AudioIODevice, juce::Thread
{
    NoCard (juce::AudioIODeviceCallback& c, int n, Bluetooth* b) : juce::AudioIODevice ("No interface", "None"), juce::Thread ("Mini-J no card"), to (c), size (n), blue (b)
    {
        to.audioDeviceAboutToStart (this);
        if (! startRealtimeThread (juce::Thread::RealtimeOptions().withPriority (8))) startThread (juce::Thread::Priority::highest);
    }
    ~NoCard() override { stopThread (2000); to.audioDeviceStopped(); }
    void run() override
    {
        std::vector<float> l ((size_t) size), r ((size_t) size); float* outs[2] = { l.data(), r.data() };
        const double each = size / 48.0; double next = juce::Time::getMillisecondCounterHiRes();
        while (! threadShouldExit())
        {
            to.audioDeviceIOCallbackWithContext (nullptr, 0, outs, 2, size, {});
            if (blue != nullptr) blue->give (l.data(), r.data(), size);
            next += each;
            const double left = next - juce::Time::getMillisecondCounterHiRes();
            if (left > 0.05) std::this_thread::sleep_for (std::chrono::microseconds ((juce::int64) (left * 1000.0)));
            else if (left < -100.0) next = juce::Time::getMillisecondCounterHiRes();
        }
    }
    juce::StringArray getOutputChannelNames() override { return { "L", "R" }; }
    juce::StringArray getInputChannelNames() override { return {}; }
    juce::Array<double> getAvailableSampleRates() override { return { 48000.0 }; }
    juce::Array<int> getAvailableBufferSizes() override { return { size }; }
    int getDefaultBufferSize() override { return size; }
    juce::String open (const juce::BigInteger&, const juce::BigInteger&, double, int) override { return {}; }
    void close() override {}
    bool isOpen() override { return true; }
    void start (juce::AudioIODeviceCallback*) override {}
    void stop() override {}
    bool isPlaying() override { return true; }
    juce::String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return size; }
    double getCurrentSampleRate() override { return 48000.0; }
    int getCurrentBitDepth() override { return 32; }
    juce::BigInteger getActiveOutputChannels() const override { return juce::BigInteger (3); }
    juce::BigInteger getActiveInputChannels() const override { return {}; }
    int getOutputLatencyInSamples() override { return 0; }
    int getInputLatencyInSamples() override { return 0; }
    juce::AudioIODeviceCallback& to; const int size; Bluetooth* const blue;        // (headphones: what comes back is handed on to them)
};

// ==================================================================================== made and put away
Unit::Unit (Setup su) : juce::Thread ("Mini-J wire"), set (std::move (su))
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
    if (set.soundFile != juce::File()) wish = SoundWish::read (set.soundFile);
    for (auto& p : set.ports) { auto n = std::make_unique<Port>(); n->name = p; ports.push_back (std::move (n)); }

}
Unit::~Unit() { jassert (! isThreadRunning()); }
void Unit::begin()
{
    say ("started; the firmware here is " + (imageVersion < 0 ? juce::String ("none") : juce::String (imageVersion)));
    startThread (juce::Thread::Priority::high);
    startTimerHz (60);
}
void Unit::stop()
{
    stopTimer();
    signalThreadShouldExit(); stopThread (3000);
    cancelPendingUpdate();
    noCard = nullptr; blue = nullptr;
    // (dark as it goes, so a box that has been shut down looks it)
    uint8_t none[kLights * 3] {};
    send (tLights, none, sizeof (none));
   #if JUCE_LINUX || JUCE_MAC
    for (auto& p : ports) if (p->fd >= 0) { ::tcdrain (p->fd); ::close (p->fd); p->fd = -1; }
   #endif
    say ("ended");
    pi = nullptr;
}

void Unit::endWhenTold()
{
   #if JUCE_LINUX || JUCE_MAC
    for (int s : { SIGTERM, SIGINT, SIGHUP }) ::signal (s, [] (int) { told = true; });
    ::signal (SIGUSR1, [] (int) { ++askedRun; }); ::signal (SIGUSR2, [] (int) { ++askedNext; });
   #endif
}

float Unit::boardTemp() const { return pi != nullptr ? pi->tempC.load() : 0.0f; }

void Unit::say (const juce::String& what)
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
void Unit::openPorts (juce::uint32 now)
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

void Unit::send (juce::uint8 type, const juce::uint8* p, int n)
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

void Unit::run()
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

void Unit::frame (Port& p, juce::uint32 now)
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
void Unit::updateAck (juce::uint32 next, int how, juce::uint32 now)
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
void Unit::updateTick (juce::uint32 now)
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
void Unit::handleAsyncUpdate()
{
    std::deque<std::pair<State, juce::uint32>> got;
    { const juce::ScopedLock g (qLock); got.swap (q); }
    for (auto& s : got) hands (s.first, s.second);
    if (! got.empty()) show();
}
void Unit::hands (const State& s, juce::uint32 now)
{
    if (onState) onState (s);
    if (! known || s.boot != was.boot)          // a board that has just started: where its knobs and faders are, and nothing done
    {
        const bool first = ! known;
        if (known) boardGone();
        known = true; was = s; clicks.fill (0);
        for (int c = 0; c < 4; ++c) faderAtStart (c, (float) juce::jlimit (0, kFaderMax, (int) s.fader[c]) / (float) kFaderMax, first);
        return;
    }
    // Downs, then turns, then ups. A switch that changed more than once since the last word is played through, so that a
    // tap that fell between two words, or whose words were lost, is still a tap.
    std::array<int, kButtons> n {}; std::array<bool, kButtons> down {};
    auto act = [&] (int k, bool d) { if (k < 4) knob (k, d, now); else key (k - 4, d, now); if (d) ++handled[(size_t) (k < 4 ? k : k + 4)]; };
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
        if (by != 0) { turned (c, by); handled[(size_t) c] += std::abs (by); }
    }
    for (int k = 0; k < kButtons; ++k) while (n[(size_t) k] > 0) { down[(size_t) k] = ! down[(size_t) k]; act (k, down[(size_t) k]); --n[(size_t) k]; }
    for (int c = 0; c < 4; ++c) if (s.fader[c] != was.fader[c]) { faderTo (c, (float) juce::jlimit (0, kFaderMax, (int) s.fader[c]) / (float) kFaderMax); ++handled[(size_t) (4 + c)]; }
    was = s;
    // the four keys together, held: it becomes the other thing it can be
    if ((s.buttons & 0xf0) == 0xf0) { if (allAt == 0) allAt = now; } else allAt = 0;
}

// ==================================================================================== the clock of it all
void Unit::show()
{
    if (upState != upNone) return;
    uint8_t w[kLights * 3] {};
    lights (w, juce::Time::getMillisecondCounter());
    send (tLights, w, sizeof (w));
}
void Unit::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounter();
    if (told.load()) { stopTimer(); say ("told to stop"); if (auto* app = juce::JUCEApplicationBase::getInstance()) app->systemRequestedQuit(); return; }
    const bool up = linked();
    if (up != wasLinked) { wasLinked = up; say (up ? "the board is here" : "the board is gone"); if (! up) boardGone(); }
    tick (now);
    if (allAt != 0 && now - allAt >= 2000) { allAt = 0; if (onSwitch) { say ("the four keys held"); auto f = onSwitch; onSwitch = nullptr; f(); } }
    show();
    if (now - audioAt >= 500) { audioAt = now; audioTick(); }
}

// The sound: a USB interface if there is one, before the Pi's own HDMI. If the interface goes (its lead pulled), the engine
// stops being asked for sound; that is seen, and it is looked for until it is back.
void Unit::audioTick()
{
    if (set.devices == nullptr) return;
    const auto now = juce::Time::getMillisecondCounter();
    // With no interface it goes on by itself, for whoever listens over the network; and looks again when a card comes or goes.
    const juce::File list ("/proc/asound/cards");
    if (wish.how == SoundWish::bluetooth && set.sound != nullptr)
    {
        if (blue != nullptr) for (auto& h : blue->happened()) say (h);
        if (noCard != nullptr && noCard->blue != nullptr) return;
        noCard = nullptr; set.devices->closeAudioDevice();
        auto* b = bluetooth(); b->setLevel (wish.level); b->use (wish.mac);
        noCard = std::make_unique<NoCard> (*set.sound, set.buffer, b); alone = true; say ("sound to headphones: " + wish.name);
        return;
    }
    if (noCard != nullptr)
    {
        if (list.loadFileAsString() == cardsThen) return;
        noCard = nullptr; alone = false; audioMovedAt = 0;
    }
    else
    {
        if (const auto calls = soundCalls(); calls != audioCalls) { audioCalls = calls; audioMovedAt = now; return; }
        if (now - audioMovedAt < 1500) return;
    }
    cardsThen = list.loadFileAsString();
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
        // (the one that was chosen, if it is here; if it is not, any is better than none)
        const int mine = wish.how == SoundWish::interface_ ? names.indexOf (wish.name) : -1; if (mine >= 0) best = mine;
        if (best < 0) continue;
        dm.setCurrentAudioDeviceType (type->getTypeName(), true);
        juce::AudioDeviceManager::AudioDeviceSetup su;
        su.outputDeviceName = names[best]; su.inputDeviceName = {}; su.sampleRate = 48000.0; su.bufferSize = set.buffer;
        su.useDefaultInputChannels = false; su.inputChannels.clear(); su.useDefaultOutputChannels = true;
        if (mine >= 0 && wish.pair > 0) { su.useDefaultOutputChannels = false; su.outputChannels.clear(); su.outputChannels.setRange (wish.pair * 2, 2, true); }
        auto err = dm.setAudioDeviceSetup (su, true);
        // (a pair it does not have: its first)
        if (mine >= 0 && wish.pair > 0 && (err.isNotEmpty() || dm.getCurrentAudioDevice() == nullptr || dm.getCurrentAudioDevice()->getActiveOutputChannels().countNumberOfSetBits() < 2)) { wish.pair = 0; su.useDefaultOutputChannels = true; err = dm.setAudioDeviceSetup (su, true); }
        if (auto* d = dm.getCurrentAudioDevice(); err.isEmpty() && d != nullptr)
        {
            say ("sound on " + d->getName() + ", " + juce::String (d->getCurrentBufferSizeSamples()) + " samples at " + juce::String (d->getCurrentSampleRate(), 0));
            return;
        }
        say ("could not open " + names[best] + ": " + err);
    }
    if (set.sound != nullptr) { noCard = std::make_unique<NoCard> (*set.sound, set.buffer, nullptr); alone = true; say ("no interface: it plays to the network only"); }
}

// ------------------------------------------------------------------------------------ and where it was asked to go
Bluetooth* Unit::bluetooth() { if (blue == nullptr) blue = std::make_unique<Bluetooth>(); return blue.get(); }
void Unit::soundTo (SoundWish w)
{
    const bool same = w.how == wish.how && w.name == wish.name && w.mac == wish.mac && w.pair == wish.pair;
    wish = w; if (set.soundFile != juce::File()) wish.write (set.soundFile);
    if (blue != nullptr) { blue->setLevel (wish.level); if (wish.how != SoundWish::bluetooth) blue->use ({}); else blue->use (wish.mac); }
    if (same) return;
    // (what there is now is let go, and what is wanted taken up at the next look, half a second on)
    noCard = nullptr; alone = false; if (set.devices != nullptr) set.devices->closeAudioDevice();
    audioCalls = -1; audioMovedAt = juce::Time::getMillisecondCounter() - 5000; audioCalls = soundCalls(); audioAt = 0;
}
juce::StringArray Unit::interfaces (bool again)
{
    if (set.devices == nullptr) return {};
    const auto cards = juce::File ("/proc/asound/cards").loadFileAsString();
    if (again || ! cardsLooked || cards != cardsListed)
    {
        cardsLooked = true; cardsListed = cards; cardsNow.clear();
        for (auto* type : set.devices->getAvailableDeviceTypes()) { type->scanForDevices(); for (auto& n : type->getDeviceNames (false)) if (! n.containsIgnoreCase ("hdmi") && ! n.containsIgnoreCase ("dummy")) cardsNow.addIfNotAlreadyThere (n); }
    }
    auto r = cardsNow;
    if (auto* d = set.devices->getCurrentAudioDevice()) r.addIfNotAlreadyThere (d->getName());       // (the one in use may not answer a second time)
    return r;
}
int Unit::pairs() const { auto* d = set.devices != nullptr ? set.devices->getCurrentAudioDevice() : nullptr; return d != nullptr ? d->getOutputChannelNames().size() / 2 : 0; }
juce::String Unit::soundSays() const
{
    if (wish.how == SoundWish::bluetooth) { const auto w = blue != nullptr ? blue->word() : juce::String(); return w.isNotEmpty() ? w : heard() ? "Playing to " + wish.name : "Waiting for " + wish.name; }
    auto* d = set.devices != nullptr ? set.devices->getCurrentAudioDevice() : nullptr;
    if (d == nullptr) return "No USB interface. The sound goes to the network only";
    const auto on = "Playing to " + d->getName().upToFirstOccurrenceOf (",", false, false);
    return wish.how == SoundWish::interface_ && d->getName() != wish.name ? wish.name.upToFirstOccurrenceOf (",", false, false) + " is not plugged in. " + on : on;
}

// A line a second: what a closed box would otherwise keep to itself.
void Unit::logTick()
{
    const juce::ScopedLock g (logLock);
    if (log == nullptr) return;
    auto* o = new juce::DynamicObject();
    auto num = [&] (const char* k, double v, double unit = 100.0) { o->setProperty (k, std::round (v * unit) / unit); };
    num ("t", (juce::Time::getMillisecondCounterHiRes() - logT0) / 1000.0);
    num ("temp", pi->tempC); o->setProperty ("mhz", pi->mhz.load()); o->setProperty ("power", pi->throttled.load());
    logMore (*o);
    o->setProperty ("interface", ! alone.load());
    { const auto calls = soundCalls(); o->setProperty ("sound", calls != loggedCalls); loggedCalls = calls; }        // (asked for sound since the last line: an interface is there)
    o->setProperty ("board", linked()); o->setProperty ("bad", bad.load());
    { const juce::ScopedLock h (healthLock); o->setProperty ("board_bad", health.badFrames); num ("board_temp", health.tempC10 / 10.0, 10.0); o->setProperty ("light_ma", health.lightMa); o->setProperty ("light_fault", health.lightFault != 0); o->setProperty ("dim", health.dim); o->setProperty ("board_slowest_us", health.slowestUs); }
    juce::String h; for (auto& n : handled) h << n.exchange (0) << " ";
    if (h.containsAnyOf ("123456789")) o->setProperty ("hands", h.trim());
    log->writeText (juce::JSON::toString (juce::var (o), true) + "\n", false, false, nullptr);
    log->flush();
}
}
