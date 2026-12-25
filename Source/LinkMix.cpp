#include "LinkMix.h"
#include "LinkSync.h"
#include "LinkThread.h"

namespace sf0
{
namespace
{
    constexpr double kBar = 4.0;
    using Info = ableton::LinkAudioSource::BufferHandle::Info;
}
struct LinkMix::Impl
{
    explicit Impl (const juce::String& name) : link (LinkSync::nobodysTempo(), name.toStdString()) {}
    ableton::LinkAudio link;
    std::atomic<bool> changed { true };
    struct Seat
    {
        std::unique_ptr<ableton::LinkAudioSource> source; ableton::ChannelId id; juce::String key;
        // where the sound last taken in begins: its first frame's number in the ring, and its place in the song. One writer,
        // one reader, which reads again if it was being written.
        std::atomic<juce::uint32> seq { 0 }; juce::int64 frame = 0; Info info {}; bool any = false;
        // the network's thread's own
        double nextBeat = 0.0; bool going = false;
        juce::int64 heardTo = -1; juce::uint32 askedAt = 0;      // (message thread)
    };
    std::array<Seat, kSlots> seats;
};

LinkMix::LinkMix (const juce::String& name) : im (std::make_unique<Impl> (name))
{
    for (auto& s : strips) s = std::make_unique<Strip>();
    // reading between the samples: a windowed sinc, 256 places between each two
    sinc.resize ((size_t) (kTaps * (kPhases + 1)));
    for (int p = 0; p <= kPhases; ++p)
    {
        double sum = 0.0; std::array<double, kTaps> h {};
        for (int t = 0; t < kTaps; ++t)
        {
            const double x = (double) (t - kTaps / 2 + 1) - (double) p / kPhases, w = std::cos (juce::MathConstants<double>::pi * x / (kTaps + 1));
            h[(size_t) t] = (std::abs (x) < 1.0e-9 ? 1.0 : std::sin (juce::MathConstants<double>::pi * x) / (juce::MathConstants<double>::pi * x)) * w * w;
            sum += h[(size_t) t];
        }
        for (int t = 0; t < kTaps; ++t) sinc[(size_t) (p * kTaps + t)] = (float) (h[(size_t) t] / sum);
    }
    prepare (48000.0, 2048);
    im->link.enableStartStopSync (true); im->link.enableLinkAudio (true);
    im->link.setChannelsChangedCallback ([this] { im->changed = true; });
    raiseLinkThread (im->link);
    im->link.enable (true);
    startTimer (250);
}
LinkMix::~LinkMix() { stopTimer(); for (auto& s : im->seats) s.source = nullptr; im->link.enable (false); }
int LinkMix::most() const { int n = 0; for (int s = 0; s < kSlots; ++s) if (there (s)) n = s + 1; return n; }
int LinkMix::others() const { return (int) im->link.numPeers(); }

void LinkMix::run (bool on)
{
    auto st = im->link.captureAppSessionState();
    st.setIsPlaying (on, im->link.clock().micros() + std::chrono::milliseconds (80));
    im->link.commitAppSessionState (st);
}

void LinkMix::listen (int s)
{
    auto& seat = im->seats[(size_t) s]; auto* st = strips[(size_t) s].get(); const auto id = seat.id;
    seat.source = nullptr; seat.going = false; seat.askedAt = juce::Time::getMillisecondCounter();
    seat.source = std::make_unique<ableton::LinkAudioSource> (im->link, id, [st, seatp = &seat] (ableton::LinkAudioSource::BufferHandle h)
    {
        auto& q = *seatp; const auto& i = h.info;
        if (i.numFrames == 0 || i.numChannels == 0 || i.sampleRate == 0 || i.numFrames > 4096) return;
        juce::int64 w = st->written.load (std::memory_order_relaxed);
        const double perFrame = i.tempo / 60.0 / (double) i.sampleRate;
        auto put = [&] (float a, float b) { const auto k = (size_t) (w++ & (kRing - 1)); st->l[k] = a; st->r[k] = b; };
        // a piece lost on the way: as much silence, so that what comes after stays where it belongs
        if (q.going) if (const double gone = (i.sessionBeatTime - q.nextBeat) / perFrame; gone > 24.0 && gone < 4800.0) for (int k = 0; k < (int) std::lround (gone); ++k) put (0.0f, 0.0f);
        q.nextBeat = i.sessionBeatTime + (double) i.numFrames * perFrame; q.going = true;
        const auto first = w;
        for (size_t k = 0; k < i.numFrames; ++k) { const float a = (float) h.samples[k * i.numChannels] / 32768.0f; put (a, i.numChannels > 1 ? (float) h.samples[k * i.numChannels + 1] / 32768.0f : a); }
        q.seq.fetch_add (1, std::memory_order_acq_rel);
        q.frame = first; q.info = i; q.any = true;
        q.seq.fetch_add (1, std::memory_order_release);
        st->written.store (w, std::memory_order_release);
    });
}

void LinkMix::setTempo (double bpm)
{
    auto st = im->link.captureAppSessionState();
    st.setTempo (juce::jlimit (60.0, 200.0, bpm), im->link.clock().micros());
    im->link.commitAppSessionState (st);
}

// Who has come and who has gone. One that comes again (the same name) is given the place it had.
void LinkMix::timerCallback()
{
    const auto t = juce::Time::getMillisecondCounter();
    if (im->link.numPeers() > 0) freshAt = t;               // (alone, it starts afresh every few seconds: it is never the one the others move to. LinkSync.cpp)
    else if (t - freshAt > 3000) { im->link.enable (false); im->link.enable (true); freshAt = t; }
    if (const float h = hold.load(); h != holdSaid) { if (holdSaid != 0.0f && onSay) onSay ("holding everyone back " + juce::String (h, 0) + " ms now"); holdSaid = h; }
    // One that should be heard and is not: asked for again. (Link itself asks only every five seconds, and a sender that did not
    // yet know who was asking, or a request lost on the way, is that long a silence.)
    for (int s = 0; s < kSlots; ++s)
    {
        auto& seat = im->seats[(size_t) s]; if (seat.source == nullptr) continue;
        if (const auto w = strips[(size_t) s]->written.load(); w != seat.heardTo) { seat.heardTo = w; seat.askedAt = t; }
        else if (t - seat.askedAt > 700) listen (s);
    }
    if (! im->changed.exchange (false)) return;
    const auto ch = im->link.channels();
    for (int s = 0; s < kSlots; ++s)
    {
        auto& seat = im->seats[(size_t) s];
        bool still = false; for (auto& c : ch) still = still || (seat.source != nullptr && c.id == seat.id);
        if (seat.source != nullptr && ! still) { seat.source = nullptr; strips[(size_t) s]->there = false; if (onSay) onSay (strips[(size_t) s]->name + " has gone"); }
    }
    for (auto& c : ch)
    {
        bool have = false; for (auto& seat : im->seats) have = have || (seat.source != nullptr && seat.id == c.id);
        if (have) continue;
        const juce::String who (juce::String::fromUTF8 (c.peerName.c_str())), key = who + "/" + juce::String::fromUTF8 (c.name.c_str());
        int at = -1;
        for (int s = 0; s < kSlots && at < 0; ++s) if (im->seats[(size_t) s].source == nullptr && im->seats[(size_t) s].key == key) at = s;
        for (int s = 0; s < kSlots && at < 0; ++s) if (im->seats[(size_t) s].source == nullptr && im->seats[(size_t) s].key.isEmpty()) at = s;
        for (int s = 0; s < kSlots && at < 0; ++s) if (im->seats[(size_t) s].source == nullptr) at = s;
        if (at < 0) { if (onSay) onSay ("no place left for " + who); continue; }
        auto& seat = im->seats[(size_t) at]; auto* st = strips[(size_t) at].get();
        if (seat.key != key) { for (int k = 0; k < kKnobs; ++k) if (k != level) st->knob[(size_t) k] = neutral (k); st->muteWant = false; }
        seat.key = key; seat.id = c.id; st->name = who;
        listen (at);
        st->there = true;
        if (onSay) onSay (who + " is on channel " + juce::String (at + 1));
    }
}

// ==================================================================================== the sound
void LinkMix::prepare (double rate, int mostN)
{
    sr = rate; const auto n = (size_t) juce::jmax (2048, mostN);
    for (auto* b : { &bufL, &bufR, &sendL, &sendR }) b->assign (n, 0.0f);
    echoL.assign ((size_t) (sr * 3.0), 0.0f); echoR = echoL; echoAt = 0; echoLen = 0.0;
    lookL.assign (kLook, 0.0f); lookR = lookL; need.assign (kLook, 1.0f); held.assign (kLook, 1.0f); boxSum = kLook; rel = 1.0f; lookAt = 0;
    for (auto& s : strips) { s->on = false; s->gain = 0.0f; }
    wallOk = false;
}
void LinkMix::audioDeviceAboutToStart (juce::AudioIODevice* d)
{
    prepare (d->getCurrentSampleRate(), d->getCurrentBufferSizeSamples());
    devMs = d->getCurrentBufferSizeSamples() * 1000.0 / sr; outMs = d->getOutputLatencyInSamples() * 1000.0 / sr;
}
void LinkMix::audioDeviceIOCallbackWithContext (const float* const*, int, float* const* out, int numOut, int n, const juce::AudioIODeviceCallbackContext&)
{
    const double now = juce::Time::getMillisecondCounterHiRes(), dur = n * 1000.0 / sr;
    // when this buffer is, evenly, however unevenly the device calls
    if (! wallOk || std::abs (now - wallMs) > 30.0) { wallMs = now; wallOk = true; } else wallMs += 0.05 * (now - wallMs);
    for (int done = 0; done < n;)
    {
        const int k = juce::jmin (n - done, (int) bufL.size());
        float* l = numOut > 0 && out[0] != nullptr ? out[0] + done : nullptr; float* r = numOut > 1 && out[1] != nullptr ? out[1] + done : nullptr;
        if (l != nullptr && r != nullptr) render (l, r, k, wallMs + done * 1000.0 / sr + juce::jmax (devMs, dur) + outMs);
        done += k;
    }
    for (int c = 2; c < numOut; ++c) if (out[c] != nullptr) juce::FloatVectorOperations::clear (out[c], n);
    wallMs += dur;
    called.fetch_add (1);
    const double used = (juce::Time::getMillisecondCounterHiRes() - now) / dur; load.store (load.load() + 0.02 * (used - load.load()));
}

void LinkMix::render (float* left, float* right, int n, double heardMs)
{
    const juce::ScopedNoDenormals none;
    juce::FloatVectorOperations::clear (left, n); juce::FloatVectorOperations::clear (right, n);
    juce::FloatVectorOperations::clear (sendL.data(), n); juce::FloatVectorOperations::clear (sendR.data(), n);
    auto& link = im->link;
    const double nowMs = juce::Time::getMillisecondCounterHiRes(), apart = (double) link.clock().micros().count() - nowMs * 1000.0;
    if (! mapped || std::abs (apart - map) > 3000.0) { map = apart; mapped = true; } else map += 0.02 * (apart - map);
    const auto st = link.captureAudioSessionState();
    const double back = hold.load(), wantUs = (heardMs - back) * 1000.0 + map;       // what is heard now was meant for this moment
    const double beat = st.beatAtTime (std::chrono::microseconds ((juce::int64) wantUs), kBar); const bool run = st.isPlaying();
    const bool onBeat = std::floor (beat + (double) n / sr * st.tempo() / 60.0) != std::floor (beat) || ! run;
    beatNow = beat; bpmNow = st.tempo(); playing = run;
    bool anySolo = false; for (auto& s : strips) anySolo = anySolo || (s->solo.load() && s->there.load());
    bool late = false;

    for (int c = 0; c < kSlots; ++c)
    {
        auto& s = *strips[(size_t) c]; auto& seat = im->seats[(size_t) c];
        const auto written = s.written.load (std::memory_order_acquire);
        if (written != s.lastWritten) { s.lastWritten = written; s.cameAt = nowMs; }
        const bool coming = s.there.load() && nowMs - s.cameAt < 250.0;
        if (onBeat) s.muteNow = s.muteWant.load();
        // ---- where in what has come this moment is
        double want = -1.0, ratio = 1.0;
        if (coming)
        {
            Info i; juce::int64 frame = 0; bool any = false, whole = false;
            for (int tries = 0; tries < 4 && ! whole; ++tries) { const auto a = seat.seq.load (std::memory_order_acquire); i = seat.info; frame = seat.frame; any = seat.any; std::atomic_thread_fence (std::memory_order_acquire); whole = (a & 1u) == 0 && seat.seq.load (std::memory_order_relaxed) == a; }
            if (whole && any)
                if (const auto b = i.beginBeats (st, kBar); b.has_value())
                {
                    ratio = (double) i.sampleRate / sr;
                    want = (double) frame + (wantUs - (double) st.timeAtBeat (*b, kBar).count()) * 1.0e-6 * (double) i.sampleRate;
                }
        }
        const double reach = n * ratio * 1.01 + kTaps;
        const bool can = want >= 0.0 && want - kTaps > (double) written - kRing + 4096 && want + reach < (double) written;
        if (! s.on && s.gain <= 0.0f && can) { s.on = true; s.pos = want; }
        bool leave = false;
        if (s.on)
        {
            const double off = want - s.pos;
            if (want < 0.0 || std::abs (off) > 0.012 * sr) leave = true;                    // (somewhere else, or gone: out, and in again there)
            else if (s.pos + reach >= (double) written) { leave = true; if (coming) late = true; }
            else ratio *= 1.0 + juce::jlimit (-0.002, 0.002, off * 1.0e-4);                 // (its crystal is not ours: a hair faster or slower keeps it there)
        }
        // ---- read, and its own controls
        const bool heard = ! s.muteNow.load() && (! anySolo || s.solo.load());
        const float goal = s.on && ! leave ? 1.0f : 0.0f, step = 1.0f / (float) juce::jmin (n, 96), mStep = 1.0f / (float) (0.004 * sr);
        float peak = 0.0f; float* L = bufL.data(); float* R = bufR.data();
        const juce::int64 last = written - 1;
        const float ease = 1.0f - std::exp (-1.0f / (float) (0.01 * sr));
        const float kf = s.knob[filter].load(), wide = std::abs (kf - 0.5f);
        for (int k = 0; k < n; ++k)
        {
            float a = 0.0f, b = 0.0f;
            s.gain = goal > s.gain ? juce::jmin (goal, s.gain + step) : juce::jmax (goal, s.gain - step);
            if (s.on && s.gain > 0.0f)
            {
                const auto i0 = (juce::int64) std::floor (s.pos); const float ph = (float) (s.pos - (double) i0) * kPhases; const int p = (int) ph; const float f = ph - (float) p;
                const float* h0 = sinc.data() + p * kTaps; const float* h1 = h0 + kTaps;
                for (int t = 0; t < kTaps; ++t)
                {
                    const juce::int64 at = i0 + t - kTaps / 2 + 1; if (at > last || at < 0) continue;
                    const float h = h0[t] + f * (h1[t] - h0[t]); const auto q = (size_t) (at & (kRing - 1)); a += h * s.l[q]; b += h * s.r[q];
                }
                s.pos += ratio;
            }
            a *= s.gain; b *= s.gain;
            for (int q = 0; q < kKnobs; ++q) s.now[(size_t) q] += ease * (s.knob[(size_t) q].load (std::memory_order_relaxed) - s.now[(size_t) q]);
            // BASS: from none of it, through as it is, to twice it
            float v[2] = { a, b }; const float bg = s.now[bass] * 2.0f - 1.0f;
            for (int ch = 0; ch < 2; ++ch) { s.low[ch] += 0.0145f * (v[ch] - s.low[ch]); v[ch] += bg * s.low[ch]; }
            // FILTER: down from the top to the left, up from the bottom to the right, nothing in the middle
            const float fk = s.now[filter] - 0.5f;
            if (wide > 0.02f || std::abs (fk) > 0.02f)
            {
                const float amt = juce::jlimit (0.0f, 1.0f, (std::abs (fk) - 0.02f) / 0.48f);
                const float hz = fk < 0.0f ? 18000.0f * std::pow (0.0055f, amt) : 20.0f * std::pow (300.0f, amt);
                const float g = std::tan (juce::MathConstants<float>::pi * juce::jmin (hz, 0.45f * (float) sr) / (float) sr), kq = 1.1f, a1 = 1.0f / (1.0f + g * (g + kq)), a2 = g * a1, a3 = g * a2;
                for (int ch = 0; ch < 2; ++ch)
                {
                    const float v3 = v[ch] - s.ic2[ch], v1 = a1 * s.ic1[ch] + a2 * v3, v2 = s.ic2[ch] + a2 * s.ic1[ch] + a3 * v3;
                    s.ic1[ch] = 2.0f * v1 - s.ic1[ch]; s.ic2[ch] = 2.0f * v2 - s.ic2[ch];
                    const float out = fk < 0.0f ? v2 : v[ch] - kq * v1 - v2, in = juce::jmin (1.0f, amt * 20.0f); v[ch] += in * (out - v[ch]);
                }
            }
            s.muteG = heard ? juce::jmin (1.0f, s.muteG + mStep) : juce::jmax (0.0f, s.muteG - mStep);
            // LEVEL: four fifths up is as it came, the top 6 dB more, the bottom nothing
            const float lv = s.now[level], g = lv <= 0.8f ? (lv / 0.8f) * (lv / 0.8f) : 1.0f + (lv - 0.8f) * 5.0f, m = g * s.muteG;
            L[k] = v[0] * m; R[k] = v[1] * m;
            peak = juce::jmax (peak, std::abs (L[k]), std::abs (R[k]));
            const float e = s.now[echo] * s.now[echo]; sendL[(size_t) k] += L[k] * e; sendR[(size_t) k] += R[k] * e;
        }
        if (leave && s.gain <= 0.0f) s.on = false;
        juce::FloatVectorOperations::add (left, L, n); juce::FloatVectorOperations::add (right, R, n);
        if (peak > s.peak.load()) s.peak = peak;
    }
    if (late) { misses.fetch_add (1); if (nowMs - moreAt > 40.0) { moreAt = nowMs; hold = juce::jmin (120.0f, hold.load() + 4.0f); } }

    // ---- the echo they share: three sixteenths of the song's own tempo, side to side
    const double eLen = juce::jlimit (0.05, 2.9, 0.75 * 60.0 / st.tempo()) * sr; if (echoLen <= 0.0) echoLen = eLen;
    const auto eN = (juce::int64) echoL.size();
    for (int k = 0; k < n; ++k)
    {
        echoLen += 0.0005 * (eLen - echoLen);
        const double p = (double) (echoAt + eN) - echoLen; const auto i0 = (juce::int64) p; const float f = (float) (p - (double) i0);
        float w[2]; int ch = 0;
        for (auto* e : { &echoL, &echoR }) { const float a = (*e)[(size_t) (i0 % eN)], b = (*e)[(size_t) ((i0 + 1) % eN)]; float x = a + f * (b - a); echoLp[ch] += 0.35f * (x - echoLp[ch]); x = echoLp[ch]; echoHp[ch] += 0.02f * (x - echoHp[ch]); w[ch] = x - echoHp[ch]; ++ch; }
        echoL[(size_t) echoAt] = std::tanh (sendL[(size_t) k] + 0.55f * w[1]); echoR[(size_t) echoAt] = std::tanh (sendR[(size_t) k] + 0.55f * w[0]);
        echoAt = (echoAt + 1) % eN;
        left[k] += w[0]; right[k] += w[1];
    }
    // ---- the limiter: it sees a millisecond and a third ahead, and nothing goes over
    constexpr float ceil = 0.89f; const float relK = 1.0f - std::exp (-1.0f / (float) (0.12 * sr)); double most = 0.0;
    for (int k = 0; k < n; ++k)
    {
        const auto at = (size_t) (lookAt % kLook); ++lookAt;
        const float in = juce::jmax (std::abs (left[k]), std::abs (right[k]));
        need[at] = in > ceil ? ceil / in : 1.0f;
        float least = 1.0f; for (float v : need) least = juce::jmin (least, v);
        rel = least < rel ? least : rel + relK * (least - rel);
        boxSum += (double) rel - (double) held[at]; held[at] = rel;
        const float g = (float) (boxSum / kLook), ol = lookL[at], orr = lookR[at];
        lookL[at] = left[k]; lookR[at] = right[k];
        left[k] = juce::jlimit (-ceil, ceil, ol * g); right[k] = juce::jlimit (-ceil, ceil, orr * g);
        most = juce::jmax (most, (double) std::abs (left[k]), (double) std::abs (right[k]));
    }
    outPeak = juce::jmax (most, outPeak.load() * 0.98);
}
}
