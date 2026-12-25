#include "MixBox.h"

namespace sf0
{
using namespace mjl;

MixBox::MixBox (LinkMix& m, Setup s) : Unit (std::move (s)), mix (m)
{
    mix.onSay = [this] (const juce::String& w) { say (w); };
    say ("this one is the mixer");
    pageAt = juce::Time::getMillisecondCounter();
    begin();
}
void MixBox::knob (int c, bool d, juce::uint32 now)
{
    auto& k = cols[(size_t) c]; k.kDown = d;
    if (d) { k.kAt = now; k.kSpent = tempoIn; }
    else if (! k.kSpent) { k.mode = (Mode) ((k.mode + 1) % kModes); k.shownAt = now; }
}
void MixBox::key (int c, bool d, juce::uint32 now)
{
    auto& k = cols[(size_t) c]; k.down = d;
    if (d && tempoIn)
    {
        k.spent = true;
        if (c != 3) return;
        const double gap = (double) (now - tapLast);
        if (taps > 0 && (gap > 1500.0 || (taps > 2 && std::abs (gap - (double) (tapLast - tapFirst) / (taps - 1)) > 0.3 * gap))) taps = 0;
        if (taps == 0) tapFirst = now;
        ++taps; tapLast = now;
        if (taps > 1) if (const double b = 60000.0 * (taps - 1) / (double) (tapLast - tapFirst); b >= 55.0 && b <= 205.0) tempoTo (b);
        return;
    }
    if (d)
    {
        k.downAt = now; k.spent = false;
        auto pair = [&] (int a, int b) { auto& x = cols[(size_t) a]; auto& y = cols[(size_t) b]; if (! x.down || ! y.down || x.spent || y.spent) return false; for (int q : { a, b }) { cols[(size_t) q].spent = true; mix.solo (at (q), false); } return true; };
        if (pair (0, 3)) { const bool on = ! mix.running(); mix.run (on); say (on ? "everyone: RUN" : "everyone: STOP"); }
        else if (pair (0, 1)) { tempoIn = true; taps = 0; bpm = mix.tempo(); }
        else if (pair (1, 2))
        {
            page_ = (page_ + 1) % (mix.most() > 4 ? 2 : 1); pageAt = now;
            for (int q = 0; q < 4; ++q) { cols[(size_t) q].level = mix.get (at (q), LinkMix::level); cols[(size_t) q].holds = std::abs (cols[(size_t) q].fader - cols[(size_t) q].level) < 0.02f; }
        }
        return;
    }
    if (c < 2) tempoIn = false;
    if (mix.soloed (at (c))) mix.solo (at (c), false);
    else if (! k.spent && mix.there (at (c))) mix.mute (at (c), ! mix.muted (at (c)));
}
void MixBox::turned (int c, int by)
{
    static constexpr double step[4] = { 0.0, 10.0, 1.0, 0.1 };
    if (tempoIn) { if (step[c] > 0.0) tempoTo (bpm + by * step[c]); return; }
    auto& k = cols[(size_t) c]; k.shownAt = juce::Time::getMillisecondCounter();
    mix.set (at (c), ctl (c), std::round ((mix.get (at (c), ctl (c)) + (float) by * kClick) * 1024.0f) / 1024.0f);
}
// A fader is where its player's level is; after the page is changed it takes hold when it comes to it, as a Mini-J's do.
void MixBox::faderTo (int c, float to)
{
    auto& k = cols[(size_t) c]; const float is = mix.get (at (c), LinkMix::level);
    if (! k.holds) k.holds = std::abs (to - is) < 0.02f || (k.fader - is) * (to - is) <= 0.0f;
    k.fader = to; if (k.holds) mix.set (at (c), LinkMix::level, to);
}
void MixBox::faderAtStart (int c, float to, bool first)
{
    auto& k = cols[(size_t) c]; k.fader = to; k.holds = first || std::abs (to - mix.get (at (c), LinkMix::level)) < 0.02f;
    if (k.holds) mix.set (at (c), LinkMix::level, to);
    if (first) mix.set (4 + c, LinkMix::level, LinkMix::neutral (LinkMix::level));
}
void MixBox::boardGone() { tempoIn = false; for (int c = 0; c < 4; ++c) { cols[(size_t) c].down = cols[(size_t) c].kDown = false; mix.solo (at (c), false); } }
void MixBox::tick (juce::uint32 now)
{
    for (int c = 0; c < 4; ++c)
    {
        auto& k = cols[(size_t) c];
        if (k.kDown && ! k.kSpent && now - k.kAt >= 450) { k.kSpent = true; mix.set (at (c), ctl (c), LinkMix::neutral (ctl (c))); k.shownAt = now; }
        if (k.down && ! k.spent && now - k.downAt >= 200 && mix.there (at (c))) { k.spent = true; mix.solo (at (c), true); }
    }
    if (page_ > 0 && mix.most() <= 4) { page_ = 0; pageAt = now; for (auto& k : cols) k.holds = false; }
}
void MixBox::lights (juce::uint8* w, juce::uint32 now)
{
    static constexpr uint8_t white[3] = { 255, 214, 160 }, blue[3] = { 0, 120, 255 }, orange[3] = { 255, 95, 0 }, green[3] = { 0, 255, 40 }, amber[3] = { 255, 160, 0 }, red[3] = { 255, 0, 0 };
    auto put = [&] (int light, const uint8_t* rgb, float v) { v = juce::jlimit (0.0f, 1.0f, v); for (int k = 0; k < 3; ++k) w[light * 3 + k] = (uint8_t) ((float) rgb[k] * v + 0.5f); };
    const double b = mix.beat(); const float pulse = mix.running() ? std::exp (-5.0f * (float) (b - std::floor (b))) : 0.0f;
    const bool blink = now / 160 % 2 != 0;
    for (int c = 0; c < 4; ++c)
    {
        auto& k = cols[(size_t) c]; const int s = at (c);
        if (now - pageAt < 1000)            // (just started, or the page changed: which four these are, in blue)
        {
            for (int i = 0; i < kArc; ++i) put (ringLight (c, i), blue, i <= s ? 0.6f : 0.0f);
            continue;
        }
        if (tempoIn)
        {
            static constexpr int by10[4] = { 1000, 100, 10, 1 }; const int n = juce::roundToInt (bpm * 10.0) / by10[c] % 10;
            for (int i = 0; i < kArc; ++i) put (ringLight (c, i), white, i < n ? 0.7f : 0.0f);
            put (ringLight (c, kArc), white, 0.12f + 0.88f * pulse);
            continue;
        }
        const float m = mix.meter (s); k.level = juce::jmax (m, k.level * 0.93f);
        const auto* ink = k.mode == filter ? white : k.mode == echo ? blue : orange;
        if (! mix.there (s)) { put (ringLight (c, kArc), white, 0.04f); continue; }
        const bool out = mix.muted (s), waits = mix.muteWaits (s);
        if (k.shownAt != 0 && now - k.shownAt < 1500)
        {
            const float v = mix.get (s, ctl (c)) * (float) (kArc - 1);
            for (int i = 0; i < kArc; ++i)
            {
                const float x = (float) i, mid = (float) (kArc - 1) * 0.5f;
                const bool on = k.mode == echo ? v > 0.02f && x <= v + 0.5f : v >= mid ? x >= mid && x <= v + 0.5f : x <= mid && x >= v - 0.5f;
                put (ringLight (c, i), ink, on ? 0.7f : 0.0f);
            }
        }
        else
        {
            const float db = 20.0f * std::log10 (juce::jmax (1.0e-5f, k.level)), v = (db + 33.0f) / 3.0f;        // (3 dB a light, the last at 0)
            for (int i = 0; i < kArc; ++i) put (ringLight (c, i), i >= 10 ? red : i >= 8 ? amber : green, juce::jlimit (0.0f, 1.0f, v - (float) i + 1.0f) * (out ? 0.1f : 0.6f));
        }
        if (waits) put (ringLight (c, kArc), red, blink ? 0.8f : 0.0f);
        else if (out) put (ringLight (c, kArc), red, 0.8f);
        else put (ringLight (c, kArc), ink, 0.12f + 0.88f * pulse);
        if (mix.soloed (s)) put (keyLight (c), amber, 1.0f);
        else if (! k.holds) put (keyLight (c), green, blink ? 0.7f : 0.05f);
        else put (keyLight (c), out ? red : green, out ? 0.3f : 0.6f);
    }
}
void MixBox::logMore (juce::DynamicObject& o)
{
    auto num = [&] (const char* k, double v, double unit = 100.0) { o.setProperty (k, std::round (v * unit) / unit); };
    num ("cpu", mix.cpu(), 1000.0); num ("held_ms", mix.heldMs(), 1.0); num ("bpm", mix.tempo(), 10.0); num ("peak", mix.master());
    o.setProperty ("run", mix.running()); const int m = mix.missed(); o.setProperty ("late", m - missedSaid); missedSaid = m;
}
}
