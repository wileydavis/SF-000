#pragma once
// What the screen is made of, as solid things: the plates, knobs, keys, panes and lamps the lit
// skin draws as pictures, written down instead with where they are (screen units) and what state
// they are in. The skin records them from one whole drawing of the screen; the 3D stage builds
// the instrument from the record, and finds what the pointer is on in it.
#include <juce_graphics/juce_graphics.h>
#include <cmath>
#include <vector>

namespace sf0
{
struct Parts
{
    using R = juce::Rectangle<float>;
    // Heights, in screen units (5.46 to the model's millimetre), above whatever a thing stands on.
    static constexpr float kU = 5.46f;
    static constexpr float kPlate = 1.27f * kU;         // a plate's top above the case's
    static constexpr float kPane = 0.51f * kU;          // a display's glass above its plate
    // A key stands up (0), sits low because it is latched on (1: it stays there until it is pressed
    // again), or is all the way in under a finger (2).
    static constexpr float kKey = 1.27f * kU, kKeyOn = 0.66f * kU, kKeyDown = 0.26f * kU;
    static constexpr int kUp = 0, kOn = 1, kHeld = 2;
    static float keyTop (int press) { return press >= kHeld ? kKeyDown : press == kOn ? kKeyOn : kKey; }
    static constexpr float kCapBig = 27.74f, kCapSmall = 19.82f;
    static constexpr float kCapRBig = 11.84f, kCapRSmall = 8.29f;      // a cap at its widest
    static constexpr float kCase = 25.4f * kU;          // how deep the case is

    // What is cut off (the rows where they pass out of sight): nothing of the part shows outside it.
    struct Clip { float x0 = -1.0e9f, y0 = -1.0e9f, x1 = 1.0e9f, y1 = 1.0e9f;
                  bool has (float x, float y) const { return x >= x0 && x <= x1 && y >= y0 && y <= y1; } };

    // seed: the plate's own number (0 .. 999, over 1024), which says which of its wear it has. It goes
    // by where the plate is drawn, not by where it has slid to, so a plate keeps its scratches as it moves.
    struct Plate  { R r; juce::uint32 ground = 0; Clip clip; float base = 0.0f; float seed = 0.0f; };
    static float seedOf (R drawn)
    {
        juce::uint32 h = (juce::uint32) juce::roundToInt (drawn.getCentreX() * 4.0f) * 73856093u ^ (juce::uint32) juce::roundToInt (drawn.getCentreY() * 4.0f) * 19349663u;
        h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
        return (float) (h % 1000u) / 1024.0f;
    }
    // ctl: the engine's control it shows (its lights then follow the engine by themselves), or -1
    // and a, b, mark say what is lit (turns from six o'clock; mark: where it is going, or below 0).
    // Negative kinds are continuous pointer caps. Other kinds use the legacy ring.
    static constexpr int kPointer = -1, kSmallPointer = -2, kPlain = -3;      // (kPlain, Mini-J: an encoder's cap, in its own colour (light), with no line on it: it is nowhere in particular)
    static constexpr float kPointerRadius = 18.f, kPointerHeight = 13.f;
    struct Knob   { float cx = 0, cy = 0; bool big = true; int ctl = -1, kind = 0, steps = 0; juce::uint32 light = 0; float a = 0, b = 0, mark = -1.0f; Clip clip; float base = 0.0f;
        bool pointer() const { return kind==kPointer || kind==kSmallPointer || kind==kPlain; }
        float scale() const { return kind==kSmallPointer ? .68f : kind==kPlain ? (big?1.22f:.9f) : 1.f; }
        float radius() const { return pointer()?kPointerRadius*scale():(big?kCapRBig:kCapRSmall); }
        float height() const { return pointer()?kPointerHeight*scale():(big?kCapBig:kCapSmall); }
    };
    struct Key    { R r; juce::uint32 colour = 0; int press = kUp; bool glows = false; Clip clip; float base = 0.0f; };
    struct Lamp   { float cx = 0, cy = 0, d = 12.0f; juce::uint32 colour = 0; bool on = false; Clip clip; float base = 0.0f; };
    // (w, h: a pocket, w by h about the same middle, where d is not its size: the well a pile of chips stands in)
    struct Hollow { float cx = 0, cy = 0, d = 40.0f; bool round = true; Clip clip; float base = 0.0f; float w = 0.0f, h = 0.0f; };
    struct Pane   { R r; juce::uint32 glass = 0; Clip clip; float base = 0.0f; };
    struct Badge  { R r; float base = 0.0f; };

    std::vector<Plate> plates;
    std::vector<Knob> knobs;
    std::vector<Key> keys;
    std::vector<Lamp> lamps;
    std::vector<Hollow> hollows;
    std::vector<Pane> panes;
    std::vector<Badge> badges;
    bool body = false, dark = false;

    // Everything z times as far from the top left corner, then (dx, dy) on (the page drawn smaller than its units and in from the
    // case's edges: Screen::zoom(), pageAt()). Knobs and
    // keys keep their own heights and caps.
    void place (float z, float dx, float dy)
    {
        const juce::Point<float> o (dx, dy);
        auto clip = [z, dx, dy] (Clip& c) { c.x0 = c.x0 * z + dx; c.y0 = c.y0 * z + dy; c.x1 = c.x1 * z + dx; c.y1 = c.y1 * z + dy; };
        for (auto& p : plates) { p.r = (p.r * z) + o; clip (p.clip); }
        for (auto& k : knobs) { k.cx = k.cx * z + dx; k.cy = k.cy * z + dy; clip (k.clip); }
        for (auto& k : keys) { k.r = (k.r * z) + o; clip (k.clip); }
        for (auto& l : lamps) { l.cx = l.cx * z + dx; l.cy = l.cy * z + dy; l.d *= z; clip (l.clip); }
        for (auto& h : hollows) { h.cx = h.cx * z + dx; h.cy = h.cy * z + dy; h.d *= z; h.w *= z; h.h *= z; clip (h.clip); }
        for (auto& p : panes) { p.r = (p.r * z) + o; clip (p.clip); }
        for (auto& b : badges) b.r = (b.r * z) + o;
    }

    void clear() { plates.clear(); knobs.clear(); keys.clear(); lamps.clear(); hollows.clear(); panes.clear(); badges.clear(); body = false; }

    // What each thing stands on: the case (0), or the top of the plate it is over. A plate wholly
    // inside an earlier one (a card on a panel) stands on that one.
    void settle()
    {
        for (size_t i = 0; i < plates.size(); ++i)
        {
            plates[i].base = 0.0f;
            for (size_t j = 0; j < i; ++j)
                if (plates[j].r.contains (plates[i].r) && overlap (plates[i].clip, plates[j].clip))
                    plates[i].base = std::max (plates[i].base, plates[j].base + kPlate);
        }
        auto on = [this] (float x, float y)
        {
            float top = 0.0f;
            for (const auto& p : plates) if (p.r.contains (x, y) && p.clip.has (x, y)) top = std::max (top, p.base + kPlate);
            return top;
        };
        for (auto& k : knobs) k.base = on (k.cx, k.cy);
        for (auto& k : keys) k.base = on (k.r.getCentreX(), k.r.getCentreY());
        for (auto& l : lamps) l.base = on (l.cx, l.cy);
        for (auto& h : hollows)
        {
            // (a pocket is cut into what it lies wholly on: a pile standing in it does not lift it)
            if (h.w > 0.0f && h.h > 0.0f)
            {
                const R wr (h.cx - h.w * 0.5f, h.cy - h.h * 0.5f, h.w, h.h);
                h.base = 0.0f;
                for (const auto& p : plates) if (p.r.contains (wr) && p.clip.has (h.cx, h.cy)) h.base = std::max (h.base, p.base + kPlate);
            }
            else h.base = on (h.cx, h.cy);
        }
        for (auto& p : panes) p.base = on (p.r.getCentreX(), p.r.getCentreY());
        for (auto& b : badges) b.base = on (b.r.getCentreX(), b.r.getCentreY());
    }

    // The same instrument, to the last light? Every field of every thing is compared, so a field
    // added to one of them is added here too. (shape(), below, is only for the shadows: it leaves
    // out colours, lamps, round hollows and more.) The stage builds nothing again when this says yes.
    bool same (const Parts& o) const
    {
        auto clip = [] (const Clip& a, const Clip& b) { return a.x0 == b.x0 && a.y0 == b.y0 && a.x1 == b.x1 && a.y1 == b.y1; };
        auto all = [] (const auto& a, const auto& b, auto eq)
        {
            if (a.size() != b.size()) return false;
            for (size_t i = 0; i < a.size(); ++i) if (! eq (a[i], b[i])) return false;
            return true;
        };
        return body == o.body && dark == o.dark
            && all (plates, o.plates, [&] (const Plate& a, const Plate& b) { return a.r == b.r && a.ground == b.ground && clip (a.clip, b.clip) && a.base == b.base && a.seed == b.seed; })
            && all (knobs, o.knobs, [&] (const Knob& a, const Knob& b) { return a.cx == b.cx && a.cy == b.cy && a.big == b.big && a.ctl == b.ctl && a.kind == b.kind && a.steps == b.steps
                                                                             && a.light == b.light && a.a == b.a && a.b == b.b && a.mark == b.mark && clip (a.clip, b.clip) && a.base == b.base; })
            && all (keys, o.keys, [&] (const Key& a, const Key& b) { return a.r == b.r && a.colour == b.colour && a.press == b.press && a.glows == b.glows && clip (a.clip, b.clip) && a.base == b.base; })
            && all (lamps, o.lamps, [&] (const Lamp& a, const Lamp& b) { return a.cx == b.cx && a.cy == b.cy && a.d == b.d && a.colour == b.colour && a.on == b.on && clip (a.clip, b.clip) && a.base == b.base; })
            && all (hollows, o.hollows, [&] (const Hollow& a, const Hollow& b) { return a.cx == b.cx && a.cy == b.cy && a.d == b.d && a.round == b.round && clip (a.clip, b.clip) && a.base == b.base && a.w == b.w && a.h == b.h; })
            && all (panes, o.panes, [&] (const Pane& a, const Pane& b) { return a.r == b.r && a.glass == b.glass && clip (a.clip, b.clip) && a.base == b.base; })
            && all (badges, o.badges, [] (const Badge& a, const Badge& b) { return a.r == b.r && a.base == b.base; });
    }

    // A number that changes when anything that casts a shadow has moved (not when a light has).
    juce::uint64 shape() const
    {
        juce::uint64 h = 1469598103934665603ull;
        auto mix = [&h] (float v) { juce::uint32 u; std::memcpy (&u, &v, 4); h = (h ^ u) * 1099511628211ull; };
        auto rect = [&mix] (R r) { mix (r.getX()); mix (r.getY()); mix (r.getWidth()); mix (r.getHeight()); };
        auto clip = [&mix] (const Clip& c) { mix (c.x0); mix (c.y0); mix (c.x1); mix (c.y1); };
        for (const auto& p : plates) { rect (p.r); clip (p.clip); }
        for (const auto& k : knobs) { mix (k.cx); mix (k.cy); mix (k.radius()); clip (k.clip); }
        for (const auto& k : keys) { rect (k.r); mix ((float) k.press); clip (k.clip); }
        for (const auto& p : panes) { rect (p.r); clip (p.clip); }
        for (const auto& b : badges) rect (b.r);
        for (const auto& w : hollows) if (w.w > 0.0f && w.h > 0.0f) { mix (w.cx); mix (w.cy); mix (w.w); mix (w.h); clip (w.clip); }       // (a pocket's lip stands up)
        mix (body ? 1.0f : 2.0f);
        return h;
    }

private:
    static bool overlap (const Clip& a, const Clip& b) { return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1; }
};
} // namespace sf0
