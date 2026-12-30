#include "RemoteHost.h"
#include "BinaryData.h"
#if JUCE_LINUX || JUCE_MAC
 #include <arpa/inet.h>
 #include <fcntl.h>
 #include <netinet/in.h>
 #include <netinet/tcp.h>
 #include <poll.h>
 #include <sys/socket.h>
 #include <unistd.h>
#endif

namespace sf0
{
using namespace rl;

#if JUCE_LINUX || JUCE_MAC
static void quiet (int fd)
{
    ::fcntl (fd, F_SETFL, ::fcntl (fd, F_GETFL, 0) | O_NONBLOCK); ::fcntl (fd, F_SETFD, FD_CLOEXEC);
   #if JUCE_MAC
    const int on = 1; ::setsockopt (fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof (on));
   #endif
}
#if JUCE_MAC
constexpr int kSendFlags = 0;
#else
constexpr int kSendFlags = MSG_NOSIGNAL;
#endif

// Something to stand at that door and listen; -1 if it is not to be had. port: which, and which it came to be.
static int doorAt (int& port)
{
    sockaddr_in a {}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl (INADDR_ANY); a.sin_port = htons ((uint16_t) port); const int on = 1;
    const int fd = ::socket (AF_INET, SOCK_STREAM, 0); if (fd < 0) return -1;
    // (little held on the way in: a hand's word behind a long file is behind only that much of it)
    const int room = 64 * 1024; quiet (fd); ::setsockopt (fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof (on)); ::setsockopt (fd, SOL_SOCKET, SO_RCVBUF, &room, sizeof (room));
    if (::bind (fd, (sockaddr*) &a, sizeof (a)) != 0 || ::listen (fd, 16) != 0) { ::close (fd); return -1; }
    socklen_t n = sizeof (a); ::getsockname (fd, (sockaddr*) &a, &n); port = ntohs (a.sin_port); return fd;
}

RemoteHost::RemoteHost (int port, int webPort) : juce::Thread ("Mini-J remote")
{
    if (webPort != 0) { int p = juce::jmax (0, webPort); web = doorAt (p); if (web < 0 && webPort == kWebPort) { p = kWebPortElse; web = doorAt (p); } if (web >= 0) webAt = p; }
    sockaddr_in a {}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl (INADDR_ANY); a.sin_port = htons ((uint16_t) port);
    const int on = 1;
    listener = ::socket (AF_INET, SOCK_STREAM, 0); if (listener >= 0) { const int room = 64 * 1024; quiet (listener); ::setsockopt (listener, SOL_SOCKET, SO_REUSEADDR, &on, sizeof (on)); ::setsockopt (listener, SOL_SOCKET, SO_RCVBUF, &room, sizeof (room)); }
    if (listener < 0 || ::bind (listener, (sockaddr*) &a, sizeof (a)) != 0 || ::listen (listener, 4) != 0) { if (listener >= 0) ::close (listener); listener = -1; return; }
    socklen_t n = sizeof (a); ::getsockname (listener, (sockaddr*) &a, &n); at = ntohs (a.sin_port);
    asks = ::socket (AF_INET, SOCK_DGRAM, 0);
    if (asks >= 0) { quiet (asks); ::setsockopt (asks, SOL_SOCKET, SO_REUSEADDR, &on, sizeof (on)); if (::bind (asks, (sockaddr*) &a, sizeof (a)) != 0) { ::close (asks); asks = -1; } }
    if (::pipe (pipes) == 0) { quiet (pipes[0]); quiet (pipes[1]); }
    startThread();
}
RemoteHost::~RemoteHost()
{
    signalThreadShouldExit(); wake(); stopThread (2000); cancelPendingUpdate();
    for (auto& p : players_) ::close (p->fd);
    for (int f : { web, listener, asks, pipes[0], pipes[1] }) if (f >= 0) ::close (f);
}
void RemoteHost::wake() { if (pipes[1] >= 0) { const char c = 1; (void) ! ::write (pipes[1], &c, 1); } }

void RemoteHost::send (Player& p, uint8_t type, const uint8_t* d, int n)
{
    uint8_t w[mjl::kMaxWire]; const int len = mjl::encode (w, type, p.seq++, d, n);
    if (p.way == Player::ws) { p.out.push_back (0x82); if (len < 126) p.out.push_back ((uint8_t) len); else { p.out.push_back (126); p.out.push_back ((uint8_t) (len >> 8)); p.out.push_back ((uint8_t) len); } }
    p.out.insert (p.out.end(), w, w + len);
}
void RemoteHost::everything (Player& p)
{
    uint8_t w[mjl::kMaxPayload];
    const juce::ScopedLock g (showLock);
    send (p, mjl::tLights, rgb.data(), (int) rgb.size()); send (p, rFace, w, put (w, faceNow));
    for (int c = 0; c < 4; ++c) send (p, rCol, w, put (w, c, cols[(size_t) c]));
    for (int i = 0; i < names.size(); ++i) { mjl::Put o { w }; o.u8 ((uint8_t) names.size()); o.u8 ((uint8_t) i); putText (o, names[i], 100); send (p, rModule, w, o.n); }
    sendUpdate (p); sendNet (p);
}
void RemoteHost::sendNet (Player& p) { if (! netNow.there) return; uint8_t w[mjl::kMaxPayload]; send (p, rNet, w, put (w, netNow)); for (size_t i = 0; i < netNow.list.size(); ++i) send (p, rNetOne, w, put (w, (int) i, netNow.list[i])); }
void RemoteHost::sendUpdate (Player& p)
{
    if (! updateNow.there) return;
    uint8_t w[mjl::kMaxPayload]; send (p, rUpdate, w, put (w, updateNow));
    // (what is new may be longer than one frame: cut between two letters)
    juce::String a = updateNow.notes, b; while (a.getNumBytesAsUTF8() > 250) { b = a.getLastCharacters (1) + b; a = a.dropLastCharacters (1); }
    const juce::String s[4] { updateNow.says, updateNow.last, a, b };
    for (int i = 0; i < 4; ++i) { mjl::Put o { w }; o.u8 ((uint8_t) i); putText (o, s[i], 250); send (p, rUpdateSays, w, o.n); }
}
void RemoteHost::refuse (Player& p, const juce::String& why)
{
    if (p.file != nullptr) { const auto d = p.file->getFile().getParentDirectory(); p.file = nullptr; d.deleteRecursively(); }
    p.busy = false; uint8_t w[mjl::kMaxPayload]; mjl::Put o { w }; o.u8 (fRefused); putText (o, why, 200); send (p, rFileIs, w, o.n);
}
void RemoteHost::take (Player& p, juce::uint32 now)
{
    p.heard = now;
    if (p.met && p.in.type == rPart)
    {
        if (p.file == nullptr) return;
        const auto n = (juce::uint32) p.in.size;
        if (n == 0 || n > p.fileLeft || ! p.file->write (p.in.payload, n)) { refuse (p, "it did not arrive whole"); return; }
        p.crcNow = mjl::crc32 (p.in.payload, n, p.crcNow); p.fileLeft -= n;
        if (p.fileLeft > 0) return;
        const auto f = p.file->getFile(); p.file->flush(); const bool good = p.file->getStatus().wasOk() && p.crcNow == p.fileCrc;
        if (! good) { refuse (p, "it did not arrive whole"); return; }
        p.file = nullptr; event ({ rFile, 0, 0.0f, p.id, f.getFullPathName() });
        return;
    }
    if (now - p.windowAt >= 1000) { p.windowAt = now; p.inWindow = 0; }
    if (++p.inWindow > 2000) return;                                        // (more than any hand does)
    mjl::Get r { p.in.payload, p.in.size };
    if (! p.met)
    {
        if (p.in.type != rHello) return;
        const int speaks = r.u8(); p.name = getText (r); if (! r.ok) return;
        uint8_t w[mjl::kMaxPayload]; mjl::Put o { w }; o.u8 ((uint8_t) kSpeaks); putText (o, juce::SystemStats::getComputerName(), 60);
        send (p, rWelcome, w, o.n);
        if (speaks != kSpeaks) return;                                      // (it is told which this one speaks, and says so)
        if (p.way == Player::ws) if (const auto who = addressOf (p); who != 0) { shown.erase (std::remove_if (shown.begin(), shown.end(), [who] (auto& s) { return s.first == who; }), shown.end()); if (shown.size() > 60) shown.erase (shown.begin()); shown.push_back ({ who, juce::Time::getMillisecondCounter() }); }
        p.met = true; ++joined; everything (p); event ({ rHello, 0, 0.0f, p.id, p.name });
        return;
    }
    if (p.in.type == rRun || p.in.type == rNext) { event ({ p.in.type, 0, 0.0f, p.id, {} }); return; }
    if (p.in.type == rSoundDo) { const int what = r.u8(), figure = r.u8(); const auto s = getText (r); if (r.ok) event ({ rSoundDo, what, (float) figure, p.id, s }); return; }
    if (p.in.type == rNetDo) { const int what = r.u8(), hid = r.u8(); const auto s = getText (r), k = getText (r); if (r.ok) event ({ rNetDo, what, (float) hid, p.id, s, k }); return; }
    if (p.in.type == rUpdateDo) { const int what = r.u8(); if (r.ok) event ({ rUpdateDo, what, 0.0f, p.id, {} }); return; }
    if (p.in.type == rDrop) { const int i = r.u8(); const auto s = getText (r); if (r.ok && s.isNotEmpty()) event ({ rDrop, i, 0.0f, p.id, s }); return; }
    if (p.in.type == rPick) { const int i = r.u8(); const auto s = getText (r); if (r.ok) event ({ rPick, i, 0.0f, p.id, s }); return; }
    if (p.in.type == rFile)
    {
        const auto size = r.u32(), crc = r.u32(); const auto name = juce::File::createLegalFileName (getText (r));
        if (! r.ok || p.busy) { if (p.busy) return; refuse (p, "it did not arrive whole"); return; }
        juce::String end; for (auto* e : { ".sf000", ".sf000.zip", ".sf000.json", ".minij" }) if (name.endsWithIgnoreCase (e)) end = e;
        if (end.isEmpty()) { refuse (p, "it is not a module"); return; }
        const auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory);
        if (size == 0 || size > kMostFile || tmp.getBytesFreeOnVolume() < (juce::int64) size * 3) { refuse (p, size > kMostFile ? "it is too large" : "there is no room for it"); return; }
        const auto dir = tmp.getNonexistentChildFile ("minij-remote", {}); 
        if (dir.createDirectory().wasOk()) p.file = dir.getChildFile (name).createOutputStream();
        if (p.file == nullptr) { dir.deleteRecursively(); refuse (p, "there is no room for it"); return; }
        p.fileLeft = size; p.fileCrc = crc; p.crcNow = 0; p.busy = true;
        const uint8_t w[2] = { fSend, 0 }; send (p, rFileIs, w, 2); return;
    }
    if (p.in.type < rKnob || p.in.type > rFader) return;
    const int c = r.u8();
    const float v = p.in.type == rTurn ? (float) ((int32_t) r.u32() / 16777216.0) : p.in.type == rFader ? r.u16() / 65535.0f : (float) r.u8();
    if (r.ok && c < 4) event ({ p.in.type, c, p.in.type == rTurn ? juce::jlimit (-1.0f, 1.0f, v) : v, p.id, {} });
}
void RemoteHost::event (Ev e)
{
    { const juce::ScopedLock g (evLock); if (evs.size() < 4000 || e.type == 0) evs.push_back (std::move (e)); }
    triggerAsyncUpdate();
}

void RemoteHost::run()
{
    while (! threadShouldExit())
    {
        std::vector<pollfd> f; f.push_back ({ listener, POLLIN, 0 }); f.push_back ({ asks, POLLIN, 0 }); f.push_back ({ pipes[0], POLLIN, 0 }); f.push_back ({ web, POLLIN, 0 });
        for (auto& p : players_) f.push_back ({ p->fd, (short) (POLLIN | (p->out.empty() ? 0 : POLLOUT)), 0 });
        ::poll (f.data(), (nfds_t) f.size(), 200);
        const auto now = juce::Time::getMillisecondCounter();
        char b[2048];
        if (f[2].revents != 0) while (::read (pipes[0], b, sizeof (b)) > 0) {}
        if (f[1].revents != 0)
        {
            sockaddr_in who {}; socklen_t n = sizeof (who);
            const auto k = ::recvfrom (asks, b, sizeof (b), 0, (sockaddr*) &who, &n);
            if (k == (ssize_t) strlen (kAsk) && memcmp (b, kAsk, (size_t) k) == 0) { const auto s = juce::String (kHere) + juce::SystemStats::getComputerName(); ::sendto (asks, s.toRawUTF8(), s.getNumBytesAsUTF8(), kSendFlags, (sockaddr*) &who, n); }
        }
        for (size_t i = 0; i < players_.size(); ++i)
        {
            auto& p = *players_[i]; bool gone = (f[4 + i].revents & (POLLERR | POLLNVAL)) != 0 || now - p.heard > (p.way == Player::http ? 8000u : p.way == Player::ws ? 3000u : kGoneMs);
            if ((f[4 + i].revents & (POLLIN | POLLHUP)) != 0)
            {
                const auto k = ::recv (p.fd, b, sizeof (b), 0);
                if (k == 0 || (k < 0 && errno != EAGAIN && errno != EINTR)) gone = true;
                if (k > 0 && p.way != Player::wire) { browser (p, b, (int) k, now); gone = gone || (p.ends && p.out.empty()); }
                else for (int j = 0; j < (int) k; ++j) if (p.in.byte ((uint8_t) b[j])) take (p, now);
                if (p.way != Player::http && ! p.met && p.in.bad > 0) gone = true;                   // (something else has the wrong door)
            }
            if (gone) { ::close (p.fd); p.fd = -1; if (p.met) { --joined; event ({ 0, 0, 0.0f, p.id, p.name }); } }
        }
        players_.erase (std::remove_if (players_.begin(), players_.end(), [] (auto& p) { return p->fd < 0; }), players_.end());
        for (const int door : { listener, web })
        {
            if (door < 0 || f[door == web ? 3 : 0].revents == 0) continue;
            const int fd = ::accept (door, nullptr, nullptr);
            if (fd >= 0 && players_.size() >= 40) ::close (fd);
            else if (fd >= 0)
            {
                quiet (fd); const int on = 1; ::setsockopt (fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof (on));
                auto p = std::make_unique<Player>(); p->fd = fd; p->id = nextId++; p->heard = now; p->way = door == web ? Player::http : Player::wire; players_.push_back (std::move (p));
            }
        }
        {
            const juce::ScopedLock g (showLock);
            uint8_t w[mjl::kMaxPayload];
            for (auto& p : players_)
            {
                if (! p->met) continue;
                // (behind: the lights that matter are the next ones)
                if (rgbNew && p->out.size() < 4096) send (*p, mjl::tLights, rgb.data(), (int) rgb.size());
                if (faceNew || now - p->spoke > 1000) { p->spoke = now; send (*p, rFace, w, put (w, faceNow)); }      // (now and then in any case: a box with nothing new to say is still there)
                for (int c = 0; c < 4; ++c) if (colNew[(size_t) c]) send (*p, rCol, w, put (w, c, cols[(size_t) c]));
            }
            for (auto& a : answers) for (auto& p : players_) if (p->id == a.who) { if (a.how != fWaits) p->busy = false; mjl::Put o { w }; o.u8 (a.how); putText (o, a.words, 200); send (*p, rFileIs, w, o.n); }
            answers.clear();
            if (namesNew) for (auto& p : players_) if (p->met) for (int i = 0; i < names.size(); ++i) { mjl::Put o { w }; o.u8 ((uint8_t) names.size()); o.u8 ((uint8_t) i); putText (o, names[i], 100); send (*p, rModule, w, o.n); }
            if (soundNew) for (auto& p : players_) if (p->met && p->out.size() < 60000) { send (*p, rSound, w, put (w, soundNow)); for (size_t i = 0; i < soundNow.outs.size(); ++i) send (*p, rOut, w, put (w, (int) i, soundNow.outs[i])); }
            if (updateNew) for (auto& p : players_) if (p->met && p->out.size() < 60000) sendUpdate (*p);
            if (netNew) for (auto& p : players_) if (p->met && p->out.size() < 60000) sendNet (*p);
            namesNew = soundNew = updateNew = netNew = false;
            rgbNew = faceNew = false; colNew.fill (false);
        }
        for (auto& p : players_)
        {
            if (p->out.empty()) continue;
            const auto k = ::send (p->fd, p->out.data(), p->out.size(), kSendFlags);
            if (k > 0) p->out.erase (p->out.begin(), p->out.begin() + k);
            if (k > 0 && p->way == Player::http) p->heard = now;
            if (p->out.size() > (p->way == Player::http ? 4000000u : 200000u)) p->heard = now - 60000;       // (it is not listening)
            if (p->ends && p->out.empty()) { ::shutdown (p->fd, SHUT_WR); p->ends = false; }
        }
    }
}

// ==================================================================================== a browser
static std::string sha1of (std::string m)
{
    uint32_t h[5] { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0 }; const uint64_t bits = m.size() * 8; m += (char) 0x80; while (m.size() % 64 != 56) m += (char) 0;
    for (int i = 7; i >= 0; --i) m += (char) (bits >> (i * 8));
    auto rol = [] (uint32_t v, int n) { return v << n | v >> (32 - n); };
    for (size_t o = 0; o < m.size(); o += 64)
    {
        uint32_t w[80]; for (int i = 0; i < 16; ++i) w[i] = (uint32_t) (uint8_t) m[o + (size_t) i * 4] << 24 | (uint32_t) (uint8_t) m[o + (size_t) i * 4 + 1] << 16 | (uint32_t) (uint8_t) m[o + (size_t) i * 4 + 2] << 8 | (uint8_t) m[o + (size_t) i * 4 + 3];
        for (int i = 16; i < 80; ++i) w[i] = rol (w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; ++i) { const uint32_t f = i < 20 ? (b & c) | (~b & d) : i < 40 ? b ^ c ^ d : i < 60 ? (b & c) | (b & d) | (c & d) : b ^ c ^ d, k = i < 20 ? 0x5a827999 : i < 40 ? 0x6ed9eba1 : i < 60 ? 0x8f1bbcdc : 0xca62c1d6, t = rol (a, 5) + f + e + k + w[i]; e = d; d = c; c = rol (b, 30); b = a; a = t; }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    std::string r; for (auto v : h) for (int i = 3; i >= 0; --i) r += (char) (v >> (i * 8)); return r;
}
// Whether this is a name the box itself goes by: an address, a bare name, or one that ends in .local. (A page from anywhere
// else that has its own name point here, or that opens a socket here behind its reader's back, is not let in.)
static bool ownName (juce::String host)
{
    host = host.toLowerCase().trim(); if (host.isEmpty() || host.length() > 100) return false;
    host = host.upToFirstOccurrenceOf (":", false, false);
    if (host.containsOnly ("0123456789.")) return true;
    return host.containsOnly ("abcdefghijklmnopqrstuvwxyz0123456789-.") && (host.endsWith (".local") || ! host.containsChar ('.'));
}
// What the box has noted down of its last starts, newest first: a line a second of its sound, its heat and its supply, for
// whoever made it. As much of each as is worth sending. No password, no network's name and none of the music is in it.
juce::MemoryBlock RemoteHost::report() const
{
    juce::MemoryOutputStream out; juce::File from; { const juce::ScopedLock g (showLock); from = logs; out << "Mini-J " << updateNow.version << "\n"; }
    auto files = from == juce::File() ? juce::Array<juce::File>() : from.findChildFiles (juce::File::findFiles, false, "box-*.jsonl"); files.sort();
    for (int i = files.size(), n = 0; --i >= 0 && n < 8 && out.getDataSize() < 3000000; ++n)
    {
        juce::FileInputStream in (files[i]); if (! in.openedOk()) continue;
        const auto size = in.getTotalLength(), most = (juce::int64) (n == 0 ? 1800000 : 500000);
        out << "== " << files[i].getFileName() << "\n"; if (size > most) { in.setPosition (size - most); in.readNextLine(); }
        out.writeFromInputStream (in, most); out << "\n";
    }
    return out.getMemoryBlock();
}
juce::uint32 RemoteHost::addressOf (const Player& p) const { sockaddr_in a {}; socklen_t k = sizeof (a); return ::getpeername (p.fd, (sockaddr*) &a, &k) == 0 && a.sin_family == AF_INET ? (juce::uint32) a.sin_addr.s_addr : 0; }
void RemoteHost::answer (Player& p)
{
    const auto lines = juce::StringArray::fromLines (juce::String::fromUTF8 (p.asked.data(), juce::CharPointer_UTF8::isValidString (p.asked.data(), (int) p.asked.size()) ? (int) p.asked.size() : 0));
    const auto first = juce::StringArray::fromTokens (lines[0], " ", "");
    auto head = [&] (const char* n) { for (auto& l : lines) if (l.startsWithIgnoreCase (juce::String (n) + ":")) return l.fromFirstOccurrenceOf (":", false, false).trim(); return juce::String(); };
    auto say = [&p] (const char* status, const char* type, const void* d, size_t n, const char* more = "")
    {
        const auto h = juce::String ("HTTP/1.1 ") + status + "\r\nContent-Type: " + type + "\r\nContent-Length: " + juce::String ((juce::int64) n) + "\r\nConnection: close\r\nX-Frame-Options: DENY\r\nX-Content-Type-Options: nosniff\r\n" + more + "\r\n";
        p.out.insert (p.out.end(), h.toRawUTF8(), h.toRawUTF8() + h.getNumBytesAsUTF8()); p.out.insert (p.out.end(), (const uint8_t*) d, (const uint8_t*) d + n); p.ends = true;
    };
    auto no = [&] (const char* s) { say (s, "text/plain", s, strlen (s)); };
    if (first.size() < 3 || first[0] != "GET") { no ("405 Not here"); return; }
    const auto host = head ("Host"), path = first[1].upToFirstOccurrenceOf ("?", false, false);
    if (! ownName (host))
    {
        // (a phone tries its maker's address to see whether a network is any good. One that has been on the page is told it is,
        // or it would leave Mini-J's own for having no internet)
        const auto now = juce::Time::getMillisecondCounter(), who = addressOf (p); bool been = false;
        for (auto& s : shown) if (who != 0 && s.first == who && now - s.second < 1800000) { s.second = now; been = true; }
        if (been)
        {
            static const char* const apple = "<HTML><HEAD><TITLE>Success</TITLE></HEAD><BODY>Success</BODY></HTML>", *const windows = "Microsoft Connect Test";
            if (path == "/hotspot-detect.html" || path == "/library/test/success.html") { say ("200 OK", "text/html", apple, strlen (apple), "Cache-Control: no-store\r\n"); return; }
            if (path == "/generate_204" || path == "/gen_204") { say ("204 No Content", "text/plain", "", 0); return; }
            if (path == "/connecttest.txt") { say ("200 OK", "text/plain", windows, strlen (windows)); return; }
        }
        // (another name that leads here: on Mini-J's own network every name does, and a phone that asks for its maker's is shown
        // the page that way. To the address it came in by, and to nothing it has asked for)
        sockaddr_in a {}; socklen_t k = sizeof (a);
        if (path == "/ws" || ::getsockname (p.fd, (sockaddr*) &a, &k) != 0) { no ("403 By another name"); return; }
        char ip[INET_ADDRSTRLEN] {}; ::inet_ntop (AF_INET, &a.sin_addr, ip, sizeof (ip)); const int port = ntohs (a.sin_port);
        say ("302 Found", "text/plain", "", 0, ("Cache-Control: no-store\r\nLocation: http://" + juce::String (ip) + (port == 80 ? juce::String() : ":" + juce::String (port)) + "/\r\n").toRawUTF8()); return;
    }
    if (path == "/ws")
    {
        const auto key = head ("Sec-WebSocket-Key"), from = head ("Origin");
        if (! head ("Upgrade").equalsIgnoreCase ("websocket") || key.length() < 16 || key.length() > 64) { no ("400 Not a WebSocket"); return; }
        if (from.fromFirstOccurrenceOf ("://", false, false).toLowerCase() != host.toLowerCase()) { no ("403 From another page"); return; }
        const auto sum = sha1of ((key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").toStdString());
        const auto h = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + juce::Base64::toBase64 (sum.data(), sum.size()) + "\r\n\r\n";
        p.out.insert (p.out.end(), h.toRawUTF8(), h.toRawUTF8() + h.getNumBytesAsUTF8()); p.way = Player::ws; p.fr.have = 0; p.fr.left = 0; return;
    }
    if (path == "/") say ("200 OK", "text/html; charset=utf-8", BinaryData::index_remote_html, (size_t) BinaryData::index_remote_htmlSize, "Cache-Control: no-cache\r\n");
    else if (path == "/case") say ("200 OK", "application/octet-stream", BinaryData::minij_mesh, (size_t) BinaryData::minij_meshSize, "Content-Encoding: deflate\r\nCache-Control: max-age=3600\r\n");
    else if (path == "/letters") say ("200 OK", "font/ttf", BinaryData::BarlowSemiCondensedSemiBold_ttf, (size_t) BinaryData::BarlowSemiCondensedSemiBold_ttfSize, "Cache-Control: max-age=86400\r\n");
    else if (path == "/icon.png" || path == "/apple-touch-icon.png" || path == "/favicon.ico") say ("200 OK", "image/png", BinaryData::iconremote_png, (size_t) BinaryData::iconremote_pngSize, "Cache-Control: max-age=86400\r\n");
    else if (path == "/app.webmanifest") { static const char* const m = R"({"name":"Mini-J","short_name":"Mini-J","display":"fullscreen","orientation":"any","start_url":"/","background_color":"#1b1a16","theme_color":"#1b1a16","icons":[{"src":"/icon.png","sizes":"512x512","type":"image/png"}]})"; say ("200 OK", "application/manifest+json", m, strlen (m)); }
    else if (path == "/report") { const auto r = report(); say ("200 OK", "text/plain; charset=utf-8", r.getData(), r.getSize(), "Cache-Control: no-store\r\nContent-Disposition: attachment; filename=\"Mini-J report.txt\"\r\n"); }
    else no ("404 Nothing here");
}
void RemoteHost::browser (Player& p, const char* b, int n, juce::uint32 now)
{
    int i = 0;
    if (p.way == Player::http)
    {
        if (p.ends || p.asked.size() > 16000) return;
        p.asked.append (b, (size_t) n); const auto end = p.asked.find ("\r\n\r\n");
        if (end == std::string::npos) { if (p.asked.size() > 16000) p.heard = now - 60000; return; }
        const int had = (int) p.asked.size() - n; i = juce::jmax (0, (int) end + 4 - had); p.asked.resize (end); p.heard = now; answer (p); p.asked.clear();
        if (p.way != Player::ws) return;
    }
    auto& f = p.fr;
    for (; i < n; ++i)
    {
        const auto c = (uint8_t) b[i];
        if (f.left > 0)
        {
            const auto v = (uint8_t) (c ^ f.mask[f.at++ & 3]); --f.left;
            if (f.op != 8 && f.op != 9 && f.op != 10 && p.in.byte (v)) take (p, now);
            continue;
        }
        f.head[f.have++] = c; if (f.have < 2) continue;
        const int len = f.head[1] & 127, more = len == 126 ? 2 : len == 127 ? 8 : 0;
        if ((f.head[1] & 128) == 0) { p.heard = now - 60000; return; }          // (a browser always covers what it says)
        if (f.have < 2 + more + 4) continue;
        juce::uint64 k = (juce::uint64) len; if (more > 0) { k = 0; for (int j = 0; j < more; ++j) k = k << 8 | f.head[2 + j]; }
        if (k > 1u << 20) { p.heard = now - 60000; return; }
        memcpy (f.mask, f.head + 2 + more, 4); f.op = f.head[0] & 15; f.left = k; f.at = 0; f.have = 0;
        if (f.op == 8) { p.heard = now - 60000; return; }                        // (it says goodbye)
        if (f.op == 9) { p.out.push_back (0x8a); p.out.push_back (0); }
    }
}
#else
RemoteHost::RemoteHost (int, int) : juce::Thread ("Mini-J remote") {}
RemoteHost::~RemoteHost() {}
void RemoteHost::run() {}
void RemoteHost::wake() {}
void RemoteHost::event (Ev) {}
#endif

// ==================================================================================== the message thread's side
void RemoteHost::lights (const uint8_t* w)
{
    if (joined.load() == 0) return;
    { const juce::ScopedLock g (showLock); if (memcmp (rgb.data(), w, rgb.size()) == 0) return; memcpy (rgb.data(), w, rgb.size()); rgbNew = true; }
    wake();
}
void RemoteHost::face (const Face& f) { { const juce::ScopedLock g (showLock); if (f == faceNow) return; faceNow = f; faceNew = true; } wake(); }
void RemoteHost::col (int c, const Col& k) { { const juce::ScopedLock g (showLock); if (k == cols[(size_t) c]) return; cols[(size_t) c] = k; colNew[(size_t) c] = true; } wake(); }

void RemoteHost::modules (const juce::StringArray& n)
{
    { const juce::ScopedLock g (showLock); auto m = n; m.removeRange (250, m.size()); if (m == names) return; names = m; namesNew = true; }
    wake();
}
void RemoteHost::sound (const Sound& s) { { const juce::ScopedLock g (showLock); soundNow = s; if (soundNow.outs.size() > 60) soundNow.outs.resize (60); soundNew = true; } wake(); }
void RemoteHost::update (const Update& u) { { const juce::ScopedLock g (showLock); if (u == updateNow) return; updateNow = u; updateNew = true; } wake(); }
void RemoteHost::net (const Net& n) { { const juce::ScopedLock g (showLock); if (n == netNow) return; netNow = n; if (netNow.list.size() > 40) netNow.list.resize (40); netNew = true; } wake(); }
void RemoteHost::fileIs (int who, FileIs how, const juce::String& words) { { const juce::ScopedLock g (showLock); answers.push_back ({ who, how, words }); } wake(); }

void RemoteHost::letGo (int who)
{
    for (auto& h : held) if (h[0] == who) { if (h[1]) { if (onKey) onKey (h[2], false); } else if (onKnobGone) onKnobGone (h[2]); }
    held.erase (std::remove_if (held.begin(), held.end(), [who] (auto& h) { return h[0] == who; }), held.end());
}
void RemoteHost::handleAsyncUpdate()
{
    std::deque<Ev> now; { const juce::ScopedLock g (evLock); now.swap (evs); }
    // (turns that came together are one turn, and of a fader's places the last is where it is: a slow moment is not a long one)
    for (size_t i = 0; i + 1 < now.size();)
    {
        auto& a = now[i]; auto& b = now[i + 1];
        if (a.type == b.type && a.c == b.c && a.who == b.who && (a.type == rTurn || a.type == rFader)) { if (a.type == rTurn) b.v += a.v; now.erase (now.begin() + (long) i); } else ++i;
    }
    for (auto& e : now)
        switch (e.type)
        {
            case rSoundDo: if (onSound) onSound (e.c, (int) e.v, e.text); break;
            case rNetDo:  if (onNet) onNet (e.c, e.v > 0.5f, e.text, e.more); break;
            case rUpdateDo: if (onUpdate) onUpdate (e.c); break;
            case rDrop:   if (onDrop) onDrop (e.c, e.text); break;
            case rPick:   if (onPick) onPick (e.c, e.text); break;
            case rFile:   if (onFile) onFile (juce::File (e.text), e.who); else juce::File (e.text).getParentDirectory().deleteRecursively(); break;
            case 0:       letGo (e.who); if (onSay) onSay ("remote gone: " + e.text); break;
            case rHello:  if (onSay) onSay ("played from " + e.text); break;
            case rRun:    if (onRun) onRun(); break;
            case rNext:   if (onNext) onNext(); break;
            case rTurn:   if (onTurn) onTurn (e.c, e.v); break;
            case rFader:  if (onFader) onFader (e.c, e.v); break;
            default:
            {
                const int key = e.type == rKey; const bool down = e.v > 0.5f && e.v < 1.5f;
                const std::array<int, 3> h { e.who, key, e.c }; const auto it = std::find (held.begin(), held.end(), h);
                if (down == (it != held.end())) break;
                if (down) held.push_back (h); else held.erase (it);
                if (! key && e.v > 1.5f) { if (onKnobGone) onKnobGone (e.c); break; }
                if (auto& f = key ? onKey : onKnob) f (e.c, down);
            }
        }
}
}
