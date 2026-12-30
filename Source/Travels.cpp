// (Mini-J) The stacks' travels (Travel.h) and the stacks TOGETHER: Session's part of both.
#include "Session.h"

namespace sf0
{
// ------------------------------------------------------------------------------------ what a stack reaches
juce::uint32 Session::reachOf (int ctl)
{
    if (ctl < 0 || ctl >= cx::kRet) return 0;
    const int c = ctl % cx::kPerLane;
    if (c < kSoundKnobs + 1) return MacroKnob::rSound;              // (its eight, and DECAY or GATE)
    if (c == kSoundKnobs + 1) return MacroKnob::rSteps;             // DENSITY
    if (c == kSoundKnobs + 2) return MacroKnob::rFilter;
    if (c == kSoundKnobs + 3) return MacroKnob::rLevel;
    if (c < cx::kEqLow || c == cx::kDry) return MacroKnob::rSends;
    if (c < cx::kIns) return MacroKnob::rEq;
    if (c < cx::kGen) return MacroKnob::rEffects;
    return MacroKnob::rSteps;
}

void Session::stackReach (int k, juce::uint32 reach)
{
    if (! isStack (k)) return;
    knobs[(size_t) k].reach = reach & MacroKnob::rAll;
    if (stacksTogether) { togetherApply(); applyMorph (0.0); }
    else motionLaws();                                      // (a wave on it goes by what it reaches now)
    touch(); if (onChange) onChange();
}

void Session::stackBetween (int k, juce::uint32 what)
{
    if (! isStack (k)) return;
    knobs[(size_t) k].between = what & (MacroKnob::gates | MacroKnob::stepLocks);
    touch(); if (onChange) onChange();
}

// ------------------------------------------------------------------------------------ travels
void Session::travelSet (int k, const Travel& t)
{
    if (! isStack (k)) return;
    auto& kn = knobs[(size_t) k];
    const Travel was = kn.travel;
    kn.travel = t; kn.travel.tidy();
    auto& run = runs[(size_t) k];
    if (! t.set) run = TravelRun();
    // (another way or another length under one that is going: it sets off again from where it is, so nothing jumps)
    else if (run.state == TravelRun::going && (was.mode != kn.travel.mode || was.curve != kn.travel.curve || was.from != kn.travel.from || was.to != kn.travel.to || was.bars != kn.travel.bars || was.length != kn.travel.length || was.seed != kn.travel.seed))
    {
        // (latched, it stays in the hand: the new journey begins behind it)
        const bool mine = run.own == TravelRun::manual; travelBegin (k);
        if (mine) { run.own = TravelRun::manual; run.caught = stackAt (k); run.frozen = 0.0; run.onPath = true; }
    }
    travelWatch();
    touch(); if (onChange) onChange();
}

void Session::travelBegin (int k)
{
    auto& run = runs[(size_t) k];
    const auto& t = knobs[(size_t) k].travel;
    run = TravelRun();
    run.state = TravelRun::going;
    run.stood = stackAt (k);
    run.starts = engine.starts();
    run.ref = run.last = t.bars ? engine.songPos() * 0.25 : engine.ranSeconds();
}

void Session::travelStart (int k)
{
    if (! isStack (k) || ! knobs[(size_t) k].travel.set || ! knobLive (k)) return;
    travelBegin (k); travelWatch();
    if (onChange) onChange();
}

void Session::travelStop (int k)
{
    if (k < 0 || k >= 16) return;
    auto& run = runs[(size_t) k];
    run.state = TravelRun::taken; run.byHand = false; run.own = TravelRun::itself; run.offset = 0.0; run.bent = false;
    travelWatch();
    if (onChange) onChange();
}

bool Session::travelTakes (int k) const
{
    if (! isStack (k) || ! knobs[(size_t) k].travel.set || ! knobLive (k) || stackCue || printRig) return false;
    const auto& run = runs[(size_t) k];
    return run.own != TravelRun::itself || run.state == TravelRun::going || run.state == TravelRun::done || (run.state == TravelRun::taken && run.byHand);
}

// Latched where it stands, to the last figure: nothing is moved, only whose it is. Or let go: back to its own path, over its own
// time (timeline), or on from here to where this leg was going (from here).
int Session::travelLatch (int k)
{
    if (! travelTakes (k)) return TravelRun::itself;
    auto& run = runs[(size_t) k]; const auto& t = knobs[(size_t) k].travel;
    const double at = stackAt (k);
    const bool mine = run.own == TravelRun::manual || run.state == TravelRun::taken;        // (a hand under TAKES IT has it already)
    if (! mine)
    {
        run.onPath = run.own == TravelRun::itself && run.offset == 0.0 && run.state == TravelRun::going;
        run.own = TravelRun::manual; run.caught = at; run.frozen = run.elapsed(); run.offset = 0.0;
    }
    else
    {
        if (run.state == TravelRun::done) { run.held = run.elapsed(); run.ref = run.last = t.bars ? engine.songPos() * 0.25 : engine.ranSeconds(); }
        const bool ended = t.mode == Travel::once && (t.fromHere ? run.frozen : run.elapsed()) >= t.length;
        run.state = TravelRun::going; run.byHand = false; run.offset = 0.0; run.own = TravelRun::itself;
        if (t.fromHere && ! ended)
        {
            double e = run.frozen; const double n = std::floor (e / t.length);
            const bool moved = at != run.caught || ! run.onPath;
            // (with next to nothing left of the leg, there would be a jump at the end of it: the leg after it, then)
            const bool brink = ((n + 1.0) * t.length - e) < t.least() * 0.25;
            if (moved && brink && t.mode != Travel::once) e = (n + 1.0) * t.length;
            run.held = e; run.ref = run.last;
            if (moved && brink && t.mode == Travel::once) { run.own = TravelRun::returning; run.held = t.length; run.homeFrom = at; run.homeAt = t.length; run.homeOver = t.backOver; run.bent = false; }
            else if (moved) { run.bent = true; run.bentAt = e; run.bentFrom = at; }
        }
        else
        {
            run.bent = false;
            if (t.fromHere) { run.held = t.length; run.ref = run.last; }
            const double e = run.elapsed();
            if (std::abs (run.path (t, e) - at) >= 1.0 / 262144.0) { run.own = TravelRun::returning; run.homeFrom = at; run.homeAt = e; run.homeOver = t.backOver; }
        }
        run.leg = std::floor (run.elapsed() / t.length);            // (no end that went by meanwhile is come to now)
    }
    travelWatch(); if (onChange) onChange();
    return run.own;
}

double Session::travelLeft (int k) const
{
    const auto& run = runs[(size_t) juce::jlimit (0, 15, k)]; const auto& t = knobs[(size_t) juce::jlimit (0, 15, k)].travel;
    if (run.state != TravelRun::going) return 0.0;
    if (run.own == TravelRun::returning) return std::max (0.0, run.homeAt + run.homeOver - run.elapsed());
    const double x = run.elapsed() / t.length;
    return t.mode == Travel::once ? std::max (0.0, 1.0 - x) * t.length : (1.0 - (x - std::floor (x))) * t.length;
}

void Session::travelsNew()
{
    handTrimsOff();
    for (auto& r : runs) r = TravelRun();
    const int at = moduleIndex();
    stacksTogether = at >= 0 && (bool) modules[(size_t) at].more.getProperty ("stacks_together", false);
    ground.clear();
    travelWatch();
}

void Session::travelWatch()
{
    bool any = false;
    for (int k = kMacroKnobs; k < 16; ++k) any = any || (isStack (k) && knobs[(size_t) k].travel.set && (knobs[(size_t) k].travel.on || runs[(size_t) k].state == TravelRun::going || (runs[(size_t) k].state == TravelRun::taken && runs[(size_t) k].byHand)));
    if (any && ! travelTimer.isTimerRunning()) travelTimer.startTimer (10);
    else if (! any && travelTimer.isTimerRunning()) travelTimer.stopTimer();
}

// Each stack's own clock, and the set brought to where each of them says. In the stacks' order, always.
//   Stopped, the song stands still and so does every travel; RUN, and it goes on from there.
//   A change of tempo changes how fast the bars come and not how many have been.
//   Others on the network (Link) hold the song to the shared bars, and a travel in bars with it; where the song is taken
//   somewhere else (a unit joining), the travel has come as far as it had.
void Session::travelTick()
{
    static const bool stands = juce::SystemStats::getEnvironmentVariable ("MINIJ_STILL", "").isNotEmpty();     // (box/pi/diagnose: the same module with its stacks standing)
    if (stands || printRig || stackCue) return;
    const bool running = engine.isRunning();
    const int starts = engine.starts();
    for (int k = kMacroKnobs; k < 16; ++k)
    {
        if (! isStack (k)) continue;
        auto& kn = knobs[(size_t) k];
        const auto& t = kn.travel;
        if (! t.set) continue;
        auto& run = runs[(size_t) k];
        const double now = t.bars ? engine.songPos() * 0.25 : engine.ranSeconds();
        if (run.starts != starts)
        {
            // the clock has set off since. (A travel the hand took goes on from the hand's place.)
            if (t.on && run.own == TravelRun::itself && (run.state == TravelRun::idle || run.state == TravelRun::taken) && knobLive (k)) travelBegin (k);
            else run.held += std::max (0.0, run.last - run.ref);
            run.starts = starts;
            if (t.bars) run.ref = run.last = now > 0.0 && now < 0.5 ? 0.0 : now;     // (from the first beat, whenever this looked)
            else run.ref = run.last;
        }
        if (run.state != TravelRun::going && ! (run.state == TravelRun::taken && run.byHand)) continue;
        if (t.bars && (now < run.last - 1.0e-9 || now > run.last + 1.01)) { run.held += run.last - run.ref; run.ref = now; }
        run.last = now;
        if (! running) continue;

        // its clock has come so far: from here on, what is done with that. In a hand, nothing.
        const double e = run.elapsed(), x = e / t.length, leg = std::floor (x);
        if (run.own == TravelRun::manual || run.state == TravelRun::taken) { run.leg = leg; continue; }
        if (run.own == TravelRun::returning)
        {
            // (a loop that jumped back meanwhile: on from what is heard, in the time that is left)
            if (t.mode == Travel::loop && leg > run.leg) { run.homeOver = std::max (0.0, run.homeAt + run.homeOver - e); run.homeFrom = stackAt (k); run.homeAt = e; }
            run.leg = leg;
            const double u = run.homeOver > 1.0e-9 ? (e - run.homeAt) / run.homeOver : 1.0, there = run.path (t, e);
            const double p = u >= 1.0 ? there : run.homeFrom + Travel::shaped (Travel::smooth, u) * (there - run.homeFrom);
            if (u >= 1.0 || std::abs (p - stackAt (k)) >= 1.0 / 262144.0) travelTo (k, p);
            if (u >= 1.0) { run.own = TravelRun::itself; if (t.mode == Travel::once && x >= 1.0) run.state = TravelRun::done; if (onChange) onChange(); travelWatch(); }
            continue;
        }
        double plus = run.offset;
        if (t.hand == Travel::back && plus != 0.0)
        {
            const double u = (e - run.handAt) / t.backOver;
            plus *= 1.0 - Travel::shaped (Travel::smooth, u);
            if (u >= 1.0) { run.offset = 0.0; plus = 0.0; }
        }
        // the end of a leg is come to, however far past it the song is by now: a snapshot at the end of a swing is arrived at
        if (leg > run.leg && (t.mode == Travel::pendulum || t.mode == Travel::loop))
        {
            auto end = [&] (double n) { return t.mode == Travel::loop || std::fmod (n, 2.0) < 0.5 ? t.to : t.from < 0.0 ? run.stood : t.from; };
            if (leg - run.leg > 1.5) travelTo (k, end (leg - 2.0) + plus);
            travelTo (k, end (leg - 1.0) + plus);
        }
        if (run.bent && leg > std::floor (run.bentAt / t.length)) run.bent = false;
        run.leg = leg;
        const bool over = t.mode == Travel::once && x >= 1.0;
        const double p = juce::jlimit (0.0, 1.0, run.path (t, e) + plus);
        // (so little that no figure of the sound would change by it: it waits until there is more. Nothing is lost: the place is
        // worked out whole each time.)
        if (over || std::abs (p - stackAt (k)) >= 1.0 / 262144.0) travelTo (k, p);
        if (over && (t.hand != Travel::back || run.offset == 0.0)) { run.state = TravelRun::done; if (onChange) onChange(); travelWatch(); }
    }
}

void Session::travelTo (int k, double p)
{
    p = juce::jlimit (0.0, 1.0, p);
    if (p == stackAt (k)) return;
    byTravel = true;
    stackTo (k, p);
    byTravel = false;
}

// ------------------------------------------------------------------------------------ what the hands have added
static const char* const kHandCfgIds[Session::kHandCfgs] = { "sp_cutoff", "sp_res", "sp_envamt" };
const char* Session::handCfgId (int d) { return isHandCfg (d) ? kHandCfgIds[(d - kHandCfg) % kHandCfgs] : ""; }

// The eleven, by what they are and never by where a knob happens to be: the lane's own three, then six that each instrument has
// its own of, then its two sends.
int Session::handDest (int l, int p) const
{
    if (l < 0 || l >= kLanes || p < 0 || p >= hand::kParams) return -1;
    if (p < 3) return cx::lane (l, kSoundKnobs + p);
    if (p >= 9) return cx::lane (l, p == 9 ? cx::kSendA : cx::kSendB);
    static constexpr const char* ids[6][3] = { { "sy_cutoff", "sp_cutoff", "fg_tone" }, { "sy_res", "sp_res", "fg_body" }, { "sy_envamt", "sp_envamt", "fg_impact" },
                                               { "sy_shape", "sp_pos", "fg_char" }, { "sy_drive", "sp_drive", "fg_drive" }, { "sy_tune", "sp_tune", "fg_tune" } };
    const auto* first = engine.laneKnob (l, 0).param;
    if (first == nullptr) return -1;
    const int is = std::strncmp (first, "sy_", 3) == 0 ? 0 : std::strncmp (first, "sp_", 3) == 0 ? 1 : std::strncmp (first, "fg_", 3) == 0 ? 2 : -1;
    if (is < 0) return -1;
    for (int k = 0; k < kSoundKnobs; ++k) if (const auto* id = engine.laneKnob (l, k).param; id != nullptr && std::strcmp (id, ids[p - 3][is]) == 0) return cx::lane (l, k);
    return is == 1 && p < 3 + kHandCfgs ? kHandCfg + l * kHandCfgs + p - 3 : -1;
}

int Session::handCell (int l, int e) const
{
    if (l < 0 || l >= kLanes || e < 0 || e >= hand::kCells) return -1;
    if (e < hand::kParams) return handDest (l, e);
    if (e == 11) return cx::lane (l, kLaneKnobs - 1);
    if (e >= 13) return cx::lane (l, e == 13 ? cx::kEqLow : e == 14 ? cx::kEqMid : cx::kEqHigh);
    for (int k = 0; k < kSoundKnobs; ++k)
        if (const auto* id = engine.laneKnob (l, k).param; id != nullptr) for (const char* x : { "sy_decay", "sp_size", "fg_ground" }) if (std::strcmp (id, x) == 0) return cx::lane (l, k);
    return -1;
}

juce::String Session::handCellSays (int l, int e) const
{
    return e < 0 || e >= hand::kCells ? juce::String() : e < hand::kParams ? juce::String (hand::label (e)) : e == 13 ? "EQ LOW" : e == 14 ? "EQ MID" : e == 15 ? "EQ HIGH" : handLabel (handCell (l, e));
}

double Session::handUnder (int d) const
{
    if (d >= 0 && d < cx::kCount) return fineOf (d) + (double) offset[(size_t) d];
    if (! isHandCfg (d)) return 0.0;
    const auto t = handCfgOf (d); int expect = -1; const int param = engine.cfgParam (t, handCfgId (d), expect), place = Engine::cfgPlace (t);
    double v = std::max (0.0f, engine.cfgGet (t, handCfgId (d)));
    for (const auto& r : cfgRowsSent) if (r.place == place && r.param == param && r.expect != kHandRow) v += (double) r.shape.push (r.amt, r.knob >= 0 ? engine.target (cx::kSnap + r.knob) : r.fixed);
    return v;
}

float Session::handAt (int d) const         { return d >= 0 && d < cx::kCount ? engine.target (d) : isHandCfg (d) ? (float) juce::jlimit (0.0, 1.0, handUnder (d) + handTrim (d)) : 0.0f; }
float Session::handShown (int d) const      { return d >= 0 && d < cx::kCount ? engine.shown (d) : handAt (d); }
bool Session::handBipolar (int d) const     { return isHandCfg (d) ? (d - kHandCfg) % kHandCfgs == 2 : d >= 0 && d < cx::kCount && engine.control (d).kind == Kind::Bipolar; }
juce::String Session::handLabel (int d) const
{
    static const char* const its[kHandCfgs] = { "CUTOFF", "RESONANCE", "ENV AMOUNT" };
    return isHandCfg (d) ? juce::String (its[(d - kHandCfg) % kHandCfgs]) : d >= 0 && d < cx::kCount ? engine.control (d).label : juce::String();
}
float Session::handHome (int d) const
{
    if (d >= 0 && d < cx::kCount) return engine.control (d).def;
    return isHandCfg (d) ? engine.cfgHome (handCfgOf (d), handCfgId (d)) : 0.0f;
}
void Session::handSet (int d, float v)
{
    v = juce::jlimit (0.0f, 1.0f, v);
    if (d >= 0 && d < cx::kCount) { userSet (d, v); return; }
    if (! isHandCfg (d)) return;
    // (as userSet does it: less what the macros are adding, so that where it was put is where it is)
    const auto t = handCfgOf (d);
    const double macros = handUnder (d) - std::max (0.0f, engine.cfgGet (t, handCfgId (d))) + (learning >= 0 ? handTrim (d) : 0.0);       // (while a macro is taught, what was added stays apart: setupByHand)
    setupByHand (t, handCfgId (d), (float) juce::jlimit (0.0, 1.0, (double) v - macros));
    touch();
}

// (the name first where it was last, and the same words are nearly always the same place in memory: with a stack travelling this is
// asked a hundred times a second)
int Session::trimPlace (const Trim& t) const
{
    if (t.cfg >= 0) { const auto* id = engine.laneKnob (t.lane, 0).param; return id != nullptr && std::strncmp (id, "sp_", 3) == 0 ? kHandCfg + t.lane * kHandCfgs + t.cfg : -1; }
    if (t.id == nullptr) return cx::lane (t.lane, t.k);
    if (engine.laneKnob (t.lane, t.k).param == t.id) return cx::lane (t.lane, t.k);
    for (int k = 0; k < kSoundKnobs; ++k) if (const auto* id = engine.laneKnob (t.lane, k).param; id != nullptr && std::strcmp (id, t.id) == 0) return cx::lane (t.lane, k);
    return -1;
}

int Session::trimOf (int d) const
{
    if (d >= 0) for (int n = 0; n < trims; ++n) if (trimPlace (trim[(size_t) n]) == d) return n;
    return -1;
}

double Session::handTrim (int d) const     { const int n = trimOf (d); return n >= 0 ? trim[(size_t) n].by : 0.0; }
bool Session::handTrimEases (int d) const  { const int n = trimOf (d); return n >= 0 && trim[(size_t) n].eases; }

void Session::trimDrop (int n)
{
    const bool pushed = trim[(size_t) n].cfg >= 0;
    if (const int i = trim[(size_t) n].at; i >= 0 && i < cx::kCount) trimNow[(size_t) i] = 0.0f;
    trim[(size_t) n] = trim[(size_t) --trims]; trim[(size_t) trims] = Trim();
    if (pushed) cfgLaws();
    trimWatch();
}

void Session::handTrimsOff() { while (trims > 0) trimDrop (trims - 1); }

void Session::trimsPlace()
{
    for (int n = 0; n < trims; ++n) if (const int i = trim[(size_t) n].at; i >= 0 && i < cx::kCount) trimNow[(size_t) i] = 0.0f;
    for (int n = 0; n < trims; ++n)
    {
        auto& t = trim[(size_t) n];
        t.at = trimPlace (t);
        if (t.at >= cx::kCount) continue;                   // (a push: cfgLaws)
        if (t.at >= 0 && ! reaches (engine, t.at)) t.at = -1;
        if (t.at >= 0) trimNow[(size_t) t.at] = (float) t.by;
    }
}

// Turned from where it is to be (not from where a swing or a step has it this moment). At an end, further out is nothing: no turn is
// stored up that would have to be turned back. Inward, it moves at once, however far past the end what is under it has gone.
void Session::handTurn (int d, float by)
{
    if (d < 0 || d >= kHandEnd || by == 0.0f) return;
    const bool cfg = isHandCfg (d);
    const auto put = [&] { handSet (d, handAt (d) + by); };
    if (learning >= 0 || (! cfg && (! reaches (engine, d) || d >= cx::kRet || lockTeaches (d)))) { put(); return; }
    int n = trimOf (d);
    if (n < 0)
    {
        if (trims >= kTrimsMost) { put(); return; }
        Trim t; t.at = d;
        if (cfg) { t.lane = handCfgOf (d).lane; t.cfg = (d - kHandCfg) % kHandCfgs; t.id = handCfgId (d); if (trimPlace (t) != d) return; }
        else
        {
            t.lane = d / cx::kPerLane; t.k = d % cx::kPerLane;
            if (t.k < kSoundKnobs) { t.id = engine.laneKnob (t.lane, t.k).param; if (t.id == nullptr) { put(); return; } }
        }
        n = trims++; trim[(size_t) n] = t;
    }
    auto& t = trim[(size_t) n];
    t.eases = false;
    const double under = handUnder (d), at = juce::jlimit (0.0, 1.0, under + t.by), to = juce::jlimit (0.0, 1.0, at + (double) by);
    if (to != at) t.by = to - under;
    if (std::abs (t.by) < 1.0e-6) trimDrop (n);
    else { trimsPlace(); trimWatch(); }
    if (cfg) { cfgLaws(); return; }
    const float v = lands (d);
    if (v != engine.target (d)) engine.set (d, v, engine.control (d).glides ? glideBeats() : 0.0);
}

void Session::handTrimBack (int d)
{
    const int n = trimOf (d);
    if (n < 0 || trim[(size_t) n].eases) return;
    auto& t = trim[(size_t) n];
    t.eases = true; t.from = t.by; t.since = trimClock();
    trimWatch();
}

// What eases back is what was added, and not the knob: whatever moves under it meanwhile is in it all the way.
void Session::trimTick()
{
    const double now = trimClock();
    bool moved = false, pushed = false;
    for (int n = trims; --n >= 0;)
    {
        auto& t = trim[(size_t) n];
        if (trimPlace (t) != t.at) moved = true;            // (another instrument came in, or this one back)
        if (! t.eases) continue;
        const double u = (now - t.since) / kTrimBackMs;
        const int i = t.at; const bool ctl = i >= 0 && i < cx::kCount;
        if (u >= 1.0) trimDrop (n);
        else { pushed = pushed || t.cfg >= 0; t.by = t.from * (1.0 - Travel::shaped (Travel::smooth, std::max (0.0, u))); if (ctl) trimNow[(size_t) i] = (float) t.by; }
        if (ctl && ! moved) if (const float v = lands (i); v != engine.target (i)) engine.set (i, v, 0.0);
    }
    if (moved) applyMorph (0.0);
    else if (pushed) cfgLaws();
    trimWatch();
}

void Session::trimWatch()
{
    bool any = false, eases = false;
    for (int n = 0; n < trims; ++n) { eases = eases || trim[(size_t) n].eases; any = any || trim[(size_t) n].id != nullptr; }
    const int ms = eases ? 10 : any ? 50 : 0;
    if (ms == 0) trimTimer.stopTimer();
    else if (! trimTimer.isTimerRunning() || trimTimer.getTimerInterval() != ms) trimTimer.startTimer (ms);
}

// ------------------------------------------------------------------------------------ the stacks together
void Session::setStacksTogether (bool on)
{
    modulesReady();
    if (on == stacksTogether) return;
    // (each comes home first, the way it always has: what they stand on then is the ground)
    for (int k = kMacroKnobs; k < 16; ++k) if (isStack (k)) { travelStop (k); if (stackAt (k) > 0.0) stackTo (k, 0.0); }
    stacksTogether = on; ground.clear();
    auto& m = modules[(size_t) moduleIndex()];
    juce::DynamicObject::Ptr o = new juce::DynamicObject();
    if (auto* was = m.more.getDynamicObject()) for (auto& p : was->getProperties()) o->setProperty (p.name, p.value);
    if (on) o->setProperty ("stacks_together", true); else o->removeProperty ("stacks_together");
    m.more = juce::var (o.get());
    touch(); if (onChange) onChange();
}

int Session::ownerOf (int l, juce::uint32 what) const
{
    for (int k = kMacroKnobs; k < 16; ++k)
    {
        const auto& kn = knobs[(size_t) k];
        if (! isStack (k) || (kn.reach & what) == 0) continue;
        for (size_t i = 0; i < kn.snaps.size(); ++i)
            if ((kn.keysAt (i) >> l & 1u) != 0 && findSnap (kn.snaps[i]) != nullptr
                && (what != MacroKnob::rSteps || kn.notesAt (i)) && (what != MacroKnob::rInstrument || kn.blendAt (i))) return k;
    }
    return -1;
}

// What anything but a stack has done to a knob since the last look (a hand, a recall) is done to the ground.
void Session::togetherGround()
{
    if (ground.size() != base.size())
    {
        ground.resize (base.size()); groundSaid.resize (base.size());
        for (size_t i = 0; i < base.size(); ++i) ground[i] = groundSaid[i] = fineOf ((int) i);
        return;
    }
    for (int i = 0; i < kMorphEnd; ++i)
        if (const double now = fineOf (i); now != groundSaid[(size_t) i]) { ground[(size_t) i] += now - groundSaid[(size_t) i]; groundSaid[(size_t) i] = now; }
}

// Every sound knob from the ground and where the stacks stand, and from nothing else: not from how they came there.
void Session::togetherApply()
{
    togetherGround();
    struct Way { const MacroKnob* kn; std::vector<Held> h; std::vector<Scope> sc; int up = 0; double part = 0.0; };
    std::vector<Way> ways;
    for (int k = kMacroKnobs; k < 16; ++k)
    {
        if (! isStack (k)) continue;
        const double v = stackAt (k);
        if (v <= 0.0) continue;
        Way w { &knobs[(size_t) k], held (k), {}, 0, 0.0 };
        const int n = (int) w.h.size();
        if (n == 0) continue;
        for (auto& it : w.h) w.sc.push_back (scopeOf (it.lanes));
        const double x = v * n; w.up = juce::jlimit (0, n - 1, (int) std::ceil (x - 1.0e-9) - 1); w.part = juce::jlimit (0.0, 1.0, x - w.up);
        if (w.part > 1.0 - 1.0e-9) w.part = 1.0;
        ways.push_back (std::move (w));
    }
    for (int i = 0; i < kMorphEnd; ++i)
    {
        if (! engine.control (i).morph) continue;
        const double g = ground[(size_t) i];
        const auto of = reachOf (i);
        double sum = 0.0; int from = 0;
        for (auto& w : ways)
        {
            if ((of != 0 && (w.kn->reach & of) == 0) || w.kn->spares (i)) continue;
            // (a snapshot that does not take it leaves it as the one below has it)
            auto has = [&] (int j) { for (; j >= 0; --j) if (const auto& s = *w.h[(size_t) j].s; i < (int) s.values.size() && s.values[(size_t) i] >= 0.0f && takesControl (w.sc[(size_t) j], i)) return (double) s.values[(size_t) i]; return g; };
            const double a = has (w.up - 1), b = has (w.up);
            sum += a + (b - a) * w.part - g; ++from;
        }
        const double v = from == 0 ? g : juce::jlimit (0.0, 1.0, g + sum);
        if (v != groundSaid[(size_t) i]) baseTo (i, v);
        groundSaid[(size_t) i] = fineOf (i);
    }
}
}
