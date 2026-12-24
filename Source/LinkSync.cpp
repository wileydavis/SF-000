#include "LinkSync.h"
#include <ableton/LinkAudio.hpp>

namespace sf0
{
namespace
{
    constexpr double kBar = 4.0;                        // Link's quantum: what everyone's bars are lined up by
    constexpr double kLaunchMs = 80.0;                  // PLAY is said to take place this much after it is heard here, so that the others hear of it before the bar
    constexpr int kMost = 2 * 2048;
}
struct LinkSync::Impl
{
    Impl (double bpm, const juce::String& name) : link (bpm, name.toStdString()), sink (link, "Mix", (size_t) kMost) {}
    ableton::LinkAudio link;
    ableton::LinkAudioSink sink;
    std::optional<ableton::LinkAudio::SessionState> now;       // this buffer's (the audio thread's)
};

LinkSync::LinkSync (Engine& e, bool keepsTempo, const juce::String& name) : im (std::make_unique<Impl> (e.tempo(), name)), eng (e), keeps (keepsTempo)
{
    im->link.enableStartStopSync (true);
    im->link.enableLinkAudio (true);
    eng.setLead (this);
    startTimer (500);
}
LinkSync::~LinkSync()                   { stopTimer(); eng.setLead (nullptr); im->link.enable (false); }
void LinkSync::setOn (bool on)          { im->link.enable (on); freshAt = juce::Time::getMillisecondCounter(); }
bool LinkSync::isOn() const             { return im->link.isEnabled(); }
int LinkSync::others() const            { return im->link.isEnabled() ? (int) im->link.numPeers() : 0; }
double LinkSync::tempo() const          { return im->link.captureAppSessionState().tempo(); }

// Of two that meet, the one that has been on Link the longer keeps its place in the bar, and the other moves to it. One that
// stands still has no place worth keeping: it starts afresh every few seconds, so that it is always it that moves.
void LinkSync::timerCallback()
{
    const auto t = juce::Time::getMillisecondCounter();
    if (! isOn() || withOthers() || playing.load()) { freshAt = t; return; }
    if (t - freshAt > 10000) { im->link.enable (false); im->link.enable (true); freshAt = t; }
}

Engine::Lead::Told LinkSync::block (const Now& w) noexcept
{
    Told told; told.run = w.running;
    playing.store (w.running, std::memory_order_relaxed);
    soundOk = false;
    auto& link = im->link;
    const bool there = link.isEnabled() && link.numPeers() > 0;
    if (! link.isEnabled()) { were = false; mine = w.running; im->now.reset(); return told; }

    const double apart = (double) link.clock().micros().count() - w.nowMs * 1000.0;
    if (! mapped || std::abs (apart - map) > 3000.0) { map = apart; mapped = true; } else map += 0.02 * (apart - map);
    auto at = [this] (double ms) { return std::chrono::microseconds ((juce::int64) std::llround (ms * 1000.0 + map)); };

    auto st = link.captureAudioSessionState();
    bool changed = false;
    if (! there)
    {
        // alone: Link is kept where the rig is, for whoever comes
        if (w.nowMs - saidAt > 100.0 || w.nowMs < saidAt || w.running != mine)
        {
            saidAt = w.nowMs;
            if (std::abs (st.tempo() - w.bpm) > 0.005) { st.setTempo (w.bpm, at (w.fromMs)); changed = true; }
            if (w.running && ! w.starting)
            {
                double d = std::fmod (st.phaseAtTime (at (w.fromMs), kBar) - w.ppq, kBar); if (d < 0.0) d += kBar;
                if (std::min (d, kBar - d) > 0.002) { st.requestBeatAtTime (w.ppq, at (w.fromMs), kBar); changed = true; }
            }
            if (st.isPlaying() != w.running) { st.setIsPlaying (w.running, at (w.fromMs)); changed = true; }
        }
        were = false; mine = w.running;
        if (changed) link.commitAudioSessionState (st);
        soundBeat = st.beatAtTime (at (w.soundMs), kBar); soundOk = true; im->now.emplace (st);
        return told;
    }

    if (! were) { were = true; settleUntil = w.nowMs + 1000.0; toldBpm = -1.0; aligned = false; mine = w.running; }
    const bool theirs = st.isPlaying();
    // the tempo: the session's, unless it was changed here
    double bpm = st.tempo();
    const bool here = toldBpm > 0.0 && std::abs (w.bpm - toldBpm) > 0.02;
    if (here && (! keeps || ! theirs)) { bpm = w.bpm; st.setTempo (bpm, at (w.fromMs)); changed = true; }
    toldBpm = tempoFor (tempoToValue (bpm));
    if (std::abs (toldBpm - w.bpm) > 0.005) { told.setsTempo = true; told.tempo = bpm; }

    // the transport. A bar everyone shares: the first at or after the time PLAY was said for
    auto launch = [&] (std::chrono::microseconds t) { off = -std::ceil (st.beatAtTime (t, kBar) / kBar - 1.0e-6) * kBar; aligned = true; };
    bool run = w.running;
    if (w.nowMs < settleUntil) seen = theirs;          // (just met: what the others are doing is not something they just did)
    if (theirs != seen)
    {
        seen = theirs;
        if (run != theirs) { run = theirs; if (run) launch (st.timeForIsPlaying()); }
    }
    else if (w.running != mine)
    {
        const auto t = at (w.toMs + kLaunchMs);
        if (w.running) launch (t);
        if (w.running != theirs) { st.setIsPlaying (w.running, t); seen = w.running; changed = true; }
    }
    mine = run;
    if (changed) link.commitAudioSessionState (st);

    const double from = st.beatAtTime (at (w.fromMs), kBar), end = st.beatAtTime (at (w.toMs), kBar);
    // playing when the others came, or the shared song moved under it: the nearest place that is the same place in the bar
    if (run && (! aligned || (w.running && ! w.starting && std::abs (from + off - w.ppq) > 0.3))) { off = std::round ((w.ppq - from) / kBar) * kBar; aligned = true; }
    if (! run) aligned = false;
    told.on = true; told.run = run; told.from = from + off; told.end = end + off; told.bpm = bpm;
    soundBeat = st.beatAtTime (at (w.soundMs), kBar); soundOk = true; im->now.emplace (st);
    return told;
}

void LinkSync::sound (const float* left, const float* right, int n, double rate) noexcept
{
    if (! soundOk || ! im->now || 2 * n > kMost) return;
    // (its place runs on evenly from buffer to buffer, and is put right once it is a thousandth of a beat out: a packet is cut
    // short wherever the place jumps)
    if (std::abs (soundBeat - soundNext) < 0.001) soundBeat = soundNext;
    soundNext = soundBeat + (double) n / rate * im->now->tempo() / 60.0;
    ableton::LinkAudioSink::BufferHandle h (im->sink);
    if (! h || h.maxNumSamples < (size_t) (2 * n)) return;          // (no one is listening)
    auto s16 = [] (float v) { return (juce::int16) juce::roundToInt (juce::jlimit (-1.0f, 1.0f, v) * 32767.0f); };
    for (int i = 0; i < n; ++i) { h.samples[2 * i] = s16 (left[i]); h.samples[2 * i + 1] = s16 (right[i]); }
    h.commit (*im->now, soundBeat, kBar, (size_t) n, 2, (uint32_t) std::llround (rate));
}
}
