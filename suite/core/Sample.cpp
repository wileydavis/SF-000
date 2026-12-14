#include "Sample.h"
#include "Resample.h"
#include <algorithm>
#include <cmath>

namespace sf
{
static juce::AudioFormatManager& formats()
{
    static juce::AudioFormatManager fm;
    static bool init = false;
    if (! init) { fm.registerBasicFormats(); init = true; }
    return fm;
}

// (SF-000, the hundredth build) What SAMPLE's display draws and where the file's transients are (SampleView, SampleHit).
// The colour of a block: its low part is what two one-poles at 200 Hz leave, its high part what is over two at 2.5 kHz,
// the middle the rest. The transients: the rise of a loudness that leans to the highs (the full signal and its part over
// 300 Hz twice), in steps of 2.7 ms, each a peak of that rise over its neighbours and over a floor that follows the
// music (so a quiet hit after a loud one is still found); then put on the sample where the swing first passes a fifth of
// what it reaches within 6 ms. Strength: that rise, against the largest. One a 30th of a second at most.
static void analyseView (SampleData& s)
{
    const int n = s.buf.getNumSamples();
    auto& v = s.view;
    v = SampleView();
    s.hits.clear();
    if (n <= 0) return;
    const float* a = s.buf.getReadPointer (0);
    const float* b = s.buf.getReadPointer (s.buf.getNumChannels() > 1 ? 1 : 0);
    const int blocks = (n + SampleView::kBlock - 1) / SampleView::kBlock;
    v.peak.assign ((size_t) blocks, 0.0f); v.rms.assign ((size_t) blocks, 0.0f);
    v.lo.assign ((size_t) blocks, 0); v.mid.assign ((size_t) blocks, 0); v.hi.assign ((size_t) blocks, 0); v.clip.assign ((size_t) blocks, 0);
    const float kLo = 1.0f - std::exp (-6.2831853f * 200.0f / (float) s.sr), kHi = 1.0f - std::exp (-6.2831853f * 2500.0f / (float) s.sr);
    const float kTr = 1.0f - std::exp (-6.2831853f * 300.0f / (float) s.sr);
    float l1 = 0, l2 = 0, h1 = 0, h2 = 0, t1 = 0, t2 = 0;
    constexpr int kHop = 128;
    std::vector<float> hopE ((size_t) (n / kHop + 1), 0.0f);
    for (int k = 0; k < blocks; ++k)
    {
        const int i0 = k * SampleView::kBlock, i1 = std::min (n, i0 + SampleView::kBlock);
        double el = 0, em = 0, eh = 0, sq = 0; float pk = 0.0f; bool clip = false;
        for (int i = i0; i < i1; ++i)
        {
            const float x = 0.5f * (a[i] + b[i]);
            pk = std::max (pk, std::max (std::abs (a[i]), std::abs (b[i])));
            clip = clip || std::abs (a[i]) >= 0.999f || std::abs (b[i]) >= 0.999f;
            l1 += kLo * (x - l1); l2 += kLo * (l1 - l2);
            h1 += kHi * (x - h1); h2 += kHi * (h1 - h2);
            t1 += kTr * (x - t1); t2 += kTr * (t1 - t2);
            const float hi = x - h2, lo = l2, mid = x - lo - hi;
            el += (double) lo * lo; em += (double) mid * mid; eh += (double) hi * hi; sq += (double) x * x;
            const float tr = x - t2;
            hopE[(size_t) (i / kHop)] += 0.5f * x * x + tr * tr;
        }
        v.peak[(size_t) k] = pk;
        v.rms[(size_t) k] = (float) std::sqrt (sq / (double) std::max (1, i1 - i0));
        eh *= 2.5;
        const double tot = el + em + eh + 1.0e-20;
        v.lo[(size_t) k] = (uint8_t) std::lround (255.0 * el / tot);
        v.mid[(size_t) k] = (uint8_t) std::lround (255.0 * em / tot);
        v.hi[(size_t) k] = (uint8_t) std::lround (255.0 * eh / tot);
        v.clip[(size_t) k] = clip ? 1 : 0;
    }
    // the transients
    const int hops = (int) hopE.size();
    std::vector<float> lg ((size_t) hops), rise ((size_t) hops, 0.0f);
    for (int h = 0; h < hops; ++h) lg[(size_t) h] = 10.0f * std::log10 (hopE[(size_t) h] / (float) kHop + 1.0e-12f);
    for (int h = 3; h < hops; ++h)
    {
        const float before = std::min (lg[(size_t) h - 1], std::min (lg[(size_t) h - 2], lg[(size_t) h - 3]));
        const float r = lg[(size_t) h] - before;
        rise[(size_t) h] = lg[(size_t) h] > -70.0f && r > 0.0f ? r : 0.0f;
    }
    float top = 1.0e-6f;
    for (auto r : rise) top = std::max (top, r);
    int last = -100000;
    const int gap = (int) (s.sr / 30.0 / kHop);
    for (int h = 3; h + 1 < hops; ++h)
    {
        const float r = rise[(size_t) h];
        if (r < 4.0f || r < rise[(size_t) h - 1] || r < rise[(size_t) h + 1]) continue;
        if (h - last < gap) continue;
        // where it starts: the first sample whose swing passes a fifth of what is reached within 6 ms of the hop
        const int from = std::max (0, (h - 2) * kHop), to = std::min (n, h * kHop + (int) (0.006 * s.sr));
        float most = 0.0f;
        for (int i = from; i < to; ++i) most = std::max (most, std::abs (a[i] + b[i]));
        int at = from;
        for (int i = from; i < to; ++i) if (std::abs (a[i] + b[i]) >= 0.2f * most) { at = i; break; }
        // and back to the zero it rises from, at most a millisecond
        for (int i = at, lim = std::max (0, at - (int) (0.001 * s.sr)); i > lim; --i) { at = i; if ((a[i - 1] + b[i - 1]) * (a[i] + b[i]) <= 0.0f) break; }
        s.hits.push_back ({ at, r / top });
        last = h;
    }
}

static void analyse (SampleData& s)
{
    const int n = s.buf.getNumSamples();
    if (n == 0) return;
    std::vector<float> mono ((size_t) n);
    for (int i = 0; i < n; ++i)
        mono[(size_t) i] = 0.5f * (s.buf.getSample (0, i) + s.buf.getSample (s.buf.getNumChannels() > 1 ? 1 : 0, i));

    // Peak and decay (-40 dB after peak).
    int peakIdx = 0; float pk = 0.0f;
    for (int i = 0; i < n; ++i) if (std::fabs (mono[(size_t) i]) > pk) { pk = std::fabs (mono[(size_t) i]); peakIdx = i; }
    s.peak = std::max (pk, 1.0e-6f);
    {
        // (SF-000) the loudest point of either channel
        float cp = 0.0f;
        for (int ch = 0; ch < s.buf.getNumChannels(); ++ch) cp = std::max (cp, s.buf.getMagnitude (ch, 0, n));
        s.chanPeak = std::max (cp, 1.0e-6f);
    }
    int last = peakIdx;
    for (int i = peakIdx; i < n; ++i) if (std::fabs (mono[(size_t) i]) > pk * 0.01f) last = i;
    s.decaySec = (float) ((last - peakIdx) / s.sr);

    // Onsets: energy flux in 10 ms hops.
    const int hop = std::max (64, (int) (s.sr * 0.01));
    std::vector<float> e;
    for (int i = 0; i + hop <= n; i += hop)
    {
        float sum = 0.0f;
        for (int k = 0; k < hop; ++k) sum += mono[(size_t) (i + k)] * mono[(size_t) (i + k)];
        e.push_back (std::sqrt (sum / (float) hop));
    }
    float mean = 0.0f;
    for (auto v : e) mean += v;
    mean /= (float) std::max<size_t> (1, e.size());
    s.slices.clear();
    int lastOnset = -1000;
    for (size_t h = 1; h < e.size(); ++h)
    {
        const float flux = e[h] - e[h - 1];
        if (flux > mean * 0.6f && e[h] > mean * 0.5f && (int) h - lastOnset > 8)
        {
            s.slices.push_back ((int) h * hop);
            lastOnset = (int) h;
        }
    }
    if (s.slices.empty() || s.slices.front() > hop * 4) s.slices.insert (s.slices.begin(), 0);
    s.onsets = s.slices;            // (SF-000) all of them, for the lanes' slices
    if (s.slices.size() > 32) s.slices.resize (32);

    // Pitch: normalised autocorrelation on a window after the attack (YIN-lite).
    const int start = std::min (n - 1, peakIdx + (int) (s.sr * 0.02));
    const int win = std::min ((int) (s.sr * 0.08), n - start);
    s.rootHz = 0.0f; s.rootNote = 60.0f;
    if (win > (int) (s.sr * 0.03))
    {
        const int minLag = (int) (s.sr / 1200.0), maxLag = std::min (win / 2, (int) (s.sr / 30.0));
        float best = 0.0f; int bestLag = 0;
        std::vector<float> rr ((size_t) std::max (1, maxLag - minLag), 0.0f);      // (SF-000) every lag's likeness, kept
        for (int lag = minLag; lag < maxLag; ++lag)
        {
            double num = 0, d1 = 0, d2 = 0;
            for (int i = 0; i < win - lag; ++i)
            {
                const float a = mono[(size_t) (start + i)], b = mono[(size_t) (start + i + lag)];
                num += a * b; d1 += a * a; d2 += b * b;
            }
            const float r = (float) (num / std::sqrt (d1 * d2 + 1e-12));
            rr[(size_t) (lag - minLag)] = r;
            if (r > best) { best = r; bestLag = lag; }
        }
        if (best > 0.8f && bestLag > 0)
        {
            // (SF-000) The strongest lag can be any multiple of the true period (two, three or eleven periods fit the sample
            // grid better than one, and 440 Hz was read as 40). The period is the first lag that is a peak and nearly as
            // strong as the strongest; and it lies between two samples, where a parabola through its neighbours puts it.
            int pick = bestLag;
            for (int lag = minLag + 1; lag < maxLag - 1; ++lag)
            {
                const float r = rr[(size_t) (lag - minLag)];
                if (r >= best * 0.97f && r >= rr[(size_t) (lag - 1 - minLag)] && r >= rr[(size_t) (lag + 1 - minLag)]) { pick = lag; break; }
            }
            double frac = 0.0;
            if (pick > minLag && pick < maxLag - 1)
            {
                const double a = rr[(size_t) (pick - 1 - minLag)], b = rr[(size_t) (pick - minLag)], c2 = rr[(size_t) (pick + 1 - minLag)], den = a - 2.0 * b + c2;
                if (std::abs (den) > 1.0e-9) frac = juce::jlimit (-0.5, 0.5, 0.5 * (a - c2) / den);
            }
            s.rootHz = (float) (s.sr / ((double) pick + frac));
            s.rootNote = 69.0f + 12.0f * std::log2 (s.rootHz / 440.0f);
        }
    }
}

void Mips::build (const juce::AudioBuffer<float>& b)
{
    // Half-band low-pass (Kaiser-windowed sinc, cutoff at half the band, 79 taps, every second
    // tap zero): flat to 0.43 of the band (-0.1 dB at 0.45), more than 90 dB down from 0.58. The
    // reader's own low-pass (0.9 / rate, rate under 2 on the chosen level) removes what lies between.
    static const std::vector<float> h = []
    {
        constexpr int half = 39;
        const double beta = 9.0, pi = 3.14159265358979323846;
        auto i0 = [] (double x) { double s = 1.0, t = 1.0; for (int k = 1; k < 40; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; } return s; };
        std::vector<float> c ((size_t) half + 1);
        double sum = 0.0;
        for (int k = 0; k <= half; ++k)
        {
            const double x = 0.5 * k, sinc = k == 0 ? 1.0 : std::sin (pi * x) / (pi * x);
            const double r = (double) k / (half + 1);
            c[(size_t) k] = (float) (0.5 * sinc * i0 (beta * std::sqrt (1.0 - r * r)) / i0 (beta));
            sum += k == 0 ? c[0] : 2.0 * c[(size_t) k];
        }
        for (auto& v : c) v = (float) (v / sum);
        return c;
    }();
    const int half = (int) h.size() - 1;
    lv.clear();
    lv.reserve ((size_t) kMax);
    for (int k = 0; k < kMax; ++k)
    {
        const auto& src = k == 0 ? b : lv.back();
        const int n = src.getNumSamples();
        if (n < 64) break;
        const int m = (n + 1) / 2;
        juce::AudioBuffer<float> d (src.getNumChannels(), m);
        for (int c = 0; c < src.getNumChannels(); ++c)
        {
            const float* x = src.getReadPointer (c);
            float* y = d.getWritePointer (c);
            for (int j = 0; j < m; ++j)
            {
                // Centred on source sample 2j (zero phase: position p at this level is 2p below).
                const int i = 2 * j;
                double acc = h[0] * x[i];
                for (int t = 1; t <= half; t += 2)
                {
                    const float a = i - t >= 0 ? x[i - t] : 0.0f, b2 = i + t < n ? x[i + t] : 0.0f;
                    acc += h[(size_t) t] * (a + b2);
                }
                y[j] = (float) acc;
            }
        }
        lv.push_back (std::move (d));
    }
}

// ---------------------------------------------------------------- VOICE's slices
namespace
{
bool wholeOf (const SampleData& s, const SampleRegion& reg) { return reg.start <= 0.0 && reg.end >= (double) s.length(); }
struct Onsets { int i0 = 0, i1 = 0; bool lead = true; };     // s.slices[i0..i1) lie in the region; lead: START starts slice 1
Onsets onsetsIn (const SampleData& s, const SampleRegion& reg)
{
    const auto b = s.slices.begin(), e = s.slices.end();
    auto below = [] (int a, double v) { return (double) a < v; };
    Onsets o;
    o.i0 = (int) (std::lower_bound (b, e, reg.start, below) - b);
    o.i1 = std::max (o.i0, (int) (std::lower_bound (b, e, reg.end, below) - b));
    o.lead = o.i1 == o.i0 || (double) s.slices[(size_t) o.i0] > reg.start + 0.04 * s.sr;
    return o;
}
} // namespace

int Slices::count (const SampleData& s, int mode, const SampleRegion& reg)
{
    if (mode == 0)
    {
        if (wholeOf (s, reg)) return std::max (1, (int) s.slices.size());
        const auto o = onsetsIn (s, reg);
        return o.i1 - o.i0 + (o.lead ? 1 : 0);
    }
    if (mode == 1) return 8;
    if (mode == 2) return 16;
    return 1;
}

double Slices::start (const SampleData& s, int mode, int k, const SampleRegion& reg)
{
    if (mode == 0)
    {
        if (wholeOf (s, reg)) return s.slices.empty() ? 0 : s.slices[(size_t) juce::jlimit (0, (int) s.slices.size() - 1, k)];
        const auto o = onsetsIn (s, reg);
        if (o.lead) { if (k <= 0) return reg.start; --k; }
        return o.i1 > o.i0 ? (double) s.slices[(size_t) (o.i0 + juce::jlimit (0, o.i1 - o.i0 - 1, k))] : reg.start;
    }
    if (mode == 1 || mode == 2)
    {
        if (wholeOf (s, reg)) return (int) ((long long) s.length() * k / (mode == 1 ? 8 : 16));
        return reg.start + reg.length() * k / (mode == 1 ? 8 : 16);
    }
    return reg.start;
}

std::atomic<int>& samplesMade() { static std::atomic<int> n { 0 }; return n; }

SamplePtr makeSample (juce::AudioBuffer<float>&& audio, double fileSr, double targetSr, const juce::String& name, bool encode)
{
    ++samplesMade();
    auto s = std::make_shared<SampleData>();
    s->name = name;
    s->sr = targetSr;
    const int inCh = audio.getNumChannels();
    const int inN = audio.getNumSamples();
    if (inCh == 0 || inN == 0) return nullptr;

    if (encode)
    {
        // FLAC is integer: a floating-point file that peaks above full scale is stored scaled
        // down, with the gain to restore it, so it reopens exactly as loaded.
        float pk = 0.0f;
        for (int c = 0; c < inCh; ++c) pk = std::max (pk, audio.getMagnitude (c, 0, inN));
        juce::AudioBuffer<float> scaled;
        const juce::AudioBuffer<float>* src = &audio;
        if (pk > 0.999f)
        {
            s->flacGain = pk / 0.999f;
            scaled.makeCopyOf (audio);
            scaled.applyGain (1.0f / s->flacGain);
            src = &scaled;
        }
        juce::FlacAudioFormat flacFmt;
        auto* mos = new juce::MemoryOutputStream (s->flac, false);
        std::unique_ptr<juce::AudioFormatWriter> w (flacFmt.createWriterFor (mos, fileSr, (unsigned int) std::min (inCh, 2), 24, {}, 0));
        if (w != nullptr) w->writeFromAudioSampleBuffer (*src, 0, inN);
        else delete mos;
    }

    const double ratio = fileSr / targetSr;
    const int outN = (int) std::ceil (inN / ratio);
    s->buf.setSize (2, outN);
    for (int c = 0; c < 2; ++c)
    {
        const int src = std::min (c, inCh - 1);
        if (std::abs (ratio - 1.0) < 1e-9)
            s->buf.copyFrom (c, 0, audio, src, 0, inN);
        else if (c == 1 && inCh == 1)
            s->buf.copyFrom (1, 0, s->buf, 0, 0, outN);
        else
            SincResampler::process (audio.getReadPointer (src), inN, s->buf.getWritePointer (c), outN, fileSr, targetSr);
    }
    // (SF-000) a stereo recording: the channels differ somewhere by more than a rounding (-100 dB of the louder channel's peak)
    if (inCh > 1)
    {
        const float* a = s->buf.getReadPointer (0); const float* b = s->buf.getReadPointer (1);
        const float floor = 1.0e-5f * std::max (1.0e-6f, std::max (s->buf.getMagnitude (0, 0, outN), s->buf.getMagnitude (1, 0, outN)));
        for (int i = 0; i < outN && ! s->wide; ++i) s->wide = std::abs (a[i] - b[i]) > floor;
    }
    analyse (*s);
    analyseView (*s);           // (SF-000)
    s->mips.build (s->buf);
    // The displays' waveform: the largest |x| of either channel over each part, over the peak.
    s->overview.assign ((size_t) SampleData::kOverview, 0.0f);
    for (int k = 0, n = s->length(); k < SampleData::kOverview && n > 0; ++k)
    {
        const int a = (int) ((int64_t) n * k / SampleData::kOverview), b = std::max (a + 1, (int) ((int64_t) n * (k + 1) / SampleData::kOverview));
        float pk = 0.0f;
        for (int c = 0; c < 2; ++c) pk = std::max (pk, s->buf.getMagnitude (c, a, std::min (b, n) - a));
        s->overview[(size_t) k] = std::min (1.0f, pk / s->peak);
    }
    return s;
}

static SamplePtr readFrom (juce::AudioFormatReader* r, double targetSr, const juce::String& name, bool encode, double maxSeconds, float gain = 1.0f)
{
    std::unique_ptr<juce::AudioFormatReader> reader (r);
    if (reader == nullptr || reader->lengthInSamples <= 0) return nullptr;
    const int len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * maxSeconds));
    juce::AudioBuffer<float> b ((int) std::max (1u, std::min (2u, reader->numChannels)), len);
    reader->read (&b, 0, len, 0, true, true);
    if (gain != 1.0f) b.applyGain (gain);
    return makeSample (std::move (b), reader->sampleRate, targetSr, name, encode);
}

// (SF-000) A file already read, and still held by something (the voice that is leaving, another
// lane), is shared and not read again: a sample never changes once it is made. A recall that
// crossed a voice over used to read its file from the disk again, a third of a second for a
// minute of sound, on the thread the screen runs on; and lost the sample if the disk had gone.
SamplePtr loadSampleFile (const juce::File& f, double targetSr, double maxSeconds)
{
    struct Kept { juce::String path; double sr = 0.0, most = 0.0; juce::int64 size = 0; juce::Time changed; std::weak_ptr<const SampleData> data; };
    static std::mutex lock;
    static std::vector<Kept> kept;
    const auto path = f.getFullPathName();
    {
        const std::lock_guard<std::mutex> g (lock);
        kept.erase (std::remove_if (kept.begin(), kept.end(), [] (const Kept& k) { return k.data.expired(); }), kept.end());
        for (auto& k : kept)
            if (k.path == path && k.sr == targetSr && k.most == maxSeconds)
                if (auto held = k.data.lock())
                    // the file as it was when it was read, or gone from where it was: what is held is it
                    if (! f.existsAsFile() || (f.getSize() == k.size && f.getLastModificationTime() == k.changed)) return held;
    }
    auto s = readFrom (formats().createReaderFor (f), targetSr, f.getFileNameWithoutExtension(), true, maxSeconds);
    if (s != nullptr)
    {
        const std::lock_guard<std::mutex> g (lock);
        kept.push_back ({ path, targetSr, maxSeconds, f.getSize(), f.getLastModificationTime(), s });
    }
    return s;
}

SamplePtr loadSampleFlac (const juce::MemoryBlock& mb, const juce::String& name, double targetSr, float gain)
{
    juce::FlacAudioFormat flacFmt;
    auto* r = flacFmt.createReaderFor (new juce::MemoryInputStream (mb, true), true);
    if (r == nullptr) return nullptr;
    auto s = readFrom (r, targetSr, name, false, 60.0 * 20.0, gain);
    if (s != nullptr) { const_cast<SampleData&> (*s).flac = mb; const_cast<SampleData&> (*s).flacGain = gain; }
    return s;
}

void SampleSlot::set (SamplePtr p)
{
    const std::lock_guard<std::mutex> g (lock);
    const auto now = juce::Time::getMillisecondCounter();
    if (owned != nullptr) retired.push_back ({ owned, now });
    owned = std::move (p);
    live.store (owned.get(), std::memory_order_release);
    retired.erase (std::remove_if (retired.begin(), retired.end(), [now] (const Retired& r) { return now - r.at > 2000; }), retired.end());
}

void SampleSlot::save (juce::ValueTree& t, const juce::Identifier& key) const
{
    if (auto s = get())
        if (s->flac.getSize() > 0)
        {
            juce::ValueTree c (key);
            c.setProperty ("name", s->name, nullptr);
            c.setProperty ("flac", s->flac, nullptr);
            if (s->flacGain != 1.0f) c.setProperty ("gain", s->flacGain, nullptr);
            t.appendChild (c, nullptr);
        }
}

void SampleSlot::load (const juce::ValueTree& t, const juce::Identifier& key, double sr)
{
    auto c = t.getChildWithName (key);
    if (! c.isValid()) { set (nullptr); return; }
    if (auto* mb = c.getProperty ("flac").getBinaryData())
        set (loadSampleFlac (*mb, c.getProperty ("name").toString(), sr, (float) (double) c.getProperty ("gain", 1.0)));
}
} // namespace sf
