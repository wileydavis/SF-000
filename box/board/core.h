// What Mini-J's board does, with no chip in it: switches, encoders, faders, the lights' current, the link and a new
// firmware coming in. main.cpp gives it the RP2350B's pins; box/sim gives it pretend ones. Both run these same lines.
#pragma once
#include "../link/minij_link.h"

namespace mjb
{
using namespace mjl;
constexpr uint16_t kVersion = 1;                // goes up with every firmware: the Pi writes its own over a different one
// In every firmware, so that a file that is not one is never written. (used: the Pi reads the version here too)
struct Tag { char magic[14]; uint16_t version; };
inline const Tag kTag = { "MINIJ-BOARD-A", kVersion };
// the version in a firmware file, or -1: it is not one
inline int versionIn (const uint8_t* f, uint32_t size)
{
    for (uint32_t i = 0; i + sizeof (Tag) <= size; i += 2)
        if (memcmp (f + i, kTag.magic, sizeof (kTag.magic)) == 0) return f[i + 14] | f[i + 15] << 8;
    return -1;
}

// ---- the two that a first look at a real board may turn round
constexpr int  kTurnSign   = 1;                 // clockwise counts up (PEC11R: A leads B)
constexpr bool kFaderFlips = false;             // up is more (PTA3043's 3 to 3.3 V, 1 to ground)

// ---- the hands
class Hands
{
public:
    State st;
    bool changed = false;

    // the eight encoder lines, E1_A lowest, E4_B highest; 4000 times a second. Counts quarters of a click.
    void encoders (uint8_t ab)
    {
        static const int8_t step[16] = { 0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0 };     // [was AB << 2 | is AB]
        for (int c = 0; c < kCols; ++c)
        {
            const uint8_t a = (ab >> (2 * c)) & 1, b = (ab >> (2 * c + 1)) & 1, now = (uint8_t) (a << 1 | b);
            const int d = started ? step[was[c] << 2 | now] * kTurnSign : 0;
            was[c] = now;
            if (d != 0) { st.turn[c] = (int16_t) (st.turn[c] + d); changed = true; }
        }
        started = true;
    }
    // the switches that are down (0 to 3 encoders, 4 to 7 keys), a thousand times a second. A change is taken at once, and
    // then that switch is not looked at for a few milliseconds: no wait on a press, and no bounce let through.
    void switches (uint8_t down, uint32_t ms)
    {
        for (int k = 0; k < kButtons; ++k)
        {
            if ((uint32_t) (ms - at[k]) < kRest && at[k] != 0) continue;
            const uint8_t bit = (uint8_t) (1u << k);
            if ((down & bit) != (st.buttons & bit)) { st.buttons ^= bit; ++st.edges[k]; at[k] = ms ? ms : 1; changed = true; }
        }
    }
    // each fader's reading, 0 to 4095 (sixteen of them averaged). It moves when the hand does and is still when it is.
    void faders (const uint16_t* raw)
    {
        for (int c = 0; c < kCols; ++c)
        {
            int v = kFaderFlips ? kFaderMax - raw[c] : raw[c];
            v = (v - kEnd) * kFaderMax / (kFaderMax - 2 * kEnd);                // (both ends are reached, whatever the part's own few ohms)
            v = v < 0 ? 0 : v > kFaderMax ? kFaderMax : v;
            const int was = st.fader[c], by = v > was ? v - was : was - v;
            if (by >= kStill || (by > 0 && (v == 0 || v == kFaderMax))) { st.fader[c] = (uint16_t) v; changed = true; }
        }
    }
private:
    static constexpr uint32_t kRest = 6;
    static constexpr int kEnd = 24, kStill = 7;
    uint8_t was[kCols] {}; bool started = false; uint32_t at[kButtons] {};
};

// ---- the lights: from what the eye is to see to what the chain is sent, inside the current there is
class Lights
{
public:
    uint8_t want[kLights * 3] {};               // red, green, blue
    uint8_t wire[kLights * 3] {};               // green, red, blue, as the chain takes them
    uint8_t dim = 255;                          // brought down when the supply says it is too much, and let up again slowly
    uint16_t ma = 0;

    void work (bool fault, uint32_t ms)
    {
        if (fault) { if (ms - lastFault > 100) { dim = (uint8_t) (dim > 40 ? dim - dim / 4 : 30); lastFault = ms; } }
        else if (dim < 255 && ms - lastFault > 5000 && ms - lastUp > 200) { ++dim; lastUp = ms; }
        uint32_t sum = 0;
        for (auto v : want) sum += curve (v);
        // (each colour of each light takes up to kPerColour at full; and every light a little for its own chip)
        const uint32_t most = (kBudgetMa - kLights * kIdleUa / 1000) * 65535u / kPerColourMa;       // in the curve's own measure
        const uint32_t scale = sum > most ? (uint32_t) ((uint64_t) most * 65536u / sum) : 65536u;
        uint32_t sent = 0;
        for (int i = 0; i < kLights; ++i)
            for (int k = 0; k < 3; ++k)
            {
                const uint32_t full = (uint32_t) ((uint64_t) curve (want[i * 3 + k]) * scale >> 16) * dim / 255;
                uint8_t v = (uint8_t) (full >> 8);
                if (v == 0 && full > 60) v = 1;                 // (what is lit at all stays lit)
                wire[i * 3 + (k == 0 ? 1 : k == 1 ? 0 : 2)] = v;
                sent += v;
            }
        ma = (uint16_t) (kLights * kIdleUa / 1000 + sent * kPerColourMa / 255);
    }
    // nobody on the other end: one dim light going round, amber as it waits, red if there was somebody
    void alone (uint32_t ms, bool had)
    {
        memset (want, 0, sizeof (want));
        const int at = (int) (ms / 140 % 12);
        for (int c = 0; c < kCols; ++c)
        {
            uint8_t* p = want + ringLight (c, (at + c * 3) % 12) * 3;
            p[0] = 90; p[1] = had ? 0 : 45; p[2] = 0;
        }
    }
    static constexpr uint32_t kBudgetMa = 140, kPerColourMa = 5, kIdleUa = 500;       // (the board's own limit is about 180 mA. 5 mA a colour: the maker's sheet)
private:
    static uint32_t curve (uint8_t v) { return (uint32_t) v * v * 65535u / (255u * 255u); }
    uint32_t lastFault = 0, lastUp = 0;
};

// ---- a new firmware, put by in the spare flash as it comes. Flash: bool erase (at), bool write (at, 256 bytes), const uint8_t* read()
// (at: from the start of the spare part; erase takes 4096)
template <class Flash> class Updater
{
public:
    explicit Updater (Flash& f) : flash (f) {}
    bool go = false;                            // checked whole, and told to: the caller writes it over the old one
    uint32_t size = 0;
    static constexpr uint32_t kMost = 1024 * 1024;

    // true: say so to the Pi (next, how)
    bool take (uint8_t type, const uint8_t* p, int n, uint32_t& next, uint8_t& how)
    {
        Get r { p, n };
        if (type == tUpdateBegin)
        {
            size = r.u32(); crc = r.u32(); at = 0; good = false;
            on = r.ok && size >= 1024 && size <= kMost;
            next = 0; how = on ? uReady : uBad;
            return true;
        }
        if (type == tUpdateData)
        {
            const uint32_t to = r.u32();
            if (! on || ! r.ok) { next = 0; how = uBad; return true; }
            if (good) { next = at; how = uGood; return true; }                 // (its last answer was lost)
            const uint32_t left = size - at, take = left < (uint32_t) kChunk ? left : (uint32_t) kChunk;
            if (to != at || (uint32_t) r.left < take) { next = at; how = uMore; return true; }       // (one said twice, or one missed)
            uint8_t page[kChunk];
            memset (page, 0xff, sizeof (page)); memcpy (page, r.p, take);
            if ((at % 4096 == 0 && ! flash.erase (at)) || ! flash.write (at, page)) { on = false; next = at; how = uBad; return true; }
            at += take;
            next = at; how = uMore;
            if (at == size) { good = crc32 (flash.read(), size) == crc && versionIn (flash.read(), size) >= 0; on = good; how = good ? uGood : uBad; }
            return true;
        }
        if (type == tUpdateGo) { go = good; next = at; how = good ? uWriting : uBad; return true; }
        return false;
    }
private:
    Flash& flash; uint32_t crc = 0, at = 0; bool on = false, good = false;
};

// ---- the board's half of the link, whatever carries it. send (bytes, n) is given each frame.
template <class Flash> class Board
{
public:
    Hands hands; Lights lights; Updater<Flash> update;
    uint8_t boot = 1, role = 0; uint16_t version = kTag.version; uint32_t id = 0;
    bool fault = false; int16_t tempC10 = 0; uint16_t slowestUs = 0;

    explicit Board (Flash& f) : update (f) {}
    bool linked (uint32_t ms) const     { return heard && ms - heardAt < 1500; }

    // a byte in from one of its carriers (0 the wire, 1 USB)
    template <class Send> void byte (int from, uint8_t b, uint32_t ms, Send&& send)
    {
        auto& rd = in[from];
        if (! rd.byte (b)) return;
        if (rd.type < 16) return;               // (its own words come back to it, a wire joined to itself: not the Pi)
        heard = true; heardAt = ms;
        if (rd.type == tLights && rd.size == kLights * 3) { memcpy (lights.want, rd.payload, sizeof (lights.want)); fresh = true; }
        else if (rd.type == tAsk) hello (from, send);
        else
        {
            uint32_t next = 0; uint8_t how = 0;
            if (update.take (rd.type, rd.payload, rd.size, next, how))
            {
                uint8_t p[8]; Put w { p }; w.u32 (next); w.u8 (how);
                say (send, tUpdateAck, p, w.n);
            }
        }
    }
    // as often as there is time for it
    template <class Send> void tick (uint32_t ms, Send&& send)
    {
        const bool up = linked (ms);
        if (! up && ms - helloAt >= 500) { helloAt = ms; hello (0, send); }
        if ((hands.changed && ms != stateAt) || ms - stateAt >= 50)
        {
            hands.changed = false; stateAt = ms; hands.st.boot = boot;
            uint8_t p[kStateSize]; say (send, tState, p, put (p, hands.st));
        }
        if (ms - healthAt >= 1000)
        {
            healthAt = ms;
            Health h; h.upMs = ms; h.badFrames = (uint16_t) (in[0].bad + in[1].bad); h.goodFrames = (uint16_t) (in[0].good + in[1].good);
            h.lightFault = fault; h.dim = lights.dim; h.lightMa = lights.ma; h.tempC10 = tempC10; h.slowestUs = slowestUs; slowestUs = 0;
            uint8_t p[kHealthSize]; say (send, tHealth, p, put (p, h));
        }
        if (! up && ms - aloneAt >= 30) { aloneAt = ms; lights.alone (ms, heard); fresh = true; }
    }
    bool lightsDue (uint32_t ms) { if (! fresh && ms - litAt < 100) return false; if (ms - litAt < 8) return false; fresh = false; litAt = ms; return true; }
private:
    template <class Send> void hello (int from, Send&& send)
    {
        Hello h; h.boot = boot; h.role = role; h.viaUsb = (uint8_t) from; h.version = version; h.id = id;
        uint8_t p[kHelloSize]; say (send, tHello, p, put (p, h));
    }
    template <class Send> void say (Send&& send, uint8_t type, const uint8_t* p, int n)
    {
        uint8_t out[kMaxWire];
        const int k = encode (out, type, seq++, p, n);
        send (out, k);
    }
    Reader in[2]; uint8_t seq = 0; bool heard = false, fresh = true;
    uint32_t heardAt = 0, helloAt = 0, stateAt = 0, healthAt = 0, aloneAt = 0, litAt = 0;
};
}
