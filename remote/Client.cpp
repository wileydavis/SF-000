#include "Client.h"
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

namespace sf0
{
using namespace rl;

struct RemoteClient::Wire : juce::Thread
{
    Wire (RemoteClient& c, juce::String w, int p) : juce::Thread ("Mini-J Remote"), to (c), where (std::move (w)), port (p)
    {
        if (::pipe (pipes) == 0) { quiet (pipes[0]); quiet (pipes[1]); }
        startThread();
    }
    ~Wire() override { signalThreadShouldExit(); wake(); stopThread (4000); if (fd >= 0) ::close (fd); if (asks >= 0) ::close (asks); ::close (pipes[0]); ::close (pipes[1]); }

    static void quiet (int f)
    {
        ::fcntl (f, F_SETFL, ::fcntl (f, F_GETFL, 0) | O_NONBLOCK); ::fcntl (f, F_SETFD, FD_CLOEXEC);
       #if JUCE_MAC
        const int on = 1; ::setsockopt (f, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof (on));
       #endif
    }
   #if JUCE_MAC
    static constexpr int kFlags = 0;
   #else
    static constexpr int kFlags = MSG_NOSIGNAL;
   #endif
    void wake() { const char c = 1; (void) ! ::write (pipes[1], &c, 1); }
    template <typename F> void changed (F f) { { const juce::ScopedLock g (to.lock); f (to.coming); } to.triggerAsyncUpdate(); }
    void frame (uint8_t type, const uint8_t* p, int n)
    {
        uint8_t w[mjl::kMaxWire]; const int len = mjl::encode (w, type, seq++, p, n);
        out.insert (out.end(), w, w + len);
    }

    // Out loud, on every network this machine is on; and by name, which works where being out loud is not let through.
    void ask (juce::uint32 now)
    {
        if (asks < 0) { asks = ::socket (AF_INET, SOCK_DGRAM, 0); if (asks < 0) return; quiet (asks); const int on = 1; ::setsockopt (asks, SOL_SOCKET, SO_BROADCAST, &on, sizeof (on)); }
        juce::StringArray all;
        if (where.isNotEmpty()) all.add (where);
        else
        {
            all.add ("255.255.255.255");
            for (auto& a : juce::IPAddress::getAllAddresses (false)) if (const auto b = juce::IPAddress::getInterfaceBroadcastAddress (a); ! b.isNull()) all.addIfNotAlreadyThere (b.toString());
            // (the name is asked after now and then only: a network with no such name takes its time to say so)
            if (namedAt == 0 || now - namedAt > 15000) { named = addressOf ("minij.local"); namedAt = juce::Time::getMillisecondCounter(); }
            if (named.isNotEmpty()) all.addIfNotAlreadyThere (named);
        }
        for (auto& a : all)
        {
            sockaddr_in s {}; s.sin_family = AF_INET; s.sin_port = htons ((uint16_t) port);
            if (::inet_pton (AF_INET, a.toRawUTF8(), &s.sin_addr) != 1) { const auto r = addressOf (a); if (::inet_pton (AF_INET, r.toRawUTF8(), &s.sin_addr) != 1) continue; }
            ::sendto (asks, kAsk, strlen (kAsk), kFlags, (sockaddr*) &s, sizeof (s));
        }
    }
    static juce::String addressOf (const juce::String& name)
    {
        addrinfo h {}, *r = nullptr; h.ai_family = AF_INET; h.ai_socktype = SOCK_STREAM; char b[INET_ADDRSTRLEN] {};
        if (::getaddrinfo (name.toRawUTF8(), nullptr, &h, &r) == 0 && r != nullptr) ::inet_ntop (AF_INET, &((sockaddr_in*) r->ai_addr)->sin_addr, b, sizeof (b));
        if (r != nullptr) ::freeaddrinfo (r);
        return b;
    }
    bool join (const juce::String& address)
    {
        sockaddr_in s {}; s.sin_family = AF_INET; s.sin_port = htons ((uint16_t) port); ::inet_pton (AF_INET, address.toRawUTF8(), &s.sin_addr);
        fd = ::socket (AF_INET, SOCK_STREAM, 0); if (fd < 0) return false;
        quiet (fd); const int on = 1, room = 48 * 1024; ::setsockopt (fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof (on)); ::setsockopt (fd, SOL_SOCKET, SO_SNDBUF, &room, sizeof (room));
        if (::connect (fd, (sockaddr*) &s, sizeof (s)) != 0)
        {
            pollfd f { fd, POLLOUT, 0 }; int e = 0; socklen_t n = sizeof (e);
            if (errno != EINPROGRESS || ::poll (&f, 1, 1500) <= 0 || ::getsockopt (fd, SOL_SOCKET, SO_ERROR, &e, &n) != 0 || e != 0) { ::close (fd); fd = -1; return false; }
        }
        in = {}; heard = juce::Time::getMillisecondCounter(); met = false;
        const juce::ScopedLock g (outLock); out.clear();
        uint8_t w[mjl::kMaxPayload]; mjl::Put o { w }; o.u8 ((uint8_t) kSpeaks); putText (o, juce::SystemStats::getComputerName(), 60); frame (rHello, w, o.n);
        return true;
    }
    void drop (State s = looking)
    {
        if (fd >= 0) ::close (fd);
        fd = -1; met = false; { const juce::ScopedLock g (outLock); out.clear(); }
        changed ([s] (Known& k) { k.state = s; if (s == looking) k.name = {}; k.rgb.fill (0); k.modules.clear(); if (k.sending.how == Sending::going || k.sending.how == Sending::waits) { k.sending.how = Sending::refused; k.sending.words = "the Mini-J went away"; k.sending.at = juce::Time::getMillisecondCounter(); } });
        const juce::ScopedLock g (outLock); job.reset(); jobAt = 0; jobGo = false;
    }
    void take()
    {
        mjl::Get r { in.payload, in.size };
        if (in.type == rWelcome)
        {
            const int speaks = r.u8(); const auto name = getText (r);
            if (speaks != kSpeaks) { changed ([name] (Known& k) { k.name = name; }); strange = true; return; }
            met = true; changed ([name] (Known& k) { k.state = joined; k.name = name; });
        }
        else if (! met) return;
        else if (in.type == mjl::tLights && in.size == mjl::kLights * 3) changed ([this] (Known& k) { memcpy (k.rgb.data(), in.payload, k.rgb.size()); });
        else if (in.type == rFace) { Face f; if (get (in.payload, in.size, f)) changed ([&f] (Known& k) { k.face = f; }); }
        else if (in.type == rModule) { const int n = r.u8(), i = r.u8(); const auto s = getText (r); if (r.ok && i < n) changed ([&] (Known& k) { while (k.modules.size() > n) k.modules.remove (k.modules.size() - 1); while (k.modules.size() < n) k.modules.add ({}); k.modules.set (i, s); }); }
        else if (in.type == rSound) { Sound s; if (get (in.payload, in.size, s)) changed ([&] (Known& k) { auto was = std::move (k.sound.outs); was.resize (s.outs.size()); k.sound = s; k.sound.outs = std::move (was); }); }
        else if (in.type == rOut) { int i; Out o; if (get (in.payload, in.size, i, o)) changed ([&] (Known& k) { if (i < (int) k.sound.outs.size()) k.sound.outs[(size_t) i] = o; }); }
        else if (in.type == rFileIs)
        {
            const int how = r.u8(); const auto s = getText (r); if (! r.ok) return;
            if (how == fSend) { const juce::ScopedLock g (outLock); jobGo = job.getSize() > 0; return; }
            { const juce::ScopedLock g (outLock); job.reset(); jobAt = 0; jobGo = false; }
            changed ([&] (Known& k) { k.sending.how = how == fWaits ? Sending::waits : how == fTaken ? Sending::taken : Sending::refused; k.sending.part = 1; k.sending.words = s; k.sending.at = juce::Time::getMillisecondCounter(); });
        }
        else if (in.type == rCol) { int c; Col k0; if (get (in.payload, in.size, c, k0)) changed ([&] (Known& k) { k.cols[(size_t) c] = k0; }); }
    }
    void run() override
    {
        juce::uint32 askedAt = 0, aliveAt = 0;
        while (! threadShouldExit())
        {
            auto now = juce::Time::getMillisecondCounter();
            if (askedAt == 0 || now - askedAt > (fd >= 0 ? 3000u : 700u)) { ask (now); askedAt = now = juce::Time::getMillisecondCounter(); }
            if (met && now - aliveAt > kAliveMs) { aliveAt = now; const juce::ScopedLock g (outLock); frame (rAlive, nullptr, 0); }
            // a file goes in what room there is, a little at a time, so a hand's word is never long behind it
            float part = -1.0f;
            {
                const juce::ScopedLock g (outLock);
                while (met && jobGo && jobAt < job.getSize() && out.size() < 6000) { const auto n = juce::jmin ((size_t) mjl::kChunk, job.getSize() - jobAt); frame (rPart, (const uint8_t*) job.getData() + jobAt, (int) n); jobAt += n; }
                if (jobGo) part = (float) jobAt / (float) job.getSize();
            }
            if (part >= 0.0f && (part - partSaid > 0.01f || part < partSaid)) { partSaid = part; changed ([part] (Known& k) { if (k.sending.how == Sending::going) k.sending.part = part; }); }
            bool more; { const juce::ScopedLock g (outLock); more = ! out.empty(); }
            pollfd f[3] { { pipes[0], POLLIN, 0 }, { asks, POLLIN, 0 }, { fd, (short) (POLLIN | (more ? POLLOUT : 0)), 0 } };
            ::poll (f, 3, 100);
            now = juce::Time::getMillisecondCounter();
            char b[4096];
            if (f[0].revents != 0) while (::read (pipes[0], b, sizeof (b)) > 0) {}
            if (asks >= 0 && f[1].revents != 0)
            {
                sockaddr_in who {}; socklen_t n = sizeof (who); ssize_t k;
                while ((k = ::recvfrom (asks, b, sizeof (b), 0, (sockaddr*) &who, &n)) > 0)
                {
                    const auto len = (ssize_t) strlen (kHere); if (k <= len || k > len + 80 || memcmp (b, kHere, (size_t) len) != 0 || ! juce::CharPointer_UTF8::isValidString (b + len, (int) (k - len))) continue;
                    char a[INET_ADDRSTRLEN] {}; ::inet_ntop (AF_INET, &who.sin_addr, a, sizeof (a));
                    seen[juce::String::fromUTF8 (b + len, (int) (k - len))] = { a, now };
                }
            }
            juce::StringArray names;
            for (auto it = seen.begin(); it != seen.end();) if (now - it->second.second > 10000) it = seen.erase (it); else { names.add (it->first); ++it; }
            if (names != said) { said = names; changed ([names] (Known& k) { k.units = names; }); }
            juce::String want; { const juce::ScopedLock g (outLock); want = wanted; }
            if (again.exchange (false) && fd >= 0) drop();
            else if (fd >= 0)
            {
                bool gone = now - heard > kGoneMs * 2;
                if ((f[2].revents & POLLOUT) != 0)
                {
                    const juce::ScopedLock g (outLock);
                    const auto k = ::send (fd, out.data(), out.size(), kFlags); if (k > 0) out.erase (out.begin(), out.begin() + k);
                }
                if ((f[2].revents & (POLLIN | POLLHUP | POLLERR)) != 0)
                {
                    const auto k = ::recv (fd, b, sizeof (b), 0);
                    if (k == 0 || (k < 0 && errno != EAGAIN && errno != EINTR)) gone = true;
                    if (k > 0) heard = now;
                    for (int j = 0; j < (int) k && ! strange; ++j) if (in.byte ((uint8_t) b[j])) take();
                }
                if (strange) { strange = false; drop (otherVersion); wait (3000); }
                else if (gone) drop();
            }
            if (fd < 0 && ! seen.empty() && ! threadShouldExit())
            {
                auto it = seen.find (want); if (it == seen.end()) { if (want.isNotEmpty() && said.contains (want)) continue; it = seen.begin(); }
                if (! join (it->second.first)) seen.erase (it);
            }
        }
    }
    RemoteClient& to; const juce::String where; const int port;
    int fd = -1, asks = -1, pipes[2] { -1, -1 }; mjl::Reader in; juce::uint32 heard = 0; bool met = false, strange = false;
    juce::CriticalSection outLock; std::vector<uint8_t> out; uint8_t seq = 0; juce::String wanted; juce::MemoryBlock job; size_t jobAt = 0; bool jobGo = false; float partSaid = 0.0f; std::atomic<bool> again { false };
    std::map<juce::String, std::pair<juce::String, juce::uint32>> seen; juce::StringArray said; juce::String named; juce::uint32 namedAt = 0;
};

RemoteClient::RemoteClient (juce::String where, int port) { wire = std::make_unique<Wire> (*this, std::move (where), port); }
RemoteClient::~RemoteClient() { wire = nullptr; cancelPendingUpdate(); }
void RemoteClient::choose (const juce::String& name) { { const juce::ScopedLock g (wire->outLock); wire->wanted = name; } if (name != now.name) { wire->again = true; wire->wake(); } }
void RemoteClient::handleAsyncUpdate() { { const juce::ScopedLock g (lock); now = coming; } if (now.state != joined) { owed.fill (0.0); marks.fill ({}); } else { const auto t = juce::Time::getMillisecondCounter(); for (size_t c = 0; c < 4; ++c) marks[c].hears (now.cols[c], t); } if (onChange) onChange(); }
const std::array<uint8_t, mjl::kLights * 3>& RemoteClient::lights()
{
    lit = now.rgb; const auto t = juce::Time::getMillisecondCounter();
    if (now.state == joined) for (int c = 0; c < 4; ++c) paint (lit.data(), c, now.cols[(size_t) c], marks[(size_t) c], t);
    return lit;
}
void RemoteClient::say (uint8_t type, const uint8_t* p, int n)
{
    if (now.state != joined) return;
    { const juce::ScopedLock g (wire->outLock); if (wire->out.size() < 60000) wire->frame (type, p, n); }
    wire->wake();
}
bool RemoteClient::send (const juce::File& f)
{
    if (now.state != joined || now.sending.how == Sending::going || now.sending.how == Sending::waits) return false;
    Sending s; s.how = Sending::going; s.file = f.getFileName(); s.at = juce::Time::getMillisecondCounter(); juce::MemoryBlock b;
    if (f.getSize() <= 0 || f.getSize() > (juce::int64) kMostFile || ! f.loadFileAsData (b)) { s.how = Sending::refused; s.words = f.getSize() > (juce::int64) kMostFile ? "it is too large" : "it cannot be read"; }
    { const juce::ScopedLock g (lock); coming.sending = s; } now.sending = s;
    if (s.how == Sending::going)
    {
        uint8_t w[mjl::kMaxPayload]; mjl::Put p { w }; p.u32 ((uint32_t) b.getSize()); p.u32 (mjl::crc32 ((const uint8_t*) b.getData(), b.getSize()));
        // (the end of a name is what says it is a module: a long one is cut in its middle)
        auto name = s.file; const auto end = name.fromFirstOccurrenceOf (".sf000", true, true); auto stem = name.upToFirstOccurrenceOf (".sf000", false, true); while (stem.getNumBytesAsUTF8() + end.getNumBytesAsUTF8() > 180 && stem.isNotEmpty()) stem = stem.dropLastCharacters (1);
        putText (p, stem + end, 200);
        const juce::ScopedLock g (wire->outLock); wire->job = std::move (b); wire->jobAt = 0; wire->jobGo = false; wire->frame (rFile, w, p.n);
    }
    wire->wake(); triggerAsyncUpdate();
    return s.how == Sending::going;
}
void RemoteClient::pick (int i)
{
    if (i < 0 || i >= now.modules.size()) return;
    uint8_t w[mjl::kMaxPayload]; mjl::Put p { w }; p.u8 ((uint8_t) i); putText (p, now.modules[i], 100); say (rPick, w, p.n);
}
void RemoteClient::turn (int c, double by)
{ if (c >= 0 && c < 4) marks[(size_t) c].on = false;
    auto& o = owed[(size_t) c]; o += by; const auto n = (int32_t) std::llround (juce::jlimit (-1.0, 1.0, o) * 16777216.0); if (n == 0) return;
    o -= n / 16777216.0;
    uint8_t w[8]; mjl::Put p { w }; p.u8 ((uint8_t) c); p.u32 ((uint32_t) n); say (rTurn, w, p.n);
}
void RemoteClient::fader (int c, float to)
{
    uint8_t w[4]; mjl::Put p { w }; p.u8 ((uint8_t) c); p.u16 ((uint16_t) juce::roundToInt (juce::jlimit (0.0f, 1.0f, to) * 65535.0f)); say (rFader, w, p.n);
}
}
