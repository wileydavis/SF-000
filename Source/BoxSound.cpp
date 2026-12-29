#include "BoxSound.h"
#include <cerrno>
#if JUCE_LINUX || JUCE_MAC
 #include <fcntl.h>
 #include <poll.h>
 #include <signal.h>
 #include <spawn.h>
 #include <sys/wait.h>
 #include <unistd.h>
#endif

namespace sf0
{
SoundWish SoundWish::read (const juce::File& f)
{
    SoundWish w; const auto v = juce::JSON::parse (f);
    const auto how = v.getProperty ("to", "").toString();
    w.name = v.getProperty ("name", "").toString().substring (0, 120); w.pair = juce::jlimit (0, 31, (int) v.getProperty ("pair", 0));
    w.level = juce::jlimit (0.0f, 1.0f, (float) v.getProperty ("level", 0.6)); w.mac = v.getProperty ("mac", "").toString();
    w.how = how == "bluetooth" && Bluetooth::isMac (w.mac) ? bluetooth : how == "interface" && w.name.isNotEmpty() ? interface_ : any;
    return w;
}
void SoundWish::write (const juce::File& f) const
{
    auto* o = new juce::DynamicObject(); const juce::var v (o);
    o->setProperty ("to", how == bluetooth ? "bluetooth" : how == interface_ ? "interface" : "any"); o->setProperty ("name", name); o->setProperty ("mac", mac); o->setProperty ("pair", pair); o->setProperty ("level", level);
    f.getParentDirectory().createDirectory(); f.replaceWithText (juce::JSON::toString (v));
}

bool Bluetooth::isMac (const juce::String& s)
{
    if (s.length() != 17) return false;
    for (int i = 0; i < 17; ++i) if (i % 3 == 2 ? s[i] != ':' : ! juce::CharacterFunctions::isDigit (s[i]) && ! (s[i] >= 'A' && s[i] <= 'F')) return false;
    return true;
}

#if JUCE_LINUX || JUCE_MAC
extern "C" char** environ;
// The program, with what it is told and what it says at the ends of two pipes (either may be left out)
static pid_t started (const juce::StringArray& command, int* tell, int* hear, bool itsErrors = false)
{
    int a[2] { -1, -1 }, b[2] { -1, -1 };
    if ((tell != nullptr && ::pipe (a) != 0) || (hear != nullptr && ::pipe (b) != 0)) { for (int f : { a[0], a[1], b[0], b[1] }) if (f >= 0) ::close (f); return -1; }
    for (int f : { a[0], a[1], b[0], b[1] }) if (f >= 0) ::fcntl (f, F_SETFD, FD_CLOEXEC);
    posix_spawn_file_actions_t f; posix_spawn_file_actions_init (&f);
    if (tell != nullptr) posix_spawn_file_actions_adddup2 (&f, a[0], 0); else posix_spawn_file_actions_addopen (&f, 0, "/dev/null", O_RDONLY, 0);
    if (hear != nullptr) posix_spawn_file_actions_adddup2 (&f, b[1], 1); else posix_spawn_file_actions_addopen (&f, 1, "/dev/null", O_WRONLY, 0);
    if (itsErrors && hear != nullptr) { posix_spawn_file_actions_adddup2 (&f, b[1], 2); posix_spawn_file_actions_addopen (&f, 1, "/dev/null", O_WRONLY, 0); }
    else posix_spawn_file_actions_addopen (&f, 2, "/dev/null", O_WRONLY, 0);
    // (what this thread does not want to hear of, the program should: a pipe that has closed ends it)
    posix_spawnattr_t at; posix_spawnattr_init (&at); sigset_t none, usual; sigemptyset (&none); sigemptyset (&usual); sigaddset (&usual, SIGPIPE); sigaddset (&usual, SIGTERM); sigaddset (&usual, SIGINT);
    posix_spawnattr_setsigmask (&at, &none); posix_spawnattr_setsigdefault (&at, &usual); posix_spawnattr_setflags (&at, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
    std::vector<std::string> w; for (auto& s : command) w.push_back (s.toStdString());
    std::vector<char*> argv; for (auto& s : w) argv.push_back (s.data()); argv.push_back (nullptr);
    pid_t pid = -1; if (::posix_spawn (&pid, argv[0], &f, &at, argv.data(), environ) != 0) pid = -1;
    posix_spawnattr_destroy (&at); posix_spawn_file_actions_destroy (&f);
    if (a[0] >= 0) ::close (a[0]); if (b[1] >= 0) ::close (b[1]);
    if (pid < 0) { if (a[1] >= 0) ::close (a[1]); if (b[0] >= 0) ::close (b[0]); return -1; }
    if (tell != nullptr) *tell = a[1]; if (hear != nullptr) *hear = b[0];
    return pid;
}
static void ended (pid_t pid, int graceMs)
{
    int how = 0; const auto t0 = juce::Time::getMillisecondCounter();
    while (::waitpid (pid, &how, WNOHANG) == 0) { if (juce::Time::getMillisecondCounter() - t0 > (juce::uint32) graceMs) { ::kill (pid, SIGKILL); ::waitpid (pid, &how, 0); return; } juce::Thread::sleep (5); }
}
juce::String saidBy (const juce::StringArray& command, int waitMs, const std::atomic<bool>* stop)
{
    int hear = -1; const auto pid = started (command, nullptr, &hear); if (pid < 0) return {};
    juce::MemoryOutputStream got; char b[1024]; const auto t0 = juce::Time::getMillisecondCounter(); bool whole = false;
    while (juce::Time::getMillisecondCounter() - t0 < (juce::uint32) waitMs && (stop == nullptr || ! stop->load()) && got.getDataSize() < 200000)
    {
        pollfd q { hear, POLLIN, 0 }; if (::poll (&q, 1, 100) <= 0) continue;
        const auto n = ::read (hear, b, sizeof (b)); if (n <= 0) { whole = true; break; } got.write (b, (size_t) n);
    }
    ::close (hear); if (! whole) ::kill (pid, SIGTERM); ended (pid, 500);
    return got.toString();
}
#else
juce::String saidBy (const juce::StringArray&, int, const std::atomic<bool>*) { return {}; }
#endif

// ==================================================================================== the talk
static juce::String program (const char* env, const char* name)
{
    if (const auto e = juce::SystemStats::getEnvironmentVariable (env, ""); e.isNotEmpty()) return juce::File::isAbsolutePath (e) && juce::File (e).existsAsFile() ? e : juce::String();       // (the checks have their own)
    for (auto* d : { "/usr/bin/", "/bin/" }) if (juce::File (juce::String (d) + name).existsAsFile()) return juce::String (d) + name;
    return {};
}
Bluetooth::Bluetooth() : juce::Thread ("Mini-J bluetooth"), btctl (program ("MINIJ_BTCTL", "bluetoothctl")), aplay (program ("MINIJ_APLAY", "aplay"))
{
    if (btctl.isEmpty() || aplay.isEmpty()) return;
    startThread (juce::Thread::Priority::low);
}
Bluetooth::~Bluetooth() { signalThreadShouldExit(); notify(); stopThread (6000); pump = nullptr; }
std::vector<Bluetooth::Device> Bluetooth::devices() const { const juce::ScopedLock g (lock); return list; }
juce::String Bluetooth::word() const { const juce::ScopedLock g (lock); return words; }
void Bluetooth::say (const juce::String& s) { const juce::ScopedLock g (lock); words = s; }
juce::StringArray Bluetooth::happened() { const juce::ScopedLock g (lock); juce::StringArray r; r.swapWith (notes); return r; }
void Bluetooth::look() { wantsLook = true; notify(); }
void Bluetooth::use (const juce::String& mac) { { const juce::ScopedLock g (lock); if (wanted == mac) return; wanted = isMac (mac) ? mac : juce::String(); words.clear(); } notify(); }
void Bluetooth::forget (const juce::String& mac) { if (! isMac (mac)) return; { const juce::ScopedLock g (lock); dropped = mac; if (wanted == mac) wanted.clear(); } notify(); }

juce::String Bluetooth::ctl (const juce::StringArray& a, int waitMs) { juce::StringArray c { btctl }; c.addArray (a); return saidBy (c, waitMs); }

// "Device 00:11:22:33:44:55 A name", a line each
static std::vector<std::pair<juce::String, juce::String>> named (const juce::String& said)
{
    std::vector<std::pair<juce::String, juce::String>> r;
    for (auto& l : juce::StringArray::fromLines (said))
        if (const int i = l.indexOf ("Device "); i >= 0) { const auto rest = l.substring (i + 7).trim(); const auto mac = rest.substring (0, 17).toUpperCase(); if (Bluetooth::isMac (mac)) r.push_back ({ mac, rest.substring (18).trim() }); }
    return r;
}
void Bluetooth::refresh()
{
    const auto all = named (ctl ({ "devices" }, 3000));
    std::vector<Device> now; { const juce::ScopedLock g (lock); now = list; }
    std::vector<Device> made; juce::String who;
    { const juce::ScopedLock g (lock); who = wanted; }
    for (auto& a : all)
    {
        Device d; d.mac = a.first; d.name = a.second; bool had = false; for (auto& o : now) if (o.mac == d.mac) { const auto n = d.name; d = o; if (n.isNotEmpty()) d.name = n; had = true; }
        // (a name that is only its address said another way is no name, and what it is, is not known yet)
        if (d.name.isEmpty() || d.name.replaceCharacter ('-', ':').equalsIgnoreCase (d.mac)) continue;
        // (looked up when it is new, and again if it matters whether it is still there)
        if (! had || d.paired || d.mac == who)
        {
            const auto i = ctl ({ "info", d.mac }, 3000);
            d.paired = i.contains ("Paired: yes"); d.connected = i.contains ("Connected: yes"); d.sound = i.contains ("Icon: audio") || i.containsIgnoreCase ("0000110b-0000-1000-8000-00805f9b34fb");      // (it can be played to: A2DP's sink)
        }
        if (threadShouldExit()) return;
        made.push_back (d); if (made.size() >= 60) break;
    }
    const juce::ScopedLock g (lock); list = std::move (made);
    bool on = false; for (auto& d : list) on = on || (d.mac == wanted && d.connected); if (joined && ! on && wanted.isNotEmpty() && notes.size() < 50) notes.add ("headphones: they are gone"); joinedTo = on ? wanted : juce::String(); joined = on;
}
void Bluetooth::run()
{
    juce::uint32 triedAt = 0, seenAt = 0; bool first = true;
    while (! threadShouldExit())
    {
        juce::String who, gone; { const juce::ScopedLock g (lock); who = wanted; std::swap (gone, dropped); }
        const auto now = juce::Time::getMillisecondCounter();
        if (gone.isNotEmpty()) { ctl ({ "remove", gone }, 5000); refresh(); }
        if (first || (! has && now - seenAt > 15000)) { has = ctl ({ "list" }, 3000).contains ("Controller "); seenAt = now; if (has) { ctl ({ "power", "on" }, 4000); refresh(); } first = false; }
        if (has && wantsLook.exchange (false))
        {
            scanning = true; say ("Looking for headphones");
            struct Scan : juce::Thread { Scan (const juce::String& p) : juce::Thread ("Mini-J looks"), c (p) { startThread (Priority::low); } ~Scan() override { stop = true; stopThread (3000); } void run() override { saidBy ({ c, "--timeout", "20", "scan", "on" }, 22000, &stop); } juce::String c; std::atomic<bool> stop { false }; };
            { Scan s (btctl); while (s.isThreadRunning() && ! threadShouldExit()) { wait (1500); refresh(); const juce::ScopedLock g (lock); if (wanted != who || dropped.isNotEmpty()) break; } }
            scanning = false; { const juce::ScopedLock g (lock); if (words == "Looking for headphones") words.clear(); }
            continue;
        }
        if (has && who.isNotEmpty())
        {
            if (now - seenAt > 3000 || triedAt == 0) { refresh(); seenAt = juce::Time::getMillisecondCounter(); }
            if (rejoin.exchange (false) && joined)
            {
                note ("headphones: joined, and take no sound: let go of and joined again");
                { const juce::ScopedLock g (lock); joinedTo.clear(); } joined = false; ctl ({ "disconnect", who }, 8000); wait (1000); triedAt = 0;
            }
            if (! joined && (triedAt == 0 || now - triedAt > 6000))
            {
                Device d; for (auto& x : devices()) if (x.mac == who) d = x;
                const auto name = d.name.isNotEmpty() ? d.name : juce::String ("the headphones"); juce::String why;
                if (! d.paired)
                {
                    say ("Pairing with " + name);
                    // (one that was seen a while ago has been forgotten again by the system: looked for once more)
                    if (d.mac.isEmpty()) { ctl ({ "--timeout", "8", "scan", "on" }, 10000); refresh(); }
                    const auto s = ctl ({ "--agent", "NoInputNoOutput", "pair", who }, 25000); d.paired = s.containsIgnoreCase ("successful") || s.contains ("AlreadyExists");
                    if (d.paired) ctl ({ "trust", who }, 4000); else why = "They did not pair. Put them in pairing mode and choose them again";
                }
                if (d.paired) { say ("Joining " + name); if (! ctl ({ "connect", who }, 20000).containsIgnoreCase ("successful")) why = "Waiting for " + name + ". Are they on, and not joined to a phone?"; }
                refresh(); if (joined) note ("headphones: joined"); say (joined ? juce::String() : why.isNotEmpty() ? why : "Waiting for " + name);
                triedAt = juce::Time::getMillisecondCounter();
                { const juce::ScopedLock g (lock); if (! d.paired && wanted == who) { bool is = false; for (auto& x : list) is = is || (x.mac == who && x.paired); if (! is) wanted.clear(); } }     // (not asked for over and over: only headphones it knows are waited for)
            }
            if (joined && pump == nullptr) { pump = std::make_unique<Pump> (*this); pump->startThread (juce::Thread::Priority::high); }
        }
        else { triedAt = 0; joined = false; { const juce::ScopedLock g (lock); joinedTo.clear(); } pump = nullptr; }
        juce::String next; { const juce::ScopedLock g (lock); next = wanted; if (next != who) triedAt = 0; }
        if (next == who && ! (has && wantsLook)) wait (who.isNotEmpty() ? 1000 : 4000);
    }
}

// ==================================================================================== the sound, on its way to them
void Bluetooth::give (const float* l, const float* r, int n)
{
    const auto w = in.load (std::memory_order_relaxed), rd = out.load (std::memory_order_acquire);
    if ((int) (w - rd) + n > kRoom) return;                             // (nobody takes it: it is let go)
    const float v = level.load (std::memory_order_relaxed), g = v * v * 32767.0f;
    for (int i = 0; i < n; ++i)
    {
        const auto at = (size_t) ((w + (juce::uint32) i) & (kRoom - 1)) * 2;
        ring[at] = (juce::int16) juce::jlimit (-32768.0f, 32767.0f, l[i] * g); ring[at + 1] = (juce::int16) juce::jlimit (-32768.0f, 32767.0f, r[i] * g);
    }
    in.store (w + (juce::uint32) n, std::memory_order_release);
}
void Bluetooth::Pump::run()
{
   #if JUCE_LINUX || JUCE_MAC
    sigset_t s; sigemptyset (&s); sigaddset (&s, SIGPIPE); ::pthread_sigmask (SIG_BLOCK, &s, nullptr);       // (aplay gone is something to be told of, not to end by)
    pid_t pid = -1; int to = -1, hear = -1, stalls = 0; juce::String playsTo; juce::uint32 triedAt = 0, tookAt = 0, wellFrom = 0;
    auto shut = [&] {
        // (what aplay had to say about it, for the log)
        if (hear >= 0) { char w[300]; pollfd q { hear, POLLIN, 0 }; if (::poll (&q, 1, 0) > 0) if (const auto n = ::read (hear, w, sizeof (w)); n > 0) b.note ("headphones: aplay: " + juce::String::fromUTF8 (w, (int) n).trim().replaceCharacters ("\r\n", "  ")); ::close (hear); hear = -1; }
        b.sounding = false; if (to >= 0) ::close (to); to = -1; if (pid > 0) { ::kill (pid, SIGTERM); ended (pid, 800); } pid = -1; };
    std::vector<juce::int16> part (2048);
    while (! threadShouldExit())
    {
        juce::String who; { const juce::ScopedLock g (b.lock); who = b.joinedTo; }
        if (to >= 0 && who != playsTo) shut();
        const auto now = juce::Time::getMillisecondCounter();
        if (to < 0)
        {
            b.out = b.in.load();
            if (who.isEmpty() || (triedAt != 0 && now - triedAt < 1500)) { wait (50); continue; }
            triedAt = now; playsTo = who;
            pid = started ({ b.aplay, "-q", "-D", "bluealsa:DEV=" + who + ",PROFILE=a2dp", "-t", "raw", "-f", "S16_LE", "-r", "48000", "-c", "2", "--period-time=40000", "--buffer-time=160000", "-" }, &to, &hear, true);
            if (pid < 0) { to = hear = -1; continue; }
            tookAt = wellFrom = juce::Time::getMillisecondCounter(); b.note ("headphones: playing");
           #ifdef F_SETPIPE_SZ
            ::fcntl (to, F_SETPIPE_SZ, 8192);           // (a twentieth of a second and no more: what waits here is heard late)
           #endif
            ::fcntl (to, F_SETFL, O_NONBLOCK);
        }
        const auto w = b.in.load (std::memory_order_acquire); auto r = b.out.load (std::memory_order_relaxed);
        if ((int) (w - r) > 9600) r = w - 2400;         // (a fifth of a second behind: it catches up at once, and does not stay behind)
        const int n = std::min ((int) (w - r), (int) part.size() / 2);
        if (n < 128) { b.out.store (r, std::memory_order_release); wait (3); continue; }
        for (int i = 0; i < n * 2; ++i) part[(size_t) i] = b.ring[(size_t) (((r << 1) + (juce::uint32) i) & (kRoom * 2 - 1))];
        const auto k = ::write (to, part.data(), (size_t) n * 4);
        if (k > 0)
        {
            // (whole frames always: what is left of one is written before anything else)
            auto got = (size_t) k; const auto* p = (const char*) part.data();
            while (got % 4 != 0 && ! threadShouldExit()) { const auto m = ::write (to, p + got, 4 - got % 4); if (m > 0) got += (size_t) m; else if (errno == EAGAIN) wait (2); else break; }
            b.out.store (r + (juce::uint32) (got / 4), std::memory_order_release); b.sounding = true;
            tookAt = now; if (now - wellFrom > 20000) stalls = 0;
        }
        else if (errno == EAGAIN && now - tookAt > 1500)
        {
            // (it is there and takes nothing any more: begun again; and if that is no help, they are joined again)
            b.note ("headphones: nothing taken for a second and a half: begun again"); shut(); triedAt = 0;
            if (++stalls >= 3) { stalls = 0; b.rejoin = true; b.notify(); wait (1500); }
        }
        else if (errno == EAGAIN) { b.out.store (r, std::memory_order_release); pollfd q { to, POLLOUT, 0 }; ::poll (&q, 1, 50); }
        else shut();                                    // (it has ended: they are gone, or not ready yet)
    }
    shut();
   #endif
}
}
