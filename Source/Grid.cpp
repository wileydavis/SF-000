#include "Grid.h"
#include "Recorder.h"
#include <cstring>

namespace sf0
{
using namespace gridwire;

// ============================================================================================ codec
namespace gridcodec
{
bool isOurs (const juce::uint8* d, int size)
{
    return d != nullptr && size >= 4 && d[0] == 0xF0 && d[1] == kId[0] && d[2] == kId[1] && d[3] == kId[2];
}

bool decode (const juce::uint8* d, int size, Frame& f, int* version)
{
    if (! isOurs (d, size) || size < 15 || size > kMaxFrame || d[size - 1] != 0xF7) return false;
    for (int i = 1; i < size - 1; ++i) if (d[i] > 127) return false;
    const int len = d[12];
    if (len > kMaxPayload || size != 15 + len) return false;
    int c = 0;
    for (int i = 4; i <= 12 + len; ++i) c += d[i];
    if ((c & 127) != d[13 + len]) return false;
    if (version != nullptr) *version = d[4];
    else if (d[4] != kVersion) return false;
    f.op = d[5]; f.role = d[6];
    f.session = d[7] | (d[8] << 7) | (d[9] << 14);
    f.seq = d[10] | (d[11] << 7);
    f.length = len;
    for (int i = 0; i < len; ++i) f.payload[(size_t) i] = d[13 + i];
    return true;
}

int encode (const Frame& f, juce::uint8* o)
{
    const int len = juce::jlimit (0, kMaxPayload, f.length);
    int n = 0;
    o[n++] = 0xF0; o[n++] = kId[0]; o[n++] = kId[1]; o[n++] = kId[2];
    o[n++] = (juce::uint8) kVersion;
    o[n++] = (juce::uint8) (f.op & 127);
    o[n++] = (juce::uint8) (f.role & 127);
    o[n++] = (juce::uint8) (f.session & 127); o[n++] = (juce::uint8) ((f.session >> 7) & 127); o[n++] = (juce::uint8) ((f.session >> 14) & 127);
    o[n++] = (juce::uint8) (f.seq & 127); o[n++] = (juce::uint8) ((f.seq >> 7) & 127);
    o[n++] = (juce::uint8) len;
    for (int i = 0; i < len; ++i) o[n++] = (juce::uint8) (f.payload[(size_t) i] & 127);
    int c = 0;
    for (int i = 4; i < n; ++i) c += o[i];
    o[n++] = (juce::uint8) (c & 127);
    o[n++] = 0xF7;
    return n;
}
} // namespace gridcodec

// ============================================================================================ Grid
namespace
{
    char kindOf (int role, int e)
    {
        const char* k = kKinds[(int) kRoleTable[role].module];
        return e >= 0 && e < (int) std::strlen (k) ? k[e] : 0;
    }
    int elements (int role) { return (int) std::strlen (kKinds[(int) kRoleTable[role].module]); }
    constexpr float kStep = 1.0f / 80.0f;               // one detent, unaccelerated: four turns of a 20-detent EN16 end to end
    constexpr juce::uint32 kQuietMs = 200, kFlashMs = 600;
    const char* const kModName[3] = { "EF44", "EN16", "PBF4" };
    const char* const kEvName[8] = { "SETUP", "MOVE", "TURN", "PRESS", "UTILITY", "?", "TIMER", "ENDLESS" };
}

Grid::Grid (Engine& e, Session& s) : engine (e), ses (s)
{
    for (auto& g : gridEp) g = false;
    // the manifest's faders and the session's surface are one order
    for (int k = 0; k < kLanes; ++k) jassert (juce::String (lanes()[(size_t) Session::surfaceOrder()[(size_t) k]].slug) == kFaderSlug[k]);
}

int Grid::ownerOf (int r, int e)
{
    if (r == rPerformance && e >= 8 && e <= 11) return kOwnerBase + (e - 8);     // (FILL LEFT, the two throws, FILL RIGHT)
    if (r == rBankLeft && e == 9) return kOwnerBase + 4;
    if (r == rBankRight && e == 9) return kOwnerBase + 5;
    return -1;
}

int Grid::faderTarget (int slot)
{
    if (slot < 0 || slot >= kFaders) return -1;
    return slot < kLanes ? Session::surfaceOrder()[(size_t) slot] : Session::kMasterTarget;
}

bool Grid::fromWire (int endpoint, const juce::uint8* data, int size, juce::uint32 nowMs)
{
    if (! gridcodec::isOurs (data, size)) return false;
    Event ev;
    ev.endpoint = endpoint; ev.at = nowMs == 0 ? 1u : nowMs;
    if (! gridcodec::decode (data, size, ev.f, &ev.version)) { dropped.fetch_add (1); return true; }
    // (only a whole frame makes an input a Grid's: a stray message that merely starts like one does not shut out its CCs)
    if (endpoint >= 0 && endpoint < (int) gridEp.size()) gridEp[(size_t) endpoint] = true;
    const juce::SpinLock::ScopedLockType g (qLock);
    if (qN < kQueue) q[(size_t) qN++] = ev;
    else { dropped.fetch_add (1); overflow = true; }
    return true;
}

bool Grid::isGridEndpoint (int endpoint) const
{
    return endpoint >= 0 && endpoint < (int) gridEp.size() && gridEp[(size_t) endpoint].load();
}

void Grid::endpointGone (int endpoint)
{
    // (message thread: Midi's scan)
    for (int r = 0; r < kRoles; ++r)
        if (leases[(size_t) r].held && leases[(size_t) r].endpoint == endpoint) lose (r, "GONE");
    if (endpoint >= 0 && endpoint < (int) gridEp.size()) gridEp[(size_t) endpoint] = false;
}

Grid::RoleView Grid::role (int r) const
{
    RoleView v;
    if (r < 0 || r >= kRoles) return v;
    const auto& L = leases[(size_t) r];
    v.held = L.held; v.ready = L.ready; v.endpoint = L.endpoint; v.page = L.page; v.x = L.x; v.y = L.y;
    v.session = L.session; v.instance = L.instance; v.said = L.said;
    return v;
}

juce::String Grid::says() const
{
    int held = 0;
    juce::StringArray why;
    bool any = false;
    for (int r = 0; r < kRoles; ++r)
    {
        const auto& L = leases[(size_t) r];
        if (L.held) ++held;
        else if (L.said.isNotEmpty()) why.add (juce::String (kRoleTable[r].name) + " " + L.said);
        any = any || L.held || L.said.isNotEmpty();
    }
    if (! any && identSaid.isEmpty()) return {};
    juce::String s = "GRID: " + juce::String (held) + " OF " + juce::String (kRoles) + " MODULES";
    if (! why.isEmpty()) s << " (" << why.joinIntoString (", ") << ")";
    if (identSaid.isNotEmpty()) s << "   IDENTIFY: " << identSaid;
    return s;
}

int Grid::pickupOf (int r, int e) const
{
    if (r < 0 || r >= kRoles || e < 0 || e >= 16) return -1;
    const auto& c = leases[(size_t) r].ctl[(size_t) e];
    if (c.caught) return 0;
    if (c.phys < 0) return -1;
    const int t = (int) std::lround (absValue (r, e) * 127.0f);
    return c.phys < t ? 1 : 2;
}

std::pair<int, int> Grid::fedOf (int r, int e) const
{
    if (r < 0 || r >= kRoles || e < 0 || e >= 16) return { -1, -1 };
    const auto& c = leases[(size_t) r].ctl[(size_t) e];
    return { c.fedState, c.fedLevel };
}

// -------------------------------------------------------------------------------------- service
void Grid::service (juce::uint32 nowMs)
{
    now = nowMs == 0 ? 1u : nowMs;
    std::vector<Event> got;
    {
        const juce::SpinLock::ScopedLockType g (qLock);
        got.assign (q.begin(), q.begin() + qN);
        qN = 0;
    }
    // (the queue overflowed: what was lost may have been a let-go. Every hold of the surface is let go, as if unplugged.)
    if (overflow.exchange (false))
        for (int r = 0; r < kRoles; ++r) letGoHolds (r);
    for (auto& ev : got) take (ev);
    // (profile revision 3) a fader's or pot's moves, coalesced: its newest value only, once a service
    for (int r = 0; r < kRoles; ++r)
        for (int e = 0; e < 16; ++e)
            if (auto& c = leases[(size_t) r].ctl[(size_t) e]; c.pendAbs >= 0)
            {
                const int v = c.pendAbs;
                c.pendAbs = -1;
                if (leases[(size_t) r].held && leases[(size_t) r].ready) absMove (r, e, v);
            }
    // (profile revision 3) the PBF4's pots are where the hand left them: another module in the chassis is laid under them
    if (ses.moduleAt != moduleSeen)
    {
        moduleSeen = ses.moduleAt;
        layPots();
    }

    for (int r = 0; r < kRoles; ++r)
    {
        auto& L = leases[(size_t) r];
        if (! L.held) continue;
        if ((juce::int32) (now - L.heard) > kHostExpiryMs) { lose (r, "SILENT"); continue; }
        if (! L.ready) continue;
        // presses held to their threshold
        if (bankOfRole (r) >= 0)
            for (int e : { kRunPress, 10, 15 })
            {
                auto& c = L.ctl[(size_t) e];
                if (c.down && ! c.fired && ! c.turned) bankHeld (r, e);
            }
        if (r == rPerformance)
            for (int e = 8; e < 12; ++e)
            {
                auto& c = L.ctl[(size_t) e];
                if (c.down && ! c.fired) perfHeld (r, e);
            }
        // a fader or pot that was caught, its value since changed by another hand (the screen, a recall): picked up again
        for (int e = 0; e < elements (r); ++e)
        {
            const char k = kindOf (r, e);
            auto& c = L.ctl[(size_t) e];
            if (absolute (r, e)) continue;                      // (the pots and the mixers' faders are never let go: where they stand is the value)
            if ((k == 'f' || k == 'p') && c.caught && c.wrote >= 0.0f && std::abs (absValue (r, e) - c.wrote) > 1.5f / 127.0f) c.caught = false;
        }
    }
    // a selection that waited for its bank's encoders to be still
    for (int b = 0; b < Session::kBanks; ++b)
    {
        auto& h = hands[(size_t) b];
        if (h.pending >= 0 && now - h.lastTurn >= kQuietMs) { ses.selectTarget (b, h.pending); h.pending = -1; }
    }
    for (int b = 0; b < Session::kBanks; ++b)
    {
        const int r = b == 0 ? rBankLeft : rBankRight;
        if (ses.banks[(size_t) b].config && leases[(size_t) r].held && leases[(size_t) r].ready) pageNow[(size_t) b] = engine.setupParams (ses.banks[(size_t) b].inspect);
        else pageNow[(size_t) b].clear();
    }
    // feedback, paced (kFeedMs, kFeedsPerService), the modules in turn
    for (int q = 0, sent = 0; q < kRoles && (sent < kFeedsPerService || ! paced); ++q)
    {
        const int r = (feedTurn + q) % kRoles;
        auto& L = leases[(size_t) r];
        if (! L.held || ! L.ready || (paced && (juce::int32) (now - L.fedAt) < (juce::int32) kFeedMs)) continue;
        if (feed (r, false)) { ++sent; feedTurn = (r + 1) % kRoles; }
    }
}

// (profile revision 3) Controls that are where the hand left them, and never picked up: the PBF4's four pots (its stack
// knobs) and, from the hundred and forty-eighth build, the mixers' faders. Wherever one stands is its value: laid on it when
// the module says where they are (OBSERVE, on connecting), and a move is written at once.
bool Grid::absolute (int r, int e)
{
    return (r == rPerformance && e >= 0 && e < 4) || (r >= rMixLeft && r <= rMixRight && e >= 4 && e < 8);
}

// The pots laid on the knobs again when another module goes in.
void Grid::layPots()
{
    const auto& L = leases[(size_t) rPerformance];
    if (! L.held) return;
    for (int e = 0; e < 4; ++e)
    {
        auto& c = leases[(size_t) rPerformance].ctl[(size_t) e];
        if (c.phys < 0) continue;
        c.caught = true;
        if (std::abs (c.phys - (int) std::lround (absValue (rPerformance, e) * 127.0f)) > 0) absWrite (rPerformance, e, (float) c.phys / 127.0f);
    }
}

void Grid::take (const Event& ev)
{
    const auto& f = ev.f;
    now = ev.at;
    if (ev.version != kVersion)
    {
        // another protocol's profile: told so, and nothing else
        if (f.op == opHello && f.length >= 5)
            reply (f.role, ev.endpoint, opReject, { f.payload[0], f.payload[1], f.payload[2], f.payload[3], f.payload[4], rjProtocolVersion }, 0, 0);
        return;
    }
    if (f.op == opHello) { hello (ev); return; }
    if (f.op == opIdent)
    {
        if (f.length >= 4)
            identSaid = juce::String (f.payload[0] < 3 ? kModName[f.payload[0]] : "?") + " ELEMENT " + juce::String (f.payload[1])
                      + " " + (f.payload[2] < 8 ? kEvName[f.payload[2]] : "?") + " " + juce::String (f.payload[3]);
        juce::Logger::writeToLog ("SF-000 GRID IDENTIFY: " + identSaid);
        return;
    }
    if (f.op >= 64 || f.role < 0 || f.role >= kRoles) return;          // (a host's frame, heard back; or no role)
    auto& L = leases[(size_t) f.role];
    // (a module still beating in a session SF-000 does not know, as after SF-000 restarts: asked to say HELLO now,
    // not two seconds from now)
    if (! L.held && f.op == opBeat && f.session != 0) { reply (f.role, ev.endpoint, opResync, {}, 0, 0); return; }
    if (! L.held || ev.endpoint != L.endpoint || f.session != L.session) return;      // stale: another session's
    if (L.pseq >= 0)
    {
        const int d = (f.seq - L.pseq) & 16383;
        if (d == 0 || d >= kSeqWindow) return;                          // old, or said twice
    }
    L.pseq = f.seq;
    L.heard = ev.at;
    const int r = f.role;
    switch (f.op)
    {
        case opObserve:
        {
            const int n = f.length > 0 ? f.payload[0] : 0;
            if (f.length != 1 + 2 * n) return;
            for (int i = 0; i < n; ++i)
            {
                const int e = f.payload[(size_t) (1 + 2 * i)], v = f.payload[(size_t) (2 + 2 * i)];
                if (e >= elements (r)) continue;
                auto& c = L.ctl[(size_t) e];
                const char k = kindOf (r, e);
                if (k == 'f' || k == 'p')
                {
                    c.phys = v;
                    c.caught = std::abs (v - (int) std::lround (absValue (r, e) * 127.0f)) <= 1;
                }
                if (r == rPerformance && e < 4) { moduleSeen = ses.moduleAt; layPots(); }
                else if (absolute (r, e))
                {
                    // (a mixer's fader: the level is where it stands, from the moment the module is heard)
                    c.caught = true;
                    if (std::abs (v - (int) std::lround (absValue (r, e) * 127.0f)) > 0) absWrite (r, e, (float) v / 127.0f);
                }
                else if (v >= 64) { c.mustRelease = true; c.down = false; }
            }
            return;
        }
        case opReady:   L.ready = true; L.said = {}; feed (r, true); return;
        case opInput:   if (L.ready && f.length == 3 && f.payload[0] == r) input (r, f.payload[1], f.payload[2]); return;
        case opBeat:    reply (r, L.endpoint, opAck, {}, L.session, L.hseq = (L.hseq + 1) & 16383); return;
        default:        return;
    }
}

void Grid::hello (const Event& ev)
{
    const auto& f = ev.f;
    const auto& p = f.payload;
    if (f.length != 15) return;
    const juce::int64 inst = (juce::int64) p[0] | ((juce::int64) p[1] << 7) | ((juce::int64) p[2] << 14) | ((juce::int64) p[3] << 21) | ((juce::int64) p[4] << 28);
    const auto i5 = { (int) p[0], (int) p[1], (int) p[2], (int) p[3], (int) p[4] };
    auto refuse = [&] (int why)
    {
        reply (f.role, ev.endpoint, opReject, { p[0], p[1], p[2], p[3], p[4], why }, 0, 0);
    };
    const int r = f.role;
    if (r < 0 || r >= kRoles) { refuse (rjUnknownRole); return; }
    auto& L = leases[(size_t) r];
    const std::uint32_t hash = (std::uint32_t) (p[6] | (p[7] << 7) | (p[8] << 14) | (p[9] << 21));
    if (p[5] != kProfileRevision || hash != kRoleTable[r].hash || p[10] != (int) kRoleTable[r].module)
    {
        refuse (rjProfileMismatch);
        if (! L.held) L.said = "PROFILE MISMATCH: INSTALL REVISION " + juce::String (kProfileRevision);
        return;
    }
    const int x = p[13] - 64, y = p[14] - 64;
    const bool alive = L.held && (juce::int32) (ev.at - L.heard) <= kHostExpiryMs;
    if (alive && (L.endpoint != ev.endpoint || L.instance != inst || L.x != x || L.y != y))
    {
        refuse (rjRoleTaken);            // another module has it (or a copy of this one, somewhere else)
        return;
    }
    if (L.held) letGoHolds (r);         // the same module again (a new page, a restart): what it held is let go
    const auto said = L.said;
    L = Lease();
    L.held = true; L.endpoint = ev.endpoint; L.instance = inst; L.page = p[11]; L.x = x; L.y = y;
    L.pseq = f.seq; L.heard = ev.at;
    L.session = 1 + rnd.nextInt ((1 << 21) - 1);
    L.said = said;
    gridcodec::Frame w;
    w.op = opWelcome; w.role = r; w.session = L.session; w.seq = L.hseq = 1; w.length = 0;
    for (int v : i5) w.payload[(size_t) w.length++] = (juce::uint8) v;
    sendFrame (L.endpoint, w);
}

void Grid::reply (int r, int endpoint, int op, std::initializer_list<int> payload, int session, int seq)
{
    gridcodec::Frame f;
    f.op = op; f.role = r; f.session = session; f.seq = seq;
    for (int v : payload) if (f.length < kMaxPayload) f.payload[(size_t) f.length++] = (juce::uint8) (v & 127);
    sendFrame (endpoint, f);
}

void Grid::sendFrame (int endpoint, const gridcodec::Frame& f)
{
    std::array<juce::uint8, kMaxFrame> out {};
    const int n = gridcodec::encode (f, out.data());
    if (send) send (endpoint, out.data(), n);
}

void Grid::lose (int r, const juce::String& why)
{
    letGoHolds (r);
    auto& L = leases[(size_t) r];
    L = Lease();
    L.said = why;
}

void Grid::letGoHolds (int r)
{
    auto& L = leases[(size_t) r];
    for (int e = 0; e < 16; ++e)
    {
        if (const int o = ownerOf (r, e); o >= 0) engine.releaseOwner (o);
        auto& c = L.ctl[(size_t) e];
        if (c.loopTake != 0) { engine.recFinish (c.loopTake); c.loopTake = 0; }     // (NOTE REC held, and the module gone: let go)
        if (r == rPerformance && e >= 8 && e < 12 && c.fired) engine.punchHold (e - 8, false);      // (an effect held: cut)
        c.down = false; c.fired = false; c.turned = false;
    }
    if (const int b = bankOfRole (r); b >= 0) hands[(size_t) b].fineBy = 0;
}

void Grid::refused (int r, int e)
{
    auto& c = leases[(size_t) r].ctl[(size_t) e];
    c.flash = stUnavailable; c.flashUntil = now + kFlashMs;
}

// ------------------------------------------------------------------------------------------ input
void Grid::input (int r, int cc, int v)
{
    const int mod = (int) kRoleTable[r].module;
    int e = -1, what = 0;                   // 1 turn, 2 press, 3 move
    if (mod == modEF44)
    {
        if (cc >= 20 && cc < 24) { e = cc - 20; what = 1; }
        else if (cc >= 40 && cc < 44) { e = cc - 40; what = 2; }
        else if (cc >= 60 && cc < 64) { e = 4 + cc - 60; what = 3; }
    }
    else if (mod == modEN16)
    {
        if (cc >= 20 && cc < 36) { e = cc - 20; what = 1; }
        else if (cc >= 40 && cc < 56) { e = cc - 40; what = 2; }
    }
    else
    {
        if (cc >= 20 && cc < 24) { e = cc - 20; what = 3; }
        else if (cc >= 60 && cc < 64) { e = 4 + cc - 60; what = 3; }
        else if (cc >= 40 && cc < 44) { e = 8 + cc - 40; what = 2; }
    }
    if (e < 0) return;
    auto& c = leases[(size_t) r].ctl[(size_t) e];
    if (what == 1)
    {
        const int delta = v < 64 ? v : v - 128;
        if (delta == 0) return;
        if (mod == modEF44) mixTurn (r, e, delta); else bankTurn (r, e, delta);
        return;
    }
    if (what == 3) { c.pendAbs = v; return; }      // (applied once a service, the newest: see service)
    const bool down = v >= 64;
    if (c.mustRelease) { if (! down) c.mustRelease = false; return; }     // held when it came: its let-go is no press
    if (down == c.down) return;                                            // (an edge said twice)
    c.down = down;
    if (down) { c.downAt = now; c.turned = false; c.fired = false; }
    if (mod == modEF44) mixPress (r, e, down);
    else if (mod == modEN16) bankPress (r, e, down);
    else perfPress (r, e, down);
}

int Grid::stepAcc (Ctl& c, int delta) const
{
    const auto dt = now - c.lastTurnAt;
    c.lastTurnAt = now;
    // (revision 3: a module sends an encoder's turns at most once a GAP of 40 ms, summed: three or more detents in one frame are a
    // fast turn as three detents 30 ms apart were)
    const int mult = dt < 30u || std::abs (delta) >= 3 ? 3 : dt < 80u ? 2 : 1;
    return delta * mult;
}

void Grid::nudge (int ctl, int delta, int r, int e, bool fine)
{
    if (ctl < 0 || ctl >= cx::kCount) return;
    const auto& k = engine.control (ctl);
    if (! k.used || k.kind == Kind::Hold) return;          // (a momentary is never a turn)
    const float cur = ses.value (ctl);
    float v = cur;
    if (k.kind == Kind::List)
    {
        const int n = k.steps();
        if (n < 2) return;
        const int at = juce::jlimit (0, n - 1, (int) std::lround (cur * (float) (n - 1)) + delta);
        v = (float) at / (float) (n - 1);
    }
    else if (k.kind == Kind::Toggle) v = delta > 0 ? 1.0f : 0.0f;
    else
    {
        auto& c = leases[(size_t) r].ctl[(size_t) e];
        v = fine ? cur + (float) delta * kStep * 0.1f : cur + (float) stepAcc (c, delta) * kStep;
    }
    v = juce::jlimit (0.0f, 1.0f, v);
    if (v == cur) return;
    ses.moved (ctl, 1);
    ses.userSet (ctl, v);
}

void Grid::nudgeMix (int fader, int delta, int r, int e)
{
    auto& c = leases[(size_t) r].ctl[(size_t) e];
    const float v = juce::jlimit (0.0f, 1.0f, engine.mixFader (fader) + (float) stepAcc (c, delta) * kStep);
    ses.setupByHand (Engine::Target { Engine::kMixPage, 0, 0 }, Engine::mixId (fader), v);
}

void Grid::select (int bank, int target)
{
    if (! Session::bankMayHold (bank, target)) return;
    auto& h = hands[(size_t) bank];
    if (now - h.lastTurn < kQuietMs) { h.pending = target; return; }       // its encoders are moving: when they stop
    h.pending = -1;
    ses.selectTarget (bank, target);
}

// EF44: turn SEND A (DUB return LEVEL on MASTER); press selects; held and turned, SEND B (SPACE return LEVEL)
void Grid::mixTurn (int r, int e, int delta)
{
    const int target = faderTarget (r * 4 + e);
    auto& c = leases[(size_t) r].ctl[(size_t) e];
    if (c.down) c.turned = true;
    // (the hundred and fifty-fifth build) the lane its bank's EN16 is the steps of: a turn is the next sixteen, or the ones before.
    // (The hundred and fifty-sixth) held and turned, its LENGTH, a step a detent (faster, more), its tag on the stage. "Can we make
    // the EF44 knob have a press while turning to set the sequence length. Also pop up a HUD for this"
    if (target >= 0 && target < kLanes)
        if (const int b = Session::bankOf (target); b >= 0 && seqLane (b) == target)
        {
            if (c.down)
            {
                if (ses.laneRecHeld (target)) { ses.recRefused (target); refused (r, e); return; }
                Pattern p = ses.pattern (target);
                const int n = juce::jlimit (1, kMaxSteps, p.length + stepAcc (c, delta));
                ses.lengthBy (target);
                if (n == p.length) { refused (r, e); return; }
                p.length = n;
                ses.setPattern (target, p);
                return;
            }
            const int pages = (juce::jlimit (1, kMaxSteps, ses.pattern (target).length) + 15) / 16;
            auto& h = hands[(size_t) b];
            const int was = juce::jmin (h.page, pages - 1);
            h.page = juce::jlimit (0, pages - 1, was + (delta > 0 ? 1 : -1));
            if (h.page == was) refused (r, e);
            return;
        }
    if (target == Session::kMasterTarget) nudgeMix (c.down ? Engine::kMixSpace : Engine::kMixDub, delta, r, e);
    else nudge (cx::lane (target, c.down ? cx::kSendB : cx::kSendA), delta, r, e, false);
}

void Grid::mixPress (int r, int e, bool down)
{
    // A press chooses its lane for its bank's EN16. (The hundred and fifty-fifth build) the lane already chosen, tapped (let go
    // unturned): SEQ, its EN16 the lane's steps, or back. Chosen while in SEQ, another lane is SEQ's. "What if pressing the lane
    // knob on the EF44 toggles between regular mode ... to sequencer mode where the EN16 becomes the sequencer for that lane"
    const int target = faderTarget (r * 4 + e);
    const int b = Session::bankOf (target);
    auto& c = leases[(size_t) r].ctl[(size_t) e];
    if (b < 0) return;
    if (down)
    {
        if (ses.banks[(size_t) b].target == target && hands[(size_t) b].pending < 0) return;     // (chosen already: as it is let go)
        c.fired = true;
        select (b, target);
        return;
    }
    if (c.turned || c.fired) return;
    if (target < 0 || target >= kLanes) { refused (r, e); return; }      // (MASTER has no steps)
    auto& h = hands[(size_t) b];
    letGoHolds (b == 0 ? rBankLeft : rBankRight);       // (what its EN16 held, FILL, NOTE REC going round, FINE: let go)
    h.seq = ! h.seq;
    // (the hundred and sixtieth build) SEQ is had from the knobs and goes back to them, never to CONFIG: "toggles between regular
    // mode (where the en216 controls the knobs) to sequencer mode". Wiley, Dec 13: "the left side sequencer mode works, but not
    // the normal control mode" (a bank left on CONFIG came out of SEQ onto it, and its knobs moved CONFIG's cells)
    ses.setBankPage (b, ses.banks[(size_t) b].page, false);
    h.holding = h.holdingE = -1;
    if (h.seq && engine.lanePlaysNotes (target)) seqBank = b;
}

float Grid::absValue (int r, int e) const
{
    if (r <= rMixRight && e >= 4)
    {
        const int target = faderTarget (r * 4 + e - 4);
        return target == Session::kMasterTarget ? engine.outputMaster() : engine.mixFader (target);
    }
    if (r == rPerformance && e < 8) return engine.target (cx::kSnap + (e < 4 ? Session::kMacroKnobs + e : e - 4));
    return 0.0f;
}

void Grid::absWrite (int r, int e, float v)
{
    auto& c = leases[(size_t) r].ctl[(size_t) e];
    c.wrote = v;
    if (r <= rMixRight && e >= 4)
    {
        const int target = faderTarget (r * 4 + e - 4);
        ses.setupByHand (Engine::Target { Engine::kMixPage, 0, 0 }, target == Session::kMasterTarget ? juce::String (Engine::kOutputMasterId) : Engine::mixId (target), v);
    }
    else if (r == rPerformance && e < 8)
    {
        // pots: the first four stack knobs (MORPH); faders: the macros. (The hundred and fifty-fifth build) said to be a
        // controller's hand, as an encoder's turn is: its tag comes up on the stage. "on the morph knobs, moving them with the
        // controller doesn't bring up the HUD like it does when I move it on screen with the mouse", "same is true for the
        // faders on pbf4"
        const int ctl = cx::kSnap + (e < 4 ? Session::kMacroKnobs + e : e - 4);
        ses.moved (ctl, 1);
        ses.userSet (ctl, v);
    }
}

// A fader or pot: nothing is written until the cap reaches SF-000's value (within a step) or crosses it.
void Grid::absMove (int r, int e, int v)
{
    auto& c = leases[(size_t) r].ctl[(size_t) e];
    const int t = (int) std::lround (absValue (r, e) * 127.0f);
    const int was = c.phys;
    if (absolute (r, e) && was >= 0)
    {
        // (the hundred and forty-ninth build) a step back the other way at once is the pot's own flicker, not a hand: nothing.
        // And a place that is already the value writes nothing (a write is a turn: it takes what it moves from a glide)
        const int d = v - was;
        if (std::abs (d) == 1 && c.lastDir != 0 && (d > 0) != (c.lastDir > 0)) return;
        if (d != 0) c.lastDir = d > 0 ? 1 : -1;
        c.phys = v; c.caught = true;
        if (v == t) return;
    }
    c.phys = v;
    if (absolute (r, e)) c.caught = true;                   // (a pot, a mixer's fader: where it stands is the value, at once)
    if (! c.caught)
    {
        const bool near = std::abs (v - t) <= 1;
        const bool crossed = was >= 0 && ((was - t) < 0) != ((v - t) < 0);
        if (! near && ! crossed) return;
        c.caught = true;
    }
    absWrite (r, e, (float) v / 127.0f);
}

// EN16: PERFORM for the bank's lane (the lane's twelve panel knobs, SEND B, LOW, MID, HIGH), or the MASTER page
void Grid::bankTurn (int r, int e, int delta)
{
    const int b = bankOfRole (r);
    if (const int lane = seqLane (b); lane >= 0) { seqTurn (r, e, delta, lane); return; }
    auto& c = leases[(size_t) r].ctl[(size_t) e];
    if (c.down)
    {
        if (c.fired) return;                     // a long press fired: this encoder turns nothing till let go
        c.turned = true;
    }
    hands[(size_t) b].lastTurn = now;
    const bool fine = hands[(size_t) b].fineBy != 0;
    // (the hundred and forty-eighth build) encoder 1 held down and turned: GLIDE, on any page (its press, let go after a turn,
    // does not RUN or STOP). "need the ability to adjust glide via banks knobs 1 press like with the e16"
    if (e == 0 && (c.down || hands[(size_t) b].glide)) { nudge (cx::kGlide, delta, r, e, fine); return; }    // (and while it is GLIDE)
    if (ses.banks[(size_t) b].config) { configTurn (r, e, delta, fine); return; }
    const int target = ses.banks[(size_t) b].target;
    if (target >= 0 && target < kLanes)
    {
        // (the hundred and forty-fourth build) SEND B, LOW and MID held down and turned: the lane's three inserts' MIX, like
        // sends of the lane's own (an empty slot: refused)
        if (c.down && e >= kInsMixEnc && e < kInsMixEnc + kSlots)
        {
            const int ctl = insMixCtl (target, e - kInsMixEnc);
            if (ctl < 0) refused (r, e); else nudge (ctl, delta, r, e, fine);
            return;
        }
        static constexpr int row4[4] = { cx::kSendB, cx::kEqLow, cx::kEqMid, cx::kEqHigh };
        nudge (cx::lane (target, e < kLaneKnobs ? e : row4[e - kLaneKnobs]), delta, r, e, fine);
        return;
    }
    if (target != Session::kMasterTarget) return;
    if (e < kLanes) { nudge (cx::lane (Session::surfaceOrder()[(size_t) e], 10), delta, r, e, fine); return; }    // (place 11: FILTER)
    if (e == 11) { nudgeMix (Engine::kMixDub, delta, r, e); return; }
    if (e == 12) { nudgeMix (Engine::kMixSpace, delta, r, e); return; }
    if (e == 13) { nudgeMix (Engine::kMixBus, delta, r, e); return; }
    if (e == 14) { nudge (cx::kGlide, delta, r, e, fine); return; }
    if (followingClock && followingClock()) { refused (r, e); return; }    // FOLLOWING CLOCK: the tempo is the clock's
    nudge (cx::kTempo, delta, r, e, fine);
}

void Grid::bankPress (int r, int e, bool down)
{
    const int b = bankOfRole (r);
    if (const int lane = seqLane (b); lane >= 0) { seqPress (r, e, down, lane); return; }
    auto& c = leases[(size_t) r].ctl[(size_t) e];
    const auto& bank = ses.banks[(size_t) b];
    const bool master = (down ? bank.target : c.target) == Session::kMasterTarget;
    if (down)
    {
        c.bank = b; c.target = bank.target; c.revision = bank.revision;
        c.take = c.target >= 0 && c.target < kLanes && engine.recLane() == c.target ? engine.recTake() : 0;
    }
    switch (e)
    {
        case 7: if (down) hands[(size_t) b].fineBy |= 1; else hands[(size_t) b].fineBy &= ~1; return;        // FINE
        case 9:                                                                                                    // FILL
            if (down && master) { refused (r, e); return; }
            if (! master) engine.fillHoldLane (c.target, down, ownerOf (r, e));
            return;
        case 10: return;                        // (nothing; SET REC is a hold)
        case 15:
            // (the hundred and forty-eighth build) NOTE REC held: the take going round ends as it is let go
            if (! down && c.loopTake != 0) { engine.recFinish (c.loopTake); c.loopTake = 0; return; }
            break;
        default: break;
    }
    if (down || c.turned || c.fired) return;    // the rest act as they are let go, if not turned or held
    switch (e)
    {
        // (the hundred and forty-ninth build) encoder 1's press: GLIDE, as the E16's knob 1 is: pressed, the encoder turns
        // GLIDE (lit amber) until it is pressed again. "a press of encoder 1 stops transport, not initiate glide adjustment"
        case 0: hands[(size_t) b].glide = ! hands[(size_t) b].glide; break;
        case kRunPress: engine.setRunning (! engine.isRunning()); break;        // RUN/STOP: encoder 6's press
        case 1: ses.take(); break;
        case 4: ses.setStackCue (! ses.stackCue); break;
        // (the hundred and forty-sixth build) PREVIOUS CUE, NEXT CUE: the prepared CUE STACK's one before or after, in the
        // headphones (nothing recalled). TAKE CUE: the ready cue recalled on the next bar line (stopped: at once); again
        // before its line, given up. Either EN16's: they are the snapshot module's, not a bank's.
        case 2: case 3:
            if (! ses.cueStep (e == 2 ? -1 : 1)) refused (r, e);
            break;
        case 6:
            switch (ses.takeCue())
            {
                case Session::tkNothingReady: refused (r, e); break;
                case Session::tkRecording: c.flash = stBusy; c.flashUntil = now + kFlashMs; break;
                default: break;
            }
            break;
        case 12:                                // VIEW: PERFORM, or the bank's CONFIG page as it was left (neither panel shuts)
        {
            const auto pages = pagesOf (b);
            if (pages.empty()) { refused (r, e); break; }
            const auto& bk = ses.banks[(size_t) b];
            const int pg = std::find (pages.begin(), pages.end(), bk.page) != pages.end() ? bk.page : pages.front();
            ses.setBankPage (b, pg, ! bk.config);
            break;
        }
        case 13: case 14: turnPage (b, e == 13 ? -1 : 1); break;
        case 11:                                // LIVE INPUT (the hundred and forty-fifth build): the lane's notes in from outside, on or off
            if (master) { refused (r, e); break; }
            if (! engine.liveInputPress (c.target)) { c.flash = stBusy; c.flashUntil = now + kFlashMs; }
            break;
        case 8:
            if (master) { refused (r, e); break; }
            {
                const int ctl = cx::lane (c.target, cx::kMute);
                ses.userSet (ctl, ses.value (ctl) > 0.5f ? 0.0f : 1.0f);
            }
            break;
        case 15:
        {
            if (master) { refused (r, e); break; }
            const int lane = c.target, t = c.take;
            // (the hundred and forty-eighth build) FINE held and NOTE REC pressed: give up the take under way, or undo the last kept
            // (what holding it did before it went round)
            if (hands[(size_t) b].fineBy != 0)
            {
                if (t != 0 && engine.recTake() == t) engine.recCancel (t);
                else if (engine.recCanUndo (lane)) engine.recUndo (lane, t);
                else refused (r, e);
                break;
            }
            if (t != 0)
            {
                if (engine.recTake() == t) { if (engine.recState() == Engine::recArmed) engine.recCancel (t); else engine.recFinish (t); }
                break;
            }
            if (engine.recState() != Engine::recIdle && engine.recLane() != lane) { c.flash = stBusy; c.flashUntil = now + kFlashMs; break; }
            engine.recArm (lane);
            break;
        }
        default: break;
    }
}

void Grid::bankHeld (int r, int e)
{
    const int b = bankOfRole (r);
    if (seqLane (b) >= 0) return;                   // (SEQ: a step held is held, for a tie)
    auto& c = leases[(size_t) r].ctl[(size_t) e];
    const auto held = now - c.downAt;
    if (e == kRunPress)
    {
        // FINE held, and RUN held a second: STOP AND PANIC
        if (hands[(size_t) b].fineBy == 0 || held < (juce::uint32) kPanicMs) return;
        c.fired = true;
        engine.setRunning (false);
        engine.panic();
        for (int k = 0; k < kRoles; ++k) letGoHolds (k);
        return;
    }
    if (held < (juce::uint32) kHoldMs || (e != 10 && e != 15)) return;     // (only SET REC and REC hold: the others may be held to turn)
    c.fired = true;
    if (e == 10)
    {
        if (recorder == nullptr) { refused (r, e); return; }
        if (recorder->recording()) recorder->stop(); else recorder->start();
        return;
    }
    if (e == 15)
    {
        if (c.target == Session::kMasterTarget) { refused (r, e); return; }
        // the take it was pressed on, still under way: given up. Otherwise (the hundred and forty-eighth build) a take that goes
        // round while it is held, each turn played into the take from then on; let go, it ends (bankPress)
        if (c.take != 0 && engine.recTake() == c.take) { engine.recCancel (c.take); return; }
        if (engine.recState() != Engine::recIdle && engine.recLane() != c.target) { c.flash = stBusy; c.flashUntil = now + kFlashMs; return; }
        c.loopTake = engine.recArmLoop (c.target);
    }
}

int Grid::insMixCtl (int lane, int slot) const
{
    const int m = Session::mixCellOf (engine.insertType (lane, slot));
    return m < 0 ? -1 : cx::ins (lane, slot, m);
}

// ---------------------------------------------------------------------------------------- CONFIG on an EN16
std::vector<int> Grid::pagesOf (int bank) const
{
    std::vector<int> v;
    for (auto& sp : engine.setupParams (ses.banks[(size_t) bank].inspect))
        if (sp.grid >= 0 && ! sp.away && ! sp.group.startsWith ("EQ ") && std::find (v.begin(), v.end(), sp.grid) == v.end()) v.push_back (sp.grid);
    std::sort (v.begin(), v.end());
    return v;
}

const Engine::SetupParam* Grid::cellIn (const std::vector<Engine::SetupParam>& list, int page, int e)
{
    for (auto& sp : list)
        if (sp.grid == page && sp.cell == e && ! sp.away && ! sp.group.startsWith ("EQ ")) return &sp;
    // (a control that spans cells answers from each of them)
    for (auto& sp : list)
        if (sp.grid == page && ! sp.away && sp.cell >= 0 && sp.w > 1 && e / 4 == sp.cell / 4 && e % 4 >= sp.cell % 4 && e % 4 < sp.cell % 4 + sp.w) return &sp;
    return nullptr;
}

const Engine::SetupParam* Grid::cellOf (int bank, int e, std::vector<Engine::SetupParam>& list) const
{
    const auto& b = ses.banks[(size_t) bank];
    list = engine.setupParams (b.inspect);
    return cellIn (list, b.page, e);
}

void Grid::turnPage (int bank, int by)
{
    const auto pages = pagesOf (bank);
    if (pages.empty()) return;
    const auto& b = ses.banks[(size_t) bank];
    auto at = std::find (pages.begin(), pages.end(), b.page);
    int i = at == pages.end() ? 0 : (int) (at - pages.begin());
    if (b.config || at == pages.end()) i = juce::jlimit (0, (int) pages.size() - 1, i + (b.config ? by : 0));
    else i = juce::jlimit (0, (int) pages.size() - 1, i + by);
    ses.setBankPage (bank, pages[(size_t) i], true);
}

void Grid::configTurn (int r, int e, int delta, bool fine)
{
    const int b = bankOfRole (r);
    std::vector<Engine::SetupParam> list;
    const auto* sp = cellOf (b, e, list);
    if (sp == nullptr || sp->kind == Kind::Hold) return;        // (an empty cell, or a key that is held: nothing to turn)
    float v = sp->value;
    if (sp->kind == Kind::List)
    {
        const int n = sp->choices.size();
        if (n < 2) return;
        v = (float) juce::jlimit (0, n - 1, (int) std::lround (sp->value * (float) (n - 1)) + delta) / (float) (n - 1);
    }
    else if (sp->kind == Kind::Toggle) v = delta > 0 ? 1.0f : 0.0f;
    else
    {
        auto& c = leases[(size_t) r].ctl[(size_t) e];
        v = fine ? v + (float) delta * kStep * 0.1f : v + (float) stepAcc (c, delta) * kStep;
    }
    v = juce::jlimit (0.0f, 1.0f, v);
    if (v != sp->value) ses.setupByHand (ses.banks[(size_t) b].inspect, sp->id, v);
}

// PBF4 buttons: FILL LEFT, DUB THROW LEFT, SPACE THROW RIGHT, FILL RIGHT. Each its own owner; the lane pinned as it went down.
// (the hundred and fifty-first build) the PBF4's four buttons, one under each fader. A tap: that fader's next macro (its
// bank), up at once where the fader stands. Held (kFxHoldMs): its effect, punched in on the next sixteenth and cut as it is
// let go: 1 RISER, 2 IMPACT, 3 TAPE STOP, 4 STUTTER. (Before it: FILL LEFT, DUB THROW, SPACE THROW, FILL RIGHT. "i'll build
// the throws as macros on the faders instead.")
void Grid::perfPress (int r, int e, bool down)
{
    auto& c = leases[(size_t) r].ctl[(size_t) e];
    const int f = e - 8;
    if (f < 0 || f >= 4 || down) return;                    // (down: a tap or a hold, told apart as it is held or let go)
    if (c.fired) { engine.punchHold (f, false); return; }
    // (the hundred and fifty-fifth build) in SEQ the third and fourth buttons tapped are the chosen step's note and octave, and
    // their faders' macros stay as they are; held, still TAPE STOP and STUTTER
    if (f >= 2) if (const int done = seqCycle (f); done != 0) { if (done < 0) refused (r, e); return; }
    if (ses.macroNext (f) < 0) refused (r, e);              // (no other macro on that fader)
}

void Grid::perfHeld (int r, int e)
{
    auto& c = leases[(size_t) r].ctl[(size_t) e];
    if ((juce::int32) (now - c.downAt) < kFxHoldMs) return;
    c.fired = true;
    engine.punchHold (e - 8, true, ses.transBars);
}

// ----------------------------------------------------------------------- SEQ on an EN16 (the hundred and fifty-fifth build)
// The bank's EN16 is sixteen steps of its lane: a tap lights or puts out a step (as it is let go); a turn its velocity; a step held
// and a later one pressed, a tie (the first's gate stretched over them); a covered step tapped, the tie undone. Each step's colour
// is its note's place in the key (ROYGBIV), its brightness its velocity; a tie's steps are white; the step last touched pulses;
// the playhead is a dim red over empty steps and the full light over lit ones.
namespace
{
    constexpr int kMinor[7] = { 0, 2, 3, 5, 7, 8, 10 };                    // the key's notes: natural minor up from KEY (*Mine*)
    constexpr int kHueOfInterval[12] = { 0, 7, 1, 2, 8, 3, 9, 4, 5, 10, 6, 11 };     // the seven ROYGBIV, the five between them
    constexpr int kWhite = 12;

    // the steps past its own that a lit step's gate covers: up to the next lit step, never over it
    int coveredBy (const Pattern& p, int i)
    {
        const auto& s = p.steps[(size_t) i];
        if (! s.on || s.ratchet > 1) return 0;
        return juce::jlimit (0, stepsToNext (p, i) - 1, (int) std::ceil (s.gate - 1.0e-3f) - 1);
    }
    // the lit step whose tie covers dark step i (-1: none)
    int tieOver (const Pattern& p, int i)
    {
        const int len = juce::jlimit (1, kMaxSteps, p.length);
        for (int d = 1; d < len; ++d)
            if (const int j = (i - d + len) % len; p.steps[(size_t) j].on) return coveredBy (p, j) >= d ? j : -1;
        return -1;
    }
}

int Grid::seqLane (int bank) const
{
    if (bank < 0 || bank >= Session::kBanks || ! hands[(size_t) bank].seq) return -1;
    const int t = ses.banks[(size_t) bank].target;
    return t >= 0 && t < kLanes ? t : -1;
}

int Grid::hueOfStep (const Step& s, int keyRoot, bool follows, bool pitched)
{
    if (! pitched) return 2;                        // (no notes: yellow)
    const int n = juce::jlimit (0, 11, s.note);
    return kHueOfInterval[(size_t) (follows || keyRoot < 0 ? n : (n - keyRoot + 12) % 12)];      // (a lane that follows is written in C)
}

int Grid::nextNoteUp (int n, int keyRoot, bool follows)
{
    n = juce::jlimit (0, 11, n);
    if (keyRoot < 0) return (n + 1) % 12;
    const int root = follows ? 0 : keyRoot;
    const int i = (n - root + 12) % 12;
    for (int d : kMinor) if (d > i) return (root + d) % 12;
    return root;
}

void Grid::seqTurn (int r, int e, int delta, int lane)
{
    const int b = bankOfRole (r);
    auto& c = leases[(size_t) r].ctl[(size_t) e];
    auto& h = hands[(size_t) b];
    if (c.down) c.turned = true;
    Pattern p = ses.pattern (lane);
    const int len = juce::jlimit (1, kMaxSteps, p.length);
    const int i = juce::jmin (h.page, (len + 15) / 16 - 1) * 16 + e;
    if (i >= len) { refused (r, e); return; }
    h.chosen = i;
    if (engine.lanePlaysNotes (lane)) seqBank = b;          // (the PBF4's note and octave: the side a note was last touched on)
    auto& s = p.steps[(size_t) i];
    if (! s.on) return;                             // (a dark step: chosen; a turn in passing does not light it)
    if (ses.laneRecHeld (lane)) { ses.recRefused (lane); refused (r, e); return; }
    const float v = juce::jlimit (0.15f, 1.0f, s.vel + (float) stepAcc (c, delta) * 0.02f);
    if (v == s.vel) return;
    s.vel = v;
    ses.setPattern (lane, p);
    if (lane == ses.activeLane) ses.selStep = i;
}

void Grid::seqPress (int r, int e, bool down, int lane)
{
    const int b = bankOfRole (r);
    auto& c = leases[(size_t) r].ctl[(size_t) e];
    auto& h = hands[(size_t) b];
    Pattern p = ses.pattern (lane);
    const int len = juce::jlimit (1, kMaxSteps, p.length);
    const int i = juce::jmin (h.page, (len + 15) / 16 - 1) * 16 + e;
    const int oct = lanes()[(size_t) lane].octave;
    if (down)
    {
        if (engine.lanePlaysNotes (lane)) seqBank = b;      // (the PBF4's note and octave: the side a note was last touched on)
        if (i >= len) { refused (r, e); c.fired = true; return; }
        if (h.holding >= 0 && h.holding != i)
        {
            // a step held and a later one pressed: a tie, the held step's note over every step to this one (the lit ones between put
            // out: they are covered)
            c.fired = true;
            if (h.holdingE >= 0) leases[(size_t) r].ctl[(size_t) h.holdingE].fired = true;     // (the held one's let-go is no tap)
            if (i < h.holding) { refused (r, e); return; }
            if (ses.laneRecHeld (lane)) { ses.recRefused (lane); refused (r, e); return; }
            auto& a = p.steps[(size_t) h.holding];
            if (! a.on) ses.lightStep (lane, a);
            for (int j = h.holding + 1; j <= i; ++j)
                if (p.steps[(size_t) j].on) { putOut (p, j, oct); if (ses.lockLane.load() == lane && ses.lockStep == j) ses.lockLane = -1; }
            a.ratchet = 1;
            a.gate = (float) (i - h.holding + 1);
            ses.setPattern (lane, p);
            h.chosen = h.holding;
            if (lane == ses.activeLane) ses.selStep = h.holding;
            return;
        }
        h.holding = i; h.holdingE = e; h.chosen = i;
        return;
    }
    if (h.holding == i) h.holding = h.holdingE = -1;
    if (c.turned || c.fired || i >= len) return;
    // (the hundred and fifty-seventh build) a tap on a lit step chooses it; two taps of it within kDoubleTapMs, the second puts it
    // out (dark, and not chosen: nothing pulses where it was). A tap on a tie's white step chooses the step it begins on; two, the
    // tie undone. A dark step tapped lights. "can we require a douple press to delete a step? right now, when you need to select a
    // step to edit it, it deletes it. but because its flashing selected, you can't tell its deleted"
    const bool twice = h.lastTap == i && now - h.lastTapAt <= kDoubleTapMs;
    h.lastTap = i; h.lastTapAt = now;
    auto choose = [&] (int k) { h.chosen = k; if (lane == ses.activeLane) ses.selStep = k; };
    auto& s = p.steps[(size_t) i];
    const int tie = s.on ? -1 : tieOver (p, i);
    if (! twice && (s.on || tie >= 0)) { choose (s.on ? i : tie); return; }
    if (ses.laneRecHeld (lane)) { ses.recRefused (lane); refused (r, e); return; }     // (NOTE REC is taking the lane: R07)
    if (s.on)
    {
        putOut (p, i, oct);
        if (ses.lockLane.load() == lane && ses.lockStep == i) ses.lockLane = -1;
        h.chosen = -1; h.lastTap = -1;
    }
    else if (tie >= 0) { p.steps[(size_t) tie].gate = 1.0f; h.chosen = tie; h.lastTap = -1; }     // (the tie undone; its first step stays chosen)
    else { ses.lightStep (lane, s); choose (i); }
    ses.setPattern (lane, p);
}

std::pair<int, int> Grid::seqWant (int r, int e, int lane) const
{
    const auto& h = hands[(size_t) bankOfRole (r)];
    const Pattern p = ses.pattern (lane);
    const int len = juce::jlimit (1, kMaxSteps, p.length);
    const int i = juce::jmin (h.page, (len + 15) / 16 - 1) * 16 + e;
    if (i >= len) return { stOff, 0 };
    const int playing = engine.isRunning() ? (int) (((juce::int64) std::floor (engine.songPos() / kStepBeats)) % len) : -1;
    const auto& s = p.steps[(size_t) i];
    int hue = 0;
    float vel = s.vel;
    if (s.on) hue = hueOfStep (s, ses.keyRoot(), engine.laneFollowsKey (lane), engine.lanePlaysNotes (lane));
    else if (const int j = tieOver (p, i); j >= 0) { hue = kWhite; vel = p.steps[(size_t) j].vel; }
    else if (i == playing) return { stLevel, 12 };          // (the playhead over an empty step: a dim red)
    else return { i == h.chosen ? stArmed : stOff, 0 };     // (chosen and dark: ARMED's red pulse)
    // brightness 0 to 5 by velocity; 7 as the playhead passes
    const int bright = i == playing ? 7 : juce::jlimit (0, 5, (int) std::lround ((vel - 0.15f) / 0.85f * 5.0f));
    return { i == h.chosen ? stHuePulsing : stHue, hue * 8 + bright };
}

int Grid::seqCycle (int f)
{
    // (the hundred and fifty-sixth build) the side whose step on a lane of notes was touched last; failing that, either side in SEQ
    // on a lane of notes. "Sometimes the note and octave keys don't work ... Ideally with two sequencers open, the note/octqve keys
    // apply to whchiver side and note was last made active"
    auto ofNotes = [this] (int k) { const int l = seqLane (k); return l >= 0 && engine.lanePlaysNotes (l); };
    int b = seqBank >= 0 && ofNotes (seqBank) ? seqBank : -1;
    for (int k = 0; b < 0 && k < Session::kBanks; ++k) if (ofNotes (k)) b = k;
    if (b < 0) { for (int k = 0; k < Session::kBanks; ++k) if (seqLane (k) >= 0) return -1; return 0; }     // (SEQ on drums only: refused)
    const int lane = seqLane (b);
    const int i = hands[(size_t) b].chosen;
    Pattern p = ses.pattern (lane);
    if (i < 0 || i >= p.length || ! engine.lanePlaysNotes (lane)) return -1;
    if (ses.laneRecHeld (lane)) { ses.recRefused (lane); return -1; }
    auto& s = p.steps[(size_t) i];
    if (f == 2) s.note = nextNoteUp (s.note, ses.keyRoot(), engine.laneFollowsKey (lane));      // TAPE STOP: the next of the key's notes
    else s.octave = s.octave >= 5 ? 1 : s.octave + 1;                                          // STUTTER: an octave up, round
    ses.setPattern (lane, p);
    if (lane == ses.activeLane) ses.selStep = i;
    return 1;
}

// --------------------------------------------------------------------------------------- feedback
std::pair<int, int> Grid::want (int r, int e) const
{
    const auto& L = leases[(size_t) r];
    const auto& c = L.ctl[(size_t) e];
    if (c.flashUntil != 0 && (juce::int32) (c.flashUntil - now) > 0) return { c.flash, 0 };
    const char k = kindOf (r, e);
    auto level = [] (float v, int lo, int span) { return lo + (int) std::lround (juce::jlimit (0.0f, 1.0f, v) * (float) span); };
    if (k == 'f' || k == 'p')
    {
        const int t = (int) std::lround (absValue (r, e) * 127.0f);
        if (! c.caught && c.phys >= 0) return { c.phys < t ? stPickupUp : stPickupDown, t };
        // (the hundred and forty-seventh build) a morph pot or macro fader whose sound is still gliding (a recall, TAKE CUE)
        // (the hundred and fifty-fifth build: a macro fader in its slot's colour, pulsing, green being the fourth slot's)
        if (r == rPerformance && e < 8 && ses.knobGliding (e < 4 ? Session::kMacroKnobs + e : e - 4))
            return { e < 4 ? (int) stGlide : stSlot1Glide + ses.bankUp[(size_t) (e - 4)], t };
        if (r == rPerformance && e < 4) return { ses.stackCue ? stCue : stLive, t };
        // (the hundred and fifty-first build) a macro fader: the colour of the slot up in its bank, as bright as the fader is high
        if (r == rPerformance) return { stSlot1 + ses.bankUp[(size_t) (e - 4)], t };
        // (the hundred and forty-eighth build) a mixer's fader whose level is still travelling (GLIDE): green
        if (r <= rMixRight && e >= 4)
        {
            const int target = faderTarget (r * 4 + e - 4);
            if (engine.mixGliding (target == Session::kMasterTarget ? Engine::kMixFaders : target)) return { stGlide, t };
        }
        return { stLevel, t };
    }
    if (r <= rMixRight)
    {
        const int target = faderTarget (r * 4 + e);
        // (the hundred and fifty-fifth build) the lane in SEQ: which sixteen of its steps the EN16 is, in ROYGBIV (the eighth white)
        if (target >= 0 && target < kLanes)
            if (const int b = Session::bankOf (target); b >= 0 && seqLane (b) == target)
            {
                const int pages = (juce::jlimit (1, kMaxSteps, ses.pattern (target).length) + 15) / 16;
                const int pg = juce::jmin (hands[(size_t) b].page, pages - 1);
                return { stHue, (pg < 7 ? pg : 12) * 8 + 7 };
            }
        if (ses.banks[0].target == target) return { stSelLeft, 0 };
        if (ses.banks[1].target == target) return { target == Session::kMasterTarget ? stMaster : stSelRight, 0 };
        const float v = target == Session::kMasterTarget ? engine.mixFader (Engine::kMixDub) : engine.target (cx::lane (target, cx::kSendA));
        return { stLevel, level (v, 4, 30) };
    }
    if (r == rPerformance)
    {
        // (the hundred and fifty-first build) a button: full while its effect is held (or waits for its sixteenth), dim at rest
        return { engine.punchOn (e - 8) || c.fired ? stHold : stLevel, 8 };
    }
    // an EN16
    const int b = bankOfRole (r);
    if (const int lane = seqLane (b); lane >= 0) return seqWant (r, e, lane);
    const int target = ses.banks[(size_t) b].target;
    const bool master = target == Session::kMasterTarget;
    switch (e)
    {
        case 15:
            if (master) return { stUnavailable, 0 };
            if (engine.recLane() == target && engine.recState() == Engine::recTaking) return { stTaking, 0 };
            if (engine.recLane() == target && engine.recState() == Engine::recArmed) return { stArmed, 0 };
            break;
        case 9:
            if (master) return { stUnavailable, 0 };
            if ((engine.fillOwnersLane (target) & (1u << ownerOf (r, e))) != 0) return { stHold, 0 };
            break;
        case 8:
            if (master) return { stUnavailable, 0 };
            if (engine.target (cx::lane (target, cx::kMute)) > 0.5f) return { stHold, 0 };
            break;
        case 10: if (recorder != nullptr && recorder->recording()) return { stTaking, 0 }; break;
        // (the hundred and forty-ninth build) a press with nothing going on shows its knob, as every other encoder does: PREVIOUS
        // and NEXT CUE always; TAKE CUE only while a take waits for its line; LIVE INPUT while it is open; MORPHS CUE lit amber
        // (a mode chosen). "encoder 3 on both en16s has no light at all"
        case 2: case 3: break;
        case 6: if (ses.takePending()) return { stArmed, 0 }; break;
        case 11:                                // LIVE INPUT: lit while the lane's notes in come through (FOLLOW: and they follow it)
            if (master) break;
            if (engine.liveInput (target) && (! engine.followMode() || engine.followLane() == target)) return { stLive, 0 };
            break;
        case 7: if (hands[(size_t) b].fineBy != 0) return { stFine, 0 }; break;
        case 4: if (ses.stackCue) return { stSelLeft, 0 }; break;
        default: break;
    }
    // the value the encoder turns (encoder 1 held: GLIDE, which it turns then)
    if (e == 0 && hands[(size_t) b].glide) return { stSelLeft, 0 };          // (GLIDE: amber, a mode chosen)
    if (e == 0 && leases[(size_t) r].ctl[0].down) return { stLevel, level (engine.target (cx::kGlide), 4, 40) };
    float v = 0.0f;
    if (ses.banks[(size_t) b].config)
    {
        const auto* sp = cellIn (pageNow[(size_t) b], ses.banks[(size_t) b].page, e);
        return sp == nullptr ? std::pair<int, int> { stOff, 0 } : std::pair<int, int> { stLevel, level (sp->value, 4, 40) };
    }
    if (target >= 0 && target < kLanes)
    {
        const auto& cc = leases[(size_t) r].ctl[(size_t) e];
        if (cc.down && e >= kInsMixEnc && e < kInsMixEnc + kSlots)          // held: its insert's MIX (none: nothing to show)
        {
            const int ctl = insMixCtl (target, e - kInsMixEnc);
            return ctl < 0 ? std::pair<int, int> { stUnavailable, 0 } : std::pair<int, int> { stLevel, level (engine.target (ctl), 4, 40) };
        }
        static constexpr int row4[4] = { cx::kSendB, cx::kEqLow, cx::kEqMid, cx::kEqHigh };
        const int ctl = cx::lane (target, e < kLaneKnobs ? e : row4[e - kLaneKnobs]);
        v = engine.target (ctl);
        if (engine.isGliding (ctl)) return { stGlide, level (v, 4, 40) };       // (the hundred and forty-eighth build: green while it travels)
    }
    else if (master)
    {
        if (e < kLanes) { const int ctl = cx::lane (Session::surfaceOrder()[(size_t) e], 10); v = engine.target (ctl); if (engine.isGliding (ctl)) return { stGlide, level (v, 4, 40) }; }
        else if (e == 11) v = engine.mixFader (Engine::kMixDub);
        else if (e == 12) v = engine.mixFader (Engine::kMixSpace);
        else if (e == 13) v = engine.mixFader (Engine::kMixBus);
        else v = engine.target (e == 14 ? cx::kGlide : cx::kTempo);
    }
    return { stLevel, level (v, 4, 40) };
}

bool Grid::feed (int r, bool all)
{
    auto& L = leases[(size_t) r];
    bool sentAny = false;
    gridcodec::Frame f;
    f.op = opFeedback; f.role = r; f.session = L.session;
    auto flush = [&]
    {
        if (f.length <= 1) return;
        L.hseq = (L.hseq + 1) & 16383;
        f.seq = L.hseq;
        sendFrame (L.endpoint, f);
        L.fedAt = now; sentAny = true;
        f.length = 1; f.payload[0] = 0;
    };
    int n = 0;
    f.length = 1;
    for (int e = 0; e < elements (r); ++e)
    {
        auto& c = L.ctl[(size_t) e];
        const auto w = want (r, e);
        if (! all && w.first == c.fedState && w.second == c.fedLevel) continue;
        c.fedState = w.first; c.fedLevel = w.second;
        f.payload[(size_t) f.length++] = (juce::uint8) e;
        f.payload[(size_t) f.length++] = (juce::uint8) w.first;
        f.payload[(size_t) f.length++] = (juce::uint8) juce::jlimit (0, 127, w.second);
        f.payload[0] = (juce::uint8) ++n;
        if (n == 33) { flush(); n = 0; }
    }
    flush();
    return sentAny;
}
} // namespace sf0
