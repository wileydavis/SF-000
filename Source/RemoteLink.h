#pragma once
// A Mini-J played from another machine on the same network: what goes between the box (RemoteHost.h) and Mini-J Remote
// (remote/). The same frames as on the board's wire (box/link/minij_link.h), over TCP, with words of their own, 64 and up; the
// lights go as the board's own do, all 52. The box is found by asking the network out loud (UDP) and it says its name.
//
// A phone or anything with a browser plays it too: the box serves the page itself (remote/web/index.html), and the page says
// the same words in the same frames, over a WebSocket at /ws.
//
// What can come this way: a hand (a knob, a key, a fader, RUN, a module chosen), and a module's file, which is taken in as one
// from a USB stick is, by the same code, when the music is stopped; and an update, which is only ever one its maker has signed.
// Nothing that comes this way can read a file, put anything else in the box, or take a module away.
#include "../box/link/minij_link.h"
#include "HandTable.h"
#include <juce_core/juce_core.h>

namespace sf0::rl
{
constexpr int kPort = 47800, kWebPort = 80, kWebPortElse = 8080;      // (80 so that the address is only a name; the other where 80 is not to be had)
constexpr int kSpeaks = 1;
constexpr juce::uint32 kMostFile = 256u * 1024u * 1024u;
constexpr const char* kAsk = "MINIJ?1";             // out loud; and the answer: this and the name
constexpr const char* kHere = "MINIJ!1 ";
constexpr juce::uint32 kGoneMs = 2000, kAliveMs = 400;

enum Type : uint8_t
{
    // from the remote
    rHello = 64,        // speaks u8, its name
    rKnob = 65,         // which u8, down u8 (2: up again, but it was no press: the finger was taken away)
    rKey = 66,          // which u8, down u8
    rTurn = 67,         // which u8, how much of the whole travel i32 / 2^24
    rFader = 68,        // which u8, where u16 / 65535
    rRun = 69, rNext = 70,
    rAlive = 71,        // several times a second, so a hand that is gone is known to be
    rPick = 72,         // which of its modules u8, and that one's name (another there by now: nothing)
    rFile = 73,         // a module's file: how long u32, crc32 u32, its name
    rPart = 74,         // the next 256 bytes of it, or what is left
    rSoundDo = 75,      // where its sound goes: SoundDo u8, a figure u8, words (an interface's name, or headphones' address)
    rUpdateDo = 76,     // its updates: UpdateDo u8
    rNetDo = 77,        // its Wi-Fi: NetDo u8, hidden u8, a network's name (or a country's two letters), its password
    rDrop = 78,         // one of its modules, to be deleted: which u8, and its name (another there by now: nothing)
    // from the box
    rWelcome = 80,      // speaks u8, its name
    rFace = 81,         // Face
    rCol = 82,          // Col
    rModule = 83,       // one of its modules: how many u8, which u8, its name
    rSound = 85,        // Sound
    rOut = 86,          // one place it can go: which u8, Out (how many: in rSound, before them)
    rUpdate = 87,       // Update, but for its words
    rUpdateSays = 88,   // which u8 (0 says, 1 last, 2 and 3 what is new), the words
    rNet = 89,          // Net
    rNetOne = 90,       // a network it can see or knows: which u8, NetOne (how many: in rNet, before them)
    rFileIs = 84        // the file: FileIs, and words to go with it
};

enum FileIs : uint8_t { fSend = 0, fWaits = 1, fTaken = 2, fRefused = 3 };      // (send it; here, and waiting for the music to stop; taken in; no)

// (dTell: what there is, said for some seconds from now; dPair: which two of its outputs; dLevel: 0 to 100, for headphones)
enum SoundDo : uint8_t { dTell = 0, dAny, dInterface, dHeadphones, dLook, dForget, dPair, dLevel };
// Its updates (box/update/minij-update does them; docs/UPDATES.md). A remote can ask for what the maker has signed to go in, and
// for nothing else: which builds the box takes, and what it trusts, is not said here.
enum UpdateDo : uint8_t { uTell = 0, uCheck, uInstall, uAutoOn, uAutoOff, uBack, uSeen };
struct Update
{
    enum { idle = 0, looking, fetching, installing };
    bool there = false, automatic = false, ready = false, bad = false, test = false; int state = 0, part = 0; juce::String version, offer, back, says, last, notes;
    bool operator== (const Update& o) const { return there == o.there && automatic == o.automatic && ready == o.ready && bad == o.bad && test == o.test && state == o.state && part == o.part && version == o.version && offer == o.offer && back == o.back && says == o.says && last == o.last && notes == o.notes; }
};
// Its Wi-Fi (box/update/minij-net does it). A password goes one way only: it is never said back.
enum NetDo : uint8_t { nTell = 0, nLook, nJoin, nOwn, nForget, nCountry, nDone };
struct NetOne { bool locked = false, can = true, known = false, on = false; int signal = 0; juce::String ssid; bool operator== (const NetOne& o) const { return locked == o.locked && can == o.can && known == o.known && on == o.on && signal == o.signal && ssid == o.ssid; } };
struct Net      // (own: it is its own network that is up; wire: the cable has one; setup: it has not been set up yet; only: its own is what was chosen)
{
    enum { idle = 0, looking, joining };
    bool there = false, own = false, wire = false, setup = false, only = false; int state = 0; juce::String ssid, says, country, name, word; std::vector<NetOne> list;      // (name, word: its own network's, for its label and for letting a friend in)
    bool operator== (const Net& o) const { return there == o.there && own == o.own && wire == o.wire && setup == o.setup && only == o.only && state == o.state && ssid == o.ssid && says == o.says && country == o.country && name == o.name && word == o.word && list == o.list; }
};
struct Out { bool blue = false, chosen = false, paired = false, connected = false; juce::String id, name; bool operator== (const Out& o) const { return blue == o.blue && chosen == o.chosen && paired == o.paired && connected == o.connected && id == o.id && name == o.name; } };
struct Sound        // (how: SoundWish::How)
{
    int how = 0, pair = 0, pairs = 0, level = 0; bool bluetooth = false, looking = false, heard = false; juce::String says; std::vector<Out> outs;
    bool operator== (const Sound& o) const { return how == o.how && pair == o.pair && pairs == o.pairs && level == o.level && bluetooth == o.bluetooth && looking == o.looking && heard == o.heard && says == o.says && outs == o.outs; }
};
struct Face
{
    bool run = false, board = false, sound = false; float tempo = 0.0f; int load = 0, module = -1, modules = 0, temp = 0, beat = -1, gaps = -1;        // (gaps: holes in the sound since its module came on; -1, one that does not say)
    juce::String name;
    bool operator== (const Face& o) const { return run == o.run && board == o.board && sound == o.sound && tempo == o.tempo && load == o.load && module == o.module && modules == o.modules && temp == o.temp && gaps == o.gaps && name == o.name; }
};
struct Col          // (takes: it has a journey it can be taken from; own: whose it is, TravelRun::Own)
{
    int mode = 0, param = 0; bool knobLive = false, faderLive = false, muted = false, travels = false, takes = false; int own = 0; float knob = 0.0f, fader = 0.0f;
    juce::String knobSays, faderSays;
    // (in PARAMETER, enough to draw its ring and its key here: shows, that they are the parameter's own and nothing else has them;
    // both, that it goes out from the middle; added, that a hand has added something; held, its key. mark: another number with every
    // tap of the key, and with every one called off; left: how long that tap's light has still to go, as this was said)
    bool shows = false, both = false, added = false, held = false; int mark = 0, left = 0;
    bool operator== (const Col& o) const { return mode == o.mode && param == o.param && knobLive == o.knobLive && faderLive == o.faderLive && muted == o.muted && travels == o.travels && takes == o.takes && own == o.own && knob == o.knob && fader == o.fader && shows == o.shows && both == o.both && added == o.added && held == o.held && mark == o.mark && knobSays == o.knobSays && faderSays == o.faderSays; }
};

// a line of words: how long, and as much of it as there is room for (never half a letter)
inline void putText (mjl::Put& w, const juce::String& s, int most)
{
    auto t = s; while ((int) t.getNumBytesAsUTF8() > most) t = t.dropLastCharacters (1);
    const auto n = (int) t.getNumBytesAsUTF8(); w.u8 ((uint8_t) n); memcpy (w.p + w.n, t.toRawUTF8(), (size_t) n); w.n += n;
}
inline juce::String getText (mjl::Get& r)
{
    const int n = r.u8(); if (! r.ok || n > r.left) { r.ok = false; return {}; }
    // (as it comes from a machine that may be anyone's: what is not good UTF-8 is not shown)
    const auto s = juce::CharPointer_UTF8::isValidString ((const char*) r.p, n) ? juce::String::fromUTF8 ((const char*) r.p, n) : juce::String();
    r.p += n; r.left -= n; return s;
}
inline int put (uint8_t* to, const Sound& s) { mjl::Put w { to }; w.u8 ((uint8_t) s.how); w.u8 ((uint8_t) s.pair); w.u8 ((uint8_t) s.pairs); w.u8 ((uint8_t) s.level); w.u8 ((uint8_t) (s.bluetooth | s.looking << 1 | s.heard << 2)); w.u8 ((uint8_t) s.outs.size()); putText (w, s.says, 200); return w.n; }
inline bool get (const uint8_t* p, int n, Sound& s) { mjl::Get r { p, n }; s.how = r.u8(); s.pair = r.u8(); s.pairs = r.u8(); s.level = r.u8(); const int b = r.u8(); s.bluetooth = b & 1; s.looking = b & 2; s.heard = b & 4; const int k = r.u8(); s.says = getText (r); if (r.ok) s.outs.resize ((size_t) k); return r.ok; }
inline int put (uint8_t* to, const Update& u) { mjl::Put w { to }; w.u8 ((uint8_t) (u.there | u.automatic << 1 | u.ready << 2 | u.bad << 3 | u.test << 4)); w.u8 ((uint8_t) u.state); w.u8 ((uint8_t) juce::jlimit (0, 100, u.part)); putText (w, u.version, 40); putText (w, u.offer, 40); putText (w, u.back, 40); return w.n; }
inline int put (uint8_t* to, const Net& n) { mjl::Put w { to }; w.u8 ((uint8_t) (n.there | n.own << 1 | n.wire << 2 | n.setup << 3 | n.only << 4)); w.u8 ((uint8_t) n.state); w.u8 ((uint8_t) n.list.size()); putText (w, n.ssid, 34); putText (w, n.says, 110); putText (w, n.country, 2); putText (w, n.name, 32); putText (w, n.word, 63); return w.n; }
inline int put (uint8_t* to, int i, const NetOne& n) { mjl::Put w { to }; w.u8 ((uint8_t) i); w.u8 ((uint8_t) (n.locked | n.can << 1 | n.known << 2 | n.on << 3)); w.u8 ((uint8_t) juce::jlimit (0, 100, n.signal)); putText (w, n.ssid, 128); return w.n; }
inline int put (uint8_t* to, int i, const Out& o) { mjl::Put w { to }; w.u8 ((uint8_t) i); w.u8 ((uint8_t) (o.blue | o.chosen << 1 | o.paired << 2 | o.connected << 3)); putText (w, o.id, 120); putText (w, o.name, 100); return w.n; }
inline bool get (const uint8_t* p, int n, int& i, Out& o) { mjl::Get r { p, n }; i = r.u8(); const int b = r.u8(); o.blue = b & 1; o.chosen = b & 2; o.paired = b & 4; o.connected = b & 8; o.id = getText (r); o.name = getText (r); return r.ok; }
inline int put (uint8_t* to, const Face& f)
{
    mjl::Put w { to }; w.u8 ((uint8_t) (f.run | f.board << 1 | f.sound << 2)); w.u16 ((uint16_t) juce::roundToInt (f.tempo * 10.0f)); w.u8 ((uint8_t) juce::jlimit (0, 255, f.load));
    w.u8 ((uint8_t) (f.module + 1)); w.u8 ((uint8_t) juce::jmin (255, f.modules)); w.u8 ((uint8_t) juce::jlimit (0, 255, f.temp)); putText (w, f.name, 100); w.u16 ((uint16_t) juce::jlimit (0, 65535, f.gaps)); return w.n;
}
inline bool get (const uint8_t* p, int n, Face& f)
{
    mjl::Get r { p, n }; const int b = r.u8(); f.run = b & 1; f.board = b & 2; f.sound = b & 4; f.tempo = r.u16() / 10.0f; f.load = r.u8(); f.module = r.u8() - 1; f.modules = r.u8(); f.temp = r.u8(); f.name = getText (r); f.gaps = r.ok && r.left >= 2 ? r.u16() : -1; return r.ok;
}
inline int put (uint8_t* to, int c, const Col& k)
{
    mjl::Put w { to }; w.u8 ((uint8_t) c); w.u8 ((uint8_t) k.mode); w.u8 ((uint8_t) k.param); w.u8 ((uint8_t) (k.knobLive | k.faderLive << 1 | k.muted << 2 | k.travels << 3 | (k.own & 3) << 4 | k.takes << 6));
    w.u16 ((uint16_t) juce::roundToInt (juce::jlimit (0.0f, 1.0f, k.knob) * 65535.0f)); w.u16 ((uint16_t) juce::roundToInt (juce::jlimit (0.0f, 1.0f, k.fader) * 65535.0f));
    putText (w, k.knobSays, 60); putText (w, k.faderSays, 60);
    w.u8 ((uint8_t) (k.shows | k.both << 1 | k.added << 2 | k.held << 3)); w.u8 ((uint8_t) k.mark); w.u16 ((uint16_t) juce::jlimit (0, (int) hand::kShownMs, k.left)); return w.n;
}
inline bool get (const uint8_t* p, int n, int& c, Col& k)
{
    mjl::Get r { p, n }; c = r.u8(); k.mode = r.u8(); k.param = r.u8(); const int b = r.u8(); k.knobLive = b & 1; k.faderLive = b & 2; k.muted = b & 4; k.travels = b & 8; k.own = b >> 4 & 3; k.takes = b & 64;
    k.knob = r.u16() / 65535.0f; k.fader = r.u16() / 65535.0f; k.knobSays = getText (r); k.faderSays = getText (r);
    if (! r.ok || c >= 4) return false;
    // (a box from before there were eleven says none of this: its lights are shown as they come)
    if (r.left > 0 && r.left < 4) return false;
    if (r.left >= 4) { const int f = r.u8(); k.shows = f & 1; k.both = f & 2; k.added = f & 4; k.held = f & 8; k.mark = r.u8(); k.left = r.u16(); }
    return true;
}
// A tap's light, by the clock of whoever draws it. Begun once for each mark: the same said again does not begin it again, and once it
// is over, or called off here, only another tap brings one back.
struct Mark
{
    int seen = -1; bool on = false; juce::uint32 ends = 0;
    void hears (const Col& k, juce::uint32 now) { if (k.mark != seen) { seen = k.mark; on = k.left > 0; ends = now + (juce::uint32) k.left; } if (! k.shows) on = false; }
    juce::uint32 ago (juce::uint32 now) { if (on && (juce::int32) (ends - now) <= 0) on = false; return on ? hand::kShownMs - std::min (ends - now, hand::kShownMs) : hand::kShownMs; }
};
// That column's ring and key, put over what the box said its lights were: they fade and breathe as smoothly as the picture is drawn,
// and not as the network brings them.
inline void paint (uint8_t* rgb, int c, const Col& k, Mark& m, juce::uint32 now)
{
    if (! k.shows) return;
    const auto* ink = hand::colour (k.param); const auto ms = m.ago (now);
    auto put = [&] (int at, float v) { for (int i = 0; i < 3; ++i) rgb[at * 3 + i] = (uint8_t) ((float) ink[i] * hand::limit (v) + 0.5f); };
    for (int i = 0; i < hand::kArc; ++i) put (mjl::ringLight (c, i), hand::light (k.knob, k.both, k.param, ms, i) * 0.7f * (k.muted ? 0.22f : 1.0f));
    put (mjl::keyLight (c), k.held ? 1.0f : 0.7f * (k.added ? hand::breath (now) : 1.0f));
}
}
