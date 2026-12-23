// The wire between Mini-J's control board (RP2350B) and its Raspberry Pi 5: one file, compiled into both, so the two cannot
// come to differ. Four wires: 5 V, ground, and a serial pair at 1,000,000 baud, 8N1, 3.3 V. The same frames go over the
// board's own USB (a serial port) on the bench.
//
// A frame: type, sequence, payload, CRC-16 (little-endian); COBS-coded; ended by a zero. A frame that is damaged is dropped,
// and nothing depends on one arriving: the board says its whole STATE every time (knobs as running counts, every switch with
// a count of its changes), and the Pi says all 52 lights every time. What was lost is in the next one, taps included.
//
// All numbers little-endian. No memory is taken here and nothing is called.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace mjl
{
constexpr uint8_t  kProtocol   = 1;
constexpr uint32_t kBaud       = 1000000;
constexpr int      kCols       = 4;
constexpr int      kLights     = 52;                    // 48 round the knobs, then the four between the faders and the keys
constexpr int      kButtons    = 8;                     // 0 to 3 the encoders' presses, 4 to 7 the keys
constexpr int      kChunk      = 256;                   // of a new firmware, at a time
constexpr int      kMaxPayload = 4 + kChunk;            // (the longest: a chunk and where it goes)
constexpr int      kMaxFrame   = 2 + kMaxPayload + 2;
constexpr int      kMaxWire    = kMaxFrame + kMaxFrame / 254 + 2;
constexpr int      kFaderMax   = 4095;

enum Type : uint8_t
{
    // from the board
    tHello = 1,         // Hello: when it starts, when asked, and every half second until the Pi is heard
    tState = 2,         // State: at any change, and twenty times a second
    tHealth = 3,        // Health: once a second
    tUpdateAck = 4,     // UpdateAck
    // from the Pi
    tLights = 16,       // 52 x red, green, blue, as the eye has them (the board puts in the gamma and keeps to its current)
    tAsk = 17,          // say Hello
    tUpdateBegin = 18,  // size u32, crc32 u32
    tUpdateData = 19,   // offset u32, up to 256 bytes
    tUpdateGo = 20      // write it over the one that runs, and start again
};
enum Update : uint8_t { uReady = 0, uMore = 1, uGood = 2, uBad = 3, uWriting = 4 };

struct Hello  { uint8_t protocol = kProtocol, boot = 0, role = 0, viaUsb = 0; uint16_t version = 0; uint32_t id = 0; };
struct State  { uint8_t boot = 0, buttons = 0; int16_t turn[kCols] {}; uint8_t edges[kButtons] {}; uint16_t fader[kCols] {}; };
struct Health { uint32_t upMs = 0; uint16_t badFrames = 0, goodFrames = 0; uint8_t lightFault = 0, dim = 255; uint16_t lightMa = 0; int16_t tempC10 = 0; uint16_t slowestUs = 0; };

inline uint16_t crc16 (const uint8_t* p, size_t n, uint16_t c = 0xffff)
{
    while (n--) { c ^= (uint16_t) ((uint16_t) *p++ << 8); for (int k = 0; k < 8; ++k) c = (uint16_t) ((c & 0x8000) ? (c << 1) ^ 0x1021 : c << 1); }
    return c;
}
inline uint32_t crc32 (const uint8_t* p, size_t n, uint32_t c = 0)
{
    c = ~c;
    while (n--) { c ^= *p++; for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u))); }
    return ~c;
}

// ---- numbers in and out of a payload
struct Put { uint8_t* p; int n = 0; void u8 (uint8_t v) { p[n++] = v; } void u16 (uint16_t v) { u8 ((uint8_t) v); u8 ((uint8_t) (v >> 8)); } void u32 (uint32_t v) { u16 ((uint16_t) v); u16 ((uint16_t) (v >> 16)); } };
struct Get { const uint8_t* p; int left; bool ok = true;
             uint8_t u8() { if (left < 1) { ok = false; return 0; } --left; return *p++; }
             uint16_t u16() { const uint16_t a = u8(); return (uint16_t) (a | (uint16_t) (u8() << 8)); }
             uint32_t u32() { const uint32_t a = u16(); return a | ((uint32_t) u16() << 16); } };

constexpr int kHelloSize = 10, kStateSize = 26, kHealthSize = 16;
inline int put (uint8_t* to, const Hello& h)  { Put w { to }; w.u8 (h.protocol); w.u8 (h.boot); w.u8 (h.role); w.u8 (h.viaUsb); w.u16 (h.version); w.u32 (h.id); return w.n; }
inline int put (uint8_t* to, const State& s)
{
    Put w { to }; w.u8 (s.boot); w.u8 (s.buttons);
    for (auto v : s.turn) w.u16 ((uint16_t) v);
    for (auto v : s.edges) w.u8 (v);
    for (auto v : s.fader) w.u16 (v);
    return w.n;
}
inline int put (uint8_t* to, const Health& h) { Put w { to }; w.u32 (h.upMs); w.u16 (h.badFrames); w.u16 (h.goodFrames); w.u8 (h.lightFault); w.u8 (h.dim); w.u16 (h.lightMa); w.u16 ((uint16_t) h.tempC10); w.u16 (h.slowestUs); return w.n; }
inline bool get (const uint8_t* p, int n, Hello& h)  { Get r { p, n }; h.protocol = r.u8(); h.boot = r.u8(); h.role = r.u8(); h.viaUsb = r.u8(); h.version = r.u16(); h.id = r.u32(); return r.ok; }
inline bool get (const uint8_t* p, int n, State& s)
{
    Get r { p, n }; s.boot = r.u8(); s.buttons = r.u8();
    for (auto& v : s.turn) v = (int16_t) r.u16();
    for (auto& v : s.edges) v = r.u8();
    for (auto& v : s.fader) v = r.u16();
    return r.ok;
}
inline bool get (const uint8_t* p, int n, Health& h) { Get r { p, n }; h.upMs = r.u32(); h.badFrames = r.u16(); h.goodFrames = r.u16(); h.lightFault = r.u8(); h.dim = r.u8(); h.lightMa = r.u16(); h.tempC10 = (int16_t) r.u16(); h.slowestUs = r.u16(); return r.ok; }

// ---- a frame onto the wire. to: kMaxWire bytes. Returns how many.
inline int encode (uint8_t* to, uint8_t type, uint8_t seq, const uint8_t* payload, int n)
{
    if (n < 0 || n > kMaxPayload) return 0;
    const uint8_t head[2] = { type, seq };
    const uint16_t c = crc16 (payload, (size_t) n, crc16 (head, 2));
    const uint8_t tail[2] = { (uint8_t) c, (uint8_t) (c >> 8) };
    int at = 1, code = 0; uint8_t run = 1;
    auto one = [&] (uint8_t b)
    {
        if (b != 0) { to[at++] = b; ++run; }
        if (b == 0 || run == 0xff) { to[code] = run; code = at++; run = 1; }
    };
    one (head[0]); one (head[1]);
    for (int i = 0; i < n; ++i) one (payload[i]);
    one (tail[0]); one (tail[1]);
    to[code] = run;
    to[at++] = 0;
    return at;
}

// ---- and off it, a byte at a time. True: a whole good frame is in type, seq, payload, size, until the next byte.
struct Reader
{
    uint8_t type = 0, seq = 0; const uint8_t* payload = nullptr; int size = 0;
    uint32_t good = 0, bad = 0;

    bool byte (uint8_t b)
    {
        if (b != 0) { if (n < (int) sizeof (buf)) buf[n++] = b; else over = true; return false; }
        const int got = n; const bool was = over;
        n = 0; over = false;
        if (got == 0) return false;                         // (two zeros: nothing between them)
        if (was) { ++bad; return false; }
        int in = 0, out = 0;                                // (decoded where it lies: it only ever gets shorter)
        while (in < got)
        {
            const int code = buf[in++];
            if (in + code - 1 > got) { ++bad; return false; }
            for (int i = 1; i < code; ++i) buf[out++] = buf[in++];
            if (code != 0xff && in < got) buf[out++] = 0;
        }
        if (out < 4 || crc16 (buf, (size_t) out - 2) != (uint16_t) (buf[out - 2] | (buf[out - 1] << 8))) { ++bad; return false; }
        type = buf[0]; seq = buf[1]; payload = buf + 2; size = out - 4;
        ++good;
        return true;
    }
private:
    uint8_t buf[kMaxWire]; int n = 0; bool over = false;
};

// ---- the lights, by where they are. The board's chain runs round each knob against the clock from the lower left; here
// place 0 is the lower left and 1 to 10 go with the clock to the lower right; 11 is the one at the foot, between the two.
constexpr int kArc = 11;
inline int ringLight (int col, int place)   { return col * 12 + (12 - place) % 12; }
inline int keyLight (int col)               { return 48 + (kCols - 1 - col); }      // (D49 is under the fourth fader)
}
