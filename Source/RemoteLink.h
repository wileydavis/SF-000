#pragma once
// A Mini-J played from another machine on the same network: what goes between the box (RemoteHost.h) and Mini-J Remote
// (remote/). The same frames as on the board's wire (box/link/minij_link.h), over TCP, with words of their own, 64 and up; the
// lights go as the board's own do, all 52. The box is found by asking the network out loud (UDP) and it says its name.
//
// A phone or anything with a browser plays it too: the box serves the page itself (remote/web/index.html), and the page says
// the same words in the same frames, over a WebSocket at /ws.
//
// What can come this way: a hand (a knob, a key, a fader, RUN, a module chosen), and a module's file, which is taken in as one
// from a USB stick is, by the same code, when the music is stopped. Nothing that comes this way can read a file, change the
// firmware or take a module away.
#include "../box/link/minij_link.h"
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
    // from the box
    rWelcome = 80,      // speaks u8, its name
    rFace = 81,         // Face
    rCol = 82,          // Col
    rModule = 83,       // one of its modules: how many u8, which u8, its name
    rFileIs = 84        // the file: FileIs, and words to go with it
};

enum FileIs : uint8_t { fSend = 0, fWaits = 1, fTaken = 2, fRefused = 3 };      // (send it; here, and waiting for the music to stop; taken in; no)

struct Face
{
    bool run = false, board = false, sound = false; float tempo = 0.0f; int load = 0, module = -1, modules = 0, temp = 0, beat = -1;
    juce::String name;
    bool operator== (const Face& o) const { return run == o.run && board == o.board && sound == o.sound && tempo == o.tempo && load == o.load && module == o.module && modules == o.modules && temp == o.temp && name == o.name; }
};
struct Col          // (takes: it has a journey it can be taken from; own: whose it is, TravelRun::Own)
{
    int mode = 0, param = 0; bool knobLive = false, faderLive = false, muted = false, travels = false, takes = false; int own = 0; float knob = 0.0f, fader = 0.0f;
    juce::String knobSays, faderSays;
    bool operator== (const Col& o) const { return mode == o.mode && param == o.param && knobLive == o.knobLive && faderLive == o.faderLive && muted == o.muted && travels == o.travels && takes == o.takes && own == o.own && knob == o.knob && fader == o.fader && knobSays == o.knobSays && faderSays == o.faderSays; }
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
inline int put (uint8_t* to, const Face& f)
{
    mjl::Put w { to }; w.u8 ((uint8_t) (f.run | f.board << 1 | f.sound << 2)); w.u16 ((uint16_t) juce::roundToInt (f.tempo * 10.0f)); w.u8 ((uint8_t) juce::jlimit (0, 255, f.load));
    w.u8 ((uint8_t) (f.module + 1)); w.u8 ((uint8_t) juce::jmin (255, f.modules)); w.u8 ((uint8_t) juce::jlimit (0, 255, f.temp)); putText (w, f.name, 100); return w.n;
}
inline bool get (const uint8_t* p, int n, Face& f)
{
    mjl::Get r { p, n }; const int b = r.u8(); f.run = b & 1; f.board = b & 2; f.sound = b & 4; f.tempo = r.u16() / 10.0f; f.load = r.u8(); f.module = r.u8() - 1; f.modules = r.u8(); f.temp = r.u8(); f.name = getText (r); return r.ok;
}
inline int put (uint8_t* to, int c, const Col& k)
{
    mjl::Put w { to }; w.u8 ((uint8_t) c); w.u8 ((uint8_t) k.mode); w.u8 ((uint8_t) k.param); w.u8 ((uint8_t) (k.knobLive | k.faderLive << 1 | k.muted << 2 | k.travels << 3 | (k.own & 3) << 4 | k.takes << 6));
    w.u16 ((uint16_t) juce::roundToInt (juce::jlimit (0.0f, 1.0f, k.knob) * 65535.0f)); w.u16 ((uint16_t) juce::roundToInt (juce::jlimit (0.0f, 1.0f, k.fader) * 65535.0f));
    putText (w, k.knobSays, 60); putText (w, k.faderSays, 60); return w.n;
}
inline bool get (const uint8_t* p, int n, int& c, Col& k)
{
    mjl::Get r { p, n }; c = r.u8(); k.mode = r.u8(); k.param = r.u8(); const int b = r.u8(); k.knobLive = b & 1; k.faderLive = b & 2; k.muted = b & 4; k.travels = b & 8; k.own = b >> 4 & 3; k.takes = b & 64;
    k.knob = r.u16() / 65535.0f; k.fader = r.u16() / 65535.0f; k.knobSays = getText (r); k.faderSays = getText (r); return r.ok && c < 4;
}
}
