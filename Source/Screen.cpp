#include "RabbitWorker.h"
#include "Screen.h"
#include "Watch.h"
#include "Groove.h"
#include "Recorder.h"
#include "Online.h"
#include "Midi.h"
#include "Grid.h"
#include "Help.h"
#include "BinaryData.h"
#include "core/Processor.h"
#include "modules/SampleEngine.h"
#include <map>

namespace sf0
{
namespace gs {static juce::String legend(juce::String);static bool known(juce::String,juce::String&);static juce::String pinParam(const juce::StringPairArray&,const juce::String&,int);}
// (the hundred and seventy-fourth build) A CHIP'S KEYS ARE IN THE MIXER'S ORDER. A chip's keys for the lanes said 1 to 11 in
// the order the lanes are kept in (KICK, CLOSED HAT, OPEN HAT ...), not the mixer's (KICK, RUMBLE, CLOSED HAT ...): the key
// marked 2 was CLOSED HAT, which the mixer numbers 3 (Wiley's handoff, Dec 16: "make chip lane numbers match the mixer").
// What is kept is not changed: a mask's bit is the lane's place in the list, as it was, and a key's hit says that bit. A
// key's place on the card is the lane's number, and so is what it says. R, B, K, N and M are where they were.
static int scopePartAt (int place)      { return place >= 0 && place < kLanes ? laneOrder()[(size_t) place] : place; }       // (a key's place on a card -> its bit)
static juce::String scopePartName (int part)
{
    static const char* const rest[] = { "R", "B", "K", "N", "M" };
    return part < kLanes ? juce::String (laneNumber (part)) : part - kLanes < 5 ? juce::String (rest[part - kLanes]) : juce::String();
}

// What the M key of a stack chip says (on the open stack's row and on a knob's column).
static const char* const kBlendKeySays = "LIT: AS A KNOB TURNS TOWARD THIS CHIP, EACH LANE IT TAKES BLENDS FROM THE INSTRUMENT IT HAS TO THIS CHIP'S: ITS MODEL, ITS SAMPLE, THE REST OF ITS CONFIG. BOTH SOUND, MIXED BY HOW FAR THE KNOB HAS COME, AS A RECALL WITH GLIDE CROSSES THEM OVER; AT THE CHIP IT IS THE CHIP'S ALONE, AND TURNED BACK IT RETURNS. OUT: THE LANES KEEP THE MODELS AND SAMPLES THEY HAVE, AND THE SOUND KNOBS ALONE FOLLOW THE TURN. A PRESS ON THE CHIP BRINGS THEM EITHER WAY.";
using juce::Colour;
using juce::String;
namespace col
{
    const Colour putty (0xffCFC8BC), grey (0xffABACA7), bluegrey (0xffA4B1B7), sea (0xff8D9794), white (0xffE8E5E1), black (0xff2B2B28),
                 green (0xff428F47), red (0xffB54142), redLit (0xffE4483C), amber (0xffC5843F), yellow (0xffD7C352), blue (0xff447BB5), teal (0xff4490A1),
                 unlit (0xff4D514E), lit (0xffE9E6E2);
}
// The dark instrument (the lit skin, with D): its plates, its print, a pale display's ground, its
// keys, a faint outline, a muted mark, and the room round the case.
namespace night
{
    const Colour plate (0xff3B3C3A), plate2 (0xff303231), ink (0xffD8D3C8), paper (0xff1A1C1B), key (0xff565955), keyOff (0xff484A47),
                 faint (0xff5A605D), dim (0xff7C807A), room (0xff0D0E0F);
}

// GROOVE's drawing and reading of a bar (the hundred and twenty-ninth and thirtieth builds: Screen::drawLow)
namespace groove
{
    static Colour colourOf (int row)
    {
        if (row == kLanes) return Colour (0xff9fb8c8);         // DUB
        if (row == kLanes + 1) return Colour (0xffc0a8d8);     // SPACE
        return Colour::fromHSV ((float) row / (float) kLanes, 0.60f, 1.0f, 1.0f);
    }
    static constexpr float kSpanDb = 48.0f;
    // a time in ms as written: a place under 10, whole above
    static String figure (double v) { return v < 9.95 ? String (v, 1) : String ((int) std::lround (v)); }
    static float dbOf (float a) { return juce::Decibels::gainToDecibels (a, -120.0f); }
    // a row's level drawn as it is heard: each bin the loudest within a few of either side where the row's sound is mostly
    // low (a 50 Hz wave's peaks are 10 ms apart: its level is not a comb), its own bin where it is not
    static int holdOf (const Engine::GrooveCopy& c, int row, double binMs)
    {
        float f = 0.0f, l = 0.0f;
        for (int b = 0; b < Engine::kGrooveBins; ++b) { f = std::max (f, c.full[(size_t) row][(size_t) b]); l = std::max (l, c.low[(size_t) row][(size_t) b]); }
        return l > 0.5f * f ? std::max (1, (int) std::lround (5.0 / std::max (0.1, binMs))) : 0;
    }
    static void held (const std::array<float, Engine::kGrooveBins>& raw, int h, std::array<float, Engine::kGrooveBins>& out)
    {
        for (int b = 0; b < Engine::kGrooveBins; ++b)
        {
            float m = 0.0f;
            for (int k = std::max (0, b - h); k <= std::min (Engine::kGrooveBins - 1, b + h); ++k) m = std::max (m, raw[(size_t) k]);
            out[(size_t) b] = m;
        }
    }
    // one note in one bar: where it is heard (half way from what was sounding before it to its loudest, within 80 ms and
    // before the next note), and where it is gone (30 dB under its loudest, before the next note); -1: not found
    struct Note { double struck = 0.0; int heard = -1, gone = -1, peakAt = -1; float vel = 0.0f; };
    // (a note whose loudest is 30 dB under the row's loudest in the bar does not count, nor one under the foot of the row's
    // scale (48 dB down): what is not drawn is not counted. Under 200 Hz, a hat's own breath)
    static float floorOf (const std::array<float, Engine::kGrooveBins>& raw) { float m = 0.0f; for (float v : raw) m = std::max (m, v); return std::max (m * 0.0316f, juce::Decibels::decibelsToGain (-kSpanDb)); }
    static void find (const std::array<float, Engine::kGrooveBins>& raw, const std::array<float, Engine::kGrooveBins>& env, double binMs, Note& n, double nextAt, float least)
    {
        const int kB = Engine::kGrooveBins;
        const int tb = (int) std::floor (n.struck);
        const int nb = std::min (kB, (int) std::floor (nextAt));
        const int from = std::max (0, tb - 2), to = std::min (nb, tb + (int) std::ceil (80.0 / binMs));
        float pre = 0.0f;
        for (int b = std::max (0, tb - (int) std::ceil (6.0 / binMs)); b < std::max (0, tb - 1); ++b) pre = std::max (pre, raw[(size_t) b]);
        float peak = 0.0f; int pb = -1;
        for (int b = from; b < to; ++b) if (raw[(size_t) b] > peak) { peak = raw[(size_t) b]; pb = b; }
        if (pb < 0 || peak < std::max (1.0e-4f, least) || peak < 1.5f * pre) return;
        const float thr = pre + 0.5f * (peak - pre);
        for (int b = from; b <= pb; ++b) if (raw[(size_t) b] >= thr) { n.heard = b; break; }
        n.peakAt = pb;
        for (int b = pb + 1; b < nb; ++b) if (env[(size_t) b] < peak * 0.0316f) { n.gone = b; break; }
    }
}

// The embedded typefaces. They are let go while JUCE is still up (releaseFonts, from the app's
// shutdown): left to the end of the process, macOS's typeface is destroyed after the JUCE objects
// it leans on, and the app aborts as it quits.
static std::map<const char*, juce::Typeface::Ptr>& faceCache()
{
    static auto* cache = new std::map<const char*, juce::Typeface::Ptr>();     // never destroyed: emptied by releaseFonts
    return *cache;
}

static juce::Font face (const char* data, int size, float px, float tracking)
{
    auto& t = faceCache()[data];
    if (t == nullptr) t = juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
    return juce::Font (juce::FontOptions (t).withPointHeight (px).withKerningFactor (tracking));
}

void Screen::releaseFonts() { faceCache().clear(); }

Screen::Screen (Session& s)
    : ses (s), eng (s.engine),
      fLbl    (face (BinaryData::BarlowCondensedSemiBold_ttf, BinaryData::BarlowCondensedSemiBold_ttfSize, 14.0f, 0.05f)),
      fLegend (face (BinaryData::BarlowCondensedSemiBold_ttf, BinaryData::BarlowCondensedSemiBold_ttfSize, 18.0f, 0.04f)),
      fNote   (face (BinaryData::BarlowCondensedSemiBold_ttf, BinaryData::BarlowCondensedSemiBold_ttfSize, 14.0f, 0.05f)),
      fRead   (face (BinaryData::BarlowSemiCondensedMedium_ttf, BinaryData::BarlowSemiCondensedMedium_ttfSize, 21.0f, 0.0f)),
      fFlag   (face (BinaryData::BarlowSemiCondensedSemiBold_ttf, BinaryData::BarlowSemiCondensedSemiBold_ttfSize, 36.0f, 0.0f)),
      cfg (s.cfg), cfgOpen (s.cfgOpen)
{
    setOpaque (true);
    setWantsKeyboardFocus (true);
    // (the hundred and thirty-ninth build) CONFIG's lists: a plain menu in the instrument's type, the hand's choice yellow
    menuLook.font = fLbl.withHeight (16.0f);
    menuLook.setColour (juce::PopupMenu::backgroundColourId, Colour (0xffECECE8));
    menuLook.setColour (juce::PopupMenu::textColourId, Colour (0xff2B2B28));
    menuLook.setColour (juce::PopupMenu::highlightedBackgroundColourId, Colour (0xffE2C33C));
    menuLook.setColour (juce::PopupMenu::highlightedTextColourId, Colour (0xff1A1A18));
    miniMake();
    lastShown.fill (-1.0f);
    laneLu.fill (-70); lowPkSeen.fill (1.0f);
    ses.onChange = [this] { cfgStale = true; repaint(); };
    startTimerHz (30);
}

Screen::~Screen() { if(rhThread.joinable())rhThread.join(); if(killPressed)eng.holdTails=false; faderWatch.enable(false); ses.eqBankUp = false; juce::PopupMenu::dismissAllActiveMenus(); cancelPendingUpdate(); stage = nullptr; ses.onChange = nullptr; eng.watchPockets (false); eng.watchEq (-1); eng.watchEq (-1, 1); eng.watchLow (-1); eng.watchGroove (false); }

void Screen::setPage (Page p)
{
    if (studioOn()) {
        gridOpen(p==pLibrary ? dBrowser : p==pMacros ? dRack : p==pArrange ? dSong : p==pPockets ? dSpace : dClosed);
        return;
    }
    endEdit (true);
    if (p != page && handId != 0 && ses.cueing() == handId) ses.cue (0);       // (a snapshot pressed on the page being left stops)
    if (p != page) named = {};         // (RENAME is for what is pressed on the page that is up)
    if (p != page) { kbOn = false; kbSeekKind = 0; }       // (the keyboard's mark is put away with the page it was on)
    page = p; ses.showing = (int) p;
    eng.watchPockets (p == pPockets);           // (POCKETS looks at the lanes while its page is up, whatever AMOUNT is)
    pkSig.fill (0);
    repaint();
}

void Screen::resized()
{
    if (stage != nullptr && wantThree) stage->setHome (stage->home(), false);       // (a named view is fitted to the window's new shape)
    const float s = std::min ((float) getWidth() / kW, (float) getHeight() / kH);
    xf = juce::AffineTransform::scale (s).translated (((float) getWidth() - kW * s) * 0.5f, ((float) getHeight() - kH * s) * 0.5f);
}

void Screen::dirty (R r)
{
    if(r.isEmpty())return;
    r = toCase (r);         // (THE RIG is drawn smaller than its units, and in from the case's edges: see zoom())
    if (three && stage != nullptr)
    {
        // in 3D: that much of the sheet is printed again, and the parts recorded again, before the next frame
        sheetDirty.add ((r.expanded (2.0f) * stage->sheetScale()).getSmallestIntegerContainer());
        triggerAsyncUpdate();
        return;
    }
    juce::Component::repaint (r.transformedBy (xf).getSmallestIntegerContainer().expanded (2));
}
void Screen::repaint() { if (three) { sheetAll = true; triggerAsyncUpdate(); } else juce::Component::repaint(); }
void Screen::repaint (juce::Rectangle<int> r) { if (three) { sheetAll = true; triggerAsyncUpdate(); } else juce::Component::repaint (r); }
void Screen::hit (R r, int kind, int a, int b) { if (collect) hits.push_back ({ r.translated (shift, shiftY), kind, a, b }); }
// Lit, a thing's picture reaches past its own edge (the shade it casts, its glow), so what is
// near a part-paint is drawn again with it: the part then matches what a whole paint would give.
// (Recording for the 3D stage, everything is "in what is being painted": the record is of the whole screen.)
bool Screen::vis (G& g, R r) const { return recording || g.clipRegionIntersects (r.expanded (lit ? 12.0f : 0.0f).getSmallestIntegerContainer()); }
bool Screen::seen (G& g, R r) const { return recording || g.clipRegionIntersects (r.getSmallestIntegerContainer()); }

const Screen::Hit* Screen::hitAt (juce::Point<float> p) const
{
    for (size_t i = hits.size(); i-- > 0;) if (hits[i].r.contains (p)) return &hits[i];
    return nullptr;
}

// ---------------------------------------------------------------------------------- drawing kit
void Screen::text (G& g, const String& s, R r, const juce::Font& f, Colour c, juce::Justification j)
{
    // Print on a key just drawn is the ink that reads on that key's cap: black on a yellow or a lit one, in the dark
    // instrument too, where print anywhere else is light. (Asked for one key at a time this was forgotten on each new
    // key; here it cannot be.)
    if (c == col::black && night())
        for (int k = 0; k < kKeysKept; ++k)
            if (const auto& kd = capsDrawn[(size_t) k]; ! kd.r.isEmpty() && kd.r.expanded (3.0f).contains (r)) { textRaw (g, s, r, f, inkOn (kd.cap, c), j); return; }
    textRaw (g, s, r, f, c == col::black ? tone (c) : c, j);
}

// a font for a line that has to be read whole in the room it has: as it is where the line fits, narrower where it does not
juce::Font Screen::fitted (const juce::Font& f, const String& s, float room) const
{
    const float w = juce::GlyphArrangement::getStringWidth (f, s);
    return w > room && w > 0.0f ? f.withHorizontalScale (f.getHorizontalScale() * std::max (0.6f, room / w)) : f;
}

void Screen::onGlass (G& g, const String& s, R r, const juce::Font& f, Colour glassOf, Colour asked, juce::Justification j)
{
    textRaw (g, s, r, f, inkOn (glass (glassOf), asked), j);
}

juce::Rectangle<float> Screen::chipNameRect (R card, int number) const
{
    const float wTag = std::max (30.0f, std::ceil (tw (fLegend, String (number))) + 8.0f);
    return R (card.getX() + 6.0f + wTag, card.getY() + 6.0f, std::max (120.0f, card.getWidth() - 12.0f - wTag - 56.0f), 24.0f);
}

bool Screen::namedThere (const Named& n) const
{
    switch (n.what)
    {
        case 1: return ses.findSnap (n.chip) != nullptr;
        case 2: return n.knob >= 0 && n.knob < 16 && ! Session::isCorner (n.knob);
        case 3: return ses.rackIndex (n.id) >= 0;
        case 4: for (auto& k : ses.keptKnobs) if (k.id == n.id) return true; return false;
        case 5: for (auto& m : ses.modules) if (m.id == n.id) return true; return false;
        case 6: for (auto& a : ses.arrs) if (a.id == n.id) return true; return false;
        default: return false;
    }
}

Screen::Named Screen::namedNow() const
{
    if (named.what != 0 && namedThere (named)) return named;
    // (nothing pressed on this page yet: the page's own)
    if (page == pMacros) return Named { 2, 0, selKnob, {} };
    if (page == pArrange) return Named { 6, 0, -1, ses.arrAtId };
    if (page == pLibrary) { const auto id = ses.findSnap (selSnap) != nullptr ? selSnap : handId; if (ses.findSnap (id) != nullptr) return Named { 1, id, -1, {} }; }
    return {};
}

// RENAME: a box over the name of the thing last pressed (where it was pressed, if it is shown in more than one place; at
// the head of the strip if its name is not in view), typed in, then Return.
void Screen::renameNamed()
{
    const Named n = namedNow();
    if (n.what == 0 || ! namedThere (n)) { rackSay ("PRESS WHAT IS TO BE NAMED FIRST (A CHIP, A KNOB, A POCKET), THEN RENAME"); return; }
    R at (28.0f, 985.0f, 300.0f, 26.0f);
    float best = 1.0e9f;
    for (const auto& na : namesAt)
        if (na.n.what == n.what && na.n.chip == n.chip && na.n.knob == n.knob && na.n.id == n.id)
        {
            const float d = na.r.getCentre().getDistanceFrom (namedAt);
            if (d < best) { best = d; at = na.r.withWidth (std::max (na.r.getWidth(), 150.0f)); }
        }
    switch (n.what)
    {
        case 1: beginEdit (at, ses.findSnap (n.chip)->name, [this, id = n.chip] (String t) { ses.rename (id, t); }); break;
        case 2: beginEdit (at, ses.knobs[(size_t) n.knob].name, [this, k = n.knob] (String t) { ses.knobs[(size_t) k].name = t.trim().toUpperCase().substring (0, 10); ses.touch(); }); break;
        case 3:
            if (const int i = ses.rackIndex (n.id); ! ses.rackCanChange (i)) rackSay ("THAT STACK IS THE WEB LIBRARY'S: IT IS NAMED THERE");
            else beginEdit (at, ses.stacks[(size_t) i].name, [this, id = n.id] (String t) { ses.rackRename (ses.rackIndex (id), t); });
            break;
        case 4:
            for (int i = 0; i < (int) ses.keptKnobs.size(); ++i)
                if (ses.keptKnobs[(size_t) i].id == n.id) { beginEdit (at, ses.keptKnobs[(size_t) i].name(), [this, id = n.id] (String t) { for (int q = 0; q < (int) ses.keptKnobs.size(); ++q) if (ses.keptKnobs[(size_t) q].id == id) { ses.keptRename (q, t); break; } }); break; }
            break;
        case 5:
            for (int i = 0; i < (int) ses.modules.size(); ++i)
                if (ses.modules[(size_t) i].id == n.id) { beginEdit (at, ses.modules[(size_t) i].name, [this, id = n.id] (String t) { for (int q = 0; q < (int) ses.modules.size(); ++q) if (ses.modules[(size_t) q].id == id) { ses.moduleRename (q, t); break; } }); break; }
            break;
        case 6:
            for (int i = 0; i < (int) ses.arrs.size(); ++i)
                if (ses.arrs[(size_t) i].id == n.id) { beginEdit (at, ses.arrs[(size_t) i].name, [this, id = n.id] (String t) { for (int q = 0; q < (int) ses.arrs.size(); ++q) if (ses.arrs[(size_t) q].id == id) { ses.arrsRename (q, t); break; } }); break; }
            break;
        default: break;
    }
}

float Screen::holdFill (int a) const
{
    if (! (mouseIsDown && drag.kind == hAct && drag.a == a && heldAct (a)) || drag.fired) return 0.0f;
    return juce::jlimit (0.0f, 1.0f, (float) (juce::Time::getMillisecondCounter() - drag.t0) / (float) kHoldMs);
}

void Screen::textRaw (G& g, const String& s, R r, const juce::Font& f, Colour c, juce::Justification j)
{
    if (recording) return;          // (the record is of solid things; print is the sheet's)
    // (for the checks, while they watch: print that is light on a bright key, anywhere in this paint)
    if (inkWatch && night()) for (auto& kd : inkCaps) if (kd.r.expanded (3.0f).contains (r) && kd.cap.getPerceivedBrightness() > 0.40f && c.getPerceivedBrightness() > 0.45f) { ++inkFaults; if (inkFirst.isEmpty()) inkFirst = s; break; }
    g.setColour (c); g.setFont (f);
    g.drawText (s, r, j, false);
}

// The dark instrument turns the light one's roles over: print and marks are light, a pale
// display's ground is dark, plates are dark. Lights, lit keys and the yellow keys are as they were.
Colour Screen::tone (Colour c) const
{
    if (! night()) return c;
    return c == col::black ? night::ink : c == col::white ? night::paper : c == col::putty ? night::plate : c == col::grey ? night::plate2 : c == col::sea ? night::faint : c;
}

Colour Screen::glass (Colour c) const { return night() && c == col::white ? night::paper : c; }

Colour Screen::cap (Colour c) const
{
    if (! night()) return c;
    return c == col::white ? night::key : c == col::putty ? night::keyOff : c == col::black ? night::ink : c;
}

Colour Screen::inkOn (Colour surface, Colour asked) const
{
    if (! night()) return asked;
    if (surface.getPerceivedBrightness() > 0.40f) return col::black;
    return asked == col::black ? night::ink : asked;
}

float Screen::tw (const juce::Font& f, const String& s) const
{
    // Measuring text shapes it, which is slow: each string on each of the five fonts is measured once.
    const char which = &f == &fLbl ? 'a' : &f == &fLegend ? 'b' : &f == &fNote ? 'c' : &f == &fRead ? 'd' : &f == &fFlag ? 'e' : 0;
    if (which == 0) return juce::GlyphArrangement::getStringWidth (f, s);
    std::string key (1, which);
    key += s.toStdString();
    const auto it = widths.find (key);
    if (it != widths.end()) return it->second;
    if (widths.size() > 4000) widths.clear();
    const float w = juce::GlyphArrangement::getStringWidth (f, s);
    widths[key] = w;
    return w;
}

float Screen::transX() const { return 23.0f + std::ceil (tw (fFlag, "SF-000")) + 28.0f + 16.0f + 46.0f + 112.0f; }

void Screen::drawTrans (G& g, float x)
{
    const double left = ses.transBeatsLeft();
    const bool going = left > 0.0, waits = ses.transWaits();
    key (g, R (x, 17.5f, 40, 40), going ? col::amber : col::white, pressed (aTransFire) ? 6.0f : 2.0f, going);
    // its name; on its way, the bars left to its line
    text (g, going ? String (left / 4.0, 1) + " BARS" : String ("FIRE"), R (x + 46, 16.5f, 64, 22), fLegend, col::black, juce::Justification::centredLeft);
    plate (g, x + 46, 39.5f, waits ? "ARM " + String (ses.transWaiting()) : String ("ARM"), fLbl, 4, ses.transArmed ? (waits ? col::red : col::amber) : col::putty, col::black, 18);
    // what it plays, each stepped by a press: the bars between its lines and its level; its lead-in and its hit; how much also goes to the two returns
    const float cols[3] = { x + 112, x + 178, x + 292 };
    const int says[3][2] = { { Session::tBars, Session::tLevel }, { Session::tLead, Session::tHit }, { Session::tDub, Session::tSpace } };
    for (int c = 0; c < 3; ++c)
    {
        plate (g, cols[c], 17.5f, ses.transSays (says[c][0]), fLbl, 4, col::putty, col::black, 18);
        plate (g, cols[c], 39.5f, ses.transSays (says[c][1]), fLbl, 4, col::putty, col::black, 18);
    }
}

float Screen::plate (G& g, float x, float y, const String& s, const juce::Font& f, float padX, Colour bg, Colour fg, float h)
{
    const float w = std::ceil (tw (f, s)) + padX * 2.0f;
    const R r (x, y, w, h);
    if (vis (g, r)) { window (g, r, bg); textRaw (g, s, r, f, inkOn (glass (bg), fg)); }
    return w;
}

void Screen::legend (G& g, float cx, float y, const String& label)
{
    // A long legend of two words takes two lines, where there is a second line's room under it on
    // its plate (oneLine: there is not, as on the strips at the foot of a page: it stays on one).
    const int sp = label.indexOfChar (' ');
    const bool two = ! oneLine && label.length() > 7 && sp > 0;
    if (two)
    {
        text (g, label.substring (0, sp), R (cx - 60, y, 120, 14), fLbl, col::black);
        text (g, label.substring (sp + 1), R (cx - 60, y + 14, 120, 14), fLbl, col::black);
    }
    else text (g, label, R (cx - 60, y, 120, 14), fLbl, col::black);
    if (recording)
    {
        // (for the checks: where its letters are, to be held against the plate it is printed on)
        // (one that has slid out of sight, past the edge of what shows, is not printed anywhere)
        const float w = two ? std::max (tw (fLbl, label.substring (0, sp)), tw (fLbl, label.substring (sp + 1))) : tw (fLbl, label);
        const R at = R (cx - w * 0.5f, y + 1.0f, w, two ? 26.0f : 12.0f).translated (shift, 0.0f);
        if (skin.clipNow().has (at.getCentreX(), at.getY() + 3.0f)) legendRects.push_back (at);
    }
}

void Screen::knob (G& g, float cx, float cy, int size, float v, Kind kind, int steps, Colour litCol, float target)
{
    // LEARN: a knob moved since it was pressed is lit yellow, and so is the knob being taught
    if (knobCtl >= 0 && ses.learning >= 0 && (knobCtl == cx::kSnap + ses.learning || ses.learnMoved (knobCtl))) { litCol = col::yellow; knobLight = col::yellow; }
    const float body = (float) size * 0.5f, ro = size >= 40 ? 17.0f : 13.0f, ri = size >= 40 ? 10.0f : 7.0f;
    const float pi = juce::MathConstants<float>::pi, seg = pi / 8.0f;
    float a = 0.0f, b = 0.0f;       // the lit arc, in turns from six o'clock, clockwise
    v = juce::jlimit (0.0f, 1.0f, v);
    if (studioOn())
    {
        // (R8) On the deck a knob's light is its side's colour, orange or cyan (Wiley, Dec 21: "The color should just be the
        // orange or cyan lane color"): the underglow is drawn in it. A knob lit yellow by LEARN stays yellow.
        if (litCol != col::yellow) litCol = Colour (cfgSide == 0 ? 0xffff921bu : 0xff2ae4e9u);
        if (recording) skin.recordKnob(cx,cy,size,knobCtl,Parts::kSmallPointer,0,litCol,0,v,-1);
        else if (!printing && !three) {
            const G::ScopedSaveState saved(g);
            const float scale=body/30.f;
            g.addTransform(juce::AffineTransform::scale(scale).translated(cx,cy));
            jumboDial(g,{-30,-20,60,60},v,{},litCol,false);
        }
        return;
    }
    if (kind == Kind::Bipolar) { a = std::min (v, 0.5f); b = std::max (v, 0.5f); }
    else if (kind == Kind::List)
    {
        const int n = std::max (2, steps), m = (int) std::lround (v * (float) (n - 1));
        const float per = n <= 16 ? 1.0f / 16.0f : 1.0f / (float) n;
        a = (float) m * per; b = a + per;
    }
    else b = v;
    if (lit && recording)
    {
        skin.recordKnob (cx, cy, size, knobCtl, (int) kind, steps, knobCtl >= 0 ? knobLight : litCol, a, b, target >= 0.0f ? juce::jlimit (0.0f, 0.9999f, target) : -1.0f);
        return;
    }
    if (lit)
    {
        // The knob as modelled: a dark cap in a ring of sixteen lights. The lights say where it stands.
        skin.knob (g, cx, cy, size);
        if (b - a > 0.0005f) skin.ringLit (g, cx, cy, size, a, b, litCol);
        if (kind == Kind::Bipolar) { g.setColour (tone (col::black)); g.fillRect (cx - 1.0f, cy - body - 4.5f, 2.0f, 3.5f); }       // its middle, printed on the plate
        if (target >= 0.0f && ! printing)       // (in 3D the light it is going to is lit instead)
        {
            const float an = pi + juce::jlimit (0.0f, 1.0f, target) * 2.0f * pi, sx = std::sin (an), cs = -std::cos (an);
            const float r0 = size >= 40 ? 12.0f : 8.3f;
            g.setColour (col::lit);
            g.drawLine (cx + sx * r0, cy + cs * r0, cx + sx * (body - 0.5f), cy + cs * (body - 0.5f), 3.0f);
        }
        return;
    }
    g.setColour (col::black);
    g.fillEllipse (cx - body, cy - body, body * 2, body * 2);
    juce::Path ring;
    ring.addPieSegment (cx - ro, cy - ro, ro * 2, ro * 2, 0.0f, pi * 2.0f, ri / ro);
    g.setColour (col::unlit);
    g.fillPath (ring);
    if (b - a > 0.0005f)
    {
        juce::Path p;
        p.addPieSegment (cx - ro, cy - ro, ro * 2, ro * 2, pi + a * 2.0f * pi, pi + b * 2.0f * pi, ri / ro);
        g.setColour (litCol);
        g.fillPath (p);
    }
    g.setColour (col::black);
    for (int k = 0; k < 16; ++k)
    {
        const float an = (float) k * seg, sx = std::sin (an), cs = -std::cos (an);
        g.drawLine (cx + sx * (ri - 0.5f), cy + cs * (ri - 0.5f), cx + sx * (ro + 0.5f), cy + cs * (ro + 0.5f), size >= 40 ? 1.7f : 1.4f);
    }
    if (kind == Kind::Bipolar) { g.setColour (col::lit); g.fillRect (cx - 1.5f, cy - body, 3.0f, body - ro); }
    if (target >= 0.0f)
    {
        // where it is going: a mark across the ring
        const float an = pi + juce::jlimit (0.0f, 1.0f, target) * 2.0f * pi, sx = std::sin (an), cs = -std::cos (an);
        g.setColour (col::lit);
        g.drawLine (cx + sx * (ri - 2.0f), cy + cs * (ri - 2.0f), cx + sx * body, cy + cs * body, 3.0f);
    }
}

void Screen::hollow (G& g, float cx, float cy, float d, bool round)
{
    if (lit) { skin.hollow (g, cx, cy, d, round); return; }
    g.setColour (col::sea);
    const R r (cx - d * 0.5f + 0.5f, cy - d * 0.5f + 0.5f, d - 1.0f, d - 1.0f);
    if (round) g.drawEllipse (r, 1.0f); else g.drawRect (r, 1.0f);
}

void Screen::key (G& g, R r, Colour fill, float border, bool on)
{
    // Where it stands. Under the hand (the press began on it, on this page) it is all the way in,
    // whatever kind of key it is; latched on, it sits low and stays; otherwise it is up.
    const bool held = border > 2.5f || (mouseIsDown && drag.kind != 0 && drag.page == (int) page && r.translated (shift, 0.0f).contains (drag.start));
    if (lit) skin.key (g, r, cap (fill), held ? Parts::kHeld : on ? Parts::kOn : Parts::kUp);
    else flatKey (g, r, fill, border);
    capsDrawn[(size_t) keysAt] = { r, lit ? cap (fill) : fill == col::white ? tone (fill) : fill };      // (for what is printed on it: text)
    keysAt = (keysAt + 1) % kKeysKept;
    if (inkWatch) inkCaps.push_back ({ r, lit ? cap (fill) : fill == col::white ? tone (fill) : fill });
}

// An action's key is down while the hand is on it, and for a moment after the action is done from
// somewhere else (a key on the keyboard): a press is seen whoever made it.
bool Screen::pressed (int a) const
{
    return (mouseIsDown && drag.kind == hAct && drag.a == a) || (tapAct == a && juce::Time::getMillisecondCounter() - tapAt < kTapMs);
}

void Screen::flatKey (G& g, R r, Colour fill, float border)
{
    g.setColour (tone (col::black)); g.fillRect (r);
    g.setColour (fill == col::white ? tone (fill) : fill); g.fillRect (r.reduced (border));
}

void Screen::window (G& g, R r, Colour glass)
{
    if (lit) skin.window (g, r.reduced (1.0f), this->glass (glass));
    else { g.setColour (glass); g.fillRect (r); }
}

void Screen::tag (G& g, R r, const String& s)
{
    if (! vis (g, r)) return;
    window (g, r, col::black);
    text (g, s, r, fLegend, col::lit);
}

// A panel's name. Lit, it is a dark display with light letters, as on the model's module.
float Screen::title (G& g, float x, float y, const String& s, bool inFront)
{
    // (in front it is lit up, as the active lane's name is)
    const bool darkPlate = lit != inFront;
    return plate (g, x, y, s, fLegend, 8, darkPlate ? col::black : lit ? col::lit : col::white, darkPlate ? col::lit : col::black);
}

// Where one of the pointer's stops stands on the screen: the most of it that shows (the rows go
// round while CONFIG is open, and a panel can be drawn twice, part of it at each edge).
void Screen::stopAt (int stop, R drawn)
{
    if (! collect || stop < 0 || stop >= Session::kPlaces) return;
    auto& at = stopRects[(size_t) stop];
    if (drawn.getWidth() * drawn.getHeight() > at.getWidth() * at.getHeight()) at = drawn;
}

Screen::R Screen::frontBox() const
{
    R box = stopRects[(size_t) Session::placeOf (ses.stopNow())];
    if (cfgOpen && ! cfgRect.isEmpty()) box = box.isEmpty() ? cfgRect : box.getUnion (cfgRect);
    return box.isEmpty() ? box : box.expanded (10.0f).getIntersection (R (0, 0, vw(), vh()));
}

void Screen::card (G& g, R r, bool selected)
{
    if (lit)
    {
        skin.panel (g, r, tone (col::putty));
        if (selected) { g.setColour (tone (col::black)); g.drawRoundedRectangle (r.reduced (3.0f), 5.0f, 3.0f); }
        return;
    }
    g.setColour (col::black); g.fillRect (r);
    g.setColour (col::putty); g.fillRect (r.reduced (selected ? 4.0f : 1.0f));
}

void Screen::lamp (G& g, float cx, float cy, Colour fill, float d)
{
    if (lit) { skin.lamp (g, cx, cy, fill == col::putty ? col::green : fill, d, fill != col::putty); return; }
    g.setColour (col::black); g.fillEllipse (cx - d * 0.5f, cy - d * 0.5f, d, d);
    g.setColour (fill); g.fillEllipse (cx - d * 0.5f + 2, cy - d * 0.5f + 2, d - 4, d - 4);
}

void Screen::slide (G& g, R r, int place, Colour floor, bool on)
{
    if (lit) { skin.slide (g, r, floor, place, on); return; }
    g.setColour (col::black); g.fillRoundedRectangle (r, 2.6f);
    g.setColour (floor); g.fillRoundedRectangle (r.reduced (1.5f), 2.0f);
    g.setColour (col::black); g.fillRoundedRectangle (Skin::slideCap (r, place), 2.2f);
}

void Screen::readout (G& g, R r, const String& label, const String& value)
{
    if (! vis (g, r)) return;
    window (g, r, col::white);
    text (g, label, R (r.getX() + 8, r.getY() + 3, r.getWidth() - 10, 15), fNote, col::black, juce::Justification::centredLeft);
    text (g, value, R (r.getX() + 8, r.getY() + 16, r.getWidth() - 10, r.getHeight() - 18), fRead, col::black, juce::Justification::centredLeft);
}

void Screen::panel (G& g, R r, Colour ground)
{
    if (! vis (g, r)) return;
    if (lit) { skin.panel (g, r, tone (ground)); return; }
    g.setColour (col::black); g.fillRect (r);
    g.setColour (ground); g.fillRect (r.reduced (1.0f));
}

void Screen::control (G& g, int ctl, float cellX, float y, float cellW, Colour litCol, int size, float legendH)
{
    const auto& c = eng.control (ctl);
    const float cxm = cellX + cellW * 0.5f, cym = y + 20.0f;
    const R kr (cxm - 20, y, 40, 40);
    if (! c.used) { if (vis (g, kr)) hollow (g, cxm, cym, 40, true); return; }
    const float v = shownOf (ctl);          // (a knob of the lane whose step is at LEARN stands where that step has it)
    if (vis (g, R (cellX - 10, y, cellW + 20, 43 + legendH)))
    {
        if (seen (g, lit ? kr : R (cellX - 10, y, cellW + 20, 43 + legendH))) lastShown[(size_t) ctl] = v;        // (only what was drawn: a change that was not is still owed a repaint)
        if (c.kind == Kind::Toggle) key (g, kr, v > 0.5f ? col::green : col::putty, 2.0f, v > 0.5f);
        else if (c.kind == Kind::Hold) key (g, kr, col::yellow, v > 0.5f ? 8.0f : 2.0f);
        else
        {
            knobCtl = ctl; knobLight = litCol;
            // (at LEARN, a knob the step holds a difference on is lit yellow, and the lane's own setting is marked on it)
            if (eng.teachHolds (ctl)) knob (g, cxm, cym, size, v, c.kind, c.steps(), col::yellow, eng.target (ctl));
            else if (eng.isGliding (ctl)) knob (g, cxm, cym, size, v, c.kind, c.steps(), col::green, eng.target (ctl));
            else knob (g, cxm, cym, size, v, c.kind, c.steps(), litCol);
            knobCtl = -1;
        }
        if (info)
        {
            if (c.kind == Kind::Toggle) number (g, ctl, kr, inkOn (cap (v > 0.5f ? col::green : col::putty), col::black));
            else if (c.kind == Kind::Hold) number (g, ctl, kr, col::black);
            else number (g, ctl, R (cxm - 14, cym - 10 - (lit && ! three ? (size >= 40 ? 3.0f : 2.0f) : 0.0f), 28, 20), col::lit);       // (lit, the cap's top stands a little up the screen)
        }
        legend (g, cxm, y + (legendH < 20.0f ? 45.0f : 43.0f), c.label);
    }
    hit (kr.expanded (4, 2), c.kind == Kind::Toggle ? hToggle : c.kind == Kind::Hold ? hHold : hKnob, ctl, 0);
}

// CONFIG, MUTE and SOLO: three small lettered keys at the right of a header
void Screen::headKeys (G& g, float right, float y, int kind, int lane, int slot, int muteCtl, int soloCtl)
{
    const bool open = cfgOpen && cfg.kind == kind && (kind == 2 ? cfg.slot == slot : cfg.lane == lane && (kind == 0 || cfg.slot == slot));
    const Colour fills[3] = { open ? col::black : col::white, eng.shown (muteCtl) > 0.5f ? col::amber : col::putty, eng.shown (soloCtl) > 0.5f ? col::green : col::putty };
    static const char* const letters[3] = { "C", "M", "S" };
    for (int k = 0; k < 3; ++k)
    {
        const R kr (right - 72.0f + (float) k * 25.0f, y, 22, 22);
        if (vis (g, kr))
        {
            String letter (letters[k]);
            if (int ch = 0, num = 0; info && k > 0 && ccx::addressOf (k == 1 ? muteCtl : soloCtl, ch, num)) letter = String (num);      // INFO: its number
            key (g, kr, fills[k], 2.0f, k == 0 ? open : eng.shown (k == 1 ? muteCtl : soloCtl) > 0.5f);
            textRaw (g, letter, kr, fLbl, inkOn (cap (fills[k]), k == 0 && open ? col::lit : col::black));
            if (k == 1 && seen (g, kr)) lastShown[(size_t) muteCtl] = eng.shown (muteCtl);
            if (k == 2 && seen (g, kr)) lastShown[(size_t) soloCtl] = eng.shown (soloCtl);
        }
        if (k == 0) hit (kr.expanded (1), hConfig, kind, lane * 8 + slot);
        else hit (kr.expanded (1), hToggle, k == 1 ? muteCtl : soloCtl);
    }
}

void Screen::actKey (G& g, int a, float cellX, float y, float cellW, const String& label, Colour fill, float legendGap, bool present, bool on)
{
    const R kr (cellX + (cellW - 40) * 0.5f, y, 40, 40);
    if (! present) { if (vis (g, kr)) hollow (g, kr.getCentreX(), kr.getCentreY(), 40, false); return; }
    if (vis (g, R (cellX - 10, y, cellW + 20, 62)))
    {
        // (held: it goes dark and fills with light from the left, and what it does is done when it is full. On the 3D stage the stage lights it.)
        const float f = holdFill (a);
        key (g, kr, f > 0.0f ? fill.darker (0.55f) : fill, pressed (a) ? 6.0f : 2.0f, on);
        if (f > 0.0f)
        {
            if (! (recording || printing))
            {
                juce::Graphics::ScopedSaveState ss (g);
                g.reduceClipRegion (kr.withWidth (kr.getWidth() * f).getSmallestIntegerContainer());
                if (lit) skin.key (g, kr, col::redLit, Parts::kHeld);
                else { g.setColour (col::redLit); g.fillRect (kr.reduced (2.0f)); }
            }
        }
        legend (g, kr.getCentreX(), y + 40 + legendGap, label);
    }
    hit (kr.expanded (3), hAct, a, 0);
}

// ----------------------------------------------------------------------------------------- INFO
void Screen::number (G& g, int ctl, R on, Colour ink)
{
    int ch = 0, num = 0;
    if (ccx::addressOf (ctl, ch, num)) textRaw (g, String (num), on, fLbl, ink);
}

float Screen::chan (G& g, float x, float y, int channel)
{
    if (! info) return 0.0f;
    return plate (g, x, y, "CH " + String (channel), fNote, 6, col::teal, col::lit);
}

juce::StringArray Screen::wrap (const String& s, const juce::Font& f, float width) const
{
    juce::StringArray lines, words;
    words.addTokens (s, " ", "");
    String line;
    for (auto& w : words)
    {
        const String longer = line.isEmpty() ? w : line + " " + w;
        if (line.isNotEmpty() && juce::GlyphArrangement::getStringWidth (f, longer) > width) { lines.add (line); line = w; }
        else line = longer;
    }
    if (line.isNotEmpty()) lines.add (line);
    return lines;
}

// A control: where it is, its name, what it does.
bool Screen::describe (int ctl, String& where, String& label, const char*& what) const
{
    what = nullptr;
    if (Session::isHandCfg (ctl))
    {
        const int l = Session::handCfgOf (ctl).lane;
        where = String (laneNumber (l)) + " " + lanes()[(size_t) l].name; label = ses.handLabel (ctl); what = help::param (lanes()[(size_t) l].module, Session::handCfgId (ctl));
        return true;
    }
    if (ctl < 0 || ctl >= cx::kCount) return false;
    label = eng.control (ctl).label;
    if (ctl >= cx::kSnap) return false;
    if (ctl == cx::kGlide)
    {
        label = "GLIDE";
        what = "HOW LONG A TURNED KNOB OR A RECALL TAKES TO GET THERE. SOUND KNOBS TRAVEL OVER THIS TIME, SETTING OFF ON THE NEXT BEAT WHILE THE CLOCK RUNS. OFF: AT ONCE.";
        return true;
    }
    if (ctl == cx::kTempo) { label = "TEMPO"; what = "60 TO 200 BPM: DRAG IT. FOLLOWING AN OUTSIDE CLOCK, THE TEMPO IS THAT CLOCK'S."; return true; }
    if (ctl == cx::kKey) { label = "KEY"; what = "THE KEY EVERY PITCHED LANE FOLLOWS: DRAG IT. THE PARTS MOVE WITH IT, AND THE STEPS SAY THE NOTES AS THEY SOUND. A NEW STEP IS THE KEY'S OWN NOTE."; return true; }
    if (cx::isMot (ctl))
    {
        static const char* const ids[cx::kMotKnobs] = { "wave", "speed", "knob", "amount" };
        where = "SNAPSHOT KNOBS, MOTION " + String ((ctl - cx::kMot) / cx::kMotKnobs + 1); what = help::param ("KNOBMOTION", ids[(ctl - cx::kMot) % cx::kMotKnobs]);
        return true;
    }
    if (ctl >= cx::kMaster)
    {
        static const char* const ids[5] = { "tape", "comp", "limit", "gain", "clip" };
        where = "MASTER"; what = help::param ("MASTER", ids[juce::jlimit (0, 4, ctl - cx::kMaster)]);
        return true;
    }
    if (ctl >= cx::kRetMS) { where = ctl - cx::kRetMS < 2 ? "RETURN A, THE DUB DELAY" : "RETURN B, THE SPACE"; what = help::param ("LANE", (ctl - cx::kRetMS) % 2 == 0 ? "mute" : "solo"); return true; }
    if (ctl >= cx::kPkG)
    {
        static const char* const ids[kPkGlobals] = { "amount", "clear", "speed", "returns" };
        where = "MASTER, POCKETS"; what = help::param ("POCKETS", ids[ctl - cx::kPkG]);
        return true;
    }
    if (ctl >= cx::kBus)
    {
        where = "MASTER, THE DRUM BUS"; what = help::param (drumBus().module, drumBus().cells[ctl - cx::kBus].param);
        return true;
    }
    if (ctl >= cx::kRet)
    {
        const int j = ctl - cx::kRet;
        const auto& fx = j < 4 ? returnA() : returnB ((j - 4) / 4);
        const auto& cell = fx.cells[j < 4 ? j : (j - 4) % 4];
        where = j < 4 ? "RETURN A, THE DUB DELAY" : "RETURN B, THE SPACE";
        if (cell.param != nullptr) what = help::param (fx.module, cell.param);
        return true;
    }
    const int l = ctl / cx::kPerLane, j = ctl % cx::kPerLane;
    const auto& d = lanes()[(size_t) l];
    where = String (laneNumber (l)) + " " + d.name;
    if (j == kSoundKnobs) what = help::param (d.module, ses.engine.lanePlaysNotes (l) ? "gate" : "decay");     // (the ninth: DECAY or GATE, as PLAYS has it)
    else if (j < kLaneKnobs) what = help::param (d.module, ses.engine.laneKnob (l, j).param);      // (the knob as the lane's model has it)
    else if (j == cx::kSendA) what = help::param ("LANE", "send_a");
    else if (j == cx::kSendB) what = help::param ("LANE", "send_b");
    else if (j == cx::kEqLow) what = help::param ("LANE", "eq_low");
    else if (j == cx::kEqMid) what = help::param ("LANE", "eq_mid");
    else if (j == cx::kEqHigh) what = help::param ("LANE", "eq_high");
    else if (j < cx::kGen)
    {
        const int slot = (j - cx::kIns) / kCells, cell = (j - cx::kIns) % kCells, type = eng.insertType (l, slot);
        if (type < 0) return false;
        const auto& fx = effects()[(size_t) type];
        where << ", " << fx.name;
        if (fx.cells[cell].param != nullptr) what = help::param (fx.module, fx.cells[cell].param);
    }
    else if (j < cx::kMute) { static const char* const ids[4] = { "hits", "rotate", "accents", "seed" }; what = help::param ("LANE", ids[j - cx::kGen]); }
    else if (j == cx::kMute) { label = "MUTE"; what = "SILENCES THE LANE."; }
    else if (j == cx::kSolo) { label = "SOLO"; what = "ONLY THE SOLOED LANES PLAY."; }
    else if (j < cx::kSeqMute)
    {
        const int slot = (j - cx::kInsMS) / 2, type = eng.insertType (l, slot);
        if (type >= 0) where << ", " << effects()[(size_t) type].name;
        label = (j - cx::kInsMS) % 2 == 0 ? "MUTE" : "SOLO";
        what = (j - cx::kInsMS) % 2 == 0 ? "PASSES THE EFFECT BY." : "PLAYS ONLY WHAT THE EFFECT ADDS.";
    }
    else if (j == cx::kSeqMute) { label = "SEQUENCER MUTE"; what = help::param ("LANE", "seq_mute"); }
    else if (j == cx::kDry) what = help::param ("LANE", "dry");
    else if (j == cx::kFl)
    {
        where << ", ITS FILL"; what = help::param ("LANE", "fill");
    }
    else if (j >= cx::kGr)
    {
        static const char* const ids[cx::kGrLane] = { "groove", "groove_amount", "groove_life", "groove_feel" };
        where << ", ITS GROOVE"; what = help::param ("LANE", ids[j - cx::kGr]);
    }
    else
    {
        static const char* const ids[kPkLane] = { "pk_home", "pk_width", "pk_hold", "pk_yield" };
        where << ", ITS POCKET"; what = help::param ("POCKETS", ids[j - cx::kPk]);
    }
    return true;
}

// Where MIDI finds a control, and what its values mean.
String Screen::midiOf (int ctl) const
{
    int ch = 0, num = 0;
    if (! ccx::addressOf (ctl, ch, num)) return "NOT ON MIDI.";
    if (ch >= 1 && ch <= kLanes) ch = laneNumber (ch - 1);          // (a device plays a lane on its number's channel)
    const auto& c = eng.control (ctl);
    String s = "MIDI: CHANNEL " + String (ch) + ", CC " + String (num) + (ch == e16::kFxChannel ? " (THE ACTIVE LANE'S)." : ".");
    if (c.kind == Kind::Bipolar) s << " 64 IS THE MIDDLE.";
    else if (c.kind == Kind::Toggle || c.kind == Kind::Hold) s << " 64 AND OVER IS ON.";
    else if (c.kind == Kind::List && c.steps() >= 2 && c.steps() <= 16)
    {
        s << " VALUES:";
        for (int i = 0; i < c.steps(); ++i) s << (i > 0 ? ", " : " ") << juce::roundToInt ((float) i * 127.0f / (float) (c.steps() - 1)) << " " << c.choices[i];
        s << ".";
    }
    return s;
}

// (SF-000) INFO's word on how a change of a lane instrument's control reaches a note that is sounding, where it is not at
// once and by itself (the parameter contract: the suite's Module.h, Reach)
juce::String Screen::reachSays (int lane, const juce::String& id) const
{
    const auto r = eng.reachOf (lane, id);
    const bool drum = ! eng.lanePlaysNotes (lane);
    if (r == sf::Reach::Next) return drum ? " FROM THE NEXT HIT: ONE THAT IS SOUNDING KEEPS WHAT IT WAS STRUCK WITH."
                                          : " FROM THE NEXT NOTE: ONE THAT IS SOUNDING KEEPS WHAT IT BEGAN WITH.";
    if (r == sf::Reach::Eased) return " HEARD AT ONCE: THE KEYS THAT ARE DOWN ARE PLAYED AGAIN AS IT NOW STANDS.";
    return {};
}

Screen::Tip Screen::tipFor (const Hit& h) const
{
    Tip t;
    String body, midi;
    bool below = false;                                 // a knob has its name under it: the box goes under that
    const int l = ses.activeLane;
    switch (h.kind)
    {
        case hKnob: case hToggle: case hHold: case hRead: case hHand:
        {
            String where, label; const char* what = nullptr;
            if (! describe (h.a, where, label, what)) return t;
            t.title = where.isEmpty() ? label : where + ": " + label;
            if (what != nullptr) body = what;
            if (h.a < kLanes * cx::kPerLane && h.a % cx::kPerLane < kLaneKnobs)
                body << reachSays (h.a / cx::kPerLane, eng.laneKnob (h.a / cx::kPerLane, h.a % cx::kPerLane).param);
            if (h.kind == hHand) body << reachSays (Session::handCfgOf (h.a).lane, Session::handCfgId (h.a)); else midi = midiOf (h.a);
            below = h.kind != hRead && h.a != cx::kGlide;
            break;
        }
        case hSnapKnob:
        {
            const auto& kn = ses.knobs[(size_t) h.a];
            int held = 0;
            for (auto id : kn.snaps) if (ses.findSnap (id) != nullptr) ++held;
            const bool stack = Session::isStack (h.a);
            t.title = String (stack ? "STACK KNOB " : "MACRO KNOB ") + String (h.a + 1) + (kn.name.isNotEmpty() ? ": " + kn.name : String());
            if (stack)
                body = "IT HOLDS " + String (held) + (held == 1 ? " SNAPSHOT" : " SNAPSHOTS") + ", IN THE ORDER THE MACRO DESIGNER SHOWS. "
                     + (ses.stackCue ? "CUE IS LIT: A TURN GOES THROUGH THEM IN THE HEADPHONES AND THE SET IS NOT TOUCHED. DOUBLE-CLICK: THE SET GOES TO THE ONE IT IS ON, OVER THE GLIDE TIME."
                                     : "CUE IS OUT: A TURN MORPHS THE SET FROM WHEREVER IT IS TOWARD THE NEXT ONE THE WAY THE KNOB IS GOING, AND ON TO THE ONE AFTER. DOUBLE-CLICK: ALL THE WAY TO THE NEAREST.")
                     + " IT TURNS FINELY, A CLICK AT A TIME OF ITS 127 (SHIFT: FAST), AND ITS TAG SAYS WHERE IT IS AT: THE FIGURE TO COME BACK TO.";
            else
                body = (kn.ties() == 0 ? String ("TIED TO NOTHING YET: LEARN, IN THE MACRO DESIGNER, TIES IT TO KNOBS. ")
                                         : "TIED TO " + String (kn.ties()) + (kn.ties() == 1 ? " KNOB" : " KNOBS") + " (LEARN, IN THE MACRO DESIGNER, WHICH LISTS THEM). TURN IT AND EACH GOES ITS OWN WAY, FROM WHERE IT STANDS. ")
                     + (h.a == Session::kCueKnob ? String ("DOUBLE-CLICK (ITS PRESS ON THE E16): CUE, ON OR OFF.")
                                                 : String ("DOUBLE-CLICK: PAST HALF WAY, WHAT IT HAS PUSHED IS KEPT AND THE KNOB GOES HOME; SHORT OF IT, THEY GO BACK."));
            midi = "MIDI: CHANNEL 16. CC " + String (e16::kKnobCc + h.a) + " TURNS IT. CC " + String (e16::kPressCc + h.a) + " (64 AND OVER) IS ITS PRESS."
                 + (stack ? " CC " + String (ccx::kRecall + h.a) + " RECALLS THE ONE ITS VALUE NAMES: 1 THE FIRST IT HOLDS, " + String (std::max (2, held)) + " THE LAST. A VALUE SAID AGAIN DOES NOTHING; 0 IS NONE." : String());
            below = true;
            break;
        }
        case hInsSetup:
        {
            // one of an insert's own, under its lane's CONFIG
            Engine::Target it; int ii = 0;
            if (! insSetupOf (h.a, h.b, it, ii)) return t;
            const auto ips = eng.setupParams (it);
            const auto& sp = ips[(size_t) ii];
            const auto& fx = effects()[(size_t) eng.insertType (it.lane, it.slot)];
            t.title = String (fx.name) + ": " + (sp.group.startsWith ("MOTION") ? sp.group + " " : String()) + sp.name;
            if (const char* what = help::param (fx.module, sp.id.toRawUTF8())) body = what;
            body << (body.isEmpty() ? "" : " ") << (sp.kind == Kind::Toggle ? "CLICK TO SWITCH IT." : sp.kind == Kind::List ? "CLICK FOR ITS LIST, OR DRAG UP AND DOWN." : "DRAG UP AND DOWN (SHIFT: FINELY).");
            midi = "KEPT IN SNAPSHOTS.";
            below = true;
            break;
        }
        case hSetup:
        {
            // a CONFIG control: what it is, in the box it is in
            if (h.a >= (int) cfgParams.size()) return t;
            const auto& sp = cfgParams[(size_t) h.a];
            const char* module = cfg.kind == 0 ? lanes()[(size_t) cfg.lane].module
                               : cfg.kind == 1 ? (eng.insertType (cfg.lane, cfg.slot) >= 0 ? effects()[(size_t) eng.insertType (cfg.lane, cfg.slot)].module : nullptr)
                               : cfg.kind == 3 ? drumBus().module : cfg.kind == 4 ? "GLUE" : cfg.kind == Engine::kMixPage ? nullptr
                               : (cfg.slot == 0 ? returnA() : returnB (eng.spaceModel())).module;
            t.title = (sp.group.isNotEmpty() && sp.group != "SOUND" && sp.group != "EFFECT" ? sp.group + ": " : String()) + sp.name;
            if (const char* what = module != nullptr ? help::param (module, sp.id.toRawUTF8()) : nullptr) body = what;
            if (cfg.kind == 0) body << reachSays (cfg.lane, sp.id);
            if (cfg.kind == Engine::kMixPage && Engine::mixOfId (sp.id) >= 0)
            {
                const int k = Engine::mixOfId (sp.id);
                t.title = "MIX: " + sp.name;
                body = k < kLanes ? "THIS LANE'S FADER: ITS LEVEL IN THE MIX, AFTER ITS INSERTS, ITS EQ AND ITS POCKET, AND BEFORE ITS SENDS AND THE DRUM BUS (THE LANE'S OWN LEVEL KNOB IS THE INSTRUMENT'S, BEFORE ITS INSERTS, AND DRIVES THEM)."
                     : k == Engine::kMixBus ? "THE DRUM BUS'S FADER: THE LANES ON THE BUS, TOGETHER, AS THEY LEAVE IT FOR THE MIX."
                     : "THIS RETURN'S FADER: ITS LEVEL AS IT GOES INTO THE MIX.";
                body << " THREE QUARTERS UP IS AS IT COMES (0 DB); RIGHT UP IS +6 DB; RIGHT DOWN IS SILENCE. THE BAR BESIDE IT IS ITS LEVEL AFTER THE FADER. NOT A SNAPSHOT'S: THE MIX IS KEPT WITH THE SET.";
            }
            body << (body.isEmpty() ? "" : " ") << (sp.kind == Kind::Toggle ? "CLICK TO SWITCH IT." : sp.kind == Kind::Hold ? "HOLD IT DOWN." : "DRAG UP AND DOWN (SHIFT: FINELY). DOUBLE-CLICK: BACK TO WHERE IT STARTS.");
            midi = sp.kind == Kind::Hold ? String ("KEPT IN SNAPSHOTS. A KEY THAT IS HELD: NOT ON THE E16.")
                 : h.a < e16::kCfgPer * e16::kCfgPages ? "KEPT IN SNAPSHOTS. ON THE E16 WHILE CONFIG IS OPEN: PAGE CFG " + String (h.a / e16::kCfgPer + 1) + ", KNOB " + String (h.a % e16::kCfgPer + 1)
                                                             + " (CHANNEL " + String ((int) e16::kFxChannel) + ", CC " + String (e16::cfgCc (h.a)) + ")."
                                                       : h.a < e16::kCfgPer * 16 ? "KEPT IN SNAPSHOTS. ON THE E16 WHILE CONFIG IS OPEN: PAGE + PAST CFG 3, TO PAGE " + String (h.a / e16::kCfgPer + 1) + ", WHICH STANDS ON CFG 3'S KNOBS: KNOB " + String (h.a % e16::kCfgPer + 1) + "."
                                                       : String ("KEPT IN SNAPSHOTS. NOT ON THE E16: ITS CONFIG HOLDS THE FIRST 96.");
            below = true;
            break;
        }
        case hLow: case hEq: case hEqBand: case hEqType: case hEqLane:
            if (h.kind == hEqLane && lowView && h.a >= 0 && h.a < Engine::kGrooveRows)
            {
                // a row's key: its name, and (a lane's) its figures
                const auto& st = grStat[(size_t) h.a];
                auto sg = [] (double v) { return v < -0.05 ? String ("-") : String ("+"); };
                t.title = h.a < kLanes ? String (laneNumber (h.a)) + " " + lanes()[(size_t) h.a].name : String (h.a == kLanes ? "A DUB" : "B SPACE");
                body = "SHOWN OR HIDDEN IN THE GRAPH. ";
                if (h.a >= kLanes) body << "THE RETURN AS IT GOES INTO THE MIX, WITH ITS FADER: WHERE ITS ECHOES AND ITS TAIL LAND.";
                else if (st.n == 0) body << "NO NOTE OF IT STANDS OUT IN THE LAST BARS.";
                else
                {
                    body << "OVER THE LAST EIGHT BARS: HEARD " << sg (st.grid) << groove::figure (std::abs (st.grid)) << " MS FROM THE NEAREST SIXTEENTH, MOVING BY " << groove::figure (st.spread)
                         << "; HEARD " << sg (st.lag) << groove::figure (std::abs (st.lag)) << " MS AFTER IT IS STRUCK.";
                    if (st.clearN > 0) body << (st.clear >= 0.0 ? " GONE " + groove::figure (st.clear) + " MS BEFORE THE NEXT KICK." : " STILL SOUNDING " + groove::figure (-st.clear) + " MS INTO THE NEXT KICK.");
                }
                break;
            }
            if (h.kind == hEqLane && ! lowView && rig() && h.a >= 0 && h.a < kLanes)
            {
                t.title = String (laneNumber (h.a)) + " " + lanes()[(size_t) h.a].name;
                body = "CLICK: THIS LANE IS CHOSEN (ITS BANK'S), AND THE CURVE IS ITS OWN. EVERY LANE HAS ITS OWN EIGHT BANDS. SHIFT AND CLICK: ITS SHAPE SHOWN OR HIDDEN BEHIND THE CURVE (OTHERS: ALL OF THEM).";
                below = true;
                break;
            }
            if (h.kind == hLow || (h.kind == hEqLane && lowView))
            {
                t.title = "GROOVE";
                body = "THE LAST BAR, LEFT TO RIGHT, AND EVERY LANE AND BOTH RETURNS AS EACH REACHES THE MIX, OVER ONE ANOTHER: THIS LANE IN WHITE, THE OTHERS IN THEIR COLOURS, A BIN A LITTLE OVER A MILLISECOND. THE KEYS DOWN THE LEFT SHOW OR HIDE A ROW (A AND B: DUB AND SPACE). "
                       "THIS LANE'S NOTES: A PALE TICK WHERE ONE IS STRUCK, A BRIGHT ONE WHERE IT IS HEARD (+MS AFTER), ONE AT THE FOOT WHERE IT IS GONE (30 DB DOWN). ITS FIGURES OVER THE LAST EIGHT BARS ARE IN THE TITLE: GRID (MS FROM THE NEAREST SIXTEENTH, ± HOW MUCH THAT MOVES), STEP (HOW LONG AFTER IT IS STRUCK), AND HOW LONG BEFORE THE NEXT KICK IT IS GONE. "
                       "THE YELLOW HANGING FROM THE TOP IS THIS LANE'S POCKET. DRAG ON THE BAR: DOWN, A DEEPER POCKET (ITS DEPTH); RIGHT, A LONGER ONE (ITS SHAPE). AFTER FX MAKES THE POCKET AFTER THE LANE'S EFFECTS AND EQ. "
                       "LOW: ONLY UNDER 200 HZ. BEAT: ONE BEAT ACROSS THE GRAPH. HISTORY: THIS LANE'S LAST EIGHT BARS, PALE BEHIND. FREEZE: A BAR HELD IN AMBER. MAP: ITS LAST 48 BARS. EQ: THE EQ AGAIN.";
                break;
            }
            t.title = "THE LANE'S EQ";
            body = "EIGHT BANDS. THE YELLOW LINE IS WHAT THE EQ DOES; THE WHITE SHAPE IS WHAT THIS LANE IS PLAYING, AND THE COLOURED SHAPES ARE WHAT EVERY OTHER LANE IS PLAYING: WHERE THEY LIE ON TOP OF EACH OTHER IS WHERE THEY FIGHT. "
                   "THE KEYS DOWN THE LEFT, A LANE EACH IN ITS OWN COLOUR, SHOW OR HIDE THAT LANE'S SHAPE; OTHERS SHOWS OR HIDES THEM ALL (WITH OTHERS OFF, A LANE'S KEY SHOWS THAT LANE ALONE). "
                   "DRAG A BAND'S POINT LEFT AND RIGHT FOR ITS FREQUENCY, UP AND DOWN FOR ITS GAIN (A CUT'S OR A NOTCH'S WIDTH); THE WHEEL IS ITS WIDTH; DOUBLE-CLICK A POINT TO PUT IT BACK, OR THE GRAPH TO PUT A FREE BAND THERE. "
                   "THE NUMBERED KEYS CHOOSE A BAND AND THE KEYS BESIDE THEM SAY WHAT IT IS: OFF, A BELL, A LOW OR HIGH SHELF, A LOW OR HIGH CUT (TWO ON ONE PLACE FOR A STEEPER ONE), A NOTCH. BANDS 1, 4 AND 7 ARE THE PANEL'S LOW, MID AND HIGH KNOBS. "
                   "BESIDE THE BAND'S NAME, WHAT THE EQ COSTS THE LANE OR ADDS TO IT: ITS LEVEL AFTER THE EQ AGAINST BEFORE IT, AS IT PLAYS. GROOVE PUTS EVERY LANE ACROSS THE BAR, AND THIS LANE'S POCKET, IN THE GRAPH'S PLACE. "
                   "A SNAPSHOT KEEPS ALL OF IT, AND THE E16 HAS IT ON THE LAST PAGES OF CONFIG.";
            below = true;
            break;
        case hPocket:
            t.title = String (laneNumber (h.a)) + " " + lanes()[(size_t) h.a].name + ": ITS POCKET";
            body = "THE YELLOW SHAPE IS THE PART OF THE SPECTRUM THAT IS THIS LANE'S OWN: AS TALL AS ITS HOLD. DRAG IT LEFT AND RIGHT TO MOVE IT (HOME), UP AND DOWN TO WIDEN IT (WIDTH); DOUBLE-CLICK: BACK TO WHERE IT STARTS. "
                   "THE PALE BARS ARE WHAT THE LANE IS PLAYING, BAND BY BAND, 31 HZ TO 16 KHZ; THE RED AT A BAR'S TOP IS WHAT POCKETS IS TAKING FROM IT NOW.";
            below = true;
            break;
        case hLane:
            t.title = String (laneNumber (h.a)) + " " + lanes()[(size_t) h.a].name;
            body = String (help::lane (h.a)) + " CLICK THE NAME TO MAKE IT THE ACTIVE LANE: THE INSERTS AND THE SEQUENCER STRIP SHOW IT.";
            midi = "MIDI: NOTES ON CHANNEL " + String (laneNumber (h.a)) + " PLAY IT, FROM ANY PORT. ITS KNOBS AND ITS INSERTS ARE ON THAT CHANNEL TOO.";
            break;
        case hConfig:
            t.title = "CONFIG";
            body = "OPENS THE PANEL OF WHAT IS SET ONCE: THE MODEL AND THE REST OF ITS SETTINGS. C AGAIN, X OR ESC CLOSES IT.";
            break;
        case hInsHead:
        {
            const int type = eng.insertType (l, h.a);
            t.title = "INSERT " + String (h.a + 1) + " OF " + String (laneNumber (l)) + " " + lanes()[(size_t) l].name + ": " + (type >= 0 ? effects()[(size_t) type].name : "EMPTY");
            body = (type >= 0 ? String (help::effect (effects()[(size_t) type].name)) + " " : String()) + "CLICK THE NAME FOR THE LIST OF WHAT THE SLOT CAN BE, UP IN PLACE OF ITS KNOBS, THEN THE ONE YOU WANT. THE NAME AGAIN PUTS THE LIST AWAY.";
            midi = "MIDI: CHANNEL " + String (laneNumber (l)) + ", CC " + String (ccx::kIns + h.a * kCells) + " TO " + String (ccx::kIns + h.a * kCells + kCells - 1) + ": ITS EIGHT PLACES, WHATEVER EFFECT IS IN IT.";
            break;
        }
        case hInsPick:
            t.title = "INSERT " + String (h.a + 1) + " OF " + String (laneNumber (l)) + " " + lanes()[(size_t) l].name + ": " + (h.b > 0 ? effects()[(size_t) (h.b - 1)].name : "EMPTY");
            body = h.b > 0 ? String (help::effect (effects()[(size_t) (h.b - 1)].name)) + " CLICK TO PUT IT IN THE SLOT, AS IT STARTS OUT." : String ("CLICK TO EMPTY THE SLOT.");
            break;
        case hLock:
            t.title = "LOCK, STEP " + String (h.a + 1);
            body = "WHAT THIS STEP PLAYS DIFFERENTLY FROM THE LANE. LEFT, LEARN (YELLOW): THE LANE GOES ON PLAYING AS IT IS SET, AND ITS KNOBS NOW SHOW AND SET THIS STEP: TURN ONE AND THE STEP KEEPS THE DIFFERENCE, HEARD WHEN THE STEP PLAYS. A DOUBLE-CLICK ON A KNOB MAKES THE STEP FORGET IT. RIGHT, LOCKED (GREEN): THE KNOBS ARE THE LANE'S AGAIN AND THE STEP PLAYS WHAT IT LEARNT, FOR ITS GATE; WHERE THE NOTE BEFORE RUNS INTO IT, THE KNOBS SLIDE THERE OVER THE FIRST HALF OF THE STEP. MIDDLE, OFF: THE STEP PLAYS AS THE LANE IS SET, AND KEEPS WHAT IT LEARNT FOR LATER. A DOUBLE-CLICK ON THE SWITCH CLEARS IT: THE STEP FORGETS ALL IT LEARNT AND KEEPS ITS NOTE. THE KNOBS THAT CAN BE LEARNT ARE THE LANE'S TWELVE, ITS SENDS, LOW MID HIGH AND ITS INSERTS' KNOBS. ONE STEP IS AT LEARN AT A TIME. A STEP PUT OUT FORGETS IT ALL.";
            break;
        case hStep:
            t.title = "STEP " + String (h.a + 1);
            body = "CLICK: LIGHT AND SELECT IT; LIT AND SELECTED, PUT IT OUT. DRAG UP OR DOWN: VELOCITY. DRAG LEFT OR RIGHT: GATE (PAST THE STEP'S EDGE IT RUNS ON, AND TIES INTO THE NEXT LIT STEP).";
            midi = "ON THE E16'S SEQ PAGE THE CHOSEN STEP IS SIX KNOBS: STEP GOES THROUGH THE PATTERN (PRESSED: LIT, OR OUT), AND VEL, GATE, RATCH, NOTE AND OCT ARE THAT STEP'S. CHANNEL " + String ((int) e16::kFxChannel) + ", CC " + String ((int) e16::kStepCc) + " TO " + String ((int) e16::kStepCc + 5) + ".";
            break;
        case hRackKeep:
            t.title = "KEEP: THE STACK";
            body = "KEEPS THE CHOSEN STACK KNOB'S SNAPSHOTS AS A STACK, UNDER THE KNOB'S NAME: A COPY, EACH SNAPSHOT WITH THE PARTS IT TAKES. KEPT AGAIN UNDER THE SAME NAME, IT IS THE SAME ONE AS IT IS NOW.";
            break;
        case hArrTrans:
            t.title = h.b == 0 ? "A LEAD-IN INTO THIS PART" : "A HIT ON THIS PART";
            body = String (h.b == 0 ? "LIT: WHEN THE ARRANGEMENT PLAYS, A LEAD-IN IS SET OFF BY ITSELF THAT ENDS ON THIS PART'S BAR LINE. IT STARTS THE TRANSITION'S BARS BEFORE THAT LINE, OR WHEN THE PART BEFORE BEGINS IF THAT ONE IS SHORTER. "
                                    : "LIT: WHEN THE ARRANGEMENT PLAYS, A HIT LANDS ON THIS PART'S BAR LINE, BY ITSELF. ")
                   + "AMBER: THE SOUND THE BAR'S PLATES SAY. GREEN: A FILE OF THIS PART'S OWN. DROP A SOUND FILE ON THE PLATE TO GIVE IT ONE; A PRESS STEPS THROUGH ITS OWN FILE, THE BAR'S SOUND, AND OFF. DRAG IT UP OR DOWN FOR ITS LEVEL IN THIS PART, -24 TO +12 DB BESIDE THE TRANSITION'S LEVEL (SAID ON IT WHEN IT IS NOT NOUGHT)."
                   + (h.a < (int) ses.arrangement.size() ? " NOW " + String (h.b == 0 ? ses.arrangement[(size_t) h.a].inDb : ses.arrangement[(size_t) h.a].hitDb) + " DB." : String())
                   + (h.a < (int) ses.arrangement.size() && (h.b == 0 ? ses.arrangement[(size_t) h.a].inFile : ses.arrangement[(size_t) h.a].hitFile).isNotEmpty()
                        ? " ITS OWN: " + juce::File (h.b == 0 ? ses.arrangement[(size_t) h.a].inFile : ses.arrangement[(size_t) h.a].hitFile).getFileName().toUpperCase() + "." : String());
            break;
        case hLibTab:
            t.title = String ("THE SHELF: ") + (h.a == 0 ? "STACKS" : h.a == 1 ? "KNOBS" : h.a == 2 ? "MODULES" : "ARRANGEMENTS");
            body = h.a == 0 ? "THE STACKS, EACH A PILE IN ITS POCKET: CHIPS IN AN ORDER, UNDER A NAME. A STACK HOLDS REFERENCES: ONE CHIP CAN BE IN MANY. THE LAST POCKET IS A NEW ONE."
                 : h.a == 1 ? "THE KNOBS KEPT BY THEMSELVES: A STACK KNOB IS A PILE WITH A KNOB ON ITS RIM, A MACRO KNOB A CAP ON ITS BASE. THEY ARE KEPT FROM MACROS (KEEP KNOB)."
                 : h.a == 2 ? "THE MODULES KEPT: EACH A WHOLE SET OF THE SNAPSHOT KNOBS, FOUR MACRO KNOBS OVER TEN STACK KNOBS. THE ONE IN THE CHASSIS IS GREEN."
                            : "THE ARRANGEMENTS KEPT: EACH A RAIL, ITS PARTS AS LONG AS THEIR BARS. THE ONE ON THE ARRANGEMENT'S PAGE IS GREEN.";
            break;
        case hWell:
            t.title = h.a == 0 ? "THE BIN: ALL CHIPS" : h.a == 1 ? "A STACK" : h.a == 2 ? "A KNOB KEPT" : h.a == 3 ? "A MODULE" : h.a == 4 ? "AN ARRANGEMENT" : "A NEW STACK";
            body = h.a == 0 ? "EVERY CHIP, ONCE: THE LIBRARY ITSELF. PRESSED: WHATEVER WAS OPEN IS PUT AWAY AND THE BENCH IS THE BIN."
                 : h.a == 1 ? "A PILE OF REFERENCES TO CHIPS: THE TOP ONE SHOWS ITS FACE, AND EVERY ONE ITS EDGE. PRESSED: OPEN, ITS CHIPS OUT ON THE BENCH IN ORDER, TO ADD TO, TAKE FROM AND MOVE. A CHIP CARRIED ONTO IT GOES IN. RINGED: IT HOLDS THE CHIP IN HAND."
                 : h.a == 5 ? "PRESSED: A NEW STACK, EMPTY, OUT ON THE BENCH TO BE FILLED. A CHIP CARRIED ONTO IT STARTS ONE."
                            : "PRESSED: OPEN. WHAT IT HOLDS IS LAID OUT ON THE BENCH, AND THE KEYS ON THE STRIP ARE FOR IT.";
            break;
        case hRowCard:
            t.title = "A CHIP OF THE OPEN STACK";
            body = "PRESSED: IN HAND, AND HEARD IN THE HEADPHONES WITH THE PARTS IT TAKES HERE. CARRIED ALONG THE ROW: MOVED. OFF THE ROW: OUT OF THIS STACK (IT STAYS IN THE BIN). ONTO ANOTHER POCKET: INTO THAT STACK TOO. TWICE, QUICKLY: TO THE SET.";
            break;
        case hRowKey:
            t.title = h.b < kLanes ? "LANE " + String (laneNumber (h.b)) + " " + lanes()[(size_t) h.b].name : h.b == kLanes ? String ("R: THE RETURNS") : h.b == kLanes + 1 ? String ("B: THE DRUM BUS") : h.b == kLanes + 2 ? String ("K: THE KEY") : h.b == kLanes + 3 ? String ("N: ITS NOTES") : String ("M: ITS MODELS AND SAMPLES");
            body = h.b == kLanes + 4 ? kBlendKeySays
                 : h.b == kLanes + 3 ? "LIT: A KNOB COMING TO THIS CHIP BRINGS ITS NOTES. OUT: THE SOUND ALONE, AND EVERY SEQUENCER STAYS AS IT IS."
                                     : "LIT: THIS CHIP TAKES THAT PART OF THE RIG IN THIS STACK. OUT: THE PART STAYS AS IT IS. HEARD AT ONCE, IF IT IS THE ONE IN THE HEADPHONES.";
            break;
        case hBenchChip:
            t.title = "A CHIP";
            body = "PRESSED: HEARD IN THE HEADPHONES WITH THE PARTS IT TAKES HERE; PRESSED AGAIN, IT STOPS. TWICE, QUICKLY (OR RECALL): TO THE SET.";
            break;
        case hTieEd:
            if (h.b >= 2)
            {
                static const char* const titles[] = { "ITS SHAPE", "BACK", "THE WAY BETWEEN", "DRAG IT", "A HANDLE", "THE PICTURE OF IT", "THIS SHAPE" };
                static const char* const says[] = { "WHICH STRETCH OF THE FADER THIS ANSWERS TO, WHAT IT ADDS AT EITHER END, AND THE WAY BETWEEN. LIT: IT IS NOT A PLAIN LINE FROM NOTHING.", "BACK TO EVERYTHING THIS MACRO MOVES.",
                    "LINEAR: EVEN. SLOW START: LITTLE AT FIRST. SLOW END: LITTLE AT LAST. SMOOTH: BOTH. POINTS: AS YOU DRAW IT.", "UP OR DOWN; WITH SHIFT, FINELY. BEFORE THE FADER GETS TO THE FIRST PLACE IT ADDS WHAT IT DOES AT THE START; PAST THE SECOND, WHAT IT DOES AT THE END.",
                    "DRAG IT ANYWHERE BETWEEN ITS NEIGHBOURS. WITH SHIFT, FINELY.", "THE FADER'S TRAVEL ACROSS, WHAT IS ADDED UP AND DOWN. THE WHITE LINE IS WHERE THE FADER IS. MADE OF POINTS, A PRESS PUTS ONE THERE.", "RESET: A PLAIN LINE AGAIN. COPY AND PASTE: TO ANOTHER OF ITS TARGETS, OR ANOTHER MACRO'S. UNDO AND REDO: WHILE THIS IS OPEN." };
                t.title = titles[juce::jlimit (0, 6, h.b - 2)]; body = says[juce::jlimit (0, 6, h.b - 2)]; break;
            }
            t.title = h.b == 1 ? "TAKE THIS TIE OUT" : "HOW FAR";
            body = h.b == 1 ? "THE KNOB NO LONGER MOVES THIS. NOTHING ELSE IT IS TIED TO CHANGES. LEARN TIES IT AGAIN."
                            : "HOW FAR THE KNOB'S FULL TURN TAKES THIS, IN HUNDREDTHS OF ITS TRAVEL, UP (+) OR DOWN (-). DRAG UP OR DOWN TO CHANGE IT (DEPTH SCALES THEM ALL). A STEP'S VELOCITY: WHAT IS ADDED TO THE STEP'S OWN; AT -100 A STEP AT FULL IS SILENT.";
            break;
        case hTie:
            t.title = "A TIE";
            body = "A KNOB OF THE RIG THIS MACRO KNOB MOVES, AND HOW FAR ITS FULL TURN TAKES IT, IN HUNDREDTHS OF THAT KNOB'S TRAVEL (DEPTH, IN MACROS, SCALES THEM ALL). PRESSED: THE CHOSEN ONE, AND TAKE OUT UNTIES IT. DRAGGED UP OR DOWN: HOW FAR. A NEW TIE IS MADE WITH LEARN, IN MACROS, ON THE MODULE IN THE CHASSIS.";
            break;
        case hModKnob:
            t.title = "A KNOB OF THE MODULE";
            body = "PRESSED: WHAT IT HOLDS IS LAID OUT UNDER THE ROW. A STACK KNOB: ITS PILE, IN ORDER. A MACRO KNOB: THE KNOBS IT IS TIED TO. IN THE LIBRARY BOTH ARE CHANGED THERE.";
            break;
        case hArrFill:
            t.title = "FILL";
            body = "A FILL INTO THIS PART: THE LAST QUARTER, HALF OR WHOLE BAR BEFORE ITS BAR LINE, THE RIG PLAYS EACH LANE'S FILL (ROLL, DOUBLE, STUTTER, DROP: THE PLATE IN THE LANE'S SEQUENCER STRIP; A LANE ON NONE PLAYS ON). PRESSED: NONE, 1/4, 1/2, 1 BAR. PRINT PLAYS IT TOO.";
            break;
        case hArrKey:
            t.title = h.b < kLanes ? "LANE " + String (laneNumber (h.b)) + " " + lanes()[(size_t) h.b].name : String ("A PART OF THE RIG");
            body = "BLACK: WHEN THE ARRANGEMENT REACHES THIS PART, THIS PART OF THE RIG COMES FROM ITS SNAPSHOT. AN EMPTY FRAME: IT STAYS AS IT IS THEN. 1 TO 11 ARE THE LANES, R THE RETURNS, B THE DRUM BUS, K THE KEY. N IS THE PART'S NOTES: BLACK, EACH LANE'S SEQUENCER IS GIVEN WHAT THE LANE WAS PLAYING IN THE SNAPSHOT; EMPTY, THE SEQUENCERS STAY AS THEY ARE. (THE LIBRARY'S NOTES KEY DOES NOT DECIDE THIS: IT IS FOR A RECALL MADE BY HAND.) HEARD AT ONCE WHILE THE PART IS IN THE HEADPHONES. PRINT TAKES IT THE SAME WAY.";
            break;
        case hSlot:
            t.title = "A SNAPSHOT OF THIS KNOB'S STACK";
            body = "PRESSED: HEARD IN THE HEADPHONES WITH THE PARTS IT TAKES HERE (AMBER: NOT ALL OF THEM), AND THE PLACE IS CHOSEN, SO ITS STACK IS IN THE COLUMN: ITS KEYS, ITS ORDER AND TAKING IT OFF ARE THERE.";
            break;
        case hPickKey:
            t.title = h.b < kLanes ? "LANE " + String (laneNumber (h.b)) + " " + lanes()[(size_t) h.b].name : String ("A PART OF THE RIG");
            body = "ON THE SNAPSHOT IN HAND (THE ONE LAST PRESSED): BLACK, THIS PART GOES WITH IT WHEN IT IS RECALLED, ADDED TO A STACK OR PUT IN THE ARRANGEMENT; AN EMPTY FRAME, IT DOES NOT (AND STAYS AS IT IS NOW). 1 TO 11 ARE THE LANES, R THE RETURNS, B THE DRUM BUS, K THE KEY. HEARD AT ONCE WHILE IT IS IN THE HEADPHONES.";
            break;
        case hFind:
            t.title = h.a == 0 ? "WHOSE ARE LISTED" : h.a == 1 ? "RECENT" : h.a == 2 ? "FITS NOW" : h.a == 3 ? "MORE" : h.a == 4 ? "LESS" : "FIND";
            body = h.a == 0 ? "EVERY SNAPSHOT, OR A STACK'S, AND HOW MANY ARE LISTED NOW. PRESSED: THE NEXT STACK, THEN EVERY SNAPSHOT AGAIN."
                 : h.a == 1 ? "THE NEWEST FIRST. PRESSED AGAIN: AS THEY ARE KEPT."
                 : h.a == 2 ? "NEAREST IN SOUND TO WHAT IS PLAYING, FIRST. THE SET IS LISTENED TO WHEN THIS IS PRESSED, AND THE LIST STAYS PUT UNTIL IT IS PRESSED AGAIN. ONLY SNAPSHOTS WITH A SOUND KEPT."
                 : h.a == 3 ? "A STEP UP IN ENERGY FROM WHAT IS PLAYING, THE NEAREST STEP FIRST: THE TWELVE NEAREST IT IN COLOUR. AS THE E16'S MORE KNOB."
                 : h.a == 4 ? "A STEP DOWN IN ENERGY FROM WHAT IS PLAYING, THE NEAREST STEP FIRST: THE TWELVE NEAREST IT IN COLOUR. AS THE E16'S LESS KNOB."
                 : "TYPE PART OF A NAME, THEN RETURN: ONLY SNAPSHOTS WHOSE NAMES HOLD IT ARE LISTED. PRESSED WHILE IT IS LIT: ALL OF THEM AGAIN.";
            break;
        case hKeptKeep:
            t.title = "SAVE COPY: THE KNOB";
            body = "KEEPS THE CHOSEN KNOB WITH THE KNOBS KEPT: A NEW ONE, AS IT IS NOW, UNDER A NAME OF ITS OWN (A NAME ALREADY KEPT IS FOLLOWED BY A NUMBER: NOTHING IS WRITTEN OVER). A MACRO KNOB WITH EVERY KNOB IT IS TIED TO AND HOW FAR IT TAKES EACH; A STACK KNOB WITH ITS SNAPSHOTS AND THEIR PARTS. THE INSPECTOR'S UPDATE WRITES OVER THE KNOB KEPT IT CAME FROM.";
            break;
        case hColKey:
            t.title = h.b == kLanes + 4 ? String ("M: ITS MODELS AND SAMPLES") : h.b == kLanes + 3 ? String ("N: ITS NOTES") : h.b < kLanes ? "LANE " + String (laneNumber (h.b)) + " " + lanes()[(size_t) h.b].name : String ("A PART OF THE RIG");
            body = h.b == kLanes + 4 ? kBlendKeySays
                 : h.b == kLanes + 3 ? "BLACK: WHEN THE KNOB COMES TO THIS SNAPSHOT (OR IS PRESSED ON IT), EACH LANE IT TAKES IS GIVEN WHAT THAT LANE WAS PLAYING IN THE SNAPSHOT, ON THE NEXT BAR LINE: AS A PART OF THE ARRANGEMENT WITH N LIT. AN EMPTY FRAME: THE NOTES STAY AS THEY ARE, AND ONLY THE SOUND FOLLOWS THE KNOB."
                                     : "BLACK: THIS SNAPSHOT TAKES THIS PART OF THE RIG WHEN THE KNOB COMES TO IT, IS PRESSED ON IT, OR PLAYS IT IN THE HEADPHONES. AN EMPTY FRAME: THE PART STAYS AS IT IS. 1 TO 11 ARE THE LANES, R THE RETURNS, B THE DRUM BUS, K THE KEY.";
            break;
        case hPageSel:
            t.title = "STEPS " + String (h.a * 16 + 1) + " TO " + String (h.a * 16 + 16);
            body = "A PAGE OF THE PATTERN. CLICK TO SEE ITS 16 STEPS (THE LEFT AND RIGHT ARROW KEYS TOO).";
            break;
        case hLen:
            t.title = "LENGTH";
            body = "THE PATTERN'S LENGTH, 1 TO 128 STEPS.";
            midi = "MIDI: CHANNEL " + String ((int) e16::kFxChannel) + ", CC " + String ((int) e16::kLenCc) + " (THE ACTIVE LANE'S). THE VALUE AND ONE IS THE STEPS.";
            below = true;
            break;
        case hAct:
        {
            struct A { int a; const char* title; const char* body; };
            static const A acts[] = {
                { aRun, "RUN", "STARTS AND STOPS THE CLOCK (THE SPACE BAR TOO)." },
                { aPanic, "PANIC", "SILENCES EVERY VOICE AND TAIL." },
                { aModules, "MODULES", "THE MODULES KEPT ON THE INSTRUMENT: EACH A SET OF KNOBS (FOUR MACRO KNOBS, TEN STACK KNOBS) UNDER A NAME, ONE FOR EACH SET YOU PLAY. THE ONE IN THE CHASSIS IS ALWAYS ONE OF THEM, AND WHAT YOU CHANGE CHANGES IT. PRESSED AGAIN: BACK TO THE KNOB." },
                { aNewTrack, "NEW", "HELD UNTIL IT IS FULL OF LIGHT: A NEW TRACK. THE RIG AS IT STARTS: NO STEPS, NO EFFECTS IN THE RACKS, EVERY KNOB WHERE THE RIG STARTS IT, EVERY MUTE AND SOLO OUT, THE MACRO KNOBS AT REST. TEMPO, THE MASTER, THE SNAPSHOT MODULE'S KNOBS AND THE LIBRARY STAY. TAKE A SNAPSHOT FIRST IF WHAT IS PLAYING IS WORTH KEEPING." },
                { aAudio, "SETUP", "WHAT IS SET ONCE, BEFORE THE SET: THE INTERFACE, ITS OUTPUTS AND BUFFER, MIDI AND THE CLOCK, FULL SCREEN, THE 3D VIEW'S LOOK (LIT, OR IN OUTLINE FOR A CAMERA AND A ROOM: GREEN OR RED ON BLACK, BLACK ON WHITE), AND THE COLOUR AND BRIGHTNESS OF THE GLOW UNDER THE CASE. (PHONES, UNDER ITS NAME, IS ITS OWN SMALL KEY.)" },
                { aRec, "REC", "PRESS TO START A TAKE; HOLD TO END IT. THE SET, EVERY LANE AND THE TWO RETURNS ARE RECORDED." },
                { aSnapshot, "SNAPSHOT", "KEEPS EVERYTHING ON THE MAIN SCREEN AS A NEW SNAPSHOT, WITH THE BARS IT WAS HEARD OVER." },
                { aLibrary, "LIBRARY", "THE SNAPSHOT LIBRARY: TAP TO RECALL, RENAME, HEAR ONE IN THE HEADPHONES." },
                { aMacros, "MODULE", "THE MODULE IN THE CHASSIS ON ITS OWN BENCH, IN THE LIBRARY (WHERE MACROS WAS): ITS FACE AS THE PBF4 HAS IT. 1 TO 4 ARE MACRO KNOBS: LEARN TIES ONE STRAIGHT TO OTHER KNOBS. 5 TO 12, 14 AND 15 ARE STACK KNOBS (13 AND 16 ARE THE E16'S LANE WHEEL AND OPEN, AND HOLD NONE): EACH HOLDS SNAPSHOTS IN AN ORDER (THE WEB LIBRARY IS WHERE STACKS ARE BUILT; ONE CAN BE MADE HERE TOO). A STACK'S SNAPSHOTS ARE ALSO WHAT RECALL (CC 80 TO 95 ON CHANNEL 16) PICKS FROM." },
                { aStackCue, "CUE", "HOW THE STACK KNOBS (5 TO 12, 14, 15) ARE PLAYED. OUT: A TURN MORPHS THE SET ITSELF, FROM WHEREVER IT IS TOWARD THE NEXT SNAPSHOT THE WAY THE KNOB IS GOING, THEN ON TO THE ONE AFTER; A PRESS GOES ALL THE WAY TO THE NEAREST. LIT: A TURN GOES THROUGH THE STACK IN THE HEADPHONES AND THE SET IS NOT TOUCHED; A PRESS MORPHS THE SET TO THE ONE THE KNOB IS ON, OVER THE GLIDE TIME. KNOB 4 PRESSED (HERE AND ON THE E16) IS THIS KEY." },
                { aMain, "MAIN", "BACK TO THE MAIN SCREEN." },
                { aStepRec, "REC", "RECORDS WHAT IS PLAYED INTO THIS LANE FROM OUTSIDE (THE OXI ONE ON THE LANE'S CHANNEL, ITS ARPEGGIATOR, A KEYBOARD) AS ITS STEPS, ON THE SIXTEENTHS, ONE TURN OF ITS SEQUENCE LONG (LENGTH: 16 STEPS IS A BAR, UP TO 128). PRESS: THE LANE'S STEPS GO QUIET AND THE TAKE BEGINS AT THE NEXT TURN, AS YOU HEAR IT (A DOWNBEAT PLAYED A HAIR EARLY IS STILL THE FIRST STEP). AT ITS END IT LOOPS. NOTES PLAYED TWICE IN A SIXTEENTH BECOME A RATCHET; A CHORD, ITS HIGHEST NOTE; A NOTE HELD, ITS GATE (LEGATO WHERE IT REACHES THE NEXT). PRESS AGAIN BEFORE IT BEGINS: GIVEN UP, THE STEPS AS THEY WERE; WHILE IT TAKES: IT STOPS THERE AND KEEPS WHAT WAS PLAYED. NOTHING PLAYED: THE STEPS AS THEY WERE. M IS LIFTED, SO THE TAKE PLAYS." },
                { aFillLane, "FILL", "HELD: THIS LANE PLAYS ITS FILL, FROM THE NEXT SIXTEENTH UNTIL IT IS LET GO (AND TO THE SIXTEENTH AFTER). WHAT IT PLAYS IS THE PLATE BESIDE IT. FILL UNDER RUN IS THE WHOLE RIG'S: EVERY LANE ITS OWN. A KEY ON A CONTROLLER: CC 29 ON THE LANE'S CHANNEL (CC 96 ON 16 FOR THE RIG), 127 HELD, 0 LET GO. AN ARRANGEMENT'S PART HAS A FILL INTO IT ON ITS CARD." },
                { aFillStyle, "FILL", "WHAT THIS LANE PLAYS THROUGH A FILL, FROM ITS OWN STEPS. ROLL: EVERY SIXTEENTH STRUCK, RISING IN RATCHETS AND IN WEIGHT (A SNARE ROLL). DOUBLE: EVERY SIXTEENTH STRUCK, THE EMPTY ONES SOFTER, A RATCHET AT THE END. STUTTER: THE FILL'S FIRST TWO SIXTEENTHS AGAIN AND AGAIN. DROP: NOTHING, AND WHAT SOUNDS ENDS (THE KICK GONE BEFORE THE ONE). NONE: IT PLAYS ON. PRESSED: THE NEXT. KEPT IN SNAPSHOTS." },
                { aFillRig, "FILL", "HELD: THE WHOLE RIG FILLS, EACH LANE AS ITS FILL SAYS (THE PLATE IN ITS SEQUENCER STRIP), FROM THE NEXT SIXTEENTH UNTIL IT IS LET GO. CC 96 ON CHANNEL 16 DOES THE SAME FROM A CONTROLLER." },
                { aNudgeL, "NUDGE", "MOVES THE WHOLE PATTERN ONE STEP EARLIER." },
                { aNudgeR, "NUDGE", "MOVES THE WHOLE PATTERN ONE STEP LATER." },
                { aRatchet, "RATCHET", "THE SELECTED STEP PLAYS ONE TO FOUR HITS." },
                { aNote, "NOTE", "THE SELECTED STEP'S NOTE, AS IT SOUNDS. A NEW STEP IS THE KEY'S NOTE (C WITH KEY OFF): EACH PRESS IS A SEMITONE UP FROM THERE." },
                { aOctave, "OCTAVE", "THE SELECTED STEP'S OCTAVE." },
                { aGen0, "RANDOM", "WRITES A NEW PATTERN AT EVERY PRESS (SEED GOES TO A NEW PLACE). WHILE IT IS LIT, HITS, ROTATE, ACCENTS AND SEED REWRITE IT. A RHYTHM CHANGED BY HAND IS YOURS: THE KEY GOES OUT, AND THE KNOBS LET GO." },
                { aGen1, "EUCLID", "WRITES A PATTERN WITH ITS HITS SPREAD EVENLY. WHILE IT IS LIT, HITS, ROTATE AND ACCENTS REWRITE IT; PRESSED AGAIN, OR ONCE THE RHYTHM IS CHANGED BY HAND, IT LETS GO." },
                { aRename, "RENAME", "NAMES THE THING LAST PRESSED THAT HAS A NAME: A CHIP, A KNOB, A STACK, A KNOB KEPT, A MODULE, AN ARRANGEMENT. TYPE, THEN RETURN. THE SAME KEY, IN THE SAME PLACE, ON EVERY PAGE THAT HAS IT." },
                { aAddTo, "ADD TO", "LIT: THE NEXT STACK'S POCKET PRESSED TAKES THE CHIP IN HAND (A REFERENCE: THE CHIP STAYS IN THE BIN, AND IN EVERY OTHER STACK). PRESSED AGAIN: LEFT OFF." },
                { aRowAdd, "ADD", "THE CHIP IN HAND IN THE BIN GOES INTO THE OPEN STACK, LAST, WITH THE PARTS LIT ON ITS CARD. THE STACK HOLDS A REFERENCE: THE CHIP STAYS IN THE BIN." },
                { aRowOut, "TAKE OUT", "THE CHIP IN HAND IN THE ROW COMES OUT OF THIS PILE. IT STAYS IN THE BIN AND IN EVERY OTHER STACK. ON AN OPEN MACRO KNOB: THE TIE PRESSED IS TAKEN OUT, AND THAT KNOB OF THE RIG IS NO LONGER MOVED BY IT." },
                { aRowEarlier, "EARLIER", "THE CHIP IN HAND IN THE ROW, ONE PLACE EARLIER IN THE STACK'S ORDER." },
                { aRowLater, "LATER", "THE CHIP IN HAND IN THE ROW, ONE PLACE LATER IN THE STACK'S ORDER." },
                { aOpenNew, "NEW", "A NEW ONE, EMPTY, KEPT AND PUT TO WORK: A MODULE IN THE CHASSIS, AN ARRANGEMENT ON ITS PAGE. THE ONE THAT WAS THERE IS KEPT AS IT STOOD." },
                { aOpenCopy, "COPY", "KEPT AGAIN UNDER ANOTHER NAME: A STACK, THE ONE THAT IS OPEN; A MODULE OR AN ARRANGEMENT, THE ONE IN USE (WHICH THEN HOLDS THE COPY)." },
                { aOpenLoad, "PUT TO WORK", "WHAT IS OPEN IS PUT TO WORK: A STACK OR A KEPT KNOB ONTO THE FIRST KNOB OF ITS KIND THAT HOLDS NOTHING (A COPY), A MODULE INTO THE CHASSIS, AN ARRANGEMENT ONTO ITS PAGE." },
                { aOpenDelete, "DELETE", "HELD UNTIL IT IS FULL OF LIGHT: WHAT IS OPEN GOES FROM THOSE KEPT. ITS CHIPS STAY IN THE BIN. NEVER THE MODULE IN THE CHASSIS, NEVER THE LAST ARRANGEMENT." },
                { aDelete, "DELETE", "ON AN ARCHIVED CHIP, HELD UNTIL IT IS FULL OF LIGHT: IT IS DELETED WITH ITS SOUND, ONCE NOTHING USES IT. IF SOMETHING DOES, IT SAYS WHAT." },
                { aRenameKnob, "RENAME", "NAMES THIS SNAPSHOT KNOB." },
                { aClearKnob, "CLEAR", "HELD UNTIL IT IS FULL OF LIGHT: THE CHOSEN KNOB THEN HOLDS NOTHING. A STACK KNOB'S CHIPS COME OFF IT (THEY STAY IN THE BIN), A MACRO KNOB IS UNTIED FROM EVERY KNOB." },
                { aLearn, "LEARN", "FOR THE MACRO KNOBS (1 TO 4). TIES THIS KNOB STRAIGHT TO OTHER KNOBS. IT GOES TO ITS FULL TURN AND THE MAIN SCREEN COMES UP: TURN THE KNOBS IT SHOULD MOVE (HERE OR ON A CONTROLLER) TO WHERE THE FULL TURN TAKES THEM, AND KEEP. LEARN AGAIN ADDS TO WHAT IT HAS; A KNOB TURNED BACK TO WHERE IT WAS IS LET GO." },
                { aLearnKeep, "KEEP", "TIES THE KNOBS MOVED SINCE LEARN TO THE KNOB BEING TAUGHT. NOTHING CHANGES IN THE SOUND: THE KNOB IS AT ITS FULL TURN, AND TURNED BACK THEY GO BACK TO WHERE THEY WERE." },
                { aLearnDrop, "DROP", "PUTS BACK THE KNOBS MOVED SINCE LEARN AND TIES NOTHING." },
                { aCfgClose, "X", "CLOSES CONFIG." },
                { aCfgView1, "1 SETUP", "A LANE'S FIRST PAGE: ITS MODEL AND HOW IT PLAYS (PLAYS, KEY FOLLOW, VEL SENS, MONO), HOW ITS MODEL WORKS (SYNTH'S VOICES AND PATCH; SAMPLE'S PLAY, NOTES, METHOD; THE FORGE'S CHARACTER), ITS ECHO AND ITS POCKET. EVERY LANE'S CONFIG IS FOUR PAGES OF EIGHT BY FOUR, EACH CONTROL IN ONE PLACE WHATEVER IS TURNED. A GREEN DOT: ON THE LANE'S PANEL TOO. AN EFFECT: ITS OWN CONTROLS, AND TIME." },
                { aCfgView2, "2 SOURCE", "A LANE'S SECOND PAGE: WHAT MAKES ITS SOUND. SYNTH'S OSCILLATORS, THEIR MIX, WAVE SCAN, NOISE AND SUB, FOLD; SAMPLE'S REGION, LOOP, SLICES AND GRAIN; THE FORGE'S BODY, IMPACT AND GROUND." },
                { aLufsReset, "LOUDNESS", "THE WHOLE MIX AS IT LEAVES, IN LUFS: M, OVER THE LAST 0.4 S; S, OVER THE LAST 3 S (THE MASTER PANEL'S FIGURE); I, INTEGRATED, OVER ALL THAT HAS PLAYED SINCE RUN WAS PRESSED. PRESS IT AND I STARTS AGAIN FROM NOW. UNDER THEM: THE HIGHEST PEAK NOW, AND WHAT THE LIMITER AND ITS CLIPPER ARE TAKING OFF." },
                { aCfgView4, "4 MOTION", "A LANE'S FOURTH PAGE: ITS TWO MOTIONS (A WAVE, ITS SPEED, WHAT IT MOVES AND HOW FAR) AND NOTE ENVELOPE, ITS GRAPH DRAGGED OR ITS FOUR KNOBS TURNED. THE DISPLAY DRAWS THEM." },
                { aCfgView5, "CONFIG 5", "THE FIFTH VIEW, ONLY WHERE IT HAS SOMETHING: WHAT THE OTHER MODEL HAS OF ITS OWN BESIDE SYNTH, OR, WHERE SAMPLE AND SYNTH BOTH PLAY, SYNTH'S FILTER AND ENVELOPES AND ITS VOICE AND BODY." },
                { aCfgView6, "CONFIG 6", "THE SIXTH VIEW, ONLY WHERE SAMPLE AND SYNTH BOTH PLAY AND THE LANE HAS THE OLD SAMPLE CONTROLS (VOICE'S PHRASE): THOSE." },
                { aCfgView3, "3 SHAPE", "A LANE'S THIRD PAGE: WHAT SHAPES THE SOUND. ITS FILTER ON THE FIRST ROW AND ITS AMP ENVELOPE ON THE THIRD, IN THE SAME PLACES ON EVERY MODEL; THE FILTER'S ENVELOPE AND THE PITCH'S BETWEEN. THE DISPLAY DRAWS THE FILTER AND THE ENVELOPES." },
                { aClipReset, "CLIP LAMPS", "RED: THE OUTPUT REACHED FULL SCALE. CLICK TO CLEAR." },
                { aRecallCue, "RECALL", "TAKES THE SNAPSHOT IN THE HEADPHONES (OR THE ONE CHOSEN) TO THE SET." },
                { aNotes, "NOTES", "WHETHER A RECALL BRINGS A SNAPSHOT'S NOTES. LIT: EACH LANE'S SEQUENCER IS GIVEN WHAT THE LANE WAS PLAYING WHEN THE SNAPSHOT WAS TAKEN (ITS OWN STEPS, AND THE NOTES THAT WERE COMING IN FROM OUTSIDE, AS STEPS) AND PLAYS IT: THE SNAPSHOT SOUNDS AS IT DID WITH NOTHING PLAYING INTO THE RIG. OUT: A RECALL CHANGES THE SOUND AND LEAVES EVERY SEQUENCER AS IT IS, FOR WHEN A SEQUENCER OUTSIDE IS PLAYING THE LANES. N ON THE KEYBOARD TOO. EVERY RECALL GOES BY IT: A TAP IN THE LIBRARY, A SNAPSHOT KNOB'S PRESS, A SEQUENCER'S RECALL." },
                { aOnline, "ONLINE", "EACH SNAPSHOT GOES TO THE LIBRARY ON THE WEB AS IT IS TAKEN. GREEN: IT HOLDS THEM ALL. YELLOW: SENDING. AMBER: WAITING. RED: TURNED AWAY." },
                { aOnlineSetup, "SET UP", "THE WEB LIBRARY'S ADDRESS AND ITS KEY." },
                { aFetch, "WEB LOAD", "MAKES THE SIXTEEN KNOBS WHAT THE WEB LIBRARY'S MODULE HOLDS NOW: ITS FOUR MACRO KNOBS, ITS TEN STACK KNOBS (EACH SNAPSHOT WITH THE LANES CHOSEN FOR IT THERE), AND THE SNAPSHOTS THIS LIBRARY LACKS. WHAT A KNOB HELD HERE IS SENT TO THE LIBRARY FIRST, SO NOTHING IS LOST. A SONG COMES AS THE ARRANGEMENT (IF THERE IS NONE)." },
                { aArrange, "ARRANGE", "THE ARRANGEMENT: SNAPSHOTS IN A LINE, EACH FOR SO MANY BARS, EACH REACHED BY A MORPH FROM THE ONE BEFORE. PLAYED FROM THE CLOCK, AND PRINTED TO FILES FOR A RELEASE. A ON THE KEYBOARD TOO. LIT GREEN WHILE IT PLAYS." },
                { aArrPlay, "PLAY", "PLAYS THE ARRANGEMENT FROM ITS FIRST PART. FROM STOPPED: THAT PART IS RECALLED AT ONCE AND THE CLOCK STARTS FROM THE TOP. WITH THE CLOCK RUNNING: IT COMES IN ON THE NEXT BAR LINE. EACH PART AFTER IS RECALLED SO AS TO SET OFF ON ITS OWN BAR LINE; AT THE END THE CLOCK STOPS. PRESSED WHILE IT PLAYS: STOP." },
                { aArrHere, "FROM HERE", "PLAYS IT FROM THE PART THAT IS CHOSEN, WITH WHAT EVERY PART BEFORE IT LEFT: A PART WITH A KEY OUT SOUNDS AS IT DOES WHEN THE ARRANGEMENT REACHES IT." },
                { aArrEdit, "EDIT", "THE PART THAT IS CHOSEN, IN THE MAIN VIEW. THE ARRANGEMENT STOPS, THE RIG IS MADE WHAT THE ARRANGEMENT HAS AT THAT PART (WHAT EVERY PART BEFORE IT LEFT, THEN IT, ARRIVED), AND IT PLAYS. CHANGE ANYTHING. KEEP, IN THE BAR THERE, MAKES THE RIG AS IT THEN STANDS A NEW SNAPSHOT IN THE LIBRARY, NAMED AFTER THE PART'S, AND PUTS IT IN THE PART'S PLACE: THE SNAPSHOT IT WAS IS NOT TOUCHED. THE PART KEEPS ITS KEYS AND GAINS THOSE OF WHATEVER YOU CHANGED. DROP KEEPS NOTHING. EDITED AGAIN, THE SNAPSHOT THE LAST EDIT MADE IS REPLACED, UNLESS SOMETHING ELSE USES IT." },
                { aArrStack, "TO STACK", "KEEPS THE ARRANGEMENT AS A STACK IN THE MACRO DESIGNER'S RACK: ITS PARTS' SNAPSHOTS IN ORDER, EACH WITH THE KEYS ITS PART HAS. PUT ON A STACK KNOB THERE, THE KNOB'S TURN IS THE TRACK FROM FIRST PART TO LAST. A PART WITH A KEY OUT LEANS ON WHAT CAME BEFORE IT, ON A KNOB AS HERE." },
                { aEditKeep, "KEEP", "EDIT: THE RIG AS IT STANDS BECOMES A NEW SNAPSHOT AND TAKES THE PART'S PLACE IN THE ARRANGEMENT (RETURN). THE SNAPSHOT THE PART HAD IS LEFT AS IT IS." },
                { aEditDrop, "DROP", "EDIT: NOTHING IS KEPT, AND THE ARRANGEMENT IS AS IT WAS. THE RIG STAYS AS YOU LEFT IT. A PART MADE BY COPY BEFORE OR AFTER AND NOT YET KEPT IS TAKEN OUT AGAIN." },
                { aArrCopyBefore, "COPY BEFORE", "THE CHOSEN PART AGAIN, JUST BEFORE IT (SHIFT [): ITS SNAPSHOT, BARS, MORPH AND KEYS, NOT ITS LEAD-IN OR HIT. THE COPY OPENS IN EDIT IN THE MAIN VIEW: TAKE THINGS AWAY OR CHANGE THEM, THEN KEEP MAKES IT A NEW SNAPSHOT OF ITS OWN AND THE ONE YOU COPIED IS NOT TOUCHED. DROP TAKES THE COPY OUT AGAIN. FOR BUILDING THE PEAK FIRST AND WORKING BACK FROM IT." },
                { aArrBreak, "BREAK", "A BREAK AFTER THE CHOSEN PART: SILENCE FROM EVERY LANE'S STEPS, WITH THE TAILS OF WHAT CAME BEFORE (REVERB, DELAY, AN INSTRUMENT'S RELEASE) PASSING THROUGH. DRAG ITS LENGTH: A QUARTER OF A BAR UP TO 16 BARS. IT ENDS ON THE BAR LINE THE NEXT PART BEGINS ON: WHOLE BARS ARE ITS OWN, AND A QUARTER, A HALF OR THREE QUARTERS ARE TAKEN FROM THE END OF THE PART BEFORE IT, SO THE PART AFTER IT LANDS ON ITS DOWNBEAT. NOTES PLAYED IN FROM OUTSIDE STILL SOUND." },
                { aArrCopyAfter, "COPY AFTER", "THE CHOSEN PART AGAIN, JUST AFTER IT (SHIFT ]): ITS SNAPSHOT, BARS, MORPH AND KEYS, NOT ITS LEAD-IN OR HIT. THE COPY OPENS IN EDIT IN THE MAIN VIEW: CHANGE IT, THEN KEEP MAKES IT A NEW SNAPSHOT OF ITS OWN AND THE ONE YOU COPIED IS NOT TOUCHED. DROP TAKES THE COPY OUT AGAIN." },
                { aArrEarlier, "EARLIER", "MOVES THE CHOSEN PART ONE PLACE EARLIER." },
                { aArrLater, "LATER", "MOVES THE CHOSEN PART ONE PLACE LATER." },
                { aArrRemove, "REMOVE", "TAKES THE CHOSEN PART OUT OF THE ARRANGEMENT. ITS SNAPSHOT STAYS IN THE LIBRARY." },
                { aArrClear, "CLEAR", "HELD UNTIL IT IS FULL OF LIGHT: TAKES EVERY PART OUT." },
                { aArrPrint, "PRINT", "RENDERS THE ARRANGEMENT TO FILES, FASTER THAN IT PLAYS AND THE SAME EVERY TIME: THE TRACK (24-BIT, BAR 1 ON ITS FIRST SAMPLE, WHAT RINGS ON AFTER THE LAST BAR KEPT) AND EVERY LANE AND RETURN BESIDE IT, IN A FOLDER OF ITS OWN WHERE TAKES GO. IT IS MADE ON A RIG OF ITS OWN FROM THE SESSION AS IT STANDS, SO THIS ONE IS NOT TOUCHED; THE SOUND STOPS UNTIL IT IS DONE. EACH PART BRINGS ITS OWN NOTES; THE SNAPSHOT KNOBS STAND WHERE THEY ARE AND MOTION RUNS. PRESSED WHILE IT PRINTS: STOP." },
                { aPockets, "POCKETS", "THE MASTER'S PAGE FOR WHO HAS WHICH PART OF THE SPECTRUM: EVERY LANE'S POCKET ON A MAP OF THE MIX, WHAT EACH IS PLAYING AND WHAT IS BEING TAKEN FROM IT. P ON THE KEYBOARD TOO; ON THE E16, OPEN TWICE WITH THE MASTER IN FRONT (ITS CONFIG PAGES THEN HOLD EVERY LANE'S HOME, WIDTH, YIELD AND HOLD). THE NUMBER ON ITS KEY IS AMOUNT." },
                { aPkAuto, "AUTO", "PLACES THE POCKETS FROM WHAT IS PLAYING. EVERY LANE HEARD IN THE LAST SECONDS IS GIVEN A HOME AND A WIDTH: THE LANES WITH MOST HOLD CHOOSE FIRST, EACH TAKING THE STRETCH THAT HAS MOST OF ITS OWN SOUND AND LEAST OF WHAT THOSE BEFORE IT TOOK. HOLD AND YIELD STAY AS THEY ARE. THE POCKETS TRAVEL THERE OVER THE GLIDE TIME." },
                { aPkReset, "RESET", "EVERY LANE'S POCKET BACK TO WHERE THE RIG STARTS IT: HOME, WIDTH, HOLD AND YIELD. AMOUNT, CLEAR, SPEED AND RETURNS STAY." },
                { aGrLow, "LOW", "LIT: ONLY WHAT IS UNDER 200 HZ. OUT: ALL OF EACH SOUND. THIS LANE'S FIGURES ARE WORKED OUT FROM WHICHEVER IS SHOWN." },
                { aGrZoom2, "BEAT", "LIT: ONE BEAT OF THE BAR ACROSS THE WHOLE GRAPH, WITH A MARK EVERY 10 MS AT THE FOOT; THE KEYS 1 TO 4 BESIDE IT CHOOSE THE BEAT. OUT: THE WHOLE BAR." },
                { aGrBeat0, "BEAT 1", "THE FIRST BEAT OF THE BAR." },
                { aGrBeat1, "BEAT 2", "THE SECOND BEAT OF THE BAR." },
                { aGrBeat2, "BEAT 3", "THE THIRD BEAT OF THE BAR." },
                { aGrBeat3, "BEAT 4", "THE FOURTH BEAT OF THE BAR." },
                { aGrHist, "HISTORY", "LIT: BEHIND THIS LANE, PALE, THE SPREAD OF ITS LAST EIGHT BARS: FROM THE QUIETEST ANY OF THEM WAS TO THE LOUDEST, AT EACH MOMENT. A THIN BAND IS A STEADY GROOVE; A WIDE ONE MOVES (SWING, MOTION, RATCHETS, A RANDOM PATTERN)." },
                { aGrMap, "MAP", "THIS LANE'S LAST 48 BARS IN THE GRAPH'S PLACE, A LINE A BAR, THE NEWEST AT THE FOOT: HOW IT CHANGES OVER A BUILD." },
                { aGrFreeze, "FREEZE", "HOLDS THIS LANE'S LAST BAR, DRAWN IN AMBER UNDER EVERY BAR AFTER IT: TURN A KNOB AND SEE WHAT IT MOVED. PRESS AGAIN TO LET IT GO." },
                { aResample, "RESAMPLE", "THIS LANE'S LAST FOUR BARS BECOME ITS SAMPLE: THE LANE ALONE, AS IT WENT INTO THE MIX (AFTER ITS INSERTS, ITS EQ AND ITS FADER; NOT THE SENDS' RETURNS, NOT THE MASTER), FROM A BAR LINE, WRITTEN INTO THE LIBRARY'S SAMPLES AS \"RESAMPLE\" AND THE TIME, AND LOADED AS LOAD WOULD. WHAT IT JUST PLAYED IS THEN SOMETHING TO SLICE (SAMPLE, NOTES: SLICES), LOOP (SAMPLE, REPITCH), STRETCH TO THE TEMPO (STRETCH, BARS ON 4 BARS), OR MAKE GRAINS OF (GRAIN). THE LANE'S MODEL IS LEFT AS IT IS: ON SAMPLE IT IS HEARD. A MUTED LANE PLAYS NOTHING INTO THE MIX, SO IT HAS NOTHING TO TAKE." },
                { aRecordIn, "RECORD", "RECORDS WHAT COMES IN (THE INPUTS CHOSEN IN SETUP) INTO THIS LANE'S SAMPLER. PRESS TO START, PRESS AGAIN TO KEEP IT. WITH THE RIG RUNNING IT IS CUT TO WHOLE BARS, FROM THE FIRST BAR LINE TO THE LAST, AS THE BAR LINES WERE HEARD (THE WAY OUT TO YOUR SPEAKERS AND BACK IN ALLOWED FOR), SO A LOOP PLAYED ALONG COMES IN ON THE GRID; STOPPED, OR UNDER A BAR, IT KEEPS ALL OF IT. AT MOST 2 MINUTES. CLOSING CONFIG OR GOING TO ANOTHER PANEL KEEPS WHAT CAME IN SO FAR. IT IS WRITTEN INTO THE LIBRARY'S SAMPLES AS \"RECORD\" AND THE TIME, AND LOADED AS LOAD WOULD." },
                { aChop, "CHOP", "HOW SYNTH'S SAMPLE AND RECORDING TABLES CUT THEIR FRAMES FROM THIS LANE'S RECORDING. LIT: ABLETON'S WAY, SLICES OF 1024 SAMPLES ONE AFTER ANOTHER FROM WHERE ITS SOUND BEGINS (UP TO 256), SILENCE PASSED OVER, EDGES FADED, PHASES BROUGHT TOGETHER, EACH AS LOUD: NO PITCH MEASURED, SO EACH FRAME HAS THE RECORDING'S GRIT AND MOVING ALONG THEM FOLLOWS ITS RHYTHM. NOT LIT: FOUR PERIODS OF ITS PITCH WHERE EACH IS CUT, CLEAN AND IN TUNE. KEPT WITH THE LANE IN A SNAPSHOT." },
                { aSamplePlain, "PLAIN", "SETS THIS LANE TO PLAY ITS SAMPLE AS IT WAS RECORDED: THE FILTER OPEN (THE LANE'S AND SAMPLE'S OWN ON SHAPE), NO PITCH ENVELOPE, THE WHOLE NOTE HELD AT ITS TOP, NO DRIVE, THE LANE'S EQ FLAT. WHERE THE NOTE IS THE PITCH (BASS, LEAD, CHORD, PAD), TUNE IS SET SO THAT THE FIRST LIT STEP PLAYS IT AT ITS OWN. LEVEL, THE SENDS AND THE LANE'S INSERTS ARE LEFT AS THEY ARE. A SAMPLE IS AS LOUD AS ITS FILE: PEAK, HERE, SAYS HOW LOUD THAT IS." },
                { aTransFire, "FIRE", "TRANSITION (T). SETS OFF A LEAD-IN THAT ENDS ON THE NEXT BAR LINE AND A HIT THAT LANDS ON IT, WHENEVER IT IS PRESSED: THE MACHINE KEEPS THE TIME. LINES ARE EVERY 4, 8 OR 16 BARS; UNDER A BEAT FROM ONE, IT IS THE ONE AFTER. WHILE IT IS ON ITS WAY THE KEY IS LIT AND SAYS THE BARS LEFT. WITH THE CLOCK STOPPED THE HIT PLAYS AT ONCE." },
                { aTransArm, "ARM", "TRANSITION (G). LIT: THE NEXT RECALL, MUTE OR SOLO DOES NOT HAPPEN AT ONCE. IT SETS THE TRANSITION OFF AND HAPPENS ON THE LINE THE TRANSITION LANDS ON, WITH WHATEVER ELSE IS ASKED FOR MEANWHILE (THE NUMBER WAITING IS SHOWN). ARM THEN GOES OUT. PUT OUT BY HAND, WHAT WAITS HAPPENS AT ONCE." },
                { aTransBars, "BARS", "TRANSITION: HOW FAR APART ITS LINES ARE. 4, 8 OR 16 BARS." },
                { aTrimHold, "TRIM", "THE LIMITER TRIMS ITS OWN INPUT, SLOWLY, TOWARDS WHAT LIMIT IS SET TO: THIS PLATE SAYS BY HOW MUCH, NOW. PRESSED, THAT IS LEARNT AND HELD: THE TRIM GOES TO WHAT THE LOUDEST OF THE LAST MINUTE ASKS FOR AND STAYS THERE (HELD, AMBER), SO A BREAKDOWN IS NOT LIFTED AND THE DROP AFTER IT NOT PULLED DOWN. PLAY THE LOUDEST PART OF THE SET, PRESS IT, AND THE LEVEL IS FIXED FOR THE NIGHT: FROM THEN WHAT IS PLAYED LOUDER COMES OUT LOUDER, UP TO WHAT THE LIMITER WILL TAKE, AND LIMIT'S KNOB MOVES NOTHING. PRESSED AGAIN: IT FOLLOWS THE SET AND LIMIT AGAIN. KEPT WITH THE SET." },
                { aFinish, "FINISH", "THE MASTER'S LAST STAGE BEFORE ITS LIMITER, STEPPED BY A PRESS: OFF, 25, 50, 75, 100. IT HOLDS THE MIX IN THREE BANDS (THE MIDDLE ONE MOST, GENTLY AND FROM FAR DOWN; THE LOWS HARDLY; THE HIGHS ONLY WHEN THEY ARE LOUD), ADDS A LITTLE HARMONIC TO EACH, LIFTS THE MIDDLE OF THE SPECTRUM A DECIBEL AND EASES THE TOP, AND OPENS THE SIDES WHERE THEY ARE BRIGHT. IT FINDS ITS OWN LEVEL FROM THE LOUDEST OF THE LAST MINUTE, SO IT DOES THE SAME TO A QUIET SET AS TO A LOUD ONE. IT DOES NOT MAKE THE SET LOUDER: LIMIT DOES THAT. KEPT WITH THE SET, AND IN A PRINT." },
                { aTransLevel, "LEVEL", "TRANSITION: HOW LOUD ITS LEAD-IN AND ITS HIT ARE, INTO THE MIX BEFORE THE MASTER." },
                { aTransLead, "LEAD-IN", "TRANSITION: WHAT ENDS ON THE LINE. OFF, THE BUILT-IN RISER, OR A FILE DROPPED ON THIS PLATE (IT STARTS WHEN IT MUST TO END ON THE LINE; WITH LESS TIME THAN IT IS LONG, PART WAY IN)." },
                { aTransHit, "HIT", "TRANSITION: WHAT STARTS ON THE LINE. OFF, THE BUILT-IN IMPACT, OR A FILE DROPPED ON THIS PLATE (A STAB, A CRASH)." },
                { aTransDub, "TO DUB", "TRANSITION: HOW MUCH OF IT ALSO GOES INTO RETURN A, THE DUB DELAY." },
                { aTransSpace, "TO SPACE", "TRANSITION: HOW MUCH OF IT ALSO GOES INTO RETURN B, SPACE." },
                { aPhones, "PHONES", "FOR HEADPHONES ON THE ONE PAIR OF OUTPUTS. WHILE A SNAPSHOT PLAYS IN THEM, THE SET IS IN THE LEFT EAR AND THE SNAPSHOT IN THE RIGHT; WITH NONE PLAYING, THE SET IS AS ALWAYS. H ON THE KEYBOARD TOO, AND THE SMALL PLATE UNDER SETUP ON EVERY PAGE (GREEN WHILE IT IS LIT). IT IS OFF EACH TIME SF-000 OPENS, SO IT IS NEVER LEFT ON FOR A PA." },
            };
            for (const auto& a : acts) if (a.a == h.a) { t.title = a.title; body = a.body; }
            if (t.title.isEmpty()) return t;
            below = true;
            break;
        }
        default: return t;
    }
    const float W = 340.0f, inner = W - 22.0f;
    if (body.isNotEmpty()) t.body = wrap (body, fLbl, inner);
    if (midi.isNotEmpty()) t.midi = wrap (midi, fLbl, inner);
    const float H = 12.0f + 22.0f + (float) t.body.size() * 16.0f + (t.midi.isEmpty() ? 0.0f : 5.0f + (float) t.midi.size() * 16.0f) + 8.0f;
    float y = h.r.getBottom() + (below ? 34.0f : 8.0f);
    if (y + H > vh() - 16.0f) y = h.r.getY() - H - 8.0f;
    t.box = R (juce::jlimit (14.0f, vw() - W - 14.0f, h.r.getCentreX() - W * 0.5f), std::max (14.0f, y), W, H);
    t.any = true;
    return t;
}

// The mouse rests somewhere: what is there, and its box.
void Screen::point (juce::Point<float> p)
{
    Hit found; Tip now;
    if (info && ! mouseIsDown)
        for (size_t i = hits.size(); i-- > 0;)
        {
            if (! hits[i].r.contains (p)) continue;
            now = tipFor (hits[i]);
            if (now.any) { found = hits[i]; break; }
            if (hits[i].kind == hBlock) break;                  // (CONFIG covers what is under it)
        }
    if (now.any == hovering && (! now.any || (found.kind == hover.kind && found.a == hover.a && found.b == hover.b && found.r == hover.r))) return;
    if (hovering) dirty (tipRect);
    hovering = now.any; hover = found; tip = now; tipRect = now.any ? now.box.expanded (2.0f) : R();
    if (hovering) dirty (tipRect);
}

void Screen::mouseMove (const juce::MouseEvent& e)
{
    if (banksOn && page == pMain && ! mouseIsDown) if (const int sd = sideAt (where (e)); sd >= 0) sideTo (sd);
    pressAt = hoverAt = e.position;
    if (! info) return;
    const auto at = where (e);
    // the list of keys steps aside: to the right while the pointer is where it stands on the left
    // (on the 3D stage it is a tag at the foot of the window, so the window's own points are what count there)
    const auto kb = keysBox();
    const R left (16.0f, (three ? (float) getHeight() : vh()) - 16.0f - kb.getHeight(), kb.getWidth(), kb.getHeight());
    if (const bool right = left.expanded (12.0f).contains (three ? e.position : at); right != keysRight) { keysRight = right; repaint(); }
    point (at);
}

// ---- the keyboard's keys, listed while INFO is on
namespace
{
const char* const kKeys[][2] = {
    { "SPACE", "RUN AND STOP" },
    { "I", "INFO: WHAT A CONTROL IS, AND THIS LIST" },
    { "F", "FULL SCREEN" },
    { "ESC", "BACK OUT: OF LOAD'S LIST, CONFIG, A PAGE, FULL SCREEN" },
    { "H", "PHONES" },
    { "N", "NOTES: WHETHER A RECALL BRINGS A SNAPSHOT'S NOTES" },
    { "UP  DOWN", "MAIN: THE ACTIVE LANE" },
    { "TAB", "MAIN: THE NEXT MODULE TO THE FRONT (SHIFT: THE ONE BEFORE)" },
    { "C", "CONFIG FOR WHAT IS IN FRONT, AND SHUT" },
    { "P", "POCKETS: WHO HAS WHICH PART OF THE SPECTRUM" },
    { "RETURN", "LEARN: KEEP WHAT THE KNOB HAS BEEN SHOWN" },
    { "LEFT  RIGHT", "MAIN: THE SEQUENCER'S PAGE OF STEPS" },
    { "ARROWS", "LIBRARY, MACROS, ARRANGE: THE MARK, OVER POCKETS, CHIPS, KNOBS, PARTS" },
    { "RETURN", "THERE: PRESSES WHAT THE MARK IS ON (SHIFT, ON A CHIP: RECALL)" },
    { "=", "THERE: ADD THE CHIP THE MARK IS ON" },
    { "BACKSPACE", "THERE: TAKE OUT WHAT THE MARK IS ON" },
    { "[  ]", "THERE: EARLIER, LATER (A TIE: LESS, MORE. SHIFT: BY TEN)" },
    { "TAB", "THERE: THE NEXT SHELF (SHIFT: THE ONE BEFORE)" },
    { "3", "THE 3D STAGE, OR THE LIT SKIN" },
    { "V", "3D: THE NEXT VIEW" },
    { "K", "3D: UNLOCK THE VIEW, AND LOCK IT WHERE IT IS PUT" },
    { "M", "3D: THE EYE FOLLOWS THE CONTROLLER, OR STAYS HOME" },
    { "D", "THE DARK INSTRUMENT" },
    { "L", "THE LIT SKIN, OR THE FLAT DRAWING" },
};
constexpr int kKeyCount = (int) (sizeof (kKeys) / sizeof (kKeys[0]));
}

juce::Rectangle<float> Screen::keysBox() const
{
    const float w = 500.0f, h = 40.0f + 17.0f * (float) kKeyCount + 8.0f;
    return { keysRight ? vw() - 16.0f - w : 16.0f, vh() - 16.0f - h, w, h };
}

void Screen::drawKeys (G& g, juce::Rectangle<float> b, bool onStage)
{
    if (! onStage && ! g.clipRegionIntersects (b.getSmallestIntegerContainer())) return;
    g.setColour (Colour (0xf4181918)); g.fillRoundedRectangle (b, 5.0f);
    g.setColour (col::yellow); g.drawRoundedRectangle (b.reduced (0.5f), 5.0f, 1.0f);
    auto line = [&] (const String& t, R r, const juce::Font& f, Colour c)
    {
        g.setColour (c); g.setFont (f);
        g.drawText (t, r, juce::Justification::centredLeft, false);
    };
    float y = b.getY() + 8.0f;
    line ("KEYS", R (b.getX() + 11, y, b.getWidth() - 22, 20), fLegend, col::lit);
    y += 26.0f;
    for (int i = 0; i < kKeyCount; ++i)
    {
        line (kKeys[i][0], R (b.getX() + 11, y, 92, 16), fLbl, col::yellow);
        line (kKeys[i][1], R (b.getX() + 108, y, b.getWidth() - 119, 16), fLbl, col::putty);
        y += 17.0f;
    }
}
void Screen::mouseExit (const juce::MouseEvent&) { if (hovering) { hovering = false; dirty (tipRect); tipRect = {}; } }

void Screen::drawTip (G& g)
{
    const R b = tip.box;
    if (! g.clipRegionIntersects (tipRect.getSmallestIntegerContainer())) return;
    g.setColour (Colour (0xf4181918)); g.fillRoundedRectangle (b, 5.0f);
    g.setColour (col::yellow); g.drawRoundedRectangle (b.reduced (0.5f), 5.0f, 1.0f);
    float y = b.getY() + 8.0f;
    textRaw (g, tip.title, R (b.getX() + 11, y, b.getWidth() - 22, 20), fLegend, col::lit, juce::Justification::centredLeft);
    y += 24.0f;
    for (auto& s : tip.body) { textRaw (g, s, R (b.getX() + 11, y, b.getWidth() - 22, 16), fLbl, col::putty, juce::Justification::centredLeft); y += 16.0f; }
    if (! tip.midi.isEmpty()) y += 5.0f;
    for (auto& s : tip.midi) { textRaw (g, s, R (b.getX() + 11, y, b.getWidth() - 22, 16), fLbl, col::yellow, juce::Justification::centredLeft); y += 16.0f; }
}

// ------------------------------------------------------------------------------------ the pages
void Screen::paint (G& g)
{
    const watch::Doing doing ("the screen drawn");
    if (three) { g.fillAll (juce::Colours::black); return; }       // (the stage covers it)
    collect = hits.empty() || g.getClipBounds().contains (getLocalBounds());
    g.fillAll (night() ? night::room : col::black);
    g.addTransform (xf);
    drawAll (g);
}

void Screen::drawAll (G& g)
{
    for (auto& k : capsDrawn) k = {};
    inkCaps.clear();
    if (collect) { hits.clear(); namesAt.clear(); for (auto& r : stopRects) r = {}; kbStale = false; }
    // (R7) Grid's deck paints the whole window over itself (below): the case's picture under it was drawn, scaled, on
    // every paint and never seen, and was half of what a paint cost. On the stage (recording) the case is still the body.
    if (lit) { skin.begin (g); if (! (studioOn() && ! recording) && vis (g, R (0, 0, kW, kH))) skin.body (g, kW, kH); }
    else if (vis (g, R (0, 0, kW, kH)))
    {
        g.setColour (col::sea);
        g.fillRoundedRectangle (R (8, 12, 1712, 1092), 8.0f);
    }
    // (THE RIG: the case is as big as ever; what stands on it is drawn at zoom(), in its own larger units)
    const juce::Graphics::ScopedSaveState zoomed (g);
    if (zoom() != 1.0f) g.addTransform (juce::AffineTransform::scale (zoom()).translated (pageAt()));
    // (a snapshot something else put in the headphones, a stack knob or a card of the column, is the one in hand, with the parts it plays with)
    if (const auto c = ses.cueing(); c != 0 && c != handId && ses.findSnap (c) != nullptr)
    {
        handId = c; handParts = Session::kAllLanes;
        if (const auto* sc = ses.cueNarrowed (c)) handParts = Session::lanesOf (*sc) & Session::kAllLanes;
    }
    if (studioOn()) { if(!recording)g.fillAll(Colour(0xff081016)); gridBar (g); gridDraw (g); }
    else
    {
        drawBar (g);
        if (page == pMain) { if (banksOn) drawBanks (g); else drawMain (g); }
        else if (page == pLibrary) drawLibrary (g);
        else if (page == pPockets) drawPockets (g);
        else if (page == pArrange) drawArrange (g);
        else drawMacros (g);
    }
    if (rackPage()) drawKb (g); else kbOn = false;
    keysDrawn = false;
    if (info && ! three && ! recording && ! printing) { drawKeys (g, keysBox(), false); keysDrawn = true; }      // (in 3D it is a tag at the foot of the window: see the timer)
    if (info && hovering && ! mouseIsDown && ! three) drawTip (g);      // (in 3D the box floats by the pointer: see the timer)
}

void Screen::drawBar (G& g)
{
    // (THE RIG: its bar is in the rig's units, wider: what stood at the right stands dx further over, and between the two the
    // pages' keys and how loud it is)
    const float dx = rig() ? vw() - kW : 0.0f;
    const R bar (8, 12, 1712 + dx, 52);
    if (vis (g, bar))
    {
        const float w = std::ceil (tw (fFlag, "SF-000")) + 28.0f;
        if (gridVisited) gridKey(g,R(23,17.5f,w,40),"< GRID",sBackGrid,0,true,juce::Colour(0xff5cd9ef));
        else if (lit) skin.badge (g, R (23, 17.5f, w, 40), "SF-000", fFlag);       // (the bar is the case itself, and the name stands on it)
        else
        {
            juce::Path p;
            p.addRoundedRectangle (bar.getX(), bar.getY(), bar.getWidth(), bar.getHeight(), 8.0f, 8.0f, true, true, false, false);
            g.setColour (col::bluegrey); g.fillPath (p);
            g.setColour (col::black); g.fillRect (R (8, 63, 1712 + dx, 1));
            g.fillRect (R (23, 17.5f, w, 40));
            text (g, "SF-000", R (23, 17.5f, w, 40), fFlag, col::lit);
        }
        if (page != pMain) title (g, 23 + w + 12, 24.5f, page == pLibrary ? "LIBRARY" : page == pPockets ? "POCKETS" : page == pArrange ? "ARRANGEMENT" : "LIBRARY: THE MODULE IN THE CHASSIS");
        else if (ses.learning >= 0)
        {
            // LEARN: which knob is being taught, how many knobs it has been shown, and the two ways out
            title (g, 23 + w + 12, 24.5f, learnTitle(), true);
            const float kx = learnKeysX();
            key (g, R (kx, 17.5f, 40, 40), col::yellow, pressed (aLearnKeep) ? 6.0f : 2.0f);
            text (g, "KEEP", R (kx + 46, 17.5f, 44, 40), fLegend, col::black, juce::Justification::centredLeft);
            key (g, R (kx + 96, 17.5f, 40, 40), col::white, pressed (aLearnDrop) ? 6.0f : 2.0f);
            text (g, "DROP", R (kx + 142, 17.5f, 44, 40), fLegend, col::black, juce::Justification::centredLeft);
            const int n = ses.learnMoves();
            const float tx = kx + 196, tw2 = std::max (60.0f, 796.0f - tx);
            text (g, "SET THE KNOBS AS ITS FULL TURN SHOULD LEAVE THEM.", R (tx, 20, tw2, 17), fLbl, col::black, juce::Justification::centredLeft);
            text (g, n == 0 ? String ("NONE MOVED YET.") : String (n) + " MOVED (LIT YELLOW).", R (tx, 38, tw2, 17), fLbl, col::black, juce::Justification::centredLeft);
        }
        else if (ses.arrEdit >= 0)
        {
            // EDIT: which part of the arrangement the rig is, and the two ways out
            title (g, 23 + w + 12, 24.5f, editTitle(), true);
            const float kx = editKeysX();
            key (g, R (kx, 17.5f, 40, 40), col::yellow, pressed (aEditKeep) ? 6.0f : 2.0f);
            text (g, "KEEP", R (kx + 46, 17.5f, 44, 40), fLegend, col::black, juce::Justification::centredLeft);
            key (g, R (kx + 96, 17.5f, 40, 40), col::white, pressed (aEditDrop) ? 6.0f : 2.0f);
            text (g, "DROP", R (kx + 142, 17.5f, 44, 40), fLegend, col::black, juce::Justification::centredLeft);
            const float tx = kx + 196, tw2 = std::max (60.0f, 796.0f - tx);
            text (g, "KEEP: A NEW SNAPSHOT", R (tx, 20, tw2, 17), fLbl, col::black, juce::Justification::centredLeft);
            text (g, ses.arrEditCopy ? "DROP: THE COPY GOES." : "IN THE PART'S PLACE.", R (tx, 38, tw2, 17), fLbl, col::black, juce::Justification::centredLeft);
        }
        else if (info)
        {
            text (g, "INFO (I): A CONTROL'S NUMBER IS ITS MIDI CC. A LANE'S IS ITS CHANNEL; ITS INSERTS ARE ON IT TOO.", R (23 + w + 16, 20, 780.0f - (23 + w + 16), 17), fLbl, col::black, juce::Justification::centredLeft);
            text (g, "RETURNS, MASTER, GLIDE, SNAPSHOT KNOBS: CHANNEL 16. REST THE MOUSE ON A CONTROL FOR WHAT IT DOES.", R (23 + w + 16, 38, 780.0f - (23 + w + 16), 17), fLbl, col::black, juce::Justification::centredLeft);
        }
        // NEW: held, the rig as it starts, for a new track (beside the flag, where LEARN's keys and INFO's lines go when they are up)
        if (page == pMain && ses.learning < 0 && ses.arrEdit < 0 && ! info)
        {
            const R nk (23 + w + 16, 17.5f, 40, 40);
            const float f = holdFill (aNewTrack);
            key (g, nk, f > 0.0f ? col::white.darker (0.55f) : col::white, pressed (aNewTrack) ? 6.0f : 2.0f);
            if (f > 0.0f)
            {
                if (! (recording || printing))
                {
                    juce::Graphics::ScopedSaveState ss (g);
                    g.reduceClipRegion (nk.withWidth (nk.getWidth() * f).getSmallestIntegerContainer());
                    if (lit) skin.key (g, nk, col::redLit, Parts::kHeld);
                    else { g.setColour (col::redLit); g.fillRect (nk.reduced (2.0f)); }
                }
            }
            text (g, "NEW", R (23 + w + 16 + 46, 17.5f, 110, 40), fLegend, col::black, juce::Justification::centredLeft);
        }
        if (transShown()) drawTrans (g, transX());
        if (rig())
        {
            // the pages, the whole instrument's (Wiley, Dec 14: "move the library, module, arrange buttons into the top bar as
            // those are system wide modes"), and how loud it is
            struct K { int act; const char* label; float w; juce::Colour fill; bool on; };
            const K keys[3] = { { aLibrary, "LIBRARY", 92, col::white, false }, { aMacros, "MODULE", 86, col::white, false },
                                { aArrange, "ARRANGE", 96, ses.arrPlaying() ? col::green : col::white, ses.arrPlaying() } };
            float kx = 812.0f;
            for (const auto& k : keys)
            {
                const R kr (kx, 17.5f, k.w, 40);
                key (g, kr, k.fill, pressed (k.act) ? 6.0f : 2.0f, k.on);
                text (g, k.label, kr, fLbl, col::black);
                kx += k.w + 6.0f;
            }
            auto db = [] (float d) { if (std::abs (d) < 0.05f) d = 0.0f; return ((d > 0.0f ? "+" : "") + String (d, 1)).replaceCharacter ('-', (juce::juce_wchar) 0x2212); };
            const float lu = eng.lufs.load();
            const R lr (kx + 6.0f, 26.5f, 808.0f + dx - 10.0f - (kx + 6.0f), 22);
            loudBarRect = lr.expanded (2.0f);
            window (g, lr, col::black);
            textRaw (g, "LUFS " + (lu < -60.0f ? String ("--") : db (lu)) + "   LIMIT " + db (-eng.limGr.load()) + "   CLIP " + db (-eng.clipGr.load()), lr, fNote, col::lit);
        }
        // SNAPSHOT: everything on the main screen, kept (beside REC and RUN: the three keys of a set)
        key (g, R (808 + dx, 17.5f, 40, 40), col::yellow, pressed (aSnapshot) ? 6.0f : 2.0f);
        text (g, "SNAPSHOT", R (854 + dx, 17.5f, 92, 40), fLegend, col::black, juce::Justification::centredLeft);
        // REC: press to start a take, hold to end it. The time it has run stands in for its name.
        {
            const bool on = recorder != nullptr && recorder->recording();
            key (g, R (950 + dx, 17.5f, 40, 40), on ? (recorder->lostSeconds() > 0.0 ? col::amber : col::red) : col::putty,
                 pressed (aRec) ? 6.0f : 2.0f, on);
            String t ("REC");
            if (on) { const auto s = (juce::int64) recorder->seconds(); t = String (s / 3600) + ":" + String ((s / 60) % 60).paddedLeft ('0', 2) + ":" + String (s % 60).paddedLeft ('0', 2); }
            text (g, t, R (996 + dx, 17.5f, 70, 40), fLegend, col::black, juce::Justification::centredLeft);
            if ((page == pMain || page == pMacros) && recNote.isNotEmpty() && juce::Time::getMillisecondCounter() - recNoteAt < recNoteMs())
            {
                // (a note goes left from SNAPSHOT as far as TRANSITION's FIRE and ARM, over what it plays; a longer one is cut short)
                const float most = 798.0f - (transShown() ? transX() + 112.0f : 30.0f);
                String t = recNote;
                while (t.length() > 8 && std::ceil (tw (fNote, t)) + 12.0f > most) t = t.dropLastCharacters (4);
                if (t.length() < recNote.length()) t << "...";
                plate (g, 798.0f - (std::ceil (tw (fNote, t)) + 12.0f), 24.5f, t, fNote, 6, col::white, col::black);
            }
        }
        // SETUP is SETUP whatever is lit. Under its name, on every page, PHONES: a small plate, green while it is lit (this output
        // is then split while a snapshot plays in the headphones); pressed, it is lit or put out, as H does.
        text (g, "SETUP", R (1116 + dx, 16.5f, 60, 22), fLegend, col::black, juce::Justification::centredLeft);
        plate (g, 1116.0f + dx, 39.5f, "PHONES", fLbl, 4, eng.phones() ? col::green : col::putty, col::black, 18);
        text (g, "RUN", R (1222 + dx, 16.5f, 40, 22), fLegend, col::black, juce::Justification::centredLeft);
        // (the hundred and thirty-sixth build) FILL, under RUN's name: held, the whole rig fills
        plate (g, 1220.0f + dx, 39.5f, "FILL", fLbl, 4, eng.fillHeldRig() ? col::yellow : col::putty, col::black, 18);
        text (g, "PANIC", R (1314 + dx, 17.5f, 56, 40), fLegend, col::black, juce::Justification::centredLeft);
        key (g, R (1070 + dx, 17.5f, 40, 40), col::white, pressed (aAudio) ? 6.0f : 2.0f);
        key (g, R (1176 + dx, 17.5f, 40, 40), eng.isRunning() ? col::green : col::putty, pressed (aRun) ? 6.0f : 2.0f, eng.isRunning());      // (RUN latches: down while it runs)
        key (g, R (1268 + dx, 17.5f, 40, 40), col::red, pressed (aPanic) ? 6.0f : 2.0f);
        // following an outside clock, the tempo is that clock's and says so
        readout (g, R (1373 + dx, 17.5f, 96, 40), eng.following() ? "CLOCK IN" : "TEMPO", eng.valueText (cx::kTempo));
        barSig = barNow();
        readout (g, R (1487 + dx, 17.5f, 72, 40), "KEY", eng.valueText (cx::kKey));
        knobCtl = cx::kGlide; knobLight = col::lit;
        knob (g, 1597 + dx, 37.5f, 40, eng.shown (cx::kGlide), Kind::List, 12, col::lit);
        knobCtl = -1;
        if (info) number (g, cx::kGlide, R (1597 + dx - 14, 37.5f - 10 - (lit ? 3.0f : 0.0f), 28, 20), col::lit);
        readout (g, R (1621 + dx, 17.5f, 84, 40), "GLIDE", eng.valueText (cx::kGlide));
        if (seen (g, bar)) lastShown[(size_t) cx::kGlide] = eng.shown (cx::kGlide);
    }
    if (! collect) return;
    if (page == pMain && ses.learning >= 0)
    {
        hit (R (learnKeysX(), 17.5f, 40, 40).expanded (3), hAct, aLearnKeep, 0);
        hit (R (learnKeysX() + 96, 17.5f, 40, 40).expanded (3), hAct, aLearnDrop, 0);
    }
    if (editShown())
    {
        hit (R (editKeysX(), 17.5f, 40, 40).expanded (3), hAct, aEditKeep, 0);
        hit (R (editKeysX() + 96, 17.5f, 40, 40).expanded (3), hAct, aEditDrop, 0);
    }
    if (page == pMain && ses.learning < 0 && ses.arrEdit < 0 && ! info) hit (R (23 + std::ceil (tw (fFlag, "SF-000")) + 28.0f + 16, 17.5f, 40, 40), hAct, aNewTrack, 0);
    if (transShown())
    {
        const float x = transX();
        hit (R (x, 17.5f, 40, 40), hAct, aTransFire, 0);
        hit (R (x + 44, 38.5f, 64, 20), hAct, aTransArm, 0);
        const float cols[3] = { x + 112, x + 178, x + 292 }, ws[3] = { 62, 110, 76 };
        for (int c = 0; c < 3; ++c) { hit (R (cols[c] - 2, 16.5f, ws[c], 20), hAct, aTransBars + c * 2, 0); hit (R (cols[c] - 2, 38.5f, ws[c], 20), hAct, aTransLevel + c * 2, 0); }
    }
    if (rig())
    {
        hit (R (812, 17.5f, 92, 40), hAct, aLibrary, 0);
        hit (R (910, 17.5f, 86, 40), hAct, aMacros, 0);
        hit (R (1002, 17.5f, 96, 40), hAct, aArrange, 0);
    }
    hit (R (808 + dx, 17.5f, 40, 40), hAct, aSnapshot, 0);
    hit (R (950 + dx, 17.5f, 40, 40), hAct, aRec, 0);
    hit (R (1070 + dx, 17.5f, 40, 40), hAct, aAudio, 0);
    hit (R (1114 + dx, 38.5f, 56, 20), hAct, aPhones, 0);         // (PHONES, under SETUP's name: on every page)
    hit (R (1176 + dx, 17.5f, 40, 40), hAct, aRun, 0);
    hit (R (1218 + dx, 38.5f, 42, 20), hAct, aFillRig, 0);
    hit (R (1268 + dx, 17.5f, 40, 40), hAct, aPanic, 0);
    hit (R (1373 + dx, 17.5f, 96, 40), hRead, cx::kTempo, 0);
    hit (R (1487 + dx, 17.5f, 72, 40), hRead, cx::kKey, 0);
    hit (R (1573 + dx, 15.5f, 132, 44), hKnob, cx::kGlide, 0);
}

float Screen::slideGoal() const
{
    // the column of the panel CONFIG is open on goes to the third column, the one beside CONFIG
    if (! cfgOpen || page != pMain) return 0.0f;
    const int num = laneNumber (cfg.lane) - 1;
    const int col = cfg.kind == 0 ? (num < 5 ? num : num - 5) : cfg.kind == 1 ? cfg.slot : cfg.kind >= 3 ? 4 : 3;
    return (float) (2 - col) * 282.0f;
}

void Screen::drawMain (G& g)
{
    // CONFIG slides in from the left over two columns; the top three rows move to bring its panel beside it
    const float ease = cfgT * cfgT * (3.0f - 2.0f * cfgT);
    const R cfgR (23.0f - 564.0f * (1.0f - ease), 78, 554, 894);
    const float left = cfgT > 0.001f ? std::max (9.0f, std::floor (cfgR.getRight())) : 9.0f;
    // (lit: the rows pass out of sight short of the case's rolled edge)
    rowsClip = lit ? R (std::max (left, 17.0f), 64, 1712.0f - std::max (left, 17.0f), 912) : R (left, 64, 1710.0f - left, 912);
    if (collect) { masterRect = {}; for (auto& lr : laneLuRect) lr = {}; }
    {
        const juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (rowsClip.getSmallestIntegerContainer());
        skin.setClip (&rowsClip);
        const size_t first = hits.size();
        for (int copy = -1; copy <= 1; ++copy)
        {
            const float dx = slideX + (float) copy * 1692.0f;       // six columns of 282
            if (23.0f + dx >= rowsClip.getRight() || 1705.0f + dx <= rowsClip.getX()) continue;
            const juce::Graphics::ScopedSaveState moved (g);
            g.addTransform (juce::AffineTransform::translation (dx, 0.0f));
            shift = dx; skin.setShift (dx);
            for (int l = 0; l < kLanes; ++l)
            {
                const int n = laneNumber (l) - 1, col = n < 5 ? n : n - 5, row = n < 5 ? 0 : 1;      // (where its number puts it)
                drawLane (g, l, R (23.0f + (float) col * 282.0f, row == 0 ? 78.0f : 430.0f, 272, 344));
            }
            drawSnapPanel (g, R (1433, 78, 272, 344));
            for (int sl = 0; sl < kSlots; ++sl) drawInsert (g, sl, R (23.0f + (float) sl * 282.0f, 782, 272, 190));
            drawReturns (g, R (869, 782, 272, 190));
            drawMaster (g, R (1151, 782, 554, 190));
            shift = 0.0f; skin.setShift (0.0f);
        }
        skin.setClip (nullptr);
        // what is off the screen or behind CONFIG cannot be touched
        if (collect) hits.erase (std::remove_if (hits.begin() + (long) first, hits.end(), [this] (const Hit& h) { return ! h.r.intersects (rowsClip); }), hits.end());
    }
    drawSequencer (g, R (23, 980, 1682, 110));
    // the pointer (a controller's wheel): a frame round the module it is on
    if (ses.pointing)
        if (const R pr = stopRects[(size_t) Session::placeOf (ses.pointAt)]; ! pr.isEmpty() && vis (g, pr))
        {
            // (read from the whole rig's distance: the eye is home while it moves)
            g.setColour (col::black);  g.drawRect (pr.expanded (1.0f), 12.0f);
            g.setColour (col::yellow); g.drawRect (pr.reduced (1.0f), 8.0f);
        }
    if (cfgT > 0.001f && (collect || vis (g, cfgR)))
    {
        const juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (juce::Rectangle<int> (9, 64, 1710, 912));
        const R cfgClip (9, 64, 1710, 912);
        skin.setClip (&cfgClip);
        drawConfig (g, cfgR);
        skin.setClip (nullptr);
    }
}

// =============================================================================================== THE BANKS
// (the hundred and forty-third build) Wiley, Dec 8, with ChatGPT's spec for the Grid: "after that's done, get started on the
// revamp of the main interface". LEFT CONFIG | LEFT'S COLUMN | RIGHT'S COLUMN | RIGHT CONFIG. Then: "make it so that the selected
// modules are at the top of the column", "reserve the space in the column below for the three inserts for that module", "so
// rather than scrolling, we just select. And for times when I'm working just on the screen, we could have an up/down arrow
// over each lane to cycle through the column." A column is its bank's: what the bank is on at the top, its inserts under it.
namespace
{
    constexpr float kColTop = 78.0f, kColH = 894.0f, kLaneBankH = 362.0f;
    constexpr float kLowTop = kColTop + 400.0f;         // MASTER, then the snapshots, under the two lanes, both columns wide
    const Colour kLeftHue (0xff2E9BD6), kRightHue (0xffD98A2B);         // (the Grid's SEL LEFT and SEL RIGHT, a little deeper: the tags over the panels)
}

void Screen::swapSide()
{
    auto& o = stash;
    std::swap (cfg, o.cfg); std::swap (cfgOpen, o.open); std::swap (ses.cfgTouched, o.touched);
    std::swap (cfgStale, o.stale); std::swap (cfgSeen, o.seen); std::swap (cfgOpenSeen, o.openSeen);
    std::swap (cfgView, o.view); std::swap (cfgViewShown, o.viewShown); std::swap (cfgAge, o.age); std::swap (cfgRows, o.rows); std::swap (cfgSeek, o.seek);
    std::swap (cfgMenuOf, o.menuOf); std::swap (cfgMenuClosed, o.menuClosed); std::swap (eqSel, o.eqSel);
    std::swap (cfgAt, o.at); std::swap (cfgPage, o.page); std::swap (cfgGraphRects, o.graphRects); std::swap (cfgParams, o.params);
    std::swap (cfgName, o.name); std::swap (cfgNote, o.note); std::swap (cfgStatus, o.status);
    std::swap (cfgDisplay, o.display); std::swap (cfgRect, o.rect); std::swap (eqRect, o.eq); std::swap (eqGraph, o.eqGraph); std::swap (loudRect, o.loud);
    std::swap (dispHandles, o.handles); std::swap (loadOpen, o.loadOpen); std::swap (loadScroll, o.loadScroll); std::swap (eqCostShown, o.eqCost);
    std::swap (saysOf, o.says); std::swap (loopText, o.loopText); std::swap (loopStamp, o.loopStamp); std::swap (loopLane, o.loopLane); std::swap (loopTempo, o.loopTempo); std::swap (loopSerial, o.loopSerial);
    cfgSide = 1 - cfgSide;
}

Engine::Target Screen::testSideTarget (int side) { return side == cfgSide ? cfg : stash.cfg; }

int Screen::sideAt (juce::Point<float> p) const
{
    if (studioOn()) {
        if (studioEq.contains (p)) return eqSide;
        for (int b=0;b<2;++b) if (studioSidebar[b].contains (p) || colRect[(size_t)b].contains (p)) return b;
        return -1;
    }
    if (rig() && rigEq().contains (p)) return juce::jlimit (0, 1, eqSide);      // (the centre's EQ / GROOVE: its owner's)
    for (int s = 0; s < 2; ++s) if (bankCfgRect[(size_t) s].contains (p) || colRect[(size_t) s].contains (p)) return s;
    return -1;
}

void Screen::setBanksView (bool on)
{
    if (on == banksOn) return;
    if (on)
    {
        stash = SideState();
        stash.cfg = ses.banks[1].inspect; stash.open = true;
        cfgSide = 0;
        bankRevSeen = { { 0xffffffffu, 0xffffffffu } };
        bankPageSeen = { { -1, -1 } };
        banksOn = true;
        syncBanks();
    }
    else
    {
        sideTo (0);
        banksOn = false;
        cfgOpen = false;
    }
    if (three) refreshNow();        // (the stage: the other layout, recorded again at once)
    repaint();
}

// Each side's CONFIG is open on what its bank inspects, whatever else has moved it.
void Screen::syncBanks()
{
    const int was = cfgSide;
    if (ses.eqBank != eqBankSeen && eqBankSeen >= 0) eqSide = juce::jlimit (0, 1, ses.eqBank);      // (an EF44's press brought the EQ to its bank)
    for (int s : { 1 - was, was })
    {
        sideTo (s);
        const auto t = ses.banks[(size_t) s].inspect;
        if (! cfgOpen || cfg.kind != t.kind || cfg.lane != t.lane || cfg.slot != t.slot)
        {
            cfg = t; cfgOpen = true; cfgStale = true; cfgName = {}; cfgNote = {}; loadOpen = false;
            cfgSeen = cfg; cfgOpenSeen = true;
        }
        // (THE RIG: a bank put on another lane, by either hand, has the centre's EQ)
        if (const int tg = ses.banks[(size_t) s].target; tg != bankTargetSeen[(size_t) s]) { if (bankTargetSeen[(size_t) s] != -1) eqSide = s; bankTargetSeen[(size_t) s] = tg; }
        if (const auto& bk = ses.banks[(size_t) s]; (bk.config ? bk.page : -1) != bankPageSeen[(size_t) s])
        {
            // (an EN16 put on a page of CONFIG: its panel shows the view that page is in)
            bankPageSeen[(size_t) s] = bk.config ? bk.page : -1;
            if (bk.config) { cfgView = juce::jlimit (0, kCfgViews - 1, bk.page / 2); cfgStale = true; }
        }
        bankRevSeen[(size_t) s] = ses.banks[(size_t) s].revision;
    }
    ses.eqBank = eqBankSeen = juce::jlimit (0, 1, eqSide);
}

std::vector<Screen::ColItem> Screen::columnItems (int side) const
{
    std::vector<ColItem> v;
    const int t = ses.banks[(size_t) side].target;
    // (the hundred and forty-fourth build) the lane alone, its three inserts' MIX under its knobs; their faces are its CONFIG's
    // fifth page. MASTER (RIGHT on it from a controller): its returns, as MASTER and the snapshots have their own place below.
    if (t == Session::kMasterTarget) v.push_back ({ 3, -1, 0, 30.0f, 190.0f });
    else v.push_back ({ 0, t, 0, 30.0f, kLaneBankH });
    return v;
}

void Screen::stepBank (int side, int by)
{
    if (side < 0 || side > 1) return;
    std::vector<int> stops;
    for (int n = side == 0 ? 0 : Session::kLeftLanes; n < (side == 0 ? Session::kLeftLanes : kLanes); ++n) if (! mini::hides (laneOrder()[(size_t) n])) stops.push_back (laneOrder()[(size_t) n]);
    const int n = (int) stops.size();
    const int now = (int) (std::find (stops.begin(), stops.end(), ses.banks[(size_t) side].target) - stops.begin());
    // (RIGHT on MASTER, from a controller: down to its first lane, up to its last)
    const int to = now >= n ? (by > 0 ? 0 : n - 1) : ((now + by) % n + n) % n;
    ses.selectTarget (side, stops[(size_t) to]);
    sideTo (side);
    repaint();
}

juce::Rectangle<float> Screen::testLaneBlock (int lane) const
{
    const int side = Session::bankOf (lane);
    if (side < 0 || ses.banks[(size_t) side].target != lane) return {};
    if (rig()) return ses.banks[(size_t) side].seq ? R() : toCase (rigBank (side));       // (THE RIG: the bank's 4x4, on PERFORM; in the window's points, as the checks press)
    return R (colRect[(size_t) side].getX(), kColTop + 30.0f, 272, kLaneBankH);
}

// MASTER, a column wide: TAPE COMP LIMIT GAIN, CLIP and the limiter's TRIM and POCKETS, the drum bus's four, the loudness.
// (Its meters are the MIX page's, in RIGHT's CONFIG.)
void Screen::drawMasterCompact (G& g, R r)
{
    if (off (g, r)) return;
    const float x0 = r.getX() + 5, y0 = r.getY() + 5, body = y0 + 32;
    stopAt (16, r.translated (shift, shiftY).getIntersection (rowsClip));
    hit (r, hFront, Session::fMaster, 0);
    panel (g, r, col::grey);
    title (g, x0, y0, "MASTER", true);
    {
        const String says = ses.finishAt > 0 ? "FIN " + String (ses.finishPct()) : String ("FIN OFF");
        const float fw = std::ceil (tw (fLbl, says)) + 8.0f, fx = r.getRight() - 5 - fw;
        plate (g, fx, y0 + 4, says, fLbl, 4, ses.finishAt > 0 ? col::amber : col::putty, col::black, 18);
        hit (R (fx - 2, y0 + 3, fw + 4, 20), hAct, aFinish, 0);
        const float lx = fx - 14;
        g.setColour (tone (col::black)); g.fillRect (R (lx, y0 + 5, 9, 18));
        g.setColour (ses.faultLit() || eng.overLately() ? col::amber : tone (col::grey)); g.fillRect (R (lx + 2, y0 + 7, 5, 14));
    }
    for (int k = 0; k < 3; ++k) control (g, cx::kMaster + k, x0 + (float) k * 66, body, 64, col::lit);
    control (g, cx::kGain, x0 + 198, body, 64, col::lit);
    {
        const R kr (x0 + 66 + 49, body - 7, 16, 16);        // COMP's C: the rest of the master's compressor, in CONFIG
        const bool open = cfgOpen && cfg.kind == 4;
        if (vis (g, kr)) { key (g, kr, open ? col::black : col::white, 2.0f, open); textRaw (g, "C", kr, fLbl, inkOn (cap (open ? col::black : col::white), open ? col::lit : col::black)); }
        hit (kr.expanded (1), hConfig, 4, 0);
    }
    const float y2 = body + 77;
    control (g, cx::kClip, x0, y2, 64, col::lit);
    {
        const bool held = eng.hold();
        auto db = [] (float d) { if (std::abs (d) < 0.05f) d = 0.0f; return ((d > 0.0f ? "+" : "") + String (d, 1)).replaceCharacter ('-', (juce::juce_wchar) 0x2212); };
        const String says = (held ? "HELD " : "TRIM ") + db (held ? eng.heldDb() : eng.autoTrim.load());
        const R pr (x0 + 70, y2 + 6, 64, 20);
        if (vis (g, pr)) { window (g, pr, held ? col::amber : col::putty); textRaw (g, says, pr, fLbl, inkOn (glass (held ? col::amber : col::putty), col::black)); }
        hit (pr.expanded (1, 2), hAct, aTrimHold, 0);
        const R kr (x0 + 140, y2 + 5, 22, 22);
        const bool on = eng.target (cx::kPkG) > 0.0f;
        key (g, kr, on ? col::green : col::white, pressed (aPockets) ? 6.0f : 2.0f);
        if (on && vis (g, kr)) textRaw (g, eng.valueText (cx::kPkG).retainCharacters ("0123456789"), kr, fNote, inkOn (cap (col::green), col::black));
        text (g, "POCKETS", R (x0 + 165, y2 + 5, 60, 22), fLbl, col::black, juce::Justification::centredLeft);
        hit (R (x0 + 138, y2 + 3, 90, 26), hAct, aPockets, 0);
        const float lu = eng.lufs.load();
        text (g, "LUFS " + (lu < -60.0f ? String ("--") : db (lu)) + "   LIMIT " + db (-eng.limGr.load()) + "   CLIP " + db (-eng.clipGr.load()),
              R (x0 + 70, y2 + 34, 190, 18), fNote, col::black, juce::Justification::centredLeft);
    }
    const float y3 = y2 + 77;
    if (vis (g, R (x0, y3, 140, 22))) text (g, "DRUM BUS", R (x0, y3, 100, 22), fLegend, col::black, juce::Justification::centredLeft);
    {
        const R kr (x0 + 100, y3, 22, 22);
        const bool open = cfgOpen && cfg.kind == 3;
        if (vis (g, kr)) { key (g, kr, open ? col::black : col::white, 2.0f, open); textRaw (g, "C", kr, fLbl, inkOn (cap (open ? col::black : col::white), open ? col::lit : col::black)); }
        hit (kr.expanded (1), hConfig, 3, 0);
    }
    for (int k = 0; k < kBusKnobs; ++k) control (g, cx::kBus + k, x0 + (float) k * 66, y3 + 26, 64, col::lit);
}

void Screen::drawColumn (G& g, int side)
{
    const R cr = colRect[(size_t) side];
    const juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (cr.expanded (4.0f).getSmallestIntegerContainer());
    const R clipWas = rowsClip;
    rowsClip = cr;
    skin.setClip (&rowsClip);
    const float x = cr.getX();
    const auto& bank = ses.banks[(size_t) side];
    // ▲ ▼ and what the bank is on: the hand's way through the column, as the Grid's selection is the controller's
    {
        const R up (x, kColTop, 40, 24), down (x + 232, kColTop, 40, 24), mid (x + 46, kColTop, 180, 24);
        for (int k = 0; k < 2; ++k)
        {
            const R kr = k == 0 ? up : down;
            if (vis (g, kr))
            {
                key (g, kr, col::white, pressed (-1) ? 6.0f : 2.0f);
                juce::Path tri;
                const float cxm = kr.getCentreX(), cym = kr.getCentreY() + (k == 0 ? -1.0f : 1.0f);
                if (k == 0) tri.addTriangle (cxm - 7, cym + 4, cxm + 7, cym + 4, cxm, cym - 5);
                else tri.addTriangle (cxm - 7, cym - 4, cxm + 7, cym - 4, cxm, cym + 5);
                g.setColour (inkOn (cap (col::white), col::black)); g.fillPath (tri);
            }
            hit (kr, hBankStep, side, k == 0 ? -1 : 1);
        }
        if (vis (g, mid))
        {
            const String name = bank.target == Session::kMasterTarget ? String ("MASTER") : String (laneNumber (bank.target)) + " " + lanes()[(size_t) bank.target].name;
            text (g, String (side == 0 ? "LEFT: " : "RIGHT: ") + name, mid, fLbl, col::black);
        }
    }
    for (auto& it : columnItems (side))
    {
        const R ir (x, kColTop + it.top, 272, it.h);
        switch (it.kind)
        {
            case 0: drawLane (g, it.lane, ir); break;
            default: drawReturns (g, ir); break;
        }
    }
    rowsClip = clipWas;
    skin.setClip (nullptr);
}

// NOTE REC and LIVE INPUT, in a few words, for a lane: what the take is doing, what was last said of it (three seconds), or that
// its notes in from outside are off (LOOP: a take kept)
juce::String Screen::recStatus (int l) const
{
    const int st = eng.recLane() == l ? eng.recState() : Engine::recIdle;
    if (st == Engine::recArmed)
    {
        const double to = (eng.recStartBeats() - eng.recHeardBeats()) / kStepBeats;
        return eng.isRunning() && eng.recStartBeats() > 0.0 && to > 0.0 ? "ARMED: IN " + String ((int) std::ceil (to)) : String ("ARMED: WAITING FOR RUN");
    }
    if (st == Engine::recTaking)
    {
        const int len = (int) std::lround ((eng.recEndBeats() - eng.recStartBeats()) / kStepBeats);
        const int at = juce::jlimit (1, std::max (1, len), (int) std::floor ((eng.recHeardBeats() - eng.recStartBeats()) / kStepBeats) + 1);
        return "RECORDING " + String (at) + " / " + String (len);
    }
    if (eng.recSaidLane() == l && recSaidSeen == eng.recSaidCount() && juce::Time::getMillisecondCounter() - recSaidAt < 3000u)
        switch (eng.recSaid())
        {
            case Engine::rsKept:      return "KEPT: LOOP, LIVE INPUT OFF";
            case Engine::rsEmpty:     return "EMPTY: NOTHING PLAYED";
            case Engine::rsCancelled: return "CANCELLED";
            case Engine::rsBusy:      return "BUSY: ANOTHER LANE IS RECORDING";
            case Engine::rsUndone:    return "UNDONE";
            case Engine::rsNotTop:    return "NOT UNDONE: CHANGED SINCE";
            default: break;
        }
    if (! eng.liveInput (l) || eng.liveClosing (l)) return "LOOP: LIVE INPUT OFF";
    return {};
}

void Screen::seqSideTo (int side)
{
    const int lane = ses.banks[(size_t) side].target;
    if (lane < 0 || lane >= kLanes || lane == ses.activeLane) return;
    for (int s = 0; s < 2; ++s) if (ses.banks[(size_t) s].target == ses.activeLane) { seqSel[(size_t) s] = ses.selStep; seqPage[(size_t) s] = ses.page; }
    ses.activeLane = lane; ses.selStep = seqSel[(size_t) side]; ses.page = seqPage[(size_t) side];
    ses.touch();
}

// A bank's sequencer, in half the strip: the lane and its keys at the left, the sixteen steps (and the overview of the eight
// pages over them), the generator at the right. Smaller keys; the same hand as the whole strip's.
void Screen::drawSeqHalf (G& g, R r, int side)
{
    seqRects[(size_t) side] = r;
    if (off (g, r)) return;
    panel (g, r, col::putty);
    const int l = ses.banks[(size_t) side].target;
    const float x0 = r.getX() + 5, y0 = r.getY() + 5;
    if (l < 0 || l >= kLanes)
    {
        text (g, "MASTER: NO STEPS OF ITS OWN", R (x0 + 6, y0, 400, 26), fLegend, col::black, juce::Justification::centredLeft);
        return;
    }
    hit (r, hFront, Session::fSeq, 0);
    const auto& d = lanes()[(size_t) l];
    const Pattern pat = ses.pattern (l);
    const int moves = ses.keyMoves (l);
    const int len = std::max (1, pat.length);
    const bool notes = eng.lanePlaysNotes (l);
    // the lane, M, REC, FILL
    const String num (laneNumber (l));
    const float wTag = std::max (26.0f, std::ceil (tw (fLbl, num)) + 8.0f);
    if (vis (g, R (x0, y0, wTag, 22))) { window (g, R (x0, y0, wTag, 22), col::black); textRaw (g, num, R (x0, y0, wTag, 22), fLbl, col::lit); }
    const float wn = plate (g, x0 + wTag, y0, d.name, fLbl, 5, col::white, col::black, 22);
    const int muteCtl = cx::lane (l, cx::kSeqMute);
    const bool seqOff = eng.shown (muteCtl) > 0.5f;
    float kx = x0 + wTag + wn + 3;
    auto smallKey = [&] (R kr, const String& label, Colour fill, bool on)
    {
        if (vis (g, kr)) { key (g, kr, fill, 2.0f, on); textRaw (g, label, kr, fNote, inkOn (cap (fill), on && fill == col::red ? col::white : col::black)); }
    };
    {
        const R mk (kx, y0, 22, 22);
        smallKey (mk, "M", seqOff ? col::amber : col::putty, seqOff);
        if (seen (g, mk)) lastShown[(size_t) muteCtl] = eng.shown (muteCtl);
        hit (mk.expanded (1), hToggle, muteCtl);
        kx += 25;
    }
    const int recSt = eng.recLane() == l ? eng.recState() : Engine::recIdle;
    {
        const bool flash = recSt == Engine::recArmed && (juce::Time::getMillisecondCounter() / 250) % 2 == 0;
        const R rk (kx, y0, 32, 22);
        smallKey (rk, "REC", recSt == Engine::recTaking || flash ? col::red : col::putty, recSt == Engine::recTaking || flash);
        hit (rk.expanded (1), hAct, aStepRec, 0);
        kx += 35;
    }
    {
        const bool on = eng.fillSounding (l) || eng.fillHeldLane (l);
        const R fk (kx, y0, 32, 22);
        smallKey (fk, "FILL", on ? col::yellow : col::putty, on);
        hit (fk.expanded (1), hAct, aFillLane, 0);
        kx += 35;
    }
    // LENGTH, and the keys that change the pattern or the step chosen
    const float ky = y0 + 36;
    knob (g, x0 + 18, ky + 15, 30, (float) len / 128.0f, Kind::Knob, 0, col::lit);
    if (vis (g, R (x0, ky + 32, 40, 14))) textRaw (g, String (len), R (x0, ky + 32, 36, 14), fNote, tone (col::black));
    hit (R (x0, ky - 2, 36, 34), hLen, l, 0);          // (a: its lane, for its tag: showTags)
    {
        static const char* const labels[5] = { "<", ">", "RAT", "NOTE", "OCT" };
        static const int acts[5] = { aNudgeL, aNudgeR, aRatchet, aNote, aOctave };
        for (int k = 0; k < 5; ++k)
        {
            const R kr (x0 + 40 + (float) k * 34, ky, 30, 30);
            const bool present = k < 3 || notes;
            if (! present) { if (vis (g, kr)) hollow (g, kr.getCentreX(), kr.getCentreY(), 30, false); continue; }
            smallKey (kr, k < 2 ? String (labels[k]) : String(), col::yellow, pressed (acts[k]));
            if (k >= 2 && vis (g, R (kr.getX() - 2, kr.getBottom() + 1, 34, 14))) textRaw (g, labels[k], R (kr.getX() - 2, kr.getBottom() + 1, 34, 14), fNote, tone (col::black));
            hit (kr.expanded (1), hAct, acts[k], 0);
        }
    }
    // (the hundred and forty-fifth build) LIVE INPUT, at the right of the header: lit while notes in from outside come through
    // this lane; and under the keys what NOTE REC and LIVE INPUT have to say
    {
        const bool open = eng.liveInput (l) && (! eng.followMode() || eng.followLane() == l);
        const R lk (r.getRight() - 5 - 38, y0, 38, 22);
        smallKey (lk, "LIVE", open ? (ink != 0 ? col::white : col::green) : col::putty, open);      // (the outline look fills a green key solid, its word lost: white there)
        hit (lk.expanded (1), hAct, aLiveIn, 0);
        const String says = recStatus (l);
        if (says.isNotEmpty() && vis (g, R (x0, r.getBottom() - 19, 210, 14)))
            textRaw (g, says, R (x0, r.getBottom() - 19, 210, 14), fNote, recSt != Engine::recIdle ? col::red : tone (col::black), juce::Justification::centredLeft);
    }
    // the overview over the steps (eight pages of sixteen), and the sixteen
    const float x1 = x0 + 216;
    const int playing = eng.isRunning() ? (int) (((juce::int64) std::floor (eng.songPos() / kStepBeats)) % len) : -1;
    seqLast[(size_t) side] = playing;
    const int pg = juce::jlimit (0, 7, ses.page);
    for (int w = 0; w < 8; ++w)
    {
        const R pr (x1 + (float) w * 50, y0, 46, 14);
        if (vis (g, pr))
        {
            if (lit) skin.window (g, pr.reduced (0.5f), glass (col::white));
            if (w == pg) { g.setColour (tone (col::black)); g.drawRect (pr, 2.0f); }
            for (int j = 0; j < 16; ++j)
            {
                const int i = w * 16 + j;
                const R c (pr.getX() + 3 + (float) j * 2.5f, pr.getY() + 3, 2, 8);
                const bool in = i < len;
                g.setColour (! in ? tone (col::putty) : i == playing ? col::green : pat.steps[(size_t) i].on ? tone (col::black) : tone (col::white));
                g.fillRect (c);
            }
        }
        hit (pr.expanded (0, 3), hPageSel, w, 0);
    }
    const bool learning = ses.lockLane.load() == l;
    for (int j = 0; j < 16; ++j)
    {
        const int i = pg * 16 + j;
        const auto& x = pat.steps[(size_t) i];
        const bool in = i < len, on = in && x.on;
        const float sx = x1 + (float) j * 24 + (float) (j / 4) * 4;
        const R kr (sx, ky, 22, 30), inner = kr.reduced (2);
        hit (kr, hStep, i, 0);
        const R lk (sx, y0 + 19, 22, 12);
        if (in) hit (lk.expanded (0, 2), hLock, i, 0);
        if (! vis (g, R (sx - 4, y0 + 17, 30, 84))) continue;
        const bool now = in && i == playing;
        // (the hundred and forty-fifth build) a gate over one step runs on, as on the whole strip: through unlit steps as a tie,
        // into a lit one as legato
        int k = -1;
        if (in) for (int q = i - 1; q >= 0; --q) if (pat.steps[(size_t) q].on) { k = q; break; }
        const bool tied = k >= 0 && pat.steps[(size_t) k].ratchet == 1;
        const float end = tied ? std::min ((float) k + pat.steps[(size_t) k].gate, (float) len) : 0.0f;
        float carry = 0.0f; bool bridge = false;
        if (tied)
        {
            if (on) bridge = end >= (float) i + kLegatoOver - 0.001f;
            else { carry = juce::jlimit (0.0f, 1.0f, end - (float) i); if (carry < 0.03f) carry = 0.0f; bridge = carry > 0.0f; }
        }
        if (in)
        {
            const int state = learning && ses.lockStep == i ? Session::lkLearn : x.lock ? Session::lkLocked : Session::lkOff;
            slide (g, lk, state == Session::lkLearn ? 0 : state == Session::lkLocked ? 2 : 1,
                   state == Session::lkLearn ? col::yellow : state == Session::lkLocked ? col::green : cap (col::putty), state != Session::lkOff);
        }
        if (lit) { if (in) key (g, kr, now ? col::green : col::white, 2.0f, now); else hollow (g, kr.getCentreX(), kr.getCentreY(), 22, false); }
        else if (in) { g.setColour (col::black); g.fillRect (kr); g.setColour (now ? col::green : col::white); g.fillRect (inner); }
        else { g.setColour (col::sea); g.drawRect (kr.reduced (0.5f), 1.0f); }
        g.setColour (seqOff ? (night() ? night::dim : col::grey) : now ? inkOn (cap (col::green), col::black) : tone (col::black));
        if (on)
        {
            const int rr = juce::jlimit (1, 4, x.ratchet);
            const float slotW = inner.getWidth() / (float) rr, h = std::round (x.vel * inner.getHeight());
            for (int q = 0; q < rr; ++q)
            {
                const float w = std::max (2.0f, std::round (std::min (x.gate, 1.0f) * slotW) - (rr > 1 ? 1.0f : 0.0f));
                g.fillRect (R (inner.getX() + std::round ((float) q * slotW), inner.getBottom() - h, w, h));
            }
        }
        else if (carry > 0.0f)
        {
            const float h = std::round (pat.steps[(size_t) k].vel * inner.getHeight());
            g.fillRect (R (inner.getX(), inner.getBottom() - h, std::round (carry * inner.getWidth()), h));
        }
        if (bridge && j > 0)
        {
            const float gap = 2.0f + (j % 4 == 0 ? 4.0f : 0.0f), hk = std::round (pat.steps[(size_t) k].vel * inner.getHeight());
            const float h = on ? std::min (5.0f, hk) : hk;
            g.fillRect (R (sx - gap - 2, inner.getBottom() - h, gap + 4, h));
        }
        const bool sel = in && i == ses.selStep;
        const R nb (sx - 3, ky + 32, 28, 13);
        if (sel) { g.setColour (tone (col::black)); g.fillRect (nb); }
        textRaw (g, notes && on ? Session::noteSays (x, moves) : String (i + 1), nb, fNote, sel ? (night() ? col::black : col::lit) : tone (col::black));
    }
    // the step chosen, or the take: the line over the generator
    const float x2 = x1 + 404;
    {
        String st = learning ? "STEP " + String (ses.lockStep + 1) + (ses.lockFull ? " FULL" : " LEARN") : ses.selStep >= 0 && ses.selStep < len ? "STEP " + String (ses.selStep + 1) : String();
        if (recSt == Engine::recArmed) st = ! eng.isRunning() ? String ("REC AT RUN") : "REC IN " + String (std::max (1, (int) std::ceil (eng.recStartBeats() - eng.recHeardBeats() - 1.0e-6)));
        else if (recSt == Engine::recTaking) st = "REC " + String (juce::jlimit (1, len, (int) std::floor ((eng.recHeardBeats() - eng.recStartBeats()) / kStepBeats) + 1)) + "/" + String (len);
        const int style = juce::jlimit (0, Engine::kFillStyles - 1, (int) std::lround (eng.target (cx::fl (l)) * (float) (Engine::kFillStyles - 1)));
        static const char* const shortName[Engine::kFillStyles] = { "NONE", "ROLL", "DBL", "STUT", "DROP" };
        const String sn = String ("FILL ") + shortName[style];
        const R fs (x2, y0, std::ceil (tw (fNote, sn)) + 10, 18);
        if (vis (g, fs)) plate (g, fs.getX(), fs.getY(), sn, fNote, 5, style == Engine::fillNone ? col::putty : col::white, col::black, 18);
        hit (fs, hAct, aFillStyle, 0);
        if (st.isNotEmpty()) plate (g, fs.getRight() + 4, y0, st, fNote, 5, recSt != Engine::recIdle ? col::red : learning ? col::yellow : col::white, recSt != Engine::recIdle ? col::white : col::black, 18);
    }
    // the generator: RANDOM and EUCLID, and HITS ROTATE ACCENTS SEED
    {
        const int armed = ses.genType[(size_t) l];
        const R rk (x2, ky, 30, 30), ek (x2 + 34, ky, 30, 30);
        smallKey (rk, String(), armed == 0 ? col::green : col::putty, armed == 0);
        smallKey (ek, String(), armed == 1 ? col::green : col::putty, armed == 1);
        if (vis (g, R (x2 - 4, ky + 31, 72, 14))) { textRaw (g, "RND", R (x2 - 2, ky + 32, 34, 13), fNote, tone (col::black)); textRaw (g, "EUC", R (x2 + 32, ky + 32, 34, 13), fNote, tone (col::black)); }
        hit (rk.expanded (1), hAct, aGen0, 0);
        hit (ek.expanded (1), hAct, aGen1, 0);
        static const char* const shortLabel[4] = { "HITS", "ROT", "ACC", "SEED" };
        for (int k = 0; k < 4; ++k)
        {
            const float cxm = x2 + 85 + (float) k * 35, cym = ky + 15;
            if (k == 3 && armed == 1) { hollow (g, cxm, cym, 30, true); continue; }
            const int ctl = cx::gen (l, k);
            const auto& c = eng.control (ctl);
            if (vis (g, R (cxm - 18, ky - 2, 36, 48)))
            {
                const float v = shownOf (ctl);
                if (seen (g, R (cxm - 16, ky, 32, 32))) lastShown[(size_t) ctl] = v;
                knobCtl = ctl; knobLight = col::lit;
                knob (g, cxm, cym, 30, v, c.kind, c.steps(), col::lit);
                knobCtl = -1;
                textRaw (g, shortLabel[k], R (cxm - 18, ky + 32, 36, 13), fNote, tone (col::black));
            }
            hit (R (cxm - 17, cym - 17, 34, 34), hKnob, ctl, 0);
        }
    }
}

void Screen::drawBanks (G& g)
{
    // (the hundred and sixty-second build: THE RIG. Its columns of lanes and its two sequencer strips are gone: a bank's lane is
    // its 4x4 below its CONFIG, its steps that 4x4 in SEQ)
    drawRig (g);
}

void Screen::openConfig (Engine::Target t)
{
    ses.openConfig (t);
    if (cfgOpen) { cfgStale = true; cfgName = {}; cfgNote = {}; loadOpen = false; }
    cfgSeen = cfg; cfgOpenSeen = cfgOpen;
}

void Screen::drawConfig (G& g, R r)
{
    cfgRect = r;
    hit (r, hBlock);
    panel (g, r, col::grey);
    if(studioOn())gridPad(g,r,Colour(0xff1c2025));
    const float x0 = r.getX() + 5, y0 = r.getY() + 5;
    auto* p = eng.processorFor (cfg);
    String tag, name;
    if (cfg.kind == 0) { tag = String (laneNumber (cfg.lane)); name = lanes()[(size_t) cfg.lane].name; }
    else if (cfg.kind == 1)
    {
        tag = String (laneNumber (cfg.lane)) + "." + String (cfg.slot + 1);
        const int t = eng.insertType (cfg.lane, cfg.slot);
        name = t >= 0 ? String (effects()[(size_t) t].name) : String ("EMPTY");
    }
    else if (cfg.kind == 3) { tag = "M"; name = "DRUM BUS"; }
    else if (cfg.kind == 4) { tag = "M"; name = "COMPRESSOR"; }
    else if (cfg.kind == Engine::kMixPage) { tag = "M"; name = "MIX"; }
    else { tag = cfg.slot == 0 ? "A" : "B"; name = cfg.slot == 0 ? "DUB" : "SPACE"; }
    const bool mixPage = cfg.kind == Engine::kMixPage;       // (the mix: the engine's own page, no module's)
    // (Grid R9) a lane's CONFIG on the expanded panel: drawn as the deck is (GridConfig.inc). The lane is named over the
    // panel already, so the page's keys begin at its left edge.
    const bool big = studioOn() && cfg.kind == 0 && r.getWidth() > 800.0f;
    const float wTag = std::max (30.0f, std::ceil (tw (fLegend, tag)) + 10.0f);
    float x = x0;
    if (! big)
    {
        this->tag (g, R (x0, y0, wTag, 26), tag);
        x = x0 + wTag;
        x += plate (g, x, y0, name, fLegend, 8, col::white, col::black) + 2;
    }
    // (the hundred and thirty-ninth build) a lane's CONFIG: four pages in one frame, the same for every lane and model (drawLanePage)
    const bool paged = cfg.kind == 0;
    if (! paged) x += plate (g, x, y0, "CONFIG", fNote, 6, col::white, col::black) + 6;
    else x += 4;
    const float headLeft = x;               // (the title row from here: the three views' keys, below)
    const R cr (r.getRight() - 27, y0 + 2, 22, 22);
    float headRight = cr.getX() - 8;
    if (! rig())                            // (THE RIG: its CONFIG is always open, so there is nothing to close)
    {
        key (g, cr, col::white);
        text (g, "X", cr, fLbl, col::black);
        hit (cr.expanded (2), hAct, aCfgClose, 0);
    }

    if (cfgStale || ++cfgAge > 12) { cfgPage = p != nullptr || mixPage ? eng.setupPage (cfg) : Engine::SetupPage(); cfgParams = cfgPage.list; cfgStale = false; cfgAge = 0; }
    if (paged)
    {
        // the page that is up, from the start: the display shows what that page is of
        if (cfgSeek >= 0) { if (cfgSeek < (int) cfgParams.size() && cfgParams[(size_t) cfgSeek].page >= 0) cfgView = cfgParams[(size_t) cfgSeek].page; cfgSeek = -1; }
        // (the hundred and forty-fourth build) THE BANKS: a fifth page, the lane's three inserts
        cfgView = juce::jlimit (0, Engine::SetupPage::kPages - (banksOn ? 0 : 1), cfgView);
        cfgViewShown = cfgView;
        if (cfgMenuOf >= (int) cfgParams.size() || (cfgMenuOf >= 0 && cfgParams[(size_t) cfgMenuOf].page != cfgView)) cfgMenuOf = -1;
        // 1 SETUP, 2 SOURCE, 3 SHAPE, 4 MOTION: the page that is up lit
        static const char* const tabs[Engine::SetupPage::kPages + 1] = { "1 SETUP", "2 SOURCE", "3 SHAPE", "4 MOTION", "5 INSERTS" };
        float kx = headLeft;
        const float tabW = banksOn ? 70.0f : 74.0f;
        for (int v = 0; v < Engine::SetupPage::kPages + (banksOn && ! rig() ? 1 : 0); ++v)       // (THE RIG: the inserts are under the page, whole, not a page of it)
        {
            const bool up = v == cfgViewShown;
            const R kr (kx, y0 + 1, tabW + (v == Engine::SetupPage::kPages ? 10.0f : 0.0f), 24);
            if(big){
                // (the page's name without its number; none lit while one of the inserts' own pages is up in its place)
                gridKey(g,R(kx,y0+2,168,44),tabs[v]+2,aCfgView1+v,0,up&&insPage[juce::jlimit(0,1,cfgSide)]<0,cfgSide==0?Colour(0xffff921b):Colour(0xff2ae4e9),hAct);
                kx+=174.0f;continue;
            }
            if(studioOn()){
                gridKey(g,kr,tabs[v],aCfgView1+v,0,up,cfgSide==0?Colour(0xffff7841):Colour(0xff5cd9ef),hAct);
                kx+=tabW+2.0f;continue;
            }
            key (g, kr, up ? col::yellow : col::white, pressed (aCfgView1 + v) ? 6.0f : 2.0f, up);
            text (g, tabs[v], kr, fLbl, col::black);
            hit (kr.expanded (1), hAct, aCfgView1 + v, 0);
            kx += tabW + 2.0f;
        }
        if (cfgViewShown == Engine::SetupPage::kPages) { cfgMenuOf = -1; drawInsertsPage (g, R (r.getX(), y0 + 32, r.getWidth(), r.getBottom() - y0 - 32), cfg.lane); return; }
    }
    else cfgMenuOf = -1;
    // (an insert's CONFIG, THE BANKS: back to the lane's three)
    if (banksOn && cfg.kind == 1)
    {
        const float bw = 76.0f;
        const R kr (cr.getX() - 6 - bw, y0 + 1, bw, 24);
        key (g, kr, col::white, pressed (aCfgView5) ? 6.0f : 2.0f);
        text (g, "INSERTS", kr, fLbl, col::black);
        hit (kr.expanded (1), hAct, aInsBack, 0);
        headRight = kr.getX() - 8;
    }
    // the parameter last touched, with its value (a lane's page says each control's value on its cell)
    if (! paged) for (auto& sp : cfgParams)
        if (sp.id == cfgName)
        {
            const String v = (sp.group.startsWith ("MOTION") ? sp.group + " " : String()) + sp.name + "   " + sp.text.toUpperCase();
            headRight = cr.getX() - 8 - (std::ceil (tw (fNote, v)) + 12);
            plate (g, headRight, y0, v, fNote, 6, col::white, col::black);
            headRight -= 6;
            break;
        }

    float y = y0 + (big ? 56.0f : 34.0f);
    cfgDisplay = {};
    loudRect = {};
    if (p == nullptr && ! mixPage)
    {
        text (g, "THIS SLOT IS EMPTY. CLICK ITS NAME ON THE MAIN SCREEN TO PUT AN EFFECT IN IT.", R (x0, y, 544, 40), fLbl, col::black, juce::Justification::centredLeft);
        return;
    }
    if (! mixPage)
    {
        auto& m = p->mod();
        // (the hundred and nineteenth build: SYNTH's grew to 230 for its table. Over a lane's EQ that leaves its four rows of
        // knobs too little, so a display is given no more than leaves them 75 each, under the line the module says of
        // itself. SYNTH's gives up the room from its table's row; SAMPLE's 156 never needs to.)
        const float roomFor = r.getBottom() - 6 - (eqPage() && ! rig() ? 286.0f : 0.0f) - y - 6.0f - 28.0f - 20.0f - 4.0f * 75.0f;
        // (the hundred and thirty-ninth build: a lane's is 544 by 200 whatever its model, so that nothing under it moves)
        // (the hundred and sixty-second build: THE RIG's CONFIG is 566 high, its EQ in the centre: a lane's display is 172)
        if (const int dh = paged ? lanePageDisplayH() : juce::jmin (230, m.displayHeight(), std::max (sf::SampleEngine::kDisplayHeight, (int) std::floor (roomFor))); dh > 0)
        {
            // the module's own display: waveform, in and out points, cue points. It takes the mouse.
            cfgDisplay = studioOn() && paged && r.getWidth()>800
                ? R (x0, y, r.getWidth()-10, kBigDisplay) : R (x0, y, 544, (float) dh);
            if (vis (g, cfgDisplay))
            {
                keepColour (cfgDisplay);
                if (recording) skin.window (g, cfgDisplay, juce::Colours::black);       // (in 3D it is a display like the others: what it shows is light)
                g.setColour (juce::Colours::black); g.fillRect (cfgDisplay);
                if (! recording)
                {
                    const juce::Graphics::ScopedSaveState state (g);
                    g.reduceClipRegion (cfgDisplay.getSmallestIntegerContainer());
                    m.displayPage (paged ? cfgViewShown : -1);
                    if (paged && cfgViewShown >= 2) drawPageDisplay (g, cfgDisplay, cfgViewShown);      // (SHAPE's and MOTION's: what they shape and move)
                    else m.paint (g, cfgDisplay);
                }
                if (lit && ! three)
                {
                    // set into the plate: the cut shades its upper and left edges
                    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.6f), 0.0f, cfgDisplay.getY(), juce::Colours::transparentBlack, 0.0f, cfgDisplay.getY() + 7.0f, false));
                    g.fillRect (cfgDisplay.withHeight (7.0f));
                    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.4f), cfgDisplay.getX(), 0.0f, juce::Colours::transparentBlack, cfgDisplay.getX() + 5.0f, 0.0f, false));
                    g.fillRect (cfgDisplay.withWidth (5.0f));
                    g.setColour (juce::Colours::white.withAlpha (0.45f));
                    g.fillRect (R (cfgDisplay.getX(), cfgDisplay.getBottom(), cfgDisplay.getWidth(), 1.0f));
                }
            }
            if (! paged || cfgViewShown < 2) hit (cfgDisplay, hDisplay);
            else hit (cfgDisplay, hCfgDisp);        // (SHAPE's and MOTION's: their points dragged)
            if (paged && cfgViewShown == 3 && cfg.kind == 0) motionHits (cfgDisplay);       // (the hundred and sixtieth build: MOTION's editor)
            y += cfgDisplay.getHeight() + 6;
        }
        // what the module says of itself, and where a dropped file goes: onto this panel, for this panel
        String status = m.statusLine();
        const bool plain = cfg.kind == 0 && ses.playsSample (cfg.lane);        // (a lane playing a sample: PLAIN is there, beside LOAD)
        if (cfg.kind == 0 && m.acceptsFiles())
        {
            const String f = juce::File (eng.laneFile (cfg.lane)).getFileName();
            // (what the sample the lane holds is heard to be: a few numbers it carries, no file read. The hundred and sixtieth build:
            // this read the file, at every draw while the two banks' CONFIGs showed different samples, or the lane's had come by a
            // snapshot)
            saysOf = f.isNotEmpty() ? ses.sampleSays (cfg.lane) : Session::SampleSays();
            // (LOOP on: how many bars the file is taken for and the tempo it was made at, first, where a long name cannot push it off)
            if (! saysOf.has) { loopText.clear(); loopSerial = 0; }
            else if (loopStamp != eng.stateStamp() || loopLane != cfg.lane || loopTempo != eng.tempo() || loopSerial != saysOf.serial)      // (asked again only when something has moved)
            { loopStamp = eng.stateStamp(); loopLane = cfg.lane; loopTempo = eng.tempo(); loopSerial = saysOf.serial; loopText = ses.loopSays (cfg.lane, saysOf); }
            if (loopText.isNotEmpty()) status << (status.isEmpty() ? "" : "   ") << "LOOP " << loopText;
            status << (status.isEmpty() ? "" : "   ") << (f.isNotEmpty() ? "FILE: " + f : big ? String ("NO FILE") : m.fileHint() + " ON THIS LANE");
            // (what the file is heard to be: its loudest point, which nothing here raises, and the note that plays it at its own pitch)
            if (f.isNotEmpty() && saysOf.has) status << "   PEAK " << String (saysOf.peakDb, 1) << " DB" << (saysOf.pitched ? "   ROOT " + saysOf.root : String());
        }
        else if (cfg.kind != 0 && eng.acceptsFiles (cfg) && status.isEmpty())
            status = m.acceptsFiles() ? m.fileHint() + ", ONTO THIS PANEL" : String ("DROP AN IMPULSE RESPONSE ONTO THIS PANEL TO MAKE SPACE A CONVOLUTION REVERB");
        if (cfgNote.isNotEmpty()) status = cfgNote;
        const bool takesFile = eng.acceptsFiles (cfg);
        // (the hundred and nineteenth build) CHOP: SYNTH's SAMPLE and RECORDING frames cut as Ableton cuts them, a key on this row
        int chopAt = -1;
        if (takesFile && ! plain && cfg.kind == 0)
            if (const int fi = p->paramIndex ("sy_frames"); fi >= 0)
                for (auto& sp : cfgParams)
                    if (sp.id == "model" && sp.choices[juce::jlimit (0, std::max (0, sp.choices.size() - 1), (int) std::lround (sp.value * (float) std::max (1, sp.choices.size() - 1)))] == "SYNTH") chopAt = fi;
        const bool chopKey = chopAt >= 0;
        if (big)
        {
            // (Grid R9) one line, always there, so that nothing under it moves: what the module says, and the file's keys
            gridCfgStatus (g, R (x0, y, r.getWidth() - 10.0f, 46.0f), status, takesFile, plain, chopKey, chopKey && p->param (chopAt)->getValue() > 0.5f);
            y += 54.0f;
        }
        else if (status.isNotEmpty() || takesFile)
        {
            status = status.toUpperCase();
            float more = 0.0f;          // (the height of what a long line runs on into, under the keys)
            if (status.isNotEmpty())
            {
                const bool resample = takesFile && cfg.kind == 0;         // (RESAMPLE: a lane only)
                const float most = (plain ? 392.0f : takesFile ? 468.0f : 544.0f) - (resample ? 96.0f + 76.0f : 0.0f) - (chopKey ? 76.0f : 0.0f);     // (and RECORD beside it; and CHOP: SYNTH's)
                // (The ninety-sixth build: a line too long for its window runs on under the keys, the panel's width, as many
                // lines as it needs up to three. It was cut off with dots, and what PLAIN says of what still colours a
                // sample, its inserts and sends, was the part cut.)
                String head = status; juce::StringArray rest;
                if (std::ceil (tw (fNote, status)) + 12.0f > most)
                {
                    juce::StringArray words; words.addTokens (status, " ", "");
                    String line; int at = 0; head = {};
                    for (; at < words.size(); ++at) { const String next = line.isEmpty() ? words[at] : line + " " + words[at]; if (tw (fNote, next) + 12.0f > most && line.isNotEmpty()) break; line = next; }
                    head = line; line = {};
                    for (; at < words.size(); ++at)
                    {
                        const String next = line.isEmpty() ? words[at] : line + " " + words[at];
                        if (tw (fNote, next) + 12.0f > 544.0f && line.isNotEmpty()) { rest.add (line); line = words[at]; } else line = next;
                    }
                    if (line.isNotEmpty()) rest.add (line);
                    // (as many as leave the grids' four rows their height above the lane's EQ: none at all, under a
                    // sample's display, and the bar says it whole. Hundredth build: they ran on into the EQ)
                    const float floorAt = r.getBottom() - 6 - (eqPage() && ! rig() ? 286.0f : 0.0f);
                    const int fits = paged ? 0 : juce::jlimit (0, 3, (int) std::floor ((floorAt - (y + 28) - 20.0f - 4.0f * 83.0f - 6.0f) / 15.0f));      // (a lane's: one line, its page under it in its place)
                    while (rest.size() > fits) { rest.remove (rest.size() - 1); if (! rest.isEmpty()) rest.set (rest.size() - 1, rest[rest.size() - 1] + " ..."); else head = head + " ..."; }
                }
                const R sr (x0, y, std::min (most, std::ceil (tw (fNote, head)) + 12.0f), 22);
                window (g, sr, col::white);
                g.setColour (tone (col::black)); g.setFont (fNote);
                g.drawText (head, sr.reduced (6, 0), juce::Justification::centredLeft, true);
                if (! rest.isEmpty())
                {
                    more = (float) rest.size() * 15.0f + 6.0f;
                    const R rr (x0, y + 26, 544, more - 2.0f);
                    window (g, rr, col::white);
                    g.setColour (tone (col::black)); g.setFont (fNote);
                    for (int k = 0; k < rest.size(); ++k) g.drawText (rest[k], R (rr.getX() + 6, rr.getY() + 2 + (float) k * 15.0f, rr.getWidth() - 12, 15), juce::Justification::centredLeft, true);
                }
            }
            if (takesFile)
            {
                // LOAD: the same as dropping a file here, from a list in this panel (so with the window full screen too)
                const R lr (x0 + 474, y - 1, 70, 24);
                key (g, lr, loadOpen ? col::green : col::yellow, pressed (aLoad) ? 6.0f : 2.0f, loadOpen);
                text (g, "LOAD", lr, fLbl, col::black);
                hit (lr.expanded (2), hAct, aLoad, 0);
                if (cfg.kind == 0)
                {
                    // RESAMPLE: the bars of the snapshot last taken or recalled become this lane's sample
                    const R rr (x0 + (plain ? 302.0f : 378.0f), y - 1, 90, 24);
                    key (g, rr, col::white, pressed (aResample) ? 6.0f : 2.0f);
                    text (g, studioOn()?"RSAMP":"RESAMPLE", rr, fLbl, col::black);
                    hit (rr.expanded (2), hAct, aResample, 0);
                    // RECORD (the hundred and thirty-second build): what comes in, into this lane's sampler. Red while it takes.
                    const bool on = takeLane == cfg.lane;
                    const R kr ((chopKey ? x0 + 302.0f : rr.getX()) - 76.0f, y - 1, 70, 24);
                    key (g, kr, on ? col::red : col::white, pressed (aRecordIn) ? 6.0f : 2.0f, on);
                    text (g, studioOn()?"REC":"RECORD", kr, fLbl, on ? col::white : col::black);
                    hit (kr.expanded (2), hAct, aRecordIn, 0);
                }
                if (chopKey)
                {
                    const bool on = p->param (chopAt)->getValue() > 0.5f;
                    const R cr (x0 + 302, y - 1, 70, 24);
                    key (g, cr, on ? col::green : col::white, pressed (aChop) ? 6.0f : 2.0f, on);
                    text (g, "CHOP", cr, fLbl, col::black);
                    hit (cr.expanded (2), hAct, aChop, 0);
                }
                if (plain)
                {
                    // PLAIN: the lane set to play its sample as it was recorded
                    const R pr (x0 + 398, y - 1, 70, 24);
                    key (g, pr, col::white, pressed (aSamplePlain) ? 6.0f : 2.0f);
                    text (g, "PLAIN", pr, fLbl, col::black);
                    hit (pr.expanded (2), hAct, aSamplePlain, 0);
                }
            }
            y += 28 + more;
        }
        if (loadOpen && takesFile) { drawLoad (g, R (x0, y, big ? std::min (r.getWidth() - 10.0f, 760.0f) : 544.0f, r.getBottom() - 8 - y)); return; }
        loadOpen = false;
    }
    // The controls (the ninety-fourth build): the page is six grids of four by four, each control in a cell that is its
    // own on every page that has it (Engine::setupPage), and two grids are up at a time, side by side: a lane's LANE and
    // SOUND, its MODEL and LAYER, its SAMPLE and MOTION; an effect's EFFECT and TIME, and its BANDS and MOTION. The three
    // keys in the title row choose which. A cell whose control is away is drawn empty, with its name: on the lane's panel
    // for now (a model's own knobs have its place there, or it is one of the model's own that the panel has), or not this
    // model's or this setting's. Nothing is ever put in another's cell, so no control moves, whatever is turned.
    // (Wiley, Nov 19: "Every config page needs to be broken down into a 4x4 grids. each grid position can contain a knob
    // or a button. Any knob that's shared between lane configs should always be in exactly the same place.")
    // (The E16 holds them in the list's order, twelve to a page of its CONFIG: while it is on one, its twelve are numbered here.)
    // (a lane's EQ is listed last, for the E16: here it is its graph, at the foot of the panel, and not knobs)
    int total = (int) cfgParams.size();
    const float eqH = eqPage() && ! rig() ? 286.0f : 0.0f;
    if (eqPage()) while (total > 0 && cfgParams[(size_t) total - 1].group.startsWith ("EQ ")) --total;
    const float floorY = r.getBottom() - 6 - eqH;
    // (R7) No EQ at this page's foot: where the graph is is forgotten only by a paint of everything. A part-paint (a knob's
    // patch, the stage's print of one tile) came through here, forgot it, and never reached the centre's EQ to learn it
    // again: its bands' dots then answered no hand until the whole screen was next drawn (Wiley, Dec 21: "band dots
    // won't drag in expanded config view").
    if (eqH > 0.0f) drawEq (g, R (x0, floorY + 4, 544, eqH - 4)); else if (collect) { eqRect = {}; eqGraph = {}; }
    layoutConfig (total);
    if (paged && big)
    {
        const R area (x0 + 4.0f, y0 + 56.0f + kBigDisplay + 6.0f + 54.0f, r.getWidth() - 18.0f, r.getBottom() - 8.0f - (y0 + 56.0f + kBigDisplay + 6.0f + 54.0f));
        if (const int ip = insPage[juce::jlimit (0, 1, cfgSide)]; ip >= 0) gridInsertPage (g, area, juce::jlimit (0, 1, cfgSide), ip);
        else gridLanePage (g, area, total);
        return;
    }
    if (paged)
    {
        drawLanePage (g, x0, r.getY() + 77.0f + (cfgDisplay.isEmpty() ? (float) lanePageDisplayH() : cfgDisplay.getHeight()), total);
        return;
    }
    if (cfgSeek >= 0) { if (cfgSeek < total && cfgParams[(size_t) cfgSeek].grid >= 0) cfgView = cfgParams[(size_t) cfgSeek].grid / 2; cfgSeek = -1; }
    cfgView = juce::jlimit (0, kCfgViews - 1, cfgView);
    int view = cfgView;         // (a page with no such view, an effect's second: its first is shown, and the choice is kept)
    if (! cfgPage.hasView (view)) for (int v = 0; v < kCfgViews; ++v) if (cfgPage.hasView (v)) { view = v; break; }
    cfgViewShown = view;
    {
        // the three views' keys: lit, the one that is up; dull, one this page has not got
        float kx = headLeft;
        for (int v = 0; v < kCfgViews; ++v)
        {
            const bool there = cfgPage.hasView (v), up = v == view;
            if (v >= 3 && ! there) continue;         // (the fourth and fifth: only where a page has them)
            const R kr (kx, y0 + 1, 26, 24);
            key (g, kr, ! there ? col::putty : up ? col::yellow : col::white, pressed (aCfgView1 + v) ? 6.0f : 2.0f, up);
            text (g, String (v + 1), kr, fLbl, col::black);
            if (there) hit (kr.expanded (1), hAct, aCfgView1 + v, 0);
            kx += 28.0f;
        }
    }
    // the cells: four across in each grid at 64, the two grids a wider gap apart; the rows as tall as there is room for
    // between the display and the EQ (a sample's strip on the display takes some), the knobs smaller where they are short
    const float cellW = kCfgCell, gap = 544.0f - 8.0f * kCfgCell - 8.0f, gx0 = x0 + 4.0f, headH = 20.0f;
    const float rowH = juce::jlimit (75.0f, 108.0f, std::floor ((floorY - y - headH) / 4.0f));
    const float kd = rowH >= 92.0f ? 40.0f : rowH >= 83.0f ? 34.0f : 28.0f, top = rowH >= 100.0f ? 6.0f : rowH >= 83.0f ? 2.0f : 1.0f;       // (75 to 83: under SYNTH's big display)
    auto gridX = [&] (int side) { return gx0 + (float) side * (4.0f * cellW + gap); };
    auto cellAt = [&] (int grid, int cell) { return R (gridX (grid % 2) + (float) (cell % 4) * cellW, y + headH + (float) (cell / 4) * rowH, cellW, rowH); };
    // a control's name as its cell prints it: with its row's word where the row has one (MOTION's 1 and 2, a band's LOW, MID, HIGH)
    auto nameIn = [&] (int grid, int cell, const String& name)
    {
        const String& tag = cfgPage.rowTag[grid][cell / 4];
        return tag.isEmpty() || (grid == 4 && cell < 4) ? name : tag.containsOnly ("0123456789") ? name + " " + tag : tag + " " + name;
    };
    for (int side = 0; side < 2; ++side)
    {
        const int grid = view * 2 + side;
        const String& title = cfgPage.title[grid];
        if (title.isEmpty()) continue;
        const float hx = gridX (side);
        if (vis (g, R (hx, y, 4.0f * cellW, headH)))
        {
            float tx = hx + plate (g, hx, y, title, fLbl, 5, col::black, col::white, 15) + 4;
            if (cfgPage.says[grid].isNotEmpty()) plate (g, tx, y, cfgPage.says[grid].toUpperCase(), fLbl, 5, col::white, col::black, 15);
        }
        if (cfgPage.note[grid].isNotEmpty() && vis (g, R (hx, y + headH, 4.0f * cellW, rowH)))
        {
            g.setColour (tone (col::black).withAlpha (0.55f)); g.setFont (fLbl);
            g.drawFittedText (cfgPage.note[grid], R (hx + 6, y + headH + 8, 4.0f * cellW - 12, 40).getSmallestIntegerContainer(), juce::Justification::centredLeft, 3, 0.8f);
        }
    }
    // THE MIX's readout, where its second grid would be: the whole mix's loudness as it leaves, three ways, its peak, and
    // what the limiter and its clipper are taking off. Pressed, the integrated figure starts again.
    if (mixPage && view == 0)
    {
        const R lr (gridX (1), y + headH + 4, 4.0f * cellW, std::min (150.0f, 2.0f * rowH - 8));
        loudRect = lr;
        if (vis (g, lr))
        {
            window (g, lr, col::white);
            auto says = [] (float lu) { return lu < -60.0f ? String ("--") : String (lu, 1).replaceCharacter ('-', (juce::juce_wchar) 0x2212); };
            const float colW = lr.getWidth() / 3.0f;
            const char* const names[3] = { "M  0.4 S", "S  3 S", "I  SINCE RUN" };
            const float lus[3] = { eng.lufsM.load(), eng.lufs.load(), eng.lufsI.load() };
            for (int k = 0; k < 3; ++k)
            {
                text (g, names[k], R (lr.getX() + 8 + (float) k * colW, lr.getY() + 6, colW - 10, 14), fNote, col::black, juce::Justification::centredLeft);
                text (g, says (lus[k]), R (lr.getX() + 8 + (float) k * colW, lr.getY() + 22, colW - 10, 26), fRead, col::black, juce::Justification::centredLeft);
            }
            text (g, "LUFS", R (lr.getX() + 8, lr.getY() + 52, 60, 14), fNote, col::black, juce::Justification::centredLeft);
            auto dbs = [] (float db) { if (std::abs (db) < 0.05f) db = 0.0f; return String (db, 1).replaceCharacter ('-', (juce::juce_wchar) 0x2212); };
            const float pk = std::max (eng.peakL.load(), eng.peakR.load());
            text (g, "PEAK " + (pk < -90.0f ? String ("--") : dbs (pk)) + "   LIMIT " + dbs (-eng.limGr.load()) + "   CLIP " + dbs (-eng.clipGr.load()), R (lr.getX() + 8, lr.getY() + 72, lr.getWidth() - 16, 14), fNote, col::black, juce::Justification::centredLeft);
            text (g, "PRESS: I FROM NOW", R (lr.getX() + 8, lr.getBottom() - 20, lr.getWidth() - 16, 14), fNote, col::black, juce::Justification::centredLeft);
        }
        hit (lr, hAct, aLufsReset, 0);
    }
    // a name on its cell: one line, or two where it is two words and too wide for one, broken at the gap nearest its middle
    // (POCKET / DEPTH, FLUTTER / SPEED, RANDOM / START). The place it breaks at, or -1.
    auto breakOf = [&] (const String& name)
    {
        const int first = name.indexOfChar (' ');
        if (first <= 0 || tw (fLbl, name) <= cellW - 8) return -1;
        int cut = first;
        for (int k = first; k >= 0; k = name.indexOfChar (k + 1, ' ')) if (std::abs (k * 2 - name.length()) < std::abs (cut * 2 - name.length())) cut = k;
        return cut;
    };
    // the cells kept for what is away: a ring where its knob would be, its name, and where it is
    for (const auto& gh : cfgPage.ghosts)
    {
        if (gh.grid / 2 != view) continue;
        const R cr = cellAt (gh.grid, gh.cell);
        if (! vis (g, cr)) continue;
        const float cxm = cr.getCentreX(), cy = cr.getY() + top;
        g.setColour (tone (col::black).withAlpha (gh.onMain ? 0.34f : 0.22f));
        if (gh.kind == Kind::Toggle || gh.kind == Kind::Hold) g.drawRoundedRectangle (R (cxm - 18, cy + 2, 36, kd - 4), 4.0f, 1.2f);
        else g.drawEllipse (R (cxm - kd * 0.5f + 3, cy + 3, kd - 6, kd - 6), 1.2f);
        g.setColour (tone (col::black).withAlpha (gh.onMain ? 0.60f : 0.40f)); g.setFont (fLbl);
        {
            const String shown = nameIn (gh.grid, gh.cell, gh.name);
            const int cut = breakOf (shown);
            auto line = [&] (const String& word, float ly) { g.drawFittedText (word, R (cr.getX() + 4, ly, cellW - 8, 13).getSmallestIntegerContainer(), juce::Justification::centred, 1, 0.6f); };
            if (cut > 0) { line (shown.substring (0, cut), cy + kd + 2); line (shown.substring (cut + 1), cy + kd + 15); }
            else line (shown, cy + kd + 2);
        }
        if (gh.onMain) g.drawFittedText ("ON PANEL", R (cr.getX() + 2, cy + kd + 30, cellW - 4, 13).getSmallestIntegerContainer(), juce::Justification::centred, 1, 0.6f);
    }
    for (int i = 0; i < total; ++i)
    {
        const auto& sp = cfgParams[(size_t) i];
        if (sp.grid < 0 || sp.grid / 2 != view) continue;
        const R cr = cellAt (sp.grid, sp.cell);
        const float left = cr.getX(), w = cellW;
        const float cxm = left + w * 0.5f, cy = cr.getY() + top;
        const R kr (cxm - 20, cy, 40, kd);
        const String rawName = nameIn (sp.grid, sp.cell, sp.name);
        // (R7) Grid: a knob's short legend where it has one of its own; every other name whole, on two lines as ever
        // (it was cut to five letters whatever it was: VARIA, UNISO, IMPAC).
        String shown = rawName;
        if (String brief; studioOn() && sp.kind != Kind::Toggle && sp.kind != Kind::Hold && sp.kind != Kind::List && gs::known (rawName, brief)) shown = brief;
        if (vis (g, cr))
        {
            if (sp.kind == Kind::Toggle) key (g, kr, sp.value > 0.5f ? col::green : col::putty, 2.0f, sp.value > 0.5f);
            else if (sp.kind == Kind::Hold) key (g, kr, col::yellow, sp.value > 0.5f ? 8.0f : 2.0f);
            else knob (g, cxm, cy + kd * 0.5f, (int) kd, sp.value, sp.kind, sp.choices.size(), col::lit);
            // a fader's meter: its level as it goes into the mix, after the fader (-60 to +6 dB, as the master's bars)
            if (mixPage) if (const int k = Engine::mixOfId (sp.id); k >= 0)
            {
                const R mr (cxm + kd * 0.5f + 4, cy, 7, kd);
                const float db = eng.mixDb[(size_t) k].load();
                const float h = mr.getHeight() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f), zero = mr.getHeight() * 60.0f / 66.0f;
                // (a display of its own, dark in either look, as the EQ's graph is)
                g.setColour (Colour (0xff0b0c0b)); g.fillRect (mr);
                g.setColour (db > 0.0f ? col::red : db > -6.0f ? col::amber : col::green); g.fillRect (R (mr.getX() + 1, mr.getBottom() - h, mr.getWidth() - 2, h));
                g.setColour (juce::Colours::white.withAlpha (0.55f)); g.fillRect (R (mr.getX(), mr.getBottom() - zero, mr.getWidth(), 1.0f));     // (0 dB)
            }
            // its name, on two lines where it is two words too wide for one, drawn narrower where a word is wider than its place
            {
                const int cut = breakOf (shown);
                const bool two = cut > 0;       // (and a gap is left between it and its neighbour's)
                auto line = [&] (const String& word, float ly)
                {
                    const R lr (left + 4, ly, w - 8, 13);
                    const float ww = std::min (tw (fLbl, word), lr.getWidth());
                    if (tw (fLbl, word) <= lr.getWidth()) text (g, word, lr, fLbl, col::black);
                    else if (! recording) { g.setColour (tone (col::black)); g.setFont (fLbl); g.drawFittedText (word, lr.getSmallestIntegerContainer(), juce::Justification::centred, 1, 0.6f); }
                    // (for the checks, as legend does: where its letters are, to be held against the plate it is printed on)
                    if (recording) if (const R at = R (cxm - ww * 0.5f, ly + 1.0f, ww, 12.0f).translated (shift, 0.0f); skin.clipNow().has (at.getCentreX(), at.getY() + 3.0f)) legendRects.push_back (at);
                };
                if (two) { line (shown.substring (0, cut), cy + kd + 2); line (shown.substring (cut + 1), cy + kd + 15); }
                else line (shown, cy + kd + 2);
            }
            // INFO: its number while CONFIG is open
            if (info && sp.kind != Kind::Hold && i < e16::kCfgPer * e16::kCfgPages)
                textRaw (g, String (e16::cfgCc (i)), sp.kind == Kind::Toggle ? kr : R (cxm - 14, cy + kd * 0.5f - 10 - (lit ? 3.0f : 0.0f), 28, 20), fLbl, sp.kind == Kind::Toggle ? inkOn (cap (sp.value > 0.5f ? col::green : col::putty), col::black) : col::lit);
            if (sp.kind == Kind::List)
            {
                const R vr (left + 2, cy + kd + 30, w - 4, 15);
                if (lit) skin.window (g, vr, glass (col::white)); else { g.setColour (col::white); g.fillRect (vr); }
                g.setColour (tone (col::black)); g.setFont (fLbl);
                g.drawFittedText (sp.text.toUpperCase(), vr.reduced (2, 0).getSmallestIntegerContainer(), juce::Justification::centred, 1, 0.55f);
            }
            // while the E16 is on a page of CONFIG: which of its twelve knobs this is
            if (ses.cfgE16Page >= 0 && i / e16::kCfgPer == ses.cfgE16Page)
                plate (g, left + 1, cy - 2, String (i % e16::kCfgPer + 1), fLbl, 3, col::lit, col::black, 13);
        }
        hit (kr.expanded (4, 2), hSetup, i, 0);
    }
}

// Where each of CONFIG's controls stands (cfgAt), from its grid and cell (Engine::setupPage): the view it is on (two
// grids to a view), and its row and column of the eight across that are up together. The EQ's have no cell.
void Screen::layoutConfig (int total)
{
    cfgAt.assign ((size_t) total, {});
    for (int i = 0; i < total; ++i)
    {
        const auto& sp = cfgParams[(size_t) i];
        if (sp.grid < 0) continue;
        cfgAt[(size_t) i] = { sp.cell / 4, (sp.grid % 2) * 4 + sp.cell % 4, 1, sp.grid / 2 };
    }
    cfgRows = 4;
}

// (the hundred and thirty-ninth build) A lane's CONFIG page: eight cells across, four rows down, each row's sections named over
// the cells they span. A knob is a cell; a menu one to three (its plate opens a list of its choices, or it is dragged up and down);
// a row of choices two to four, a key each; a switch or a key that is held, a cell; a graph up to four. A cell with nothing in it
// is drawn faintly, so the page's shape is the same whatever is turned. What the lane's main panel has too is the same control,
// with a green dot. (Wiley, Dec 8: "We can also ditch the idea that the config page needs to be controlled via hardware ... the
// config page menu can now be optimized for screen-based workflow.")
void Screen::drawLanePage (G& g, float x0, float y, int total)
{
    const int page = cfgViewShown;
    constexpr float cw = 68.0f, rh = 80.0f, bh = 16.0f;
    using SP = Engine::SetupPage;
    auto cellR = [&] (int row, int col, int w) { return R (x0 + (float) col * cw, y + (float) row * rh, (float) w * cw, rh); };
    bool taken[SP::kRows][SP::kCols] = {};
    // the sections: a name, and a rule under the cells it spans
    for (const auto& b : cfgPage.bands)
    {
        if (b.page != page) continue;
        // (a section with nothing of its own to turn here, SETUP having left it out, is not named)
        bool any = false;
        for (int i = 0; i < total && ! any; ++i) { const auto& sp = cfgParams[(size_t) i]; any = ! sp.away && sp.page == page && sp.row == b.row && sp.col >= b.col && sp.col < b.col + b.w; }
        for (const auto& gr : cfgPage.graphs) any = any || (gr.page == page && gr.row == b.row && gr.col >= b.col && gr.col < b.col + b.w);
        if (! any) continue;
        const R br = cellR (b.row, b.col, b.w).withHeight (bh).reduced (3.0f, 0.0f);
        if (! vis (g, br)) continue;
        g.setColour (tone (col::black).withAlpha (0.35f));
        g.fillRect (R (br.getX(), br.getBottom() - 2.0f, br.getWidth(), 1.0f));
        const float w = std::min (br.getWidth(), std::ceil (tw (fLbl, b.name)) + 10.0f);
        const R tr (br.getX(), br.getY(), w, 14.0f);
        g.setColour (studioOn()?(cfgSide==0?Colour(0xffff7841):Colour(0xff5cd9ef)):tone (col::black)); g.fillRoundedRectangle (tr, 2.0f);
        g.setColour (studioOn()?Colour(0xff101318):tone (col::white)); g.setFont (fLbl);
        g.drawFittedText (b.name, tr.reduced (4.0f, 0.0f).getSmallestIntegerContainer(), juce::Justification::centredLeft, 1, 0.6f);
    }
    // the graphs
    cfgGraphRects.assign (cfgPage.graphs.size(), R());
    for (size_t gi = 0; gi < cfgPage.graphs.size(); ++gi)
    {
        const auto& gr = cfgPage.graphs[gi];
        if (gr.page != page) continue;
        for (int k = 0; k < gr.w; ++k) taken[gr.row][gr.col + k] = true;
        const R cr = cellR (gr.row, gr.col, gr.w);
        const R gr2 (cr.getX() + 4.0f, cr.getY() + bh + 2.0f, cr.getWidth() - 8.0f, rh - bh - 6.0f);
        cfgGraphRects[gi] = gr2;
        hit (gr2, hCfgGraph, (int) gi, 0);
        if (! vis (g, gr2)) continue;
        keepColour (gr2);
        g.setColour (Colour (0xff0b0c0b)); g.fillRoundedRectangle (gr2, 3.0f);
        const auto pts = graphPoints (gr.kind);
        const R in = gr2.reduced (6.0f, 6.0f);
        auto at = [&] (const GraphPoint& q) { return juce::Point<float> (in.getX() + q.x * in.getWidth(), in.getBottom() - q.y * in.getHeight()); };
        juce::Path path;
        for (size_t k = 0; k < pts.size(); ++k) { const auto q = at (pts[k]); if (k == 0) path.startNewSubPath (q); else path.lineTo (q); }
        g.setColour (Colour (0xffe2c33c)); g.strokePath (path, juce::PathStrokeType (1.6f));
        for (const auto& q : pts)
            if (q.xParam >= 0 || q.yParam >= 0)
            {
                const auto c = at (q);
                const bool held = drag.kind == hCfgGraph && mouseIsDown;
                g.setColour (held ? Colour (0xffe2c33c) : juce::Colours::white); g.fillEllipse (c.x - 3.5f, c.y - 3.5f, 7.0f, 7.0f);
            }
    }
    // what the lane's panel has: its cell kept, its name faint (Wiley, Dec 8: "knobs shouldn't be duplicated in config and the main module")
    for (const auto& gh : cfgPage.ghosts)
    {
        if (gh.grid / 2 != page) continue;
        const int row = gh.cell / 4, c = (gh.grid % 2) * 4 + gh.cell % 4;
        taken[row][c] = true;
        const R er = R (x0 + (float) c * cw, y + (float) row * rh + bh, cw, rh - bh).reduced (6.0f, 5.0f);
        if (! vis (g, er) || recording) continue;
        juce::Path box; box.addRoundedRectangle (er, 4.0f);
        juce::Path dashed; const float dl[] = { 3.0f, 3.0f };
        juce::PathStrokeType (0.8f).createDashedStroke (dashed, box, dl, 2);
        g.setColour (tone (col::black).withAlpha (0.16f)); g.fillPath (dashed);
        g.setColour (tone (col::black).withAlpha (0.42f)); g.setFont (fLbl);
        g.drawFittedText (gh.name, er.withTrimmedTop (er.getHeight() * 0.5f - 14.0f).withHeight (14.0f).getSmallestIntegerContainer(), juce::Justification::centred, 1, 0.6f);
        g.setColour (tone (col::black).withAlpha (0.30f));
        g.drawFittedText (studioOn()?"PANEL":"ON PANEL", er.withTrimmedTop (er.getHeight() * 0.5f + 1.0f).withHeight (13.0f).getSmallestIntegerContainer(), juce::Justification::centred, 1, 0.6f);
    }
    // the controls
    for (int i = 0; i < total; ++i)
    {
        const auto& sp = cfgParams[(size_t) i];
        if (sp.page != page || sp.inGraph) continue;
        if (sp.away) continue;          // (SETUP's choices leave it out: its place is kept, empty)
        for (int k = 0; k < sp.w && sp.col + k < SP::kCols; ++k) taken[sp.row][sp.col + k] = true;
        const R cr = cellR (sp.row, sp.col, sp.w);
        const R body (cr.getX(), cr.getY() + bh, cr.getWidth(), rh - bh);
        const float cxm = body.getCentreX();
        const bool shown = vis (g, body);
        const int nc = sp.choices.size();
        const int at = nc > 1 ? juce::jlimit (0, nc - 1, (int) std::lround (sp.value * (float) (nc - 1))) : 0;
        if (sp.kind == Kind::List && sp.seg && nc > 1)
        {
            // a row of choices: a key each, the chosen one lit
            const float segW = (body.getWidth() - 8.0f) / (float) nc;
            for (int c = 0; c < nc; ++c)
            {
                const R kr (body.getX() + 4.0f + (float) c * segW, body.getY() + 6.0f, segW - 3.0f, 26.0f);
                if (shown) { key (g, kr, c == at ? col::yellow : col::white, 2.0f, c == at); g.setFont (fLbl); g.setColour (tone (col::black)); g.drawFittedText (sp.choices[c].toUpperCase(), kr.reduced (3.0f, 0.0f).getSmallestIntegerContainer(), juce::Justification::centred, 1, 0.6f); }
                hit (kr.expanded (1.0f), hCfgSeg, i, c);
            }
        }
        else if (sp.kind == Kind::List && sp.w == 1 && nc == 2)
        {
            // two choices in a cell: a key that says which, pressed for the other
            const R kr (cxm - 29.0f, body.getY() + 6.0f, 58.0f, 26.0f);
            if (shown) { key (g, kr, col::white, 2.0f); g.setFont (fLbl); g.setColour (tone (col::black)); g.drawFittedText (sp.text.toUpperCase(), kr.reduced (3.0f, 0.0f).getSmallestIntegerContainer(), juce::Justification::centred, 1, 0.6f); }
            hit (kr.expanded (2.0f), hSetup, i, 0);
        }
        else if (sp.kind == Kind::List)
        {
            // a menu: a plain dropdown, what it is set to and a chevron; pressed, a standard list (or dragged up and down through it)
            const R mr (body.getX() + 4.0f, body.getY() + 7.0f, body.getWidth() - 8.0f, 24.0f);
            if (shown)
            {
                g.setColour (tone (col::white)); g.fillRoundedRectangle (mr, 3.0f);
                g.setColour (tone (col::black).withAlpha (cfgMenuOf == i ? 0.9f : 0.45f)); g.drawRoundedRectangle (mr.reduced (0.5f), 3.0f, 1.0f);
                g.setColour (tone (col::black)); g.setFont (fLbl);
                const bool rabbitActive = studioOn() && cfg.kind == 0 && sp.id == "model"
                    && juce::isPositiveAndBelow(cfg.lane,kLanes) && eng.rh[cfg.lane].source.load() >= 0;
                g.drawFittedText (rabbitActive ? String("RABBIT HOLE") : sp.text.toUpperCase(), mr.reduced (7.0f, 0.0f).withTrimmedRight (12.0f).getSmallestIntegerContainer(), juce::Justification::centredLeft, 1, 0.55f);
                juce::Path chev; const float tx = mr.getRight() - 13.0f, ty = mr.getCentreY() - 2.0f;
                chev.startNewSubPath (tx, ty); chev.lineTo (tx + 4.0f, ty + 4.0f); chev.lineTo (tx + 8.0f, ty);
                g.strokePath (chev, juce::PathStrokeType (1.4f));
            }
            hit (mr.expanded (2.0f), hSetup, i, 0);
        }
        else if (sp.kind == Kind::Toggle)
        {
            const R kr (cxm - 22.0f, body.getY() + 6.0f, 44.0f, 26.0f);
            if (shown) key (g, kr, sp.value > 0.5f ? col::green : col::putty, 2.0f, sp.value > 0.5f);
            hit (kr.expanded (4.0f, 2.0f), hSetup, i, 0);
        }
        else if (sp.kind == Kind::Hold)
        {
            const R kr (cxm - 22.0f, body.getY() + 6.0f, 44.0f, 26.0f);
            if (shown) key (g, kr, col::yellow, sp.value > 0.5f ? 8.0f : 2.0f);
            hit (kr.expanded (4.0f, 2.0f), hSetup, i, 0);
        }
        else
        {
            if (shown) knob (g, cxm, body.getY() + 21.0f, 36, sp.value, sp.kind, 0, col::lit);
            hit (R (cxm - 24.0f, body.getY(), 48.0f, 42.0f), hSetup, i, 0);
            if (mouseIsDown && drag.kind == hSetup && drag.a == i) { tagParam = sp.id; tagAt = R (cxm - 18.0f, body.getY() + 3.0f, 36.0f, 36.0f); }
        }
        if (! shown) continue;
        // its name (its value: the tag over it while it is in the hand, as the panel's knobs have)
        {
            const R nr (body.getX() + 2.0f, body.getY() + 43.0f, body.getWidth() - 4.0f, 13.0f);
            if (studioOn())
            {
                // (R7) a knob's short legend where it has one of its own; any other name whole, drawn narrower where its
                // cell is narrower than it (it was cut to five letters: IMPAC, KEY F)
                String brief;
                const bool isKnob = sp.kind != Kind::Toggle && sp.kind != Kind::Hold && sp.kind != Kind::List;
                const String nm = isKnob && gs::known (sp.name, brief) ? brief : sp.name;
                if (gridTw (16.0f, nm) <= nr.getWidth() / 0.8f) gridText (g, nr, nm, 16, tone (col::black));
                else if (! recording) { g.setColour (tone (col::black)); g.setFont (fLbl); g.drawFittedText (nm, nr.getSmallestIntegerContainer(), juce::Justification::centred, 1, 0.55f); }
            }
            else if (tw (fLbl, sp.name) <= nr.getWidth()) text (g, sp.name, nr, fLbl, col::black);
            else if (! recording) { g.setColour (tone (col::black)); g.setFont (fLbl); g.drawFittedText (sp.name, nr.getSmallestIntegerContainer(), juce::Justification::centred, 1, 0.55f); }
            if (recording) if (const float ww = std::min (tw (fLbl, sp.name), nr.getWidth()); true)
                if (const R lr = R (cxm - ww * 0.5f, nr.getY() + 1.0f, ww, 12.0f).translated (shift, 0.0f); skin.clipNow().has (lr.getCentreX(), lr.getY() + 3.0f)) legendRects.push_back (lr);
        }
    }
    // the cells with nothing in them: faint, dashed
    for (int row = 0; row < SP::kRows; ++row)
        for (int c = 0; c < SP::kCols; ++c)
        {
            if (taken[row][c]) continue;
            const R er = R (x0 + (float) c * cw, y + (float) row * rh + bh, cw, rh - bh).reduced (6.0f, 5.0f);
            if (! vis (g, er) || recording) continue;
            juce::Path box; box.addRoundedRectangle (er, 4.0f);
            juce::Path dashed; const float dl[] = { 3.0f, 3.0f };
            juce::PathStrokeType (0.8f).createDashedStroke (dashed, box, dl, 2);
            g.setColour (tone (col::black).withAlpha (0.16f)); g.fillPath (dashed);
        }
    // the value of the control in the hand, on the flat screen (in 3D the stage floats it, as the panel's: showTags)
    if (! three && ! recording && mouseIsDown && (drag.kind == hSetup || drag.kind == hCfgDisp || drag.kind == hMotRoute) && tagParam.isNotEmpty() && ! tagAt.isEmpty())
    {
        const auto img = setupTagPicture (tagParam);
        const float s2 = 2.0f, w = (float) img.getWidth() / s2, h = (float) img.getHeight() / s2;
        g.drawImage (img, R (tagAt.getCentreX() - w * 0.5f, tagAt.getY() - h - 6.0f, w, h));
    }
}

// A control of the lane open, in its own units: 0 where it has none.
float Screen::paramPlain (const char* id) const
{
    auto* pr = eng.processorFor (cfg);
    if (pr == nullptr) return 0.0f;
    const int i = pr->paramIndex (id);
    if (i < 0) return 0.0f;
    // (the raw value: a panel knob writes it, not the parameter's own)
    if (auto* raw = pr->apvts.getRawParameterValue (id)) return raw->load();
    auto* prm = pr->param (i);
    return prm->convertFrom0to1 (prm->getValue());
}

// A control of the lane open, 0 to 1, wherever it is turned: the lane's panel knob that has it, or CONFIG.
float Screen::normOf (const String& id) const
{
    auto* pr = eng.processorFor (cfg);
    if (pr == nullptr || id.isEmpty()) return 0.0f;
    const int i = pr->paramIndex (id.toStdString());
    if (i < 0) return 0.0f;
    if (auto* raw = pr->apvts.getRawParameterValue (id)) return pr->param (i)->convertTo0to1 (raw->load());
    return pr->param (i)->getValue();
}
void Screen::setNorm (const String& id, float v)
{
    if (id.isEmpty() || cfg.kind != 0) return;
    v = juce::jlimit (0.0f, 1.0f, v);
    for (int k = 0; k < kLaneKnobs; ++k)
        if (const auto& kd = eng.laneKnob (cfg.lane, k); kd.param != nullptr && id == kd.param)
        { ses.userSet (cx::lane (cfg.lane, k), juce::jlimit (0.0f, 1.0f, (v - kd.lo) / std::max (1.0e-6f, kd.hi - kd.lo))); return; }
    ses.setupByHand (cfg, id, v);
}

// A CONFIG control's tag: its name and its section, its value, and a bar for how far round it stands (the panel's knobs' look).
juce::Image Screen::setupTagPicture (const String& id)
{
    String label = id, where, value;
    Kind kind = Kind::Knob;
    for (auto& sp : cfgParams) if (sp.id == id) { label = sp.name; where = sp.group; kind = sp.kind; }
    float v = normOf (id);
    if (auto* pr = eng.processorFor (cfg)) if (const int i = pr->paramIndex (id.toStdString()); i >= 0)
    {
        value = pr->param (i)->getText (v, 0).toUpperCase();
        if (label == id) { label = String (pr->allSpecs()[(size_t) i].name); for (auto& gh : cfgPage.ghosts) if (gh.id == id) { label = gh.name; kind = gh.kind; } where = "ON PANEL"; }
    }
    const String key = "cfg|" + label + "|" + value + "|" + where + "|" + String (juce::roundToInt (v * 200.0f));
    auto& pic = tagPics[-10];
    if (pic.key == key && pic.image.isValid()) return pic.image;
    const float s = stage != nullptr ? stage->tagScale() : 2.0f;
    const float wide = std::max (150.0f, std::max (tw (fLbl, label) + tw (fRead, value) + 44.0f, tw (fNote, where) + 24.0f)), tall = 58.0f;
    juce::Image img (juce::Image::ARGB, juce::roundToInt (wide * s), juce::roundToInt (tall * s), true, juce::SoftwareImageType());
    {
        G g (img);
        g.addTransform (juce::AffineTransform::scale (s));
        const R b (0.5f, 0.5f, wide - 1.0f, tall - 1.0f);
        const Colour accent = col::lit;
        g.setColour (Colour (0xee0D0E0E)); g.fillRoundedRectangle (b, 4.0f);
        g.setColour (Colour (0x38D8D3C8)); g.drawRoundedRectangle (b, 4.0f, 1.0f);
        g.setColour (accent); g.fillRoundedRectangle (R (0.5f, 0.5f, wide - 1.0f, 2.5f), 1.2f);
        g.setColour (night::ink); g.setFont (fLbl); g.drawText (label, R (11, 9, wide - 22, 16), juce::Justification::centredLeft, false);
        g.setColour (night::dim); g.setFont (fNote.withHeight (11.5f)); g.drawText (where, R (11, 26, wide - 22, 13), juce::Justification::centredLeft, false);
        g.setColour (accent); g.setFont (fRead.withHeight (24.0f)); g.drawText (value, R (11, 7, wide - 22, 30), juce::Justification::centredRight, false);
        const R track (11, tall - 12.0f, wide - 22, 3.0f);
        g.setColour (Colour (0x30D8D3C8)); g.fillRoundedRectangle (track, 1.5f);
        const float lo = kind == Kind::Bipolar ? std::min (v, 0.5f) : 0.0f, hi = kind == Kind::Bipolar ? std::max (v, 0.5f) : v;
        g.setColour (accent); g.fillRoundedRectangle (R (track.getX() + track.getWidth() * lo, track.getY(), std::max (2.0f, track.getWidth() * (hi - lo)), 3.0f), 1.5f);
    }
    pic.key = key; pic.image = img; pic.stamp = ++tagStamp;
    return img;
}

// (the hundred and fifty-sixth build) a pattern's LENGTH, as a knob's tag: the steps, its lane, how many pages of sixteen
juce::Image Screen::lengthTagPicture (int lane)
{
    const int len = juce::jlimit (1, kMaxSteps, ses.pattern (lane).length);
    const String label = "LENGTH", value = String (len);
    const int pages = (len + 15) / 16;
    const String where = String (lanes()[(size_t) lane].name).toUpperCase() + "  " + String (pages) + (pages == 1 ? " PAGE" : " PAGES") + " OF 16";
    const String key = "len|" + where + "|" + value;
    auto& pic = tagPics[-11];
    if (pic.key == key && pic.image.isValid()) return pic.image;
    const float s = stage != nullptr ? stage->tagScale() : 2.0f;
    const float wide = std::max (150.0f, std::max (tw (fLbl, label) + tw (fRead, value) + 44.0f, tw (fNote, where) + 24.0f)), tall = 58.0f;
    juce::Image img (juce::Image::ARGB, juce::roundToInt (wide * s), juce::roundToInt (tall * s), true, juce::SoftwareImageType());
    {
        G g (img);
        g.addTransform (juce::AffineTransform::scale (s));
        const R b (0.5f, 0.5f, wide - 1.0f, tall - 1.0f);
        const Colour accent = col::lit;
        g.setColour (Colour (0xee0D0E0E)); g.fillRoundedRectangle (b, 4.0f);
        g.setColour (Colour (0x38D8D3C8)); g.drawRoundedRectangle (b, 4.0f, 1.0f);
        g.setColour (accent); g.fillRoundedRectangle (R (0.5f, 0.5f, wide - 1.0f, 2.5f), 1.2f);
        g.setColour (night::ink); g.setFont (fLbl); g.drawText (label, R (11, 9, wide - 22, 16), juce::Justification::centredLeft, false);
        g.setColour (night::dim); g.setFont (fNote.withHeight (11.5f)); g.drawText (where, R (11, 26, wide - 22, 13), juce::Justification::centredLeft, false);
        g.setColour (accent); g.setFont (fRead.withHeight (24.0f)); g.drawText (value, R (11, 7, wide - 22, 30), juce::Justification::centredRight, false);
        // the track: the length of 128, with a post at each sixteen
        const R track (11, tall - 12.0f, wide - 22, 3.0f);
        g.setColour (Colour (0x30D8D3C8)); g.fillRoundedRectangle (track, 1.5f);
        g.setColour (accent); g.fillRoundedRectangle (R (track.getX(), track.getY(), std::max (2.0f, track.getWidth() * (float) len / (float) kMaxSteps), 3.0f), 1.5f);
        g.setColour (night::dim);
        for (int k = 1; k < kMaxSteps / 16; ++k) g.fillRect (R (track.getX() + track.getWidth() * (float) (k * 16) / (float) kMaxSteps - 0.5f, track.getY() - 2.0f, 1.0f, 7.0f));
    }
    pic.key = key; pic.image = img; pic.stamp = ++tagStamp;
    return img;
}

// A control's list: a standard menu where the hand is, the choice it is set to ticked; long lists in columns.
void Screen::openCfgMenu (int i)
{
    if (i < 0 || i >= (int) cfgParams.size()) return;
    cfgMenuOf = i;
    repaint();
    if (! isShowing()) return;          // (the checks, with no window: they choose with testChooseCfgMenu)
    const auto& sp = cfgParams[(size_t) i];
    const int nc = sp.choices.size();
    const int at = nc > 1 ? juce::jlimit (0, nc - 1, (int) std::lround (sp.value * (float) (nc - 1))) : 0;
    juce::PopupMenu m;
    m.setLookAndFeel (&menuLook);
    // Keep the original normalized three-model parameter intact for legacy snapshots.
    const bool laneMenu = studioOn() && cfg.kind == 0 && sp.id == "model" && juce::isPositiveAndBelow(cfg.lane,kLanes);
    const bool wet = laneMenu && eng.rh[cfg.lane].source.load() >= 0;
    for (int c = 0; c < nc; ++c) m.addItem (c + 1, sp.choices[c].toUpperCase(), true, !wet && c == at);
    if (laneMenu) m.addItem (nc + 1, "RABBIT HOLE", true, wet);
    const int cols = std::max (1, (nc + 15) / 16);
    juce::Component::SafePointer<Screen> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumNumColumns (cols).withMaximumNumColumns (cols).withStandardItemHeight (22),
                     [safe, laneMenu, lane=cfg.lane, side=cfgSide] (int r) { if (safe != nullptr) { if (r > 0 && (!laneMenu || (safe->studioOn() && safe->cfgSide==side && safe->cfg.lane==lane && safe->cfg.kind==0))) safe->chooseCfgMenu (r - 1); else { safe->cfgMenuOf = -1; safe->repaint(); } } });
}
void Screen::chooseCfgMenu (int choice)
{
    if (cfgMenuOf >= 0 && cfgMenuOf < (int) cfgParams.size())
    {
        const auto& sp = cfgParams[(size_t) cfgMenuOf];
        if (studioOn() && cfg.kind==0 && sp.id=="model" && juce::isPositiveAndBelow(cfg.lane,kLanes))
        {
            if (choice == sp.choices.size())
            {
                cfgMenuOf=-1;
                rhOpen[cfg.lane]=true;
                hits.clear(); kbStale=true; repaint();
                return;
            }
            eng.rh[cfg.lane].source=-1;
        }
        if (!juce::isPositiveAndBelow(choice,sp.choices.size())) { cfgMenuOf=-1; repaint(); return; }
        cfgName = sp.id;
        ses.setupByHand (cfg, sp.id, sp.choices.size() > 1 ? (float) choice / (float) (sp.choices.size() - 1) : 0.0f);
        cfgStale = true; ses.touch();
    }
    cfgMenuOf = -1;
    repaint();
}

// A graph's points: kind 0 SYNTH's wave envelope (each stage's time across and place up, from where SHAPE is), kind 1 MOTION's
// NOTE ENVELOPE (attack up to the top, decay down to SUSTAIN, a held part, release). A quarter of the width is a control's whole turn.
std::vector<Screen::GraphPoint> Screen::graphPoints (int kind) const
{
    auto idx = [&] (const char* id) { for (size_t i = 0; i < cfgParams.size(); ++i) if (cfgParams[i].id == id) return (int) i; return -1; };
    auto val = [&] (int i) { return i >= 0 ? cfgParams[(size_t) i].value : 0.0f; };
    std::vector<GraphPoint> pts;
    if (kind == 0)
    {
        auto* pr = eng.processorFor (cfg);
        float start = 0.5f;
        if (pr != nullptr) if (const int si = pr->paramIndex ("sy_shape"); si >= 0) start = pr->param (si)->getValue();
        pts.push_back ({ 0.0f, start, -1, -1 });
        float x = 0.0f;
        for (int k = 1; k <= 4; ++k)
        {
            const int ti = idx (("sy_wt" + String (k)).toRawUTF8()), pi = idx (("sy_wp" + String (k)).toRawUTF8());
            x += 0.25f * val (ti);
            pts.push_back ({ x, val (pi), ti, pi });
        }
    }
    else
    {
        const int a = idx ("env_attack"), d = idx ("env_decay"), su = idx ("env_sustain"), re = idx ("env_release");
        const float x1 = 0.25f * val (a), x2 = x1 + 0.25f * val (d), x3 = x2 + 0.25f, x4 = x3 + 0.25f * val (re);
        pts.push_back ({ 0.0f, 0.0f, -1, -1 });
        pts.push_back ({ x1, 1.0f, a, -1 });
        pts.push_back ({ x2, val (su), d, su });
        pts.push_back ({ x3, val (su), -1, -1 });
        pts.push_back ({ x4, 0.0f, re, -1 });
    }
    return pts;
}

// The display as SHAPE and MOTION have it (SETUP and SOURCE show the module's own). SHAPE: the filter's curve (its circuit, CUTOFF
// and RES, and how far its envelope takes it), the filter's envelope and the amp's; KICK FORGE, which has no filter, its pitch's
// fall and its level's. MOTION: the two MOTIONs' waves, what each moves and how far, and NOTE ENVELOPE.
void Screen::drawPageDisplay (G& g, R d, int page)
{
    // (Wiley, Dec 8: "the screen in shape doesn't allow you to edit the shapes. When that's the screen where those things are
    // adjusted." Each curve has its points, dragged: across a time, up a level or an amount. What the lane's panel has is moved
    // by its panel knob, so the two never disagree; and the panel's FILTER, RES and DECAY are drawn with the rest.)
    dispHandles.clear();
    const Colour yellow (0xffe2c33c), label (0xfff4f4f0), dim (0xff5a5d5a), grid (0x24ffffff);
    const juce::Font f = fLbl;
    auto say = [&] (const String& t, R r, Colour c, juce::Justification j = juce::Justification::centredLeft) { g.setColour (c); g.setFont (f); g.drawText (t, r, j, true); };
    auto* pr = eng.processorFor (cfg);
    auto has = [&] (const char* id) { return pr != nullptr && pr->paramIndex (id) >= 0; };
    auto textOf = [&] (const String& id) -> String
    {
        if (pr == nullptr) return {};
        const int i = pr->paramIndex (id.toStdString());
        return i < 0 ? String() : pr->param (i)->getText (normOf (id), 0).toUpperCase();
    };
    const String model = textOf ("model");
    auto handle = [&] (juce::Point<float> at, const String& xId, float xPer, const String& yId, float yPer)
    {
        dispHandles.push_back ({ at, xId, yId, xPer, yPer });
        const bool held = mouseIsDown && drag.kind == hCfgDisp && drag.b == (int) dispHandles.size() - 1;
        g.setColour (juce::Colours::black); g.fillEllipse (at.x - 6.0f, at.y - 6.0f, 12.0f, 12.0f);
        g.setColour (held ? yellow : juce::Colours::white); g.fillEllipse (at.x - 4.0f, at.y - 4.0f, 8.0f, 8.0f);
    };
    // an envelope in a box (seconds; the times on a root scale so a short one is seen), with its points: the top (ATTACK
    // across, and what yTop moves up), the end of its fall (DECAY across, SUSTAIN up), the end of its release (RELEASE across)
    struct Env { String attack, decay, sustain, release, top; };
    auto envelope = [&] (R box, const String& name, float att, float dec, float sus, float rel, Colour c, const Env& ids)
    {
        g.setColour (grid); g.drawRect (box, 1.0f);
        say (name, R (box.getX() + 4, box.getY() + 2, box.getWidth() - 8, 14), label);
        const R in = box.reduced (8.0f, 8.0f).withTrimmedTop (12.0f);
        auto span = [] (float sec) { return std::sqrt (std::max (0.0f, sec) / 5.0f); };
        const float k = in.getWidth() / 2.6f;       // (a fixed scale: every stage up to 5 s, the held part 0.6)
        float x = in.getX();
        juce::Path p; p.startNewSubPath (x, in.getBottom());
        x += span (att) * k; p.lineTo (x, in.getY());
        const juce::Point<float> top (x, in.getY());
        const float x0d = x, wd = span (dec) * k;
        for (int st = 1; st <= 12; ++st) { const float t = (float) st / 12.0f; p.lineTo (x0d + wd * t, in.getBottom() - in.getHeight() * (sus + (1.0f - sus) * std::exp (-3.0f * t))); }
        x += wd; const float sy = in.getBottom() - in.getHeight() * sus;
        const juce::Point<float> fall (x, sy);
        x += 0.6f * k; p.lineTo (x, sy);
        const float xr = x + span (rel) * k;
        p.lineTo (xr, in.getBottom());
        g.setColour (c); g.strokePath (p, juce::PathStrokeType (1.6f));
        const float per = 1.0f / (k * 1.0f);         // (a pixel across: about that much of a knob's turn)
        if (ids.attack.isNotEmpty() || ids.top.isNotEmpty()) handle (top, ids.attack, per, ids.top, ids.top.isNotEmpty() ? 1.0f / in.getHeight() : 0.0f);
        if (ids.decay.isNotEmpty() || ids.sustain.isNotEmpty()) handle (fall, ids.decay, per, ids.sustain, 1.0f / in.getHeight());
        if (ids.release.isNotEmpty()) handle ({ xr, in.getBottom() }, ids.release, per, {}, 0.0f);
    };
    const R pad = d.reduced (10.0f, 8.0f);
    if (page == 2)
    {
        if (model == "KICK FORGE")
        {
            // Pitch fall (PITCH TIME across, CURVE up) and amplitude (ATTACK and the lane's DECAY).
            const R a = pad.withWidth (pad.getWidth() * 0.48f - 6.0f);
            g.setColour (grid); g.drawRect (a, 1.0f);
            say ("PITCH FALL   " + textOf ("fg_ptime") + "   CURVE " + textOf ("fg_curve"), R (a.getX() + 4, a.getY() + 2, a.getWidth() - 8, 14), label);
            const R in = a.reduced (8.0f).withTrimmedTop (14.0f);
            const float pt = normOf ("fg_ptime"), curve = normOf ("fg_curve"), hang = normOf ("fg_hang") * 60.0f;
            const float tau = 8.0f * std::pow (30.0f, pt);
            juce::Path p;
            for (int st = 0; st <= 80; ++st)
            {
                const float t = (float) st / 80.0f, ms = std::max (0.0f, t * 400.0f - hang);
                const float fall = std::pow (std::exp (-ms / tau), 0.5f + curve);
                const float yy = in.getBottom() - in.getHeight() * (0.15f + 0.85f * fall);
                if (st == 0) p.startNewSubPath (in.getX(), yy); else p.lineTo (in.getX() + in.getWidth() * t, yy);
            }
            g.setColour (yellow); g.strokePath (p, juce::PathStrokeType (1.6f));
            {
                const float ms = hang + tau, kx = in.getX() + in.getWidth() * juce::jlimit (0.0f, 1.0f, ms / 400.0f);
                const float ky = in.getBottom() - in.getHeight() * (0.15f + 0.85f * std::pow (std::exp (-1.0f), 0.5f + curve));
                handle ({ kx, ky }, "fg_ptime", 1.0f / (in.getWidth() * 0.6f), "fg_curve", 1.0f / in.getHeight());
            }
            const R b (a.getRight() + 12.0f, pad.getY(), pad.getRight() - a.getRight() - 12.0f, pad.getHeight());
            const String dk = has ("gate") ? "gate" : "decay";
            // Stage lengths use knob travel. The handles stay reachable at both limits and
            // a short attack gets the same fine control as the skewed knob (25 ms at centre).
            g.setColour (grid); g.drawRect (b, 1.0f);
            const R title (b.getX() + 5, b.getY() + 2, b.getWidth() - 10, 14);
            const String ms = textOf ("fg_attack");
            say ("AMP   ATTACK " + ms, title, yellow);
            say (dk.toUpperCase() + " " + textOf (dk), title, label, juce::Justification::centredRight);
            const R amp = b.reduced (10.0f, 9.0f).withTrimmedTop (15.0f);
            const float w = amp.getWidth(), top = amp.getY(), bottom = amp.getBottom();
            const float riseSpan = w * 0.46f, fallSpan = w * 0.36f;
            const float peak = amp.getX() + riseSpan * normOf ("fg_attack");
            const float release = peak + w * 0.10f * normOf ("fg_hold");
            const float length = w * 0.08f + fallSpan * normOf (dk);
            juce::Path rise, tail;
            rise.startNewSubPath (amp.getX(), bottom);
            rise.cubicTo (amp.getX() + (peak - amp.getX()) / 3.0f, bottom,
                          peak - (peak - amp.getX()) / 3.0f, top, peak, top);
            tail.startNewSubPath (peak, top);
            tail.lineTo (release, top);
            for (int i = 1; i <= 36; ++i)
            {
                const float u = (float) i / 36.0f;
                tail.lineTo (release + length * u, bottom - amp.getHeight() * std::exp (-4.0f * u));
            }
            g.setColour (yellow); g.strokePath (rise, juce::PathStrokeType (2.0f));
            g.setColour (label); g.strokePath (tail, juce::PathStrokeType (1.6f));
            handle ({ peak, top }, "fg_attack", 1.0f / riseSpan, {}, 0.0f);
            handle (tail.getCurrentPosition(), dk, 1.0f / fallSpan, {}, 0.0f);
            return;
        }
        const bool syn = model == "SYNTH";
        const String cid = syn ? "sy_circuit" : "sp_circuit", cutId = syn ? "sy_cutoff" : "sp_cutoff", resId = syn ? "sy_res" : "sp_res", amtId = syn ? "sy_envamt" : "sp_envamt";
        const int circuit = (int) std::lround (paramPlain (cid.toRawUTF8()));
        const float cutK = normOf (cutId), res = normOf (resId), amt = syn ? normOf (amtId) : normOf (amtId) * 2.0f - 1.0f;
        const float fc = 30.0f * std::exp2 (9.23f * juce::jlimit (0.0f, 1.0f, cutK));
        const bool open = ! syn && cutK >= 0.999f && std::abs (amt) < 0.001f;
        // (the lane's own FILTER and RES, its panel's: a low pass below the middle, a high pass above, after the engine's)
        const float lf = paramPlain ("filter"), lres = paramPlain ("res");
        const float lpLane = lf < 0.48f ? 60.0f * std::pow (22000.0f / 60.0f, juce::jlimit (0.0f, 1.0f, lf / 0.5f)) : 0.0f;
        const float hpLane = lf > 0.52f ? 18.0f * std::pow (12000.0f / 18.0f, juce::jlimit (0.0f, 1.0f, (lf - 0.5f) / 0.5f)) : 0.0f;
        const R a = pad.withWidth (pad.getWidth() * 0.56f);
        g.setColour (grid); g.drawRect (a, 1.0f);
        String head = "FILTER   " + textOf (cid) + "   " + (open ? String ("OPEN") : (fc >= 1000.0f ? String (fc / 1000.0f, 1) + " KHZ" : String ((int) std::lround (fc)) + " HZ")) + "   RES " + String ((int) std::lround (res * 100.0f));
        if (lpLane > 0.0f || hpLane > 0.0f) head << "   LANE " << (lpLane > 0.0f ? "LP" : "HP");
        say (head, R (a.getX() + 4, a.getY() + 2, a.getWidth() - 8, 14), label);
        const R in = a.reduced (6.0f).withTrimmedTop (16.0f);
        auto xOf = [&] (float hz) { return in.getX() + in.getWidth() * std::log (hz / 20.0f) / std::log (1000.0f); };
        auto yOf = [&] (float db) { return in.getY() + in.getHeight() * (18.0f - juce::jlimit (-42.0f, 18.0f, db)) / 60.0f; };
        for (float hz : { 100.0f, 1000.0f, 10000.0f }) { g.setColour (grid); g.fillRect (R (xOf (hz), in.getY(), 1.0f, in.getHeight())); }
        g.setColour (grid); g.fillRect (R (in.getX(), yOf (0.0f), in.getWidth(), 1.0f));
        auto two = [] (float x, float q) { return std::sqrt ((1.0f - x * x) * (1.0f - x * x) + (x / q) * (x / q)); };
        auto engineDb = [&] (float hz, float cut)
        {
            if (open) return 0.0f;
            const float x = hz / cut;
            const bool fourPole = circuit == 3 || circuit == 4;
            const float q = fourPole ? 0.7f + res * 6.0f : 0.6f + res * (circuit == 5 ? 12.0f : 9.4f);
            const float den = two (x, q);
            float h = circuit == 1 ? (x / q) / den : circuit == 2 ? (x * x) / den : 1.0f / den;
            if (fourPole) h /= two (x, 0.6f);
            return 20.0f * std::log10 (std::max (1.0e-5f, h));
        };
        auto laneDb = [&] (float hz)
        {
            const float q = 0.7f + lres * 4.0f;
            float h = 1.0f;
            if (lpLane > 0.0f) { const float x = hz / lpLane; h /= two (x, q); }
            if (hpLane > 0.0f) { const float x = hz / hpLane; h *= (x * x) / two (x, q); }
            return 20.0f * std::log10 (std::max (1.0e-5f, h));
        };
        auto curve = [&] (float cut, Colour c, float thick)
        {
            juce::Path p;
            for (int st = 0; st <= 120; ++st)
            {
                const float hz = 20.0f * std::pow (1000.0f, (float) st / 120.0f);
                const float yy = yOf (engineDb (hz, cut) + laneDb (hz));
                if (st == 0) p.startNewSubPath (xOf (hz), yy); else p.lineTo (xOf (hz), yy);
            }
            g.setColour (c); g.strokePath (p, juce::PathStrokeType (thick));
        };
        if (std::abs (amt) > 0.001f && ! open) curve (juce::jlimit (20.0f, 20000.0f, fc * std::exp2 (7.0f * amt)), yellow.withAlpha (0.35f), 1.0f);
        curve (fc, yellow, 1.8f);
        // CUTOFF across, RES up: at the corner (a filter that is open: at its top end)
        {
            const float hx = xOf (juce::jlimit (20.0f, 20000.0f, open ? 20000.0f : fc));
            const float hy = yOf (engineDb (juce::jlimit (20.0f, 20000.0f, fc), fc) + laneDb (fc));
            handle ({ std::min (hx, in.getRight() - 4.0f), hy }, cutId, (std::log2 (1000.0f) / 9.23f) / in.getWidth(), resId, 1.5f / in.getHeight());
        }
        const R right (a.getRight() + 10.0f, pad.getY(), pad.getRight() - a.getRight() - 10.0f, pad.getHeight());
        const R e1 = right.withHeight (right.getHeight() * 0.5f - 3.0f), e2 = e1.translated (0.0f, right.getHeight() * 0.5f + 3.0f);
        if (syn)
        {
            const float dec = 0.02f * std::pow (250.0f, normOf ("sy_decay"));
            envelope (e1, "FILTER ENV   " + textOf ("sy_envamt"), paramPlain ("sy_mattack") * 0.001f, dec, 0.0f, 0.0f, yellow, { "sy_mattack", "sy_decay", {}, {}, "sy_envamt" });
            envelope (e2, "AMP", paramPlain ("sy_attack") * 0.001f, dec, paramPlain ("sy_sustain"), paramPlain ("sy_release") * 0.001f, label, { "sy_attack", "sy_decay", "sy_sustain", "sy_release", {} });
        }
        else
        {
            envelope (e1, "FILTER ENV   " + textOf ("sp_envamt"), paramPlain ("sp_fattack") * 0.001f, 0.02f * std::pow (250.0f, normOf ("sp_fdecay")), 0.0f, 0.0f, yellow, { "sp_fattack", "sp_fdecay", {}, {}, "sp_envamt" });
            envelope (e2, "AMP", paramPlain ("sp_attack") * 0.001f, 0.02f * std::pow (250.0f, normOf ("sp_decay")), paramPlain ("sp_sustain"), paramPlain ("sp_release") * 0.001f, label, { "sp_attack", "sp_decay", "sp_sustain", "sp_release", {} });
        }
        return;
    }
    // MOTION (the hundred and sixtieth build): the editor (drawMotionEditor) has M1 to M4's tabs, the chosen one's PATTERN,
    // its TARGETS and the tools. A MOTION on another WAVE is drawn in the editor's place as it was, dragged up and down for its
    // AMOUNT; on NOTE ENV, the note's envelope there, its points dragged.
    const auto L = motionLayout (d);
    const int sel = motSel(), src = motSrcOf (sel);
    const String m = motId (sel, "");
    if (src == sf::MOT_NOTE_ENV)
        envelope (L.edit, "NOTE ENVELOPE", paramPlain ("env_attack") * 0.001f, paramPlain ("env_decay") * 0.001f, paramPlain ("env_sustain"), paramPlain ("env_release") * 0.001f, label,
                  { "env_attack", "env_decay", "env_sustain", "env_release", {} });
    else if (src != sf::MOT_PATTERN)
    {
        const R in = L.edit.reduced (4.0f);
        const String wave = textOf (m + "_src");
        const bool off = src == sf::MOT_OFF;
        const float depthV = normOf (m + "_depth") * 2.0f - 1.0f;
        g.setColour (grid); g.drawRect (L.edit, 1.0f); g.fillRect (R (in.getX(), in.getCentreY(), in.getWidth(), 1.0f));
        juce::Path pth;
        juce::Random rnd (sel + 7);
        float held = 0.0f, drift = 0.0f;
        const float amp = juce::jlimit (0.0f, 1.0f, std::abs (depthV)) * in.getHeight() * 0.45f * (depthV < 0.0f ? -1.0f : 1.0f);
        const double win = motWindow(), per = motPeriod (sel), phase = (double) normOf (m + "_phase");
        for (int st = 0; st <= 200; ++st)
        {
            const double b = (double) st / 200.0 * win;
            const float ph = (float) (b / per + phase - std::floor (b / per + phase));
            float v = 0.0f;
            if (wave == "SINE") v = std::sin (ph * juce::MathConstants<float>::twoPi);
            else if (wave == "TRIANGLE") v = 1.0f - 4.0f * std::abs (ph - 0.5f);
            else if (wave == "SQUARE") v = ph < 0.5f ? 1.0f : -1.0f;
            else if (wave == "RAMP UP") v = ph * 2.0f - 1.0f;
            else if (wave == "RAMP DOWN") v = 1.0f - ph * 2.0f;
            else if (wave == "RANDOM") { if (st % 20 == 0) held = rnd.nextFloat() * 2.0f - 1.0f; v = held; }
            else if (wave == "DRIFT") { drift += (rnd.nextFloat() - 0.5f) * 0.15f; drift = juce::jlimit (-1.0f, 1.0f, drift * 0.995f); v = drift; }
            else if (! off) v = std::exp (-ph * 6.0f) * 2.0f - 1.0f;        // (KICK, NOTES, STEPS, ENVELOPE, RISE, FALL: struck, and falling)
            const float yy = in.getCentreY() - v * amp;
            if (st == 0) pth.startNewSubPath (in.getX(), yy); else pth.lineTo (in.getX() + in.getWidth() * (float) st / 200.0f, yy);
        }
        g.setColour (off ? dim : yellow); g.strokePath (pth, juce::PathStrokeType (1.6f));
        if (off) say ("OFF: CHOOSE A WAVE (PATTERN TO DRAW ONE)", in, dim.brighter (0.6f), juce::Justification::centred);
        else handle ({ in.getX() + in.getWidth() * 0.125f, in.getCentreY() - amp }, {}, 0.0f, m + "_depth", 0.5f / std::max (1.0f, in.getHeight() * 0.45f));
    }
    drawMotionEditor (g, d);
}

// ---------------------------------------------------------------------------- MOTION's editor (the hundred and sixtieth build)
Screen::MotLayout Screen::motionLayout (R d) const
{
    MotLayout L;
    const float k = motScale (d);        // (Grid R9: on the expanded panel its print and its keys are half as big again)
    const R pad = d.reduced (6.0f, 5.0f);
    const float leftW = std::floor (pad.getWidth() * 0.66f);
    const R tabs (pad.getX(), pad.getY(), leftW, 26.0f * k);
    for (int t = 0; t < 4; ++t) L.tabs[t] = R (tabs.getX() + tabs.getWidth() * (float) t / 4.0f, tabs.getY(), tabs.getWidth() / 4.0f - 3.0f, tabs.getHeight());
    const float toolsY = pad.getBottom() - 16.0f * k;
    L.edit = R (pad.getX(), tabs.getBottom() + 15.0f * k, leftW, toolsY - 3.0f - (tabs.getBottom() + 15.0f * k));      // (a line above it says what is chosen)
    for (int i = 0; i < kMotTools; ++i) L.tools[i] = R (pad.getX() + pad.getWidth() * (float) i / (float) kMotTools, toolsY, pad.getWidth() / (float) kMotTools - 3.0f, 16.0f * k);
    const float rx = pad.getX() + leftW + 8.0f;
    L.head = R (rx, pad.getY(), pad.getRight() - rx, 14.0f * k);
    const int most = k > 1.0f ? 6 : 9;       // (as many of its targets' rows as the display is high)
    for (int r = 0; r < 9; ++r) L.rows[r] = r < most ? R (rx, L.head.getBottom() + 2.0f + 15.0f * k * (float) r, pad.getRight() - rx, 14.0f * k) : R();
    return L;
}

juce::String Screen::motToolName (int i) const
{
    static const char* const names[kMotTools] = { "DRAW", "SNAP", "HOLD", "LINEAR", "SMOOTH", "INVERT", "COPY", "PASTE", "CLEAR", "UNDO", "REDO" };
    if (i == 1) { static const char* const sn[4] = { "FREE", "1/4", "1/8", "1/16" }; return sn[juce::jlimit (0, 3, motSnap)]; }       // (SNAP: to what)
    return i >= 0 && i < kMotTools ? names[i] : "";
}

int Screen::motSrcOf (int k) const
{
    auto* pr = eng.processorFor (cfg);
    if (pr == nullptr) return 0;
    const int i = pr->paramIndex (motId (k, "_src").toStdString());
    return i < 0 ? 0 : (int) std::lround (pr->param (i)->convertFrom0to1 (normOf (motId (k, "_src"))));
}

double Screen::motPeriod (int k) const
{
    auto* pr = eng.processorFor (cfg);
    if (pr == nullptr) return 4.0;
    const int i = pr->paramIndex (motId (k, "_rate").toStdString());
    const int rate = i < 0 ? 4 : (int) std::lround (pr->param (i)->convertFrom0to1 (normOf (motId (k, "_rate"))));
    return sf::motionRateBeats (rate, 4.0);
}

double Screen::motWindow() const
{
    // a one-bar PATTERN beside a four-bar one is four times round over four bars (the handoff: "Time in the editor must represent
    // actual musical time")
    double w = motPeriod (motSel());
    for (int k = 0; k < 4; ++k) if (sf::motionRepeats (motSrcOf (k))) w = std::max (w, motPeriod (k));
    return std::min (w, 64.0);
}

std::vector<sf::MotionPoint> Screen::motPts() const { return cfg.kind == 0 ? eng.motionPattern (cfg, motSel()) : std::vector<sf::MotionPoint>(); }

void Screen::motPushUndo()
{
    motUndo.push_back ({ cfg.lane, motSel(), motPts() });
    if (motUndo.size() > 64) motUndo.erase (motUndo.begin());
    motRedo.clear();
}

void Screen::motSet (std::vector<sf::MotionPoint> pts, bool undoable)
{
    if (cfg.kind != 0) return;
    if (undoable) motPushUndo();
    eng.setMotionPattern (cfg, motSel(), sf::patternClean (pts));
    ses.touch();
    dirty (cfgDisplay);
}

float Screen::motTAt (float x, R edit) const
{
    const double win = motWindow(), per = std::max (1.0e-6, motPeriod (motSel()));
    const double phase = (double) normOf (motId (motSel(), "_phase"));
    const double beats = juce::jlimit (0.0, win, (double) (x - edit.getX()) / std::max (1.0, (double) edit.getWidth()) * win);
    double tb = (beats / per + phase - std::floor (beats / per + phase)) * per;        // (beats into the turn)
    static const double snaps[4] = { 0.0, 1.0, 0.5, 0.25 };
    if (const double su = snaps[juce::jlimit (0, 3, motSnap)]; su > 0.0) tb = std::round (tb / su) * su;
    double t = tb / per;
    t -= std::floor (t);
    return (float) juce::jlimit (0.0, 0.999999, t);
}

// The point nearest the hand, on any of its turns drawn, if it is near enough (-1: none)
int Screen::motNearest (juce::Point<float> p, R edit) const
{
    const auto pts = motPts();
    const double win = motWindow(), per = std::max (1.0e-6, motPeriod (motSel())), phase = (double) normOf (motId (motSel(), "_phase"));
    int best = -1; float bd = 10.0f;
    for (size_t i = 0; i < pts.size(); ++i)
        for (int n = -1; n <= (int) (win / per) + 1; ++n)
        {
            const double b = ((double) pts[i].t - phase + (double) n) * per;
            if (b < -1e-9 || b > win + 1e-9) continue;
            const juce::Point<float> at (edit.getX() + edit.getWidth() * (float) (b / win), edit.getY() + edit.getHeight() * (1.0f - pts[i].v));
            if (const float dd = at.getDistanceFrom (p); dd < bd) { bd = dd; best = (int) i; }
        }
    return best;
}

void Screen::drawMotionEditor (G& g, R d)
{
    const auto L = motionLayout (d);
    auto* pr = eng.processorFor (cfg);
    if (pr == nullptr || cfg.kind != 0) return;
    const Colour yellow (0xffe2c33c), label (0xfff4f4f0), dim (0xff5a5d5a), grid (0x24ffffff), faint (0x9963a7ff);
    const float mz = motScale (d);       // (Grid R9: on the expanded panel its print is half as big again)
    const juce::Font f = fLbl.withHeight (10.5f * mz), fb = fLbl.withHeight (11.5f * mz);
    auto say = [&] (const String& t, R r, Colour c, juce::Justification j = juce::Justification::centredLeft, const juce::Font& ff = juce::Font()) { g.setColour (c); g.setFont (ff.getHeight() > 1.0f ? ff : f); g.drawText (t, r, j, true); };
    auto txt = [&] (const String& id) -> String
    {
        const int i = pr->paramIndex (id.toStdString());
        return i < 0 ? String() : pr->param (i)->getText (normOf (id), 0).toUpperCase();
    };
    const int sel = motSel(), src = motSrcOf (sel);
    const bool pattern = src == sf::MOT_PATTERN;
    // M1 to M4: what each is, how long its turn, how far it goes
    for (int k = 0; k < 4; ++k)
    {
        const R t = L.tabs[k];
        const int sk = motSrcOf (k);
        const bool on = sk != sf::MOT_OFF, chosen = k == sel;
        g.setColour (chosen ? yellow.withAlpha (0.22f) : grid); g.fillRect (t);
        g.setColour (chosen ? yellow : grid); g.drawRect (t, 1.0f);
        say ("M" + String (k + 1) + "  " + (on ? txt (motId (k, "_src")) : String ("OFF")), t.withHeight (13.0f * mz).reduced (4.0f, 0.0f), on ? label : dim.brighter (0.5f), juce::Justification::centredLeft, fb);
        if (on) say (txt (motId (k, "_rate")).removeCharacters (" ") + " " + txt (motId (k, "_depth")).removeCharacters (" "), t.withTrimmedTop (13.0f * mz).reduced (3.0f, 0.0f), chosen ? yellow : dim.brighter (0.8f));
    }
    // the PATTERN, over the bars: the bars and beats, nought's line, the other MOTIONs faint behind, this one's shape and points
    const R e = L.edit;
    const double win = motWindow(), per = std::max (1.0e-6, motPeriod (sel)), phase = (double) normOf (motId (sel, "_phase"));
    if (pattern)
    {
        const bool bi = normOf (motId (sel, "_polar")) >= 0.5f;
        g.setColour (Colour (0xff0b0c0b)); g.fillRect (e);
        for (int b = 1; b < (int) std::round (win); ++b)
        {
            const float x = e.getX() + e.getWidth() * (float) ((double) b / win);
            g.setColour (b % 4 == 0 ? Colour (0x40ffffff) : grid); g.fillRect (R (x, e.getY(), 1.0f, e.getHeight()));
        }
        g.setColour (Colour (0x55ffffff)); g.fillRect (R (e.getX(), bi ? e.getCentreY() : e.getBottom() - 1.0f, e.getWidth(), 1.0f));       // (nought)
        g.setColour (grid); g.drawRect (e, 1.0f);
        // the lane's other PATTERNs, faint, so what answers what is seen
        for (int k = 0; k < 4; ++k)
        {
            if (k == sel || motSrcOf (k) != sf::MOT_PATTERN) continue;
            const auto op = eng.motionPattern (cfg, k);
            sf::MotionPattern mp; mp.n = (int) std::min (op.size(), (size_t) sf::MotionPattern::kMost); for (int i = 0; i < mp.n; ++i) mp.pts[(size_t) i] = op[(size_t) i];
            const double pk = std::max (1.0e-6, motPeriod (k)), phk = (double) normOf (motId (k, "_phase"));
            juce::Path q;
            for (int st = 0; st <= (int) e.getWidth(); st += 2)
            {
                const double b = (double) st / e.getWidth() * win, x = b / pk + phk;
                const float y = e.getBottom() - e.getHeight() * sf::patternAt (mp, x - std::floor (x));
                if (st == 0) q.startNewSubPath (e.getX(), y); else q.lineTo (e.getX() + (float) st, y);
            }
            g.setColour (faint); g.strokePath (q, juce::PathStrokeType (1.2f));
            say ("M" + String (k + 1), R (e.getRight() - 22.0f - 18.0f * (float) k, e.getY() + 2.0f, 18.0f, 10.0f), faint, juce::Justification::centredRight);
        }
        const auto pts = motPts();
        sf::MotionPattern mp; mp.n = (int) pts.size(); for (size_t i = 0; i < pts.size(); ++i) mp.pts[i] = pts[i];
        juce::Path q;
        for (int st = 0; st <= (int) e.getWidth(); ++st)
        {
            const double b = (double) st / e.getWidth() * win, x = b / per + phase;
            const float y = e.getBottom() - e.getHeight() * sf::patternAt (mp, x - std::floor (x));
            if (st == 0) q.startNewSubPath (e.getX(), y); else q.lineTo (e.getX() + (float) st, y);
        }
        g.setColour (yellow); g.strokePath (q, juce::PathStrokeType (1.6f));
        for (size_t i = 0; i < pts.size(); ++i)
            for (int n = -1; n <= (int) (win / per) + 1; ++n)
            {
                const double b = ((double) pts[i].t - phase + (double) n) * per;
                if (b < -1e-9 || b > win + 1e-9) continue;
                const juce::Point<float> at (e.getX() + e.getWidth() * (float) (b / win), e.getBottom() - e.getHeight() * pts[i].v);
                const bool chosen = (int) i == motPt;
                g.setColour (juce::Colours::black); g.fillEllipse (at.x - 4.5f, at.y - 4.5f, 9.0f, 9.0f);
                g.setColour (chosen ? yellow : juce::Colours::white);
                if (pts[i].seg == sf::SEG_HOLD) g.fillRect (at.x - 3.0f, at.y - 3.0f, 6.0f, 6.0f); else g.fillEllipse (at.x - 3.0f, at.y - 3.0f, 6.0f, 6.0f);
            }
        // where the song is in it
        if (eng.isRunning())
        {
            const double pos = eng.songPos(), at = pos - std::floor (pos / win) * win;
            g.setColour (juce::Colours::white.withAlpha (0.6f)); g.fillRect (R (e.getX() + e.getWidth() * (float) (at / win), e.getY(), 1.0f, e.getHeight()));
        }
        // what is said of it: the chosen point in beats and per cent, or how to begin; SPEED waiting for the bar line
        String note;
        if (motPt >= 0 && motPt < (int) pts.size())
        {
            static const char* const segs[3] = { "HOLD", "LINEAR", "SMOOTH" };
            note = "POINT " + String (motPt + 1) + ": BEAT " + String ((double) pts[(size_t) motPt].t * per + 1.0, 2) + "   " + String (juce::roundToInt ((bi ? pts[(size_t) motPt].v * 2.0f - 1.0f : pts[(size_t) motPt].v) * 100.0f)) + "%   " + segs[juce::jlimit (0, 2, pts[(size_t) motPt].seg)];
        }
        else if (pts.empty()) note = motDraw ? "DRAG TO DRAW THE SHAPE" : "CLICK TO ADD A POINT (DRAW: DRAG A SHAPE)";
        else note = String (pts.size()) + " POINTS   " + (bi ? "BIPOLAR" : "UNIPOLAR") + "   EDGE " + txt (motId (sel, "_edge"));
        if (const int heard = pr->motionRateHeard (sel); eng.isRunning() && heard >= 0 && std::abs (motPeriod (sel) - sf::motionRateBeats (heard, 4.0)) > 1e-9)
            note = "SPEED " + txt (motId (sel, "_rate")) + " FROM THE NEXT BAR";
        say (note, R (e.getX(), e.getY() - 13.0f * mz, e.getWidth(), 12.0f * mz), label.withAlpha (0.85f));
    }
    // TARGETS: each route this MOTION moves, its amount (dragged up and down), x to take it off; one more to add
    {
        say ("M" + String (sel + 1) + " TARGETS   AMOUNT " + txt (motId (sel, "_depth")), L.head, label, juce::Justification::centredLeft, fb);
        int row = 0;
        bool free = false;
        for (int r = 1; r <= SFProcessor::kRoutes && row < 9; ++r)
        {
            const String tId = r == 1 ? motId (sel, "_target") : motId (sel, ("_r" + String (r) + "_target").toRawUTF8());
            const String aId = motId (sel, ("_r" + String (r) + "_amt").toRawUTF8());
            const int ci = cfgIndexOf (tId);
            const String name = ci >= 0 ? cfgParams[(size_t) ci].text.toUpperCase() : txt (tId);
            if (name.isEmpty() || name == "OFF") { free = free || r > 1; continue; }
            const R rr = L.rows[row++];
            if (rr.isEmpty()) continue;
            const float amt = pr->param (pr->paramIndex (aId.toStdString()))->convertFrom0to1 (normOf (aId));
            g.setColour (grid); g.fillRect (rr);
            say (String (r) + "  " + name, rr.withTrimmedRight (66.0f * mz).reduced (3.0f, 0.0f), label);
            const R ar = R (rr.getRight() - 64.0f * mz, rr.getY(), 46.0f * mz, rr.getHeight());
            g.setColour (Colour (0xff0b0c0b)); g.fillRect (ar);
            say ((amt > 0.0f ? "+" : "") + String (juce::roundToInt (amt * 100.0f)) + "%", ar, amt == 0.0f ? dim.brighter (0.6f) : (amt < 0.0f ? Colour (0xff6fb0ff) : yellow), juce::Justification::centred);
            say ("x", R (rr.getRight() - 16.0f * mz, rr.getY(), 14.0f * mz, rr.getHeight()), dim.brighter (0.8f), juce::Justification::centred);
        }
        if (free && row < 9 && ! L.rows[row].isEmpty()) say ("+ ADD A TARGET", L.rows[row].reduced (3.0f, 0.0f), yellow.withAlpha (0.85f));
        if (row == 0 && ! free) say ("MOVES NOTHING", L.rows[0].reduced (3.0f, 0.0f), dim.brighter (0.6f));
    }
    // the tools (a PATTERN's only)
    for (int i = 0; i < kMotTools; ++i)
    {
        const R t = L.tools[i];
        const bool lit = (i == 0 && motDraw) || (i == 1 && motSnap > 0);
        const bool can = pattern && (i != 7 || motClipped) && (i != 9 || ! motUndo.empty()) && (i != 10 || ! motRedo.empty());
        g.setColour (lit ? yellow.withAlpha (0.3f) : grid); g.fillRect (t);
        g.setColour (can ? (lit ? yellow : label) : dim); g.setFont (fLbl.withHeight (9.5f * mz)); g.drawText (motToolName (i), t, juce::Justification::centred, false);
    }
}

// The editor's places to be pressed: the tabs, the PATTERN (a PATTERN's only: other WAVEs are dragged as the display always
// had them), the routes' parts, the tools. Registered after the display's own, so these are found first.
void Screen::motionHits (R d)
{
    if (cfg.kind != 0) return;
    const auto L = motionLayout (d);
    for (int k = 0; k < 4; ++k) hit (L.tabs[k], hMotTab, k, 0);
    const int sel = motSel();
    if (motSrcOf (sel) == sf::MOT_PATTERN)
    {
        hit (L.edit, hMotEdit, sel, 0);
        for (int i = 0; i < kMotTools; ++i) hit (L.tools[i], hMotTool, i, 0);
    }
    int row = 0, firstFree = -1;
    for (int r = 1; r <= SFProcessor::kRoutes && row < 9; ++r)
    {
        const String tId = r == 1 ? motId (sel, "_target") : motId (sel, ("_r" + String (r) + "_target").toRawUTF8());
        const int ci = cfgIndexOf (tId);
        const String name = ci >= 0 ? cfgParams[(size_t) ci].text.toUpperCase() : String();
        if (name.isEmpty() || name == "OFF") { if (r > 1 && firstFree < 0) firstFree = r; continue; }
        const R rr = L.rows[row++];
        if (rr.isEmpty()) continue;
        const float mz = motScale (d);
        hit (rr.withTrimmedRight (66.0f * mz), hMotRoute, r, 0);
        hit (R (rr.getRight() - 64.0f * mz, rr.getY(), 46.0f * mz, rr.getHeight()), hMotRoute, r, 1);
        hit (R (rr.getRight() - 16.0f * mz, rr.getY(), 14.0f * mz, rr.getHeight()), hMotRoute, r, 2);
    }
    if (firstFree > 0 && row < 9 && ! L.rows[row].isEmpty()) hit (L.rows[row], hMotRoute, firstFree, 3);
}

void Screen::motToolPress (int i)
{
    if (cfg.kind != 0 || motSrcOf (motSel()) != sf::MOT_PATTERN) return;
    auto pts = motPts();
    const int sel = motSel();
    switch (i)
    {
        case 0: motDraw = ! motDraw; break;
        case 1: motSnap = (motSnap + 1) % 4; break;
        case 2: case 3: case 4:
        {
            // a segment's way on: the chosen point's (none chosen: every one)
            const int seg = i - 2;
            for (size_t q = 0; q < pts.size(); ++q) if (motPt < 0 || (int) q == motPt) pts[q].seg = seg;
            motSet (pts, true);
            break;
        }
        case 5: for (auto& q : pts) q.v = 1.0f - q.v; motSet (pts, true); break;      // (bipolar: turned over nought; unipolar: what is left of it)
        case 6: motClip = pts; motClipped = true; motClipBi = normOf (motId (sel, "_polar")); motClipEdge = normOf (motId (sel, "_edge")); break;
        case 7:
            if (motClipped) { motSet (motClip, true); setNorm (motId (sel, "_polar"), motClipBi); setNorm (motId (sel, "_edge"), motClipEdge); motPt = -1; }
            break;
        case 8: motSet ({}, true); motPt = -1; break;          // (none: nought, either way)
        case 9: case 10:
        {
            auto& from = i == 9 ? motUndo : motRedo;
            auto& to = i == 9 ? motRedo : motUndo;
            if (from.empty()) break;
            const auto u = from.back(); from.pop_back();
            to.push_back ({ u.lane, u.k, eng.motionPattern ({ 0, u.lane, 0 }, u.k) });
            eng.setMotionPattern ({ 0, u.lane, 0 }, u.k, u.pts);
            ses.touch(); motPt = -1;
            break;
        }
        default: break;
    }
    dirty (cfgDisplay); repaint();
}

// The lane EQ (Engine.h, eqBand): what it does to the lane, drawn over what the lane is playing, with what every other
// lane is playing behind that, each in a colour of its own: where two of them are on top of each other is seen, and a
// band is dragged to it. Left and right is a band's frequency, up and down its gain (the width of a cut or a notch);
// the wheel is its width; a double-click on it puts it back, and on the graph puts a free band there.
void Screen::drawEq (G& g, R r)
{
    eqRect = r;
    keepColour (r);         // (the outline look: in its own colours, EQ or GROOVE)
    if (lowView && cfg.kind == 0) { drawLow (g, r); return; }      // (a lane's: the master's EQ has no low end of its own to show)
    lowGraph = {};
    const int l = eqLane();         // (a lane, or kLanes: the master's, on the whole mix)
    eqSel = juce::jlimit (0, Engine::kEqBands - 1, eqSel);
    const auto sel = eng.eqBand (l, eqSel);
    // its name, and the band chosen in words
    float x = r.getX() + plate (g, r.getX(), r.getY(), l < kLanes ? "EQ" : "MASTER EQ", fLegend, 8, col::white, col::black) + 4;
    {
        const int knob = l < kLanes ? Engine::eqKnobOf (eqSel) : -1;
        String says = "BAND " + String (eqSel + 1) + (knob == 0 ? " (LOW)" : knob == 1 ? " (MID)" : knob == 2 ? " (HIGH)" : "") + "   " + Engine::eqTypeName (sel.type);
        if (sel.type != Engine::eqOff)
        {
            says << "   " << (sel.hz >= 1000.0f ? String (sel.hz / 1000.0f, 2) + " KHZ" : String ((int) std::lround (sel.hz)) + " HZ");
            if (Engine::eqHasGain (sel.type)) says << "   " << (sel.db > 0.0f ? "+" : "") << String (sel.db, 1) << " DB";
            says << "   Q " << String (sel.q, 2);
        }
        x += plate (g, x, r.getY(), says, fNote, 6, col::white, col::black) + 4;
        // what the EQ costs this lane, or adds: its level after the EQ against before it, over the last second or two
        if (std::abs (eqCostShown) >= 0.05f && x + 100 < r.getRight() - 152)
            plate (g, x, r.getY(), (eqCostShown < 0.0f ? "COSTS " : "ADDS ") + String (std::abs (eqCostShown), 1) + " DB", fNote, 6, eqCostShown < -3.0f ? col::amber : col::white, col::black);
    }
    if (l < kLanes)
    {
        // GROOVE (LOW END, before the hundred and thirtieth build): the graph gives its place to every lane across the bar
        const R kr (r.getRight() - 150, r.getY() + 1, 72, 24);
        key (g, kr, col::white, 2.0f);
        text (g, studioOn()?"GRV":"GROOVE", kr, fLbl, col::black);
        hit (kr.expanded (1), hEqLane, -2, 0);
    }
    {
        // OTHERS: the other lanes' spectra behind this one's, shown or hidden
        const R kr (r.getRight() - 74, r.getY() + 1, 72, 24);
        key (g, kr, eqOthers ? col::yellow : col::white, eqOthers ? 6.0f : 2.0f);
        text (g, studioOn()?"REST":"OTHERS", kr, fLbl, col::black);
        hit (kr.expanded (1), hEqLane, -1, 0);
    }
    // down the left of the graph, a key a lane, in the colour its shape is drawn in: pressed, that lane's shape is put out,
    // or back (this lane's own is white, and always there)
    auto colourOf = [] (int lane) { return Colour::fromHSV ((float) lane / (float) kLanes, 0.60f, 1.0f, 1.0f); };
    const R gr (r.getX() + 32, r.getY() + 32, r.getWidth() - 34, r.getHeight() - 32 - 30);
    {
        const float kh = gr.getHeight() / (float) (mini::on ? mini::kLanesUp : kLanes);
        for (int q = 0, at = 0; q < kLanes; ++q)
        {
            if (mini::hides (q)) continue;
            const R kr (r.getX() + 1, gr.getY() + (float) at++ * kh, 28, kh - 2.0f);
            const bool out = q != l && (! eqOthers || (eqHidden & (1u << q)) != 0);
            if (vis (g, kr))
            {
                g.setColour (q == l ? juce::Colours::white : out ? Colour (0xff2a2b2a) : colourOf (q));
                g.fillRoundedRectangle (kr, 3.0f);
                g.setColour (out ? colourOf (q).withAlpha (0.8f) : juce::Colours::black); g.setFont (fLbl);
                g.drawText (String (mini::on ? laneNumber (q) : q + 1), kr, juce::Justification::centred, false);
            }
            if (q != l) hit (kr, hEqLane, q, 0);
        }
    }
    eqGraph = gr;
    eng.pocketsSeen (pkSeen);           // (what the lanes are playing, as of now)
    hit (gr, hEq, -1, 0);
    if (vis (g, r))
    {
        const juce::Graphics::ScopedSaveState state (g);
        g.setColour (Colour (0xff0b0c0b)); g.fillRoundedRectangle (gr, 3.0f);
        g.reduceClipRegion (gr.getSmallestIntegerContainer());
        // the grid: decades and their 2s and 5s, and every 6 dB (12 dB lines named)
        g.setFont (fLbl);
        for (float hz : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
        {
            const float gx = eqX (hz);
            g.setColour (juce::Colours::white.withAlpha (hz == 100.0f || hz == 1000.0f || hz == 10000.0f ? 0.16f : 0.08f));
            g.fillRect (R (gx, gr.getY(), 1.0f, gr.getHeight()));
            g.setColour (juce::Colours::white.withAlpha (0.40f));
            g.drawText (hz >= 1000.0f ? String ((int) (hz / 1000.0f)) + "K" : String ((int) hz), R (gx + 3, gr.getBottom() - 14, 40, 12), juce::Justification::centredLeft, false);
        }
        for (int db = 12; db >= -24; db -= 6)
        {
            const float gy = eqY ((float) db);
            g.setColour (juce::Colours::white.withAlpha (db == 0 ? 0.30f : 0.08f));
            g.fillRect (R (gr.getX(), gy, gr.getWidth(), 1.0f));
            if (db % 12 == 0 && db != 0) { g.setColour (juce::Colours::white.withAlpha (0.40f)); g.drawText ((db > 0 ? "+" : "") + String (db), R (gr.getX() + 3, gy - 12, 30, 12), juce::Justification::centredLeft, false); }
        }
        // what the lanes are playing, a third of an octave a step: the others as lines, each its own colour, this one filled
        auto levelY = [&] (float db) { return gr.getBottom() - gr.getHeight() * 0.92f * juce::jlimit (0.0f, 1.0f, (db + 84.0f) / 60.0f); };      // (-84 to -24 dB, as POCKETS draws them)
        auto bandX = [&] (int b) { return eqX (31.25f * std::pow (2.0f, (float) b / 3.0f)); };
        if (pkSeen.live)
            for (int pass = 0; pass < 2; ++pass)
                for (int q = 0; q < kLanes; ++q)
                {
                    if ((pass == 1) != (q == l)) continue;
                    if (q != l && (mini::hides (q) || ! eqOthers || (eqHidden & (1u << q)) != 0)) continue;
                    juce::Path p;
                    bool any = false;
                    for (int b = 0; b < Pockets::kBands; ++b)
                    {
                        const float lev = pkSeen.level[(size_t) q][(size_t) b];
                        any = any || lev > -83.0f;
                        if (b == 0) p.startNewSubPath (bandX (b), levelY (lev)); else p.lineTo (bandX (b), levelY (lev));
                    }
                    if (! any) continue;
                    // (filled under, so the space a lane takes is seen: its own colour, thin enough that ten of them can lie over each other)
                    juce::Path fill (p);
                    fill.lineTo (bandX (Pockets::kBands - 1), gr.getBottom()); fill.lineTo (bandX (0), gr.getBottom()); fill.closeSubPath();
                    if (q == l)
                    {
                        g.setColour (juce::Colours::white.withAlpha (0.20f)); g.fillPath (fill);
                        g.setColour (juce::Colours::white.withAlpha (0.85f)); g.strokePath (p, juce::PathStrokeType (1.5f));
                    }
                    else
                    {
                        g.setColour (colourOf (q).withAlpha (0.13f)); g.fillPath (fill);
                        g.setColour (colourOf (q).withAlpha (0.70f)); g.strokePath (p, juce::PathStrokeType (1.1f));
                    }
                }
        // the EQ's own curve, and the band chosen's alone under it
        auto curve = [&] (int band)
        {
            juce::Path p;
            for (float px = 0.0f; px <= gr.getWidth(); px += 3.0f)
            {
                const float hz = Engine::eqHzOf (px / gr.getWidth()), y = eqY (eng.eqResponse (l, hz, band));
                if (px == 0.0f) p.startNewSubPath (gr.getX() + px, y); else p.lineTo (gr.getX() + px, y);
            }
            return p;
        };
        if (sel.type != Engine::eqOff)
        {
            juce::Path one = curve (eqSel);
            one.lineTo (gr.getRight(), eqY (0.0f)); one.lineTo (gr.getX(), eqY (0.0f)); one.closeSubPath();
            g.setColour (Colour (0xffe8c547).withAlpha (0.22f)); g.fillPath (one);
        }
        g.setColour (Colour (0xffe8c547)); g.strokePath (curve (-1), juce::PathStrokeType (2.0f));
    }
    // a point a band that is on: where it is, and as high as its gain (a cut or a notch sits on the middle line)
    for (int b = 0; b < Engine::kEqBands; ++b)
    {
        const auto band = eng.eqBand (l, b);
        if (band.type == Engine::eqOff) continue;
        const float px = eqX (band.hz), py = eqY (Engine::eqHasGain (band.type) ? band.db : 0.0f);
        const R dot (px - 9, py - 9, 18, 18);
        if (vis (g, dot.expanded (3)))
        {
            g.setColour (b == eqSel ? Colour (0xffe8c547) : juce::Colours::white.withAlpha (0.85f)); g.fillEllipse (dot);
            if (b == eqSel) { g.setColour (juce::Colours::white); g.drawEllipse (dot.expanded (2.0f), 1.5f); }
            g.setColour (juce::Colours::black); g.setFont (fLbl);
            g.drawText (String (b + 1), dot, juce::Justification::centred, false);
        }
        hit (dot.expanded (3), hEq, b, 0);
    }
    // under it: a key a band (lit: on; the one chosen marked), then a key a kind for the band chosen
    const float ky = r.getBottom() - 25;
    for (int b = 0; b < Engine::kEqBands; ++b)
    {
        const R kr (r.getX() + (float) b * 23.0f, ky, 21, 22);
        const bool on = eng.eqBand (l, b).type != Engine::eqOff;
        key (g, kr, b == eqSel ? col::yellow : on ? col::white : col::putty, b == eqSel ? 6.0f : 2.0f);
        text (g, String (b + 1), kr, fLbl, col::black);
        hit (kr.expanded (1), hEqBand, b, 0);
    }
    static const char* const kinds[Engine::kEqTypes] = { "OFF", "BELL", "LO SH", "HI SH", "LO CUT", "HI CUT", "NOTCH" };
    const float kx0 = r.getX() + 8.0f * 23.0f + 8.0f, kw = (r.getRight() - kx0) / (float) Engine::kEqTypes;
    for (int k = 0; k < Engine::kEqTypes; ++k)
    {
        const R kr (kx0 + (float) k * kw, ky, kw - 3, 22);
        key (g, kr, sel.type == k ? col::yellow : col::white, sel.type == k ? 6.0f : 2.0f);
        text (g, studioOn() && (k==4||k==5)?(k==4?"LO CT":"HI CT"):kinds[k], kr, fLbl, col::black);
        hit (kr.expanded (1), hEqType, k, 0);
    }
}

// The low end, in the EQ's place: one bar from left to right, and what is under 200 Hz of the kick, the bass, the rumble
// and this lane as each reaches the mix (after its effects, its EQ and its pocket). Over it, from the top, this lane's
// pocket: how far down it takes the lane, and for how long. Dragged, that is its DEPTH and its SHAPE.
// ---- GROOVE (the hundred and twenty-ninth build). Wiley, Dec 2: "I find the low end meter visualization very useful for
// seeing the timing relationships between the elements (e.g. how things like attack, release, etc. affect where a note is
// heard in relation to other elements and the bars themselves.) How can we make this even more useful for this purpose...
// i.e. visualizing the groove and microtimings." Offered seven ways; "build 1-7". Every lane and both returns, all of
// their sound or under 200 Hz, a bin a little over a millisecond; each note where it was struck and where it is heard,
// and where it is gone; two bars, a bar or a beat; the last eight bars behind it; each lane's figures; a bar held to
// compare; a map of the last 48 bars; a page of its own.

void Screen::grooveTook()
{
    // the bar just taken, onto the last eight, and onto the map coarser
    if (grTake == nullptr) return;
    if (! grHist.empty() && grHist.back()->bar == grTake->bar) grHist.pop_back();      // (the same bar again: the newer)
    grHist.push_back (std::move (grTake));
    while ((int) grHist.size() > kGrHist) grHist.erase (grHist.begin());
    grooveMapRow (*grHist.back());
    grooveFigures();
}

// a bar onto the map, coarser: the level each row is drawn at (smoothed as its row is), the loudest of each four bins
void Screen::grooveMapRow (const Engine::GrooveCopy& c)
{
    GrMapRow m; m.bar = c.bar;
    const int per = Engine::kGrooveBins / kGrMapBins;
    std::array<float, Engine::kGrooveBins> env {};
    for (int r = 0; r < Engine::kGrooveRows; ++r)
    {
        groove::held ((grLowOnly ? c.low : c.full)[(size_t) r], groove::holdOf (c, r, c.barMs / (double) Engine::kGrooveBins), env);
        for (int k = 0; k < kGrMapBins; ++k)
        {
            float v = 0.0f;
            for (int j = 0; j < per; ++j) v = std::max (v, env[(size_t) (k * per + j)]);
            m.lv[(size_t) r][(size_t) k] = v;
        }
    }
    grMap.push_back (m);
    while ((int) grMap.size() > kGrMapBars) grMap.erase (grMap.begin());
}

// LOW in or out: the map again from the bars there are, and the figures from what is now shown
void Screen::grooveLow (bool on)
{
    grLowOnly = on;
    grMap.clear();
    for (const auto& c : grHist) grooveMapRow (*c);
    grooveFigures();
}

void Screen::grooveFigures()
{
    // each lane's notes, and its figures over the last eight bars: where on the grid it is heard (and how far that moves),
    // how long after it is struck, and how far it is gone before the next kick is heard
    std::array<Engine::GrooveHit, Engine::kGrooveHits> got {};
    for (int l = 0; l < kLanes; ++l)
    {
        const int n = eng.grooveHits (l, got.data(), Engine::kGrooveHits);
        grHits[(size_t) l].assign (got.begin(), got.begin() + n);
    }
    int kick = 0; for (int l = 0; l < kLanes; ++l) if (juce::String (lanes()[(size_t) l].slug) == "kick") kick = l;
    std::array<double, Engine::kGrooveRows> sum {}, sq {}, lag {}, clear {};
    std::array<int, Engine::kGrooveRows> cnt {}, clearN {};
    std::array<float, Engine::kGrooveBins> env {};
    for (const auto& cp : grHist)
    {
        const auto& c = *cp;
        const double binMs = c.barMs / (double) Engine::kGrooveBins, stepMs = c.barMs / 16.0;
        auto notesOf = [&] (int row)
        {
            std::vector<groove::Note> v;
            for (const auto& h : grHits[(size_t) row]) if ((juce::int64) std::floor (h.at + 1.0e-4) == c.bar) v.push_back ({ (h.at - (double) c.bar) * (double) Engine::kGrooveBins, -1, -1, -1, h.vel });
            const auto& raw = (grLowOnly ? c.low : c.full)[(size_t) row];
            groove::held (raw, groove::holdOf (c, row, binMs), env);
            const float least = groove::floorOf (raw);
            for (size_t i = 0; i < v.size(); ++i) groove::find (raw, env, binMs, v[i], i + 1 < v.size() ? v[i + 1].struck : (double) Engine::kGrooveBins, least);
            return v;
        };
        const auto kicks = notesOf (kick);
        for (int row = 0; row < kLanes; ++row)
        {
            const auto v = row == kick ? kicks : notesOf (row);
            for (const auto& nt : v)
            {
                if (nt.heard < 0) continue;
                const double at = ((double) nt.heard + 0.5) / (double) Engine::kGrooveBins * 16.0;
                const double off = (at - std::round (at)) * stepMs;
                sum[(size_t) row] += off; sq[(size_t) row] += off * off; ++cnt[(size_t) row];
                lag[(size_t) row] += ((double) nt.heard + 0.5 - nt.struck) * binMs;
                if (row != kick && nt.gone >= 0)
                    for (const auto& k : kicks)
                        if (k.heard > nt.heard) { clear[(size_t) row] += (double) (k.heard - nt.gone) * binMs; ++clearN[(size_t) row]; break; }
            }
        }
    }
    for (int r = 0; r < Engine::kGrooveRows; ++r)
    {
        auto& st = grStat[(size_t) r];
        st = {};
        if (cnt[(size_t) r] == 0) continue;
        st.n = cnt[(size_t) r];
        st.grid = sum[(size_t) r] / st.n;
        st.spread = std::sqrt (std::max (0.0, sq[(size_t) r] / st.n - st.grid * st.grid));
        st.lag = lag[(size_t) r] / st.n;
        st.clearN = clearN[(size_t) r];
        if (st.clearN > 0) st.clear = clear[(size_t) r] / st.clearN;
    }
}

void Screen::drawLow (G& g, R r)
{
    // (the hundred and thirtieth build) GROOVE, in the EQ's place in a lane's CONFIG, where LOW END was: Wiley, Dec 2: "I
    // actually like being able to see them overlapping like in the low edn or eq view. With the ability to toggle which
    // layers I'm seeing. Also, i need the ability to adjust the config and panel of an instrument while watching the view,
    // so the full screen doesn't really work. Maybe we just make it part of the config view." Every lane and both returns
    // over one another across the last bar (all of each, or under 200 Hz), shown or hidden by the keys down the left; this
    // lane in white, with its notes' ticks and its figures; its pocket hanging from the top, dragged as it was.
    const int l = cfg.lane;
    const bool has = Engine::pocketDepthId (l) != nullptr;
    const float depth = eng.pocketNow (l, 0), shape = eng.pocketNow (l, 1);
    const bool post = eng.pocketNow (l, 2) > 0.5f;
    const int kB = Engine::kGrooveBins;
    auto sign = [] (double v) { return v < -0.05 ? String (juce::CharPointer_UTF8 ("\xe2\x88\x92")) : String ("+"); };
    float x = r.getX() + plate (g, r.getX(), r.getY(), studioOn()?"GRV":"GROOVE", fLegend, 8, col::white, col::black) + 4;
    {
        const auto& st = grStat[(size_t) l];
        String says = grLowOnly ? "UNDER 200 HZ" : "ALL OF IT";
        if (st.n > 0)
        {
            says << "   GRID " << sign (st.grid) << groove::figure (std::abs (st.grid)) << String (juce::CharPointer_UTF8 (" \xc2\xb1")) << groove::figure (st.spread)
                 << "   STEP " << sign (st.lag) << groove::figure (std::abs (st.lag)) << " MS";
            if (st.clearN > 0) says << (st.clear >= 0.0 ? "   GONE " + groove::figure (st.clear) + " BEFORE KICK" : "   INTO KICK " + groove::figure (-st.clear));
        }
        else if (has) says << "   DEPTH " << (int) std::lround (depth * 100.0f) << "   SHAPE " << (int) std::lround (shape * 100.0f);
        plate (g, x, r.getY(), says, fNote, 6, col::white, col::black);
    }
    {
        // (its key where it is on the EQ: pressed again, the EQ is back)
        const R kr (r.getRight() - 150, r.getY() + 1, 72, 24);
        key (g, kr, col::white, 2.0f);
        text (g, "EQ", kr, fLbl, col::black);
        hit (kr.expanded (1), hEqLane, -2, 0);
    }
    if (lowShown == 0) for (int q = 0; q < kLanes; ++q) { const String m (lanes()[(size_t) q].module); if (! mini::hides (q) && (m == "KICK" || m == "BASS" || m == "RUMBLE")) lowShown |= 1u << q; }
    // (the hundred and thirty-third build) the lane's GROOVE, AMOUNT, LIFE and FEEL down the right of the graph: turned while
    // the bars are watched
    const R gk (r.getRight() - 50, r.getY() + 30, 50, r.getHeight() - 30 - 28);
    const R gr (r.getX() + 32, r.getY() + 32, r.getWidth() - 34 - 54, r.getHeight() - 32 - 30);
    {
        const float ch = gk.getHeight() / 4.0f;
        for (int k = 0; k < cx::kGrLane; ++k) control (g, cx::gr (l, k), gk.getX() + 1, gk.getY() + (float) k * ch, 48, col::lit, 30, 12);
    }
    {
        // the rows' keys: a lane each, then DUB and SPACE
        const int rows = Engine::kGrooveRows;
        const float kh = gr.getHeight() / (float) (rows - (mini::on ? kLanes - mini::kLanesUp : 0));
        for (int q = 0, at = 0; q < rows; ++q)
        {
            if (mini::hides (q)) continue;
            const R kr (r.getX() + 1, gr.getY() + (float) at++ * kh, 28, kh - 2.0f);
            const bool out = q != l && (lowShown & (1u << q)) == 0;
            if (vis (g, kr))
            {
                g.setColour (q == l ? juce::Colours::white : out ? Colour (0xff2a2b2a) : groove::colourOf (q));
                g.fillRoundedRectangle (kr, 3.0f);
                g.setColour (out ? groove::colourOf (q).withAlpha (0.8f) : juce::Colours::black); g.setFont (fLbl);
                g.drawText (q < kLanes ? String (mini::on ? laneNumber (q) : q + 1) : String (q == kLanes ? "A" : "B"), kr, juce::Justification::centred, false);
            }
            if (q != l) hit (kr, hEqLane, q, 0);
        }
    }
    eqGraph = {}; lowGraph = gr;
    if (has && ! grMapOn) hit (gr, hLow, l, 0);
    // what is shown: the bar, or a beat of it
    const double from = grZoom == 2 ? (double) grBeat * kB / 4.0 : 0.0, span = grZoom == 2 ? (double) kB / 4.0 : (double) kB;
    if (vis (g, gr))
    {
        const juce::Graphics::ScopedSaveState state (g);
        g.setColour (Colour (0xff0b0c0b)); g.fillRoundedRectangle (gr, 3.0f);
        g.reduceClipRegion (gr.getSmallestIntegerContainer());
        g.setFont (fLbl);
        auto xOf = [&] (double binPos) { return gr.getX() + gr.getWidth() * (float) ((binPos - from) / span); };
        if (grMapOn)
        {
            // MAP: this lane's last 48 bars, a line a bar, the newest at the foot
            const int have = (int) grMap.size();
            const float rh = gr.getHeight() / (float) juce::jlimit (16, kGrMapBars, have), cw = gr.getWidth() / (float) kGrMapBins;      // (a line at least a sixteenth of it: the first bars are not hairs)
            for (int i = 0; i < have; ++i)
            {
                const float y = gr.getBottom() - (float) (have - i) * rh;
                for (int k = 0; k < kGrMapBins; ++k)
                {
                    const float t = juce::jlimit (0.0f, 1.0f, (groove::dbOf (grMap[(size_t) i].lv[(size_t) l][(size_t) k]) + groove::kSpanDb) / groove::kSpanDb);
                    if (t <= 0.02f) continue;
                    g.setColour (Colour (0xff0b0c0b).interpolatedWith (juce::Colours::white, t * t));       // (opaque: cells that touch do not add up into lines)
                    g.fillRect (R (gr.getX() + (float) k * cw, y, cw + 0.6f, std::max (1.0f, rh - 0.5f)));
                }
            }
            for (int s = 0; s <= 16; ++s) { g.setColour (juce::Colours::white.withAlpha (s % 4 == 0 ? 0.30f : 0.08f)); g.fillRect (R (gr.getX() + gr.getWidth() * (float) s / 16.0f, gr.getY(), 1.0f, gr.getHeight())); }
            g.setColour (juce::Colours::white.withAlpha (0.6f));
            g.drawText (have == 0 ? String ("NOTHING YET: A BAR AT A TIME WHILE THE RIG RUNS") : "BARS " + String (grMap.front().bar + 1) + " TO " + String (grMap.back().bar + 1) + ", THE NEWEST AT THE FOOT",
                        R (gr.getX() + 6, gr.getY() + 3, gr.getWidth() - 12, 12), juce::Justification::centredLeft, false);
        }
        else
        {
            // the grid: sixteenths, beats (in a beat, a mark every 10 ms), the levels
            const double barMs = grHist.empty() ? 4.0 * 60000.0 / 132.0 : grHist.back()->barMs;
            for (int s = 0; s <= 16; ++s)
            {
                const double bp = (double) s * kB / 16.0;
                if (bp < from - 1 || bp > from + span + 1) continue;
                const float gx = xOf (bp);
                g.setColour (juce::Colours::white.withAlpha (s % 4 == 0 ? 0.22f : 0.07f));
                g.fillRect (R (gx, gr.getY(), 1.0f, gr.getHeight()));
                if (s % 4 == 0 && s < 16) { g.setColour (juce::Colours::white.withAlpha (0.45f)); g.drawText (String (s / 4 + 1), R (gx + 4, gr.getBottom() - 14, 20, 12), juce::Justification::centredLeft, false); }
            }
            if (grZoom == 2)
                for (double t = 10.0; t < barMs / 4.0; t += 10.0) { g.setColour (juce::Colours::white.withAlpha (0.10f)); g.fillRect (R (xOf (from + t / barMs * kB), gr.getBottom() - 5, 1.0f, 5.0f)); }
            const float span2 = groove::kSpanDb;
            for (int db = -12; db > -(int) span2; db -= 12)
            {
                const float gy = gr.getY() - gr.getHeight() * (float) db / span2;
                g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillRect (R (gr.getX(), gy, gr.getWidth(), 1.0f));
                g.setColour (juce::Colours::white.withAlpha (0.40f));
                g.drawText (String (juce::CharPointer_UTF8 ("\xe2\x88\x92")) + String (-db), R (gr.getRight() - 34, gy - 13, 30, 12), juce::Justification::centredRight, false);
            }
            auto yOf = [&] (float a) { return gr.getBottom() - gr.getHeight() * juce::jlimit (0.0f, 1.0f, (groove::dbOf (a) + span2) / span2); };
            std::array<float, Engine::kGrooveBins> env {};
            // a row's level in a bar as a path, by the pixel (the loudest of the bins a pixel covers)
            auto levelPath = [&] (const Engine::GrooveCopy& cp, int q, bool fill) -> juce::Path
            {
                groove::held ((grLowOnly ? cp.low : cp.full)[(size_t) q], groove::holdOf (cp, q, cp.barMs / (double) kB), env);
                juce::Path p;
                const int px = std::max (1, (int) gr.getWidth());
                for (int xx = 0; xx <= px; ++xx)
                {
                    const int b0 = (int) std::floor (from + span * (double) xx / px), b1 = std::max (b0 + 1, (int) std::ceil (from + span * (double) (xx + 1) / px));
                    float m = 0.0f;
                    for (int b = std::max (0, b0); b < b1 && b < kB; ++b) m = std::max (m, env[(size_t) b]);
                    const float X = gr.getX() + (float) xx * gr.getWidth() / (float) px, Y = yOf (m);
                    if (xx == 0) { if (fill) { p.startNewSubPath (X, gr.getBottom()); p.lineTo (X, Y); } else p.startNewSubPath (X, Y); }
                    else p.lineTo (X, Y);
                }
                if (fill) { p.lineTo (gr.getRight(), gr.getBottom()); p.closeSubPath(); }
                return p;
            };
            if (grHist.empty() && ! grSweeping)
            {
                g.setColour (juce::Colours::white.withAlpha (0.6f));
                g.drawText ("NOTHING YET: A BAR AT A TIME WHILE THE RIG RUNS", R (gr.getX() + 6, gr.getY() + 3, gr.getWidth() - 12, 12), juce::Justification::centredLeft, false);
            }
            else
            {
                // what is drawn: while it runs, the sweep (this bar up to where it has got, the last bar from there on);
                // stopped, the last bar finished
                const auto& cp = grSweeping ? *grView : *grHist.back();
                const Engine::GrooveCopy* last = grHist.empty() ? nullptr : grHist.back().get();
                const int sweepBin = grSweeping ? juce::jlimit (0, kB, (int) (grViewAt * kB)) : kB;
                // HISTORY: this lane's last eight bars, from the quietest any of them was to the loudest, pale
                if (grHistOn && grHist.size() > 1 && last != nullptr)
                {
                    std::array<float, Engine::kGrooveBins> lo, hi;
                    lo.fill (1.0e9f); hi.fill (0.0f);
                    for (const auto& h : grHist)
                    {
                        groove::held ((grLowOnly ? h->low : h->full)[(size_t) l], groove::holdOf (*h, l, h->barMs / (double) kB), env);
                        for (int b = 0; b < kB; ++b) { lo[(size_t) b] = std::min (lo[(size_t) b], env[(size_t) b]); hi[(size_t) b] = std::max (hi[(size_t) b], env[(size_t) b]); }
                    }
                    juce::Path band;
                    std::vector<juce::Point<float>> under;
                    const int px = std::max (1, (int) gr.getWidth());
                    for (int xx = 0; xx <= px; ++xx)
                    {
                        const int b0 = (int) std::floor (from + span * (double) xx / px), b1 = std::max (b0 + 1, (int) std::ceil (from + span * (double) (xx + 1) / px));
                        float h = 0.0f, lw = 1.0e9f;
                        for (int b = std::max (0, b0); b < b1 && b < kB; ++b) { h = std::max (h, hi[(size_t) b]); lw = std::min (lw, lo[(size_t) b]); }
                        const float X = gr.getX() + (float) xx * gr.getWidth() / (float) px;
                        if (xx == 0) band.startNewSubPath (X, yOf (h)); else band.lineTo (X, yOf (h));
                        under.push_back ({ X, yOf (lw) });
                    }
                    for (auto it = under.rbegin(); it != under.rend(); ++it) band.lineTo (*it);
                    band.closeSubPath();
                    g.setColour (juce::Colours::white.withAlpha (0.12f)); g.fillPath (band);
                }
                // the rows shown, over one another; this lane last, in white
                for (int pass = 0; pass < 2; ++pass)
                    for (int q = 0; q < Engine::kGrooveRows; ++q)
                    {
                        if ((pass == 1) != (q == l)) continue;
                        if (q != l && (lowShown & (1u << q)) == 0) continue;
                        const Colour c = q == l ? juce::Colours::white : groove::colourOf (q);
                        g.setColour (c.withAlpha (q == l ? 0.20f : 0.15f)); g.fillPath (levelPath (cp, q, true));
                        g.setColour (c.withAlpha (q == l ? 0.95f : 0.75f)); g.strokePath (levelPath (cp, q, false), juce::PathStrokeType (q == l ? 1.5f : 1.1f));
                    }
                // FREEZE: this lane in the bar held, amber
                if (grFrozen != nullptr) { g.setColour (col::amber.withAlpha (0.95f)); g.strokePath (levelPath (*grFrozen, l, false), juce::PathStrokeType (1.4f)); }
                // this lane's notes: where struck (pale), heard (bright, +ms) and gone (at the foot)
                const double binMs = cp.barMs / (double) kB;
                // (sweeping: this bar's notes struck far enough before where it has got to be heard, 80 ms; the last bar's from
                // there on; no note is looked for across the sweep)
                const int settled = std::max (0, sweepBin - (int) std::ceil (80.0 / binMs));
                std::vector<groove::Note> v;
                std::vector<double> limit;
                if (grSweeping)
                {
                    for (const auto& h : grHits[(size_t) l]) if ((juce::int64) std::floor (h.at + 1.0e-4) == cp.bar) { const double st = (h.at - (double) cp.bar) * (double) kB; if (st < settled) { v.push_back ({ st, -1, -1, -1, h.vel }); limit.push_back ((double) sweepBin); } }
                    if (last != nullptr)
                        for (const auto& h : grHits[(size_t) l]) if ((juce::int64) std::floor (h.at + 1.0e-4) == last->bar) { const double st = (h.at - (double) last->bar) * (double) kB; if (st >= sweepBin + 4) { v.push_back ({ st, -1, -1, -1, h.vel }); limit.push_back ((double) kB); } }
                }
                else
                    for (const auto& h : grHits[(size_t) l]) if ((juce::int64) std::floor (h.at + 1.0e-4) == cp.bar) { v.push_back ({ (h.at - (double) cp.bar) * (double) kB, -1, -1, -1, h.vel }); limit.push_back ((double) kB); }
                const auto& raw = (grLowOnly ? cp.low : cp.full)[(size_t) l];
                groove::held (raw, groove::holdOf (cp, l, binMs), env);
                const float least = groove::floorOf (raw);
                float lastLabel = -1.0e9f;
                for (size_t i = 0; i < v.size(); ++i)
                {
                    auto& nt = v[i];
                    groove::find (raw, env, binMs, nt, std::min (limit[i], i + 1 < v.size() ? v[i + 1].struck : (double) kB), least);
                    g.setColour (juce::Colours::white.withAlpha (0.45f)); g.fillRect (R (xOf (nt.struck) - 0.5f, gr.getY(), 1.0f, 10.0f));
                    if (nt.heard >= 0)
                    {
                        const float xh = xOf (nt.heard + 0.5);
                        g.setColour (juce::Colours::white); g.fillRect (R (xh - 1.0f, gr.getY(), 2.0f, 16.0f));
                        if (xh - lastLabel > 34.0f)
                        {
                            const double lagMs = ((double) nt.heard + 0.5 - nt.struck) * binMs;
                            g.drawText (sign (lagMs) + groove::figure (std::abs (lagMs)), R (xh + 3, gr.getY() + 1, 40, 12), juce::Justification::centredLeft, false);
                            lastLabel = xh;
                        }
                    }
                    if (nt.gone >= 0)
                    {
                        const float xg = xOf (nt.gone + 0.5);
                        g.setColour (juce::Colours::white.withAlpha (0.9f)); g.fillRect (R (xg - 1.0f, gr.getBottom() - 9, 2.0f, 9.0f)); g.fillRect (R (xg - 5.0f, gr.getBottom() - 2, 5.0f, 2.0f));
                    }
                }
            }
            {
                // (the hundred and thirty-third build) where this lane's GROOVE puts each 16th (AMOUNT as it is; LIFE's wander
                // not shown): a faint yellow mark up from the foot, its height the weight it gives
                const float amt = eng.target (cx::gr (l, 1)) * grv::kAmountMost;
                if (amt > 1.0e-3f)
                {
                    const int role = juce::jlimit (0, grv::kRoles - 1, (int) std::lround (eng.target (cx::gr (l, 3)) * (float) (grv::kRoles - 1)));
                    grv::Shape sh; grv::shapeAt (eng.target (cx::gr (l, 0)), role, sh);
                    for (int i = 0; i < 16; ++i)
                    {
                        const double at = ((double) i + (double) juce::jlimit (-grv::kMost, grv::kMost, amt * sh.d[i])) / 16.0 * kB;
                        if (at < from || at > from + span) continue;
                        const float hgt = 5.0f + 9.0f * juce::jlimit (0.0f, 2.0f, 1.0f + amt * (sh.v[i] - 1.0f));
                        g.setColour (col::yellow.withAlpha (0.55f)); g.fillRect (R (xOf (at) - 0.75f, gr.getBottom() - hgt, 1.5f, hgt));
                    }
                }
            }
            if (grSweeping)
            {
                // the sweep's edge: a line where it has got to, and a little dark ahead of it
                const double at = grViewAt * kB;
                if (at >= from && at <= from + span)
                {
                    const float xs = xOf (at);
                    g.setColour (Colour (0xff0b0c0b)); g.fillRect (R (xs + 1.0f, gr.getY(), 5.0f, gr.getHeight()));
                    g.setColour (juce::Colours::white.withAlpha (0.55f)); g.fillRect (R (xs - 0.5f, gr.getY(), 1.5f, gr.getHeight()));
                }
            }
            if (has)
            {
                // the pocket: the lane's level taken down by this much, here in the bar (the yellow hangs from the top)
                auto yPk = [&] (float gain) { return gr.getY() + gr.getHeight() * juce::jlimit (0.0f, 1.0f, -juce::Decibels::gainToDecibels (gain, -100.0f) / span2); };
                const int nb = Engine::kLowBins;
                juce::Path p;
                bool started = false;
                for (int b = 0; b < nb; ++b)
                {
                    const double at = ((double) b + 0.5) / nb * kB;
                    if (at < from - kB / (double) nb || at > from + span + kB / (double) nb) continue;
                    if (! started) { p.startNewSubPath (gr.getX(), yPk (lowPkSeen[(size_t) b])); started = true; }
                    p.lineTo (xOf (at), yPk (lowPkSeen[(size_t) b]));
                }
                if (started)
                {
                    p.lineTo (gr.getRight(), p.getCurrentPosition().y);
                    juce::Path fill (p);
                    fill.lineTo (gr.getRight(), gr.getY()); fill.lineTo (gr.getX(), gr.getY()); fill.closeSubPath();
                    g.setColour (Colour (0xffe8c547).withAlpha (0.20f)); g.fillPath (fill);
                    g.setColour (Colour (0xffe8c547)); g.strokePath (p, juce::PathStrokeType (2.0f));
                }
            }
        }
    }
    // under it: where this lane's pocket is made, and what is shown
    const float ky = r.getBottom() - 25;
    float kx = r.getX();
    auto small = [&] (int a, const String& label, float w, bool on, Colour lit)
    {
        const R kr (kx, ky, w, 22);
        key (g, kr, on ? lit : col::white, on ? 6.0f : 2.0f);
        text (g, label, kr, fLbl, col::black);
        hit (kr.expanded (1), hAct, a, 0);
        kx += w + 4;
    };
    if (has)
    {
        const R kr (kx, ky, 78, 22);
        key (g, kr, post ? col::yellow : col::white, post ? 6.0f : 2.0f);
        text (g, "AFTER FX", kr, fLbl, col::black);
        hit (kr.expanded (1), hEqLane, -3, 0);
        kx += 86;
    }
    small (aGrLow, "LOW", 42, grLowOnly, col::yellow);
    small (aGrZoom2, "BEAT", 46, grZoom == 2, col::yellow);
    if (grZoom == 2) for (int b = 0; b < 4; ++b) small (aGrBeat0 + b, String (b + 1), 22, grBeat == b, col::yellow);
    small (aGrHist, "HISTORY", 64, grHistOn, col::yellow);
    small (aGrFreeze, "FREEZE", 58, grFrozen != nullptr, col::amber);
    small (aGrMap, "MAP", 42, grMapOn, col::yellow);
    {
        // the groove in words, where there is room: the frame nearest, and whose row
        const int role = juce::jlimit (0, grv::kRoles - 1, (int) std::lround (eng.target (cx::gr (l, 3)) * (float) (grv::kRoles - 1)));
        const String says = String (grv::label (eng.target (cx::gr (l, 0)))) + ", " + grv::roleName (role);
        const float w = gr.getRight() - kx - 4;
        if (w > 70.0f) text (g, says, R (kx + 4, ky, w, 22), fNote, col::black, juce::Justification::centredLeft);
    }
}

// ---- LOAD: folders and sound files, in CONFIG's panel
void Screen::openLoad()
{
    const bool fx = cfg.kind != 0;
    juce::File start = fx ? loadFxDir : loadLaneDir;
    if (! start.isDirectory() && cfg.kind == 0) start = juce::File (ses.cameFrom (eng.laneFile (cfg.lane))).getParentDirectory();      // (where the lane's sample came from, not the library's copy of it)
    if (! start.isDirectory()) start = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
    if (! start.isDirectory()) start = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
    loadDir = start; loadScroll = 0; loadOpen = true;
    readLoad();
}

void Screen::readLoad()
{
    loadFolders = loadDir.findChildFiles (juce::File::findDirectories | juce::File::ignoreHiddenFiles, false);
    loadFiles = loadDir.findChildFiles (juce::File::findFiles | juce::File::ignoreHiddenFiles, false, "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3;*.m4a;*.caf");
    struct ByName { static int compareElements (const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural (b.getFileName()); } } byName;
    loadFolders.sort (byName); loadFiles.sort (byName);
}

void Screen::pickLoad (int i)
{
    if (i < 0) return;
    if (i < loadFolders.size()) { loadDir = loadFolders[i]; loadScroll = 0; readLoad(); repaint(); return; }
    i -= loadFolders.size();
    if (i >= loadFiles.size()) return;
    const juce::File f = loadFiles[i];
    const bool ok = eng.loadFiles (cfg, juce::StringArray (f.getFullPathName()));
    if (ok)
    {
        ses.loadedByHand (cfg);
        (cfg.kind != 0 ? loadFxDir : loadLaneDir) = loadDir;        // (next time it opens where this one was)
        loadOpen = false; cfgNote = {}; cfgStale = true;
        ses.touch();
        if (onLook) onLook();
    }
    else cfgNote = "COULD NOT READ " + f.getFileName().toUpperCase() + ". IF MACOS ASKED FOR ACCESS TO THE FOLDER, ALLOW IT AND LOAD IT AGAIN.";
    repaint();
}

void Screen::drawLoad (G& g, R a)
{
    // where it is looking, and the way up
    const R up (a.getX(), a.getY(), 44, 24), path (a.getX() + 50, a.getY() + 1, a.getWidth() - 50, 22);
    key (g, up, col::white);
    text (g, "UP", up, fLbl, col::black);
    hit (up.expanded (2), hAct, aLoadUp, 0);
    window (g, path, col::white);
    g.setColour (tone (col::black)); g.setFont (fNote);
    g.drawText (loadDir.getFullPathName().toUpperCase(), path.reduced (6, 0), juce::Justification::centredRight, true);
    // the folders, then the files it can read
    const R list (a.getX(), a.getY() + 30, a.getWidth(), a.getHeight() - 30);
    window (g, list, col::white);
    const float lineH = 24.0f;
    const int total = loadFolders.size() + loadFiles.size();
    const int lines = std::max (1, (int) ((list.getHeight() - 26) / lineH));
    loadScroll = juce::jlimit (0, std::max (0, total - lines), loadScroll);
    for (int n = 0; n < lines; ++n)
    {
        const int i = loadScroll + n;
        if (i >= total) break;
        const bool folder = i < loadFolders.size();
        const juce::File f = folder ? loadFolders[i] : loadFiles[i - loadFolders.size()];
        const R line (list.getX() + 4, list.getY() + 3 + (float) n * lineH, list.getWidth() - 8, lineH);
        if (vis (g, line))
        {
            g.setColour (tone (col::black).withAlpha (folder ? 1.0f : 0.82f)); g.setFont (fNote);
            g.drawText ((folder ? "> " : "   ") + f.getFileName().toUpperCase(), line.reduced (6, 0), juce::Justification::centredLeft, true);
        }
        hit (line, hFile, i, 0);
    }
    const String foot = total == 0 ? String ("NO FOLDERS AND NO SOUND FILES HERE")
                      : total > lines ? String (loadScroll + 1) + " TO " + String (std::min (total, loadScroll + lines)) + " OF " + String (total) + ": SCROLL"
                      : String (loadFiles.size()) + " SOUND FILES.  CLICK ONE TO LOAD IT";
    g.setColour (tone (col::black).withAlpha (0.6f)); g.setFont (fNote);
    g.drawText (foot, R (list.getX() + 10, list.getBottom() - 24, list.getWidth() - 20, 22), juce::Justification::centredRight, true);
}

void Screen::drawLane (G& g, int l, R r)
{
    if (off (g, r)) return;
    const auto& d = lanes()[(size_t) l];
    const float x0 = r.getX() + 5, y0 = r.getY() + 5, body = y0 + 32;
    const bool active = l == ses.activeLane;
    stopAt (laneNumber (l) - 1 < 5 ? laneNumber (l) - 1 : laneNumber (l), r.translated (shift, shiftY).getIntersection (rowsClip));
    hit (r, hLanePanel, l, 0);
    // (a model with a faceplate of its own, on the dark instrument: KICK FORGE's dark red)
    const unsigned int own = night() ? eng.lanePlate (l) : 0u;
    panel (g, r, own != 0u ? Colour (own) : col::putty);
    const String num (laneNumber (l));
    const float wTag = std::max (30.0f, std::ceil (tw (fLegend, num)) + 8.0f);
    if (lit)
    {
        // The module's display, as modelled: one dark pane with the lane's number and name. The
        // active lane's is lit up.
        const R dr (x0, y0, 126, 26);
        if (vis (g, dr))
        {
            window (g, dr, active ? col::lit : col::black);         // (lit on the dark instrument too: the one bright display)
            textRaw (g, num, R (x0 + 2, y0, 26, 26), fLegend, active ? col::black : col::lit);
            textRaw (g, d.name, R (x0 + 32, y0, 92, 26), fLegend, active ? col::black : col::lit, juce::Justification::centredLeft);
        }
        hit (dr, hLane, l, 0);
        chan (g, x0 + 129, y0, laneNumber (l));
        if (! info)
        {
            // beside its name, how loud it is as it reaches the mix: short-term LUFS (INFO: its channel is here)
            const R lr (x0 + 128, y0, 40, 26);
            if (collect) if (const R sr = lr.translated (shift, shiftY).getIntersection (rowsClip); ! sr.isEmpty()) laneLuRect[(size_t) l] = laneLuRect[(size_t) l].isEmpty() ? sr : laneLuRect[(size_t) l].getUnion (sr);
            if (vis (g, lr))
            {
                window (g, lr, col::black);
                const int lu = laneLu[(size_t) l];
                textRaw (g, lu <= -60 ? String ("--") : String (lu).replaceCharacter ('-', (juce::juce_wchar) 0x2212), lr, fLbl, col::lit);
            }
        }
    }
    else
    {
        tag (g, R (x0, y0, wTag, 26), num);
        const float wn = plate (g, x0 + wTag, y0, d.name, fLegend, 8, active ? col::black : col::white, active ? col::lit : col::black);
        hit (R (x0, y0, wTag + wn, 26), hLane, l, 0);
        if (wTag + wn + 54 < 190) chan (g, x0 + wTag + wn + 2, y0, laneNumber (l));
    }
    headKeys (g, r.getRight() - 5, y0 + 2, 0, l, 0, cx::lane (l, cx::kMute), cx::lane (l, cx::kSolo));
    for (int k = 0; k < kLaneKnobs; ++k)
        control (g, cx::lane (l, k), x0 + (float) (k % 4) * 66, body + (float) (k / 4) * 77, 64, k < 8 ? col::lit : k < 11 ? col::red : col::blue);
    control (g, cx::lane (l, cx::kSendA), x0, body + 231, 64, col::blue);
    control (g, cx::lane (l, cx::kSendB), x0 + 66, body + 231, 64, col::blue);
    for (int e = 0; e < 3; ++e) control (g, cx::lane (l, cx::kEqLow + e), x0 + 132 + (float) e * 44, body + 231, 42, col::blue, 30);
    if (banksOn && r.getHeight() >= kLaneBankH - 1.0f) drawInsMixRow (g, l, x0, r.getY() + 338.0f);
}

// (the hundred and forty-fourth build) A lane's three inserts' MIX, as sends of its own: on the EN16, SEND B, LOW and MID held
// down and turned (Grid.cpp). A bar each, dragged as a knob; an empty slot's hollow. Their faces: the lane's CONFIG, 5 INSERTS.
void Screen::drawInsMixRow (G& g, int l, float x0, float y)
{
    static const char* const enc[kSlots] = { "SEND B", "LOW", "MID" };
    for (int sl = 0; sl < kSlots; ++sl)
    {
        const R br (x0 + (float) sl * 88.0f, y, 86.0f, 18.0f);
        const int t = eng.insertType (l, sl), m = Session::mixCellOf (t);
        if (vis (g, br))
        {
            window (g, br, col::black);
            String says = String (sl + 1) + " " + (info ? String ("HOLD ") + enc[sl] : t >= 0 ? String (effects()[(size_t) t].name) : String ("--"));
            if (m >= 0)
            {
                const int ctl = cx::ins (l, sl, m);
                const float v = eng.shown (ctl);
                if (seen (g, br)) lastShown[(size_t) ctl] = v;
                g.setColour (col::amber.withAlpha (0.55f));
                g.fillRect (R (br.getX() + 2, br.getY() + 2, (br.getWidth() - 4) * juce::jlimit (0.0f, 1.0f, v), br.getHeight() - 4));
            }
            while (says.length() > 2 && tw (fNote, says) > br.getWidth() - 8) says = says.dropLastCharacters (1);
            textRaw (g, says, br.reduced (4, 0), fNote, m >= 0 ? col::lit : col::lit.withAlpha (0.4f), juce::Justification::centredLeft);
        }
        if (m >= 0) hit (br, hKnob, cx::ins (l, sl, m), 0);
    }
}

void Screen::drawSnapPanel (G& g, R r)
{
    if (off (g, r)) return;
    const float x0 = r.getX() + 5, y0 = r.getY() + 5, body = y0 + 32;
    stopAt (5, r.translated (shift, shiftY).getIntersection (rowsClip));
    hit (r, hFront, Session::fSnap, 0);
    panel (g, r, col::putty);
    if (vis (g, R (x0, y0, 262, 26)))
    {
        const float w = title (g, x0, y0, "SNAPSHOTS", ses.front.kind == Session::fSnap);
        // NOTES: whether a recall brings a snapshot's notes (lit) or its sound alone
        const R kr (x0 + w + 4, y0 + 2, 46, 22);
        key (g, kr, ses.recallNotes ? col::white : col::putty, pressed (aNotes) ? 6.0f : 2.0f, ses.recallNotes);
        if (ses.recallNotes) text (g, "NOTES", kr, fLbl, col::black);
        else textRaw (g, "NOTES", kr, fLbl, inkOn (glass (col::putty), col::black).withAlpha (0.5f));
        // (INFO: the page's channel, where the time of the last snapshot was)
        const String last = "LAST " + ses.lastTakenAt;
        if (info) chan (g, kr.getRight() + 4, y0, e16::kSnapChannel);
        else plate (g, r.getRight() - 5 - (std::ceil (tw (fNote, last)) + 12), y0, last, fNote, 6, col::white, col::black);
    }
    hit (R (x0 + std::ceil (tw (fLegend, "SNAPSHOTS")) + 16 + 4, y0 + 2, 46, 22).expanded (1), hAct, aNotes, 0);
    for (int k = 0; k < 16; ++k)
    {
        const float cxm = x0 + (float) (k % 4) * 66 + 32, y = body + (float) (k / 4) * 61;
        const R kr (cxm - 20, y, 40, 40);
        if (Session::isCorner (k))
        {
            // (no knob of the module: on the E16 these two corners are the lane wheel and OPEN, as on every page. INFO says so.)
            if (info && vis (g, R (cxm - 40, y, 80, 58))) text (g, k == 12 ? "E16 LANE" : "E16 OPEN", R (cxm - 40, y + 12, 80, 14), fLbl, col::black);
            continue;
        }
        if (ses.knobLive (k))
        {
            const float v = eng.shown (cx::kSnap + k);
            if (vis (g, R (cxm - 40, y, 80, 58)))
            {
                if (seen (g, lit ? kr : R (cxm - 40, y, 80, 58))) lastShown[(size_t) (cx::kSnap + k)] = v;
                // (a macro knob is lit white. A stack knob: teal while its turns morph the set, amber while CUE has it choosing in
                // the headphones. Standing on one of its snapshots, it says which: the one in the headphones, or the one the set has come to.)
                const auto& kn = ses.knobs[(size_t) k];
                const bool stack = Session::isStack (k);
                const auto light = ses.knobGliding (k) ? col::green : ! stack ? col::white : ses.stackCue ? col::amber : col::teal;     // (green: gliding, the hundred and forty-seventh build)
                knobCtl = cx::kSnap + k; knobLight = light;
                knob (g, cxm, y + 20, 40, v, Kind::Knob, 0, light);
                knobCtl = -1;
                if (info) number (g, cx::kSnap + k, R (cxm - 14, y + 10 - (lit ? 3.0f : 0.0f), 28, 20), col::lit);
                const Snapshot* on = stack && kn.picked != 0 && (! ses.stackCue || ses.cueing() == kn.picked) ? ses.findSnap (kn.picked) : nullptr;
                String says = on != nullptr ? on->name : kn.name;
                // (a stack knob in the hand, or under one on a controller: the snapshot it is going toward and how far it has come
                // to it, of 100; on one, that one's name. As its tag says on the 3D stage.)
                if (stack && ! ses.stackCue)
                {
                    const auto now = juce::Time::getMillisecondCounter();
                    const bool inHand = mouseIsDown && drag.kind == hSnapKnob && drag.a == k;
                    if (inHand || now - ses.movedAt[(size_t) (cx::kSnap + k)].load() < 1300u)
                        if (const auto w = ses.stackWay (k, eng.target (cx::kSnap + k)); w.to >= 0)
                        {
                            const String pct = w.on >= 0 ? String() : " " + String (juce::jlimit (0, 99, juce::roundToInt (w.part * 100.0f)));
                            String to = w.toName;
                            while (to.length() > 1 && tw (fLbl, to) > 80.0f - tw (fLbl, pct)) to = to.dropLastCharacters (1);
                            says = to + pct;
                        }
                }
                text (g, says, R (cxm - 40, y + 42, 80, 14), fLbl, col::black);
            }
            hit (kr.expanded (4, 2), hSnapKnob, k, 0);
        }
        else if (vis (g, kr)) hollow (g, cxm, y + 20, 40, true);
    }
    const float ky = r.getBottom() - 62;
    // CUE: how the stack knobs are played (lit: they choose in the headphones; out: they morph the set). LOAD: the module, as the web library has it now.
    actKey (g, aStackCue, x0, ky, 42, "CUE", ses.stackCue ? col::amber : col::putty, 3, true, ses.stackCue);
    {
        const bool loading = online != nullptr && online->loading();
        // LOAD: a module kept on the instrument, into the chassis (the designer's list of them). The web library's module is LOAD in the library.
        actKey (g, aModules, x0 + 44, ky, 42, "LOAD", col::white, 3, true);
    }
    actKey (g, aLibrary, x0 + 88, ky, 56, "LIBRARY", col::white);
    actKey (g, aMacros, x0 + 146, ky, 56, "MODULE", col::white);
    actKey (g, aArrange, x0 + 204, ky, 56, "ARRANGE", ses.arrPlaying() ? col::green : col::white);
}

void Screen::drawInsert (G& g, int slot, R r)
{
    if (off (g, r)) return;
    const float x0 = r.getX() + 5, y0 = r.getY() + 5, body = y0 + 32;
    const int l = insLane >= 0 ? insLane : ses.shownLane(), t = eng.insertType (l, slot);       // (the active lane's; while the pointer is on a lane or its inserts, that lane's; THE BANKS: the lane it is under)
    stopAt (12 + slot, r.translated (shift, shiftY).getIntersection (rowsClip));
    hit (r, hDropFx, 1, insLane >= 0 ? slot + 8 * (insLane + 1) : slot);
    panel (g, r, col::putty);
    const String name = t >= 0 ? String (effects()[(size_t) t].name) : String ("EMPTY");
    const float w = title (g, x0, y0, name, insLane >= 0 ? insLit : ses.front == Session::Front { Session::fInsert, slot });
    hit (R (x0, y0, w, 26), hInsHead, slot, insLane >= 0 ? insLane + 1 : 0);
    if (t >= 0 && w + 54 < 190) chan (g, x0 + w + 2, y0, laneNumber (l));
    if (t >= 0) headKeys (g, r.getRight() - 5, y0 + 2, 1, l, slot, cx::insMute (l, slot), cx::insSolo (l, slot));
    if (insPick == slot && insPickLane != l) insPick = -1;      // (the list was another lane's slot's)
    if (insPick == slot)
    {
        // (the ninety-first build) The list of what the slot can be, up in place of its eight knobs: EMPTY, then every
        // effect, each a key, the one it is now down and lit. One press makes the slot that. (There were six effects
        // and a press on the name went to the next; with twelve the one wanted could be eleven presses off.)
        const int count = (int) effects().size() + 1, cols = 3, rows = (count + cols - 1) / cols;
        const float kw = insWide ? 176.0f : 87.0f, kh = std::min (36.0f, std::floor ((insCompact || insWide ? r.getHeight() - 40.0f : 152.0f) / (float) rows) - 2.0f);
        for (int i = 0; i < count; ++i)
        {
            const R kr (x0 + (float) (i % cols) * (kw + 1.5f), body + (float) (i / cols) * (kh + 2.0f), kw, kh);
            const bool is = i - 1 == t;
            key (g, kr, is ? col::green : col::white, 2.0f, is);
            text (g, i == 0 ? String ("EMPTY") : String (effects()[(size_t) (i - 1)].name), kr, fNote, col::black);
            hit (kr, hInsPick, insLane >= 0 ? slot + 8 * (insLane + 1) : slot, i);
        }
        return;
    }
    if (insWide)
    {
        // (a lane's CONFIG, INSERTS) its MIX and which of the lane's knobs it is held under on the EN16, at the right of its name
        static const char* const enc[kSlots] = { "SEND B", "LOW", "MID" };
        if (t >= 0 && vis (g, R (r.getRight() - 260, y0, 200, 26)))
            text (g, String ("MIX: HOLD ") + enc[slot] + " AND TURN", R (r.getRight() - 300, y0, 220, 26), fNote, col::black, juce::Justification::centredRight);
        const float cw = (r.getWidth() - 10.0f) / 4.0f, rowH = std::floor ((r.getBottom() - body - 4.0f) / 2.0f);
        for (int c = 0; c < kCells; ++c) control (g, cx::ins (l, slot, c), x0 + (float) (c % 4) * cw, body + (float) (c / 4) * rowH, cw - 2.0f, col::lit, 52);
    }
    else if (insCompact) for (int c = 0; c < kCells; ++c) control (g, cx::ins (l, slot, c), x0 + (float) (c % 4) * 66, body + (float) (c / 4) * 66, 64, col::lit, 40, 22.0f);      // (THE BANKS: under its lane)
    else for (int c = 0; c < kCells; ++c) control (g, cx::ins (l, slot, c), x0 + (float) (c % 4) * 66, body + (float) (c / 4) * 77, 64, col::lit);
}

// (the hundred and forty-fourth build) A lane's CONFIG, its fifth page: its three inserts, one above the other, each wide
// (Wiley, Dec 8: "What if we added a config page for inserts, and don't show them in the two columns at all."). A press on
// one's face is its own CONFIG; INSERTS there comes back here.
void Screen::drawInsertsPage (G& g, R r, int lane)
{
    cfgDisplay = {}; loudRect = {}; if (collect) { eqRect = {}; eqGraph = {}; } cfgGraphRects.clear(); dispHandles.clear();      // (R7: as drawConfig, the graph's place outlives a part-paint)
    const float h = std::floor ((r.getHeight() - 5.0f) / (float) kSlots);
    insLane = lane; insWide = true;
    for (int sl = 0; sl < kSlots; ++sl) drawInsert (g, sl, R (r.getX() + 5.0f, r.getY() + (float) sl * h, r.getWidth() - 10.0f, h - 5.0f));
    insLane = -1; insWide = false;
}

// MASTER, both columns wide (Wiley, Dec 8: "we can make a permanent space for masetr and snapshot under the two selected
// modules"): TAPE COMP LIMIT GAIN CLIP, the limiter's TRIM and POCKETS; the drum bus's four; FINISH, FAULT and the loudness.
void Screen::drawMasterWide (G& g, R r)
{
    if (off (g, r)) return;
    const float x0 = r.getX() + 5, y0 = r.getY() + 5, body = y0 + 30;
    stopAt (16, r.translated (shift, shiftY).getIntersection (rowsClip));
    hit (r, hFront, Session::fMaster, 0);
    panel (g, r, col::grey);
    const float wTitle = title (g, x0, y0, "MASTER", false);
    auto db = [] (float d) { if (std::abs (d) < 0.05f) d = 0.0f; return ((d > 0.0f ? "+" : "") + String (d, 1)).replaceCharacter ('-', (juce::juce_wchar) 0x2212); };
    {
        const float lx = x0 + wTitle + 6;
        g.setColour (tone (col::black)); g.fillRect (R (lx, y0 + 5, 9, 18));
        g.setColour (ses.faultLit() || eng.overLately() ? col::amber : tone (col::grey)); g.fillRect (R (lx + 2, y0 + 7, 5, 14));
        text (g, "FAULT", R (lx + 12, y0, 40, 26), fLbl, col::black, juce::Justification::centredLeft);
        const String says = ses.finishAt > 0 ? "FIN " + String (ses.finishPct()) : String ("FIN OFF");
        const float fw = std::ceil (tw (fLbl, says)) + 8.0f, fx = lx + 60;
        plate (g, fx, y0 + 4, says, fLbl, 4, ses.finishAt > 0 ? col::amber : col::putty, col::black, 18);
        hit (R (fx - 2, y0 + 3, fw + 4, 20), hAct, aFinish, 0);
        const float lu = eng.lufs.load();
        const String loud = "LUFS " + (lu < -60.0f ? String ("--") : db (lu)) + "   LIMIT " + db (-eng.limGr.load()) + "   CLIP " + db (-eng.clipGr.load());
        text (g, loud, R (r.getRight() - 325, y0, 260, 26), fNote, col::black, juce::Justification::centredRight);
        // MIX: the mixer (a fader a lane, the returns, the drum bus, MASTER, the master's EQ) in RIGHT's CONFIG
        const R kr (r.getRight() - 55, y0 + 1, 50, 24);
        const bool open = ses.banks[1].target == Session::kMasterTarget && ses.banks[1].inspect.kind == Engine::kMixPage;
        if (vis (g, kr)) { key (g, kr, open ? col::yellow : col::white, 2.0f, open); text (g, "MIX", kr, fLbl, col::black); }
        hit (kr.expanded (1), hConfig, Engine::kMixPage, 0);
    }
    for (int k = 0; k < 3; ++k) control (g, cx::kMaster + k, x0 + (float) k * 66, body, 64, col::lit);
    control (g, cx::kGain, x0 + 198, body, 64, col::lit);
    control (g, cx::kClip, x0 + 264, body, 64, col::lit);
    {
        const R kr (x0 + 66 + 49, body - 7, 16, 16);        // COMP's C: the rest of the master's compressor, in RIGHT's CONFIG
        const bool open = cfgOpen && cfg.kind == 4;
        if (vis (g, kr)) { key (g, kr, open ? col::black : col::white, 2.0f, open); textRaw (g, "C", kr, fLbl, inkOn (cap (open ? col::black : col::white), open ? col::lit : col::black)); }
        hit (kr.expanded (1), hConfig, 4, 0);
    }
    {
        const float tx = x0 + 340;
        const bool held = eng.hold();
        const String says = (held ? "HELD " : "TRIM ") + db (held ? eng.heldDb() : eng.autoTrim.load());
        const R pr (tx, body + 8, 76, 22);
        if (vis (g, pr)) { window (g, pr, held ? col::amber : col::putty); textRaw (g, says, pr, fLbl, inkOn (glass (held ? col::amber : col::putty), col::black)); }
        hit (pr.expanded (1, 2), hAct, aTrimHold, 0);
        const R kr (tx + 84, body + 8, 22, 22);
        const bool on = eng.target (cx::kPkG) > 0.0f;
        key (g, kr, on ? col::green : col::white, pressed (aPockets) ? 6.0f : 2.0f);
        if (on && vis (g, kr)) textRaw (g, eng.valueText (cx::kPkG).retainCharacters ("0123456789"), kr, fNote, inkOn (cap (col::green), col::black));
        text (g, "POCKETS", R (tx + 110, body + 8, 64, 22), fLbl, col::black, juce::Justification::centredLeft);
        hit (R (tx + 82, body + 6, 94, 26), hAct, aPockets, 0);
    }
    const float y2 = body + 76;
    text (g, "DRUM BUS", R (x0, y2 + 12, 90, 22), fLegend, col::black, juce::Justification::centredLeft);
    {
        const R kr (x0 + 94, y2 + 12, 22, 22);
        const bool open = cfgOpen && cfg.kind == 3;
        if (vis (g, kr)) { key (g, kr, open ? col::black : col::white, 2.0f, open); textRaw (g, "C", kr, fLbl, inkOn (cap (open ? col::black : col::white), open ? col::lit : col::black)); }
        hit (kr.expanded (1), hConfig, 3, 0);
    }
    for (int k = 0; k < kBusKnobs; ++k) control (g, cx::kBus + k, x0 + 132 + (float) k * 66, y2, 64, col::lit);
}

// The snapshots, as the PBF4 between the EN16s has them (Wiley, Dec 8: "Snapshot should be centered, spanning both lanes
// matching how the hardware controller will be laid out. So it's interface could match the PBF4 with its encoder, fader, and
// button."): four strips, each its pot (a stack knob), its button (FILL LEFT, DUB THROW, SPACE THROW, FILL RIGHT) and its
// fader (a macro). The six stack knobs the PBF4 has not (the E16's) stand at its sides, smaller.
void Screen::drawSnapPbf4 (G& g, R r)
{
    if (off (g, r)) return;
    const float x0 = r.getX() + 5, y0 = r.getY() + 5, body = y0 + 62;
    stopAt (5, r.translated (shift, shiftY).getIntersection (rowsClip));
    hit (r, hFront, Session::fSnap, 0);
    panel (g, r, col::putty);
    // (the hundred and forty-sixth build) THE CUE STACK: what it was copied from (pressed: the next stack knob's), PREVIOUS,
    // where it stands and on what, NEXT, and TAKE CUE (yellow: a cue ready; amber: waiting for its bar line; again: given up)
    {
        const float ry = y0 + 30, rh = 24;
        const int n = (int) ses.cueStack.size();
        auto keyAt = [&] (R kr, const String& label, juce::Colour fill, bool on, int act, bool can)
        {
            if (vis (g, kr))
            {
                key (g, kr, fill, pressed (act) ? 6.0f : 2.0f, on);
                if (can) text (g, label, kr, fLbl, col::black);
                else textRaw (g, label, kr, fLbl, inkOn (glass (fill), col::black).withAlpha (0.45f));
            }
            if (can) hit (kr.expanded (1), hAct, act, 0);
        };
        String from = n == 0 ? String ("NO STACK") : "STACK: " + ses.cueStackName;
        while (from.length() > 4 && tw (fLbl, from) > 132.0f) from = from.dropLastCharacters (1);
        keyAt (R (x0, ry, 140, rh), from, col::white, false, aCueFrom, true);
        keyAt (R (x0 + 146, ry, 30, rh), "<", col::white, false, aCuePrev, n > 0 && ses.cueCursor > 0);
        const R plate (x0 + 180, ry, r.getRight() - 5 - 104 - 34 - (x0 + 180), rh);
        keyAt (R (plate.getRight() + 4, ry, 30, rh), ">", col::white, false, aCueNext, n > 0 && ses.cueCursor < n - 1);
        // what the plate says: TAKE CUE's word for three seconds; else where the stack stands and on what
        String says;
        const bool fresh = juce::Time::getMillisecondCounter() - ses.takeSaidAt < 3000u;
        if (ses.takePending())
        {
            const auto* s = ses.findSnap (ses.pendingTake.id);
            says = "TAKE AT BAR " + String ((int) std::lround (ses.pendingTake.at / 4.0) + 1) + ": " + (s != nullptr ? s->name : String ("?"));
        }
        else if (fresh && ses.takeSaid == Session::tkGivenUp) says = "TAKE GIVEN UP";
        else if (fresh && ses.takeSaid == Session::tkNothingReady) says = "NOTHING CUED TO TAKE";
        else if (fresh && ses.takeSaid == Session::tkRecording) says = "RECORDING: FINISH OR CANCEL FIRST";
        else if (n > 0)
        {
            const auto* s = ses.cueStackAt (ses.cueCursor);
            says = String (ses.cueCursor + 1) + " / " + String (n) + "  " + (s != nullptr ? s->name : String ("(GONE)"));
            if (ses.cueReady() && ses.readyCue.id != (s != nullptr ? s->id : 0)) if (const auto* rs = ses.findSnap (ses.readyCue.id)) says << "   CUED: " << rs->name;
        }
        else says = "NO STACK KNOB HOLDS A SNAPSHOT";
        if (vis (g, plate))
        {
            window (g, plate, ses.takePending() ? col::amber : col::white);
            String t = says;
            while (t.length() > 4 && tw (fNote, t) > plate.getWidth() - 10) t = t.dropLastCharacters (1);
            textRaw (g, t, plate.reduced (5, 0), fNote, inkOn (glass (ses.takePending() ? col::amber : col::white), col::black), juce::Justification::centredLeft);
        }
        const bool ready = ses.cueReady() || ses.takePending();
        keyAt (R (r.getRight() - 5 - 100, ry, 100, rh), ses.takePending() ? "GIVE UP" : "TAKE CUE", ses.takePending() ? col::amber : ready ? col::yellow : col::putty, ses.takePending(), aTakeCue, ready);
    }
    {
        const float w = title (g, x0, y0, "SNAPSHOTS", false);
        const R kr (x0 + w + 4, y0 + 2, 46, 22);
        key (g, kr, ses.recallNotes ? col::white : col::putty, pressed (aNotes) ? 6.0f : 2.0f, ses.recallNotes);
        if (ses.recallNotes) text (g, "NOTES", kr, fLbl, col::black);
        else textRaw (g, "NOTES", kr, fLbl, inkOn (glass (col::putty), col::black).withAlpha (0.5f));
        hit (kr.expanded (1), hAct, aNotes, 0);
        const String last = "LAST " + ses.lastTakenAt;
        plate (g, r.getRight() - 5 - (std::ceil (tw (fNote, last)) + 12), y0, last, fNote, 6, col::white, col::black);
    }
    // a snapshot knob: its value, its light, and the snapshot it is on or its name
    auto snapKnob = [&] (int k, float cxm, float y, int size)
    {
        const R kr (cxm - (float) size * 0.5f, y, (float) size, (float) size);
        const R all (cxm - 42, y, 84, (float) size + 16);
        if (! ses.knobLive (k)) { if (vis (g, kr)) hollow (g, cxm, y + (float) size * 0.5f, (float) size, true); return; }
        const float v = eng.shown (cx::kSnap + k);
        if (vis (g, all))
        {
            if (seen (g, all)) lastShown[(size_t) (cx::kSnap + k)] = v;
            const auto& kn = ses.knobs[(size_t) k];
            const bool stack = Session::isStack (k);
            // (the hundred and forty-seventh build) green while what it moves is still gliding (a recall, TAKE CUE, a press)
            const auto light = ses.knobGliding (k) ? col::green : ! stack ? col::white : ses.stackCue ? col::amber : col::teal;
            knobCtl = cx::kSnap + k; knobLight = light;
            knob (g, cxm, y + (float) size * 0.5f, size, v, Kind::Knob, 0, light);
            knobCtl = -1;
            const Snapshot* on = stack && kn.picked != 0 && (! ses.stackCue || ses.cueing() == kn.picked) ? ses.findSnap (kn.picked) : nullptr;
            String says = on != nullptr ? on->name : kn.name;
            while (says.length() > 1 && tw (fLbl, says) > 82.0f) says = says.dropLastCharacters (1);
            text (g, says, R (cxm - 42, y + (float) size + 2, 84, 14), fLbl, col::black);
        }
        hit (kr.expanded (4, 2), hSnapKnob, k, 0);
    };
    // the PBF4: pots, buttons, faders
    const float sw = 88.0f, fx0 = r.getCentreX() - sw * 2.0f;
    const float keyY = r.getBottom() - 34;
    // (as the PBF4 is: its pots at the top, its faders in the middle, its buttons at the bottom; the spec's section 5)
    const float fy = body + 60, by = keyY - 34, fh = by - 20 - fy;
    {
        const R face (fx0 - 4, body - 4, sw * 4.0f + 8, keyY - 2 - (body - 4));
        if (vis (g, face)) { g.setColour (tone (col::black).withAlpha (0.10f)); g.fillRoundedRectangle (face, 6.0f); }
    }
    // (the hundred and fifty-first build) as the PBF4's: tapped, the fader's next macro; held, these, cut as they are let go
    static const char* const btn[4] = { "RISER", "IMPACT", "TAPE STOP", "STUTTER" };
    for (int i = 0; i < 4; ++i)
    {
        const float cxm = fx0 + sw * (float) i + sw * 0.5f;
        snapKnob (Session::kMacroKnobs + i, cxm, body, 40);
        // the button: a tap, the fader's next macro; held, its effect
        {
            const R kr (cxm - 42, by, 84, 26);
            const bool on = eng.punchOn (i);
            if (vis (g, kr))
            {
                key (g, kr, on ? col::yellow : col::white, on ? 6.0f : 2.0f, on);
                text (g, btn[i], kr, fNote, col::black);
                // its fader's bank: the slot up, in its colour, at the key's left
                g.setColour (slotColour (ses.bankUp[(size_t) i])); g.fillRoundedRectangle (R (kr.getX() + 5.0f, kr.getCentreY() - 4.0f, 8.0f, 8.0f), 2.0f);
            }
            hit (kr.expanded (1), hAct, i == 0 ? aPbfFill : i == 1 ? aPbfDub : i == 2 ? aPbfSpace : aPbfFillR, 0);
        }
        // the fader: a macro
        {
            const int k = i;
            const R tr (cxm - 3, fy + 6, 6, fh - 12);
            const R all (cxm - 30, fy, 60, fh + 18);
            if (ses.knobLive (k))
            {
                const float v = eng.shown (cx::kSnap + k);
                if (vis (g, all))
                {
                    if (seen (g, all)) lastShown[(size_t) (cx::kSnap + k)] = v;
                    g.setColour (Colour (0xff0b0c0b)); g.fillRoundedRectangle (tr, 3.0f);
                    const float cy = tr.getBottom() - tr.getHeight() * juce::jlimit (0.0f, 1.0f, v);
                    g.setColour (col::lit.withAlpha (0.8f)); g.fillRect (R (tr.getX() + 1, cy, tr.getWidth() - 2, tr.getBottom() - cy));
                    key (g, R (cxm - 20, cy - 8, 40, 16), ses.knobGliding (k) ? col::green : col::white, 2.0f);     // (green: gliding)
                    g.setColour (tone (col::black)); g.fillRect (R (cxm - 14, cy - 1, 28, 2));
                    String says = ses.knobs[(size_t) k].name;
                    while (says.length() > 1 && tw (fLbl, says) > 82.0f) says = says.dropLastCharacters (1);
                    text (g, says, R (cxm - 42, fy + fh + 2, 84, 14), fLbl, col::black);
                }
                hit (all, hSnapKnob, k, 0);
            }
            else if (vis (g, tr)) { g.setColour (tone (col::black).withAlpha (0.25f)); g.drawRoundedRectangle (tr, 3.0f, 1.0f); }
        }
    }
    // the E16's six: three a side
    {
        int k = 0;
        for (int i = Session::kMacroKnobs + 4; i < 16; ++i)
        {
            if (! Session::isStack (i)) continue;
            const bool left = k < 3;
            const float cxm = left ? (x0 + fx0 - 4) * 0.5f : (fx0 + sw * 4.0f + 4 + r.getRight() - 5) * 0.5f;
            snapKnob (i, cxm, body + (float) (k % 3) * 62.0f, 34);
            ++k;
        }
        text (g, "E16", R (x0, keyY - 22, fx0 - 10 - x0, 16), fNote, col::black);
        text (g, "E16", R (fx0 + sw * 4.0f + 8, keyY - 22, r.getRight() - 5 - (fx0 + sw * 4.0f + 8), 16), fNote, col::black);
    }
    // CUE, LOAD, LIBRARY, MACROS, ARRANGE
    {
        struct K { int act; const char* label; juce::Colour fill; bool on; };
        const K keys[5] = { { aStackCue, "CUE", ses.stackCue ? col::amber : col::putty, ses.stackCue }, { aModules, "LOAD", col::white, false },
                            { aLibrary, "LIBRARY", col::white, false }, { aMacros, "MODULE", col::white, false },
                            { aArrange, "ARRANGE", ses.arrPlaying() ? col::green : col::white, ses.arrPlaying() } };
        const float kw = (r.getWidth() - 10.0f - 4.0f * 4.0f) / 5.0f;
        for (int i = 0; i < 5; ++i)
        {
            const R kr (x0 + (float) i * (kw + 4.0f), keyY, kw, 26);
            key (g, kr, keys[i].fill, pressed (keys[i].act) ? 6.0f : 2.0f, keys[i].on);
            text (g, keys[i].label, kr, fLbl, col::black);
            hit (kr.expanded (1), hAct, keys[i].act, 0);
        }
    }
}

void Screen::drawReturns (G& g, R r)
{
    if (off (g, r)) return;
    const float x0 = r.getX() + 5, y0 = r.getY() + 5, body = y0 + 32;
    stopAt (15, r.translated (shift, shiftY).getIntersection (rowsClip));
    hit (r, hDropFx, 2, 1);
    panel (g, r, col::putty);
    title (g, x0, y0, "RETURNS", ses.front.kind == Session::fReturns);
    const float xr = r.getRight() - 5;
    text (g, "A", R (xr - 180, y0, 14, 26), fLegend, col::black);
    headKeys (g, xr - 94, y0 + 2, 2, 0, 0, cx::kRetMS, cx::kRetMS + 1);
    text (g, "B", R (xr - 86, y0, 14, 26), fLegend, col::black);
    headKeys (g, xr, y0 + 2, 2, 0, 1, cx::kRetMS + 2, cx::kRetMS + 3);
    // A's four, then B's four for the reverb it is now
    const int sm = eng.spaceModel();
    for (int k = 0; k < 4; ++k)
    {
        control (g, cx::kRet + k, x0 + (float) k * 66, body, 64, col::lit);
        control (g, cx::space (sm, k), x0 + (float) k * 66, body + 77, 64, col::lit);
    }
}

void Screen::drawMaster (G& g, R r)
{
    if (off (g, r)) return;
    // the copy of it that is on the screen (the columns go round while CONFIG is open)
    if (collect) if (const R mr = r.translated (shift, 0.0f).getIntersection (rowsClip); ! mr.isEmpty()) masterRect = masterRect.isEmpty() ? mr : masterRect.getUnion (mr);
    meterSig = metersNow();
    const float x0 = r.getX() + 5, y0 = r.getY() + 5, body = y0 + 32;
    stopAt (16, r.translated (shift, 0.0f).getIntersection (rowsClip));
    hit (r, hFront, Session::fMaster, 0);
    panel (g, r, col::grey);
    const float wTitle = title (g, x0, y0, "MASTER", ses.front.kind == Session::fMaster);
    const float wChan = chan (g, x0 + wTitle + 2, y0, e16::kSnapChannel);
    for (int k = 0; k < 3; ++k) control (g, cx::kMaster + k, x0 + (float) k * 66, body, 64, col::lit);
    // COMP's C: the rest of the master's compressor (its times, ratio, knee, make-up) and its display, in CONFIG
    {
        const R kr (x0 + 66 + 49, body - 7, 16, 16);
        const bool open = cfgOpen && cfg.kind == 4;
        if (vis (g, kr)) { key (g, kr, open ? col::black : col::white, 2.0f, open); textRaw (g, "C", kr, fLbl, inkOn (cap (open ? col::black : col::white), open ? col::lit : col::black)); }
        hit (kr.expanded (1), hConfig, 4, 0);
    }
    // GAIN, under TAPE: the whole mix's level into the three above it (FAULT, which was here, is beside the title).
    // CLIP, under COMP: how hard the limiter's clipper takes the peaks before the limiter has to.
    control (g, cx::kGain, x0, body + 77, 64, col::lit);
    control (g, cx::kClip, x0 + 66, body + 77, 64, col::lit);
    // FINISH, the stage before the limiter: a plate, stepped by a press (OFF, 25, 50, 75, 100); lit while it is in. It ends
    // where the drum bus begins (and gives way to the channel's plate while INFO shows that: only its number is left).
    {
        const String says = wChan > 0.0f ? (ses.finishAt > 0 ? "FIN " + String (ses.finishPct()) : String ("FIN OFF")) : ses.finishSays();
        const float fw = std::ceil (tw (fLbl, says)) + 8.0f, fx = x0 + 198 - fw;
        plate (g, fx, y0 + 4, says, fLbl, 4, ses.finishAt > 0 ? col::amber : col::putty, col::black, 18);
        hit (R (fx - 2, y0 + 3, fw + 4, 20), hAct, aFinish, 0);
        // FAULT, between the title and FINISH: its lamp, and the word where there is room for it
        // (lit: a module was reset by the guard in the last ten seconds, or a buffer ran late in the last three. SETUP says which)
        const float lx = x0 + wTitle + 2 + wChan + 4;
        if (lx + 9 < fx - 2)
        {
            g.setColour (tone (col::black)); g.fillRect (R (lx, y0 + 5, 9, 18));
            g.setColour (ses.faultLit() || eng.overLately() ? col::amber : tone (col::grey));      // (the hundred and twenty-first build: ten seconds from a reset, not for good) g.fillRect (R (lx + 2, y0 + 7, 5, 14));
            if (lx + 12 + std::ceil (tw (fLbl, "FAULT")) < fx - 2) text (g, "FAULT", R (lx + 12, y0, 40, 26), fLbl, col::black, juce::Justification::centredLeft);
        }
    }
    // the drum bus: its four knobs, and C for the rest of it
    {
        const float bx = x0 + 204;
        if (vis (g, R (bx, y0, 132, 26))) text (g, "DRUM BUS", R (bx + 4, y0, 90, 26), fLegend, col::black, juce::Justification::centredLeft);
        const R kr (bx + 106, y0 + 2, 22, 22);
        const bool open = cfgOpen && cfg.kind == 3;
        if (vis (g, kr)) { key (g, kr, open ? col::black : col::white, 2.0f, open); textRaw (g, "C", kr, fLbl, inkOn (cap (open ? col::black : col::white), open ? col::lit : col::black)); }
        hit (kr.expanded (1), hConfig, 3, 0);
        for (int k = 0; k < kBusKnobs; ++k) control (g, cx::kBus + k, bx + (float) (k % 2) * 66, body + (float) (k / 2) * 77, 64, col::lit);
    }
    if (! vis (g, R (x0, body + 60, 544, 100))) return;
    const float fy = body + 77;
    auto dbSays = [] (float db, bool sign) { if (std::abs (db) < 0.05f) db = 0.0f; return ((sign && db > 0.0f ? "+" : "") + String (db, 1)).replaceCharacter ('-', (juce::juce_wchar) 0x2212); };
    // under LIMIT, its trim: a plate that says what the limiter's own trim is at. Pressed, that is learnt and held: the
    // trim goes to what the last minute's loudest asks for and stays there (amber, HELD) until it is pressed again.
    {
        const bool held = eng.hold();
        const String says = (held ? "HELD " : "TRIM ") + dbSays (held ? eng.heldDb() : eng.autoTrim.load(), true);
        const R pr (x0 + 132, fy + 6, 64, 20);
        if (vis (g, pr)) { window (g, pr, held ? col::amber : col::putty); textRaw (g, says, pr, fLbl, inkOn (glass (held ? col::amber : col::putty), col::black)); }
        hit (pr.expanded (1, 2), hAct, aTrimHold, 0);
    }
    // POCKETS: its page, and how much of it is on (the number on its key)
    {
        const R kr (x0 + 130, fy + 38, 22, 22);
        const bool on = eng.target (cx::kPkG) > 0.0f;
        key (g, kr, on ? col::green : col::white, pressed (aPockets) ? 6.0f : 2.0f);
        if (on && vis (g, kr)) textRaw (g, eng.valueText (cx::kPkG).retainCharacters ("0123456789"), kr, fNote, inkOn (cap (col::green), col::black));
        text (g, "POCKETS", R (x0 + 155, fy + 38, 56, 22), fLbl, col::black, juce::Justification::centredLeft);
        hit (R (x0 + 128, fy + 36, 75, 26), hAct, aPockets, 0);
    }
    // meters: every lane as it reaches the mix, then the mix itself. Over them the figures: the set's loudness, and what
    // the limiter and its clipper are each taking off (the limiter's own figures, not a guess from the levels)
    const R mp (x0 + 342, y0, 202, 180);
    window (g, mp, col::white);
    {
        const float lu = eng.lufs.load();
        text (g, "LUFS", R (mp.getX() + 8, mp.getY() + 5, 30, 20), fNote, col::black, juce::Justification::centredLeft);
        text (g, lu < -60.0f ? String ("--") : dbSays (lu, false), R (mp.getX() + 38, mp.getY() + 3, 70, 22), fRead, col::black, juce::Justification::centredLeft);
        text (g, "LIMIT " + dbSays (-eng.limGr.load(), false) + "   CLIP " + dbSays (-eng.clipGr.load(), false), R (mp.getX() + 8, mp.getY() + 24, 134, 14), fNote, col::black, juce::Justification::centredLeft);
    }
    const float top = mp.getY() + 42, H = 106.0f, bot = top + H;
    auto yOf = [bot, H] (float db) { return bot - juce::jlimit (0.0f, H, (db + 60.0f) / 66.0f * H); };
    auto bar = [&] (float x, float w, float db)
    {
        g.setColour (tone (col::black)); g.fillRect (R (x, top - 2, w, H + 4));
        g.setColour (tone (col::white)); g.fillRect (R (x + 2, top, w - 4, H));
        g.setColour (tone (col::black)); g.fillRect (R (x + 2, yOf (db), w - 4, bot - yOf (db)));
    };
    for (int k = 0; k < kLanes; ++k)          // (by number)
    {
        const int l = laneOrder()[(size_t) k];
        const float x = mp.getX() + 7 + (float) k * 12;
        bar (x, 11, eng.laneDb[(size_t) l].load());
        const R nb (x - 1, bot + 8, 13, 16);
        const bool act = l == ses.activeLane;
        if (act) { g.setColour (tone (col::black)); g.fillRect (nb); }
        textRaw (g, String (k + 1), nb, fLbl, act ? (night() ? col::black : col::lit) : tone (col::black));
    }
    const float mx = mp.getX() + 144;
    bar (mx, 13, eng.peakL.load());
    bar (mx + 14, 13, eng.peakR.load());
    flatKey (g, R (mx, mp.getY() + 6, 13, 12), eng.clipL.load() ? col::red : col::white);       // (flags on the display, not keys)
    flatKey (g, R (mx + 14, mp.getY() + 6, 13, 12), eng.clipR.load() ? col::red : col::white);
    // MIX, under the mix's own bars: the key of the mix page (the ninety-fifth build: a fader and a meter a lane, the
    // master's EQ, the loudness three ways), lit while it is open
    {
        const R kr (mx - 5, bot + 7, 37, 18);
        const bool open = cfgOpen && cfg.kind == Engine::kMixPage;
        if (vis (g, kr)) { key (g, kr, open ? col::black : col::white, 2.0f, open); textRaw (g, "MIX", kr, fLbl, inkOn (cap (open ? col::black : col::white), open ? col::lit : col::black)); }
        hit (kr.expanded (1), hConfig, Engine::kMixPage, 0);
    }
    const float sx = mx + 29;
    g.setColour (col::amber); g.fillRect (R (sx, yOf (0), 3, yOf (-6) - yOf (0)));
    g.setColour (col::red); g.fillRect (R (sx, yOf (6), 3, yOf (0) - yOf (6)));
    static const int ticks[] = { -48, -24, -12, 0 };
    for (int t : ticks)
    {
        g.setColour (tone (col::black)); g.fillRect (R (sx, yOf ((float) t) - 1, 6, 2));
        text (g, t == 0 ? String ("0") : String (juce::CharPointer_UTF8 ("\xe2\x88\x92")) + String (-t), R (sx + 7, yOf ((float) t) - 7, 22, 14), fLbl, col::black, juce::Justification::centredLeft);
    }
    hit (R (mx - 2, mp.getY() + 2, 32, 20), hAct, aClipReset, 0);
}

void Screen::drawSequencer (G& g, R r)
{
    seqRect = r;
    stopAt (17, r);
    if (off (g, r)) return;
    hit (r, hFront, Session::fSeq, 0);
    panel (g, r, col::putty);
    const int l = ses.activeLane;
    const auto& d = lanes()[(size_t) l];
    const Pattern pat = ses.pattern (l);
    const int moves = seqMovesWas = ses.keyMoves (l);       // (a step says the note that sounds: the written one, moved by KEY)
    const int len = pat.length;
    const float x0 = r.getX() + 5, y0 = r.getY() + 5, ky = y0 + 40;

    // the lane, its length, the selected step
    const String num (laneNumber (l));
    const float wTag = std::max (30.0f, std::ceil (tw (fLegend, num)) + 8.0f);
    tag (g, R (x0, y0, wTag, 26), num);
    const bool seqFront = ses.front.kind == Session::fSeq;       // (in front: its name lit up)
    const float wn = plate (g, x0 + wTag, y0, d.name, fLegend, 8, seqFront ? (lit ? col::lit : col::black) : col::white, seqFront && ! lit ? col::lit : col::black);
    const float ws = plate (g, x0 + wTag + wn + 2, y0, String (len) + (len == 1 ? " STEP" : " STEPS"), fNote, 6, col::white, col::black);
    // M: this lane's own sequencer muted. Its steps stay and go unplayed; notes from outside still sound.
    const int muteCtl = cx::lane (l, cx::kSeqMute);
    const bool seqOff = eng.shown (muteCtl) > 0.5f;
    const R mk (x0 + wTag + wn + 2 + ws + 4, y0 + 2, 22, 22);
    if (vis (g, mk))
    {
        key (g, mk, seqOff ? col::amber : col::putty, 2.0f, seqOff);
        String letter ("M");
        if (int ch = 0, num = 0; info && ccx::addressOf (muteCtl, ch, num)) letter = String (num);
        textRaw (g, letter, mk, fLbl, inkOn (cap (seqOff ? col::amber : col::putty), col::black));
        if (seen (g, mk)) lastShown[(size_t) muteCtl] = eng.shown (muteCtl);
    }
    hit (mk.expanded (1), hToggle, muteCtl);
    // REC (the hundred and thirty-fourth build): what is played in, taken as this lane's steps. Armed it flashes; taking it is lit.
    const int recSt = eng.recLane() == l ? eng.recState() : Engine::recIdle;
    const R rk (mk.getRight() + 4, y0 + 2, 34, 22);
    {
        const bool flash = recSt == Engine::recArmed && (juce::Time::getMillisecondCounter() / 250) % 2 == 0;
        const bool on = recSt == Engine::recTaking || flash;
        if (vis (g, rk)) { key (g, rk, on ? col::red : col::putty, 2.0f, on); textRaw (g, "REC", rk, fLbl, on ? col::white : col::black); }
        hit (rk.expanded (1), hAct, aStepRec, 0);
    }
    // FILL (the hundred and thirty-sixth build): held, this lane fills; the plate beside it, what it plays (pressed: the next)
    const R fk (rk.getRight() + 4, y0 + 2, 34, 22);
    float fillRight = fk.getRight();
    {
        const bool on = eng.fillSounding (l) || eng.fillHeldLane (l);
        if (vis (g, fk)) { key (g, fk, on ? col::yellow : col::putty, pressed (aFillLane) ? 6.0f : 2.0f, on); textRaw (g, "FILL", fk, fLbl, col::black); }
        hit (fk.expanded (1), hAct, aFillLane, 0);
        const int style = juce::jlimit (0, Engine::kFillStyles - 1, (int) std::lround (eng.target (cx::fl (l)) * (float) (Engine::kFillStyles - 1)));
        static const char* const shortName[Engine::kFillStyles] = { "NONE", "ROLL", "DBL", "STUT", "DROP" };     // (short: the strip has little room)
        const String sn = shortName[style];
        const R fs (fk.getRight() + 2, y0 + 2, std::ceil (tw (fLbl, sn)) + 10, 22);
        if (vis (g, fs)) plate (g, fs.getX(), fs.getY(), sn, fLbl, 5, style == Engine::fillNone ? col::putty : col::white, col::black, 22);
        hit (fs, hAct, aFillStyle, 0);
        fillRight = fs.getRight();
    }
    const bool hasSel = ses.selStep >= 0 && ses.selStep < len;
    // (a step at LEARN is said in its place, in the yellow of its switch: the lane's knobs are that step's until it is over)
    const bool learning = ses.lockLane.load() == l;
    String st = learning ? (ses.lockFull ? "STEP " + String (ses.lockStep + 1) + " FULL" : "STEP " + String (ses.lockStep + 1) + " LEARN") : hasSel ? "STEP " + String (ses.selStep + 1) : String ("NO STEP");
    if (recSt == Engine::recArmed)
    {
        const double to = (eng.recStartBeats() - eng.recHeardBeats());
        st = ! eng.isRunning() ? String ("REC AT RUN") : "REC IN " + String (std::max (1, (int) std::ceil (to - 1.0e-6)));
    }
    else if (recSt == Engine::recTaking)
        st = "REC " + String (juce::jlimit (1, len, (int) std::floor ((eng.recHeardBeats() - eng.recStartBeats()) / kStepBeats) + 1)) + "/" + String (len);
    float stw = std::ceil (tw (fNote, st)) + 12;
    if (fillRight + 4 + stw > x0 + 366)
    {
        // (no room beside the keys on a lane with a long name: the plate says it shortly, or not at all)
        st = st.replace ("REC IN ", "IN ").replace ("REC ", "").replace ("STEP ", "").replace ("NO STEP", "");
        stw = std::ceil (tw (fNote, st)) + 12;
    }
    if (st.isNotEmpty())
    plate (g, std::max (x0 + 356 - stw, fillRight + 4), y0, st, fNote, 6, recSt != Engine::recIdle ? col::red : learning ? col::yellow : col::white, recSt != Engine::recIdle ? col::white : col::black);

    // pattern keys, then step keys
    knob (g, x0 + 28, ky + 20, 40, (float) len / 128.0f, Kind::Knob, 0, col::lit);
    legend (g, x0 + 28, ky + 45, "LENGTH");
    hit (R (x0 + 4, ky - 2, 48, 44), hLen, l, 0);      // (a: its lane, for its tag: showTags)
    actKey (g, aNudgeL, x0 + 58, ky, 56, "< NUDGE", col::yellow, 5);
    actKey (g, aNudgeR, x0 + 116, ky, 56, "NUDGE >", col::yellow, 5);
    actKey (g, aRatchet, x0 + 184, ky, 56, "RATCHET", col::yellow, 5);
    actKey (g, aNote, x0 + 242, ky, 56, "NOTE", col::yellow, 5, eng.lanePlaysNotes (l));
    actKey (g, aOctave, x0 + 300, ky, 56, "OCTAVE", col::yellow, 5, eng.lanePlaysNotes (l));

    // the overview: eight pages of sixteen
    const float x1 = x0 + 372;
    const int playing = eng.isRunning() ? (int) (((juce::int64) std::floor (eng.songPos() / kStepBeats)) % len) : -1;
    lastStep = playing;
    for (int w = 0; w < 8; ++w)
    {
        const R pr (x1 + (float) w * 93, y0, 85, 18);
        if (vis (g, pr))
        {
            if (lit) skin.window (g, pr.reduced (0.5f), glass (col::white));
            if (w == ses.page) { g.setColour (tone (col::black)); g.drawRect (pr, 2.0f); }
            for (int j = 0; j < 16; ++j)
            {
                const int i = w * 16 + j;
                const R c (pr.getX() + 3 + (float) j * 5, pr.getY() + 3, 4, 12);
                const bool in = i < len;
                g.setColour (tone (in ? col::black : col::sea)); g.fillRect (c);
                if (! in) { g.setColour (tone (col::putty)); g.fillRect (c.reduced (1)); }
                else if (i == playing) { g.setColour (col::green); g.fillRect (c.reduced (1)); }
                else if (! pat.steps[(size_t) i].on) { g.setColour (tone (col::white)); g.fillRect (c.reduced (1)); }
            }
        }
        hit (pr.expanded (0, 3), hPageSel, w, 0);
    }

    // sixteen steps
    for (int j = 0; j < 16; ++j)
    {
        const int i = ses.page * 16 + j;
        const auto& x = pat.steps[(size_t) i];
        const bool in = i < len, on = in && x.on;
        const float sx = x1 + (float) j * 45 + (float) (j / 4) * 7;
        const R kr (sx, ky, 40, 40), inner = kr.reduced (2);
        hit (kr, hStep, i, 0);
        const R lk (sx, y0 + 22, 40, 14);            // its LOCK, where its lamp was
        if (in) hit (lk.expanded (0, 2), hLock, i, 0);
        if (! vis (g, R (sx - 16, y0 + 20, 72, 82))) continue;
        // a gate over one step runs on: through unlit steps as a tie, into a lit one as legato
        int k = -1;
        if (in) for (int q = i - 1; q >= 0; --q) if (pat.steps[(size_t) q].on) { k = q; break; }
        const bool tied = k >= 0 && pat.steps[(size_t) k].ratchet == 1;
        const float end = tied ? std::min ((float) k + pat.steps[(size_t) k].gate, (float) len) : 0.0f;
        float carry = 0.0f; bool bridge = false;
        if (tied)
        {
            if (on) bridge = end >= (float) i + kLegatoOver - 0.001f;
            else { carry = juce::jlimit (0.0f, 1.0f, end - (float) i); if (carry < 0.03f) carry = 0.0f; bridge = carry > 0.0f; }
        }
        // LOCK: LEARN to the left (yellow), OFF in the middle, LOCKED to the right (green). OFF with something learnt
        // and kept: its floor a shade apart from one that holds nothing.
        const bool now = in && i == playing;        // (the step that is playing: its key is lit, where a lamp over it was)
        if (in)
        {
            const int state = learning && ses.lockStep == i ? Session::lkLearn : x.lock ? Session::lkLocked : Session::lkOff;
            const bool holds = state == Session::lkOff && locksOf (pat, i) > 0;
            slide (g, lk, state == Session::lkLearn ? 0 : state == Session::lkLocked ? 2 : 1,
                   state == Session::lkLearn ? col::yellow : state == Session::lkLocked ? col::green : holds ? tone (col::grey) : cap (col::putty), state != Session::lkOff);
        }
        if (lit) { if (in) key (g, kr, now ? col::green : col::white, 2.0f, now); else hollow (g, sx + 20, ky + 20, 40, false); }
        else if (in) { g.setColour (col::black); g.fillRect (kr); g.setColour (now ? col::green : col::white); g.fillRect (inner); }
        else { g.setColour (col::sea); g.drawRect (kr.reduced (0.5f), 1.0f); }
        g.setColour (seqOff ? (night() ? night::dim : col::grey) : now ? inkOn (cap (col::green), col::black) : tone (col::black));      // muted: the steps are there, in grey
        if (on)
        {
            const int rr = juce::jlimit (1, 4, x.ratchet);
            const float slot = 36.0f / (float) rr, h = std::round (x.vel * 36.0f);
            for (int q = 0; q < rr; ++q)
            {
                const float w = std::max (2.0f, std::round (std::min (x.gate, 1.0f) * slot) - (rr > 1 ? 1.0f : 0.0f));
                g.fillRect (R (inner.getX() + std::round ((float) q * slot), inner.getBottom() - h, w, h));
            }
        }
        else if (carry > 0.0f)
        {
            const float h = std::round (pat.steps[(size_t) k].vel * 36.0f);
            g.fillRect (R (inner.getX(), inner.getBottom() - h, std::round (carry * 36.0f), h));
        }
        if (bridge)
        {
            const float gap = 5.0f + (j > 0 && j % 4 == 0 ? 7.0f : 0.0f), hk = std::round (pat.steps[(size_t) k].vel * 36.0f);
            const float h = on ? std::min (6.0f, hk) : hk;
            g.fillRect (R (sx - gap - 2, inner.getBottom() - h, gap + 4, h));
        }
        if (j == 15 && i + 1 < len)
        {
            const int ks = on ? i : k;
            if (ks >= 0 && pat.steps[(size_t) ks].on && pat.steps[(size_t) ks].ratchet == 1)
            {
                const float e2 = std::min ((float) ks + pat.steps[(size_t) ks].gate, (float) len);
                const bool nextOn = pat.steps[(size_t) (i + 1)].on;
                if (nextOn ? e2 >= (float) (i + 1) + kLegatoOver - 0.001f : e2 - (float) (i + 1) > 0.03f)
                {
                    const float hk = std::round (pat.steps[(size_t) ks].vel * 36.0f), h = nextOn ? std::min (6.0f, hk) : hk;
                    g.fillRect (R (sx + 38, inner.getBottom() - h, 9, h));
                }
            }
        }
        const bool sel = in && i == ses.selStep;
        const R nb (sx, ky + 44, 40, 16);
        if (sel) { g.setColour (tone (col::black)); g.fillRect (nb); }
        textRaw (g, eng.lanePlaysNotes (l) && on ? Session::noteSays (x, moves) : String (i + 1), nb, fLbl, sel ? (night() ? col::black : col::lit) : tone (col::black));
    }

    // generators
    const float x2 = x1 + 752;
    const int armed = ses.genType[(size_t) l];
    title (g, x2, y0, "GENERATE");
    actKey (g, aGen0, x2, ky, 64, "RANDOM", armed == 0 ? col::green : col::putty, 5, true, armed == 0);
    actKey (g, aGen1, x2 + 66, ky, 64, "EUCLID", armed == 1 ? col::green : col::putty, 5, true, armed == 1);
    hollow (g, x2 + 164, ky + 20, 40, false);
    hollow (g, x2 + 230, ky + 20, 40, false);
    for (int k = 0; k < 4; ++k)
    {
        const float cxl = x2 + 286 + (float) k * 66;
        if (k == 3 && armed == 1) hollow (g, cxl + 32, ky + 20, 40, true);
        else control (g, cx::gen (l, k), cxl, ky, 64, col::lit, 40, 14);
    }
}

// -------------------------------------------------------------------------------------- library
void Screen::drawSnapCard (G& g, const Snapshot& s, int index, R r, bool selected, int hitKind)
{
    hit (r, hitKind, index, 0);
    nameAt (1, s.id, -1, {}, chipNameRect (r, index + 1));
    const float x0 = r.getX() + 6, y0 = r.getY() + 6;
    // (on every page the one in hand has a key for every part of the rig where the others draw their sound: what is heard of
    // it, and what goes with it when it is recalled, added to a stack or put in the arrangement)
    const bool inHand = s.id == handId && (hitKind == hPick || hitKind == hCard);
    if (inHand) for (int p = 0; p < kLanes + 3; ++p) hit (R (x0 + (float) p * 18.6f, y0 + 30, 17.0f, 24), hPickKey, index, scopePartAt (p));
    if (! vis (g, r)) return;
    card (g, r, selected || inHand);
    const String num (index + 1);
    const float wTag = std::max (30.0f, std::ceil (tw (fLegend, num)) + 8.0f);
    tag (g, R (x0, y0, wTag, 24), num);
    const bool isBase = s.id == ses.baseId;
    // (in the designer the card is heard when it is pressed, its name green while it is in the headphones, and ADD puts it on the chosen knob)
    const bool adds = hitKind == hPick && (page == pMacros || page == pArrange), heard = s.id == ses.cueing();
    // the base scene's name is the black one; on the dark instrument, the lit one
    if (heard) plate (g, x0 + wTag, y0, s.name, fLegend, 8, col::green, col::lit, 24);
    else plate (g, x0 + wTag, y0, s.name, fLegend, 8, isBase ? (night() ? col::lit : col::black) : col::white, isBase ? (night() ? col::black : col::lit) : col::black, 24);
    if (adds) { const R ar (r.getRight() - 6 - 44, y0, 44, 24); window (g, ar, col::white); text (g, "ADD", ar, fNote, col::black); }
    else text (g, s.time.formatted ("%b %d  %H:%M").toUpperCase(), R (r.getRight() - 110, y0, 104, 24), fLbl, col::black, juce::Justification::centredRight);
    if (inHand)
    {
        for (int p = 0; p < kLanes + 3; ++p)
        {
            const R kr (x0 + (float) p * 18.6f, y0 + 30, 17.0f, 24);
            const int part = scopePartAt (p);
            const String name = scopePartName (part);
            if (((handParts >> part) & 1u) != 0) { window (g, kr, col::black); text (g, name, kr, fNote, col::lit); }
            else { g.setColour (tone (col::sea)); g.drawRect (kr.reduced (0.5f), 1.0f); textRaw (g, name, kr, fNote, tone (col::black).withAlpha (0.45f)); }
        }
        return;
    }
    const float gy = y0 + 28, gh = 30;
    auto box = [&] (float x, float w)
    {
        const R b (x, gy, w, gh);
        if (lit) skin.window (g, b.reduced (0.5f), glass (col::white));
        else { g.setColour (col::black); g.fillRect (b); g.setColour (col::white); g.fillRect (b.reduced (1)); }
        return b.reduced (1);
    };
    if (s.profile.has)
    {
        // What it sounded like, from the bars kept with it. One block: as tall as its energy, as
        // hot as it is bright (deep red for dark, through amber and yellow, to white).
        const auto& p = s.profile;
        const R e = box (x0, 16);
        const float eh = std::round (juce::jlimit (0.0f, 1.0f, p.energy) * e.getHeight());
        g.setColour (heat (p.bright)); g.fillRect (R (e.getX(), e.getBottom() - eh, e.getWidth(), eh));
        // the spectrum's shape, low to high
        const R sp = box (x0 + 20, 82);
        g.setColour (tone (col::black));
        for (int k = 0; k < 16; ++k)
        {
            const float h = std::round (p.bands[(size_t) k] * sp.getHeight());
            g.fillRect (R (sp.getX() + (float) k * 5, sp.getBottom() - h, 4, h));
        }
        // where the hits fall in the bar: the top above, the low end below
        const R pu = box (x0 + 106, 98);
        for (int row = 0; row < 2; ++row)
            for (int k = 0; k < 16; ++k)
            {
                const float v = p.pulse[(size_t) ((row == 0 ? 16 : 0) + k)];
                if (v < 0.08f) continue;
                g.setColour (tone (col::black).withAlpha (juce::jlimit (0.0f, 1.0f, v)));
                g.fillRect (R (pu.getX() + (float) k * 6, pu.getY() + (float) row * 14, 5, 13));
            }
        // how much of each lane
        const R la = box (x0 + 208, 52);
        g.setColour (tone (col::black));
        for (int l = 0; l < kLanes; ++l)
        {
            const float h = std::round (p.lanes[(size_t) l] * la.getHeight());
            g.fillRect (R (la.getX() + 1 + (float) l * 4.5f, la.getBottom() - h, 3.5f, h));
        }
        return;
    }
    // no sound was kept with it: how busy each lane's pattern is
    for (int l = 0; l < kLanes; ++l)
    {
        const auto& p = s.patterns[(size_t) l];
        int on = 0;
        for (int i = 0; i < p.length; ++i) on += p.steps[(size_t) i].on ? 1 : 0;
        const float f = juce::jlimit (0.0f, 1.0f, (float) on / (float) std::max (1, std::min (p.length, 16)));
        const R b (x0 + (float) l * 23.6f, y0 + 30, 20, 16);
        g.setColour (tone (col::black)); g.fillRect (b);
        g.setColour (tone (col::white)); g.fillRect (b.reduced (1));
        g.setColour (tone (col::black)); g.fillRect (R (b.getX() + 1, b.getBottom() - 1 - std::round (f * 14), 18, std::round (f * 14)));
    }
}

// The snapshots a page lists, each by its place in the library: every one, or a stack's (in the stack's order); in the
// order a finder gives them; and only those whose names hold what FIND was given.
std::vector<int> Screen::listed() const
{
    // (in the library the open stack lies out in its own row: what is listed under it is the bin, every chip)
    const int n = (int) ses.library.size(), in = page == pLibrary ? -1 : inAt();
    std::unordered_map<juce::int64, int> at;
    for (int i = 0; i < n; ++i) at[ses.library[(size_t) i].id] = i;
    std::vector<bool> ours ((size_t) n, in < 0), taken ((size_t) n, false);
    if (in >= 0) for (auto id : ses.stacks[(size_t) in].snaps) if (const auto f = at.find (id); f != at.end()) ours[(size_t) f->second] = true;
    std::vector<int> out;
    const bool away = finder == 9;      // (ARCHIVED: only those put away; every other view: none of them)
    auto take = [&] (int i)
    {
        if (i < 0 || ! ours[(size_t) i] || taken[(size_t) i]) return;
        if (findText.isNotEmpty() && ! ses.library[(size_t) i].name.containsIgnoreCase (findText)) return;
        if (ses.isArchived (ses.library[(size_t) i].id) != away) return;
        taken[(size_t) i] = true; out.push_back (i);
    };
    auto takeId = [&] (juce::int64 id) { if (const auto f = at.find (id); f != at.end()) take (f->second); };
    if (finder == 1)
    {
        std::vector<int> all ((size_t) n);
        for (int i = 0; i < n; ++i) all[(size_t) i] = i;
        std::stable_sort (all.begin(), all.end(), [this] (int a, int b) { return ses.library[(size_t) a].time > ses.library[(size_t) b].time; });
        for (int i : all) take (i);
    }
    else if (finder == 6) { for (int i = n; i-- > 0;) if (ses.isFav (ses.library[(size_t) i].id)) take (i); }       // FAVOURITES, newest first
    else if (finder == 7) { for (const auto& k : ses.knobs) for (auto id : k.snaps) takeId (id); }                      // IN MODULE: the chassis's knobs, in their order
    else if (finder == 8) { for (const auto& pt : ses.arrangement) if (! pt.isBreak()) takeId (pt.snap); }             // IN ARRANGEMENT: the page's parts, in order
    else if (finder == 9) { for (int i = n; i-- > 0;) take (i); }                                                     // ARCHIVED, newest first
    else if (finder != 0) for (auto id : found) takeId (id);
    else if (in >= 0) for (auto id : ses.stacks[(size_t) in].snaps) takeId (id);
    else for (int i = 0; i < n; ++i) take (i);
    return out;
}

// The head of the snapshots, wherever a page lists them: whose they are (every one, or a stack's: pressed, the next stack),
// the four finders (the one lit is black), and FIND (a name, typed). One row where there is room, two where it is narrow.
// Returns where the cards begin.
float Screen::drawFind (G& g, float x, float w, float y)
{
    // (where the rack is, its pockets say whose chips are out: this row only names them. In the library it heads the bin.)
    const bool racked = page == pLibrary || page == pMacros || page == pArrange;
    const int in = page == pLibrary ? -1 : inAt(), n = (int) listed().size();
    const bool wide = w > 500.0f;
    float px = x, py = y;
    auto pl = [&] (String t, int what, bool on, bool can, float room)
    {
        while (t.length() > 4 && std::ceil (tw (fNote, t)) + 12 > room) t = t.dropLastCharacters (1);
        const float pw = std::ceil (tw (fNote, t)) + 12;
        const R r (px, py, pw, 26);
        if (vis (g, r)) plate (g, px, py, t, fNote, 6, on ? col::black : col::white, on ? col::lit : col::black);
        if (can) hit (r, hFind, what, 0);
        px += pw + 2;
        return r;
    };
    const String find = findText.isEmpty() ? String ("FIND") : "FIND: " + findText;
    const float wFind = std::ceil (tw (fNote, find)) + 12;
    auto finders = [&]
    {
        static const char* const names[] = { "RECENT", "FITS NOW", "MORE", "LESS" };
        for (int f = 1; f <= 4; ++f) pl (names[f - 1], f, finder == f, true, 200.0f);
    };
    // (the hundred and forty-eighth build) the views every page of the workbench lists by, the same
    auto views = [&]
    {
        static const char* const names[] = { "FAVOURITES", "IN MODULE", "IN ARRANGEMENT", "ARCHIVED" };
        for (int f = 6; f <= 9; ++f) pl (names[f - 6], f, finder == f, true, 200.0f);
    };
    // (the number is how many are listed now)
    const String whose = (in >= 0 ? ses.stacks[(size_t) in].name : racked ? String ("THE BIN") : String ("ALL")) + "  " + String (n);
    if (wide)
    {
        pl (whose, 0, in >= 0, ! racked && ! ses.stacks.empty(), 220.0f);
        px += 8; finders(); px += 8;
        findRect = pl (find, 5, findText.isNotEmpty(), true, 200.0f).withWidth (std::max (wFind, 140.0f));
        px = x; py = y + 32;
        views();
    }
    else
    {
        pl (whose, 0, in >= 0, ! racked && ! ses.stacks.empty(), w - wFind - 2);
        px = x + w - wFind;
        findRect = pl (find, 5, findText.isNotEmpty(), true, 200.0f).withX (x + w - std::max (wFind, 140.0f)).withWidth (std::max (wFind, 140.0f));
        px = x; py = y + 32;
        finders();
        px = x; py = y + 64;            // (a narrow third: the views on a line of their own)
        views();
    }
    const float top = py + 32;
    if (n == 0 && ! ses.library.empty() && vis (g, R (x, top + 2, 272, 44)))
    {
        g.setColour (tone (col::black)); g.setFont (fLbl);
        g.drawFittedText (finder >= 2 && found.empty() ? "NOTHING IS PLAYING TO GO BY, OR NO SNAPSHOT HAS A SOUND KEPT: FITS NOW, MORE AND LESS LISTEN TO THE SET."
                                                       : "NONE. PRESS WHAT IS LIT AT THE HEAD OF THE LIST TO SEE MORE.",
                          juce::Rectangle<int> ((int) x + 6, (int) top + 4, 260, 44), juce::Justification::topLeft, 3, 0.9f);
    }
    return top;
}

void Screen::pressFind (int what)
{
    libScroll = 0;
    if (what == 0)
    {
        // whose: the next stack, then every snapshot again
        const int at = inAt() + 1;
        inStack = at < (int) ses.stacks.size() ? ses.stacks[(size_t) at].id : String();
    }
    else if (what >= 1 && what <= 4)
    {
        if (finder == what) { finder = 0; found.clear(); return; }
        finder = what; found.clear();
        // (what is playing is listened to now, and the list stays put until the plate is pressed again)
        if (what == 2) found = ses.fitting (ses.heardNow(), Session::Fit::like, (int) ses.library.size());
        if (what == 3) found = ses.fitting (ses.heardNow(), Session::Fit::more, 12);
        if (what == 4) found = ses.fitting (ses.heardNow(), Session::Fit::less, 12);
    }
    else if (what >= 6 && what <= 9)
    {
        // (the hundred and forty-eighth build) FAVOURITES, IN MODULE, IN ARRANGEMENT, ARCHIVED: pressed again, off
        finder = finder == what ? 0 : what; found.clear(); rackFirst = 0;
    }
    else if (what == 5)
    {
        if (findText.isNotEmpty()) { findText = {}; return; }
        if (! findRect.isEmpty()) beginEdit (findRect, {}, [this] (String t) { findText = t.trim().toUpperCase().substring (0, 16); libScroll = 0; });
    }
}

// =========================================================================================== the rack
// The library is a rack (DECISIONS 602, 603). Along its top, pockets: the bin, which holds every chip, then the things
// of the shelf chosen, each in a pocket of its own. A stack is a pile of chips standing in its pocket: the top chip's
// face, and under it the edge of every chip below, each edge the chip's own colour, so that how tall is how many and
// the edges say which. A kept stack knob is a pile with a knob on its rim, a kept macro knob a cap on its base, a
// module a cartridge (four caps over ten pockets), an arrangement a rail of its parts. A pocket pressed is open: what
// it holds lies out on the bench under the rack as chip cards, and its pocket stands empty, green. Every chip card on
// the bench plays in the headphones when it is pressed, whatever it lies in.
namespace
{
const char* const kShelfName[] = { "STACKS", "KNOBS", "MODULES", "ARRANGEMENTS" };
constexpr float kWellW = 176.0f, kWellH = 120.0f, kWellPitch = 190.0f, kRackY = 80.0f, kRackX = 163.0f, kBenchY = 246.0f;
constexpr int kWellsAcross = 8;
}

int Screen::openKeptAt() const { for (int i = 0; i < (int) ses.keptKnobs.size(); ++i) if (ses.keptKnobs[(size_t) i].id == openKept && openKept.isNotEmpty()) return i; return -1; }
int Screen::openModAt() const  { for (int i = 0; i < (int) ses.modules.size(); ++i) if (ses.modules[(size_t) i].id == openMod && openMod.isNotEmpty()) return i; return -1; }
int Screen::openArrAt() const  { for (int i = 0; i < (int) ses.arrs.size(); ++i) if (ses.arrs[(size_t) i].id == openArr && openArr.isNotEmpty()) return i; return -1; }
int Screen::rackCount() const  { return (int) rackShown().size(); }

std::vector<int> Screen::rackShown() const
{
    // (the hundred and forty-eighth build) what is ARCHIVED is out of the way: its pocket is shown only under ARCHIVED
    const bool away = finder == 9;
    std::vector<int> out;
    auto take = [&] (int n, auto idOf) { for (int i = 0; i < n; ++i) if (ses.isArchived (idOf (i)) == away) out.push_back (i); };
    if (rackShelf == 0) take ((int) ses.stacks.size(), [this] (int i) { return ses.stacks[(size_t) i].id; });
    else if (rackShelf == 1) take ((int) ses.keptKnobs.size(), [this] (int i) { return ses.keptKnobs[(size_t) i].id; });
    else if (rackShelf == 2) take ((int) ses.modules.size(), [this] (int i) { return ses.modules[(size_t) i].id; });
    else take ((int) ses.arrs.size(), [this] (int i) { return ses.arrs[(size_t) i].id; });
    return out;
}

int Screen::rackOpen() const
{
    if (rackShelf == 0) return inAt() >= 0 ? 1 : 0;
    if (rackShelf == 1) return openKeptAt() >= 0 ? 2 : 0;
    if (rackShelf == 2) return openModAt() >= 0 ? 3 : 0;
    return openArrAt() >= 0 ? 4 : 0;
}

void Screen::rackSay (const String& t) { recNote = t; recNoteAt = juce::Time::getMillisecondCounter(); }

Colour Screen::chipColour (juce::int64 id) const
{
    if (const auto* s = ses.findSnap (id); s != nullptr && s->profile.has) return heat (s->profile.bright);
    return Colour (0xff8F8B82);         // (no sound kept with it: no colour to go by)
}

void Screen::well (G& g, R r)
{
    if (lit) { skin.well (g, r); return; }
    g.setColour (col::black); g.fillRect (r);
    g.setColour (col::sea.darker (0.18f)); g.fillRect (r.reduced (1.0f));
}

// A pile as it stands in its pocket. On the flat and the lit screen, seen from the player's side: the top chip's face,
// and under it an edge for each chip. On the 3D stage it is the chips themselves, a plate each, one standing on another
// (the parts' own rule: a plate wholly over an earlier one stands on it), and the face is printed on the top one.
void Screen::drawPile (G& g, R wr, const std::vector<juce::int64>& ids, const String& top, int most)
{
    const int n = std::min ((int) ids.size(), most);
    if (n == 0) return;
    const float fx = wr.getX() + 10.0f, fw = wr.getWidth() - 20.0f;
    const bool solid = lit && (recording || printing);
    String name = top;
    while (name.length() > 3 && std::ceil (tw (fNote, name)) + 12 > fw) name = name.dropLastCharacters (1);
    if (solid)
    {
        const R foot (fx, wr.getBottom() - 14.0f - 38.0f, fw, 38.0f);          // (a chip's own footprint, lying flat)
        for (int i = n - 1; i >= 1; --i) skin.panel (g, foot, chipColour (ids[(size_t) i]));
        skin.panel (g, foot, tone (col::putty));
        g.setColour (chipColour (ids[0])); g.fillRect (R (foot.getX() + 2.0f, foot.getBottom() - 7.0f, foot.getWidth() - 4.0f, 5.0f));       // (its own colour, along its near edge)
        text (g, name, R (foot.getX() + 6.0f, foot.getY() + 2.0f, foot.getWidth() - 12.0f, foot.getHeight() - 10.0f), fNote, col::black, juce::Justification::centredLeft);
        return;
    }
    const float eh = 5.0f, bottom = wr.getBottom() - 9.0f;
    const R face (fx, bottom - eh * (float) n - 26.0f, fw, 26.0f);
    for (int i = 0; i < n; ++i)
    {
        const R e (fx + 1.0f, face.getBottom() - 1.0f + (float) i * eh, fw - 2.0f, eh + 1.0f);
        g.setColour (tone (col::black)); g.fillRect (e);
        g.setColour (chipColour (ids[(size_t) i])); g.fillRect (e.reduced (1.0f));
    }
    card (g, face, false);
    text (g, name, face.reduced (6.0f, 0.0f), fNote, col::black, juce::Justification::centredLeft);
}

// One pocket of the rack, with its name on a plate at its near rim. kind: 0 the bin, 1 a stack, 2 a kept knob, 3 a
// module, 4 an arrangement, 5 a new stack.
void Screen::drawWell (G& g, R r, int kind, int index)
{
    const R wr (r.getX(), r.getY(), r.getWidth(), kWellH);
    wellsAt.push_back ({ r, kind, index });
    hit (r, hWell, kind, index);
    if (! vis (g, r.expanded (8.0f))) return;
    const int open = rackOpen();
    const bool isOpen = (kind == 0 && open == 0) || (kind == 1 && open == 1 && index == inAt()) || (kind == 2 && open == 2 && index == openKeptAt())
                     || (kind == 3 && open == 3 && index == openModAt()) || (kind == 4 && open == 4 && index == openArrAt());
    // (the chip in hand: every stack that holds it shows it)
    juce::int64 hand = handId;
    if (const auto pile = rowAt(); pile.what != 0 && rowSel >= 0) { const auto snaps = ses.pileSnaps (pile); if (rowSel < (int) snaps.size()) hand = snaps[(size_t) rowSel]; }
    const bool holds = kind == 1 && hand != 0 && std::find (ses.stacks[(size_t) index].snaps.begin(), ses.stacks[(size_t) index].snaps.end(), hand) != ses.stacks[(size_t) index].snaps.end();
    const bool inUse = (kind == 3 && index == ses.moduleIndex()) || (kind == 4 && index == ses.arrsIndex());
    String name, count;
    bool macro = false;
    std::vector<juce::int64> ids;
    if (kind == 0)
    {
        // (the bin: every chip that is not archived; under ARCHIVED, those that are)
        const bool away = finder == 9;
        int c = 0;
        for (int i = (int) ses.library.size() - 1; i >= 0; --i)
            if (ses.isArchived (ses.library[(size_t) i].id) == away) { ++c; if (ids.size() < 10) ids.push_back (ses.library[(size_t) i].id); }
        name = away ? "ARCHIVED" : "ALL CHIPS"; count = String (c);
    }
    else if (kind == 1) { const auto& st = ses.stacks[(size_t) index]; name = st.name; count = String ((int) st.snaps.size()); for (auto id : st.snaps) if (ses.findSnap (id) != nullptr) ids.push_back (id); }
    else if (kind == 2)
    {
        const auto& kk = ses.keptKnobs[(size_t) index];
        name = kk.name().isEmpty() ? String ("UNNAMED") : kk.name(); macro = ! kk.stack;
        const MacroKnob kn = ses.knobFrom (kk.knob);
        if (kk.stack) { ids = kn.snaps; count = String ((int) ids.size()); } else count = String (kn.ties());
    }
    else if (kind == 3) { name = ses.modules[(size_t) index].name; count = inUse ? String ("IN") : String(); }
    else if (kind == 4) { name = ses.arrs[(size_t) index].name; int bars = 0; for (auto& pt : ses.arrsParts (index)) bars += pt.bars; count = String (bars); }
    else { name = "NEW STACK"; count = "+"; }
    const Colour frame = isOpen || inUse ? col::green : col::yellow;
    if (kind == 3)
    {
        // a module: a cartridge, four caps over ten pockets
        card (g, wr.reduced (0.0f, 8.0f), false);
        knobCtl = -1;
        const float ks = (wr.getWidth() - 48.0f) / 3.0f, hs = (wr.getWidth() - 48.0f) / 4.0f;
        for (int k = 0; k < 4; ++k) knob (g, wr.getX() + 24.0f + (float) k * ks, wr.getY() + 34.0f, 30, 0.0f, Kind::Knob, 0, col::white);
        for (int k = 0; k < 10; ++k) hollow (g, wr.getX() + 24.0f + (float) (k % 5) * hs, wr.getY() + 68.0f + (float) (k / 5) * 22.0f, 18.0f, false);
    }
    else if (kind == 2 && macro)
    {
        // a macro knob kept: a cap on its base, a pip for every knob it is tied to
        card (g, wr.reduced (28.0f, 8.0f), false);
        knobCtl = -1;
        knob (g, wr.getCentreX(), wr.getY() + 46.0f, 40, 0.0f, Kind::Knob, 0, col::white);
        const int pips = std::min (12, count.getIntValue());
        g.setColour (tone (col::black));
        for (int k = 0; k < pips; ++k) g.fillEllipse (wr.getCentreX() - (float) pips * 4.0f + (float) k * 8.0f + 1.0f, wr.getY() + 84.0f, 5.0f, 5.0f);
    }
    else
    {
        well (g, wr);
        if (isOpen && kind != 0 && ! (recording || printing)) text (g, "OUT ON THE BENCH", wr.reduced (8.0f), fNote, col::black);
        else if (isOpen && kind == 0) drawPile (g, wr, ids, count + " CHIPS");
        else if (kind == 5) text (g, "+", wr, fRead, col::black);
        else if (kind == 4)
        {
            // an arrangement: a rail, its parts as long as their bars
            const auto parts = ses.arrsParts (index);
            int bars = 0; for (auto& pt : parts) bars += std::max (1, pt.bars);
            float px = wr.getX() + 10.0f;
            const float room = wr.getWidth() - 20.0f;
            for (auto& pt : parts)
            {
                const float w = std::max (4.0f, room * (float) std::max (1, pt.bars) / (float) std::max (1, bars));
                const R pr (px, wr.getBottom() - 46.0f, w - 2.0f, 30.0f);
                if (pr.getWidth() >= 12.0f && lit) skin.panel (g, pr, chipColour (pt.snap));
                else { g.setColour (tone (col::black)); g.fillRect (pr); g.setColour (chipColour (pt.snap)); g.fillRect (pr.reduced (1.0f)); }
                px += w;
            }
            if (parts.empty()) text (g, "NO PARTS", wr, fNote, col::black);
        }
        else if (! isOpen) drawPile (g, wr, ids, kind == 0 ? count + " CHIPS" : ids.empty() ? String() : ses.findSnap (ids[0])->name);
        if (kind == 2) { knobCtl = -1; knob (g, wr.getRight() - 22.0f, wr.getY() + 22.0f, 30, 0.0f, Kind::Knob, 0, col::white); }       // (a stack knob kept: the knob in its corner, clear of the lip)
    }
    if (isOpen || holds || inUse) { g.setColour (tone (frame)); g.drawRoundedRectangle (wr.expanded (3.0f), 7.0f, 3.0f); }
    // its name, and how many it holds
    const float py = r.getY() + kWellH + 6.0f;
    const float wc = count.isEmpty() ? 0.0f : std::ceil (tw (fNote, count)) + 12.0f;
    while (name.length() > 3 && std::ceil (tw (fNote, name)) + 12 > r.getWidth() - wc - 2.0f) name = name.dropLastCharacters (1);
    plate (g, r.getX(), py, name, fNote, 6, isOpen ? col::green : col::black, col::lit, 24);
    if (wc > 0.0f) plate (g, r.getRight() - wc, py, count, fNote, 6, col::white, col::black, 24);
}

void Screen::drawChipRack (G& g)
{
    wellsAt.clear();
    // the shelves: what stands in the pockets beside the bin (down the left of the library; in a row over a third of a page)
    const float ww = rp.wide ? kWellW : 130.0f;        // (a third of a page: four narrower pockets)
    const float wx = rp.wide ? rp.x + 140.0f : rp.x, wy = rp.wide ? rp.y : rp.y + 32.0f, pitch = rp.wide ? kWellPitch : (rp.w - ww) / (float) std::max (1, rp.wells - 1);
    for (int k = 0; k < 4; ++k)
    {
        const float kw = (rp.w - 12.0f) / 4.0f;
        const R kr = rp.wide ? R (rp.x, rp.y + (float) k * 30.0f, 128.0f, 26.0f) : R (rp.x + (float) k * (kw + 4.0f), rp.y, kw, 26.0f);
        const bool on = rackShelf == k;
        if (vis (g, kr)) { if (on) window (g, kr, col::black); else window (g, kr, col::white); text (g, kShelfName[k], kr, fNote, on ? col::lit : col::black); }
        hit (kr, hLibTab, k, 0);
    }
    const auto shown = rackShown();
    const int n = (int) shown.size(), slots = rp.wells - 1;
    // (the hundred and fifty-fourth build) the stacks' shelf begins with the empty pocket, NEW STACK, beside the bin: it stays
    // there while the rest go by. "and put new stack at the front."
    const int fixed = rackShelf == 0 ? 1 : 0;
    const int room = std::max (1, slots - fixed);
    rackFirst = juce::jlimit (0, std::max (0, n - room), rackFirst);
    rackArea = R (wx, wy, rp.x + rp.w - wx, kWellH + 30.0f);
    drawWell (g, R (wx, wy, ww, kWellH + 30.0f), 0, 0);
    for (int q = 0; q < slots; ++q)
    {
        const R r (wx + (float) (q + 1) * pitch, wy, ww, kWellH + 30.0f);
        if (q < fixed) { drawWell (g, r, 5, 0); continue; }
        const int i = rackFirst + q - fixed;
        if (i < n) drawWell (g, r, rackShelf + 1, shown[(size_t) i]);
    }
    if (n > room)
    {
        // how far along, and (the hundred and fifty-fourth build) two keys to go along by: not every mouse has a sideways wheel.
        // "I can't scroll sideways with the mouse I use"
        const String says = String (rackFirst + 1) + " TO " + String (std::min (n, rackFirst + room)) + " OF " + String (n);
        const R line = rp.wide ? R (rp.x, rp.y + 122.0f, 128.0f, 30.0f) : R (rp.x, wy + kWellH + 31.0f, rp.w, 15.0f);
        const R prev = rp.wide ? R (rp.x, line.getBottom() + 4.0f, 60.0f, 24.0f) : R (line.getRight() - 128.0f, line.getY(), 60.0f, 15.0f);
        const R next = prev.translated (68.0f, 0.0f);
        if (vis (g, line)) text (g, says, rp.wide ? line : line.withWidth (line.getWidth() - 136.0f), fNote, col::black, juce::Justification::centredLeft);
        const bool canPrev = rackFirst > 0, canNext = rackFirst + room < n;
        for (int k = 0; k < 2; ++k)
        {
            const R kr = k == 0 ? prev : next;
            const bool can = k == 0 ? canPrev : canNext;
            if (vis (g, kr))
            {
                key (g, kr, can ? col::white : col::putty, 2.0f, false);
                text (g, k == 0 ? String (juce::CharPointer_UTF8 ("\xe2\x97\x80")) : String (juce::CharPointer_UTF8 ("\xe2\x96\xb6")), kr, fNote, can ? col::black : col::black.withAlpha (0.35f));
            }
            if (can) hit (kr, hAct, k == 0 ? aRackPrev : aRackNext, 0);
        }
    }
}

// The open thing's keys: plates after its name. One that cannot be pressed now is an empty frame. One that is held (DELETE)
// fills with light from the left while the hand is on it.
void Screen::headKey (G& g, float& x, float& y, int a, const String& t, Colour c, bool can)
{
    const float w = std::ceil (tw (fNote, t)) + 16.0f;
    if (x + w > bp.x + bp.w) { x = bp.x; y += 30.0f; }
    const R r (x, y + 1.0f, w, 24.0f);
    if (vis (g, r))
    {
        if (can)
        {
            const float f = holdFill (a);
            window (g, r, f > 0.0f ? c.darker (0.55f) : c);
            if (f > 0.0f) window (g, r.withWidth (std::max (4.0f, r.getWidth() * f)), col::redLit);
            onGlass (g, t, r, fNote, c, c == col::red || c == col::black ? col::lit : col::black);
        }
        else { g.setColour (tone (col::sea)); g.drawRect (r.reduced (0.5f), 1.0f); textRaw (g, t, r, fNote, tone (col::black).withAlpha (0.45f)); }
    }
    if (can) hit (r, hAct, a, 0);
    x += w + 4.0f;
}

float Screen::openHead (G& g, float top, const String& name, const String& says)
{
    const int open = rackOpen();
    float x = bp.x, y = top;
    String nm = name;
    while (nm.length() > 3 && std::ceil (tw (fLegend, nm)) + 16.0f > bp.w * 0.5f) nm = nm.dropLastCharacters (1);
    const float wn = plate (g, x, y, nm, fLegend, 8, col::green, col::lit, 26);
    openNameRect = R (x, y, std::max (wn, 180.0f), 26);
    nameAt (open == 1 ? 3 : open == 2 ? 4 : open == 3 ? 5 : 6, 0, -1, open == 1 ? inStack : open == 2 ? openKept : open == 3 ? openMod : openArr, openNameRect);
    x += wn + 10.0f;
    // (its row is out on the bench here: what the hand does in it, first)
    if (const auto pile = rowAt(); pile.what == 1 || pile.what == 2) { rowKeys (g, x, y, pile, (int) ses.pileSnaps (pile).size()); x += 10.0f; }
    // (a macro knob kept by itself, its ties out on the bench: the one pressed there is taken out)
    else if (tiesAt().what == 2) { headKey (g, x, y, aRowOut, "TAKE OUT", col::white, tieSel >= 0); x += 10.0f; }
    if (open == 1)
    {
        const int os = inAt();
        const int n = (int) ses.stacks[(size_t) os].snaps.size();
        headKey (g, x, y, aOpenLoad, "ON A KNOB", col::white, n > 0);
        headKey (g, x, y, aOpenCopy, "SAVE COPY", col::white);
        // (the hundred and forty-eighth build: only what is archived is deleted; ARCHIVE is the inspector's)
        if (ses.isArchived (inStack)) headKey (g, x, y, aOpenDelete, "DELETE", col::red);
    }
    else if (open >= 2)
    {
        const int at = open == 2 ? openKeptAt() : open == 3 ? openModAt() : openArrAt();
        const bool inUse = (open == 3 && at == ses.moduleIndex()) || (open == 4 && at == ses.arrsIndex());
        if (open != 2) headKey (g, x, y, aOpenNew, "NEW", col::white);
        headKey (g, x, y, aOpenCopy, "SAVE COPY", col::white);
        headKey (g, x, y, aOpenLoad, open == 2 ? "ON A KNOB" : open == 3 ? "INTO THE CHASSIS" : "ONTO THE PAGE", col::yellow, ! inUse);
        const String thing = open == 2 ? openKept : open == 3 ? openMod : openArr;
        if (ses.isArchived (thing)) headKey (g, x, y, aOpenDelete, "DELETE", col::red, open == 2 || (open == 3 && ! inUse) || (open == 4 && ses.arrs.size() > 1));
    }
    // (what it is, in a line, where there is room for one)
    if (says.isNotEmpty() && (bp.w > 800.0f))
    {
        if (bp.x + bp.w - x < 420.0f) { x = bp.x; y += 30.0f; }
        text (g, says, R (x + 6.0f, y, bp.x + bp.w - x - 6.0f, 26), fLbl, col::black, juce::Justification::centredLeft);
    }
    return y + 34.0f;
}

void Screen::rackTidy()
{
    if (inStack.isNotEmpty() && inAt() < 0) inStack = {};
    if (openKept.isNotEmpty() && openKeptAt() < 0) openKept = {};
    if (openMod.isNotEmpty() && openModAt() < 0) { openMod = {}; openModKnob = -1; }
    if (openArr.isNotEmpty() && openArrAt() < 0) openArr = {};
    rackShelf = juce::jlimit (0, 3, rackShelf);
    openNameRect = {};
}

// A stack chip's row of keys: the eleven lanes, R, B, K (the parts of the rig it takes), then, set a little apart, N (its
// notes) and M (its models and samples), in the card's width.
static constexpr float kKeyPitch = 16.0f, kKeyWide = 15.2f, kKeyGap = 4.0f;
static juce::Rectangle<float> stackKeyRect (float x0, float y, int p) { return { x0 + (float) p * kKeyPitch + (p >= kLanes + 3 ? kKeyGap : 0.0f), y, kKeyWide, 24.0f }; }

// A part's key: black with a lit figure while the chip takes the part, an empty frame with a faint figure when it is put
// out. N and M are switches, and out is how they start: out, each is a pale key with its letter plain on it, so that it
// is seen to be there and to be pressable; lit, black as the others.
void Screen::stackKey (G& g, R kr, const char* name, bool lit, bool ownKey)
{
    if (lit) { window (g, kr, col::black); text (g, name, kr, fNote, col::lit); return; }
    if (ownKey)
    {
        g.setColour (tone (col::white)); g.fillRect (kr);
        g.setColour (tone (col::black)); g.drawRect (kr.reduced (0.5f), 1.0f);
        textRaw (g, name, kr, fNote, tone (col::black));
        return;
    }
    g.setColour (tone (col::sea)); g.drawRect (kr.reduced (0.5f), 1.0f);
    textRaw (g, name, kr, fNote, tone (col::black).withAlpha (0.45f));
}
// A chip of the open stack, in its row: its number, its name (green while it is in the headphones), and a key for every
// part of the rig it takes there, N last. Pressed, it is the chip in hand and is heard with those parts; carried along
// the row it is moved, off the row it is taken out of this stack.
void Screen::drawRowCard (G& g, R r, int i, juce::int64 id, juce::uint32 lanes, bool can)
{
    const auto* sn = ses.findSnap (id);
    hit (r, hRowCard, i, 0);
    nameAt (1, id, -1, {}, chipNameRect (r, i + 1));
    const float x0 = r.getX() + 6, y0 = r.getY() + 6;
    const String num (i + 1);
    const float wTag = std::max (30.0f, std::ceil (tw (fLegend, num)) + 8.0f);
    if (vis (g, r))
    {
        const bool heard = sn != nullptr && ses.cueing() == sn->id;
        card (g, r, i == rowSel);
        tag (g, R (x0, y0, wTag, 24), num);
        String name = sn != nullptr ? sn->name : String ("GONE");
        while (name.length() > 3 && x0 + wTag + std::ceil (tw (fLegend, name)) + 16 > r.getRight() - 6) name = name.dropLastCharacters (1);
        plate (g, x0 + wTag, y0, name, fLegend, 8, heard ? col::green : col::white, heard ? col::lit : col::black, 24);
    }
    for (int p = 0; p < kLanes + 5; ++p)
    {
        const R kr = stackKeyRect (x0, y0 + 30, p);
        const int part = scopePartAt (p);
        if (vis (g, kr)) stackKey (g, kr, scopePartName (part).toRawUTF8(), ((lanes >> part) & 1u) != 0, p >= kLanes + 3);
        if (can) hit (kr, hRowKey, i, part);
    }
}

Session::PileAt Screen::rowAt() const
{
    if (page != pLibrary) return {};
    const int open = rackOpen();
    Session::PileAt p;
    if (open == 1) p = { 1, inAt(), -1 };
    else if (open == 2) p = { 2, openKeptAt(), -1 };
    else if (open == 3 && openModKnob >= 0) p = { 3, openModAt(), openModKnob };
    return ses.pileIs (p) ? p : Session::PileAt();
}

Session::PileAt Screen::tiesAt() const
{
    if (page != pLibrary) return {};
    const int open = rackOpen();
    Session::PileAt p;
    if (open == 2) p = { 2, openKeptAt(), -1 };
    else if (open == 3 && openModKnob >= 0) p = { 3, openModAt(), openModKnob };
    return ses.tieIs (p) ? p : Session::PileAt();
}

// What the hand does in the row: the chip in hand in, last; the chip pressed in the row out, earlier, later.
void Screen::rowKeys (G& g, float& x, float& y, const Session::PileAt& p, int n)
{
    const bool can = ses.pileCan (p), inRow = rowSel >= 0, handIn = ses.findSnap (handId) != nullptr;
    headKey (g, x, y, aRowAdd, "ADD", col::yellow, can && handIn);
    headKey (g, x, y, aRowOut, "TAKE OUT", col::white, can && inRow);
    headKey (g, x, y, aRowEarlier, "EARLIER", col::white, can && inRow && rowSel > 0);
    headKey (g, x, y, aRowLater, "LATER", col::white, can && inRow && rowSel + 1 < n);
}

float Screen::drawStackRow (G& g, float top)
{
    const auto p = rowAt();
    const auto snaps = ses.pileSnaps (p);
    const int n = (int) snaps.size(), rowsAll = std::max (1, (n + bp.across - 1) / bp.across), rows = std::min (2, rowsAll);
    rowSel = juce::jlimit (-1, n - 1, rowSel);
    most.row = rowsAll - rows;
    rowScroll = juce::jlimit (0, most.row, rowScroll);
    const bool can = ses.pileCan (p);
    const String count = String (n) + (n == 1 ? " CHIP" : " CHIPS");
    const String how = ! can ? String (". THE WEB LIBRARY'S: IT IS CHANGED THERE.")
                     : n == 0 ? String (". CARRY A CHIP UP HERE FROM THE BIN, OR PRESS ONE THERE AND THEN ADD.")
                              : String (", IN THE ORDER A KNOB TURNS THROUGH THEM. CARRY ONE ALONG THE ROW TO MOVE IT, OFF IT TO TAKE IT OUT.");
    const String lines = rowsAll > rows ? "  ROWS " + String (rowScroll + 1) + " TO " + String (rowScroll + rows) + " OF " + String (rowsAll) + " (THE WHEEL)" : String();
    float y = top;
    if (p.what == 3)
    {
        // a knob of the open module: its pile has a line of its own under the module's knobs (which knob, the row's keys, how many)
        float x = bp.x;
        const String which = "KNOB " + String (p.knob + 1) + ": " + ses.pileName (p);
        x += plate (g, x, y, which, fNote, 8, col::green, col::lit, 26) + 10.0f;
        rowKeys (g, x, y, p, n);
        text (g, count + how + lines, R (x + 6.0f, y, bp.x + bp.w - x - 6.0f, 26), fLbl, col::black, juce::Justification::centredLeft);
        y += 32.0f;
    }
    else
    {
        // its head: its name (green: it is the one out on the bench), its keys, how many
        const String name = ses.pileName (p);
        y = openHead (g, top, name.isEmpty() ? String ("UNNAMED") : name, (p.what == 2 ? "A STACK KNOB, KEPT BY ITSELF: " : "") + count + how + lines) - 2.0f;
    }
    rowArea = R (bp.x, y - 4.0f, bp.w, (float) rows * 74.0f + 2.0f);
    if (vis (g, rowArea)) { g.setColour (tone (col::white).withAlpha (0.16f)); g.fillRoundedRectangle (rowArea.expanded (4.0f, 2.0f), 5.0f); }
    for (int q = 0; q < rows * bp.across; ++q)
    {
        const int i = rowScroll * bp.across + q;
        if (i >= n) break;
        drawRowCard (g, R (bp.x + (float) (q % bp.across) * 282, y + (float) (q / bp.across) * 74, 272, 66), i, snaps[(size_t) i], ses.pileKeysAt (p, i), can);
    }
    return y + (float) rows * 74.0f + 8.0f;
}

// A chip seen in something that is open and is not changed here (a kept knob's pile, a knob of a module, a part of an
// arrangement): its card, with the parts it takes there lit, or a line about it. Pressed, it is heard with those parts.
void Screen::drawSeenCard (G& g, R r, juce::int64 id, int num, juce::uint32 keys, const String& note)
{
    const auto* sn = ses.findSnap (id);
    const int at = sn != nullptr ? ses.indexOf (id) : -1;
    if (at >= 0) { hit (r, hBenchChip, at, (int) (keys & Session::kAllKeys)); nameAt (1, id, -1, {}, chipNameRect (r, num)); }
    if (! vis (g, r)) return;
    const float x0 = r.getX() + 6, y0 = r.getY() + 6;
    const String n (num);
    const float wTag = std::max (30.0f, std::ceil (tw (fLegend, n)) + 8.0f);
    const bool heard = sn != nullptr && ses.cueing() == sn->id;
    card (g, r, sn != nullptr && sn->id == handId);
    tag (g, R (x0, y0, wTag, 24), n);
    String name = sn != nullptr ? sn->name : String ("GONE");
    while (name.length() > 3 && x0 + wTag + std::ceil (tw (fLegend, name)) + 16 > r.getRight() - 6) name = name.dropLastCharacters (1);
    plate (g, x0 + wTag, y0, name, fLegend, 8, heard ? col::green : col::white, heard ? col::lit : col::black, 24);
    if (note.isNotEmpty()) { text (g, note, R (x0, y0 + 30, r.getWidth() - 12, 24), fLbl, col::black, juce::Justification::centredLeft); return; }
    for (int p = 0; p < kLanes + 5; ++p)
    {
        const int part = scopePartAt (p);
        stackKey (g, stackKeyRect (x0, y0 + 30, p), scopePartName (part).toRawUTF8(), ((keys >> part) & 1u) != 0, p >= kLanes + 3);
    }
}

// What a knob holds, laid out from `top`: a stack knob's chips in order, each with the parts it takes; a macro knob's
// ties, each the knob it pushes and how far.
// What a knob holds, on the bench: a stack knob's chips in order, each with the parts it takes; or what a macro knob is
// tied to, and how far it takes each. No more lines than the bench has room for above the strip: a longer one goes by the
// wheel, and says which lines are out.
void Screen::drawKnobHolds (G& g, float top, const MacroKnob& kn, bool stack)
{
    const int ac = bp.across;
    const float lineH = stack ? 74.0f : 32.0f, floor = bp.floor;
    const int n = stack ? (int) kn.snaps.size() : kn.ties(), linesAll = (n + ac - 1) / ac;
    int fit = std::max (1, (int) ((floor - top) / lineH));
    const bool more = linesAll > fit;
    if (more) fit = std::max (1, (int) ((floor - 18.0f - top) / lineH));         // (a line at the foot says which are out)
    most.bench = std::max (0, linesAll - fit);
    benchScroll = juce::jlimit (0, most.bench, benchScroll);
    benchArea = R (bp.x, top, bp.w, floor - top);
    // (a macro knob's ties are changed here, in the library: each is pressed, and its figure dragged)
    const bool can = ! stack && tiesAt().what != 0;
    tieSel = can ? juce::jlimit (-1, n - 1, tieSel) : -1;
    if (n == 0) { text (g, stack ? "NO CHIPS ON IT." : "TIED TO NOTHING.", R (bp.x, top, 240.0f, 24), fLbl, col::black, juce::Justification::centredLeft); return; }
    for (int q = 0; q < fit * ac; ++q)
    {
        const int i = benchScroll * ac + q;
        if (i >= n) break;
        if (stack) { drawSeenCard (g, R (bp.x + (float) (q % ac) * 282, top + (float) (q / ac) * 74, 272, 66), kn.snaps[(size_t) i], i + 1, kn.keysAt ((size_t) i), {}); continue; }
        // (the panel's knobs, then CONFIG's: the hundred and sixty-first build)
        const bool cfgTie = i >= (int) kn.links.size();
        const float amount = cfgTie ? kn.cfg[(size_t) i - kn.links.size()].amount : kn.links[(size_t) i].amount;
        const R r (bp.x + (float) (q % ac) * 282, top + (float) (q / ac) * 32, 272, 26);
        if (can) hit (r, hTie, i, 0);
        if (vis (g, r))
        {
            String where, label; const char* what = nullptr;
            if (! cfgTie) describe (kn.links[(size_t) i].ctl, where, label, what);
            else
            {
                // (the hundred and seventy-eighth build) a CONFIG tie or a step's as a knob's is: the lane by its number and name,
                // then what of it. And a line too long for its tile is drawn narrower, whole, not cut.
                const auto& c = kn.cfg[(size_t) i - kn.links.size()];
                Engine::Target t;
                const bool here = ses.cfgTarget (c, t);
                String name = ses.cfgName (c);
                int l = -1;
                if (c.kind == 0 || c.kind == 1 || c.kind == MacroKnob::kStepVel) for (int q2 = 0; q2 < kLanes; ++q2) if (c.lane == lanes()[(size_t) q2].slug) l = q2;
                if (l >= 0)
                {
                    where = String (laneNumber (l)) + " " + lanes()[(size_t) l].name;
                    if (name.startsWith (lanes()[(size_t) l].name)) name = name.substring ((int) String (lanes()[(size_t) l].name).length()).trim();
                    label = (c.kind == 0 ? "CONFIG " : "") + name;
                }
                else label = "CONFIG " + name;
                if (! here) label << " (WAITING)";
            }
            const bool chosen = can && i == tieSel;
            window (g, r, chosen ? col::green : col::white);
            const String line = (where.isNotEmpty() ? where + "  " : String()) + label;
            const R lineAt = r.reduced (8.0f, 0.0f).withTrimmedRight (52.0f);
            onGlass (g, line, lineAt, fitted (fNote, line, lineAt.getWidth()), chosen ? col::green : col::white, col::black, juce::Justification::centredLeft);
            // (how far the full turn takes it: a figure, light on dark, as every number that is dragged is)
            tag (g, R (r.getRight() - 50.0f, r.getY() + 2.0f, 48.0f, r.getHeight() - 4.0f), (amount >= 0.0f ? "+" : "") + String (juce::roundToInt (amount * 100.0f)));
        }
    }
    if (more && vis (g, R (bp.x, floor - 16.0f, bp.w, 16.0f)))
        text (g, String (benchScroll * ac + 1) + " TO " + String (std::min (n, (benchScroll + fit) * ac)) + " OF " + String (n) + " (THE WHEEL)", R (bp.x, floor - 16.0f, bp.w, 14.0f), fNote, col::black, juce::Justification::centredLeft);
}

void Screen::drawKeptOpen (G& g, float top)
{
    const int at = openKeptAt();
    const auto& kk = ses.keptKnobs[(size_t) at];
    const MacroKnob kn = ses.knobFrom (kk.knob);
    const float y = openHead (g, top, kk.name().isEmpty() ? String ("UNNAMED") : kk.name(),
                              kk.stack ? "A STACK KNOB, KEPT BY ITSELF: ITS CHIPS IN ORDER, EACH WITH THE PARTS IT TAKES. PRESS A CHIP TO HEAR IT."
                                       : tiesAt().what != 0 ? "A MACRO KNOB, KEPT BY ITSELF: THE KNOBS IT IS TIED TO. DRAG A FIGURE UP OR DOWN TO CHANGE HOW FAR IT TAKES THAT KNOB; PRESS A TIE, THEN TAKE OUT, TO UNTIE IT."
                                                              : "A MACRO KNOB, KEPT BY ITSELF: THE KNOBS IT IS TIED TO, AND HOW FAR IT TAKES EACH.");
    drawKnobHolds (g, y, kn, kk.stack);
}

// ===================================================================================== the workbench (the hundred and forty-eighth build)
// LIBRARY (with the module in the chassis on its own bench) and ARRANGE are one workbench: the rack at the right, the same
// on each; under it the INSPECTOR, on whatever was last pressed (a chip, a pocket, a knob's place, a part), with that
// thing's keys; the bench at the left, where what is open is changed; the strip at the foot, whose title says whose bench
// it is, and whose status says what is in play.
Screen::Insp Screen::inspNow() const
{
    Insp in;
    const auto chipNow = ses.findSnap (handId) != nullptr ? handId : ses.findSnap (selSnap) != nullptr ? selSnap : (juce::int64) 0;
    auto partOk = [this] { return selPart >= 0 && selPart < (int) ses.arrangement.size() && ! ses.arrangement[(size_t) selPart].isBreak(); };
    auto thing = [&]
    {
        const int open = rackOpen();
        if (open == 1) { in.kind = 2; in.index = inAt(); in.thing = inStack; }
        else if (open == 2) { in.kind = 3; in.index = openKeptAt(); in.thing = openKept; }
        else if (open == 3) { in.kind = 4; in.index = openModAt(); in.thing = openMod; }
        else if (open == 4) { in.kind = 5; in.index = openArrAt(); in.thing = openArr; }
        return in.kind != 0;
    };
    if (page == pArrange && inspPick == 4 && partOk()) { in.kind = 7; in.index = selPart; in.chip = ses.arrangement[(size_t) selPart].snap; return in; }
    if (inspPick == 1 && chipNow != 0) { in.kind = 1; in.chip = chipNow; return in; }
    if (inspPick == 3 && page == pMacros) { in.kind = 6; in.knob = selKnob; return in; }
    if (inspPick == 2 && thing()) return in;
    // (nothing pressed lately: what the page is on)
    if (page == pMacros) { in.kind = 6; in.knob = selKnob; return in; }
    if (page == pArrange)
    {
        if (partOk()) { in.kind = 7; in.index = selPart; in.chip = ses.arrangement[(size_t) selPart].snap; return in; }
        in.kind = 5; in.index = ses.arrsIndex(); in.thing = ses.arrAtId; return in;
    }
    if (thing()) return in;
    if (chipNow != 0) { in.kind = 1; in.chip = chipNow; }
    return in;
}

int Screen::slotKeys (juce::int64 id, int& slot) const
{
    slot = -1;
    if (page == pMacros && Session::isStack (selKnob))
    {
        const auto& kn = ses.knobs[(size_t) selKnob];
        if (colSel >= 0 && colSel < (int) kn.snaps.size() && kn.snaps[(size_t) colSel] == id) { slot = colSel; return (int) kn.keysAt ((size_t) colSel); }
        return -1;
    }
    if (const auto pile = rowAt(); pile.what != 0 && rowSel >= 0)
    {
        const auto snaps = ses.pileSnaps (pile);
        if (rowSel < (int) snaps.size() && snaps[(size_t) rowSel] == id && ses.pileCan (pile)) { slot = rowSel; return (int) ses.pileKeysAt (pile, rowSel); }
    }
    return -1;
}

void Screen::slotKeysSet (int slot, juce::uint32 keys)
{
    if (page == pMacros) { if (Session::isStack (selKnob)) ses.stackLanes (selKnob, slot, keys); return; }
    if (const auto pile = rowAt(); pile.what != 0) ses.pileKeys (pile, slot, keys);
}

float Screen::benchTitle (G& g, float x, float y, String t)
{
    while (t.length() > 4 && std::ceil (tw (fLegend, t)) + 16.0f > 900.0f) t = t.dropLastCharacters (1);
    return title (g, x, y, t);
}

void Screen::navKeys (G& g, float x0, float ky)
{
    actKey (g, aMain, x0, ky, 64, "MAIN", col::white, 5);
    const bool lib = page == pLibrary || page == pMacros;
    actKey (g, aLibrary, x0 + 66, ky, 64, "LIBRARY", lib ? col::green : col::white, 5, true, lib);
    actKey (g, aArrange, x0 + 132, ky, 64, "ARRANGE", page == pArrange || ses.arrPlaying() ? col::green : col::white, 5, true, page == pArrange);
}

// The status: what is in play, whatever page of the workbench is up. now: the page's own first line (empty: none).
void Screen::drawStatus (G& g, R r, const String& now)
{
    // (a passing note, a moment old, comes first: what a key just did, or why it did not)
    const bool fresh = recNote.isNotEmpty() && juce::Time::getMillisecondCounter() - recNoteAt < recNoteMs();
    stripNote = fresh;
    if (! vis (g, r)) return;
    juce::StringArray lines;
    const String first = fresh ? recNote : now;
    if (first.isNotEmpty()) lines.add (first);
    lines.add ("MODULE " + ses.moduleName() + "   ARRANGEMENT " + ses.arrsName() + (ses.arrPlaying() ? " (PLAYING)" : ""));
    auto bankOn = [this] (int b) { const int t = ses.banks[(size_t) b].target; return t == Session::kMasterTarget ? String ("MASTER") : String (lanes()[(size_t) t].name); };
    const auto* cued = ses.findSnap (ses.cueing());
    lines.add ("LEFT " + bankOn (0) + "   RIGHT " + bankOn (1) + "   PHONES " + (cued != nullptr ? cued->name : String ("NOTHING")));
    String rec = "NOTE REC ";
    if (const int st = eng.recState(); st != Engine::recIdle && eng.recLane() >= 0 && eng.recLane() < kLanes)
        rec << lanes()[(size_t) eng.recLane()].name << (st == Engine::recArmed ? " ARMED" : " TAKING");
    else rec << "OFF";
    if (ses.takePending()) { const auto* t = ses.findSnap (ses.pendingTake.id); rec << "   TAKE " << (t != nullptr ? t->name : String ("?")) << " AT THE BAR"; }
    if (! ses.cueStack.empty()) rec << "   CUE STACK " << String (ses.cueCursor + 1) << " OF " << String ((int) ses.cueStack.size()) << (ses.cueStackName.isNotEmpty() ? " (" + ses.cueStackName + ")" : String());
    lines.add (rec);
    g.setColour (tone (col::black));
    float y = r.getY();
    for (int i = 0; i < lines.size(); ++i)
    {
        const bool top = i == 0 && first.isNotEmpty();
        g.setFont (top ? fLegend : fLbl);
        const float h = top ? 24.0f : 19.0f;
        g.drawFittedText (lines[i], juce::Rectangle<int> ((int) r.getX(), (int) y, (int) r.getWidth(), (int) h), juce::Justification::centredLeft, 1, 0.7f);
        y += h + 1.0f;
        if (y > r.getBottom() - 12.0f) break;
    }
}

// The inspector: whatever was pressed last, its name and what it is, its keys, and what uses it. Its keys act on it alone.
void Screen::drawInspector (G& g, R r)
{
    if (vis (g, r)) panel (g, r, col::putty);
    const auto in = inspNow();
    const float x0 = r.getX() + 8.0f, right = r.getRight() - 8.0f;
    float x = x0, y = r.getY() + 6.0f;
    auto key = [&] (int a, const String& t, Colour c, bool can)
    {
        const float w = std::ceil (tw (fNote, t)) + 16.0f;
        if (x + w > right) { x = x0; y += 28.0f; }
        const R kr (x, y, w, 24.0f);
        if (vis (g, kr))
        {
            if (can)
            {
                const float f = holdFill (a);
                window (g, kr, f > 0.0f ? c.darker (0.55f) : c);
                if (f > 0.0f) window (g, kr.withWidth (std::max (4.0f, kr.getWidth() * f)), col::redLit);
                onGlass (g, t, kr, fNote, c, c == col::red || c == col::black ? col::lit : col::black);
            }
            else { g.setColour (tone (col::sea)); g.drawRect (kr.reduced (0.5f), 1.0f); textRaw (g, t, kr, fNote, tone (col::black).withAlpha (0.45f)); }
        }
        if (can) hit (kr, hAct, a, 0);
        x += w + 4.0f;
    };
    auto head = [&] (const String& kind, String name, int what, juce::int64 chip, int knob, const String& id, Colour ground)
    {
        const float wk = plate (g, x, y, kind, fNote, 6, col::black, col::lit, 24);
        x += wk + 2.0f;
        while (name.length() > 3 && std::ceil (tw (fLegend, name)) + 16.0f > right - x - 120.0f) name = name.dropLastCharacters (1);
        const float wn = plate (g, x, y, name.isEmpty() ? String ("UNNAMED") : name, fLegend, 8, ground, ground == col::green || ground == col::black ? col::lit : col::black, 24);
        if (what != 0) nameAt (what, chip, knob, id, R (x, y, std::max (wn, 150.0f), 24.0f));
        x += wn + 6.0f;
    };
    auto flag = [&] (const String& t, Colour c) { const float w = plate (g, x, y, t, fNote, 6, c, c == col::black || c == col::green ? col::lit : col::black, 24); x += w + 4.0f; };
    auto line = [&] (const String& t, int most = 2)
    {
        if (t.isEmpty()) return;
        g.setColour (tone (col::black)); g.setFont (fLbl);
        const int h = 17 * most;
        g.drawFittedText (t, juce::Rectangle<int> ((int) x0, (int) y, (int) (right - x0), h), juce::Justification::topLeft, most, 0.85f);
        y += (float) h + 4.0f;
    };
    auto newLine = [&] (float by = 30.0f) { x = x0; y += by; };
    auto usedLines = [&] (const juce::StringArray& uses)
    {
        newLine (4.0f);
        const int room = std::max (1, (int) ((r.getBottom() - 6.0f - y) / 16.0f));
        line (uses.isEmpty() ? String ("USED BY: NOTHING.") : "USED BY: " + uses.joinIntoString (".  ") + ".", room);
    };
    if (in.kind == 0)
    {
        head ("INSPECTOR", "NOTHING CHOSEN", 0, 0, -1, {}, col::white);
        newLine();
        line ("PRESS A CHIP, A POCKET OF THE RACK, A KNOB'S PLACE OR A PART: IT IS SHOWN HERE, WITH ITS KEYS AND WHAT USES IT. "
              "A CHIP PRESSED PLAYS IN THE HEADPHONES (OUTPUTS 3 + 4 IN SETUP, OR PHONES LIT). ARCHIVED THINGS ARE LISTED ONLY UNDER ARCHIVED.", 6);
        return;
    }
    if (in.kind == 1 || in.kind == 7)
    {
        const auto* sn = ses.findSnap (in.chip);
        if (sn == nullptr) { head ("CHIP", "GONE", 0, 0, -1, {}, col::white); return; }
        const bool away = ses.isArchived (in.chip), fav = ses.isFav (in.chip), heard = ses.cueing() == in.chip;
        head (in.kind == 7 ? "PART " + String (in.index + 1) : String ("CHIP"), sn->name, 1, in.chip, -1, {}, heard ? col::green : col::white);
        if (fav) flag ("FAVOURITE", col::yellow);
        if (away) flag ("ARCHIVED", col::amber);
        newLine();
        String facts = sn->time.formatted ("%b %d %H:%M").toUpperCase();
        if (in.kind == 7) { const auto& pt = ses.arrangement[(size_t) in.index]; facts << ".  " << pt.bars << (pt.bars == 1 ? " BAR" : " BARS") << " IN THE ARRANGEMENT"; }
        facts << (heard ? ".  IN THE HEADPHONES NOW." : ".  PRESS IT TO HEAR IT IN THE HEADPHONES.");
        line (facts, 1);
        newLine (0.0f);
        key (aRecallCue, "RECALL", col::yellow, true);
        key (aFav, fav ? "FAVOURITE: OFF" : "FAVOURITE", col::white, true);
        if (rackShelf == 0 && ! ses.stacks.empty()) key (aAddTo, "ADD TO", addTo ? col::green : col::white, ses.findSnap (handId) != nullptr);
        key (aInspRename, "RENAME", col::yellow, true);
        key (aArchive, away ? "RESTORE" : "ARCHIVE", col::white, true);
        if (away) key (aDelete, "DELETE", col::red, true);                // (held while something uses it: says what does)
        // (the place it was pressed in: a stop of a pile, a part. Its two policies, in words)
        int slot = -1;
        const int keys = in.kind == 7 ? (ses.arrangement[(size_t) in.index].notes ? (int) Session::kNotesKey : 0) : slotKeys (in.chip, slot);
        if (in.kind == 7 || keys >= 0)
        {
            newLine();
            key (aWordNotes, (keys & (int) Session::kNotesKey) != 0 ? "NOTES: TAKE AT THIS STOP" : "NOTES: KEEP CURRENT", (keys & (int) Session::kNotesKey) != 0 ? col::green : col::white, true);
            if (in.kind != 7) key (aWordBlend, (keys & (int) Session::kBlendKey) != 0 ? "INSTRUMENT: BLEND MODELS AND SAMPLES" : "INSTRUMENT: KEEP CURRENT", (keys & (int) Session::kBlendKey) != 0 ? col::green : col::white, true);
        }
        newLine (30.0f);
        usedLines (ses.usedBy (in.chip));
        return;
    }
    if (in.kind == 6)
    {
        const int k = in.knob;
        const auto& kn = ses.knobs[(size_t) k];
        const bool stack = Session::isStack (k);
        head (placeRole (k) + " / KNOB " + String (k + 1), kn.name, 2, 0, k, {}, col::white);
        newLine();
        const int from = ses.keptFrom (k);
        String facts = stack ? String ((int) kn.snaps.size()) + (kn.snaps.size() == 1 ? " CHIP IN ITS PILE" : " CHIPS IN ITS PILE") : "TIED TO " + String (kn.ties()) + (kn.ties() == 1 ? " KNOB" : " KNOBS");
        facts << ".  " << (from >= 0 ? "PUT HERE FROM THE KNOB KEPT " + ses.keptKnobs[(size_t) from].name() + "." : String ("MADE HERE: NO KNOB KEPT IS ITS SOURCE."));
        line (facts, 2);
        newLine (0.0f);
        if (stack) key (aPrepCue, "PREPARE CUE", col::yellow, ! kn.snaps.empty());
        key (aKeepNew, "SAVE COPY", col::white, ses.knobHolds (k));
        if (from >= 0) key (aKeepUpdate, "UPDATE " + ses.keptKnobs[(size_t) from].name(), col::yellow, ses.knobHolds (k));
        if (stack) key (aKeepPile, "SAVE PILE AS A STACK", col::white, ses.knobHolds (k));
        key (aInspRename, "RENAME", col::yellow, true);
        newLine (30.0f);
        line ("SAVE COPY KEEPS IT AS A NEW KNOB, UNDER A NAME OF ITS OWN" + String (from >= 0 ? "; UPDATE WRITES OVER THE ONE IT CAME FROM." : "."), 2);
        return;
    }
    // a thing of the rack
    const bool away = ses.isArchived (in.thing);
    const auto uses = ses.usedByThing (in.thing);
    if (in.kind == 2)
    {
        const auto& st = ses.stacks[(size_t) in.index];
        head ("STACK", st.name, 3, 0, -1, st.id, col::white);
        if (away) flag ("ARCHIVED", col::amber);
        newLine();
        line (String ((int) st.snaps.size()) + (st.snaps.size() == 1 ? " CHIP" : " CHIPS") + (st.kind == "song" ? ", A SONG OF THE WEB LIBRARY'S" : st.here ? ", MADE HERE" : ", THE WEB LIBRARY'S") + ".", 1);
        newLine (0.0f);
        key (aOpenLoad, "ON A KNOB", col::yellow, ! st.snaps.empty());
        key (aPrepCue, "PREPARE CUE", col::yellow, ! st.snaps.empty());
        key (aOpenCopy, "SAVE COPY", col::white, true);
        key (aInspRename, "RENAME", col::yellow, ses.rackCanChange (in.index));
        key (aArchive, away ? "RESTORE" : "ARCHIVE", col::white, true);
        if (away) key (aOpenDelete, "DELETE", col::red, true);
    }
    else if (in.kind == 3)
    {
        const auto& kk = ses.keptKnobs[(size_t) in.index];
        head (kk.stack ? "STACK KNOB KEPT" : "MACRO KNOB KEPT", kk.name(), 4, 0, -1, kk.id, col::white);
        if (away) flag ("ARCHIVED", col::amber);
        newLine();
        line (ses.keptSays (in.index), 2);
        newLine (0.0f);
        key (aOpenLoad, "ON A KNOB", col::yellow, true);
        if (kk.stack) key (aPrepCue, "PREPARE CUE", col::yellow, true);
        key (aOpenCopy, "SAVE COPY", col::white, true);
        key (aInspRename, "RENAME", col::yellow, true);
        key (aArchive, away ? "RESTORE" : "ARCHIVE", col::white, true);
        if (away) key (aOpenDelete, "DELETE", col::red, true);
    }
    else if (in.kind == 4)
    {
        const auto& m = ses.modules[(size_t) in.index];
        const bool here = in.index == ses.moduleIndex();
        head ("MODULE", m.name, 5, 0, -1, m.id, here ? col::green : col::white);
        if (here) flag ("IN THE CHASSIS", col::green);
        if (away) flag ("ARCHIVED", col::amber);
        newLine();
        line (ses.moduleSays (in.index), 3);
        newLine (0.0f);
        if (here) key (aModBench, "ITS BENCH", col::yellow, true);
        else key (aOpenLoad, "INTO THE CHASSIS", col::yellow, ! away);
        key (aOpenNew, "NEW", col::white, true);
        key (aOpenCopy, "SAVE COPY", col::white, true);
        {
            // (its knob pressed, a stack knob with chips: a CUE STACK from it)
            const MacroKnob kn = openModKnob >= 0 ? ses.knobFrom (ses.moduleKnob (in.index, openModKnob)) : MacroKnob();
            if (openModKnob >= 0 && Session::isStack (openModKnob)) key (aPrepCue, "PREPARE CUE FROM KNOB " + String (openModKnob + 1), col::yellow, ! kn.snaps.empty());
        }
        key (aInspRename, "RENAME", col::yellow, true);
        if (! here) key (aArchive, away ? "RESTORE" : "ARCHIVE", col::white, true);
        if (away) key (aOpenDelete, "DELETE", col::red, true);
    }
    else if (in.kind == 5)
    {
        const bool here = in.index == ses.arrsIndex() || (in.index < 0 && in.thing == ses.arrAtId);
        const int index = in.index >= 0 ? in.index : ses.arrsIndex();
        const String name = index >= 0 ? ses.arrs[(size_t) index].name : ses.arrsName();
        head ("ARRANGEMENT", name, 6, 0, -1, in.thing, here ? col::green : col::white);
        if (here) flag ("ON THE PAGE", col::green);
        if (away) flag ("ARCHIVED", col::amber);
        newLine();
        const auto parts = index >= 0 ? ses.arrsParts (index) : std::vector<Session::PartSeen>();
        int bars = 0; for (auto& pt : parts) bars += pt.bars;
        line (String ((int) parts.size()) + (parts.size() == 1 ? " PART, " : " PARTS, ") + String (bars) + " BARS.", 1);
        newLine (0.0f);
        if (! here) key (aOpenLoad, "ONTO THE PAGE", col::yellow, ! away);
        key (aOpenNew, "NEW", col::white, true);
        key (aOpenCopy, "SAVE COPY", col::white, index >= 0);
        key (aPrepCue, "PREPARE CUE", col::yellow, ! parts.empty());
        key (aInspRename, "RENAME", col::yellow, index >= 0);
        if (! here) key (aArchive, away ? "RESTORE" : "ARCHIVE", col::white, index >= 0);
        if (away) key (aOpenDelete, "DELETE", col::red, true);
    }
    newLine (30.0f);
    usedLines (uses);
}

// (the hundred and forty-eighth build) A module's face, wherever one is open (the module in the chassis on its own bench, a kept
// one in the library): the PBF4's pots, faders and keys as the hardware has them, and beside them LOGICAL CONTROLS, the six
// stack knobs on no hardware. A stack knob is a pocket with its pile in it; a macro knob a cap on its card.
void Screen::drawFaceFrame (G& g)
{
    if (vis (g, R (23.0f, kPotY - 20.0f, 600.0f, 18.0f)))
    {
        text (g, "PBF4: POTS 1 TO 4 (STACK KNOBS 5 TO 8)", R (23.0f, kPotY - 20.0f, 316.0f, 18.0f), fNote, col::black, juce::Justification::centredLeft);
        text (g, "LOGICAL CONTROLS (SCREEN, MOTION)", R (kLogicX, kPotY - 20.0f, 250.0f, 18.0f), fNote, col::black, juce::Justification::centredLeft);
    }
    if (vis (g, R (23.0f, kFaderY - 20.0f, 316.0f, 18.0f)))
        text (g, "PBF4: FADERS 1 TO 4 (MACRO KNOBS 1 TO 4, FOUR EACH)", R (23.0f, kFaderY - 20.0f, 360.0f, 18.0f), fNote, col::black, juce::Justification::centredLeft);
    // its four keys: what they do on every module, shown, not changed here. (The hundred and fifty-first build) tapped, the
    // fader's next macro; held, these, cut as they are let go
    static const char* const keys[] = { "RISER", "IMPACT", "TAPE STOP", "STUTTER" };
    for (int b = 0; b < 4; ++b)
    {
        const R kr (23.0f + (float) b * 80.0f, kPbfKeysY, 76.0f, 24.0f);
        if (vis (g, kr)) { window (g, kr, col::putty); text (g, keys[b], kr, fNote, col::black); }
    }
}

void Screen::drawFacePlace (G& g, int k, const MacroKnob& kn, bool live, bool sel, int kind)
{
    const R r = placeRect (k);
    const bool stack = Session::isStack (k);
    hit (r.withHeight (126.0f), kind, k, 0);
    if (! vis (g, r.withHeight (128.0f).expanded (6.0f))) return;
    const float v = live ? eng.shown (cx::kSnap + k) : 0.0f;
    const Colour light = ! live ? col::white : k == ses.learning ? col::yellow : ! stack ? col::white : ses.stackCue ? col::amber : col::teal;
    knobCtl = -1;
    if (stack)
    {
        well (g, r);
        std::vector<juce::int64> ids;
        for (auto id : kn.snaps) if (ses.findSnap (id) != nullptr) ids.push_back (id);
        if (! ids.empty()) drawPile (g, r, ids, ses.findSnap (ids[0])->name, 6);
        if (live && ses.knobLive (k)) { lastShown[(size_t) (cx::kSnap + k)] = v; knob (g, r.getRight() - 20.0f, r.getY() + 19.0f, 30, v, Kind::Knob, 0, light); }
        else if (live) hollow (g, r.getRight() - 20.0f, r.getY() + 19.0f, 22, true);
        else knob (g, r.getRight() - 20.0f, r.getY() + 19.0f, 30, 0.0f, Kind::Knob, 0, col::white);
    }
    else
    {
        card (g, r.reduced (4.0f, 6.0f), false);
        if (live && ses.knobLive (k)) { lastShown[(size_t) (cx::kSnap + k)] = v; knob (g, r.getCentreX(), r.getY() + 44.0f, 40, v, Kind::Knob, 0, light); }
        else if (live) hollow (g, r.getCentreX(), r.getY() + 44.0f, 40, true);
        else knob (g, r.getCentreX(), r.getY() + 44.0f, 40, 0.0f, Kind::Knob, 0, col::white);
    }
    if (sel) { g.setColour (tone (col::green)); g.drawRoundedRectangle (r.expanded (3.0f), 7.0f, 3.0f); }
    if (! stack && live) drawSlotKeys (g, k, r);
    String nm = String (k + 1) + (kn.name.isNotEmpty() ? " " + kn.name : String());
    while (nm.length() > 2 && std::ceil (tw (fNote, nm)) + 12 > 76.0f) nm = nm.dropLastCharacters (1);
    plate (g, r.getX(), r.getBottom() + 6.0f, nm, fNote, 6, sel ? col::green : col::black, col::lit, 22);
}

// (the hundred and fifty-first build) a macro knob's bank: four keys along the bottom of its place, each its slot's colour
// as the PBF4's fader shows it. The slot up is filled; one that holds a macro is outlined; an empty one faint. A press puts
// that slot up, at once where the knob stands (an empty one: to tie knobs to).
juce::Colour Screen::slotColour (int s)
{
    static const juce::uint32 c[] = { 0xffff3b30, 0xffff6a00, 0xffffd400, 0xff2ee04a };     // (the hundred and fifty-fifth build: red, orange, yellow, green)
    return juce::Colour (c[juce::jlimit (0, 3, s)]);
}

void Screen::drawSlotKeys (G& g, int k, R r)
{
    const float w = 13.0f, gap = 5.0f, x0 = r.getCentreX() - (4.0f * w + 3.0f * gap) * 0.5f, y = r.getY() + 72.0f;
    for (int s = 0; s < Session::kBankSlots; ++s)
    {
        const R key (x0 + (float) s * (w + gap), y, w, 9.0f);
        hit (key.expanded (2.0f), hMacroSlot, k, s);
        const bool up = ses.bankUp[(size_t) k] == s, holds = ses.slotHolds (k, s);
        const auto c = slotColour (s);
        if (up) { g.setColour (c); g.fillRoundedRectangle (key, 3.0f); }
        else { g.setColour (holds ? c : c.withAlpha (0.25f)); g.drawRoundedRectangle (key.reduced (0.75f), 3.0f, holds ? 1.5f : 1.0f); }
    }
}

// A kept module open in the library: its face (the same places the module in the chassis has on its own bench), and under
// it what the pressed knob holds: a stack knob's pile out in a row to change, a macro knob's ties.
float Screen::drawModOpen (G& g, float top)
{
    const int at = openModAt();
    const auto& m = ses.modules[(size_t) at];
    const bool inUse = at == ses.moduleIndex();
    juce::ignoreUnused (top);
    {
        const float wm = plate (g, 23.0f, 78.0f, "MODULE: " + m.name, fLegend, 8, col::green, col::lit, 26);
        openNameRect = R (23.0f, 78.0f, std::max (wm, 180.0f), 26.0f);
        nameAt (5, 0, -1, openMod, openNameRect);
        // (its keys after its name, as every open thing has them: NEW, SAVE COPY, INTO THE CHASSIS; DELETE once archived)
        float x = 23.0f + wm + 10.0f, y = 78.0f;
        headKey (g, x, y, aOpenNew, "NEW", col::white);
        headKey (g, x, y, aOpenCopy, "SAVE COPY", col::white);
        if (inUse) headKey (g, x, y, aModBench, "ITS BENCH", col::yellow);
        else headKey (g, x, y, aOpenLoad, "INTO THE CHASSIS", col::yellow);
        if (ses.isArchived (openMod) && ! inUse) headKey (g, x, y, aOpenDelete, "DELETE", col::red);
        if (vis (g, R (x + 6.0f, 78.0f, 1141.0f - x - 6.0f, 26)))
            text (g, inUse ? String ("IN THE CHASSIS. ITS BENCH IS WHERE ITS KNOBS ARE TURNED AND TAUGHT.") : String ("KEPT: ITS KNOBS AS THEY WERE LEFT. PRESS ONE TO CHANGE WHAT IT HOLDS."),
                  R (x + 6.0f, 78.0f, 1141.0f - x - 6.0f, 26), fLbl, col::black, juce::Justification::centredLeft);
    }
    drawFaceFrame (g);
    MacroKnob shown; bool shownStack = false, has = false;
    for (int k = 0; k < 16; ++k)
    {
        if (Session::isCorner (k)) continue;
        const MacroKnob kn = ses.knobFrom (ses.moduleKnob (at, k));
        if (k == openModKnob) { shown = kn; shownStack = Session::isStack (k); has = true; }
        drawFacePlace (g, k, kn, false, k == openModKnob, hModKnob);
    }
    // MOTION as it is kept with it, in words, where the module in the chassis has its three units
    if (vis (g, R (640.0f, 108.0f, 501.0f, 300.0f)))
    {
        String says ("MOTION, KEPT WITH IT:");
        bool any = false;
        if (m.motion.isObject())
            for (int u = 0; u < cx::kMotUnits; ++u)
            {
                const auto& wave = eng.control (cx::mot (u, 0));
                const float wv = (float) m.motion.getProperty (juce::Identifier (wave.id), wave.def);
                if (wv <= 0.0001f) continue;
                const int target = (int) std::lround ((float) m.motion.getProperty (juce::Identifier (eng.control (cx::mot (u, 2)).id), 0.0) * 15.0f);
                says << "\n" << String (u + 1) << ": ON KNOB " << String (target + 1);
                any = true;
            }
        if (! any) says << " NONE.";
        g.setColour (tone (col::black)); g.setFont (fLbl);
        g.drawFittedText (says, juce::Rectangle<int> (640, 108, 501, 120), juce::Justification::topLeft, 5, 0.9f);
    }
    const float hy = kColHead;
    if (has && rowAt().what != 3)
    {
        if (tiesAt().what == 3)
        {
            float x = bp.x, ly = hy;
            x += plate (g, x, ly, "KNOB " + String (openModKnob + 1) + (shown.name.isNotEmpty() ? ": " + shown.name : String()), fNote, 8, col::green, col::lit, 26) + 10.0f;
            headKey (g, x, ly, aRowOut, "TAKE OUT", col::white, tieSel >= 0);
            const int n = shown.ties();
            text (g, String (n) + (n == 1 ? " TIE" : " TIES") + (n == 0 ? ". LEARN, ON THE MODULE IN THE CHASSIS, TIES IT TO KNOBS." : ". DRAG A FIGURE UP OR DOWN TO CHANGE HOW FAR IT TAKES THAT KNOB; PRESS A TIE, THEN TAKE OUT, TO UNTIE IT."),
                  R (x + 6.0f, ly, bp.x + bp.w - x - 6.0f, 26), fLbl, col::black, juce::Justification::centredLeft);
            drawKnobHolds (g, hy + 34.0f, shown, false);
        }
        else
        {
            text (g, "KNOB " + String (openModKnob + 1) + (shown.name.isNotEmpty() ? ": " + shown.name : String()) + (shownStack ? ". ITS PILE:" : ". WHAT IT IS TIED TO:"),
                  R (bp.x, hy, std::min (900.0f, bp.w), 24), fLbl, col::black, juce::Justification::centredLeft);
            drawKnobHolds (g, hy + 28.0f, shown, shownStack);
        }
    }
    else if (! has && vis (g, R (bp.x, hy, bp.w, 24)))
        text (g, "PRESS A KNOB OF IT.", R (bp.x, hy, 400.0f, 24), fLbl, col::black, juce::Justification::centredLeft);
    return hy;
}

// (the hundred and forty-eighth build) a module in a third of a page (the rack's bench beside the module's own bench and the
// arrangement): its knobs six to a line, the one pressed showing what it holds. Its face is on the library's bench.
float Screen::drawModCompact (G& g, float top)
{
    const int at = openModAt();
    const auto& m = ses.modules[(size_t) at];
    const bool inUse = at == ses.moduleIndex();
    // (in a row across the library; six to a line in a third of a page)
    const float cw = 72.0f, pitch = 78.0f;      // (seven to a line: two lines, the pressed knob's pile under them above the inspector)
    const int perLine = 7;
    const float y = openHead (g, top, m.name, String (inUse ? "THE MODULE IN THE CHASSIS: ITS KNOBS AS THEY STAND. " : "A MODULE KEPT: ITS KNOBS AS THEY WERE LEFT. ") + "PRESS A KNOB TO SEE WHAT IT HOLDS.") + 2.0f;
    int q = 0;
    MacroKnob shown; bool shownStack = false, has = false;
    for (int k = 0; k < 16; ++k)
    {
        if (Session::isCorner (k)) continue;
        const MacroKnob kn = ses.knobFrom (ses.moduleKnob (at, k));
        const R r (bp.x + (float) (q % perLine) * pitch, y + (float) (q / perLine) * 134.0f, cw, 96.0f);
        ++q;
        hit (r.withHeight (124.0f), hModKnob, k, 0);
        if (k == openModKnob) { shown = kn; shownStack = Session::isStack (k); has = true; }
        if (! vis (g, r.withHeight (126.0f).expanded (6.0f))) continue;
        knobCtl = -1;
        if (Session::isStack (k))
        {
            well (g, r);
            std::vector<juce::int64> ids;
            for (auto id : kn.snaps) if (ses.findSnap (id) != nullptr) ids.push_back (id);
            if (! ids.empty()) drawPile (g, r, ids, ses.findSnap (ids[0])->name, 6);
            knob (g, r.getRight() - 22.0f, r.getY() + 22.0f, 30, 0.0f, Kind::Knob, 0, col::white);       // (clear of the pocket's lip)
        }
        else
        {
            card (g, r.reduced (10.0f, 6.0f), false);
            knob (g, r.getCentreX(), r.getCentreY(), 40, 0.0f, Kind::Knob, 0, col::white);
        }
        if (k == openModKnob) { g.setColour (tone (col::green)); g.drawRoundedRectangle (r.expanded (3.0f), 7.0f, 3.0f); }
        String nm = String (k + 1) + (kn.name.isNotEmpty() ? " " + kn.name : String());
        while (nm.length() > 2 && std::ceil (tw (fNote, nm)) + 12 > cw) nm = nm.dropLastCharacters (1);
        plate (g, r.getX(), r.getBottom() + 6.0f, nm, fNote, 6, k == openModKnob ? col::green : col::black, col::lit, 22);
    }
    const float hy = y + (float) ((13 / perLine) + 1) * 134.0f + 2.0f;
    // (in the library a stack knob's pile is out in a row under the knobs, to be changed: the page draws it. Elsewhere, and for
    // a macro knob, what the pressed knob holds is shown)
    if (has && rowAt().what != 3)
    {
        if (tiesAt().what == 3)
        {
            // (in the library a macro knob's ties are changed here: which knob, its key, and how, in a line as a pile has)
            float x = bp.x, ly = hy;
            x += plate (g, x, ly, "KNOB " + String (openModKnob + 1) + (shown.name.isNotEmpty() ? ": " + shown.name : String()), fNote, 8, col::green, col::lit, 26) + 10.0f;
            headKey (g, x, ly, aRowOut, "TAKE OUT", col::white, tieSel >= 0);
            const int n = shown.ties();
            text (g, String (n) + (n == 1 ? " TIE" : " TIES") + (n == 0 ? ". LEARN, IN MACROS, TIES IT TO KNOBS." : ". DRAG A FIGURE UP OR DOWN TO CHANGE HOW FAR IT TAKES THAT KNOB; PRESS A TIE, THEN TAKE OUT, TO UNTIE IT."),
                  R (x + 6.0f, ly, bp.x + bp.w - x - 6.0f, 26), fLbl, col::black, juce::Justification::centredLeft);
            drawKnobHolds (g, hy + 34.0f, shown, false);
        }
        else
        {
            text (g, "KNOB " + String (openModKnob + 1) + (shown.name.isNotEmpty() ? ": " + shown.name : String()) + (shownStack ? ". ITS PILE:" : ". WHAT IT IS TIED TO:"),
                  R (bp.x, hy, std::min (900.0f, bp.w), 24), fLbl, col::black, juce::Justification::centredLeft);
            drawKnobHolds (g, hy + 28.0f, shown, shownStack);
        }
    }
    return hy;
}

void Screen::drawArrOpen (G& g, float top)
{
    const int at = openArrAt();
    const auto& a = ses.arrs[(size_t) at];
    const auto parts = ses.arrsParts (at);
    const bool inUse = at == ses.arrsIndex();
    int bars = 0; for (auto& pt : parts) bars += pt.bars;
    const float y = openHead (g, top, a.name, String (inUse ? "THE ARRANGEMENT ON THE PAGE: " : "AN ARRANGEMENT KEPT: ") + String ((int) parts.size()) + (parts.size() == 1 ? " PART, " : " PARTS, ") + String (bars)
                                               + " BARS, IN ORDER. PRESS A CHIP TO HEAR IT.");
    // (no more lines than the bench has room for above the strip: a longer one goes by the wheel)
    const int ac = bp.across, n = (int) parts.size(), linesAll = (n + ac - 1) / ac;
    const float floor = bp.floor;
    int fit = std::max (1, (int) ((floor - y) / 74.0f));
    const bool more = linesAll > fit;
    if (more) fit = std::max (1, (int) ((floor - 18.0f - y) / 74.0f));
    most.bench = std::max (0, linesAll - fit);
    benchScroll = juce::jlimit (0, most.bench, benchScroll);
    benchArea = R (bp.x, y, bp.w, floor - y);
    for (int q = 0; q < fit * ac; ++q)
    {
        const int i = benchScroll * ac + q;
        if (i >= n) break;
        const auto& pt = parts[(size_t) i];
        drawSeenCard (g, R (bp.x + (float) (q % ac) * 282, y + (float) (q / ac) * 74, 272, 66), pt.snap, i + 1, Session::kAllLanes, String (pt.bars) + (pt.bars == 1 ? " BAR" : " BARS"));
    }
    if (more && vis (g, R (bp.x, floor - 16.0f, bp.w, 16.0f)))
        text (g, String (benchScroll * ac + 1) + " TO " + String (std::min (n, (benchScroll + fit) * ac)) + " OF " + String (n) + " (THE WHEEL)", R (bp.x, floor - 16.0f, bp.w, 14.0f), fNote, col::black, juce::Justification::centredLeft);
    if (parts.empty()) text (g, "NO PARTS IN IT.", R (bp.x, y, 240.0f, 24), fLbl, col::black, juce::Justification::centredLeft);
}

const Screen::WellAt* Screen::wellAt (juce::Point<float> p) const
{
    for (const auto& w : wellsAt) if (w.r.contains (p)) return &w;
    return nullptr;
}

int Screen::rowSlotAt (juce::Point<float> p) const
{
    const auto pile = rowAt();
    if (pile.what == 0 || rowArea.isEmpty() || ! rowArea.expanded (4.0f, 6.0f).contains (p)) return -1;
    const int n = (int) ses.pileSnaps (pile).size();
    const int col = juce::jlimit (0, bp.across, (int) std::floor ((p.x - bp.x + 141.0f) / 282.0f));
    const int row = juce::jlimit (0, 1, (int) std::floor ((p.y - rowArea.getY()) / 74.0f));
    return juce::jlimit (0, n, (rowScroll + row) * bp.across + col);
}

// A pocket pressed. With ADD TO lit and a stack's pocket: the chip in hand goes into that stack. Otherwise it is open
// (the bin: whatever was open on this shelf is put away).
void Screen::openWell (int kind, int index)
{
    if (addTo && (kind == 1 || kind == 5) && ses.findSnap (handId) != nullptr)
    {
        const String name = ses.findSnap (handId)->name;
        if (kind == 5) index = ses.rackNew();
        if (index >= 0 && index < (int) ses.stacks.size() && ses.rackAdd (index, handId, handParts)) rackSay (name + " IS IN " + ses.stacks[(size_t) index].name);
        else rackSay ("THAT STACK IS THE WEB LIBRARY'S: IT IS CHANGED THERE");
        return;
    }
    addTo = false;
    libScroll = 0; rowSel = -1; rowScroll = 0; benchScroll = 0; tieSel = -1;
    if (kind == 0) { if (rackShelf == 0) inStack = {}; else if (rackShelf == 1) openKept = {}; else if (rackShelf == 2) { openMod = {}; openModKnob = -1; } else openArr = {}; named = {}; }
    else if (kind == 1 && index < (int) ses.stacks.size()) { inStack = ses.stacks[(size_t) index].id; nameIs (3, 0, -1, inStack); }
    else if (kind == 2 && index < (int) ses.keptKnobs.size()) { openKept = ses.keptKnobs[(size_t) index].id; nameIs (4, 0, -1, openKept); }
    else if (kind == 3 && index < (int) ses.modules.size()) { openMod = ses.modules[(size_t) index].id; openModKnob = -1; nameIs (5, 0, -1, openMod); }
    else if (kind == 4 && index < (int) ses.arrs.size()) { openArr = ses.arrs[(size_t) index].id; nameIs (6, 0, -1, openArr); }
    else if (kind == 5)
    {
        const int made = ses.rackNew();
        if (made >= 0) { inStack = ses.stacks[(size_t) made].id; nameIs (3, 0, -1, inStack); rackFirst = 9999; rackSay (ses.stacks[(size_t) made].name + ": A NEW STACK, OUT ON THE BENCH. CARRY CHIPS UP INTO IT FROM THE BIN, OR PRESS ONE AND THEN ADD"); }
    }
}

// What was carried in the library is let go. A chip of the bin: into the open stack's row where it was let go, or
// into the stack whose pocket it is over (a reference: the chip stays in the bin). A chip of the row: to another
// place in the row; onto another stack's pocket, into that stack too; off the row, out of this stack.
void Screen::rackDrop (juce::Point<float> p)
{
    const auto pile = rowAt();
    const int slot = rowSlotAt (p);
    const auto* w = wellAt (p);
    const char* const theirs = "THAT STACK IS THE WEB LIBRARY'S: IT IS CHANGED THERE";
    auto into = [&] (int index, juce::int64 id, juce::uint32 keys)
    {
        const auto* sn = ses.findSnap (id);
        if (sn == nullptr) return;
        if (w->kind == 5) index = ses.rackNew();
        if (index >= 0 && index < (int) ses.stacks.size() && ses.rackAdd (index, id, keys)) rackSay (sn->name + " IS IN " + ses.stacks[(size_t) index].name);
        else rackSay (theirs);
    };
    const bool pocket = w != nullptr && (w->kind == 1 || w->kind == 5);
    if (drag.kind == hCard && drag.a < (int) ses.library.size())
    {
        const auto id = ses.library[(size_t) drag.a].id;
        const auto parts = id == handId ? handParts : Session::kAllLanes;
        if (slot >= 0 && pile.what != 0) { if (! ses.pileInsert (pile, slot, id, parts)) rackSay (ses.pileCan (pile) ? "NO ROOM IN THAT PILE FOR ANOTHER" : theirs); else rowSel = -1; }
        else if (pocket) into (w->index, id, parts);
    }
    else if (drag.kind == hRowCard && pile.what != 0)
    {
        const auto snaps = ses.pileSnaps (pile);
        if (drag.a >= (int) snaps.size()) return;
        const auto id = snaps[(size_t) drag.a];
        const auto keys = ses.pileKeysAt (pile, drag.a);
        const bool itsOwn = pile.what == 1 && w != nullptr && w->kind == 1 && w->index == pile.index;       // (let go on its own pocket: nothing)
        if (! ses.pileCan (pile)) { if (pocket && ! itsOwn) into (w->index, id, keys); else rackSay (theirs); }
        else if (slot >= 0) { const int to = slot > drag.a ? slot - 1 : slot; ses.pileMove (pile, drag.a, to); rowSel = to; }
        else if (pocket) { if (! itsOwn) into (w->index, id, keys); }
        else
        {
            const auto* sn = ses.findSnap (id);
            const String from = ses.pileName (pile);
            ses.pileDrop (pile, drag.a);
            rowSel = -1;
            rackSay ((sn != nullptr ? sn->name : String ("IT")) + " IS OUT OF " + from + ". IT IS STILL IN THE BIN");
        }
    }
}

// The strip's keys for what is open. what: 0 NEW, 1 COPY, 2 put to work, 3 RENAME, 4 DELETE (held).
void Screen::rackOpenDo (int what)
{
    const int open = rackOpen();
    if (open == 1)
    {
        const int os = inAt();
        const String name = ses.stacks[(size_t) os].name;
        if (what == 1) { const int made = ses.rackCopy (os); if (made >= 0) { inStack = ses.stacks[(size_t) made].id; nameIs (3, 0, -1, inStack); rowSel = -1; rackFirst = 9999; rackSay (name + " IS KEPT AGAIN AS " + ses.stacks[(size_t) made].name + ", WHICH IS THE ONE OPEN NOW"); } }
        else if (what == 2)
        {
            const int k = ses.rackOntoFree (os);
            rackSay (k >= 0 ? name + " IS ON KNOB " + String (k + 1) + " (A COPY: THE STACK STAYS IN ITS POCKET)" : ses.freeStackKnob() < 0 ? String ("NO STACK KNOB IS FREE: CLEAR ONE IN MACROS FIRST") : String ("NOTHING IN IT TO PUT ON A KNOB"));
            if (k >= 0 && page == pMacros) { selKnob = k; colSel = -1; colScroll = 0; }        // (the designer: that knob is on the bench)
        }
        else if (what == 3) { if (ses.rackCanChange (os) && ! openNameRect.isEmpty()) beginEdit (openNameRect, name, [this, id = inStack] (String t) { ses.rackRename (ses.rackIndex (id), t); }); }
        else if (what == 4) { ses.stackForget (os); inStack = {}; rowSel = -1; rackSay (name + " IS DELETED. ITS CHIPS ARE STILL IN THE BIN"); }
        return;
    }
    // (a kept knob, a module, an arrangement: as the shelf of the seventieth build did them, for the one that is open)
    int kind = -1, sel = -1;
    if (open == 2)
    {
        const int at = openKeptAt();
        kind = ses.keptKnobs[(size_t) at].stack ? skStackKnobs : skMacroKnobs;
        sel = 0;
        for (int i = 0; i < at; ++i) if (ses.keptKnobs[(size_t) i].stack == ses.keptKnobs[(size_t) at].stack) ++sel;
    }
    else if (open == 3) { kind = skModules; sel = openModAt(); }
    else if (open == 4) { kind = skArrs; sel = openArrAt(); }
    else if (rackShelf == 2 && what == 0) { kind = skModules; sel = ses.moduleIndex(); }
    else if (rackShelf == 3 && what == 0) { kind = skArrs; sel = ses.arrsIndex(); }
    if (kind < 0) return;
    shelfSel[(size_t) kind] = sel;
    shelfNameRect = openNameRect;
    if (what == 4) shelfDelete (kind); else shelfDo (kind, what);
    // (what is open now: the one the key made or put to work; nothing, if it was deleted)
    const int now = shelfSel[(size_t) kind];
    if (kind == skModules) { openMod = what == 4 ? String() : now >= 0 && now < (int) ses.modules.size() ? ses.modules[(size_t) now].id : String(); if (what != 3) openModKnob = -1; }
    else if (kind == skArrs) openArr = what == 4 ? String() : now >= 0 && now < (int) ses.arrs.size() ? ses.arrs[(size_t) now].id : String();
    else if (what == 4) openKept = {};
    // (what NEW or COPY made is the one open, and the one RENAME names)
    if (what == 4) named = {};
    else if (kind == skModules && openMod.isNotEmpty()) nameIs (5, 0, -1, openMod);
    else if (kind == skArrs && openArr.isNotEmpty()) nameIs (6, 0, -1, openArr);
}

void Screen::drawLibrary (G& g)
{
    // (the hundred and forty-eighth build) the workbench: the rack and the inspector in the right third, the bench (what the
    // open pocket holds, to change) in the left two thirds
    rp = RackPlace { 1151.0f, 554.0f, 78.0f, 4, 2, false };
    bp = BenchPlace { 23.0f, 1118.0f, 78.0f, 972.0f, 4 };
    rackTidy();
    benchArea = {};
    const int open = rackOpen();
    const auto pile = rowAt();
    if (pile.what == 0) { rowSel = -1; rowArea = {}; }
    drawChipRack (g);
    int total = 0;
    if (open == 0 || pile.what != 0)
    {
        // a pile that is out (the open stack's, an open stack knob's, the pressed knob's of an open module) is a row to be changed;
        // then the bin under it: every chip
        float head = bp.top;
        if (open == 3) head = drawModOpen (g, bp.top);         // (the module's knobs first: the pressed one's pile is the row under them)
        if (pile.what != 0) head = drawStackRow (g, head);
        const float top = drawFind (g, bp.x, bp.w, head);
        const auto list = listed();
        const int across = bp.across, rows = std::max (1, (int) ((bp.floor + 2.0f - top + 8.0f) / 74.0f));
        total = (int) list.size();
        most.bin = std::max (0, (total - 1) / across - (rows - 1));
        libScroll = juce::jlimit (0, most.bin, libScroll);
        const auto inPile = ses.pileSnaps (pile);
        for (int n = 0; n < across * rows; ++n)
        {
            const int at = libScroll * across + n;
            if (at >= total) break;
            const int i = list[(size_t) at];
            const auto& s = ses.library[(size_t) i];
            const R r (bp.x + (float) (n % across) * 282, top + (float) (n / across) * 74, 272, 66);
            drawSnapCard (g, s, i, r, s.id == selSnap, hCard);
            // (a chip that is in the pile that is out says so, on its card)
            if (pile.what != 0 && s.id != handId && std::find (inPile.begin(), inPile.end(), s.id) != inPile.end() && vis (g, r))
            { g.setColour (tone (col::green)); g.fillRect (R (r.getX() + 8.0f, r.getBottom() - 6.0f, r.getWidth() - 16.0f, 3.0f)); }       // (a green line along its near edge)
            if (ses.isFav (s.id) && vis (g, r)) { g.setColour (tone (col::yellow)); g.fillRect (R (r.getRight() - 10.0f, r.getY() + 4.0f, 6.0f, 6.0f)); }
        }
    }
    else if (open == 2) drawKeptOpen (g, bp.top);
    else if (open == 3) drawModOpen (g, bp.top);
    else drawArrOpen (g, bp.top);
    drawInspector (g, R (1151.0f, 278.0f, 554.0f, 694.0f));

    const R strip (23, 980, 1682, 110);
    panel (g, strip, col::putty);
    const float x0 = strip.getX() + 5, y0 = strip.getY() + 5, ky = y0 + 40;
    const juce::ScopedValueSetter<bool> onOneLine (oneLine, true);      // (no room under these keys for a second line: a legend that ran on went off the plate)
    // (whose bench it is: the shelf and what is open on it)
    static const char* const shelfWord[] = { "STACKS", "KNOBS", "MODULES", "ARRANGEMENTS" };
    String crumb = "LIBRARY / " + String (shelfWord[juce::jlimit (0, 3, rackShelf)]) + " / ";
    if (open == 1) crumb << ses.stacks[(size_t) inAt()].name;
    else if (open == 2) crumb << ses.keptKnobs[(size_t) openKeptAt()].name();
    else if (open == 3) { crumb << ses.modules[(size_t) openModAt()].name; if (openModKnob >= 0) crumb << " / " << placeRole (openModKnob) << " / KNOB " << (openModKnob + 1); }
    else if (open == 4) crumb << ses.arrs[(size_t) openArrAt()].name;
    else crumb << (finder == 9 ? "ARCHIVED" : "ALL CHIPS") << " (" << total << ")";
    const float wTitle = benchTitle (g, x0, y0, crumb);
    navKeys (g, x0, ky);
    actKey (g, aRename, x0 + 220, ky, 64, "RENAME", col::yellow, 5, namedNow().what != 0);
    actKey (g, aPhones, x0 + 302, ky, 64, "PHONES", eng.phones() ? col::green : col::putty, 5, true, eng.phones());
    actKey (g, aNotes, x0 + 368, ky, 64, "NOTES", ses.recallNotes ? col::green : col::putty, 5, true, ses.recallNotes);
    String help;
    {
        const bool handIn = ses.findSnap (handId) != nullptr;
        juce::StringArray in;
        const int nIn = handIn ? ses.stacksHolding (handId, &in) : 0;
        help = addTo ? String ("ADD TO IS LIT: PRESS A STACK'S POCKET AND THE CHIP IN HAND GOES INTO IT. PRESS ADD TO AGAIN TO LEAVE OFF.")
             : open == 1 && rowSel >= 0 ? String ("TAKE OUT TAKES IT OUT OF THIS STACK ONLY: IT STAYS IN THE BIN AND IN EVERY OTHER STACK.")
             : handIn && nIn > 0 ? ses.findSnap (handId)->name + " IS IN " + String (nIn) + (nIn == 1 ? " STACK: " : " STACKS: ") + in.joinIntoString (", ") + ". ITS POCKETS ARE RINGED."
             : open == 1 ? String ("A CHIP CARRIED UP FROM THE BIN GOES INTO THE ROW WHERE IT IS LET GO. THE CHIP STAYS IN THE BIN: THE STACK HOLDS A REFERENCE.")
             : open == 3 ? String ("PRESS A KNOB OF THE MODULE: A STACK KNOB'S PILE IS OUT IN A ROW TO CHANGE; A MACRO KNOB'S TIES.")
             : String ("THE BIN: EVERY CHIP NOT ARCHIVED. PRESS ONE TO HEAR IT; ITS KEYS ARE IN THE INSPECTOR.");
    }
    text (g, help, R (x0 + wTitle + 16.0f, y0, std::max (40.0f, 1250.0f - (wTitle + 16.0f)), 26), fLbl, col::black, juce::Justification::centredLeft);
    drawStatus (g, R (x0 + 1262, y0, 408, 100), ses.saveFault.isNotEmpty() ? ses.saveFault : ses.migrationNote);
    if (online == nullptr) { drawCarry (g); return; }
    // ONLINE: each snapshot goes to the library on the web as it is taken. The lamp: green when the
    // library holds them all, yellow while sending, amber when it waits (no network, or not set up), red when turned away.
    const auto st = online->status().state;
    onlineStamp = online->stamp();
    const Colour lamp = st == Online::State::off ? col::putty : st == Online::State::upToDate ? col::green : st == Online::State::working ? col::yellow
                      : st == Online::State::refused ? col::red : col::amber;
    actKey (g, aOnline, x0 + 450, ky, 64, "ONLINE", lamp, 5, true, st != Online::State::off);
    actKey (g, aOnlineSetup, x0 + 516, ky, 64, "SET UP", col::white, 5);
    // LOAD: what the web library's tray holds, brought here (its stacks, its macros, a song, and the snapshots this library lacks)
    const bool loading = online->loading();
    actKey (g, aFetch, x0 + 582, ky, 64, "WEB LOAD", loading ? col::yellow : col::white, 5, online->setup().complete(), loading);
    const String said = online->loadLine();
    text (g, said.isNotEmpty() ? said : online->line(), R (x0 + 654, ky, 596, 40), fLbl, col::black, juce::Justification::centredLeft);
    drawCarry (g);          // (what is in the hand, over everything)
}

// ------------------------------------------------------------------------------------- POCKETS
// The master's page for who has which part of the spectrum. A strip of what the whole rig is set
// to, then a row for every lane and the two returns: a map of the spectrum, 31 Hz to 16 kHz, with
// the lane's pocket on it, what the lane is playing and what is being taken from it; and the
// pocket's four knobs.
namespace
{
constexpr float kPkTopDb = -24.0f, kPkRangeDb = 60.0f;       // a map's height: a band's level from -84 to -24 dB
}

juce::uint64 Screen::pocketSig (int q) const
{
    // what a row's map shows, to the pixel: a change in this is a reason to draw it again
    juce::uint64 sig = 1469598103934665603ull;
    auto mix = [&sig] (int v) { sig = (sig ^ (juce::uint64) (v & 0xffff)) * 1099511628211ull; };
    for (int b = 0; b < Pockets::kBands; ++b)
    {
        mix ((int) std::lround (juce::jlimit (0.0f, 1.0f, (pkSeen.level[(size_t) q][(size_t) b] - (kPkTopDb - kPkRangeDb)) / kPkRangeDb) * 56.0f));
        mix ((int) std::lround (pkSeen.cut[(size_t) q][(size_t) b] * 56.0f / kPkRangeDb));
    }
    if (q < kLanes) for (int k = 0; k < 3; ++k) mix ((int) std::lround (eng.shown (cx::pk (q, k)) * 2000.0f));
    return sig;
}

void Screen::drawPocketMap (G& g, int q, R mr)
{
    pkMaps[(size_t) q] = mr;
    if (! vis (g, mr)) return;
    keepColour (mr);        // (the outline look: in its own colours)
    if (seen (g, mr)) pkSig[(size_t) q] = pocketSig (q);
    window (g, mr, col::black);
    if (recording) return;                      // (in 3D the pane is a display: what it shows is light, printed on the sheet)
    const R in = mr.reduced (3.0f, 3.0f);
    const float bw = in.getWidth() / (float) Pockets::kBands, bot = in.getBottom(), H = in.getHeight();
    auto xAt = [&] (float band) { return in.getX() + (band + 0.5f) * bw; };
    // the octaves, faintly
    g.setColour (col::lit.withAlpha (0.10f));
    for (int b = 0; b < Pockets::kBands; b += 3) g.fillRect (R (xAt ((float) b) - 0.5f, in.getY(), 1.0f, H));
    if (q < kLanes)
    {
        // the pocket: as tall as it is firmly held
        const float home = eng.shown (cx::pk (q, 0)), width = eng.shown (cx::pk (q, 1)), hold = eng.shown (cx::pk (q, 2));
        juce::Path shape;
        shape.startNewSubPath (in.getX(), bot);
        for (float x = in.getX(); x <= in.getRight() + 0.5f; x += 3.0f)
        {
            const float band = (x - in.getX()) / bw - 0.5f;
            shape.lineTo (x, bot - H * Pockets::claimOf (hold, Pockets::pocketAt (home, width, band)));
        }
        shape.lineTo (in.getRight(), bot);
        shape.closeSubPath();
        g.setColour (col::yellow.withAlpha (0.22f)); g.fillPath (shape);
        g.setColour (col::yellow.withAlpha (0.85f)); g.strokePath (shape, juce::PathStrokeType (1.5f));
        g.setColour (col::yellow); g.fillRect (R (xAt (Pockets::homeBand (home)) - 1.0f, in.getY(), 2.0f, H));       // its HOME
    }
    // what it is playing, band by band, and what is being taken from each
    for (int b = 0; b < Pockets::kBands; ++b)
    {
        const float lev = pkSeen.level[(size_t) q][(size_t) b], cut = pkSeen.cut[(size_t) q][(size_t) b];
        const float h = juce::jlimit (0.0f, 1.0f, (lev - (kPkTopDb - kPkRangeDb)) / kPkRangeDb) * H;
        if (h < 0.5f) continue;
        const float x = in.getX() + (float) b * bw + 3.0f, w = bw - 6.0f;
        const float took = std::min (h, cut * H / kPkRangeDb);
        g.setColour (col::lit.withAlpha (0.80f)); g.fillRect (R (x, bot - h + took, w, h - took));
        if (took >= 0.5f) { g.setColour (col::red); g.fillRect (R (x, bot - h, w, took)); }
    }
}

void Screen::drawPockets (G& g)
{
    // ---- the strip: the rig's four knobs, AUTO and RESET, the way back, and the map's scale
    const R strip (23, 78, 1682, 96);
    const float mapX = 190.0f, mapW = 1232.0f;                 // the maps: 28 bands of 44
    if (vis (g, strip))
    {
        panel (g, strip, col::grey);
        const float x0 = strip.getX() + 5, y0 = strip.getY() + 5;
        title (g, x0, y0, "POCKETS");
        text (g, "WHO HAS WHICH PART", R (x0, y0 + 30, 160, 16), fLbl, col::black, juce::Justification::centredLeft);
        text (g, "OF THE SPECTRUM", R (x0, y0 + 46, 160, 16), fLbl, col::black, juce::Justification::centredLeft);
        // the scale: a mark at every octave
        static const char* const marks[] = { "31", "63", "125", "250", "500", "1K", "2K", "4K", "8K", "16K" };
        const float bw = (mapW - 6.0f) / (float) Pockets::kBands;
        for (int k = 0; k < 10; ++k)
        {
            const float x = mapX + 3.0f + ((float) (k * 3) + 0.5f) * bw;
            text (g, marks[k], R (x - 24, strip.getBottom() - 19, 48, 14), fLbl, col::black);
            g.setColour (tone (col::black)); g.fillRect (R (x - 0.5f, strip.getBottom() - 5, 1.0f, 4.0f));
        }
        text (g, "HZ", R (mapX + mapW + 2, strip.getBottom() - 19, 30, 14), fLbl, col::black, juce::Justification::centredLeft);
        // what AUTO or RESET just did; else how to use the page
        const R words (mapX + 480, y0 + 2, 1025, 54);
        if (pkNote.isNotEmpty()) plate (g, words.getX(), y0 + 12, pkNote, fNote, 6, col::white, col::black);
        else
        {
            text (g, "EACH LANE'S POCKET (YELLOW) IS ITS OWN PART OF THE SPECTRUM. THERE THE OTHERS GIVE WAY TO IT, WHILE IT SOUNDS; ELSEWHERE IT GIVES WAY (RED).", R (words.getX(), y0 + 2, words.getWidth(), 16), fLbl, col::black, juce::Justification::centredLeft);
            text (g, "DRAG A POCKET: LEFT AND RIGHT ITS HOME, UP AND DOWN ITS WIDTH. HOLD: WHO WINS WHERE POCKETS MEET. YIELD: THE MOST A LANE GIVES.", R (words.getX(), y0 + 19, words.getWidth(), 16), fLbl, col::black, juce::Justification::centredLeft);
            text (g, "NOTHING IS CUT WITH AMOUNT AT NOUGHT. THE RETURNS HAVE NO POCKET: THEY GIVE WAY TO EVERY LANE.", R (words.getX(), y0 + 36, words.getWidth(), 16), fLbl, col::black, juce::Justification::centredLeft);
        }
    }
    {
        const float x0 = strip.getX() + 5, y0 = strip.getY() + 5;
        for (int k = 0; k < kPkGlobals; ++k) control (g, cx::kPkG + k, mapX + (float) k * 66, y0 + 2, 64, col::lit, 40, 16.0f);
        actKey (g, aPkAuto, mapX + 286, y0 + 2, 54, "AUTO", col::yellow, 3);
        actKey (g, aPkReset, mapX + 346, y0 + 2, 54, "RESET", col::white, 3);
        actKey (g, aMain, mapX + 406, y0 + 2, 54, "MAIN", col::white, 3);
        juce::ignoreUnused (x0);
    }
    // ---- a row for every lane, then the two returns
    for (int q = 0; q < Pockets::kParts; ++q)
    {
        const R r (23.0f, 180.0f + (float) q * 70.0f, 1682.0f, 66.0f);
        const float x0 = r.getX() + 5, y0 = r.getY() + 5;
        if (vis (g, r))
        {
            panel (g, r, col::putty);
            const bool lane = q < kLanes, active = lane && q == ses.activeLane;
            const String num = lane ? String (q + 1) : String (q == kLanes ? "A" : "B"), name = lane ? String (lanes()[(size_t) q].name) : String (q == kLanes ? "DUB" : "SPACE");
            const R dr (x0, y0, 126, 26);
            window (g, dr, active ? col::lit : col::black);
            textRaw (g, num, R (x0 + 2, y0, 26, 26), fLegend, active ? col::black : col::lit);
            textRaw (g, name, R (x0 + 32, y0, 92, 26), fLegend, active ? col::black : col::lit, juce::Justification::centredLeft);
        }
        // MUTE and SOLO, to hear a lane by itself as POCKETS leaves it (what is not heard covers nothing)
        {
            const int muteCtl = q < kLanes ? cx::lane (q, cx::kMute) : cx::kRetMS + (q - kLanes) * 2, soloCtl = muteCtl + 1;
            const Colour fills[2] = { eng.shown (muteCtl) > 0.5f ? col::amber : col::putty, eng.shown (soloCtl) > 0.5f ? col::green : col::putty };
            for (int k = 0; k < 2; ++k)
            {
                const R kr (x0 + (float) k * 25.0f, y0 + 32, 22, 22);
                const int ctl = k == 0 ? muteCtl : soloCtl;
                if (vis (g, kr))
                {
                    String letter (k == 0 ? "M" : "S");
                    if (int ch = 0, num = 0; info && ccx::addressOf (ctl, ch, num)) letter = String (num);
                    key (g, kr, fills[k], 2.0f, eng.shown (ctl) > 0.5f); textRaw (g, letter, kr, fLbl, inkOn (cap (fills[k]), col::black));
                    if (seen (g, kr)) lastShown[(size_t) ctl] = eng.shown (ctl);
                }
                hit (kr.expanded (1), hToggle, ctl);
            }
        }
        if (q < kLanes)
        {
            // where its pocket is and how wide, in figures
            const R vr (x0 + 54, y0 + 32, 104, 22);
            if (vis (g, vr)) text (g, eng.valueText (cx::pk (q, 0)) + "  " + eng.valueText (cx::pk (q, 1)), vr, fLbl, col::black, juce::Justification::centredLeft);
            if (seen (g, vr)) pkSaid[(size_t) q] = eng.target (cx::pk (q, 0)) + 2.0f * eng.target (cx::pk (q, 1));
        }
        drawPocketMap (g, q, R (mapX, r.getY() + 4, mapW, 58));
        if (q < kLanes)
        {
            hit (R (mapX, r.getY() + 4, mapW, 58), hPocket, q, 0);
            for (int k = 0; k < kPkLane; ++k) control (g, cx::pk (q, k), mapX + mapW + 8 + (float) k * 62, r.getY() + 3, 60, k < 2 ? col::yellow : col::lit, 40, 16.0f);
        }
        else if (vis (g, r))
        {
            text (g, "NO POCKET: IT GIVES WAY TO EVERY LANE,", R (mapX + mapW + 12, r.getY() + 14, 250, 16), fLbl, col::black, juce::Justification::centredLeft);
            text (g, "BY AS MUCH AS RETURNS LETS IT.", R (mapX + mapW + 12, r.getY() + 31, 250, 16), fLbl, col::black, juce::Justification::centredLeft);
        }
    }
}

// ------------------------------------------------------------------------------ macro designer
// The chips the rack lists where it is a third of a page (the bin's, or the open stack's in its order): whose and in what
// order at their head, then their cards. Pressed: in hand, and heard. ADD on a card, or the card carried, puts it into
// what the page is making (the chosen stack knob's pile; the arrangement).
void Screen::drawPickList (G& g, float top)
{
    const float y0 = drawFind (g, bp.x, bp.w, top);
    const auto list = listed();
    const int total = (int) list.size(), across = bp.across, rows = std::max (1, (int) ((bp.floor + 2.0f - y0) / 74.0f));
    most.bin = std::max (0, (total - 1) / across - (rows - 1));
    libScroll = juce::jlimit (0, most.bin, libScroll);
    for (int n = 0; n < rows * across; ++n)
    {
        const int at = libScroll * across + n;
        if (at >= total) break;
        const int i = list[(size_t) at];
        const R cr (bp.x + (float) (n % across) * 282, y0 + (float) (n / across) * 74, 272, 66);
        drawSnapCard (g, ses.library[(size_t) i], i, cr, false, hPick);
        hit (R (cr.getRight() - 6 - 44, cr.getY() + 6, 44, 24), hPickAdd, i, 0);
    }
    if (total == 0 && vis (g, R (bp.x, y0, bp.w, 40)))
        text (g, inAt() >= 0 ? "NOTHING IN THIS STACK YET. PRESS ALL CHIPS, THEN CARRY A CHIP ONTO ITS POCKET." : "NO CHIPS YET: SNAPSHOT, ON THE BAR, TAKES ONE.", R (bp.x, y0, bp.w, 24), fLbl, col::black, juce::Justification::centredLeft);
}

// The rack as a third of a page: under its pockets, what the open one holds.
void Screen::drawRackBench (G& g)
{
    const int open = rackOpen();
    const float top = bp.top;
    rowArea = {}; rowSel = -1; addTo = false; benchArea = {};
    if (open <= 1) drawPickList (g, open == 1 ? openHead (g, top, ses.stacks[(size_t) inAt()].name, {}) : top);
    else if (open == 2) drawKeptOpen (g, top);
    else if (open == 3) drawModCompact (g, top);
    else drawArrOpen (g, top);
}

// The chosen knob, large: its number and name, what it moves, its turn (a macro knob's depth beside it; a stack knob's
// chips in their order), KEEP, and what it moves lane by lane.
void Screen::drawKnobDetail (G& g, R r)
{
    const int k = selKnob;
    const auto& kn = ses.knobs[(size_t) k];
    const bool stack = Session::isStack (k);
    if (vis (g, r)) card (g, r, false);
    const float x0 = r.getX() + 8, y0 = r.getY() + 8;
    const int wide = (int) r.getWidth() - 16;
    const String num (k + 1);
    const float wTag = std::max (30.0f, std::ceil (tw (fLegend, num)) + 8.0f);
    tag (g, R (x0, y0, wTag, 26), num);
    const float wn = plate (g, x0 + wTag, y0, kn.name.isEmpty() ? String ("UNNAMED") : kn.name, fLegend, 8, col::white, col::black);
    nameAt (2, 0, k, {}, R (x0 + wTag, y0, std::max (wn, 150.0f), 26));
    const int scope = (int) ses.knobScope (k).size();
    const String mv = "MOVES " + String (scope);
    const float mvX = r.getRight() - 8 - (std::ceil (tw (fNote, mv)) + 12);
    plate (g, mvX, y0, mv, fNote, 6, col::white, col::black);
    // (a MOTION on it says so, beside that: lit while its wave is running)
    if (const int on = ses.motionOn (k); on != 0)
    {
        String ms ("MOTION");
        for (int u = 0; u < cx::kMotUnits; ++u) if ((on >> u) & 1) ms << " " << String (u + 1);
        plate (g, mvX - 2 - (std::ceil (tw (fNote, ms)) + 12), y0, ms, fNote, 6, col::green, col::black);
    }
    const float ky = y0 + 42;
    if (ses.knobLive (k))
    {
        const float v = eng.shown (cx::kSnap + k);
        lastShown[(size_t) (cx::kSnap + k)] = v;
        knob (g, x0 + 32, ky + 20, 40, v, Kind::Knob, 0, k == ses.learning ? col::yellow : ! stack ? col::white : ses.stackCue ? col::amber : col::teal);
        hit (R (x0 + 8, ky - 2, 48, 44), hSnapKnob, k, 0);
    }
    else hollow (g, x0 + 32, ky + 20, 40, true);
    legend (g, x0 + 32, ky + 43, "TURN");
    String order;
    float kx = x0 + 74;
    if (! stack)
    {
        knob (g, x0 + 98, ky + 20, 40, kn.depth * 0.5f, Kind::Knob, 0, col::lit);
        hit (R (x0 + 74, ky - 2, 48, 44), hDepth, k, 0);
        legend (g, x0 + 98, ky + 43, "DEPTH");
        kx = x0 + 134 + plate (g, x0 + 134, ky + 8, k == Session::kCueKnob ? "PRESS: CUE" : "MACRO KNOB", fNote, 6, col::white, col::black) + 10;
    }
    else
    {
        // (fifteen of them shown; a pile with more says how many more. One that does not take every part of the rig is drawn amber.)
        const int n = (int) kn.snaps.size();
        for (int s = 0; s < 15; ++s)
        {
            const R sr (x0 + 74 + (float) (s % 5) * 37.0f, ky + (float) (s / 5) * 21, 34, 19);
            if (s == 14 && n > 15) { text (g, "+" + String (n - 14), sr, fLbl, col::black); continue; }
            if (s < n)
            {
                const int li = ses.indexOf (kn.snaps[(size_t) s]);
                const bool some = (kn.lanesAt ((size_t) s) & Session::kAllLanes) != Session::kAllLanes;
                window (g, sr, some ? col::amber : col::black);
                text (g, String (li + 1), sr, fLbl, some ? col::black : col::lit);
                hit (sr, hSlot, k, s);
            }
            else { g.setColour (tone (col::sea)); g.drawRect (sr.reduced (0.5f), 1.0f); }
        }
        for (size_t s = 0; s < kn.snaps.size(); ++s)
            if (auto* sn = ses.findSnap (kn.snaps[s])) order << (s > 0 ? "  >  " : "") << sn->name;
        kx = x0 + 74 + 5 * 37.0f + 10;
    }
    // KEEP: the knob as it is, into the knobs kept (a pocket on the rack's KNOBS shelf); a stack knob's pile, as a stack (STACKS)
    {
        auto keep = [&] (float y, int kind, const String& t)
        {
            const R pr (kx, y, std::ceil (tw (fNote, t)) + 16.0f, 24.0f);
            if (vis (g, pr)) { window (g, pr, col::white); text (g, t, pr, fNote, col::black); }
            hit (pr, kind, 0, 0);
        };
        if (ses.knobHolds (k))
        {
            keep (ky - 2, hKeptKeep, "SAVE COPY OF KNOB " + String (k + 1));
            if (stack) keep (ky + 26, hRackKeep, "SAVE ITS PILE AS A STACK");
        }
    }
    g.setColour (tone (col::black)); g.setFont (fLbl);
    // (a knob tied straight to knobs says so; one being taught says that)
    const int tied = kn.ties();
    if (k == ses.learning) order = "BEING TAUGHT: " + String (ses.learnMoves()) + " MOVED. KEEP, OR DROP.";
    else if (! stack && tied > 0) order = "TIED TO " + String (tied) + (tied == 1 ? " THING." : " THINGS.") + (page == pMacros ? " DRAG A FIGURE UP OR DOWN TO CHANGE HOW FAR THE KNOB TAKES IT; X TAKES IT OUT. LEARN ADDS MORE." : "");
    g.drawFittedText (order.isNotEmpty() ? order : stack ? String ("NO CHIPS ON IT. CARRY ONE ONTO ITS PILE FROM THE RACK AT THE RIGHT, OR PRESS A CHIP'S ADD. A WHOLE PILE CARRIED ONTO ITS PLACE PUTS THAT STACK ON IT.") : String ("TIED TO NOTHING. PRESS LEARN."),
                      juce::Rectangle<int> ((int) x0, (int) (ky + 72), wide, 32), juce::Justification::topLeft, 2, 1.0f);
    // what it moves, lane by lane (a knob it is tied to: how far the full turn takes it, in hundredths of that knob's travel)
    String moves;
    int lastLane = -2;
    for (int i : ses.knobScope (k))
    {
        const int ln = i < cx::kRet ? i / cx::kPerLane : -1;
        if (ln != lastLane) { moves << (moves.isEmpty() ? "" : "   ") << (ln >= 0 ? String (lanes()[(size_t) ln].name) : String ("RETURNS")) << ": "; lastLane = ln; }
        else moves << ", ";
        moves << (i >= cx::kPkG && i < cx::kPkG + kPkGlobals ? "POCKETS " : cx::isPk (i) ? "POCKET " : "") << eng.control (i).label << (i >= cx::space (1, 0) && i < cx::space (1, 4) ? " (CONV)" : "");
        for (const auto& l : kn.links)
            if (! stack && l.ctl == i) { const int far = (int) std::lround (l.amount * kn.depth * 100.0f); moves << (far >= 0 ? " +" : " -") << std::abs (far); }
    }
    // (the hundred and sixty-first build) and what it moves in CONFIG
    if (! stack)
        for (const auto& c : kn.cfg)
        {
            const int far = (int) std::lround (c.amount * kn.depth * 100.0f);
            Engine::Target t;
            moves << (moves.isEmpty() ? "" : "   ") << (c.kind == MacroKnob::kStepVel ? "" : "CONFIG ") << ses.cfgName (c) << (far >= 0 ? " +" : " -") << std::abs (far) << (ses.cfgTarget (c, t) ? "" : " (WAITING)");
        }
    const int room = (int) (r.getBottom() - 8 - (ky + 110));
    tieEdArea = {}; tieEdMost = 0;
    if (! stack && k != ses.learning && tied > 0 && page == pMacros)
    {
        // (the hundred and seventy-first build) THE EDITOR: every tie of the chosen macro knob in a row of its own. Its figure
        // (how far the knob's full turn takes it, in hundredths) is dragged up or down; its X takes it out. Wiley, Dec 15:
        // "a hud showing all the parameters that macro affects with the ability to adjust the amounts as well as delete a
        // aprticular parmeter. This would be in addition to the standard learn workflow."
        // (the hundred and seventy-second build) BY MODULE: the ties are under the name of what they belong to, a lane (its
        // knobs, then its CONFIG and inserts, then its steps' velocities in order), the returns, the master, in the rig's
        // order, down one column and then the next. Wiley, Dec 16: "In the editor, can you organize the parameters by module."
        struct Line { int ord = 0, cls = 0, sub = 0, tie = 0; String head, label; };
        std::vector<Line> lines;
        auto laneHead = [] (int l) { return String (laneNumber (l)) + " " + lanes()[(size_t) l].name; };
        for (int i = 0; i < tied; ++i)
        {
            Line ln; ln.tie = i; ln.sub = i;
            if (i < (int) kn.links.size())
            {
                String where, label; const char* what = nullptr;
                describe (kn.links[(size_t) i].ctl, where, label, what);
                ln.head = where.upToFirstOccurrenceOf (",", false, false).trim();
                const String rest = where.contains (",") ? where.fromFirstOccurrenceOf (",", false, false).trim() : String();
                ln.label = (rest.isNotEmpty() ? rest + "  " : String()) + label;
                ln.ord = 200;
                for (int l = 0; l < kLanes; ++l) if (ln.head == laneHead (l)) ln.ord = l;
                if (ln.ord == 200) ln.ord = ln.head.startsWith ("RETURN A") ? 100 : ln.head.startsWith ("RETURN B") ? 101 : ln.head.startsWith ("MASTER") ? 102 : ln.head.isEmpty() ? 104 : 103;
                if (ln.head.isEmpty()) ln.head = "THE RIG";
            }
            else
            {
                const auto& c = kn.cfg[(size_t) i - kn.links.size()];
                Engine::Target t;
                const bool here = ses.cfgTarget (c, t);
                String name = ses.cfgName (c);
                int l = -1;
                if (c.kind == 0 || c.kind == 1 || c.kind == MacroKnob::kStepVel) for (int q = 0; q < kLanes; ++q) if (c.lane == lanes()[(size_t) q].slug) l = q;
                if (l >= 0)
                {
                    ln.ord = l; ln.head = laneHead (l);
                    if (name.startsWith (lanes()[(size_t) l].name)) name = name.substring ((int) String (lanes()[(size_t) l].name).length()).trim();
                    ln.cls = c.kind == MacroKnob::kStepVel ? 3 : c.kind == 1 ? 2 : 1;
                    ln.sub = c.kind == MacroKnob::kStepVel ? c.slot : i;
                    ln.label = (c.kind == 0 ? "CONFIG  " : "") + name;
                }
                else if (c.kind == 2) { ln.ord = 100 + juce::jlimit (0, 1, c.slot); ln.head = c.slot == 0 ? "RETURN A" : "RETURN B"; ln.cls = 1; ln.label = "CONFIG  " + name; }
                else if (c.kind == 3 || c.kind == 4) { ln.ord = 102; ln.head = "MASTER"; ln.cls = 1; ln.label = "CONFIG  " + name; }
                else { ln.ord = 105; ln.head = c.lane.toUpperCase(); ln.cls = 1; ln.label = name; }
                if (! here) ln.label << " (WAITING)";
            }
            lines.push_back (ln);
        }
        std::stable_sort (lines.begin(), lines.end(), [] (const Line& a, const Line& b2) { return a.ord != b2.ord ? a.ord < b2.ord : a.cls != b2.cls ? a.cls < b2.cls : a.sub < b2.sub; });
        const float top = ky + 110.0f, rowH = 28.0f, colW = 364.0f;
        const float across = r.getRight() - 10.0f - x0;       // (the whole bench's width)
        const int cols = std::max (1, (int) ((across + 8.0f) / colW));
        const int fit = std::max (2, (int) (((float) room - 18.0f) / rowH));
        // the lines as they fall: a module's name, then its ties; a name is never the last line of a column
        tieEdOrder.clear(); tieEdHeads.clear();
        std::vector<const Line*> at;
        for (size_t i = 0; i < lines.size(); ++i)
        {
            if (i == 0 || lines[i].head != lines[i - 1].head)
            {
                if ((int) (tieEdOrder.size() % (size_t) fit) == fit - 1) { tieEdOrder.push_back (-2); at.push_back (nullptr); }
                tieEdOrder.push_back (-1); at.push_back (&lines[i]); tieEdHeads.add (lines[i].head);
            }
            tieEdOrder.push_back (lines[i].tie); at.push_back (&lines[i]);
        }
        const int colsAll = ((int) tieEdOrder.size() + fit - 1) / fit;
        const bool more = colsAll > cols;
        tieEdMost = std::max (0, colsAll - cols);
        tieEdScroll = juce::jlimit (0, tieEdMost, tieEdScroll);
        tieEdArea = R (x0, top, across, (float) room);
        int first = -1, last = -1;
        for (int q = 0; q < fit * cols; ++q)
        {
            const int n = tieEdScroll * fit + q;
            if (n >= (int) tieEdOrder.size()) break;
            const int i = tieEdOrder[(size_t) n];
            const R rr (x0 + (float) (q / fit) * colW, top + (float) (q % fit) * rowH, colW - 8.0f, rowH - 4.0f);
            if (i == -2) continue;
            if (i == -1)
            {
                if (vis (g, rr)) tag (g, rr.withTrimmedTop (4.0f).withWidth (std::min (rr.getWidth(), fNote.getStringWidthFloat (at[(size_t) n]->head) * 1.5f + 24.0f)), at[(size_t) n]->head);
                continue;
            }
            if (first < 0) first = n;
            last = n;
            const bool cfgTie = i >= (int) kn.links.size();
            const float amount = cfgTie ? kn.cfg[(size_t) i - kn.links.size()].amount : kn.links[(size_t) i].amount;
            const R fig (rr.getRight() - 80.0f, rr.getY() + 2.0f, 50.0f, rr.getHeight() - 4.0f), out (rr.getRight() - 26.0f, rr.getY() + 2.0f, 24.0f, rr.getHeight() - 4.0f);
            hit (fig, hTieEd, i, 0);
            hit (out, hTieEd, i, 1);
            if (! vis (g, rr)) continue;
            window (g, rr, col::white);
            onGlass (g, at[(size_t) n]->label, rr.reduced (8.0f, 0.0f).withTrimmedRight (84.0f), fitted (fNote, at[(size_t) n]->label, rr.getWidth() - 16.0f - 84.0f), col::white, col::black, juce::Justification::centredLeft);
            tag (g, fig, (amount >= 0.0f ? "+" : "") + String (juce::roundToInt (amount * 100.0f)));
            key (g, out, col::red, 2.0f);
            textRaw (g, "X", out, fNote, inkOn (cap (col::red), col::black));
        }
        if (more && vis (g, R (x0, r.getBottom() - 24.0f, (float) wide, 16.0f)))
            text (g, String (tied) + " TIES, BY MODULE: " + String (tieEdScroll + 1) + " TO " + String (std::min (colsAll, tieEdScroll + cols)) + " OF " + String (colsAll) + " COLUMNS (THE WHEEL)", R (x0, r.getBottom() - 24.0f, (float) wide, 14.0f), fNote, col::black, juce::Justification::centredLeft);
        juce::ignoreUnused (first, last);
    }
    else g.drawFittedText (moves, juce::Rectangle<int> ((int) x0, (int) (ky + 110), wide, room), juce::Justification::topLeft, std::max (2, room / 15), 0.8f);
}

// (the hundred and forty-eighth build) The module in the chassis on its own bench: LIBRARY's editor for the module that plays,
// where MACROS was. Its face as the PBF4 has it (pots, faders, keys) with LOGICAL CONTROLS beside it, every knob turning
// where it stands; MOTION's three units beside the face; under them the chosen knob's bench (a stack knob's pile as a
// column of cards, and the knob itself, large). The right-hand third is the rack, with the inspector under it, as on every
// page of the workbench.
void Screen::drawMacros (G& g)
{
    rp = RackPlace { 1151.0f, 554.0f, 78.0f, 4, 2, false };
    bp = BenchPlace { 1151.0f, 554.0f, 278.0f, 690.0f, 2 };
    rackTidy();
    if (Session::isCorner (selKnob)) selKnob = 0;
    {
        const float wm = plate (g, 23.0f, 78.0f, "MODULE: " + ses.moduleName(), fLegend, 8, col::black, col::lit, 26);
        if (vis (g, R (23.0f + wm + 10.0f, 78.0f, 1118.0f - wm - 10.0f, 26)))
            text (g, "IN THE CHASSIS. PRESS A KNOB'S PLACE TO CHOOSE IT; TURN IT WHERE IT STANDS. A STACK KNOB IS A POCKET: ITS PILE IS WHAT IT TURNS THROUGH.",
                  R (23.0f + wm + 10.0f, 78.0f, 1118.0f - wm - 10.0f, 26), fLbl, col::black, juce::Justification::centredLeft);
    }
    drawFaceFrame (g);
    for (int k = 0; k < 16; ++k)
    {
        if (Session::isCorner (k)) continue;
        const R r = placeRect (k);
        const bool stack = Session::isStack (k), live = ses.knobLive (k);
        drawFacePlace (g, k, ses.knobs[(size_t) k], true, k == selKnob, hKnobCard);
        // (the knob itself turns where it stands)
        if (live) hit (stack ? R (r.getRight() - 37.0f, r.getY() + 2.0f, 34.0f, 34.0f) : R (r.getCentreX() - 24.0f, r.getY() + 22.0f, 48.0f, 44.0f), hSnapKnob, k, 0);
    }
    // ---- MOTION: three waves, each put on a snapshot knob, beside the face whose knobs they swing
    motSig = motionSig();
    for (int u = 0; u < cx::kMotUnits; ++u)
    {
        const float ux = 640.0f, uy = 108.0f + (float) u * 106.0f;
        panel (g, R (ux - 6.0f, uy - 6.0f, 506.0f, 102.0f), col::putty);   // (its own plate: its knobs' legends are printed on it)
        const float w = title (g, ux, uy, "MOTION " + String (u + 1));
        const int target = (int) std::lround (eng.target (cx::mot (u, 2)) * 15.0f);
        const bool waveOn = eng.valueText (cx::mot (u, 0)) != "OFF", on = (ses.motionOn (target) >> u) & 1;
        String says = eng.valueText (cx::mot (u, 0));
        if (waveOn)
        {
            const auto& nm = ses.knobs[(size_t) target].name;
            says << "  " << eng.valueText (cx::mot (u, 1)) << "  " << (nm.isEmpty() ? "KNOB " + String (target + 1) : String (target + 1) + " " + nm) << "  " << eng.valueText (cx::mot (u, 3));
        }
        const float room = 500.0f - w - 4.0f;
        while (says.length() > 4 && std::ceil (tw (fNote, says)) + 12.0f > room) says = says.dropLastCharacters (1);
        plate (g, ux + w + 2, uy, says, fNote, 6, on ? col::green : col::white, col::black);
        for (int k = 0; k < cx::kMotKnobs; ++k) control (g, cx::mot (u, k), ux + (float) k * 62, uy + 34.0f, 60, k == 3 ? col::teal : col::lit, 40, 15.0f);
    }
    // ---- the chosen knob's own bench: a stack knob's pile in a column, and the knob itself
    const bool column = columnShown();
    if (column) drawColumn (g); else colSel = -1;
    drawKnobDetail (g, column ? R (305.0f, kColHead, 836.0f, 520.0f) : R (23.0f, kColHead, 1118.0f, 520.0f));
    // ---- the rack and the inspector: the same as the library's
    drawChipRack (g);
    drawRackBench (g);
    drawInspector (g, R (1151.0f, 700.0f, 554.0f, 272.0f));

    const R strip (23, 980, 1682, 110);
    panel (g, strip, col::putty);
    const float x0 = strip.getX() + 5, y0 = strip.getY() + 5, ky = y0 + 40;
    const juce::ScopedValueSetter<bool> onOneLine (oneLine, true);      // (no room under these keys for a second line: a legend that ran on went off the plate)
    benchTitle (g, x0, y0, "MODULE / " + ses.moduleName() + " (IN THE CHASSIS) / " + placeRole (selKnob) + " / KNOB " + String (selKnob + 1)
                           + (ses.knobs[(size_t) selKnob].name.isNotEmpty() ? " " + ses.knobs[(size_t) selKnob].name : String()));
    navKeys (g, x0, ky);
    actKey (g, aRename, x0 + 220, ky, 64, "RENAME", col::yellow, 5, namedNow().what != 0);
    actKey (g, aClearKnob, x0 + 286, ky, 64, "CLEAR", col::red, 5, ses.knobHolds (selKnob));         // (held: the chosen knob holds nothing)
    // (LEARN is for the four macro knobs: a stack knob holds chips and is tied to nothing)
    if (! Session::isStack (selKnob)) actKey (g, aLearn, x0 + 352, ky, 64, ses.learning == selKnob ? "KEEP" : "LEARN", ses.learning == selKnob ? col::green : col::yellow, 5, true, ses.learning == selKnob);
    // CUE: how the stack knobs are played, as on the module's own panel
    actKey (g, aStackCue, x0 + 418, ky, 64, "CUE", ses.stackCue ? col::amber : col::putty, 5, true, ses.stackCue);
    // PHONES, as in the library: a chip pressed here is heard in the headphones
    actKey (g, aPhones, x0 + 500, ky, 64, "PHONES", eng.phones() ? col::green : col::putty, 5, true, eng.phones());
    drawStatus (g, R (x0 + 1262, y0, 408, 100), {});
    drawCarry (g);          // (what is in the hand, over everything)
}

// ---- carrying a card
int Screen::placeAt (juce::Point<float> p)
{
    for (int k = 0; k < 16; ++k) if (placeRect (k).contains (p)) return k;
    return -1;
}

int Screen::columnPlaceAt (juce::Point<float> p) const
{
    if (! columnShown() || p.x < kColX - 5.0f || p.x > kColX + 277.0f || p.y < kColHead - 4.0f || p.y > 975.0f) return -1;
    const int n = (int) ses.knobs[(size_t) selKnob].snaps.size();
    return juce::jlimit (0, n, colScroll + (int) std::floor ((p.y - kColY + 37.0f) / 74.0f));
}

bool Screen::placeTakes (int k) const
{
    if (k < 0 || k >= 16 || Session::isCorner (k)) return false;
    // (a pocket of the rack: a kept knob goes on a place of its kind; a stack's pile on a stack knob; nothing else is carried there)
    if (drag.kind == hWell) return drag.a == 2 ? drag.b < (int) ses.keptKnobs.size() && ses.keptKnobs[(size_t) drag.b].stack == Session::isStack (k) : drag.a == 1 && Session::isStack (k);
    return Session::isStack (k);        // (a chip goes on a stack knob)
}

void Screen::drawCarry (G& g)
{
    if (! carrying()) return;
    if (page == pLibrary)
    {
        // the library: a chip carried shows where it would go (a bar between two chips of the open row, a ring on a stack's pocket) and its name at the pointer
        const auto pile = rowAt();
        const int os = pile.what == 1 ? pile.index : -1, slot = rowSlotAt (carryAt);
        String name;
        if (drag.kind == hCard && drag.a < (int) ses.library.size()) name = ses.library[(size_t) drag.a].name;
        else if (drag.kind == hRowCard && pile.what != 0) { const auto snaps = ses.pileSnaps (pile); if (drag.a < (int) snaps.size()) if (const auto* sn = ses.findSnap (snaps[(size_t) drag.a])) name = sn->name; }
        if (slot >= 0 && pile.what != 0)
        {
            const int q = slot - rowScroll * bp.across;
            const float bx = bp.x + (float) (q % bp.across) * 282 - 6.0f, by = rowArea.getY() + 4.0f + (float) (q / bp.across) * 74;
            g.setColour (tone (col::yellow)); g.fillRect (R (juce::jlimit (bp.x - 4.0f, bp.x + bp.w + 2.0f, bx), by, 4.0f, 66.0f));
        }
        else if (const auto* w = wellAt (carryAt); w != nullptr && (w->kind == 1 || w->kind == 5) && ! (drag.kind == hRowCard && w->kind == 1 && w->index == os))
        {
            g.setColour (tone (col::yellow)); g.drawRoundedRectangle (R (w->r.getX(), w->r.getY(), w->r.getWidth(), 120.0f).expanded (4.0f), 7.0f, 3.0f);
        }
        const float w = std::ceil (tw (fLegend, name)) + 16;
        plate (g, juce::jlimit (10.0f, kW - w - 10.0f, carryAt.x + 10), std::max (60.0f, carryAt.y - 32), name, fLegend, 8, col::yellow, col::black, 24);
        return;
    }
    if (page == pArrange)
    {
        // the arrangement's page: a chip, or a stack's pile, carried from the rack. Over the arrangement it would be added to it
        // (ringed); a chip over a stack's pocket would go into that stack
        String what;
        const bool chip = drag.kind == hPick && drag.a < (int) ses.library.size(), stackPile = drag.kind == hWell && drag.a == 1 && drag.b < (int) ses.stacks.size();
        if (chip) what = ses.library[(size_t) drag.a].name;
        else if (stackPile) what = ses.stacks[(size_t) drag.b].name + " (" + String ((int) ses.stacks[(size_t) drag.b].snaps.size()) + ")";
        else return;
        if (arrArea().contains (carryAt)) { g.setColour (tone (col::yellow)); g.drawRoundedRectangle (arrArea().reduced (2.0f), 7.0f, 3.0f); }
        else if (const auto* w = wellAt (carryAt); chip && w != nullptr && (w->kind == 1 || w->kind == 5))
        { g.setColour (tone (col::yellow)); g.drawRoundedRectangle (R (w->r.getX(), w->r.getY(), w->r.getWidth(), 120.0f).expanded (4.0f), 7.0f, 3.0f); }
        const float ww = std::ceil (tw (fLegend, what)) + 16;
        plate (g, juce::jlimit (10.0f, kW - ww - 10.0f, carryAt.x + 10), std::max (60.0f, carryAt.y - 32), what, fLegend, 8, col::yellow, col::black, 24);
        return;
    }
    String name;
    const bool pile = drag.kind == hWell && drag.a == 1 && drag.b < (int) ses.stacks.size();
    const bool keptPocket = drag.kind == hWell && drag.a == 2 && drag.b < (int) ses.keptKnobs.size();
    if (drag.kind == hWell && ! pile && ! keptPocket) return;       // (the bin, a module, an arrangement: not carried here)
    if (drag.kind == hPick && drag.a < (int) ses.library.size()) name = ses.library[(size_t) drag.a].name;
    else if (drag.kind == hColCard)
    {
        const auto& snaps = ses.knobs[(size_t) selKnob].snaps;
        if (drag.a < (int) snaps.size()) if (const auto* sn = ses.findSnap (snaps[(size_t) drag.a])) name = sn->name;
    }
    else if (pile) name = ses.stacks[(size_t) drag.b].name + " (" + String ((int) ses.stacks[(size_t) drag.b].snaps.size()) + ")";
    else if (keptPocket) name = ses.keptKnobs[(size_t) drag.b].name();
    // where it would land: a bar between two cards of the column (a pile goes in whole, after what is there), a ring on a
    // place, or (a chip) a ring on a stack's pocket
    const int at = columnPlaceAt (carryAt), pl = placeAt (carryAt);
    if (at >= 0 && ! keptPocket)
    {
        const int n = (int) ses.knobs[(size_t) selKnob].snaps.size();
        const float y = kColY + (float) ((pile ? n : at) - colScroll) * 74 - 6;
        g.setColour (tone (col::yellow)); g.fillRect (R (kColX, juce::jlimit (kColY - 6.0f, 962.0f, y), 272.0f, 4.0f));
    }
    else if (pl >= 0 && placeTakes (pl))
    {
        g.setColour (tone (col::yellow)); g.drawRoundedRectangle (placeRect (pl).expanded (4.0f), 7.0f, 3.0f);
    }
    else if (const auto* w = wellAt (carryAt); w != nullptr && (w->kind == 1 || w->kind == 5) && (drag.kind == hPick || drag.kind == hColCard))
    {
        g.setColour (tone (col::yellow)); g.drawRoundedRectangle (R (w->r.getX(), w->r.getY(), w->r.getWidth(), 120.0f).expanded (4.0f), 7.0f, 3.0f);
    }
    // the thing itself, by its name, at the pointer
    const float w = std::ceil (tw (fLegend, name)) + 16;
    plate (g, juce::jlimit (10.0f, kW - w - 10.0f, carryAt.x + 10), std::max (60.0f, carryAt.y - 32), name, fLegend, 8, col::yellow, col::black, 24);
}

void Screen::putKept (int index, int k)
{
    const String name = index >= 0 && index < (int) ses.keptKnobs.size() ? ses.keptKnobs[(size_t) index].name() : String();
    switch (ses.knobPut (index, k))
    {
        case Session::putDone:    recNote = name + " IS ON KNOB " + String (k + 1); break;
        case Session::putHolds:   recNote = "KNOB " + String (k + 1) + " HOLDS SOMETHING: CLEAR IT FIRST (KEEP IT, IF IT IS WORTH KEEPING)"; break;
        case Session::putNothing: recNote = "NOTHING OF " + name + (index >= 0 && index < (int) ses.keptKnobs.size() && ! ses.keptKnobs[(size_t) index].stack ? " TO PUT: IT IS TIED TO NO KNOB OF THIS RIG" : " IS LEFT HERE: ITS SNAPSHOTS ARE GONE FROM THE LIBRARY"); break;
        default:                  recNote = "A MACRO KNOB GOES ON 1 TO 4, A STACK KNOB ON 5 TO 12, 14 OR 15"; break;
    }
    recNoteAt = juce::Time::getMillisecondCounter();
}

// A snapshot was pressed to be heard, beside the knob. If nothing will be heard, the bar says why: it has no sound kept, or
// the headphones have nowhere to play (no outputs 3 + 4, and PHONES is out).
void Screen::heardSays (juce::int64 id, bool has)
{
    const auto* sn = ses.findSnap (id);
    if (! has) recNote = "NO SOUND WAS KEPT WITH " + (sn != nullptr ? sn->name : String ("IT")) + " (TAKEN WITH THE CLOCK STOPPED, OR ONE OF THE RIG'S OWN): NOTHING TO HEAR";
    else if (! eng.cueIsHeard()) recNote = "IT PLAYS IN THE HEADPHONES, AND THEY HAVE NOWHERE TO PLAY. PRESS PHONES (OR H): THE SET LEFT, THE SNAPSHOT RIGHT. OR TICK OUTPUTS 3 + 4 IN SETUP";
    else return;
    recNoteAt = juce::Time::getMillisecondCounter();
    dirty (R (8, 12, 1712, 52));
}

// What was carried is let go: between two cards of the column, on a place, or nowhere.
void Screen::drop (juce::Point<float> p)
{
    const int at = columnPlaceAt (p), pl = placeAt (p);
    auto say = [this] (const String& t) { recNote = t; recNoteAt = juce::Time::getMillisecondCounter(); };
    // (a chip let go over a stack's pocket in the rack goes into that stack, with its parts: a reference, as in the library)
    auto intoPocket = [&] (juce::int64 id, juce::uint32 keys)
    {
        const auto* w = wellAt (p);
        const auto* sn = ses.findSnap (id);
        if (w == nullptr || sn == nullptr || (w->kind != 1 && w->kind != 5)) return false;
        const int index = w->kind == 5 ? ses.rackNew() : w->index;
        if (index >= 0 && index < (int) ses.stacks.size() && ses.rackAdd (index, id, keys)) say (sn->name + " IS IN " + ses.stacks[(size_t) index].name);
        else say ("THAT STACK IS THE WEB LIBRARY'S: IT IS CHANGED THERE");
        return true;
    };
    if (page == pArrange)
    {
        // the arrangement's page: a chip let go over the arrangement is a part at its end, with the parts lit on its card (over a
        // stack's pocket: into that stack); a stack's pile let go there is a part for each of its chips, in its order, each with
        // the parts it takes in the stack
        const bool over = arrArea().contains (p);
        if (drag.kind == hPick && drag.a < (int) ses.library.size())
        {
            const auto id = ses.library[(size_t) drag.a].id;
            const auto parts = id == handId ? handParts : Session::kAllLanes;
            if (! over) intoPocket (id, parts);
            else if (ses.arrAdd (id, -1, parts)) selPart = (int) ses.arrangement.size() - 1;
            else say ("NO ROOM IN THE ARRANGEMENT FOR ANOTHER PART");
        }
        else if (drag.kind == hWell && drag.a == 1 && drag.b < (int) ses.stacks.size() && over)
        {
            const Stack st = ses.stacks[(size_t) drag.b];
            int added = 0;
            for (size_t i = 0; i < st.snaps.size(); ++i) if (ses.arrAdd (st.snaps[i], -1, st.keysAt (i) & Session::kAllLanes)) ++added;
            if (added > 0) selPart = (int) ses.arrangement.size() - added;
            say (st.snaps.empty() ? "NOTHING IN " + st.name + " TO MAKE PARTS OF"
                 : added == 0 ? String ("NO ROOM IN THE ARRANGEMENT FOR ANOTHER PART")
                 : st.name + ": " + String (added) + (added == 1 ? " PART" : " PARTS") + " AT THE END OF THE ARRANGEMENT, IN ITS ORDER" + (added < (int) st.snaps.size() ? " (NO ROOM FOR THE REST)" : ""));
        }
        return;
    }
    const char* const noRoom = "NO ROOM ON THAT KNOB";
    const char* const macroPlace = "1 TO 4 ARE MACRO KNOBS (LEARN). SNAPSHOTS GO ON A STACK KNOB";
    switch (drag.kind)
    {
        case hPick:
        {
            // a snapshot of the list, with the parts chosen on its card: into the column where it was let go, or onto a place's stack
            if (drag.a >= (int) ses.library.size()) break;
            const auto id = ses.library[(size_t) drag.a].id;
            const auto parts = id == handId ? handParts : Session::kAllLanes;
            if (at >= 0) { if (! ses.stackInsert (selKnob, at, id, parts)) say (noRoom); }
            else if (pl >= 0 && ! Session::isCorner (pl))
            {
                if (! Session::isStack (pl)) say (macroPlace);
                else if (! ses.stackAdd (pl, id, parts)) say (noRoom);
            }
            else intoPocket (id, parts);
            break;
        }
        case hColCard:
        {
            // a card of the column: to another place in it; onto another knob (a copy: the column keeps its own); off it, taken out
            const auto& snaps = ses.knobs[(size_t) selKnob].snaps;
            if (drag.a >= (int) snaps.size()) break;
            const auto id = snaps[(size_t) drag.a];
            const auto parts = ses.knobs[(size_t) selKnob].keysAt ((size_t) drag.a);      // (its keys go with it, N among them)
            if (at >= 0) { const int to = at > drag.a ? at - 1 : at; ses.stackMove (selKnob, drag.a, to); }
            else if (pl >= 0)
            {
                if (Session::isStack (pl) && pl != selKnob && ! ses.stackAdd (pl, id, parts)) say (noRoom);
            }
            else if (intoPocket (id, parts)) {}        // (onto a stack's pocket: into that stack too; the knob keeps its own)
            else { ses.stackDrop (selKnob, drag.a); colSel = -1; }
            break;
        }
        case hWell:
        {
            // a pocket of the rack. A stack's pile: onto a place's stack knob, or onto the chosen knob's column, whole, after
            // what is there (a copy: the stack stays in its pocket). A kept knob: onto a place of its kind.
            if (drag.a == 1 && drag.b < (int) ses.stacks.size())
            {
                const String name = ses.stacks[(size_t) drag.b].name;
                const int to = pl >= 0 && ! Session::isCorner (pl) ? pl : at >= 0 ? selKnob : -1;
                if (to < 0) break;
                if (! Session::isStack (to)) say (macroPlace);
                else if (ses.stacks[(size_t) drag.b].snaps.empty()) say ("NOTHING IN " + name + " TO PUT ON A KNOB");
                else if (! ses.stackOnto (drag.b, to)) say ("NO ROOM ON THAT KNOB FOR ALL OF THEM");
                else { say (name + " IS ON KNOB " + String (to + 1) + " (A COPY: THE STACK STAYS IN ITS POCKET)"); selKnob = to; colSel = -1; }
            }
            else if (drag.a == 2 && pl >= 0 && ! Session::isCorner (pl)) { putKept (drag.b, pl); if (ses.knobHolds (pl)) selKnob = pl; }
            break;
        }
        default: break;
    }
}

// The column: the chosen stack knob's stack as it is, in its order, beside the library it is built from. Each snapshot
// is a card with a key for every part of the rig: the eleven lanes, the returns (R), the drum bus (B), the key (K). Lit, this
// snapshot takes that part; put out, the part stays as it is when the knob comes to this snapshot, is pressed onto it,
// or plays it in the headphones. The card's number takes it off the stack; it is moved by carrying it; the
// card itself plays it in the headphones with the parts it takes. All of it is the session's own: no network is asked.
void Screen::drawColumn (G& g)
{
    const int k = selKnob;
    const auto& kn = ses.knobs[(size_t) k];
    const std::vector<juce::int64>& snaps = kn.snaps;
    auto keysAt = [&] (size_t i) { return kn.keysAt (i); };       // (its parts, and N)
    const int n = (int) snaps.size();
    const float x = kColX;
    // its head: whose stack this is, and how many it holds
    {
        const R hr (x, kColHead, 272, 26);
        const String num (k + 1);
        const float wTag = std::max (30.0f, std::ceil (tw (fLegend, num)) + 8.0f);
        if (vis (g, hr))
        {
            tag (g, R (x, kColHead, wTag, 26), num);
            const String name = kn.name.isEmpty() ? String ("UNNAMED") : kn.name;
            const float wn = plate (g, x + wTag, kColHead, name, fLegend, 8, col::white, col::black);
            const String count = String (n) + (n == 1 ? " CHIP" : " CHIPS");
            if (x + wTag + wn + 4 + std::ceil (tw (fNote, count)) + 12 <= x + 272) plate (g, x + 272 - (std::ceil (tw (fNote, count)) + 12), kColHead + 2.0f, count, fNote, 6, col::white, col::black);
        }
    }
    const int rows = kColRows;
    most.col = std::max (0, n - rows);
    colScroll = juce::jlimit (0, most.col, colScroll);
    colSel = juce::jlimit (-1, n - 1, colSel);
    // its keys: what the hand does in this pile (the same words as in a stack's row in the library)
    {
        float kx = x;
        const bool handIn = ses.findSnap (handId) != nullptr, in = colSel >= 0;
        auto key = [&] (int a, const String& t, Colour c, bool can)
        {
            const R r (kx, kColHead + 33.0f, std::ceil (tw (fNote, t)) + 16.0f, 24.0f);
            if (vis (g, r))
            {
                if (can) { window (g, r, c); onGlass (g, t, r, fNote, c, col::black); }
                else { g.setColour (tone (col::sea)); g.drawRect (r.reduced (0.5f), 1.0f); textRaw (g, t, r, fNote, tone (col::black).withAlpha (0.45f)); }
            }
            if (can) hit (r, hAct, a, 0);
            kx += r.getWidth() + 4.0f;
        };
        key (aRowAdd, "ADD", col::yellow, handIn);
        key (aRowOut, "TAKE OUT", col::white, in);
        key (aRowEarlier, "EARLIER", col::white, in && colSel > 0);
        key (aRowLater, "LATER", col::white, in && colSel + 1 < n);
    }
    if (n == 0 && vis (g, R (x, kColY + 2.0f, 272, 60)))
    {
        g.setColour (tone (col::black)); g.setFont (fLbl);
        g.drawFittedText ("NO CHIPS ON IT. CARRY ONE HERE FROM THE RACK AT THE RIGHT, OR PRESS A CHIP THERE AND THEN ADD, TO BEGIN ITS PILE.", juce::Rectangle<int> ((int) x + 6, (int) kColY + 6, 260, 56), juce::Justification::topLeft, 3, 1.0f);
    }
    for (int row = 0; row < rows; ++row)
    {
        const int i = colScroll + row;
        if (i >= n) break;
        const R r (x, kColY + (float) row * 74, 272, 66);
        const auto* sn = ses.findSnap (snaps[(size_t) i]);
        hit (r, hColCard, i, 0);
        nameAt (1, snaps[(size_t) i], -1, {}, chipNameRect (r, i + 1));
        const float x0 = r.getX() + 6, y0 = r.getY() + 6;
        const String num (i + 1);
        const float wTag = std::max (30.0f, std::ceil (tw (fLegend, num)) + 8.0f);
        const juce::uint32 lanes = keysAt ((size_t) i);
        if (vis (g, r))
        {
            const bool heard = sn != nullptr && ses.cueing() == sn->id;
            card (g, r, heard || i == colSel);
            tag (g, R (x0, y0, wTag, 24), num);
            // (it is moved by carrying it: pressed and taken to between two others; off the column, it is taken out)
            String name = sn != nullptr ? sn->name : String ("GONE");
            while (name.length() > 3 && x0 + wTag + std::ceil (tw (fLegend, name)) + 16 > r.getRight() - 6) name = name.dropLastCharacters (1);
            plate (g, x0 + wTag, y0, name, fLegend, 8, heard ? col::green : col::white, heard ? col::lit : col::black, 24);
        }
        hit (R (x0, y0, wTag, 24), hColOut, i, 0);
        // its keys: black with a lit figure while this snapshot takes the part; an empty frame when the part is put out.
        // The last is N, its notes (as on a part of the arrangement): lit, the knob coming to this snapshot brings them.
        for (int p = 0; p < kLanes + 5; ++p)
        {
            const R kr = stackKeyRect (x0, y0 + 30, p);
            const int part = scopePartAt (p);
            if (vis (g, kr)) stackKey (g, kr, scopePartName (part).toRawUTF8(), ((lanes >> part) & 1u) != 0, p >= kLanes + 3);
            hit (kr, hColKey, i, part);
        }
    }
    if (n > rows && vis (g, R (x, kColY + (float) rows * 74 - 4.0f, 272, 40)))
        text (g, String (colScroll + 1) + " TO " + String (std::min (n, colScroll + rows)) + " OF " + String (n) + " (THE WHEEL, OVER THE COLUMN)", R (x, kColY + (float) rows * 74 - 2.0f, 272, 16), fNote, col::black, juce::Justification::centredLeft);
}

// ------------------------------------------------------------------------------------ the shelf
// The things kept, by kind: stacks, macro knobs, stack knobs, modules, arrangements. One drawing and one set of keys for all
// of them, wherever they are shown.
int Screen::shelfCount (int kind) const
{
    if (kind == skStacks) return (int) ses.stacks.size();
    if (kind == skModules) return (int) ses.modules.size();
    if (kind == skArrs) return (int) ses.arrs.size();
    int n = 0;
    for (auto& k : ses.keptKnobs) n += k.stack == (kind == skStackKnobs) ? 1 : 0;
    return n;
}

int Screen::shelfItem (int kind, int i) const
{
    if (i < 0 || i >= shelfCount (kind)) return -1;
    if (kind != skMacroKnobs && kind != skStackKnobs) return i;
    for (int q = 0, n = 0; q < (int) ses.keptKnobs.size(); ++q)
        if (ses.keptKnobs[(size_t) q].stack == (kind == skStackKnobs)) { if (n == i) return q; ++n; }
    return -1;
}

String Screen::shelfName (int kind, int i) const
{
    const int at = shelfItem (kind, i);
    if (at < 0) return {};
    return kind == skStacks ? ses.stacks[(size_t) at].name : kind == skModules ? ses.modules[(size_t) at].name : kind == skArrs ? ses.arrs[(size_t) at].name : ses.keptKnobs[(size_t) at].name();
}

int Screen::shelfHere (int kind) const { return kind == skModules ? ses.moduleIndex() : kind == skArrs ? ses.arrsIndex() : -1; }

// (a knob is made in the designer and kept from there: none is made or copied on the shelf)
bool Screen::shelfHas (int kind, int key) const { return (kind != skMacroKnobs && kind != skStackKnobs) || key >= 2; }

bool Screen::shelfCan (int kind, int key) const
{
    if (! shelfHas (kind, key)) return false;
    const int n = shelfCount (kind), sel = shelfSel[(size_t) kind], at = shelfItem (kind, sel), here = shelfHere (kind);
    if (key == 0) return true;                                              // NEW
    if (key == 1) return kind == skStacks ? at >= 0 : n > 0;                // COPY: the chosen stack; the module in the chassis; the arrangement on the page
    if (at < 0) return false;
    if (key == 2) return here < 0 || sel != here;                           // LOAD: not the one that is on the bench already
    if (key == 3) return kind != skStacks || ses.rackCanChange (at);        // RENAME: not a song of the web library's
    return kind == skModules ? sel != here : kind == skArrs ? n > 1 : true; // DELETE: not the module in the chassis; not the only arrangement
}

void Screen::shelfDo (int kind, int key)
{
    auto says = [this] (const String& t) { recNote = t; recNoteAt = juce::Time::getMillisecondCounter(); };
    if (! shelfCan (kind, key)) return;
    int& sel = shelfSel[(size_t) kind];
    const int at = shelfItem (kind, sel);
    if (key == 3)
    {
        if (! shelfNameRect.isEmpty())
            beginEdit (shelfNameRect, shelfName (kind, sel), [this, kind, at] (String t)
            {
                if (kind == skStacks) ses.rackRename (at, t); else if (kind == skModules) ses.moduleRename (at, t); else if (kind == skArrs) ses.arrsRename (at, t); else ses.keptRename (at, t);
            });
        return;
    }
    if (kind == skMacroKnobs || kind == skStackKnobs)
    {
        const String nm = shelfName (kind, sel);
        const int k = ses.keptOntoFree (at);
        says (k >= 0 ? nm + " IS ON KNOB " + String (k + 1) : String (kind == skStackKnobs ? "NO STACK KNOB IS FREE FOR IT (OR ITS SNAPSHOTS HAVE GONE): CLEAR ONE IN MACROS FIRST" : "NO MACRO KNOB IS FREE FOR IT (OR IT IS TIED TO NOTHING): CLEAR ONE IN MACROS FIRST"));
    }
    else if (kind == skModules)
    {
        if (key == 0) { sel = ses.moduleNew(); says ("A NEW MODULE, IN THE CHASSIS: " + ses.moduleName()); }
        else if (key == 1) { sel = ses.moduleCopy(); says ("KEPT AGAIN AS " + ses.moduleName() + ": THE CHASSIS HOLDS THE COPY"); }
        else if (ses.moduleLoad (at)) says (ses.moduleName() + " IS IN THE CHASSIS");
    }
    else
    {
        if (key == 0) { const int made = ses.arrsNew(); if (made >= 0) { sel = made; selPart = -1; says ("A NEW ARRANGEMENT, ON THE PAGE: " + ses.arrsName()); } else says ("NOT WHILE IT PRINTS"); }
        else if (key == 1) { sel = ses.arrsCopy(); says ("KEPT AGAIN AS " + ses.arrsName() + ": THE PAGE HOLDS THE COPY"); }
        else if (ses.arrsLoad (at)) { selPart = -1; arrScroll = 0; says (ses.arrsName() + " IS ON THE PAGE" + (page == pArrange ? "" : ": ARRANGE SHOWS IT")); }
        else if (ses.printing()) says ("NOT WHILE IT PRINTS");
    }
}

void Screen::shelfDelete (int kind)
{
    auto says = [this] (const String& t) { recNote = t; recNoteAt = juce::Time::getMillisecondCounter(); };
    int& sel = shelfSel[(size_t) kind];
    const int at = shelfItem (kind, sel);
    if (at < 0 || ! shelfCan (kind, 4)) return;
    const String gone = shelfName (kind, sel);
    bool ok = true;
    if (kind == skModules) ok = ses.moduleRemove (at);
    else if (kind == skArrs) { ok = ses.arrsRemove (at); selPart = -1; }
    else ses.knobForget (at);
    const int n = shelfCount (kind), here = shelfHere (kind);
    sel = n == 0 ? -1 : here >= 0 ? here : juce::jlimit (0, n - 1, sel);
    says (! ok ? (ses.printing() ? String ("NOT WHILE IT PRINTS") : String ("IT COULD NOT BE DELETED")) : gone + " IS DELETED" + (kind == skArrs ? ". ON THE PAGE: " + ses.arrsName() : String()));
}

// The arrangement: snapshots in a line. Along the top, the line itself: each part as long as its
// bars, the way into it a slope. Under it the parts as cards (their bars and their morph are
// dragged); beside them the library to take from; at the foot, PLAY and PRINT.
void Screen::drawArrange (G& g)
{
    const int n = (int) ses.arrangement.size();
    selPart = n == 0 ? -1 : juce::jlimit (-1, n - 1, selPart);
    const int total = std::max (1, ses.arrBars()), playing = ses.arrPart();
    const double tempo = eng.tempo();
    auto hms = [] (double sec) { const auto t = (juce::int64) std::llround (sec); return String (t / 60) + ":" + String (t % 60).paddedLeft ('0', 2); };
    auto fitted = [this] (String t, const juce::Font& f, float room) { while (t.length() > 1 && tw (f, t) > room) t = t.dropLastCharacters (1); return t; };
    arrSig = arrangeSig();
    const R line (23, 78, 1118, 98);
    panel (g, line, col::putty);
    {
        const float x0 = line.getX() + 8, w = line.getWidth() - 16, y0 = line.getY() + 24, h = 46;
        const R glass (x0, y0, w, h);
        window (g, glass, col::black);
        if (n == 0 && vis (g, glass)) text (g, "NOTHING IN IT YET. TAP SNAPSHOTS ON THE RIGHT: EACH BECOMES A PART, AFTER THE ONE THAT IS CHOSEN.", glass, fLbl, col::lit);
        for (int i = 0; i < n; ++i)
        {
            const auto& p = ses.arrangement[(size_t) i];
            if (p.isBreak())
            {
                // (the hundred and seventeenth build) a BREAK: as long as it is, ending on the next part's line (over the end of
                // the part before it, by a quarter, a half or three), dark, its length on it where there is room
                const double endB = (double) (ses.arrBarsBefore (i) + p.bars) * 4.0, startB = std::max (0.0, endB - (double) p.breakQ);
                const float bx = x0 + w * (float) (startB / ((double) total * 4.0)), bw = std::max (3.0f, w * (float) ((endB - startB) / ((double) total * 4.0)));
                const R br (bx, y0, bw, h);
                hit (br, hArrPart, i, 0);
                if (! vis (g, R (bx, line.getY(), bw, line.getHeight()))) continue;
                g.setColour (i == playing ? col::green.darker (0.6f) : i == selPart ? col::yellow.darker (0.4f) : Colour (0xff2B2A28));
                g.fillRect (br.reduced (0.0f, 3.0f));
                g.setColour (Colour (0xffB9B4AA)); g.drawRect (br.reduced (0.0f, 3.0f), 1.0f);
                if (bw > 40.0f) text (g, fitted ("BREAK", fLbl, bw - 6.0f), br, fLbl, col::lit);
                continue;
            }
            const float bx = x0 + w * (float) ses.arrBarsBefore (i) / (float) total, bw = w * (float) p.bars / (float) total;
            const R br (bx, y0, bw, h);
            hit (br, hArrPart, i, 0);
            if (! vis (g, R (bx, line.getY(), bw, line.getHeight()))) continue;
            // the way into it: a slope as long as its morph, then level (the first part has no way in: it is simply there)
            const float mw = i == 0 ? 0.0f : bw * (float) (ses.arrMorphBars (i) / (double) p.bars);
            juce::Path way;
            way.startNewSubPath (bx + 1.0f, y0 + h - 3.0f); way.lineTo (bx + 1.0f + std::max (0.0f, mw - 2.0f), y0 + 7.0f); way.lineTo (bx + bw - 1.0f, y0 + 7.0f); way.lineTo (bx + bw - 1.0f, y0 + h - 3.0f);
            way.closeSubPath();
            g.setColour (i == playing ? col::green : i == selPart ? col::yellow : Colour (0xffB9B4AA));
            g.fillPath (way);
            text (g, String (ses.arrBarsBefore (i) + 1), R (bx + 2, line.getY() + 6, std::max (34.0f, bw), 16), fNote, col::black, juce::Justification::centredLeft);
            if (bw > 44.0f) if (auto* sn = ses.findSnap (p.snap))
            {
                // its name: on the level stretch where there is room for it, else over the slope (light, on the glass)
                const float level = bw - mw - 10.0f;
                if (level >= std::min (tw (fLbl, sn->name), 60.0f)) text (g, fitted (sn->name, fLbl, level), R (bx + mw + 5, y0 + 9, level + 4, h - 14), fLbl, col::black, juce::Justification::centredLeft);
                else text (g, fitted (sn->name, fLbl, bw * 0.55f), R (bx + 6, y0 + 5, bw * 0.6f, 16), fLbl, col::lit, juce::Justification::centredLeft);
            }
        }
        if (n > 0 && vis (g, line))
        {
            if (ses.arrPlaying())
            {
                // where it is
                const float px = x0 + w * (float) juce::jlimit (0.0, 1.0, ses.arrPos() / ((double) total * 4.0));
                g.setColour (col::lit); g.fillRect (R (px - 1.0f, y0 - 2.0f, 2.0f, h + 4.0f));
            }
            text (g, String (total) + (total == 1 ? " BAR  " : " BARS  ") + hms ((double) total * 4.0 * 60.0 / tempo) + " AT " + eng.valueText (cx::kTempo), R (x0, y0 + h + 4, w, 16), fNote, col::black, juce::Justification::centredRight);
            text (g, "THE LINE: EACH PART AS LONG AS ITS BARS. THE SLOPE IS ITS MORPH.", R (x0, y0 + h + 4, w, 16), fNote, col::black, juce::Justification::centredLeft);
        }
    }
    // the parts
    // (each a card: its number and name; a key for every part of the rig it takes from its snapshot; how long it is and how it comes in)
    const int rows = 7;
    most.arr = std::max (0, (n - 1) / 4 - (rows - 1));
    arrScroll = juce::jlimit (0, most.arr, arrScroll);
    for (int q = 0; q < rows * 4; ++q)
    {
        const int i = arrScroll * 4 + q;
        if (i >= n) break;
        const auto& p = ses.arrangement[(size_t) i];
        const R r (23.0f + (float) (q % 4) * 282, 184.0f + (float) (q / 4) * 113, 272, 107);
        hit (r, hArrPart, i, 0);
        if (p.isBreak())
        {
            // (the hundred and seventeenth build) a BREAK's card: its number, BREAK, where it ends, and its LENGTH to drag
            const float x0 = r.getX() + 6, y0 = r.getY() + 6;
            const R br (x0, y0 + 54, 96, 40);
            hit (br, hArrBars, i, 0);
            if (! vis (g, r)) continue;
            card (g, r, i == selPart);
            const String num (i + 1);
            const float wTag = std::max (30.0f, std::ceil (tw (fLegend, num)) + 8.0f);
            tag (g, R (x0, y0, wTag, 24), num);
            plate (g, x0 + wTag, y0, "BREAK", fLegend, 8, i == playing ? col::green : Colour (0xff2B2A28), i == playing ? col::black : col::lit, 24);
            const String ends = "ENDS ON BAR " + String (ses.arrBarsBefore (i) + p.bars + 1);
            plate (g, r.getRight() - 6 - (std::ceil (tw (fNote, ends)) + 12), y0, ends, fNote, 6, col::white, col::black, 24);
            text (g, "SILENT. THE TAILS PASS THROUGH.", R (x0, y0 + 28, 260, 22), fLbl, col::black, juce::Justification::centredLeft);
            readout (g, br, "LENGTH", Session::breakName (p.breakQ));
            if (p.breakQ % 4 != 0 && i > 0)
            {
                text (g, "TAKES " + Session::breakName (p.breakQ % 4), R (x0 + 102, y0 + 56, 158, 18), fLbl, col::black, juce::Justification::centredLeft);
                text (g, "FROM THE END OF PART " + String (i), R (x0 + 102, y0 + 74, 158, 18), fLbl, col::black, juce::Justification::centredLeft);
            }
            else text (g, p.bars > 0 ? String ("BARS OF ITS OWN") : String(), R (x0 + 102, y0 + 56, 158, 36), fLbl, col::black, juce::Justification::centredLeft);
            continue;
        }
        nameAt (1, ses.arrangement[(size_t) i].snap, -1, {}, chipNameRect (r, i + 1));
        const float x0 = r.getX() + 6, y0 = r.getY() + 6;
        const R br (x0, y0 + 54, 66, 40), mr (x0 + 70, y0 + 54, 96, 40);
        if (i > 0 || true) { hit (br, hArrBars, i, 0); if (i > 0) hit (mr, hArrMorph, i, 0); }
        for (int k = 0; k < kLanes + 4; ++k) hit (R (x0 + (float) k * 17.4f, y0 + 27, 16.0f, 24), hArrKey, i, scopePartAt (k));      // (the last: N, its notes)
        hit (R (x0 + 166, y0 + 75, 46, 20), hArrTrans, i, 0); hit (R (x0 + 214, y0 + 75, 46, 20), hArrTrans, i, 1);      // (its IN and its HIT: pressed, what it plays; dragged, how loud)
        if (i > 0) hit (R (x0 + 166, y0 + 53, 60, 20), hArrFill, i, 0);     // (its FILL: pressed, stepped)
        if (! vis (g, r)) continue;
        card (g, r, i == selPart);
        {
            for (int k = 0; k < kLanes + 4; ++k)
            {
                const R kr (x0 + (float) k * 17.4f, y0 + 27, 16.0f, 24);
                const int part = scopePartAt (k);
                const String name = scopePartName (part);
                if (k == kLanes + 3 ? p.notes : ((p.lanes >> part) & 1u) != 0) { window (g, kr, col::black); text (g, name, kr, fNote, col::lit); }
                else { g.setColour (tone (col::sea)); g.drawRect (kr.reduced (0.5f), 1.0f); textRaw (g, name, kr, fNote, tone (col::black).withAlpha (0.45f)); }
            }
        }
        const String num (i + 1);
        const float wTag = std::max (30.0f, std::ceil (tw (fLegend, num)) + 8.0f);
        tag (g, R (x0, y0, wTag, 24), num);
        const auto* sn = ses.findSnap (p.snap);
        const bool on = i == playing;
        plate (g, x0 + wTag, y0, fitted (sn != nullptr ? sn->name : String ("GONE"), fLegend, 150.0f), fLegend, 8, on ? col::green : i == ses.arrEdit ? col::amber : col::white, col::black, 24);
        const String from = "BAR " + String (ses.arrBarsBefore (i) + 1);
        plate (g, r.getRight() - 6 - (std::ceil (tw (fNote, from)) + 12), y0, from, fNote, 6, col::white, col::black, 24);
        readout (g, br, "BARS", String (p.bars));
        // (a morph longer than the part is the whole of the part)
        const bool whole = glideBarsFor ((float) p.morph / 11.0f) > (double) p.bars;
        readout (g, mr, i == 0 ? "COMES IN" : "MORPH", i == 0 ? String ("AT ONCE") : whole ? String ("ALL OF IT") : Session::morphName (p.morph));
        // (when it starts and how long it lasts, on one line: the line under it is the two plates')
        // (the hundred and thirty-sixth build: with the FILL plate beside it, when it starts alone; how long it lasts is its BARS)
        text (g, hms ((double) ses.arrBarsBefore (i) * 4.0 * 60.0 / tempo) + (i == 0 ? " FOR " + hms ((double) p.bars * 4.0 * 60.0 / tempo) : String()), R (x0 + 168, y0 + 54, 92, 20), fLbl, col::black, juce::Justification::centredRight);
        // TRANSITION into this part: IN, a lead-in that ends on its bar line; HIT, a hit that lands with it. Amber: with what the
        // bar's plates say; green: with a file of the part's own (dropped on the plate).
        // (the hundred and eighteenth build) each with its own level, beside the TRANSITION's: dragged up or down, said on it
        auto dbSays = [] (int db) { return db == 0 ? String() : (db > 0 ? " +" : " ") + String (db); };
        const String inSays = "IN" + dbSays (p.inDb), hitSays = "HIT" + dbSays (p.hitDb);
        plate (g, x0 + 212 - (std::ceil (tw (fLbl, inSays)) + 10), y0 + 76, inSays, fLbl, 5, p.transIn == 2 ? col::green : p.transIn == 1 ? col::amber : col::putty, col::black, 18);
        plate (g, x0 + 260 - (std::ceil (tw (fLbl, hitSays)) + 10), y0 + 76, hitSays, fLbl, 5, p.transHit == 2 ? col::green : p.transHit == 1 ? col::amber : col::putty, col::black, 18);
        // (the hundred and thirty-sixth build) FILL into it: the beats before its bar line, each lane its fill. Yellow: on.
        if (i > 0)
        {
            const String fs = p.fillQ == 0 ? String ("FILL") : p.fillQ == 1 ? String ("FILL 1/4") : p.fillQ == 2 ? String ("FILL 1/2") : String ("FILL 1");
            plate (g, x0 + 168, y0 + 55, fs, fLbl, 5, p.fillQ > 0 ? col::yellow : col::putty, col::black, 18);
        }
    }
    // The rack, beside the parts: the same one the library is. The bin's chips, or an open stack's, are on its bench to take
    // parts from (ADD on a chip, or the chip carried onto the arrangement); a stack's pile carried onto the arrangement is a
    // part for each of its chips, in its order; ARRANGEMENTS is the shelf of those kept, of which the one on the page is one.
    rp = RackPlace { 1151.0f, 554.0f, 78.0f, 4, 2, false };
    bp = BenchPlace { 1151.0f, 554.0f, 278.0f, 690.0f, 2 };
    rackTidy();
    drawChipRack (g);
    drawRackBench (g);
    drawInspector (g, R (1151.0f, 700.0f, 554.0f, 272.0f));
    const R strip (23, 980, 1682, 110);
    panel (g, strip, col::putty);
    const float x0 = strip.getX() + 5, y0 = strip.getY() + 5, ky = y0 + 40;
    const bool pr = ses.printing(), play = ses.arrPlaying();
    const juce::ScopedValueSetter<bool> onOneLine (oneLine, true);      // (no room under these keys for a second line)
    {
        // (whose bench: the arrangement on the page, and the chosen part)
        String crumb = "ARRANGEMENT / " + ses.arrsName();
        if (selPart >= 0 && selPart < n)
        {
            const auto& pt = ses.arrangement[(size_t) selPart];
            const auto* sn = ses.findSnap (pt.snap);
            crumb << " / PART " << (selPart + 1) << " / " << (pt.isBreak() ? String ("BREAK") : sn != nullptr ? sn->name : String ("?"));
        }
        benchTitle (g, x0, y0, crumb);
        nameAt (6, 0, -1, ses.arrAtId, R (x0, y0, 220.0f, 24.0f));
    }
    navKeys (g, x0, ky);
    actKey (g, aRename, x0 + 220, ky, 64, "RENAME", col::yellow, 5, namedNow().what != 0);
    const bool editing = ses.arrEdit >= 0;
    actKey (g, aArrPlay, x0 + 302, ky, 64, play ? "STOP" : "PLAY", play ? col::green : col::putty, 5, n > 0, play);
    actKey (g, aArrHere, x0 + 368, ky, 64, "FROM HERE", col::yellow, 5, selPart >= 0);
    const bool selBreak = selPart >= 0 && selPart < n && ses.arrangement[(size_t) selPart].isBreak();      // (a BREAK has no snapshot to edit or copy)
    actKey (g, aArrEdit, x0 + 434, ky, 64, "EDIT", editing ? col::amber : col::yellow, 5, selPart >= 0 && ! pr && ! selBreak, editing);
    // (the hundred and fifth build) the chosen part again, before it or after it, and into EDIT: build the peak, then work out from it
    const bool room = selPart >= 0 && n < Session::kArrMost && ! pr && ! selBreak;
    actKey (g, aArrCopyBefore, x0 + 508, ky, 80, "COPY BEFORE", col::yellow, 5, room);
    actKey (g, aArrCopyAfter, x0 + 590, ky, 80, "COPY AFTER", col::yellow, 5, room);
    // (the hundred and seventeenth build) a BREAK after the chosen part (or at the end)
    actKey (g, aArrBreak, x0 + 672, ky, 64, "BREAK", col::yellow, 5, n < Session::kArrMost && ! pr);
    // (the words a stack's row and a knob's pile have: the chosen part earlier, later, or taken out of the arrangement)
    actKey (g, aArrEarlier, x0 + 754, ky, 64, "EARLIER", col::yellow, 5, selPart > 0);
    actKey (g, aArrLater, x0 + 820, ky, 64, "LATER", col::yellow, 5, selPart >= 0 && selPart < n - 1);
    actKey (g, aArrRemove, x0 + 886, ky, 64, "TAKE OUT", col::yellow, 5, selPart >= 0);
    actKey (g, aArrClear, x0 + 968, ky, 64, "CLEAR", col::red, 5, n > 0);
    // (MAKE MORPH FROM PARTS: the parts' chips in order, as a stack a knob can turn through. Bars, BREAKs, FILL, IN, HIT and
    // the morphs' lengths are the arrangement's, and do not go with it: said when it is made)
    actKey (g, aArrStack, x0 + 1050, ky, 64, "TO STACK", col::yellow, 5, n > 0);
    actKey (g, aArrPrint, x0 + 1116, ky, 64, pr ? "STOP" : "PRINT", pr ? col::green : col::yellow, 5, n > 0, pr);
    if (vis (g, strip))
    {
        String now;
        if (pr) now = "PRINTING: " + String (juce::roundToInt (ses.printDone() * 100.0f)) + " OF 100. THE SOUND IS STOPPED UNTIL IT IS DONE. PRINT AGAIN, OR ESC, STOPS IT.";
        else if (play && playing >= 0)
        {
            const auto* sn = ses.findSnap (ses.arrangement[(size_t) playing].snap);
            now = "PLAYING PART " + String (playing + 1) + " OF " + String (n) + (ses.arrangement[(size_t) playing].isBreak() ? String (": BREAK") : sn != nullptr ? ": " + sn->name : String()) + ".  BAR " + String (juce::jlimit (1, total, (int) std::floor (std::max (0.0, ses.arrPos()) / 4.0) + 1)) + " OF " + String (total) + ".";
        }
        else if (play) now = "COMES IN ON THE NEXT BAR LINE.";
        else if (editing) now = "PART " + String (ses.arrEdit + 1) + " IS BEING EDITED IN THE MAIN VIEW: KEEP OR DROP IT THERE (EDIT GOES BACK TO IT).";
        else now = ses.printNote;
        drawStatus (g, R (x0 + 1262, y0, 408, 100), now);
    }
    drawCarry (g);          // (what is in the hand, over everything)
}

String Screen::arrangeSig() const
{
    String s;
    s << ses.arrEdit << "|" << ses.arrPart() << "|" << (ses.arrPlaying() ? (int) std::floor (ses.arrPos()) : -9) << "|" << (ses.printing() ? juce::roundToInt (ses.printDone() * 100.0f) : -1) << "|" << ses.printNote << "|" << (int) ses.arrangement.size();
    return s;
}

// What MOTION's strip says in words: when it differs, the strip is drawn again.
juce::String Screen::motionSig() const
{
    String s;
    for (int i = cx::kMot; i < cx::kSnap; ++i) s << eng.valueText (i) << "|";
    for (int k = 0; k < 16; ++k) s << ses.motionOn (k);
    return s;
}

// ---------------------------------------------------------------------------------------- input
void Screen::act (int a)
{
    const int l = ses.activeLane;
    tapAct = a; tapAt = juce::Time::getMillisecondCounter();        // (its key is seen to go down, whoever pressed it)
    switch (a)
    {
        case aRun:      eng.setRunning (! eng.isRunning()); break;
        case aPanic:    eng.panic(); ses.cue (0); break;        // (the hundred and sixty-ninth build: a snapshot being heard, the second rig's, too)
        case aRackPrev: rackFirst = std::max (0, rackFirst - std::max (1, rp.wells - 2)); repaint(); break;     // (a shelf's worth at a time)
        case aRackNext: rackFirst += std::max (1, rp.wells - 2); repaint(); break;
        case aRec:      // (a take under way is ended by holding the key: see the timer)
            if (recorder != nullptr && ! recorder->recording())
            {
                const String err = recorder->start();
                recNote = err.isNotEmpty() ? "NO RECORDING: " + err : recorder->note();
                recNoteAt = juce::Time::getMillisecondCounter();
                recWas = recorder->recording();
            }
            break;
        case aAudio:    if (onAudioSetup) onAudioSetup(); break;
        case aFull:     if (onFullScreen) onFullScreen(); break;
        case aLoad:     if (loadOpen) loadOpen = false; else openLoad(); repaint(); break;
        case aChop:
            if (cfgOpen && cfg.kind == 0)
                if (auto* pr = eng.processorFor (cfg))
                    if (const int fi = pr->paramIndex ("sy_frames"); fi >= 0) { ses.setupByHand (cfg, "sy_frames", pr->param (fi)->getValue() > 0.5f ? 0.0f : 1.0f); cfgStale = true; }
            repaint();
            break;
        case aSamplePlain:
            if (cfgOpen && cfg.kind == 0)
            {
                const auto told = ses.samplePlain (cfg.lane);
                if (told.isNotEmpty()) { cfgNote = told; recNote = told; recNoteAt = juce::Time::getMillisecondCounter(); cfgStale = true; }
            }
            repaint();
            break;
        case aResample:
            if (cfgOpen && cfg.kind == 0)
            {
                const auto told = ses.resampleInto (cfg.lane);
                if (told.isNotEmpty()) { cfgNote = told; recNote = told; recNoteAt = juce::Time::getMillisecondCounter(); cfgStale = true; loadOpen = false; }
                if (onLook) onLook();
            }
            repaint();
            break;
        case aRecordIn:
            if (cfgOpen && cfg.kind == 0)
            {
                if (takeLane >= 0) takeFinish();
                else if (eng.takeStart()) { takeLane = cfg.lane; takePeakDb = -100.0f; cfgNote = "RECORDING: PRESS RECORD AGAIN TO KEEP IT"; cfgStale = true; }
                else { cfgNote = eng.inputsOpen() > 0 ? "RECORD COULD NOT START" : "NO INPUT IS OPEN TO RECORD FROM: CHOOSE ONE IN SETUP (INPUT)"; recNote = cfgNote; recNoteAt = juce::Time::getMillisecondCounter(); cfgStale = true; }
            }
            repaint();
            break;
        case aLoadUp:   if (loadDir.getParentDirectory() != loadDir) { loadDir = loadDir.getParentDirectory(); loadScroll = 0; readLoad(); } repaint(); break;
        case aCfgClose: cfgOpen = false; break;
        case aCfgView1: case aCfgView2: case aCfgView3: case aCfgView4: case aCfgView5: case aCfgView6: cfgView = a - aCfgView1; insPage[juce::jlimit (0, 1, cfgSide)] = -1; repaint(); break;
        case aLufsReset: eng.lufsReset(); dirty (cfgRect); break;
        case aClipReset: eng.clipL = false; eng.clipR = false; break;
        case aSnapshot: selSnap = ses.take(); break;
        case aPhones:   eng.setPhones (! eng.phones()); repaint(); break;
        case aTransFire:  ses.transFire(); repaint(); break;
        case aTransArm:   ses.transArm(); repaint(); break;
        case aTransBars:  ses.transStep (Session::tBars); repaint(); break;
        case aTransLevel: ses.transStep (Session::tLevel); repaint(); break;
        case aFinish:     ses.finishStep(); repaint(); break;
        case aTrimHold:   ses.trimHold (! eng.hold()); repaint(); break;
        case aTransLead:  ses.transStep (Session::tLead); repaint(); break;
        case aTransHit:   ses.transStep (Session::tHit); repaint(); break;
        case aTransDub:   ses.transStep (Session::tDub); repaint(); break;
        case aTransSpace: ses.transStep (Session::tSpace); repaint(); break;
        case aNotes:    ses.setRecallNotes (! ses.recallNotes); repaint(); break;
        case aPockets:  setPage (page == pPockets ? pMain : pPockets); break;
        case aGrLow:    grooveLow (! grLowOnly); dirty (eqRect); break;
        case aGrZoom2:  grZoom = grZoom == 2 ? 1 : 2; dirty (eqRect); break;
        case aGrBeat0: case aGrBeat1: case aGrBeat2: case aGrBeat3: grBeat = a - aGrBeat0; dirty (eqRect); break;
        case aGrHist:   grHistOn = ! grHistOn; dirty (eqRect); break;
        case aGrMap:    grMapOn = ! grMapOn; dirty (eqRect); break;
        case aGrFreeze: if (grFrozen != nullptr) grFrozen.reset(); else if (! grHist.empty()) grFrozen = std::make_unique<Engine::GrooveCopy> (*grHist.back()); dirty (eqRect); break;
        case aArrange:  setPage (page == pArrange ? pMain : pArrange); break;
        case aArrPlay:  if (ses.arrPlaying()) ses.arrStop(); else ses.arrPlay (0); break;
        case aArrHere:  ses.arrPlay (std::max (0, selPart)); break;
        case aArrEdit:
            // (the part chosen; the one already being edited: back to it)
            if (selPart >= 0 && (ses.arrEdit == selPart || ses.arrEditBegin (selPart))) setPage (pMain);
            break;
        case aEditKeep:
        {
            const int part = ses.arrEdit;
            const auto id = ses.arrEditKeep();
            if (const auto* sn = ses.findSnap (id))
            {
                String lit;
                for (int k = 0; k < kLanes + 3; ++k) if ((ses.arrEditLit >> scopePartAt (k)) & 1u) lit << (lit.isEmpty() ? "" : " ") << scopePartName (scopePartAt (k));
                ses.printNote = "PART " + String (part + 1) + " IS NOW " + sn->name + ", A NEW SNAPSHOT IN THE LIBRARY." + (lit.isNotEmpty() ? "  KEYS LIT FOR WHAT WAS CHANGED: " + lit + "." : String());
            }
            selPart = part;
            setPage (pArrange);
            break;
        }
        case aEditDrop:
        {
            const int part = ses.arrEdit;
            const bool copy = ses.arrEditCopy;
            ses.arrEditDrop();
            ses.printNote = copy ? String ("NOTHING KEPT: THE COPY IS TAKEN OUT AGAIN. THE RIG IS AS YOU LEFT IT.") : String ("NOTHING KEPT. THE RIG IS AS YOU LEFT IT.");
            selPart = copy ? std::min (part, (int) ses.arrangement.size() - 1) : part;
            setPage (pArrange);
            break;
        }
        case aArrCopyBefore:
        case aArrCopyAfter:
        {
            // (the chosen part again, on that side of it, and into EDIT: KEEP makes it its own snapshot, DROP takes it out again)
            if (selPart < 0 || ses.printing()) break;
            const int at = ses.arrCopy (selPart, a == aArrCopyAfter);
            if (at < 0) { ses.printNote = "NO ROOM: AN ARRANGEMENT HOLDS " + String (Session::kArrMost) + " PARTS."; break; }
            selPart = at;
            if (const int line = selPart / 4; line < arrScroll) arrScroll = line; else if (line > arrScroll + 6) arrScroll = line - 6;
            if (ses.arrEdit == at) setPage (pMain);
            break;
        }
        case aArrBreak:
        {
            if (ses.printing()) break;
            const int at = ses.arrAddBreak (selPart, 1);
            if (at < 0) { ses.printNote = "NO ROOM: AN ARRANGEMENT HOLDS " + String (Session::kArrMost) + " PARTS."; break; }
            selPart = at;
            if (const int line = selPart / 4; line < arrScroll) arrScroll = line; else if (line > arrScroll + 6) arrScroll = line - 6;
            break;
        }
        case aArrStack:
        {
            const int at = ses.arrToStack();
            if (at >= 0)
            {
                const auto& st = ses.stacks[(size_t) at];
                const int open = ses.arrOpenParts();
                ses.printNote = "KEPT AS THE STACK " + st.name + ": " + String ((int) st.snaps.size()) + (st.snaps.size() == 1 ? " SNAPSHOT" : " SNAPSHOTS") + " IN ORDER, IN THE MACRO DESIGNER'S RACK."
                                + (open > 0 ? "  " + String (open) + (open == 1 ? " PART HAS" : " PARTS HAVE") + " A KEY OUT: ON A KNOB, AS HERE, " + (open == 1 ? "IT LEANS" : "THEY LEAN") + " ON WHAT CAME BEFORE." : String());
            }
            break;
        }
        case aArrEarlier: if (selPart > 0) { ses.arrMove (selPart, -1); --selPart; } break;
        case aArrLater: if (selPart >= 0 && selPart < (int) ses.arrangement.size() - 1) { ses.arrMove (selPart, 1); ++selPart; } break;
        case aArrRemove: if (selPart >= 0) { ses.arrRemove (selPart); selPart = std::min (selPart, (int) ses.arrangement.size() - 1); } break;
        case aArrPrint:
            if (ses.printing()) ses.printCancel();
            else
            {
                // (where takes go: the folder set in SETUP, or the usual one if that is not there)
                const juce::File root = recorder == nullptr ? Session::recordingsDir() : recorder->root.isDirectory() ? recorder->root : recorder->usual;
                if (const String err = ses.printBegin (root); err.isNotEmpty()) ses.printNote = err;
            }
            break;
        case aPkAuto:
        {
            const int n = ses.pocketsAuto();
            pkNote = n == 0 ? String ("NOTHING HAS BEEN PLAYING: AUTO GOES BY WHAT THE LANES HAVE PLAYED WHILE THIS PAGE WAS UP") : "PLACED " + String (n) + (n == 1 ? " LANE" : " LANES") + " FROM WHAT THEY HAVE BEEN PLAYING";
            pkNoteAt = juce::Time::getMillisecondCounter();
            break;
        }
        case aPkReset:  ses.pocketsReset(); pkNote = "EVERY POCKET IS WHERE THE RIG STARTS IT"; pkNoteAt = juce::Time::getMillisecondCounter(); break;
        case aOnline:   if (online != nullptr) online->setOn (! online->on()); break;
        case aOnlineSetup: if (onOnlineSetup) onOnlineSetup(); break;
        case aFetch:    if (online != nullptr && ! online->loading()) { loadWas = online->loadLine(); online->askLoad(); loadAsked = page != pLibrary; loadSeen = false; } break;
        case aRecallCue:
            // the snapshot in hand (or, with none, the chosen one) to the set, with the parts lit on its card
            if (const auto id = ses.findSnap (handId) != nullptr ? handId : selSnap; ses.findSnap (id) != nullptr)
            {
                Session::Scope sc = id == handId ? Session::scopeOf (handParts) : Session::Scope();
                sc.notes = ses.recallNotes;
                selSnap = id; ses.recall (id, sc); ses.cue (0);
                handParts = Session::kAllLanes;         // (the next recall takes everything again)
                ses.cueWith (0, {});                    // (and the next one heard is whole)
            }
            break;
        case aLibrary:  setPage (pLibrary); break;
        // the rack: the chip in hand, and what is open
        case aAddTo:    addTo = ! addTo && ses.findSnap (handId) != nullptr; break;
        case aRowAdd:
            if (page == pMacros)
            {
                // (the designer: the chip in hand onto the chosen stack knob's pile, last, with the parts lit on its card)
                if (! Session::isStack (selKnob) || ses.findSnap (handId) == nullptr) break;
                if (ses.stackAdd (selKnob, handId, handParts)) { colSel = (int) ses.knobs[(size_t) selKnob].snaps.size() - 1; colScroll = 9999; }
                else rackSay ("NO ROOM ON THAT KNOB");
                break;
            }
            if (const auto pile = rowAt(); pile.what != 0 && ses.findSnap (handId) != nullptr)
            {
                const String name = ses.findSnap (handId)->name;
                if (ses.pileInsert (pile, -1, handId, handParts)) { rackSay (name + " IS IN " + ses.pileName (pile) + ", LAST"); rowScroll = 9999; }
                else rackSay (ses.pileCan (pile) ? "NO ROOM IN THAT PILE FOR ANOTHER" : "THAT STACK IS THE WEB LIBRARY'S: IT IS CHANGED THERE");
            }
            break;
        case aRowOut:
            if (page == pMacros)
            {
                if (Session::isStack (selKnob) && colSel >= 0 && colSel < (int) ses.knobs[(size_t) selKnob].snaps.size())
                { ses.stackDrop (selKnob, colSel); colSel = std::min (colSel, (int) ses.knobs[(size_t) selKnob].snaps.size() - 1); }
                break;
            }
            if (const auto at = tiesAt(); at.what != 0)
            {
                // (the tie pressed on the open macro knob: that knob of the rig is no longer moved by it)
                const auto ties = ses.ties (at);
                if (tieSel < 0 || tieSel >= (int) ties.size()) break;
                String where, label; const char* what = nullptr;
                if (ties[(size_t) tieSel].ctl >= 0) describe (ties[(size_t) tieSel].ctl, where, label, what);
                else label = "THAT CONFIG VALUE";
                if (ses.tieDrop (at, tieSel)) { rackSay ((where.isNotEmpty() ? where + " " : String()) + label + " IS NO LONGER TIED TO IT"); tieSel = -1; }
                else rackSay ("NOT WHILE THE KNOB IS BEING TAUGHT");
                break;
            }
            if (const auto pile = rowAt(); pile.what != 0)
            {
                const auto snaps = ses.pileSnaps (pile);
                if (rowSel < 0 || rowSel >= (int) snaps.size() || ! ses.pileCan (pile)) break;
                const auto* sn = ses.findSnap (snaps[(size_t) rowSel]);
                const String name = sn != nullptr ? sn->name : String ("IT");
                ses.pileDrop (pile, rowSel);
                rackSay (name + " IS OUT OF " + ses.pileName (pile) + ". IT IS STILL IN THE BIN");
                rowSel = std::min (rowSel, (int) snaps.size() - 2);
            }
            break;
        case aRowEarlier: case aRowLater:
            if (page == pMacros)
            {
                const int to = colSel + (a == aRowEarlier ? -1 : 1);
                if (Session::isStack (selKnob) && colSel >= 0 && to >= 0 && to < (int) ses.knobs[(size_t) selKnob].snaps.size())
                {
                    ses.stackMove (selKnob, colSel, to); colSel = to;
                    if (to < colScroll) colScroll = to; else if (to >= colScroll + kColRows) colScroll = to - kColRows + 1;
                }
                break;
            }
            if (const auto pile = rowAt(); pile.what != 0 && rowSel >= 0 && ses.pileCan (pile))
            {
                const int to = rowSel + (a == aRowEarlier ? -1 : 1);
                if (to >= 0 && to < (int) ses.pileSnaps (pile).size()) { ses.pileMove (pile, rowSel, to); rowSel = to; }
            }
            break;
        case aOpenNew:    rackOpenDo (0); break;
        case aOpenCopy:
        {
            // (the hundred and forty-eighth build) SAVE COPY: a new one, under a name of its own, open now; nothing is put in play
            const int open = rackOpen();
            if (open == 1) { rackOpenDo (1); break; }
            if (open == 2)
            {
                const int made = ses.keptSaveCopy (openKeptAt());
                if (made >= 0) { openKept = ses.keptKnobs[(size_t) made].id; nameIs (4, 0, -1, openKept); rackFirst = 9999; rackSay ("KEPT AGAIN AS " + ses.keptKnobs[(size_t) made].name()); }
            }
            else if (open == 3)
            {
                const int made = ses.moduleSaveCopy (openModAt());
                if (made >= 0) { openMod = ses.modules[(size_t) made].id; openModKnob = -1; nameIs (5, 0, -1, openMod); rackFirst = 9999; rackSay ("KEPT AGAIN AS " + ses.modules[(size_t) made].name + ". THE CHASSIS IS AS IT WAS"); }
            }
            else if (open == 4 || page == pArrange)
            {
                const int made = ses.arrsSaveCopy (open == 4 ? openArrAt() : ses.arrsIndex());
                if (made >= 0) { openArr = ses.arrs[(size_t) made].id; nameIs (6, 0, -1, openArr); rackFirst = 9999; rackSay ("KEPT AGAIN AS " + ses.arrs[(size_t) made].name + ". THE PAGE IS AS IT WAS"); }
            }
            break;
        }
        // ---- (the hundred and forty-eighth build) the inspector's own keys: each acts on what the inspector shows
        case aFav:
            if (const auto in = inspNow(); in.chip != 0) ses.setFav (in.chip, ! ses.isFav (in.chip));
            break;
        case aArchive:
        {
            const auto in = inspNow();
            if (in.kind == 1 || in.kind == 7)
            {
                const auto* sn = ses.findSnap (in.chip);
                if (sn == nullptr) break;
                const bool away = ! ses.isArchived (in.chip);
                ses.setArchived (in.chip, away);
                rackSay (sn->name + (away ? " IS ARCHIVED: LISTED UNDER ARCHIVED. IT STILL PLAYS WHEREVER IT IS USED" : " IS BACK IN THE BIN"));
            }
            else if (in.kind >= 2 && in.kind <= 5 && in.thing.isNotEmpty())
            {
                const bool away = ! ses.isArchived (in.thing);
                ses.setArchived (in.thing, away);
                rackSay (away ? (ses.isArchived (in.thing) ? String ("ARCHIVED: ITS POCKET IS SHOWN UNDER ARCHIVED. IT STILL PLAYS WHEREVER IT IS USED") : String ("WHAT IS IN PLAY IS NOT ARCHIVED")) : String ("BACK ON ITS SHELF"));
            }
            break;
        }
        case aPrepCue:
        {
            const auto in = inspNow();
            auto from = [] (const MacroKnob& kn) { std::vector<Session::CueEntry> en; for (size_t i = 0; i < kn.snaps.size(); ++i) en.push_back ({ kn.snaps[i], kn.keysAt (i) & Session::kAllLanes, kn.notesAt (i) }); return en; };
            bool ok = false;
            if (in.kind == 6) ok = ses.prepareCueStack (in.knob);
            else if (in.kind == 2)
            {
                const auto& st = ses.stacks[(size_t) in.index];
                std::vector<Session::CueEntry> en;
                for (size_t i = 0; i < st.snaps.size(); ++i) en.push_back ({ st.snaps[i], st.keysAt (i) & Session::kAllLanes, (st.keysAt (i) & Session::kNotesKey) != 0 });
                ok = ses.prepareCueFrom (en, st.name, st.id);
            }
            else if (in.kind == 3) ok = ses.prepareCueFrom (from (ses.knobFrom (ses.keptKnobs[(size_t) in.index].knob)), ses.keptKnobs[(size_t) in.index].name(), in.thing);
            else if (in.kind == 4 && openModKnob >= 0)
                ok = in.index == ses.moduleIndex() ? ses.prepareCueStack (openModKnob)
                                                   : ses.prepareCueFrom (from (ses.knobFrom (ses.moduleKnob (in.index, openModKnob))), ses.modules[(size_t) in.index].name + " " + String (openModKnob + 1), in.thing);
            else if (in.kind == 5)
            {
                std::vector<Session::CueEntry> en;
                if (in.index == ses.arrsIndex() || in.index < 0) { for (const auto& pt : ses.arrangement) if (! pt.isBreak()) en.push_back ({ pt.snap, pt.lanes & Session::kAllLanes, pt.notes }); }
                else for (const auto& pt : ses.arrsParts (in.index)) if (pt.snap != 0) en.push_back ({ pt.snap, Session::kAllLanes, false });
                ok = ses.prepareCueFrom (en, in.index >= 0 ? ses.arrs[(size_t) in.index].name : ses.arrsName(), in.thing);
            }
            rackSay (ok ? "THE CUE STACK: " + String ((int) ses.cueStack.size()) + " CHIPS FROM " + ses.cueStackName + ". PREVIOUS AND NEXT STEP THROUGH IT; TAKE CUE TAKES THE ONE HEARD" : String ("NOTHING IN IT TO CUE"));
            break;
        }
        case aKeepNew: case aKeepUpdate:
        {
            const int k = page == pMacros ? selKnob : -1;
            if (k < 0 || ! ses.knobHolds (k)) break;
            const int at = ses.knobKeep (k, a == aKeepUpdate);
            if (at >= 0) rackSay ((a == aKeepUpdate ? "UPDATED: " : "KEPT AS ") + ses.keptKnobs[(size_t) at].name() + " (KNOBS, IN THE RACK)");
            break;
        }
        case aKeepPile:
            if (page == pMacros) { const int at = ses.stackKeep (selKnob); if (at >= 0) rackSay ("ITS PILE IS KEPT AS THE STACK " + ses.stacks[(size_t) at].name); }
            break;
        case aWordNotes: case aWordBlend:
        {
            const auto in = inspNow();
            if (in.kind == 7) { if (a == aWordNotes) ses.arrNotes (in.index, ! ses.arrangement[(size_t) in.index].notes); break; }
            int slot = -1;
            const int keys = slotKeys (in.chip, slot);
            if (keys < 0 || slot < 0) break;
            slotKeysSet (slot, (juce::uint32) keys ^ (a == aWordNotes ? Session::kNotesKey : Session::kBlendKey));
            break;
        }
        case aModBench: setPage (pMacros); break;
        case aInspRename:
        {
            const auto in = inspNow();
            if (in.kind == 1 || in.kind == 7) named = { 1, in.chip, -1, {} };
            else if (in.kind == 6) named = { 2, 0, in.knob, {} };
            else if (in.kind >= 2 && in.kind <= 5) named = { in.kind + 1, 0, -1, in.thing };
            renameNamed();
            return;
        }
        case aOpenLoad:   rackOpenDo (2); break;
        case aMacros:   setPage (pMacros); break;
        case aModules:
            // (LOAD, on the snapshot module's own panel: the designer, its rack on the MODULES shelf with the one in the chassis open)
            setPage (pMacros);
            rackShelf = 2; inStack = {}; openModKnob = -1; libScroll = 0;
            if (const int at = ses.moduleIndex(); at >= 0 && at < (int) ses.modules.size()) { openMod = ses.modules[(size_t) at].id; rackFirst = std::max (0, at - 1); nameIs (5, 0, -1, openMod); }
            break;
        case aMain:     setPage (pMain); break;
        case aFillLane:  eng.fillHoldLane (l, true, Engine::fillByScreen); fillLanePressed = l; dirty (seqRect); break;     // (let go: in release, this lane's only)
        case aPbfFill: case aPbfDub: case aPbfSpace: case aPbfFillR:
            // (the hundred and fifty-first build) the PBF4's buttons on the screen: told apart as they are held (timerCallback)
            // or let go (release): a tap, the fader's next macro; held, its effect
            pbfDown = a == aPbfFill ? 0 : a == aPbfDub ? 1 : a == aPbfSpace ? 2 : 3;
            pbfDownAt = juce::Time::getMillisecondCounter(); pbfFired = false;
            break;
        case aCuePrev: case aCueNext: ses.cueStep (a == aCuePrev ? -1 : 1); repaint(); break;
        case aTakeCue: ses.takeCue(); repaint(); break;
        case aCueFrom: ses.prepareCueStackNext(); repaint(); break;
        case aLiveIn:           // LIVE INPUT, for the lane whose half it is (the press made it the active one)
            if (! eng.liveInputPress (ses.activeLane)) recSaidAt = 0;
            repaint();
            break;
        case aInsBack:          // (an insert's CONFIG: back to its lane's, on INSERTS)
            if (ses.inspectBank (cfgSide, { 0, cfg.lane, 0 })) { syncBanks(); cfgView = Engine::SetupPage::kPages; cfgStale = true; }
            repaint();
            break;
        case aFillRig:   eng.fillHoldRig (true, Engine::fillByScreen); repaint(); break;
        case aFillStyle: ses.userSet (cx::fl (l), std::fmod (std::round (eng.target (cx::fl (l)) * (float) (Engine::kFillStyles - 1)) + 1.0f, (float) Engine::kFillStyles) / (float) (Engine::kFillStyles - 1)); dirty (seqRect); break;
        case aStepRec:
            if (eng.recState() == Engine::recIdle && eng.target (cx::lane (l, cx::kSeqMute)) > 0.5f) ses.userSet (cx::lane (l, cx::kSeqMute), 0.0f);      // (the take is to be heard)
            eng.recPress (l);
            dirty (seqRect);
            break;
        case aNudgeL:   ses.nudgeLane (l, -1); break;
        case aNudgeR:   ses.nudgeLane (l, 1); break;
        case aGen0:     ses.pressGenerator (l, 0); break;
        case aGen1:     ses.pressGenerator (l, 1); break;
        case aRatchet: case aNote: case aOctave:
        {
            Pattern p = ses.pattern (l);
            const int i = ses.selStep;
            if (i < 0 || i >= p.length) break;
            auto& s = p.steps[(size_t) i];
            if (a == aRatchet) { if (! s.on) break; s.ratchet = s.ratchet % 4 + 1; s.gate = std::min (s.gate, 1.0f); }
            else if (! eng.lanePlaysNotes (l)) break;
            else if (a == aNote) s.note = (s.note + 1) % 12;
            else s.octave = s.octave >= 5 ? 1 : s.octave + 1;
            ses.setPattern (l, p);
            break;
        }
        case aRename:       renameNamed(); return;        // (the thing last pressed that has a name)
        case aRenameKnob:   nameIs (2, 0, selKnob); renameNamed(); return;
        case aLearn:
            // LEARN on the knob that is being taught keeps it; on another, that one is kept and this one begun
            if (ses.learning == selKnob) ses.learnKeep();
            else { ses.learnBegin (selKnob); setPage (pMain); }
            break;
        case aLearnKeep: ses.learnKeep(); break;
        case aLearnDrop: ses.learnDrop(); break;
        case aClearKnob: break;         // (held: see the timer)
        case aStackCue:  ses.setStackCue (! ses.stackCue); break;
        default: break;
    }
    repaint();
}

// A step's LOCK switch under the hand: the third of it the hand is on is where it goes (LEARN, OFF, LOCKED).
void Screen::lockAt (int lane, int step, float x, R r)
{
    const float t = (x - r.getX()) / std::max (1.0f, r.getWidth());
    const int want = t < 1.0f / 3.0f ? Session::lkLearn : t > 2.0f / 3.0f ? Session::lkLocked : Session::lkOff;
    if (ses.stepLock (lane, step) != want) { ses.setStepLock (lane, step, want); repaint(); }
}

void Screen::stepTap (int i)
{
    // An unlit step lights, at velocity 75, a whole step of gate and the key's note, and is selected. A lit step is
    // selected first; a second tap puts it out, and it forgets everything it held.
    const int l = ses.activeLane;
    Pattern p = ses.pattern (l);
    if (i >= p.length) return;
    auto& s = p.steps[(size_t) i];
    const int oct = lanes()[(size_t) l].octave;
    if (! s.on) { ses.lightStep (l, s); ses.selStep = i; ses.setPattern (l, p); }
    else if (ses.selStep != i) ses.selStep = i;
    else { putOut (p, i, oct); if (ses.lockLane.load() == l && ses.lockStep == i) ses.lockLane = -1; ses.setPattern (l, p); }      // (and what it learnt)
}

void Screen::mouseDown (const juce::MouseEvent& e)
{
    if (editor != nullptr) endEdit (true);
    grabKeyboardFocus();
    const auto p = where (e);
    downShift = e.mods.isShiftDown();
    if (banksOn && page == pMain)
    {
        if (const int sd = sideAt (p); sd >= 0) sideTo (sd);       // (THE BANKS: the hand is on that side's)
        for (int sd = 0; sd < 2; ++sd) if (seqRects[(size_t) sd].contains (p)) seqSideTo (sd);      // (and on that bank's steps: its lane is the active one)
        // (THE RIG: a side's CONFIG or bank worked on by hand: the centre's EQ is its; a bank in SEQ: its lane is the active one)
        for (int sd = 0; sd < 2; ++sd)
            if (studioOn() ? (colRect[(size_t)sd].contains (p) || ((studioMode == sDesign || studioMode == sPerform) && studioSidebar[sd].contains (p))) :
                  (rig() && (rigCfg (sd).contains (p) || rigBank (sd).contains (p) || rigIns (sd, 0).getUnion (rigIns (sd, 2)).contains (p))))
            {
                if (eqSide != sd) { eqSide = sd; if(!studioOn()||studioMode==sDesign)repaint(); }
                if (ses.banks[(size_t) sd].seq && colRect[(size_t) sd].contains (p)) rigSeqTo (sd);
            }
    }
    const auto* h = hitAt (p);
    drag = {};
    pressAt = eyeLast = e.position;
    eyeDrag = 0;
    if (ses.printing())
    {
        // a print is being made: nothing is touched meanwhile but its own key, which stops it
        if (h != nullptr && h->kind == hAct && h->a == aArrPrint) { ses.printCancel(); repaint(); }
        return;
    }
    if (h && studioOn() && ! e.mods.isRightButtonDown() && ! e.mods.isAltDown() && miniDown (*h, p, e.getNumberOfClicks())) return;
    if (h && h->kind == hStudio && (studioOn() || h->a==sBackGrid) && ! e.mods.isRightButtonDown() && ! e.mods.isAltDown())
    {
        const auto cmd = *h;
        if(cmd.a==sKill){
            eng.clearTails=true;eng.holdTails=true;killPressed=true;dirty(cmd.r);return;
        }
        if(cmd.a==sLamp){
            const int sd=cmd.b/256,l=ses.banks[sd].target;
            if(l<0||l>=kLanes)return;
            const int n=cmd.b%256%std::max(1,ses.pattern(l).length);
            auto& bank=ses.banks[sd];
            rigCellTap=-1;
            // LED taps edit the absolute step without replacing the performance bank.
            if(bank.seq)bank.seqPage=n/16;
            if(downShift && bank.seq && bank.seqChosen>=0){
                if(!ses.seqTie(sd,bank.seqChosen,n%16))say("TIE TO A LATER STEP");
            }else if(!ses.seqTapAt(sd,n,true))say("STEP EDIT REFUSED");
            if(bank.seq)rigSeqTo(sd);
            repaint();return;
        }
        if(cmd.a==sPin){
            int l=cmd.b/4;
            auto id=gs::pinParam(ses.jumboPins,pinKey(l),cmd.b%4);
            Engine::SetupParam sp;
            if(!eng.setupParamOf({0,l,0},id,sp))return;
            if(sp.kind==Kind::Toggle){ses.setupByHand({0,l,0},id,sp.value>.5f?0.f:1.f);repaint();return;}
            pinDrag=cmd.b;pinY=p.y;pinStart=sp.value;pinId=id;pinLane=l;return;
        }
        if(cmd.a==sRhPad){rhDrag=cmd.b;rhArea=cmd.r;rabbitMove(p);return;}
        if(cmd.a!=sSearch)searchFocus=false;
        gridAction (cmd.a, cmd.b);
        return;
    }
    if (three && ! eyeLocked && (h == nullptr || e.mods.isRightButtonDown() || e.mods.isAltDown()))
    {
        // the view is unlocked and the hand is off the controls (or the right button is down): it moves the eye
        eyeDrag = e.mods.isRightButtonDown() || e.mods.isShiftDown() ? 2 : 1;
        eyeHeld = false;
        if (stage != nullptr) stage->lookAt (nullptr);
        return;
    }
    if(searchFocus){searchFocus=false;repaint();}
    mouseIsDown = true;
    if (hovering) { hovering = false; dirty (tipRect); tipRect = {}; }      // (the box is out of the hand's way)
    if (kbOn) { kbOn = false; repaint(); }                                  // (the mouse has it: the keyboard's mark is put away)
    if (h == nullptr) return;
    downOn (*h, p);
}

// The hand comes down on a control (the mouse's, or a key's where the keyboard's mark is).
void Screen::downOn (Hit on, juce::Point<float> p)
{
    const Hit* const h = &on;
    drag.kind = h->kind; drag.a = h->a; drag.b = h->b; drag.page = (int) page; drag.start = p; drag.t0 = juce::Time::getMillisecondCounter();
    drag.cfgAt = cfg; drag.holdId = {};
    // (a lane's CONFIG: a menu that is open is put away by any press but one of its own choices)
    cfgMenuClosed = -1;
    if (cfgMenuOf >= 0 && h->kind != hCfgMenu) { cfgMenuClosed = cfgMenuOf; cfgMenuOf = -1; repaint(); }
    drag.lane = ses.activeLane;         // (the hundred and thirty-seventh build) the lane a step, its length or its lock is pressed on: the
                                        // whole gesture goes to it, if a controller chooses another lane before the hand is lifted
    // (the hundred and forty-eighth build) what the inspector is to show: the kind of thing pressed last
    switch (h->kind)
    {
        case hCard: case hPick: case hRowCard: case hColCard: case hBenchChip: case hSlot: inspPick = 1; break;
        case hWell:                                                            inspPick = 2; break;
        case hKnobCard: case hModKnob:                                         inspPick = 3; break;
        case hArrPart: case hArrKey: case hArrBars: case hArrMorph: case hArrTrans: case hArrFill: inspPick = 4; break;
        default: break;
    }
    if (h->kind >= hMixSel && h->kind <= hInsSetup) { rigDown (*h, p, downShift); return; }
    switch (h->kind)
    {
        case hHand: drag.v0 = ses.handAt (h->a); break;
        case hKnob: case hRead: drag.v0 = ses.handValue (h->a); break;        // (a step at LEARN: from where the step has the knob)
        case hLock: drag.v0 = h->r.getX(); drag.g0 = h->r.getWidth(); lockAt (drag.lane, h->a, p.x, h->r); break;      // (and dragged along it: mouseDrag)
        case hPocket:   drag.v0 = ses.value (cx::pk (h->a, 0)); drag.g0 = ses.value (cx::pk (h->a, 1)); break;
        case hEq:
            if (cfgOpen && eqPage() && h->a >= 0 && h->a < Engine::kEqBands)
            {
                eqSel = h->a;
                const auto band = eng.eqBand (eqLane(), eqSel);
                drag.v0 = Engine::eqHzPlace (band.hz);
                drag.g0 = Engine::eqHasGain (band.type) ? band.db : Engine::eqQPlace (band.q);
                dirty (eqRect);
            }
            break;
        case hEqBand:
            if (cfgOpen && eqPage()) { eqSel = juce::jlimit (0, Engine::kEqBands - 1, h->a); dirty (eqRect); }
            break;
        case hLow:
            // the low end's graph: this lane's pocket, as it is when the hand comes down
            drag.v0 = eng.pocketNow (h->a, 0); drag.g0 = eng.pocketNow (h->a, 1);
            break;
        case hEqLane:
            // GROOVE: the EQ's graph gives its place to every lane across the bar, or takes it back
            if (h->a == -2) {
                if(studioOn() && dualMeter){dualMeter=false;lowView=p.x<studioEq.getCentreX();}
                else lowView=!lowView;
                dirty(eqRect);break;
            }
            // AFTER FX: this lane's pocket made after its effects and EQ, or in the instrument as it was
            if (h->a == -3) { if (cfgOpen && cfg.kind == 0) { ses.setupByHand ({ 0, cfg.lane, 0 }, "pocket_post", eng.pocketNow (cfg.lane, 2) > 0.5f ? 0.0f : 1.0f); cfgStale = true; ses.touch(); } dirty (eqRect); break; }
            if (lowView || (studioOn() && dualMeter && cfg.kind==0 && p.x>=studioEq.getCentreX())) { if (h->a >= 0 && h->a < Engine::kGrooveRows) lowShown ^= 1u << h->a; dirty (eqRect); break; }      // (GROOVE: DUB and SPACE too)
            // (the hundred and sixty-seventh build) THE RIG: a lane's number chooses the lane, for its bank, and the curve is its
            // (Wiley, Dec 14: "the curve needs to be for the selected lane. and each lane needs its own curve"). With SHIFT, as it
            // was: that lane's shape shown or hidden behind the curve.
            if (rig() && h->a >= 0 && h->a < kLanes && ! downShift)
            {
                if (const int b = Session::bankOf (h->a); b >= 0) { ses.selectTarget (b, h->a); eqSide = b; sideTo (b); }
                repaint();
                break;
            }
            // OTHERS: all the other lanes' shapes, shown or hidden. A lane's number: that one's (and shown again, they all can be)
            if (h->a < 0) { eqOthers = ! eqOthers; if (eqOthers) eqHidden = 0; }
            else if (h->a < kLanes) { if (! eqOthers) { eqOthers = true; eqHidden = ~(1u << h->a); } else eqHidden ^= 1u << h->a; }
            dirty (eqRect);
            break;
        case hEqType:
            if (cfgOpen && eqPage())
            {
                // the band chosen is that kind (a band of the kind it already is: nothing)
                auto band = eng.eqBand (eqLane(), eqSel);
                band.type = juce::jlimit (0, (int) Engine::kEqTypes - 1, h->a);
                eng.setEqBand (eqLane(), eqSel, band);
                cfgStale = true; ses.touch(); dirty (eqRect);
            }
            break;
        case hSnapKnob: drag.v0 = ses.value (cx::kSnap + h->a); if (page == pMacros) { selKnob = h->a; nameIs (2, 0, h->a); }
                        if (studioOn() && desk == dRack && selKnob != h->a) { selKnob = h->a; rackTab = 0; deskPage = 0; pageStale = true; repaint(); }      // (R8: on MODULES a knob or fader taken is the one chosen)
                        break;
        case hDepth:    drag.v0 = ses.knobs[(size_t) h->a].depth; selKnob = h->a; break;
        case hLen:      drag.v0 = (float) ses.pattern (drag.lane).length; break;
        case hToggle:   ses.userSet (h->a, ses.value (h->a) > 0.5f ? 0.0f : 1.0f); break;
        case hHold:     ses.userSet (h->a, 1.0f); break;
        case hLane: case hLanePanel:    // its name, or its plate off the controls: the lane comes to the front
            if (banksOn) ses.selectTarget (Session::bankOf (h->a), h->a);     // (THE BANKS: and it is its bank's lane)
            if (h->kind == hLanePanel && h->a == ses.activeLane && ses.front.kind == Session::fLane) break;
            ses.bringLane (h->a, 0);
            if (cfgOpen && cfg.kind < 2) { cfgStale = true; }
            break;
        case hDropFx:
            if (rig()) break;       // (THE RIG: an insert has everything it has on its face; nothing else opens, and its lane's CONFIG stays)
            if (h->a == 1 && h->b >= 8)
            {
                // THE BANKS: an insert's face under its lane: its bank's CONFIG goes to it
                const int il = h->b / 8 - 1, sl = h->b % 8;
                if (const int b = Session::bankOf (il); b >= 0) { ses.selectTarget (b, il); ses.inspectBank (b, { 1, il, sl }); sideTo (b); }
                repaint();
                break;
            }
            ses.bring ({ h->a == 1 ? (int) Session::fInsert : (int) Session::fReturns, h->a == 1 ? h->b : 0 }, 0);
            break;
        case hFront:    ses.bring ({ h->a, h->b }, 0); break;
        case hConfig:
            if (banksOn)
            {
                // (THE BANKS: C on a lane or an insert is its bank's to inspect; on the returns or the master, RIGHT's on MASTER)
                const Engine::Target t { h->a, h->b / 8, h->b % 8 };
                const int b = t.kind < 2 ? Session::bankOf (t.lane) : 1;
                if (b >= 0) { ses.selectTarget (b, t.kind < 2 ? t.lane : (int) Session::kMasterTarget); ses.inspectBank (b, t); sideTo (b); }
                repaint();
                break;
            }
            openConfig ({ h->a, h->b / 8, h->b % 8 });
            break;
        case hBankStep: stepBank (h->a, h->b); break;
        case hMacroSlot: if (! ses.macroToSlot (h->a, h->b)) say ("THAT KNOB IS BEING TAUGHT: ITS BANK WAITS"); break;
        case hFile:     pickLoad (h->a); break;
        case hSetup:
            if (h->a < (int) cfgParams.size())
            {
                const auto& sp = cfgParams[(size_t) h->a];
                cfgName = sp.id;
                drag.v0 = sp.value;
                if (sp.kind == Kind::Toggle) eng.setSetup (cfg, sp.id, sp.value > 0.5f ? 0.0f : 1.0f);
                else if (sp.kind == Kind::Hold) { eng.setSetup (cfg, sp.id, 1.0f); drag.holdId = sp.id; }
                else if (sp.kind == Kind::List && sp.page >= 0 && ! sp.seg && sp.w == 1 && sp.choices.size() == 2) ses.setupByHand (cfg, sp.id, sp.value > 0.5f ? 0.0f : 1.0f);     // (two choices in a cell: the other)
                cfgStale = true;
                ses.touch();
            }
            break;
        case hCfgSeg:
            if (h->a < (int) cfgParams.size())
            {
                const auto& sp = cfgParams[(size_t) h->a];
                cfgName = sp.id;
                ses.setupByHand (cfg, sp.id, sp.choices.size() > 1 ? (float) h->b / (float) (sp.choices.size() - 1) : 0.0f);
                cfgStale = true; ses.touch(); repaint();
            }
            break;
        case hCfgMenu:
            if (cfgMenuOf >= 0 && cfgMenuOf < (int) cfgParams.size())
            {
                const auto& sp = cfgParams[(size_t) cfgMenuOf];
                cfgName = sp.id;
                ses.setupByHand (cfg, sp.id, sp.choices.size() > 1 ? (float) h->a / (float) (sp.choices.size() - 1) : 0.0f);
                cfgMenuOf = -1;
                cfgStale = true; ses.touch(); repaint();
            }
            break;
        case hCfgGraph:
            if (h->a < (int) cfgPage.graphs.size() && h->a < (int) cfgGraphRects.size())
            {
                // the point nearest the hand that moves anything: its controls as they are, to be moved from
                const R gr = cfgGraphRects[(size_t) h->a].reduced (6.0f, 6.0f);
                const auto pts = graphPoints (cfgPage.graphs[(size_t) h->a].kind);
                float best = 1.0e9f; drag.b = -1;
                for (size_t k = 0; k < pts.size(); ++k)
                {
                    if (pts[k].xParam < 0 && pts[k].yParam < 0) continue;
                    const float dd = p.getDistanceFrom ({ gr.getX() + pts[k].x * gr.getWidth(), gr.getBottom() - pts[k].y * gr.getHeight() });
                    if (dd < best) { best = dd; drag.b = (int) k; }
                }
                if (drag.b >= 0)
                {
                    drag.v0 = pts[(size_t) drag.b].xParam >= 0 ? cfgParams[(size_t) pts[(size_t) drag.b].xParam].value : 0.0f;
                    drag.g0 = pts[(size_t) drag.b].yParam >= 0 ? cfgParams[(size_t) pts[(size_t) drag.b].yParam].value : 0.0f;
                }
            }
            break;
        // (the hundred and sixtieth build) MOTION's editor
        case hMotTab:
            if (cfg.kind == 0) { eng.setMotionSel (cfg.lane, h->a); motPt = -1; motLastT = -1.0f; cfgStale = true; ses.touch(); repaint(); }
            break;
        case hMotTool: motToolPress (h->a); break;
        case hMotEdit:
        {
            // a point near the hand is chosen (and dragged); anywhere else a point is put there (DRAW: the stroke begins)
            const R ed = motionLayout (cfgDisplay).edit;
            const int near = motNearest (p, ed);
            drag.fired = false;
            if (near >= 0 && ! motDraw) motPt = near;
            else
            {
                motPushUndo(); drag.fired = true;
                auto pts = motPts();
                const float t = motTAt (p.x, ed), v = motVAt (p.y, ed);
                pts.erase (std::remove_if (pts.begin(), pts.end(), [t] (const sf::MotionPoint& q) { return std::abs (q.t - t) < 1.0e-4f; }), pts.end());
                if ((int) pts.size() < SFProcessor::kPatternPoints) pts.push_back ({ t, v, sf::SEG_LINEAR });
                pts = sf::patternClean (pts);
                motPt = -1;
                for (size_t i = 0; i < pts.size(); ++i) if (pts[i].t == t && pts[i].v == v) motPt = (int) i;
                motLastT = t;
                eng.setMotionPattern (cfg, motSel(), pts); ses.touch();
            }
            dirty (cfgDisplay); repaint();
            break;
        }
        case hMotRoute:
        {
            const int sel = motSel(), r = h->a;
            const String tId = r == 1 ? motId (sel, "_target") : motId (sel, ("_r" + String (r) + "_target").toRawUTF8());
            const String aId = motId (sel, ("_r" + String (r) + "_amt").toRawUTF8());
            if (h->b == 0 || h->b == 3) openCfgMenu (cfgIndexOf (tId));        // (a target, chosen from what TARGET lists)
            else if (h->b == 1) { drag.v0 = normOf (aId); tagParam = aId; tagAt = R (p.x - 6.0f, p.y - 6.0f, 12.0f, 12.0f); cfgName = aId; }
            else if (h->b == 2)
            {
                // taken off: no target, and (but for route 1, whose AMOUNT is its MOTION's own as it opens) nothing
                setNorm (tId, 0.0f);
                if (r > 1) if (auto* pr = eng.processorFor (cfg)) if (const int i = pr->paramIndex (aId.toStdString()); i >= 0) setNorm (aId, pr->param (i)->getDefaultValue());
                cfgStale = true; ses.touch(); repaint();
            }
            break;
        }
        case hCfgDisp:
        {
            // the point nearest the hand, if it is near enough: its controls as they are, to be moved from
            float best = 22.0f; drag.b = -1;
            for (size_t k = 0; k < dispHandles.size(); ++k) if (const float dd = p.getDistanceFrom (dispHandles[k].at); dd < best) { best = dd; drag.b = (int) k; }
            if (drag.b >= 0)
            {
                const auto& hd = dispHandles[(size_t) drag.b];
                drag.v0 = normOf (hd.xId); drag.g0 = normOf (hd.yId);
                tagParam = hd.xId.isNotEmpty() ? hd.xId : hd.yId; tagAt = R (hd.at.x - 6.0f, hd.at.y - 6.0f, 12.0f, 12.0f);
                cfgName = tagParam;
            }
            break;
        }
        case hDisplay:
            if (auto* pr = eng.processorFor (cfg)) { pr->mod().displayMouse (p, cfgDisplay, true); cfgStale = true; }      // (the cells it moves shown at once)
            ses.touch();
            break;
        case hInsHead:      // (the name: the list of effects up in the knobs' place, or put away again)
        {
            const int il = h->b > 0 ? h->b - 1 : ses.shownLane();         // (THE BANKS: the lane it is under)
            if (insPick == h->a && insPickLane == il) insPick = -1;
            else { insPick = h->a; insPickLane = il; }
            break;
        }
        case hInsPick:
            ses.setInsert (h->a >= 8 ? h->a / 8 - 1 : ses.shownLane(), h->a % 8, h->b - 1);
            insPick = -1;
            cfgStale = true;
            break;
        case hPageSel:  ses.page = h->a; break;
        case hStep:
        {
            const Pattern pat = ses.pattern (drag.lane);
            if (h->a >= pat.length) { drag.kind = 0; break; }
            const auto& s = pat.steps[(size_t) h->a];
            const Step fresh;
            drag.v0 = s.on ? s.vel : fresh.vel; drag.g0 = s.on ? s.gate : fresh.gate; drag.r0 = s.on ? s.ratchet : 1;
            drag.stepPx = h->r.getWidth() < 30.0f ? 25.0f : 45.0f;     // (THE BANKS' half strip: its steps nearer together, a step of gate a step of the hand)
            break;
        }
        case hAct:
            if (heldAct (h->a)) { holdDirty = h->r.expanded (10.0f); holdRect = h->r; }        // (the stage lights the key at that place: none is there for a plate, which fills on the sheet)
            if (heldAct (h->a) || (h->a == aRec && recorder != nullptr && recorder->recording())) break;       // these are held
            act (h->a);
            drag.fired = true;                  // (the press that starts a take is not also the hold that ends it)
            if (h->a == aRec) repaint();
            return;
        case hCard:
        {
            // the library: a snapshot pressed is the chosen one and the one in hand (its card shows the keys for its parts), and is
            // heard in the headphones with the parts that are lit; pressed again, it stops. RECALL is what takes it to the set.
            const auto id = ses.library[(size_t) h->a].id;
            selSnap = id; rowSel = -1; nameIs (1, id);
            if (id != handId) { handId = id; handParts = Session::kAllLanes; }
            if (ses.cueing() == id) ses.cue (0);
            else { if (handParts == Session::kAllLanes) ses.cueWith (0, Session::Scope()); else ses.cueWith (id, Session::scopeOf (handParts)); heardSays (id, ses.cue (id)); }
            break;
        }
        case hKnobCard: if (selKnob != h->a) { colSel = -1; colScroll = 0; } selKnob = h->a; nameIs (2, 0, h->a); break;       // (a place chosen: its knob is on the bench)
        case hSlot:
        {
            // one of the snapshots on a stack knob's card, pressed: the place is chosen (its stack is in the column, with this one in
            // view) and the snapshot is heard with the parts it takes there; pressed again, it stops. (It is taken off in the column.)
            selKnob = h->a;
            const auto& kn = ses.knobs[(size_t) selKnob];
            if (h->b < (int) kn.snaps.size())
            {
                colSel = h->b; nameIs (1, kn.snaps[(size_t) h->b]);
                const auto id = kn.snaps[(size_t) h->b];
                const juce::uint32 lanes = kn.lanesAt ((size_t) h->b) & Session::kAllLanes;
                if (h->b < colScroll || h->b >= colScroll + kColRows) colScroll = std::max (0, h->b - kColRows / 2);
                if (ses.cueing() == id) ses.cue (0);
                else { ses.cueWith (id, Session::scopeOf (lanes)); heardSays (id, ses.cue (id)); }
            }
            break;
        }
        // the column: the chosen stack knob's pile
        case hColKey:
        {
            const auto& kn = ses.knobs[(size_t) selKnob];
            if (h->a >= (int) kn.snaps.size()) break;
            const juce::uint32 lanes = kn.keysAt ((size_t) h->a) ^ (1u << h->b);       // (b past the parts: N)
            const auto id = kn.snaps[(size_t) h->a];
            ses.stackLanes (selKnob, h->a, lanes);
            // (heard at once, if it is the one in the headphones)
            if (ses.cueing() == id) ses.cueWith (id, Session::scopeOf (lanes));
            break;
        }
        case hColOut:   ses.stackDrop (selKnob, h->a); colSel = -1; break;
        case hColCard: break;       // (pressed and let go where it is: heard. Carried: moved. See mouseUp)
        case hLibTab:   rackShelf = juce::jlimit (0, 3, h->a); rackFirst = 0; addTo = false; libScroll = 0; break;
        case hWell:
            openWell (h->a, h->b);      // (the module in the chassis opens on the library's bench like any; ITS BENCH, in the inspector, is where it is played and taught)
            break;
        case hRowCard:  break;      // (pressed and let go where it is: in hand, and heard. Carried: moved, or taken out. See mouseUp)
        case hRowKey:
            // a key of a chip in the open stack's row: the part it takes there, put out or lit (N: whether a knob coming to it brings its notes)
            if (const auto pile = rowAt(); pile.what != 0 && h->a < (int) ses.pileSnaps (pile).size())
            {
                const juce::uint32 lanes = ses.pileKeysAt (pile, h->a) ^ (1u << h->b);
                const auto id = ses.pileSnaps (pile)[(size_t) h->a];
                ses.pileKeys (pile, h->a, lanes);
                if (ses.cueing() == id) ses.cueWith (id, Session::scopeOf (lanes & Session::kAllLanes), (lanes & Session::kNotesKey) != 0 ? 1 : -1);       // (heard at once, if it is the one in the headphones)
            }
            break;
        case hBenchChip:
            // a chip seen in what is open (a kept knob's pile, a knob of a module, a part of an arrangement): in hand, and heard with the parts it takes there
            if (h->a < (int) ses.library.size())
            {
                const auto id = ses.library[(size_t) h->a].id;
                const auto keys = (juce::uint32) h->b;
                handId = id; handParts = keys & Session::kAllLanes; selSnap = 0; rowSel = -1; nameIs (1, id);
                if (ses.cueing() == id) ses.cue (0);
                else { ses.cueWith (id, Session::scopeOf (handParts), (keys & Session::kNotesKey) != 0 ? 1 : -1); heardSays (id, ses.cue (id)); }
            }
            break;
        case hModKnob:  openModKnob = openModKnob == h->a ? -1 : h->a; benchScroll = 0; rowSel = -1; rowScroll = 0; tieSel = -1; break;
        case hTieEd:
        {
            if (h->b >= 2) { shapeAction (h->a, h->b); if (h->b != 5 && h->b != 6) drag.kind = 0; break; }        // (its shape: GridPages.inc)
            // (MODULE's editor) a tie of the chosen macro knob: its figure waits to be dragged; its X takes the tie out
            const Session::PileAt at { 3, ses.moduleIndex(), selKnob };
            const auto ties = ses.ties (at);
            if (h->a < 0 || h->a >= (int) ties.size()) { drag.kind = 0; break; }
            if (h->b == 1) { if (! ses.tieDrop (at, h->a)) say ("THAT KNOB IS BEING TAUGHT: KEEP OR DROP FIRST"); drag.kind = 0; repaint(); }
            else drag.v0 = std::round (ties[(size_t) h->a].amount * 100.0f);
            break;
        }
        case hTie:
            // a tie of the open macro knob: the chosen one (TAKE OUT is for it); dragged up or down, how far it takes its knob
            if (const auto ties = ses.ties (tiesAt()); h->a < (int) ties.size()) { tieSel = h->a; drag.v0 = std::round (ties[(size_t) h->a].amount * 100.0f); }
            break;
        case hArrPart:
        {
            // a part of the arrangement pressed: it is the chosen one, and is heard in the headphones with the parts of the rig it takes; pressed again, it stops
            selPart = h->a;
            if (h->a < (int) ses.arrangement.size())
            {
                const auto& pt = ses.arrangement[(size_t) h->a];
                nameIs (1, pt.snap);
                if (ses.cueing() == pt.snap) ses.cue (0);
                else if (ses.findSnap (pt.snap) != nullptr) { ses.cueWith (pt.snap, Session::scopeOf (pt.lanes & Session::kAllLanes), pt.notes ? 1 : 0); heardSays (pt.snap, ses.cue (pt.snap)); }
            }
            break;
        }
        case hArrTrans:
            // (pressed and let go: what it plays, stepped, as the hand comes off. Dragged: its level)
            if (h->a < (int) ses.arrangement.size()) { selPart = h->a; drag.v0 = (float) (h->b == 0 ? ses.arrangement[(size_t) h->a].inDb : ses.arrangement[(size_t) h->a].hitDb); repaint(); }
            break;
        case hArrFill:
            if (h->a < (int) ses.arrangement.size()) { selPart = h->a; ses.arrFillStep (h->a); repaint(); }
            break;
        case hArrKey:
        {
            // a key on a part: that part of the rig comes from its snapshot when the arrangement reaches it, or stays as it is
            if (h->a >= (int) ses.arrangement.size()) break;
            selPart = h->a;
            if (h->b == kLanes + 3) { ses.arrNotes (h->a, ! ses.arrangement[(size_t) h->a].notes); repaint(); break; }       // N: its notes
            const auto id = ses.arrangement[(size_t) h->a].snap;
            const juce::uint32 lanes = (ses.arrangement[(size_t) h->a].lanes ^ (1u << h->b)) & Session::kAllLanes;
            ses.arrLanes (h->a, lanes);
            if (ses.cueing() == id) ses.cueWith (id, Session::scopeOf (lanes));
            break;
        }
        case hArrBars:  selPart = h->a; { const auto& ap = ses.arrangement[(size_t) h->a]; drag.v0 = (float) (ap.isBreak() ? ap.breakQ : ap.bars); } break;
        case hArrMorph: selPart = h->a; drag.v0 = (float) ses.arrangement[(size_t) h->a].morph; break;
        case hPick:
        {
            // (a card pressed and let go is heard in the headphones; in the designer, carried, it is put where it is let go. See mouseUp)
            break;
        }
        case hPickKey:
        {
            // a key on the snapshot in hand: that part goes with it, or does not (heard at once, if it is in the headphones)
            if (h->a >= (int) ses.library.size()) break;
            const auto id = ses.library[(size_t) h->a].id;
            if (id != handId) break;
            handParts = (handParts ^ (1u << h->b)) & Session::kAllLanes;
            if (ses.cueing() == id) ses.cueWith (id, Session::scopeOf (handParts));     // (it is made again from the parts lit now; all of them: the clip itself)
            break;
        }
        case hRackKeep:
            // (the chosen stack knob's snapshots, each with its parts, into the stacks kept under the knob's name)
            if (const int at = ses.stackKeep (selKnob); at >= 0)
            {
                rackShelf = 0; rackFirst = std::max (0, at - 1);        // (its pocket is in view)
                recNote = "KEPT AS THE STACK " + ses.stacks[(size_t) at].name + ": ITS POCKET IS IN THE RACK"; recNoteAt = juce::Time::getMillisecondCounter();
            }
            break;
        case hKeptKeep:
            // (the chosen knob, as it is, into the knobs kept)
            if (const int at = ses.knobKeep (selKnob); at >= 0)
            {
                rackShelf = 1; rackFirst = std::max (0, at - 1); inStack = {};
                recNote = "KEPT WITH THE KNOBS AS " + ses.keptKnobs[(size_t) at].name() + ": ITS POCKET IS IN THE RACK"; recNoteAt = juce::Time::getMillisecondCounter();
            }
            break;
        case hFind: pressFind (h->a); break;
        case hPickAdd:
        {
            // (onto the chosen stack knob, at the end of its pile. A macro knob holds no snapshots: LEARN is how one is made.)
            // (with the parts chosen on its card, if it is the one in hand)
            const auto id = ses.library[(size_t) h->a].id;
            const auto parts = id == handId ? handParts : Session::kAllLanes;
            if (page == pArrange)
            {
                // beside the arrangement: a part after the one that is chosen (with none chosen, at the end), taking those parts of the rig
                const int n = (int) ses.arrangement.size(), at = selPart >= 0 && selPart + 1 < n ? selPart + 1 : -1;
                if (ses.arrAdd (id, at, parts)) selPart = at >= 0 ? at : n;
                break;
            }
            if (Session::isStack (selKnob)) ses.stackAdd (selKnob, id, parts);
            else { recNote = "1 TO 4 ARE MACRO KNOBS (LEARN). SNAPSHOTS GO ON A STACK KNOB"; recNoteAt = juce::Time::getMillisecondCounter(); }
            break;
        }
        default: break;
    }
    if(studioOn() && desk==dClosed && (h->kind==hKnob || h->kind==hSnapKnob || h->kind==hHand)){
        if(three)showTags();else dirty(h->r);
        return;
    }
    repaint();
}

void Screen::mouseDrag (const juce::MouseEvent& e)
{
    if(killPressed)return;
    if(miniDrag(where(e),e.mods.isShiftDown()))return;
    if(pinDrag>=0){
        float next=juce::jlimit(0.f,1.f,pinStart+(pinY-where(e).y)/(downShift?950.f:190.f));
        ses.setupByHand({0,pinLane,0},pinId,next);
        for(const auto& h:hits)if(h.kind==hStudio&&h.a==sPin&&h.b==pinDrag)dirty(h.r);
        return;
    }
    if(rhDrag>=0){rabbitMove(where(e));return;}
    if (eyeDrag != 0)
    {
        if (stage != nullptr)
        {
            const auto d = e.position - eyeLast;
            if (eyeDrag == 1) stage->turn (d.x, d.y); else stage->slide (d.x, d.y);
        }
        eyeLast = e.position;
        return;
    }
    const auto p = where (e);
    const float dx = p.x - drag.start.x, dy = drag.start.y - p.y;
    // (the hundred and thirty-seventh build) CONFIG put on another lane or effect while the hand drags one of its EQ points, its
    // low graph or one of its settings (a controller chose it): what the hand was doing is given up, not done to the other
    if ((drag.kind == hEq || drag.kind == hLow || drag.kind == hSetup || drag.kind == hCfgGraph || drag.kind == hCfgDisp || drag.kind == hMotEdit || drag.kind == hMotRoute)
        && (drag.cfgAt.kind != cfg.kind || drag.cfgAt.lane != cfg.lane || drag.cfgAt.slot != cfg.slot)) { drag.kind = 0; return; }
    if (drag.kind >= hMixSel && drag.kind <= hInsSetup) { rigDrag (dy); return; }
    switch (drag.kind)
    {
        case hLock: lockAt (drag.lane, drag.a, p.x, R (drag.v0, 0.0f, drag.g0, 1.0f)); break;
        case hHand: ses.handSet (drag.a, drag.v0 + dy / (e.mods.isShiftDown() ? 800.0f : 160.0f)); for (const auto& h : hits) if (h.kind == hHand && h.a == drag.a) dirty (h.r); if (three) showTags(); break;
        case hKnob: case hRead: case hSnapKnob:
        {
            const int ctl = drag.kind == hSnapKnob ? cx::kSnap + drag.a : drag.a;
            const auto& c = eng.control (ctl);
            float v;
            if (c.kind == Kind::List && c.steps() > 1) v = drag.v0 + std::round (dy / (c.steps() > 24 ? 3.0f : 14.0f)) / (float) (c.steps() - 1);       // (a long list: three pixels a place)
            else if (ctl == cx::kTempo) v = drag.v0 + dy * (e.mods.isShiftDown() ? 0.1f : 0.5f) / 140.0f;       // half a bpm a pixel
            else if (drag.kind == hSnapKnob && Session::isStack (drag.a))
            {
                // (a stack knob is turned finely unless SHIFT is held: its snapshots are close together on the turn, and a place
                // between two is something to find. It moves a click at a time of the E16's 127, so that the figure its tag
                // shows, AT, is a place either hand can come back to.)
                v = drag.v0 + dy / (e.mods.isShiftDown() ? 160.0f : 800.0f);
                v = std::round (juce::jlimit (0.0f, 1.0f, v) * 127.0f) / 127.0f;
            }
            else if(studioOn() && desk==dClosed && drag.kind==hSnapKnob && Session::isMacro(drag.a))
                v=drag.v0+dy/(std::max(1.f,gridMacros[(size_t)drag.a].getHeight()-28.f)*(e.mods.isShiftDown()?5.f:1.f));
            else v = drag.v0 + dy / (e.mods.isShiftDown() ? 800.0f : 160.0f);
            ses.userSet (ctl, v);
            if(studioOn() && desk==dClosed && drag.kind==hSnapKnob && Session::isMacro(drag.a)){gridWatchFaders();break;}
            if(studioOn()&&desk==dClosed&&drag.kind==hKnob){
                if(three&&stage!=nullptr)stage->kick();
                else for(const auto& h:hits)if(h.kind==hKnob&&h.a==ctl)dirty(h.r);
            }else if (drag.kind == hSnapKnob || ctl >= cx::kTempo) repaint();
            break;
        }
        case hEq:
        {
            // a band follows the hand: along the graph its frequency, up and down its gain (a cut's or a notch's width)
            if (! cfgOpen || ! eqPage() || drag.a < 0 || drag.a >= Engine::kEqBands || eqGraph.getWidth() < 2.0f) break;
            if (! drag.moved && std::max (std::abs (dx), std::abs (dy)) < 3.0f) break;
            drag.moved = true;
            auto band = eng.eqBand (eqLane(), drag.a);
            band.hz = Engine::eqHzOf (drag.v0 + dx / eqGraph.getWidth());
            if (Engine::eqHasGain (band.type))
            {
                const float db = drag.g0 + dy * kEqSpan / eqGraph.getHeight();
                if (const int knob = cfg.kind == 0 ? Engine::eqKnobOf (drag.a) : -1; knob >= 0) ses.userSet (cx::lane (cfg.lane, cx::kEqLow + knob), Engine::eqKnobPlace (db));     // (LOW, MID or HIGH: its knob)
                else band.db = db;
            }
            else band.q = Engine::eqQOf (drag.g0 + dy / 220.0f);
            eng.setEqBand (eqLane(), drag.a, band);
            cfgStale = true; ses.touch(); dirty (eqRect);
            break;
        }
        case hLow:
        {
            // this lane's pocket follows the hand: down, deeper (its DEPTH); right, longer (its SHAPE). Each is the lane's
            // knob where it has one for it, and its CONFIG's otherwise.
            if (! cfgOpen || cfg.kind != 0 || lowGraph.getWidth() < 2.0f) break;
            if (! drag.moved && std::max (std::abs (dx), std::abs (dy)) < 3.0f) break;
            drag.moved = true;
            const int l = cfg.lane;
            auto put = [&] (const char* id, float v)
            {
                if (id == nullptr) return;
                v = juce::jlimit (0.0f, 1.0f, v);
                for (int k = 0; k < kLaneKnobs; ++k)
                    if (const auto& kd = eng.laneKnob (l, k); kd.param != nullptr && String (kd.param) == id) { ses.userSet (cx::lane (l, k), v); return; }
                ses.setupByHand ({ 0, l, 0 }, id, v);
            };
            put (Engine::pocketDepthId (l), drag.v0 - dy / lowGraph.getHeight());
            put ("pocket_shape", drag.g0 + dx / lowGraph.getWidth());
            cfgStale = true; ses.touch(); dirty (eqRect);
            break;
        }
        case hPocket:
        {
            // the pocket follows the hand along the map (its HOME), and widens as the hand goes up (its WIDTH)
            if (! drag.moved && std::max (std::abs (dx), std::abs (dy)) < 4.0f) break;
            drag.moved = true;
            if (drag.axis == 0) drag.axis = std::abs (dx) >= std::abs (dy) ? 'h' : 'w';
            const R mr = pkMaps[(size_t) drag.a];
            if (drag.axis == 'h' && mr.getWidth() > 1.0f) ses.userSet (cx::pk (drag.a, 0), drag.v0 + dx * (float) Pockets::kBands / (mr.getWidth() * (float) (Pockets::kBands - 1)));
            else if (drag.axis == 'w') ses.userSet (cx::pk (drag.a, 1), drag.g0 + dy / (e.mods.isShiftDown() ? 800.0f : 160.0f));
            dirty (mr);
            break;
        }
        case hSetup:
            if (drag.a < (int) cfgParams.size())
            {
                const auto& sp = cfgParams[(size_t) drag.a];
                if (sp.kind == Kind::Toggle || sp.kind == Kind::Hold) break;
                if (std::abs (dy) > 3.0f) drag.moved = true;
                if (! drag.moved && sp.kind == Kind::List) break;       // (a menu pressed and not yet dragged: let go, it opens)
                const int nc = sp.choices.size();
                const float v = sp.kind == Kind::List && nc > 1 ? drag.v0 + std::round (dy / (nc > 24 ? 4.0f : 14.0f)) / (float) (nc - 1)
                                                               : drag.v0 + dy / (e.mods.isShiftDown() ? 800.0f : 160.0f);
                if(studioOn() && cfg.kind==0 && sp.id=="model" && juce::isPositiveAndBelow(cfg.lane,kLanes)
                   && eng.rh[cfg.lane].source.load()>=0) break;
                ses.setupByHand (cfg, sp.id, v);
                cfgStale = true;
                ses.touch();
                repaint();
            }
            break;
        case hDisplay:
            if (auto* pr = eng.processorFor (cfg)) { pr->mod().displayMouse (p, cfgDisplay, false); cfgStale = true; }
            dirty (cfgDisplay);
            break;
        case hMotEdit:
        {
            // DRAW: the stroke paints over what was between; otherwise the chosen point goes where the hand is (one undo a gesture)
            const R ed = motionLayout (cfgDisplay).edit;
            auto pts = motPts();
            const float t = motTAt (p.x, ed), v = motVAt (p.y, ed);
            if (motDraw)
            {
                if (! drag.fired) { motPushUndo(); drag.fired = true; }
                const float lo = std::min (motLastT, t), hi = std::max (motLastT, t);
                pts.erase (std::remove_if (pts.begin(), pts.end(), [&] (const sf::MotionPoint& q) { return (q.t > lo + 1.0e-5f && q.t < hi - 1.0e-5f) || std::abs (q.t - t) < 1.0e-4f; }), pts.end());
                if ((int) pts.size() < SFProcessor::kPatternPoints) pts.push_back ({ t, v, sf::SEG_LINEAR });
                motLastT = t;
                pts = sf::patternClean (pts);
                motPt = -1;
            }
            else if (motPt >= 0 && motPt < (int) pts.size())
            {
                if (! drag.fired) { motPushUndo(); drag.fired = true; }
                auto q = pts[(size_t) motPt];
                q.t = t; q.v = v;
                pts.erase (pts.begin() + motPt);
                pts.push_back (q);
                pts = sf::patternClean (pts);
                for (size_t i = 0; i < pts.size(); ++i) if (pts[i].t == q.t && pts[i].v == q.v) motPt = (int) i;
            }
            else break;
            drag.moved = true;
            eng.setMotionPattern (cfg, motSel(), pts); ses.touch(); dirty (cfgDisplay); repaint();
            break;
        }
        case hMotRoute:
            if (drag.b == 1)
            {
                const String aId = motId (motSel(), ("_r" + String (drag.a) + "_amt").toRawUTF8());
                const float fine = e.mods.isShiftDown() ? 0.2f : 1.0f;
                drag.moved = true;
                setNorm (aId, drag.v0 + fine * dy * 0.004f);
                tagParam = aId; tagAt = R (p.x - 6.0f, p.y - 6.0f, 12.0f, 12.0f);
                cfgStale = true; ses.touch(); repaint();
            }
            break;
        case hCfgDisp:
            if (drag.b >= 0 && drag.b < (int) dispHandles.size())
            {
                const auto hd = dispHandles[(size_t) drag.b];
                const float fine = e.mods.isShiftDown() ? 0.2f : 1.0f;
                drag.moved = true;
                if (hd.xId.isNotEmpty()) setNorm (hd.xId, drag.v0 + fine * dx * hd.xPer);
                if (hd.yId.isNotEmpty()) setNorm (hd.yId, drag.g0 + fine * dy * hd.yPer);
                // (the tag follows the point: the one the hand moved most)
                tagParam = hd.yId.isNotEmpty() && (hd.xId.isEmpty() || std::abs (dy) > std::abs (dx)) ? hd.yId : hd.xId;
                tagAt = R (p.x - 6.0f, p.y - 6.0f, 12.0f, 12.0f);
                cfgStale = true; ses.touch(); repaint();
            }
            break;
        case hCfgGraph:
            if (drag.a < (int) cfgPage.graphs.size() && drag.a < (int) cfgGraphRects.size() && drag.b >= 0)
            {
                // a graph's point: across its time (a quarter of the width a whole turn), up its level or place
                const auto pts = graphPoints (cfgPage.graphs[(size_t) drag.a].kind);
                if (drag.b >= (int) pts.size()) break;
                const auto& q = pts[(size_t) drag.b];
                const R gr = cfgGraphRects[(size_t) drag.a].reduced (6.0f, 6.0f);
                const float fine = e.mods.isShiftDown() ? 0.2f : 1.0f;
                drag.moved = true;
                if (q.xParam >= 0) ses.setupByHand (cfg, cfgParams[(size_t) q.xParam].id, juce::jlimit (0.0f, 1.0f, drag.v0 + fine * dx / std::max (1.0f, gr.getWidth() * 0.25f)));
                if (q.yParam >= 0) ses.setupByHand (cfg, cfgParams[(size_t) q.yParam].id, juce::jlimit (0.0f, 1.0f, drag.g0 + fine * dy / std::max (1.0f, gr.getHeight())));
                cfgStale = true; ses.touch(); repaint();
            }
            break;
        case hDepth:
            ses.knobs[(size_t) drag.a].depth = juce::jlimit (0.0f, 2.0f, drag.v0 + dy / 80.0f);
            ses.turnSnapKnob (drag.a, ses.value (cx::kSnap + drag.a));
            repaint();
            break;
        case hTieEd:        // (MODULE's editor: three points of the hand to a hundredth)
            if (drag.b >= 2) { shapeDrag (dx, dy, e.mods.isShiftDown()); break; }
            if (drag.b == 0 && ses.tieSet ({ 3, ses.moduleIndex(), selKnob }, drag.a, (int) std::lround (drag.v0 + dy / 3.0f))) repaint();
            break;
        case hTie:          // (three points of the hand to a hundredth)
            if (ses.tieSet (tiesAt(), drag.a, (int) std::lround (drag.v0 + dy / 3.0f))) repaint();
            break;
        case hArrBars:      // (ten points of the hand to a bar)
            if (drag.a < (int) ses.arrangement.size())
            {
                if (ses.arrangement[(size_t) drag.a].isBreak()) ses.arrSetBreak (drag.a, juce::jlimit (1, 64, (int) std::lround (drag.v0 + dy / 10.0f)));      // (a BREAK: ten points to a quarter of a bar)
                else ses.arrSet (drag.a, juce::jlimit (1, Session::kArrMaxBars, (int) std::lround (drag.v0 + dy / 10.0f)), -1);
                repaint();
            }
            break;
        case hArrMorph:
            if (drag.a < (int) ses.arrangement.size()) { ses.arrSet (drag.a, -1, juce::jlimit (0, 11, (int) std::lround (drag.v0 + dy / 22.0f))); repaint(); }
            break;
        case hArrTrans:     // (four points of the hand to a dB)
            if (! drag.moved && std::abs (dy) < 4.0f) break;
            drag.moved = true;
            if (drag.a < (int) ses.arrangement.size()) { ses.arrTransDb (drag.a, drag.b, (int) std::lround (drag.v0 + dy / 4.0f)); repaint(); }
            break;
        case hLen:
        {
            Pattern pat = ses.pattern (drag.lane);
            const int n = juce::jlimit (1, kMaxSteps, (int) std::lround (drag.v0 + dy / 3.0f));
            if (n != pat.length) { pat.length = n; ses.setPattern (drag.lane, pat); dirty (seqRect); }
            break;
        }
        case hStep:
        {
            if (! drag.moved && std::max (std::abs (dx), std::abs (dy)) < 5.0f) break;
            drag.moved = true;
            if (drag.axis == 0) drag.axis = std::abs (dy) >= std::abs (dx) ? 'v' : 'g';
            Pattern pat = ses.pattern (drag.lane);
            const int i = drag.a;
            if (i >= pat.length) break;
            auto& s = pat.steps[(size_t) i];
            if (! s.on) ses.lightStep (drag.lane, s);
            if (drag.axis == 'v') { s.vel = juce::jlimit (0.0f, 1.0f, drag.v0 + dy / 60.0f); ses.learnVelTouch (drag.lane, i); }
            else
            {
                // The gate follows the hand: a step's pitch is a step of gate. It stops at the step's own edge and at the
                // next lit step's edge; a little past that edge it is legato into that step.
                const float dist = (float) stepsToNext (pat, i);
                const float mx = drag.r0 == 1 ? dist + 0.25f : 1.0f;
                float gt = drag.g0 + dx / drag.stepPx;
                if (std::abs (gt - 1.0f) < 0.07f) gt = 1.0f;
                if (std::abs (gt - dist) < 0.07f) gt = dist;
                s.gate = juce::jlimit (0.15f, mx, gt);
            }
            if (drag.lane == ses.activeLane) ses.selStep = i;
            ses.setPattern (drag.lane, pat);
            dirty (seqRect);
            break;
        }
        case hCard: case hRowCard:
            // the library: a chip of the bin, or of the open stack's row, pressed and moved: it goes with the pointer until it is let go
            if (page != pLibrary) break;
            if (! drag.moved && std::max (std::abs (dx), std::abs (dy)) < 8.0f) break;
            drag.moved = true; carryAt = p;
            repaint();
            break;
        case hWell:
            // (the designer: a stack's pile, or a kept knob, carried from its pocket onto a place. The arrangement's page: a stack's pile, onto the arrangement)
            if (! ((page == pMacros && (drag.a == 1 || drag.a == 2)) || (page == pArrange && drag.a == 1))) break;
            if (! drag.moved && std::max (std::abs (dx), std::abs (dy)) < 8.0f) break;
            drag.moved = true; carryAt = p;
            repaint();
            break;
        case hPick: case hColCard:
            // a card beside the knob, pressed and moved: it goes with the pointer until it is let go (a chip of the rack, beside the arrangement too)
            if (page != pMacros && ! (page == pArrange && drag.kind == hPick)) break;
            if (! drag.moved && std::max (std::abs (dx), std::abs (dy)) < 8.0f) break;
            drag.moved = true; carryAt = p;
            repaint();
            break;
        default: break;
    }
}

void Screen::mouseUp (const juce::MouseEvent& e)
{
    if(killPressed){eng.holdTails=false;killPressed=false;repaint();return;}
    if(miniUp())return;
    if(pinDrag>=0){pinDrag=-1;return;}
    if(rhDrag>=0){rhDrag=-1;return;}
    if (eyeDrag != 0)
    {
        eyeDrag = 0;
        if (stage != nullptr) eyePose = stage->home();
        if (onLook) onLook();
        return;
    }
    release (&e);
}

// The hand is taken off (no mouse: a key pressed it, and nothing was carried).
void Screen::release (const juce::MouseEvent* e)
{
    mouseIsDown = false;
    if (drag.kind >= hMixSel && drag.kind <= hInsSetup) { rigUp(); drag.kind = 0; return; }
    if (drag.kind == hHold) ses.userSet (drag.a, 0.0f);
    // (FILL let go: the screen's hold on the lane it was pressed on, and only that; a controller's holds are its own)
    if (pbfDown >= 0)
    {
        // (a PBF4 button on the screen let go: its effect cut, or, a tap, the fader's next macro)
        if (pbfFired) eng.punchHold (pbfDown, false);
        else if (const int cyc = pbfDown >= 2 && rig() ? ses.seqCycle (pbfDown) : 0; cyc != 0)
        {
            // (a bank in SEQ: NOTE and OCTAVE, as the PBF4's are)
            if (cyc < 0) say (ses.seqNoteBank() < 0 ? "NOTE AND OCTAVE: THE LANE IN SEQ PLAYS NO NOTES" : "CHOOSE A LIT STEP FIRST");
            repaint();
        }
        else if (ses.macroNext (pbfDown) < 0) say ("NO OTHER MACRO ON FADER " + String (pbfDown + 1) + ": CHOOSE ONE IN ITS BANK, ON THE MODULE'S BENCH");
        pbfDown = -1; pbfFired = false;
        repaint();
    }
    if (drag.kind == hAct && drag.a == aFillLane && fillLanePressed >= 0) { eng.fillHoldLane (fillLanePressed, false, Engine::fillByScreen); fillLanePressed = -1; dirty (seqRect); }
    if (drag.kind == hAct && drag.a == aFillRig) { eng.fillHoldRig (false, Engine::fillByScreen); repaint(); }
    if (drag.holdId.isNotEmpty()) { eng.setSetup (drag.cfgAt, drag.holdId, 0.0f); drag.holdId = {}; }     // (let go where it was held, if CONFIG has moved on since)
    if (drag.kind == hDisplay) if (auto* pr = eng.processorFor (cfg)) pr->mod().displayMouseUp();
    // (a lane's CONFIG: a menu pressed and let go without a drag opens its list; pressed while its list was open, it stays shut)
    if (drag.kind == hSetup && ! drag.moved && drag.a < (int) cfgParams.size() && drag.a != cfgMenuClosed)
        if (const auto& sp = cfgParams[(size_t) drag.a]; sp.page >= 0 && sp.kind == Kind::List && ! sp.seg && ! (sp.w == 1 && sp.choices.size() == 2))
        openCfgMenu (drag.a);
    cfgStale = true;
    if (drag.kind == hStep && ! drag.moved && drag.lane == ses.activeLane) stepTap (drag.a);      // (a tap on a lane no longer shown: given up)
    if (drag.kind == hArrTrans && ! drag.moved && drag.a < (int) ses.arrangement.size()) { ses.arrTransStep (drag.a, drag.b); repaint(); }     // (pressed, not dragged)
    if (drag.kind == hAct && heldAct (drag.a) && ! drag.fired)
    {
        rackSay (drag.a == aDelete || drag.a == aOpenDelete ? "HOLD DELETE UNTIL IT IS FULL OF LIGHT: THEN IT IS DELETED" : drag.a == aNewTrack ? "HOLD NEW UNTIL IT IS FULL OF LIGHT: THEN THE RIG IS AS IT STARTS"
                                                              : "HOLD CLEAR UNTIL IT IS FULL OF LIGHT: THEN IT IS CLEARED");
        dirty (holdDirty);
    }
    if (page == pLibrary && drag.page == (int) page && (drag.kind == hCard || drag.kind == hRowCard))
    {
        if (drag.moved && e != nullptr) rackDrop (where (*e));
        else if (drag.kind == hRowCard)
        {
            // a chip of the open stack's row, pressed: it is the one in hand there, and is heard with the parts it takes; pressed again, it stops
            if (const auto pile = rowAt(); pile.what != 0 && drag.a < (int) ses.pileSnaps (pile).size())
            {
                const auto id = ses.pileSnaps (pile)[(size_t) drag.a];
                const auto keys = ses.pileKeysAt (pile, drag.a);
                rowSel = drag.a; handId = 0; selSnap = 0; nameIs (1, id);
                if (ses.cueing() == id) ses.cue (0);
                else { ses.cueWith (id, Session::scopeOf (keys & Session::kAllLanes), (keys & Session::kNotesKey) != 0 ? 1 : -1); heardSays (id, ses.cue (id)); }
            }
        }
    }
    if ((page == pMacros || (page == pArrange && (drag.kind == hPick || drag.kind == hWell))) && drag.page == (int) page && (drag.kind == hPick || drag.kind == hColCard || drag.kind == hWell))
    {
        if (drag.moved && e != nullptr) drop (where (*e));
        else if (drag.kind == hPick && drag.a < (int) ses.library.size())
        {
            // a snapshot of the list, pressed: it is the one in hand (its card shows the keys for its parts), and is heard
            // in the headphones with the parts that are lit; pressed again, it stops
            const auto id = ses.library[(size_t) drag.a].id;
            nameIs (1, id);
            if (id != handId) { handId = id; handParts = Session::kAllLanes; }
            if (ses.cueing() == id) ses.cue (0);
            else { if (handParts == Session::kAllLanes) ses.cueWith (0, Session::Scope()); else ses.cueWith (id, Session::scopeOf (handParts)); heardSays (id, ses.cue (id)); }
        }
        else if (drag.kind == hColCard)
        {
            const auto& snaps = ses.knobs[(size_t) selKnob].snaps;
            if (drag.a < (int) snaps.size())
            {
                colSel = drag.a;            // (the one TAKE OUT, EARLIER and LATER are for)
                const auto id = snaps[(size_t) drag.a];
                nameIs (1, id);
                const juce::uint32 lanes = ses.knobs[(size_t) selKnob].lanesAt ((size_t) drag.a) & Session::kAllLanes;
                if (ses.cueing() == id) ses.cue (0);
                else { ses.cueWith (id, Session::scopeOf (lanes)); heardSays (id, ses.cue (id)); }
            }
        }
    }
    if(studioOn() && desk==dClosed && (drag.kind==hKnob||drag.kind==hSnapKnob||drag.kind==hHand)){
        for(const auto& h:hits)if(h.kind==drag.kind&&h.a==drag.a)dirty(h.r);
        drag.kind=0;
        if(three)showTags();
        return;
    }
    drag.kind = 0;
    repaint();
}

void Screen::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (banksOn && page == pMain && ! mouseIsDown) if (const int sd = sideAt (where (e)); sd >= 0) sideTo (sd);
    if (const auto* h = hitAt (where (e)))
    {
        if (h->kind >= hMixSel && h->kind <= hSeqField) return;      // (THE RIG's: a step's double tap is counted as it is let go)
        // (a display's own: a sample's slice markers, put in and taken out)
        if (h->kind == hDisplay) { if (auto* pr = eng.processorFor (cfg)) pr->mod().displayDouble (where (e), cfgDisplay); ses.touch(); cfgStale = true; repaint(); return; }
        if (h->kind == hMotEdit)
        {
            // (the hundred and sixtieth build) a PATTERN's point double-clicked: taken out
            const R ed = motionLayout (cfgDisplay).edit;
            if (const int near = motNearest (where (e), ed); near >= 0)
            {
                auto pts = motPts();
                pts.erase (pts.begin() + near);
                motSet (pts, true);
                motPt = -1;
            }
            repaint();
            return;
        }
        if (h->kind == hMotRoute && h->b == 1)
        {
            const String aId = motId (motSel(), ("_r" + String (h->a) + "_amt").toRawUTF8());
            if (auto* pr = eng.processorFor (cfg)) if (const int i = pr->paramIndex (aId.toStdString()); i >= 0) setNorm (aId, pr->param (i)->getDefaultValue());
            cfgStale = true; ses.touch(); repaint();
            return;
        }
        if (h->kind == hLock) { ses.lockClear (ses.activeLane, h->a); repaint(); }      // (a step's LOCK double-clicked: it forgets all it learnt, and is OFF)
        else if (h->kind == hKnob && ses.lockTeaches (h->a)) { ses.lockForget (h->a); repaint(); }      // (a step at LEARN: it forgets that knob, which is the lane's again)
        else if (h->kind == hHand) { ses.handSet (h->a, ses.handHome (h->a)); dirty (h->r); }
        else if (h->kind == hKnob) ses.userSet (h->a, eng.control (h->a).def);
        else if (h->kind == hPocket) for (int k = 0; k < 2; ++k) ses.userSet (cx::pk (h->a, k), eng.control (cx::pk (h->a, k)).def);
        else if (h->kind == hEq && cfgOpen && eqPage())
        {
            if (h->a >= 0 && h->a < Engine::kEqBands)
            {
                // on a band: as it starts (a free one off; LOW, MID and HIGH flat, where they always were)
                eng.setEqBand (eqLane(), h->a, Engine::eqDefault (h->a));
                if (const int knob = cfg.kind == 0 ? Engine::eqKnobOf (h->a) : -1; knob >= 0) ses.userSet (cx::lane (cfg.lane, cx::kEqLow + knob), 0.5f);
            }
            else if (eqGraph.getWidth() > 2.0f)
            {
                // on the graph: the first band that is off is a bell there, as high as the hand
                const auto at = where (e);
                for (int b = 0; b < Engine::kEqBands; ++b)
                    if (eng.eqBand (eqLane(), b).type == Engine::eqOff)
                    {
                        Engine::EqBand band;
                        band.type = Engine::eqBell; band.q = 1.0f;
                        band.hz = Engine::eqHzOf ((at.x - eqGraph.getX()) / eqGraph.getWidth());
                        band.db = juce::jlimit (-18.0f, 18.0f, kEqTop - kEqSpan * (at.y - eqGraph.getY()) / eqGraph.getHeight());
                        eng.setEqBand (eqLane(), b, band);
                        eqSel = b;
                        break;
                    }
            }
            cfgStale = true; ses.touch(); dirty (eqRect);
        }
        else if (h->kind == hSnapKnob) ses.pressSnapKnob (h->a);       // press: its nearest snapshot becomes the base
        else if (h->kind == hDepth) { ses.knobs[(size_t) h->a].depth = 1.0f; ses.turnSnapKnob (h->a, ses.value (cx::kSnap + h->a)); }
        else if (recallHit (*h)) {}                                         // (a chip: two quick presses take it to the set)
        else if (h->kind == hArrBars) { if (h->a < (int) ses.arrangement.size() && ses.arrangement[(size_t) h->a].isBreak()) ses.arrSetBreak (h->a, 1); else ses.arrSet (h->a, 8, -1); }      // (eight bars; cut. A BREAK: a quarter of a bar)
        else if (h->kind == hArrMorph) ses.arrSet (h->a, -1, 0);
        else if (h->kind == hSetup && h->a < (int) cfgParams.size())
        {
            const auto& sp = cfgParams[(size_t) h->a];
            if (sp.kind == Kind::Knob || sp.kind == Kind::Bipolar || sp.kind == Kind::List) { ses.setupByHand (cfg, sp.id, sp.def); cfgStale = true; ses.touch(); }
        }
        repaint();
    }
}

// A chip to the set, as two quick presses take it (and SHIFT with RETURN, where the keyboard's mark is): one of the bin, one
// of the pile that is out in a row (with the parts it takes there), one seen in what is open. False: it is not such a chip.
bool Screen::recallHit (const Hit& h)
{
    if (h.kind == hCard && page == pLibrary) { act (aRecallCue); return true; }
    if (const auto pile = rowAt(); h.kind == hRowCard && pile.what != 0 && h.a < (int) ses.pileSnaps (pile).size())
    {
        handId = ses.pileSnaps (pile)[(size_t) h.a]; handParts = ses.pileKeysAt (pile, h.a) & Session::kAllLanes;
        act (aRecallCue);
        handId = 0;
        return true;
    }
    if (h.kind == hBenchChip && h.a < (int) ses.library.size()) { handId = ses.library[(size_t) h.a].id; handParts = (juce::uint32) h.b & Session::kAllLanes; act (aRecallCue); return true; }
    return false;
}

void Screen::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if(miniWheel(where(e),w,e.mods.isShiftDown()))return;
    if(studioOn() && !mouseIsDown && !ses.printing() && w.deltaY!=0){
        auto at=where(e);
        if(desk==dClosed&&studioMode==sPerform){
            for(int sd=0;sd<2;++sd)if(ledArea[sd].contains(at)){
                int lane=ses.seqLane(sd);
                if(lane<0)return;
                int last=std::max(0,(ses.pattern(lane).length+15)/16-4);
                auto& delta=wheelRows[sd];
                if(delta*w.deltaY>0)delta=0;
                delta-=w.deltaY;
                if(!w.isSmooth||std::abs(delta)>=.12f){
                    ledFirst[sd]=std::clamp(ledFirst[sd]+(delta>0?1:-1),0,last);
                    delta=0;repaint();
                }
                return;
            }
        }
        if(desk==dBrowser||desk==dRack||desk==dSong){
            // (R8) over the organizer, its snapshots; over the rest of a page, what that page lists
            const bool overOrg=desk==dBrowser?(at.x>458&&at.x<1548):at.x>2200-kOrgW;
            int which=overOrg?3:desk==dRack&&rackTab?2:0;
            gridAction(sDrawerPage,which*2+(w.deltaY<0?1:0));return;
        }
        int list=-1;
        if(studioSidebar[0].contains(at))
            list=studioMode==sArrange?0:studioMode==sLibrary?1:-1;
        if(studioSidebar[1].contains(at) && studioMode==sModules && !masterVisible())
            list=Session::isStack(selKnob)?3:2;
        if(list>=0){gridAction(sScroll,list*2+(w.deltaY<0?1:0));return;}
    }
    if (page == pArrange && where (e).x < 1146.0f) { arrScroll = std::max (0, arrScroll - (w.deltaY > 0 ? 1 : w.deltaY < 0 ? -1 : 0)); repaint(); return; }      // (its parts; the library beside them, below)
    if (page == pLibrary || page == pMacros || page == pArrange)
    {
        // over the rack, its pockets; in the library, over the open stack's row, its rows; elsewhere the chips listed (below)
        const auto at = where (e);
        const int by = w.deltaY > 0 ? -1 : w.deltaY < 0 ? 1 : 0;
        if (rackArea.contains (at)) { rackFirst = std::max (0, rackFirst + by); repaint(); return; }
        if (rackOpen() >= 2 && benchArea.contains (at)) { benchScroll = std::max (0, benchScroll + by); repaint(); return; }
        if (page == pMacros && ! tieEdArea.isEmpty() && tieEdArea.contains (at) && tieEdMost > 0) { tieEdScroll = juce::jlimit (0, tieEdMost, tieEdScroll + by); repaint(); return; }      // (the editor's ties)
        if (page == pLibrary && ! rowArea.isEmpty() && rowArea.contains (at)) { rowScroll = std::max (0, rowScroll + by); repaint(); return; }
    }
    if (page == pMacros && columnShown() && where (e).x >= kColX - 5.0f && where (e).x < kColX + 277.0f && where (e).y >= kColHead)
    {
        // (over the column: the column moves; over the library beside it, the library)
        colScroll = std::max (0, colScroll - (w.deltaY > 0 ? 1 : w.deltaY < 0 ? -1 : 0)); repaint(); return;
    }
    if (page == pLibrary || page == pMacros || page == pArrange) { libScroll = std::max (0, libScroll - (w.deltaY > 0 ? 1 : w.deltaY < 0 ? -1 : 0)); repaint(); return; }
    if (banksOn && page == pMain)
    {
        // THE BANKS: over a CONFIG or a column, that side's
        if (const int sd = sideAt (where (e)); sd >= 0) sideTo (sd);
    }
    if (cfgOpen && loadOpen && cfgRect.contains (where (e))) { loadScroll = std::max (0, loadScroll - (w.deltaY > 0 ? 3 : w.deltaY < 0 ? -3 : 0)); repaint(); return; }
    // (SF-000, the hundredth build) over a module's display that takes the wheel (SAMPLE's: it zooms)
    if (cfgOpen && ! loadOpen && ! cfgDisplay.isEmpty() && cfgDisplay.contains (where (e)))
        if (auto* pr = eng.processorFor (cfg)) if (pr->mod().displayWheel (where (e), cfgDisplay, w.deltaY)) { dirty (cfgDisplay); return; }
    if (cfgOpen && eqPage() && ! eqRect.isEmpty() && eqRect.contains (where (e)))
    {
        // over the EQ: the width of the band chosen (the one under the hand, if one is)
        if (const auto* at = hitAt (where (e)); at != nullptr && at->kind == hEq && at->a >= 0) eqSel = at->a;
        auto band = eng.eqBand (eqLane(), eqSel);
        if (band.type != Engine::eqOff && w.deltaY != 0.0f)
        {
            band.q = Engine::eqQOf (Engine::eqQPlace (band.q) + (w.deltaY > 0 ? 0.04f : -0.04f));
            eng.setEqBand (eqLane(), eqSel, band);
            cfgStale = true; ses.touch();
        }
        dirty (eqRect);
        return;
    }
    if (cfgOpen && cfgRect.contains (where (e))) return;        // (CONFIG's views are its three keys': the wheel moves nothing there)
    const auto* h = hitAt (where (e));
    if (h != nullptr && studioOn() && h->kind == hStudio && h->a == sMiniKnob && miniPanel != nullptr && w.deltaY != 0)
    {
        // (a notch is a click of the encoder: one of its 24 to the turn, which is one of a stack's 127)
        miniPanel->turn (h->b, (w.deltaY > 0 ? 1.0f : -1.0f) * (miniPanel->mode (h->b) == MiniPanel::stack ? 1.0f / 127.0f : 0.02f));
        miniTick();
        return;
    }
    if (h != nullptr && h->kind == hHand) { ses.handSet (h->a, ses.handAt (h->a) + (w.deltaY > 0 ? 0.02f : w.deltaY < 0 ? -0.02f : 0.0f)); dirty (h->r); return; }
    if (three && ! eyeLocked && stage != nullptr && (h == nullptr || ! (h->kind == hKnob || h->kind == hSnapKnob || h->kind == hRead)))
    {
        // the view is unlocked and the wheel is off the knobs: nearer or further
        stage->closer (w.deltaY * (w.isSmooth ? 6.0f : 2.5f));
        eyePose = stage->home();
        if (onLook) onLook();
        return;
    }
    if (h != nullptr)
        if (h->kind == hKnob || h->kind == hSnapKnob || h->kind == hRead)
        {
            const int ctl = h->kind == hSnapKnob ? cx::kSnap + h->a : h->a;
            const auto& c = eng.control (ctl);
            const float dir = w.deltaY > 0 ? 1.0f : w.deltaY < 0 ? -1.0f : 0.0f;
            const bool stackKnob = h->kind == hSnapKnob && Session::isStack (h->a);       // (a click of its 127 for each notch)
            const float step = c.kind == Kind::List && c.steps() > 1 ? 1.0f / (float) (c.steps() - 1) : ctl == cx::kTempo ? 1.0f / 140.0f : stackKnob ? 1.0f / 127.0f : 0.02f;
            ses.userSet (ctl, stackKnob ? std::round ((ses.value (ctl) + dir * step) * 127.0f) / 127.0f : ses.value (ctl) + dir * step);
            repaint();
        }
}

void Screen::mouseMagnify (const juce::MouseEvent&, float by)
{
    // two fingers apart on the trackpad: nearer (with the view unlocked)
    if (! three || eyeLocked || stage == nullptr || by <= 0.0f) return;
    stage->closer (std::log (by) / std::log (1.0f / 0.9f));
    eyePose = stage->home();
    if (onLook) onLook();
}

bool Screen::keyPressed (const juce::KeyPress& k)
{
    if (ses.printing()) { if (k == juce::KeyPress::escapeKey) { ses.printCancel(); repaint(); } return true; }      // (a print is being made: nothing else is taken)
    if (editor == nullptr && k.getKeyCode()==juce::KeyPress::F6Key) {
        if(studioOn()) gridAction(sTools); else setStudio(true);
        return true;
    }
    if (editor==nullptr && gridVisited && !studioOn() && k==juce::KeyPress::escapeKey && !loadOpen && cfgMenuOf<0 && ses.learning<0 && ses.arrEdit<0) { setStudio(true); return true; }
    if (editor==nullptr && studioOn() && searchFocus && gridQueryKey(k))return true;
    if (studioOn() && editor == nullptr && ! k.getModifiers().isCommandDown() && ! k.getModifiers().isCtrlDown() && ! k.getModifiers().isAltDown())
    {
        const int c = k.getKeyCode();
        if(c=='B'){gridAction(sTools);return true;}
        if(c==juce::KeyPress::escapeKey && desk!=dClosed){gridAction(sDone);return true;}
        if (c == juce::KeyPress::F1Key || c == juce::KeyPress::F2Key || c == juce::KeyPress::F3Key || c == juce::KeyPress::F4Key)
        { gridAction (c == juce::KeyPress::F1Key ? sPerform : c == juce::KeyPress::F2Key ? sDesign : c == juce::KeyPress::F3Key ? sModules : sArrange); return true; }
        if (c == 'O' && ! k.getModifiers().isShiftDown()) { gridAction (sOutput); return true; }
        if (k == juce::KeyPress::escapeKey && cfgMenuOf < 0 && !loadOpen)
        {
            if (studioMode==sDesign) { gridAction (sHome); return true; }

            if (ses.banks[1].target==kLanes) { gridAction(sOutput); return true; }
        }
    }
    if (k == juce::KeyPress::spaceKey) { act (aRun); return true; }
    // The 3D stage. 3: on and off. V: the next view (from above, the player's, from the corner).
    // K: unlock the view, so that a drag off the controls turns it, and lock it where it is put.
    // M: whether the eye goes to what a controller moves.
    if (k.getTextCharacter() == '3') { setThree (! wantThree); if (onLook) onLook(); return true; }
    if ((k.getTextCharacter() == 'b' || k.getTextCharacter() == 'B') && page == pMain) { setBanksView (! banksOn); say (banksOn ? "THE BANKS: LEFT AND RIGHT, EACH WITH ITS CONFIG" : "THE RIG"); if (onLook) onLook(); return true; }
    if (wantThree && (k.getTextCharacter() == 'v' || k.getTextCharacter() == 'V'))
    {
        eyePose = Stage::Pose();
        eyePose.view = stage != nullptr && stage->home().view >= 0 ? (stage->home().view + 1) % 3 : 1;
        eyePose.turn = eyePose.view == 2 ? -30.0f : 0.0f; eyePose.tilt = eyePose.view == 0 ? 89.9f : eyePose.view == 1 ? 56.0f : 31.0f;
        if (stage != nullptr) { stage->lookAt (nullptr); stage->setHome (eyePose, true); }
        followOn = false; eyeHeld = false;
        say (eyePose.view == 0 ? "FROM ABOVE" : eyePose.view == 1 ? "THE PLAYER'S VIEW" : "FROM THE CORNER");
        if (onLook) onLook();
        return true;
    }
    if (wantThree && (k.getTextCharacter() == 'k' || k.getTextCharacter() == 'K')) {
        eyeLocked = ! eyeLocked;
        if (stage != nullptr) eyePose = stage->home();
        say (eyeLocked ? "VIEW LOCKED" : "VIEW UNLOCKED.  DRAG OFF THE CONTROLS: TURN IT.  SHIFT-DRAG: SLIDE IT.  SCROLL: NEARER.  K: LOCK IT.");
        if (onLook) onLook();
        return true;
    }
    if (wantThree && (k.getTextCharacter() == 'm' || k.getTextCharacter() == 'M')) {
        eyeFollow = ! eyeFollow;
        if (! eyeFollow && stage != nullptr) { followOn = false; eyeHeld = false; stage->lookAt (nullptr); }
        say (eyeFollow ? "THE EYE FOLLOWS THE CONTROLLER" : "THE EYE STAYS HOME");
        if (onLook) onLook();
        return true;
    }
    if (k == juce::KeyPress::returnKey && ses.learning >= 0) { act (aLearnKeep); repaint(); return true; }
    if (k == juce::KeyPress::returnKey && editShown()) { act (aEditKeep); repaint(); return true; }
    if (k == juce::KeyPress::escapeKey)
    {
        if (page != pMain) setPage (pMain);
        else if (cfgOpen && loadOpen) { loadOpen = false; repaint(); }
        else if (cfgOpen) { cfgOpen = false; repaint(); }
        else if (three && eyeHeld) eyeHeld = false;                    // (the eye goes home)
        else if (onLeaveFullScreen) onLeaveFullScreen();
        return true;
    }
    if (k.getTextCharacter() == 'f' || k.getTextCharacter() == 'F') { if (onFullScreen) onFullScreen(); return true; }
    if (k.getTextCharacter() == 'l' || k.getTextCharacter() == 'L') { if (wantThree) setThree (false); setLit (! lit); if (onLook) onLook(); return true; }
    if (k.getTextCharacter() == 'i' || k.getTextCharacter() == 'I') { setInfo (! info); return true; }
    if (k.getTextCharacter() == 'h' || k.getTextCharacter() == 'H') { act (aPhones); return true; }
    if (k.getTextCharacter() == 't' || k.getTextCharacter() == 'T') { act (aTransFire); return true; }      // TRANSITION: FIRE
    if (k.getTextCharacter() == 'g' || k.getTextCharacter() == 'G') { act (aTransArm); return true; }       //             ARM
    if (k.getTextCharacter() == 'n' || k.getTextCharacter() == 'N') { act (aNotes); return true; }
    if (k.getTextCharacter() == 'p' || k.getTextCharacter() == 'P') { act (aPockets); return true; }
    if (k.getTextCharacter() == 'a' || k.getTextCharacter() == 'A') { act (aArrange); return true; }
    if (k.getTextCharacter() == 'd' || k.getTextCharacter() == 'D')
    {
        // the dark instrument, which is the lit skin's: from the flat drawing D goes to it
        if (! lit) { setLit (true); setDark (true); } else setDark (! dark);
        if (onLook) onLook();
        return true;
    }
    if (rackPage() && kbKey (k)) return true;                           // (where the rack is: the mark, and what is done where it stands)
    if (k == juce::KeyPress::leftKey)  { ses.page = std::max (0, ses.page - 1); repaint(); return true; }
    if (k == juce::KeyPress::rightKey) { ses.page = std::min (7, ses.page + 1); repaint(); return true; }
    if (k == juce::KeyPress::upKey || k == juce::KeyPress::downKey)
    {
        ses.bringLane (juce::jlimit (0, kLanes - 1, ses.activeLane + (k == juce::KeyPress::upKey ? -1 : 1)), 1);
        if (cfgOpen && cfg.kind < 2) { cfgStale = true; }
        repaint();
        return true;
    }
    // TAB: the next module comes to the front, in the order the screen has them (SHIFT: the one
    // before). C: CONFIG for what is in front, and shut again.
    if (k.getKeyCode() == juce::KeyPress::tabKey && page == pMain)
    {
        const auto all = ses.stops();
        const int at = juce::jmax (0, Session::stopIndex (all, ses.stopNow()));
        ses.bringStop (all[(size_t) juce::jlimit (0, (int) all.size() - 1, at + (k.getModifiers().isShiftDown() ? -1 : 1))], 1);
        repaint();
        return true;
    }
    if ((k.getTextCharacter() == 'c' || k.getTextCharacter() == 'C') && page == pMain) { ses.configOfFront (1); repaint(); return true; }
    return false;
}

// ------------------------------------------------------------------------------------ the keyboard, where the rack is
// The things the mark can stand on: what is pressed in the rack, and on its page.
bool Screen::kbIs (const Hit& h) const
{
    if (! rackPage()) return false;
    if (h.kind == hWell || h.kind == hBenchChip || h.kind == hModKnob) return true;
    if (page == pLibrary) return h.kind == hCard || h.kind == hRowCard || h.kind == hTie;
    if (page == pMacros) return h.kind == hPick || h.kind == hKnobCard || h.kind == hColCard;
    return h.kind == hPick || h.kind == hArrPart;
}

// What the mark is on: the thing under where it stands, or the nearest to there (a list has moved under it).
const Screen::Hit* Screen::kbItem() const
{
    const Hit* nearest = nullptr;
    float best = 1.0e12f;
    for (size_t i = hits.size(); i-- > 0;)
    {
        const auto& h = hits[i];
        if (! kbIs (h)) continue;
        if (h.r.contains (kbAt)) return &h;
        const float d = h.r.getCentre().getDistanceSquaredFrom (kbAt);
        if (d < best) { best = d; nearest = &h; }
    }
    return nearest;
}

// The next thing that way. One that is in line with where the mark is, if there is one: the nearest line of them, and the
// one of it most nearly opposite. Else (unless only one in line will do) the nearest of all that lie wholly that way.
const Screen::Hit* Screen::kbToward (const Hit& from, int dx, int dy, bool sameKind, bool inLineOnly) const
{
    const R cr = from.r;
    const Hit* inLine = nullptr; const Hit* any = nullptr;
    float bestLine = 1.0e12f, bestAny = 1.0e12f;
    for (const auto& h : hits)
    {
        if (! kbIs (h) || (sameKind && h.kind != from.kind) || h.r == cr) continue;
        const R r = h.r;
        const float gap = dx > 0 ? r.getX() - cr.getRight() : dx < 0 ? cr.getX() - r.getRight() : dy > 0 ? r.getY() - cr.getBottom() : cr.getY() - r.getBottom();
        if (gap < -4.0f) continue;          // (it must lie wholly that way)
        const float over = dx != 0 ? std::min (r.getBottom(), cr.getBottom()) - std::max (r.getY(), cr.getY()) : std::min (r.getRight(), cr.getRight()) - std::max (r.getX(), cr.getX());
        const float off = dx != 0 ? std::abs (r.getCentreY() - cr.getCentreY()) : std::abs (r.getCentreX() - cr.getCentreX());
        const float least = dx != 0 ? std::min (r.getHeight(), cr.getHeight()) : std::min (r.getWidth(), cr.getWidth());
        if (over >= 0.34f * least) { const float d = std::round (gap / 8.0f) * 4000.0f + off; if (d < bestLine) { bestLine = d; inLine = &h; } }
        else { const float d = gap + off * 2.0f; if (d < bestAny) { bestAny = d; any = &h; } }
    }
    return inLine != nullptr || inLineOnly ? inLine : any;
}

// The mark has come to a thing that is chosen where it stands (a chip of a pile, a tie, a part): it is the chosen one, as a
// press of the mouse makes it, so the keys on the page are for it too. Nothing is heard: RETURN is the press.
void Screen::kbChoose (const Hit& h)
{
    if (h.kind == hRowCard) { rowSel = h.a; handId = 0; selSnap = 0; }
    else if (h.kind == hTie) tieSel = h.a;
    else if (h.kind == hColCard) colSel = h.a;
    else if (h.kind == hArrPart) selPart = h.a;
}

void Screen::kbMove (int dx, int dy)
{
    const Hit* at = kbItem();
    if (at == nullptr) return;
    const Hit c = *at;
    const Hit* to = nullptr;
    if (dx != 0)
    {
        // (at the shelf's edges the pockets go by under the mark, as under the wheel: the bin stays where it is)
        if (c.kind == hWell && c.a != 0 && dx < 0 && rackFirst > 0)
            if (const Hit* l = kbToward (c, -1, 0, true, true); l == nullptr || l->a == 0 || l->a == 5) { --rackFirst; repaint(); return; }      // (the bin, and NEW STACK beside it, stay)
        to = kbToward (c, dx, 0, false, true);
        if (to == nullptr && c.kind == hWell && dx > 0) { ++rackFirst; repaint(); return; }      // (no further than there are pockets: the drawing sees to it)
        if (to == nullptr && c.kind != hWell)
        {
            // the end of a line of chips: on to the first of the line after it (back to the last of the one before)
            float bestY = 1.0e9f;
            for (const auto& h : hits)
            {
                if (h.kind != c.kind || ! kbIs (h)) continue;
                const float gap = dx > 0 ? h.r.getY() - c.r.getBottom() : c.r.getY() - h.r.getBottom();
                if (gap < -4.0f) continue;
                const float d = std::round (gap / 8.0f) * 4000.0f + (dx > 0 ? h.r.getX() : -h.r.getX());
                if (d < bestY) { bestY = d; to = &h; }
            }
        }
    }
    else
    {
        // within its own list first; at that list's edge the list goes by, where there is more of it; then on to whatever is that way
        to = kbToward (c, 0, dy, true, false);
        if (to == nullptr)
        {
            int* scroll = c.kind == hCard || c.kind == hPick ? &libScroll : c.kind == hRowCard ? &rowScroll : c.kind == hBenchChip || c.kind == hTie ? &benchScroll
                        : c.kind == hColCard ? &colScroll : c.kind == hArrPart ? &arrScroll : nullptr;
            const int far = c.kind == hCard || c.kind == hPick ? most.bin : c.kind == hRowCard ? most.row : c.kind == hBenchChip || c.kind == hTie ? most.bench : c.kind == hColCard ? most.col : most.arr;
            if (scroll != nullptr && (dy > 0 ? *scroll < far : *scroll > 0))
            {
                // (the list has gone by: what is under the mark now is the chosen one)
                *scroll += dy;
                layoutNow();
                if (const Hit* now = kbItem()) kbChoose (*now);
                repaint();
                return;
            }
            to = kbToward (c, 0, dy, false, false);
        }
    }
    if (to != nullptr) { kbAt = to->r.getCentre(); kbRect = to->r; kbChoose (*to); repaint(); }
}

// Pressed and let go, by a key: what a press of the mouse on it does.
void Screen::tap (const Hit& h)
{
    const Hit on = h;
    drag = {};
    mouseIsDown = true;
    downOn (on, on.r.getCentre());
    release (nullptr);
}

// The page laid out again with nothing drawn: every control's place as the page now stands. (A key is about to act on what
// the mark is on, and the page has changed since it was last drawn.)
void Screen::layoutNow()
{
    juce::Image none (juce::Image::ARGB, 1, 1, true, juce::SoftwareImageType());
    G g (none);
    g.reduceClipRegion (juce::Rectangle<int>());
    const bool was = collect;
    collect = true;
    drawAll (g);
    collect = was;
}

// A tie, a step less or more: a hundredth, or ten. Never nothing: on through it.
void Screen::tieStep (int i, int by)
{
    const auto ta = tiesAt();
    const auto ties = ses.ties (ta);
    if (i < 0 || i >= (int) ties.size()) return;
    tieSel = i;
    const int now = (int) std::lround (ties[(size_t) i].amount * 100.0f);
    int to = juce::jlimit (-100, 100, now + by);
    if (to == 0) to = by < 0 ? -1 : 1;
    ses.tieSet (ta, i, to);
}

// A key, on a page that has the rack. True: it was the rack's.
bool Screen::kbKey (const juce::KeyPress& k)
{
    const int code = k.getKeyCode();
    const auto ch = k.getTextCharacter();
    const bool shift = k.getModifiers().isShiftDown();
    const bool arrow = code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey || code == juce::KeyPress::upKey || code == juce::KeyPress::downKey;
    const bool tab = code == juce::KeyPress::tabKey, ret = code == juce::KeyPress::returnKey, back = code == juce::KeyPress::backspaceKey || code == juce::KeyPress::deleteKey;
    const bool add = ch == '=' || ch == '+', earlier = ch == '[' || ch == '{', later = ch == ']' || ch == '}';
    if (! (arrow || tab || ret || back || add || earlier || later)) return false;
    if (kbStale) layoutNow();               // (keys came faster than the page was drawn: where things are now)
    kbStale = true;
    const int way = earlier ? -1 : 1;
    if (tab)
    {
        // the next shelf (SHIFT: the one before), as its key pressed; the mark is on its first pocket
        const int to = (rackShelf + (shift ? 3 : 1)) % 4;
        for (const auto& h : hits) if (h.kind == hLibTab && h.a == to) { tap (h); break; }
        kbOn = true; kbSeek (hWell, 0);
        repaint();
        return true;
    }
    if (! kbOn)
    {
        if (arrow || ret)
        {
            // the mark comes out where the page is: on the pocket that is open (the bin, with nothing open). The next key moves or presses
            kbOn = true;
            const int open = rackOpen();
            const int index = open == 1 ? inAt() : open == 2 ? openKeptAt() : open == 3 ? openModAt() : open == 4 ? openArrAt() : 0;
            const Hit* start = nullptr;
            for (const auto& h : hits) if (h.kind == hWell && h.a == open && (open == 0 || h.b == index)) { start = &h; break; }
            if (start == nullptr) for (const auto& h : hits) if (h.kind == hWell && h.a == 0) { start = &h; break; }
            if (start != nullptr) { kbAt = start->r.getCentre(); kbRect = start->r; }
            repaint();
            return true;
        }
        // the mark is not out: the key is for what the mouse last chose (the chip in hand, the chip pressed in a pile, the tie, the part)
        if (page == pArrange)
        {
            if (add) { for (const auto& h : hits) if (h.kind == hPickAdd && h.a < (int) ses.library.size() && ses.library[(size_t) h.a].id == handId) { tap (h); break; } }
            else if ((earlier || later) && shift) act (earlier ? aArrCopyBefore : aArrCopyAfter);      // (SHIFT [ ]: COPY BEFORE, AFTER)
            else act (back ? aArrRemove : earlier ? aArrEarlier : aArrLater);
        }
        else if ((earlier || later) && tiesAt().what != 0 && tieSel >= 0) tieStep (tieSel, way * (shift ? 10 : 1));
        else act (add ? aRowAdd : back ? aRowOut : earlier ? aRowEarlier : aRowLater);
        repaint();
        return true;
    }
    if (arrow)
    {
        kbMove (code == juce::KeyPress::leftKey ? -1 : code == juce::KeyPress::rightKey ? 1 : 0, code == juce::KeyPress::upKey ? -1 : code == juce::KeyPress::downKey ? 1 : 0);
        return true;
    }
    const Hit* at = kbItem();
    if (at == nullptr) return true;
    const Hit c = *at;
    if (ret)
    {
        if (shift)
        {
            // (a chip of the bin: it is the one in hand first, as its first press of two makes it)
            if (c.kind == hCard && c.a < (int) ses.library.size())
                if (const auto id = ses.library[(size_t) c.a].id; id != handId) { handId = id; handParts = Session::kAllLanes; }
            if (! recallHit (c)) rackSay ("RECALL IS FOR A CHIP IN THE LIBRARY: THE MARK IS NOT ON ONE");
        }
        else tap (c);
        repaint();
        return true;
    }
    if (add)
    {
        // the chip the mark is on, into what the page is making: the pile that is out (the library), the chosen stack knob's
        // pile (the designer), the arrangement (beside it)
        if (c.kind == hCard && c.a < (int) ses.library.size())
        {
            const auto id = ses.library[(size_t) c.a].id;
            if (id != handId) { handId = id; handParts = Session::kAllLanes; }
            if (rowAt().what != 0) act (aRowAdd); else rackSay ("NO PILE IS OUT TO ADD IT TO: OPEN A STACK'S POCKET FIRST");
        }
        else if (c.kind == hPick)
        {
            for (const auto& h : hits) if (h.kind == hPickAdd && h.a == c.a) { tap (h); break; }
        }
        else rackSay ("ADD IS FOR A CHIP OF THE BIN OR OF AN OPEN STACK: THE MARK IS NOT ON ONE");
        repaint();
        return true;
    }
    if (back)
    {
        if (c.kind == hRowCard) { rowSel = c.a; handId = 0; act (aRowOut); }
        else if (c.kind == hTie) { tieSel = c.a; act (aRowOut); }
        else if (c.kind == hColCard) { colSel = c.a; act (aRowOut); }
        else if (c.kind == hArrPart) { selPart = c.a; act (aArrRemove); }
        else rackSay ("TAKE OUT IS FOR A CHIP OF A PILE, A TIE OR A PART: THE MARK IS NOT ON ONE");
        repaint();
        return true;
    }
    // [ and ]: earlier and later in its pile (the mark goes with it); a tie, a hundredth less or more (SHIFT: ten)
    if (c.kind == hRowCard)
    {
        rowSel = c.a; handId = 0;
        act (way < 0 ? aRowEarlier : aRowLater);
        if (const int line = rowSel / 6; line < rowScroll) rowScroll = line; else if (line > rowScroll + 1) rowScroll = line - 1;
        kbSeek (hRowCard, rowSel);
    }
    else if (c.kind == hColCard) { colSel = c.a; act (way < 0 ? aRowEarlier : aRowLater); kbSeek (hColCard, colSel); }
    else if (c.kind == hArrPart && shift) { selPart = c.a; act (way < 0 ? aArrCopyBefore : aArrCopyAfter); }      // (SHIFT [ ]: the part copied, into EDIT)
    else if (c.kind == hArrPart)
    {
        selPart = c.a;
        act (way < 0 ? aArrEarlier : aArrLater);
        if (const int line = selPart / 4; line < arrScroll) arrScroll = line; else if (line > arrScroll + 6) arrScroll = line - 6;
        kbSeek (hArrPart, selPart);
    }
    else if (c.kind == hTie) tieStep (c.a, way * (shift ? 10 : 1));
    else rackSay ("EARLIER AND LATER ARE FOR A CHIP OF A PILE, A TIE OR A PART: THE MARK IS NOT ON ONE");
    repaint();
    return true;
}

// The keyboard's mark: four yellow corners round the thing it is on.
void Screen::drawKb (G& g)
{
    if (! kbOn) { kbRect = {}; return; }
    if (collect)
    {
        if (kbSeekKind != 0)
        {
            for (const auto& h : hits) if (h.kind == kbSeekKind && h.a == kbSeekA && kbIs (h)) { kbAt = h.r.getCentre(); break; }
            kbSeekKind = 0;
        }
        const auto* h = kbItem();
        kbRect = h != nullptr ? h->r : R();
        if (h != nullptr) kbAt = h->r.getCentre();
    }
    if (kbRect.isEmpty() || ! vis (g, kbRect.expanded (12.0f))) return;
    // Four corners, not a ring: a whole ring round a pocket is what says it is open (green) or holds the chip in hand (yellow).
    // Yellow on a dark line, so that it reads on the light instrument's panel and on the dark one's.
    const R r = kbRect.expanded (6.0f);
    const float arm = juce::jlimit (9.0f, 22.0f, std::min (r.getWidth(), r.getHeight()) * 0.3f);
    juce::Path corners;
    for (int c = 0; c < 4; ++c)
    {
        const float x = (c & 1) ? r.getRight() : r.getX(), y = (c & 2) ? r.getBottom() : r.getY();
        const float sx = (c & 1) ? -1.0f : 1.0f, sy = (c & 2) ? -1.0f : 1.0f;
        corners.startNewSubPath (x + sx * arm, y);
        corners.lineTo (x, y);
        corners.lineTo (x, y + sy * arm);
    }
    g.setColour (Colour (0xff181918));
    g.strokePath (corners, juce::PathStrokeType (8.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (col::yellow);
    g.strokePath (corners, juce::PathStrokeType (4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void Screen::filesDropped (const juce::StringArray& files, int x, int y)
{
    if (files.size() == 0) return;
    // (the hundred and thirty-eighth build) a SONG file (the analysis made it of a track's stems), dropped anywhere: its chips
    // into the library, the song a new arrangement
    // (the hundred and seventy-sixth build) an exchange file (a module, an arrangement, snapshots: docs/authoring/EXCHANGE.md),
    // dropped anywhere: the instrument says what is in it and asks before it is taken into the library. Each of several, in turn.
    {
        bool any = false;
        for (auto& f : files) if (Session::exchangeNamed (juce::File (f))) { any = true; if (onExchangeFile) onExchangeFile (juce::File (f)); }
        if (any) return;
    }
    if (juce::File (files[0]).hasFileExtension ("sfsong"))
    {
        recNote = ses.importSong (juce::File (files[0]));
        recNoteAt = juce::Time::getMillisecondCounter();
        repaint();
        return;
    }
    const auto p = three && stage != nullptr ? (stage->unitsAt ({ (float) x, (float) y }) - pageAt()) / zoom() : logical ({ (float) x, (float) y });
    // TRANSITION: a file dropped on its lead-in or its hit is what that plays
    if (transShown())
        for (int slot = 0; slot < 2; ++slot)
            if (R (transX() + 176, slot == 0 ? 16.5f : 38.5f, 110, 20).contains (p))
            {
                const bool ok = ses.transLoad (slot, juce::File (files[0]));
                recNote = ok ? String (slot == 0 ? "LEAD-IN: " : "HIT: ") + juce::File (files[0]).getFileName().toUpperCase() : "COULD NOT READ " + juce::File (files[0]).getFileName().toUpperCase();
                recNoteAt = juce::Time::getMillisecondCounter();
                repaint();
                return;
            }
    // a part of the arrangement: a file dropped on its IN or its HIT is that part's own lead-in or hit
    if (page == pArrange)
    {
        for (auto& h : hits)
            if (h.kind == hArrTrans && h.r.contains (p))
            {
                const bool ok = ses.arrTransFile (h.a, h.b, juce::File (files[0]));
                recNote = ok ? String (h.b == 0 ? "LEAD-IN OF PART " : "HIT OF PART ") + String (h.a + 1) + ": " + juce::File (files[0]).getFileName().toUpperCase() : "COULD NOT READ " + juce::File (files[0]).getFileName().toUpperCase();
                recNoteAt = juce::Time::getMillisecondCounter();
                repaint();
                return;
            }
        return;
    }
    if (page != pMain) return;
    // Where it lands. An open CONFIG panel takes it for whatever that panel is set to (a lane, an
    // insert, a return). Else the panel under the pointer: a lane, an insert that takes files, the
    // returns (for SPACE). Anywhere else, the active lane.
    Engine::Target t { 0, ses.activeLane, 0 };
    if (cfgOpen && cfgRect.contains (p)) t = cfg;
    else
        for (size_t i = hits.size(); i-- > 0;)
        {
            const auto& h = hits[i];
            if (! h.r.contains (p)) continue;
            if (h.kind == hLanePanel) { t = { 0, h.a, 0 }; break; }
            if (h.kind == hDropFx)
            {
                const Engine::Target fx { h.a, ses.activeLane, h.b };
                if (eng.acceptsFiles (fx)) t = fx;
                break;
            }
        }
    const bool takes = eng.acceptsFiles (t);
    const bool ok = takes && eng.loadFiles (t, t.kind == 0 ? juce::StringArray (files[0]) : files);
    cfgOpen = false;
    openConfig (t);
    if (ok) { ses.loadedByHand (t); cfgNote = {}; cfgStale = true; }
    else if (! takes) cfgNote = t.kind == 0 ? "THIS LANE'S MODULE TAKES NO AUDIO FILE." : "THIS EFFECT TAKES NO AUDIO FILE.";
    else cfgNote = "COULD NOT READ " + juce::File (files[0]).getFileName().toUpperCase() + ". IF MACOS ASKED FOR ACCESS TO THE FOLDER, ALLOW IT AND DROP THE FILE AGAIN.";
    if (ok) ses.touch();
    repaint();
}

void Screen::beginEdit (R where, const String& initial, std::function<void (String)> done)
{
    editor = std::make_unique<juce::TextEditor>();
    editDone = std::move (done);
    const auto b = toCase (where).transformedBy (xf).getSmallestIntegerContainer();
    editor->setBounds (b);
    editor->setFont (fLegend.withHeight ((float) b.getHeight() * 0.8f));
    editor->setColour (juce::TextEditor::backgroundColourId, col::white);
    editor->setColour (juce::TextEditor::textColourId, col::black);
    editor->setColour (juce::TextEditor::highlightColourId, col::yellow);
    editor->setColour (juce::TextEditor::outlineColourId, col::black);
    editor->setColour (juce::TextEditor::focusedOutlineColourId, col::black);
    editor->setText (initial, false);
    editor->selectAll();
    editor->onReturnKey = [this] { endEdit (true); };
    editor->onEscapeKey = [this] { endEdit (false); };
    editor->onFocusLost = [this] { endEdit (true); };
    if (three && stage != nullptr)
    {
        // Over the 3D stage nothing of the screen's own can be drawn, so the box is a small window
        // of its own, put where the name is.
        const float pts = pointsPerUnit();
        juce::Rectangle<int> box (0, 0, juce::roundToInt (where.getWidth() * pts), juce::roundToInt (where.getHeight() * pts));
        box.setCentre (stage->pointsOf (where.getCentreX(), where.getCentreY(), Parts::kPlate).roundToInt());
        box = box.constrainedWithin (getLocalBounds());
        editor->setFont (fLegend.withHeight ((float) box.getHeight() * 0.8f));
        editor->addToDesktop (juce::ComponentPeer::windowIsTemporary);
        editor->setBounds (localAreaToGlobal (box));
        editor->setVisible (true);
        editor->toFront (true);
    }
    else addAndMakeVisible (*editor);
    editor->grabKeyboardFocus();
}

void Screen::endEdit (bool keep)
{
    if (editor == nullptr) return;
    auto ed = std::move (editor);
    auto fn = std::move (editDone);
    editDone = nullptr;
    if (keep && fn) fn (ed->getText());
    if (ed->isOnDesktop()) ed->removeFromDesktop(); else removeChildComponent (ed.get());
    repaint();
}

// What the top bar shows that can change without a hand on it: RUN and the tempo, under an outside clock.
String Screen::learnTitle() const
{
    if (ses.learning < 0) return {};
    const auto& kn = ses.knobs[(size_t) ses.learning];
    return "LEARNING " + String (ses.learning + 1) + (kn.name.isNotEmpty() ? " " + kn.name : String());
}

String Screen::editTitle() const
{
    if (ses.arrEdit < 0 || ses.arrEdit >= (int) ses.arrangement.size()) return {};
    const auto* sn = ses.findSnap (ses.arrangement[(size_t) ses.arrEdit].snap);
    // (short, and its name no wider than a card gives it: KEEP and DROP stand after it, before SNAPSHOT)
    String name = sn != nullptr ? sn->name : String();
    while (name.length() > 1 && tw (fLegend, name) > 150.0f) name = name.dropLastCharacters (1);
    return "EDIT " + String (ses.arrEdit + 1) + (name.isNotEmpty() ? " " + name : String());
}

float Screen::editKeysX() const
{
    return 23.0f + std::ceil (tw (fFlag, "SF-000")) + 28.0f + 12.0f + std::ceil (tw (fLegend, editTitle())) + 16.0f + 14.0f;
}

float Screen::learnKeysX() const
{
    return 23.0f + std::ceil (tw (fFlag, "SF-000")) + 28.0f + 12.0f + std::ceil (tw (fLegend, learnTitle())) + 16.0f + 14.0f;
}

juce::uint64 Screen::barNow() const
{
    const bool rec = recorder != nullptr && recorder->recording();
    const bool note = recNote.isNotEmpty() && juce::Time::getMillisecondCounter() - recNoteAt < recNoteMs();
    return (juce::uint64) (eng.isRunning() ? 1 : 0) | (juce::uint64) (eng.following() ? 2 : 0)
         | ((juce::uint64) (juce::uint32) std::lround (eng.target (cx::kTempo) * 14000.0f) << 2)
         | ((juce::uint64) (rec ? 1 + ((juce::int64) recorder->seconds() & 0xfffff) : 0) << 20)
         | ((juce::uint64) (rec && recorder->lostSeconds() > 0.0 ? 1 : 0) << 41) | ((juce::uint64) (note ? 1 : 0) << 42)
         | ((juce::uint64) (ses.learning + 1) << 43) | ((juce::uint64) ((ses.learning >= 0 ? ses.learnMoves() : 0) & 0xfff) << 48)      // (a knob being taught, and how many it has been shown)
         | ((juce::uint64) (ses.keyRoot() + 1) << 60);            // (KEY, when something other than the hand sets it)
}

// What the MASTER panel's meters and numbers show, to the pixel: it is drawn again only when this changes.
juce::uint64 Screen::metersNow() const
{
    juce::uint64 h = 1469598103934665603ull;
    auto add = [&h] (float v, float steps) { h = (h ^ (juce::uint64) (juce::int64) std::lround (std::max (-61.0f, v) * steps)) * 1099511628211ull; };
    for (auto& d : eng.laneDb) add (d.load(), 4.0f);
    add (eng.peakL.load(), 4.0f); add (eng.peakR.load(), 4.0f);
    add (eng.lufs.load(), 10.0f); add (eng.limGr.load(), 10.0f); add (eng.clipGr.load(), 10.0f);
    add (eng.hold() ? 100.0f + eng.heldDb() : eng.autoTrim.load(), 10.0f);
    add (eng.fault.load() ? 1.0f : 0.0f, 1.0f); add (eng.clipL.load() ? 1.0f : 0.0f, 1.0f); add (eng.clipR.load() ? 1.0f : 0.0f, 1.0f);
    add ((float) ses.activeLane, 1.0f);
    return h;
}

// ---------------------------------------------------------------------------------- the 3D stage
void Screen::settled() { if (! settledSaid) { settledSaid = true; if (onThreeSettled) onThreeSettled(); } }
void Screen::sayOnBar (const juce::String& words) { recNote = words; recNoteAt = juce::Time::getMillisecondCounter(); juce::Component::repaint(); }

// Asked for, in front of the player, and still not up after six seconds: it is not coming (a
// context that was made and never drew would otherwise be a black window for good). The lit
// skin comes back and says so. True: it gave up just now.
bool Screen::watchStart (juce::uint32 now, bool inFront)
{
    if (! wantThree || three || stage == nullptr || stage->state() != Stage::State::starting) { startingSince = 0; return false; }
    if (! inFront) { startingSince = 0; return false; }
    if (startingSince == 0) { startingSince = now; return false; }
    if (now - startingSince <= 6000) return false;
    stage->giveUp ("OpenGL did not start within six seconds");
    stageState();
    return true;
}

void Screen::setThree (bool on)
{
    wantThree = on;
    stageNote = {};
    if (on)
    {
        settledSaid = false; startingSince = 0;
        if (onThreeStarting) onThreeStarting();
        lit = true;
        if (stage == nullptr) { stage = std::make_unique<Stage> (eng); stage->onState = [this] { stageState(); }; }
        stage->setDark (stageDark());
        stage->setInk (ink, inkWeight);
        stage->setGlow (glowHue, glowBright, glowPulse);
        stage->setHome (eyePose, false);
        stage->attachTo (*this);
        stageState();
    }
    else
    {
        three = false;
        cancelPendingUpdate();
        if (stage != nullptr) stage->detach();
        settled();
        warm = false;
        setOpaque (true);
        juce::Component::repaint();
    }
}

void Screen::stageState()
{
    if (stage == nullptr || ! wantThree) return;
    if (stage->state() == Stage::State::failed)
    {
        // it could not start here: the lit skin stays, and says why
        stageNote = stage->whyNot();
        recNote = "3D COULD NOT START: " + stageNote.toUpperCase(); recNoteAt = juce::Time::getMillisecondCounter();        // (said on the bar, for a few seconds)
        wantThree = three = false;
        stage->detach();
        warm = false;
        juce::Component::repaint();
        if (onLook) onLook();
        settled();
        return;
    }
    if (stage->state() == Stage::State::running && three)
    {
        // (its picture was made again, as when the window moves to another screen: it is given everything again)
        sheetAll = true;
        refreshStage();
    }
    if (stage->state() == Stage::State::running && ! three)
    {
        three = true;
        sheetAll = true;
        for (int i = 0; i < cx::kCount; ++i) followWas[(size_t) i] = eng.stands (i);
        bySequencer.fill (false);
        followOn = false; tagsWere = {};
        refreshStage();
        say ("3D.  V: THE NEXT VIEW.  K: UNLOCK THE VIEW.  M: FOLLOW.  3: BACK.");
    }
}

Screen::Eye Screen::eye() const { return { stage != nullptr && wantThree ? stage->home() : eyePose, eyeLocked, eyeFollow }; }
void Screen::setEye (const Eye& e) { eyePose = e.pose; eyeLocked = e.locked; eyeFollow = e.follow; if (stage != nullptr) stage->setHome (eyePose, false); }

juce::Point<float> Screen::where (const juce::MouseEvent& e) const
{
    if (! three || stage == nullptr) return logical (e.position);
    // A knob in the hand turns by how far the hand has moved, as on the flat screen, however near
    // the eye is. Anything else is wherever the pointer is on the instrument.
    if (mouseIsDown && (drag.kind == hBankCell || drag.kind == hHand || drag.kind == hKnob || drag.kind == hRead || drag.kind == hSnapKnob || drag.kind == hDepth || drag.kind == hLen || drag.kind == hSetup || drag.kind == hCfgDisp || drag.kind == hArrBars || drag.kind == hArrMorph || drag.kind == hArrTrans || drag.kind == hTie || drag.kind == hTieEd))
        return drag.start + (e.position - pressAt) / std::max (0.05f, pointsPerUnit());
    return (stage->unitsAt (e.position) - pageAt()) / zoom();
}

void Screen::handleAsyncUpdate() { const watch::Doing doing ("the 3D stage's pictures made again"); refreshStage(); }

Screen::R Screen::panelOf (juce::Point<float> p) const
{
    R found;
    for (const auto& pl : recorded.plates)
        if (pl.r.contains (p) && pl.clip.has (p.x, p.y))
            found = pl.r.getIntersection (R::leftTopRightBottom (std::max (pl.clip.x0, 0.0f), std::max (pl.clip.y0, 0.0f), std::min (pl.clip.x1, vw()), std::min (pl.clip.y1, vh())));
    return found.isEmpty() ? R (p.x - 150.0f, p.y - 50.0f, 300.0f, 110.0f).getIntersection (R (0, 0, vw(), vh())) : found;
}

void Screen::followMoves()
{
    const watch::Doing doing ("the 3D stage following the knobs");
    if (stage == nullptr) return;
    const auto now = juce::Time::getMillisecondCounter();
    std::vector<R> direct, swept;
    for (const auto& h : hits)
    {
        if (h.kind != hKnob && h.kind != hSnapKnob) continue;
        const int ctl = h.kind == hSnapKnob ? cx::kSnap + h.a : h.a;
        if (ctl < 0 || ctl >= cx::kCount) continue;
        const auto i = (size_t) ctl;
        const float v = eng.stands (ctl);          // (not what MOTION adds: a wave on a snapshot knob moves lights, not the eye)
        const bool travelling = std::abs (v - followWas[i]) > 1.0e-4f || eng.isGliding (ctl);
        followWas[i] = v;
        const int by = ses.movedBy[i].load();
        const bool recent = now - ses.movedAt[i].load() < 900u;
        // a sequencer's own move is its own from its last message until the knob has come to rest
        if (by == 2 && recent) bySequencer[i] = true; else if (! travelling) bySequencer[i] = false;
        if (bySequencer[i] || ctl >= cx::kSnap) continue;       // (a snapshot knob itself: what it moves is what is shown)
        if (mouseIsDown && drag.kind == hKnob && drag.a == ctl) continue;       // (in the hand on the screen: the hand is already there)
        if (by == 1 && recent) direct.push_back (toCase(h.r));
        else if (travelling) swept.push_back (toCase(h.r));
    }
    // Something chosen from a controller or the keyboard (a page turned to, the wheel's second
    // press, TAB, CONFIG opened or shut): the eye goes to it and stays. (Not for the mouse: the
    // hand is already there. But a module the mouse brings to the front while the eye is held
    // is what it holds from then on.) While the pointer is up the eye is home, to show every
    // module; put down with nothing chosen, it goes back to what it held.
    if (ses.frontCount != frontSeen) { frontSeen = ses.frontCount; if (ses.frontBy != 0) { eyeHeld = true; heldBefore = true; } }
    if (ses.pointing != wasPointing)
    {
        wasPointing = ses.pointing;
        if (ses.pointing) { heldBefore = eyeHeld; eyeHeld = false; } else eyeHeld = heldBefore;
    }
    // several moving together with no hand on them: a snapshot. One or two under a hand on the controller: that module.
    const auto& use = swept.size() >= 3 ? swept : direct;
    const bool free = eyeFollow && eyeDrag == 0;
    R want;                                     // where the eye should be (empty: home)
    if (free && ! use.empty() && ! ses.pointing)
    {
        R box;
        for (const auto& r : use) { const R p = panelOf (r.getCentre()); box = box.isEmpty() ? p : box.getUnion (p); }
        box = box.expanded (10.0f).getIntersection (R (0, 0, vw(), vh()));
        // (nearly all of it, and home is a view of all of it: home)
        knobHas = ! (box.getWidth() * box.getHeight() > 0.7f * vw() * vh() && stage->home().view >= 0);
        knobAt = now; followAt = now;
        if (knobHas) want = box;
        // (a knob of what the eye already holds: it stays as it is, CONFIG and all)
        if (eyeHeld && page == pMain) if (const R held = frontBox(); ! held.isEmpty() && held.contains (box)) { want = held; knobHas = true; }
    }
    else if (free && ! ses.pointing && knobAt != 0 && now - knobAt <= 2200u) { if (knobHas) want = followBox; }       // (it stays a moment after the hand stops)
    else if (free && eyeHeld && ! ses.pointing && page == pMain) { knobAt = 0; want = frontBox(); }       // (looked at afresh each time: the rows travel for a moment after CONFIG opens or the lane changes)
    else knobAt = 0;
    if (want.isEmpty()) { if (followOn) { followOn = false; stage->lookAt (nullptr); } }
    else if (! followOn || want != followBox) { followBox = want; followOn = true; stage->lookAt (&want); }
}

void Screen::say (const String& words) { sayText = words; sayAt = juce::Time::getMillisecondCounter(); }

// A moved knob's tag: its name and where it is, its value as the engine reads it, and a bar for how far round it stands.
// A stack knob's says where it is among its snapshots instead: the one it has left and the one it is going toward (the
// way it was last turned), how far it is from the first to the second as a figure and as the bar, and ON with the bar
// full and green when it stands on one: the rig is then that snapshot, whole.
juce::Image Screen::tagPicture (int ctl)
{
    const bool cfgs = Session::isHandCfg (ctl);              // (Mini-J: a sampler's, on its track's bank: no control of the engine's)
    const auto kind = cfgs ? (ses.handBipolar (ctl) ? Kind::Bipolar : Kind::Knob) : eng.control (ctl).kind;
    String where, label; const char* what = nullptr;
    describe (ctl, where, label, what);
    if (! cfgs && ctl >= cx::kSnap) { label = ses.knobs[(size_t) (ctl - cx::kSnap)].name; where = "SNAPSHOTS"; }
    int ch = 0, num = 0;
    if (! cfgs && ccx::addressOf (ctl, ch, num)) where << (where.isEmpty() ? "" : "  ") << "CH " << ch << " CC " << num;
    String value = cfgs || ctl >= cx::kSnap ? String (juce::roundToInt (ses.handShown (ctl) * 100.0f)) : eng.valueText (ctl);
    float v = juce::jlimit (0.0f, 1.0f, ses.handShown (ctl));
    bool standing = false, way = false;
    int at = 0, count = 0, onPlace = -1; float whole = v;        // (a stack knob's: its own place, 0 to 127, and the whole turn)
    if (const int k = ctl - cx::kSnap; ! cfgs && k >= 0 && Session::isStack (k) && ! ses.stackCue)
        if (const auto w = ses.stackWay (k, v); w.to >= 0)
        {
            standing = w.on >= 0; way = true;
            // (the row under the bar is the knob itself, where the hand has left it; the bar is the sound, which MOTION may be swinging about that place)
            whole = juce::jlimit (0.0f, 1.0f, eng.target (ctl));
            at = juce::roundToInt (whole * 127.0f); count = w.count; onPlace = w.on;
            if (label.isEmpty()) label = "KNOB " + String (k + 1);
            // (N after a name: its notes come as the knob comes to it)
            const String to = w.toName + (w.notes ? " +N" : "");
            where = standing ? "ON " + to : (w.fromName.isNotEmpty() ? w.fromName + " > " : String ("TO ")) + to;
            value = standing ? String ("ON") : String (juce::jlimit (0, 99, juce::roundToInt (w.part * 100.0f)));
            v = standing ? 1.0f : w.part;
        }
    const String key = label + "|" + value + "|" + where + "|" + String (juce::roundToInt (v * 200.0f)) + (way ? "|AT " + String (at) + "|" + String (juce::roundToInt (whole * 400.0f)) + "/" + String (count) : String()) + (eng.isGliding (ctl) ? "g" : "");
    auto& pic = tagPics[ctl];
    if (pic.key == key && pic.image.isValid()) return pic.image;
    // (light on dark whatever the instrument: it floats over it)
    Colour accent = col::lit;
    for (const auto& k : recorded.knobs) if (k.ctl == ctl) accent = Colour (k.light);
    if ((! cfgs && eng.isGliding (ctl)) || standing) accent = col::green;
    if (accent != col::lit) accent = accent.withMultipliedSaturation (1.1f).withMultipliedBrightness (1.5f);
    const float s = stage != nullptr ? stage->tagScale() : 2.0f;
    // (a stack knob's: its second line names two snapshots and runs under the figure, so it is as wide as both; its bar is the point of it, and thicker)
    // (and under the bar its own row: AT and the knob's place of 127, then the whole turn, a post where each snapshot stands)
    const float wide = std::max (way ? 190.0f : 150.0f, std::max (tw (fLbl, label) + tw (fRead, value) + 44.0f, tw (fNote, where) + 24.0f + (way ? tw (fRead, value) + 14.0f : 0.0f))), tall = way ? 86.0f : 58.0f;
    juce::Image img (juce::Image::ARGB, juce::roundToInt (wide * s), juce::roundToInt (tall * s), true, juce::SoftwareImageType());
    {
        G g (img);
        g.addTransform (juce::AffineTransform::scale (s));
        const R b (0.5f, 0.5f, wide - 1.0f, tall - 1.0f);
        g.setColour (Colour (0xee0D0E0E)); g.fillRoundedRectangle (b, 4.0f);
        g.setColour (Colour (0x38D8D3C8)); g.drawRoundedRectangle (b, 4.0f, 1.0f);
        g.setColour (accent); g.fillRoundedRectangle (R (0.5f, 0.5f, wide - 1.0f, 2.5f), 1.2f);
        g.setColour (night::ink); g.setFont (fLbl); g.drawText (label, R (11, 9, wide - 22, 16), juce::Justification::centredLeft, false);
        g.setColour (night::dim); g.setFont (fNote.withHeight (11.5f)); g.drawText (where, R (11, 26, wide - 22, 13), juce::Justification::centredLeft, false);
        g.setColour (accent); g.setFont (fRead.withHeight (24.0f)); g.drawText (value, R (11, 7, wide - 22, 30), juce::Justification::centredRight, false);
        const float th = way ? 6.0f : 3.0f;
        const R track (11, way ? 46.0f : tall - 12.0f, wide - 22, th);
        g.setColour (Colour (0x30D8D3C8)); g.fillRoundedRectangle (track, th * 0.5f);
        const float lo = kind == Kind::Bipolar ? std::min (v, 0.5f) : 0.0f, hi = kind == Kind::Bipolar ? std::max (v, 0.5f) : v;
        g.setColour (accent); g.fillRoundedRectangle (R (track.getX() + track.getWidth() * lo, track.getY(), std::max (2.0f, track.getWidth() * (hi - lo)), th), th * 0.5f);
        // (a stack knob's: a post at each end, the snapshot left and the one ahead; the one ahead is lit once the knob stands on it)
        if (way)
        {
            g.setColour (night::dim); g.fillRect (R (track.getX() - 1.0f, track.getY() - 3.0f, 2.0f, th + 6.0f));
            g.setColour (standing ? accent : night::ink); g.fillRect (R (track.getRight() - 1.0f, track.getY() - 3.0f, 2.0f, th + 6.0f));
            // the knob's own place: the figure to come back to (the same whichever way the knob came), and where that is in the whole turn
            const float ry = 62.0f;
            const String fig (at);
            const auto fAt = fRead.withHeight (17.0f);
            g.setColour (night::dim); g.setFont (fNote.withHeight (10.5f)); g.drawText ("AT", R (11, ry + 3.0f, 16, 12), juce::Justification::centredLeft, false);
            g.setColour (night::ink); g.setFont (fAt); g.drawText (fig, R (28, ry - 2.0f, 40, 20), juce::Justification::centredLeft, false);
            const float fw = std::ceil (tw (fAt, "127"));
            g.setColour (night::dim); g.setFont (fNote.withHeight (10.5f)); g.drawText ("/127", R (28 + fw + 3.0f, ry + 3.0f, 30, 12), juce::Justification::centredLeft, false);
            const float mx = 28 + fw + 3.0f + std::ceil (tw (fNote.withHeight (10.5f), "/127")) + 10.0f;
            const R map (mx, ry + 8.0f, wide - 11.0f - mx, 2.0f);
            g.setColour (Colour (0x30D8D3C8)); g.fillRect (map);
            for (int i = 0; i < count; ++i)
            {
                const float px = map.getX() + map.getWidth() * Session::placeOf (i, count);
                g.setColour (i == onPlace ? accent : night::dim); g.fillRect (R (px - 0.75f, map.getY() - 3.0f, 1.5f, 8.0f));
            }
            const float hx = map.getX() + map.getWidth() * juce::jlimit (0.0f, 1.0f, whole);
            juce::Path tip; tip.addTriangle (hx - 4.0f, map.getY() - 9.0f, hx + 4.0f, map.getY() - 9.0f, hx, map.getY() - 2.5f);
            g.setColour (accent == col::lit ? night::ink : accent); g.fillPath (tip);
        }
    }
    pic.key = key; pic.image = img; pic.stamp = ++tagStamp;
    return img;
}

const Parts::Knob* Screen::gridAnchor(int ctl,R area) const
{
    const auto box=toCase(area);
    const Parts::Knob* best=nullptr;
    float distance=1.e9f;
    for(const auto& k:recorded.knobs){
        if(k.ctl!=ctl||!box.contains(k.cx,k.cy)||!k.clip.has(k.cx,k.cy))continue;
        float d=box.getCentre().getDistanceFrom({k.cx,k.cy});
        if(d<distance){best=&k;distance=d;}
    }
    return best;
}

void Screen::showTags()
{
    const watch::Doing doing ("the 3D stage's tags");
    if (stage == nullptr) return;
    const auto now = juce::Time::getMillisecondCounter();
    std::vector<Stage::Tag> out;
    String sig;
    tagsUp.clear();
    // knobs in the hand on the screen, or under a hand on the controller: the three moved last
    struct Moved { int ctl; R r; juce::uint32 at; };
    std::vector<Moved> moved;
    for (const auto& h : hits)
    {
        if (h.kind == hHand && mouseIsDown && drag.kind == hHand && drag.a == h.a && h.r.contains (drag.start)) { moved.push_back ({ h.a, h.r, now }); continue; }
        if (h.kind != hKnob && h.kind != hSnapKnob) continue;
        const int ctl = h.kind == hSnapKnob ? cx::kSnap + h.a : h.a;
        if (ctl < 0 || ctl >= cx::kCount) continue;
        const bool inHand = mouseIsDown && ((drag.kind == hKnob && drag.a == ctl) || (drag.kind == hSnapKnob && cx::kSnap + drag.a == ctl));
        const bool onController = ses.movedBy[(size_t) ctl].load() == 1 && now - ses.movedAt[(size_t) ctl].load() < 1300u;
        if(!inHand&&!onController)continue;
        if(inHand&&!h.r.contains(drag.start))continue;
        auto existing=std::find_if(moved.begin(),moved.end(),[&](auto& m){return m.ctl==ctl;});
        if(existing!=moved.end()){
            // A controller turn belongs to the physical module, even if also pinned.
            if(studioOn()&&!inHand&&(colRect[0].contains(h.r.getCentre())||colRect[1].contains(h.r.getCentre())))existing->r=h.r;
            continue;
        }
        moved.push_back ({ctl,h.r,inHand?now:ses.movedAt[(size_t)ctl].load()});
    }
    std::sort (moved.begin(), moved.end(), [] (const Moved& a, const Moved& b) { return a.at > b.at; });
    if (moved.size() > 3) moved.resize (3);
    // (the hundred and thirty-ninth build) a CONFIG control in the hand: its tag, as the panel's knobs have theirs
    if (mouseIsDown && (drag.kind == hSetup || drag.kind == hCfgDisp || drag.kind == hMotRoute) && tagParam.isNotEmpty() && ! tagAt.isEmpty() && cfgOpen)
    {
        Stage::Tag t;
        t.id = 90;
        t.image = setupTagPicture (tagParam);
        t.stamp = tagPics[-10].stamp;
        t.x = toCase(tagAt).getCentreX(); t.y = toCase(tagAt).getCentreY();
        t.height = stage->heightAt (t.x, t.y);
        t.reach = 13.65f;
        sig << "cfg:" << (int) t.stamp << ":" << juce::roundToInt (t.x) << "," << juce::roundToInt (t.y) << " ";
        out.push_back (std::move (t));
        if (moved.size() > 2) moved.resize (2);
    }
    // (the hundred and fifty-sixth build) a pattern's LENGTH in the hand, or changed from the Grid (the EF44 held and turned in SEQ):
    // its tag, on its lane's LENGTH key if one is drawn, else at the foot of the window
    {
        int lane = mouseIsDown && drag.kind == hLen ? drag.lane : -1;
        if (const int gl = ses.lenLane.load(); lane < 0 && gl >= 0 && now - ses.lenAt.load() < 1300u) lane = gl;
        if (lane >= 0 && lane < kLanes)
        {
            Stage::Tag t;
            t.id = 91;
            t.image = lengthTagPicture (lane);
            t.stamp = tagPics[-11].stamp;
            const Hit* at = nullptr;
            for (const auto& h : hits) if (h.kind == hLen && h.a == lane) at = &h;
            if (at != nullptr)
            {
                t.x = toCase(at->r).getCentreX(); t.y = toCase(at->r).getCentreY();
                t.height = stage->heightAt (t.x, t.y);
                t.reach = 13.65f;
            }
            else { t.place = Stage::Tag::fixed; t.px = { (float) getWidth() * 0.5f, (float) getHeight() - 76.0f }; }
            sig << "len:" << (int) t.stamp << ":" << juce::roundToInt (t.x) << "," << juce::roundToInt (t.y) << " ";
            tagsUp.push_back (-11);
            out.push_back (std::move (t));
            if (moved.size() > 2) moved.resize (2);
        }
    }
    for (const auto& m : moved)
    {
        Stage::Tag t;
        t.id = 100 + m.ctl;
        t.image = tagPicture (m.ctl);
        t.stamp = tagPics[m.ctl].stamp;
        const auto anchor=toCase(m.r).getCentre();
        t.x=anchor.x;t.y=anchor.y;t.height=stage->heightAt(t.x,t.y);t.reach=19.5f;
        if(auto* k=gridAnchor(m.ctl,m.r)){
            t.x=k->cx;t.y=k->cy;t.height=k->base+k->height();
            t.reach=k->pointer()?k->radius():(k->big?19.5f:13.65f);
        }
        sig << t.id << ":" << (int)t.stamp << "@" << t.x << "," << t.y << "," << t.height << " ";
        tagsUp.push_back (m.ctl);
        out.push_back (std::move (t));
    }
    // INFO's box, by the pointer
    if (info && hovering && ! mouseIsDown && tip.any)
    {
        const String key = tip.title + tip.body.joinIntoString ("|") + tip.midi.joinIntoString ("|");
        auto& pic = tagPics[-1];
        if (pic.key != key || ! pic.image.isValid())
        {
            const float s = stage->tagScale();
            const R b = tip.box;
            juce::Image img (juce::Image::ARGB, juce::roundToInt (b.getWidth() * s) + 2, juce::roundToInt (b.getHeight() * s) + 2, true, juce::SoftwareImageType());
            {
                G g (img);
                g.addTransform (juce::AffineTransform::translation (-b.getX(), -b.getY()).scaled (s));
                drawTip (g);
            }
            pic.key = key; pic.image = img; pic.stamp = ++tagStamp;
        }
        Stage::Tag t;
        t.id = 1; t.image = pic.image; t.stamp = pic.stamp; t.place = Stage::Tag::byPointer; t.px = hoverAt;
        sig << "tip:" << (int) t.stamp << ":" << juce::roundToInt (hoverAt.x) << "," << juce::roundToInt (hoverAt.y) << " ";
        tagsUp.push_back (-1);
        out.push_back (std::move (t));
    }
    // a line of words at the foot of the window, for a moment
    if (sayText.isNotEmpty() && now - sayAt < 3200u)
    {
        auto& pic = tagPics[-2];
        if (pic.key != sayText || ! pic.image.isValid())
        {
            const float s = stage->tagScale(), wide = tw (fLegend, sayText) + 36.0f, tall = 34.0f;
            juce::Image img (juce::Image::ARGB, juce::roundToInt (wide * s), juce::roundToInt (tall * s), true, juce::SoftwareImageType());
            {
                G g (img);
                g.addTransform (juce::AffineTransform::scale (s));
                g.setColour (Colour (0xee0D0E0E)); g.fillRoundedRectangle (R (0.5f, 0.5f, wide - 1.0f, tall - 1.0f), 4.0f);
                g.setColour (Colour (0x38D8D3C8)); g.drawRoundedRectangle (R (0.5f, 0.5f, wide - 1.0f, tall - 1.0f), 4.0f, 1.0f);
                g.setColour (night::ink); g.setFont (fLegend); g.drawText (sayText, R (0, 0, wide, tall), juce::Justification::centred, false);
            }
            pic.key = sayText; pic.image = img; pic.stamp = ++tagStamp;
        }
        Stage::Tag t;
        t.id = 2; t.image = pic.image; t.stamp = pic.stamp; t.place = Stage::Tag::fixed; t.px = { (float) getWidth() * 0.5f, (float) getHeight() - 22.0f };
        sig << "say:" << (int) t.stamp << " ";
        tagsUp.push_back (-2);
        out.push_back (std::move (t));
    }
    // the keyboard's keys, while INFO is on: a tag at the foot of the window, left or right
    if (info)
    {
        auto& pic = tagPics[-3];
        const auto kb = keysBox();
        if (! pic.image.isValid())
        {
            const float s = stage->tagScale();
            juce::Image img (juce::Image::ARGB, juce::roundToInt (kb.getWidth() * s), juce::roundToInt (kb.getHeight() * s), true, juce::SoftwareImageType());
            {
                G g (img);
                g.addTransform (juce::AffineTransform::scale (s));
                drawKeys (g, kb.withZeroOrigin(), true);
            }
            pic.key = "keys"; pic.image = img; pic.stamp = ++tagStamp;
        }
        Stage::Tag t;
        t.id = 3; t.image = pic.image; t.stamp = pic.stamp; t.place = Stage::Tag::fixed;
        const float half = kb.getWidth() * 0.5f + 16.0f;
        t.px = { keysRight ? (float) getWidth() - half : half, (float) getHeight() - 16.0f };
        sig << "keys:" << (keysRight ? 1 : 0) << " ";
        tagsUp.push_back (-3);
        out.push_back (std::move (t));
    }
    if (sig == tagsWere) return;        // nothing new: the stage has them
    tagsWere = sig;
    stage->setTags (std::move (out));
}

// The screen as it now stands, given to the stage: first the solid parts (one whole drawing of the
// screen with nothing drawn, only written down; it also lays out and gathers what the hand can
// touch), then the print (drawn for real, onto the sheet, where it has changed).
void Screen::refreshStage()
{
    // Capture bank changes before recording the frame consumes their revisions.
    if (studioOn() && desk==dClosed)
        for(int sd=0;sd<2;++sd)
            if(bankRevSeen[sd]!=ses.banks[sd].revision)sheetAll=true;
    if (! three || stage == nullptr) return;
    // (the outline look is drawn from the dark instrument: its parts are recorded and its sheet printed as the dark
    // one's, here and only here, whichever the lit skin is showing)
    struct AsDark { Screen& s; bool was; ~AsDark() { if (s.dark != was) { s.dark = was; s.skin.setDark (was); } } } asDark { *this, dark };
    if (ink != 0 && ! dark) { dark = true; skin.setDark (true); }
    // (Grid R9) The deck laid out anew (a lane's panel opened or shut, a page, a mode): the stage is given the new layout
    // once, whole (its shapes and their print together), and draws the way there itself: the controller block sliding to
    // its new place over the old picture, the rest going from the old picture to the new. Wiley, Dec 21: "The expand and
    // slide should be nice and smooth. As it stands now on the 3d, it seems to appear above the chassis ans the slides are
    // jerky", and Dec 22: "stuttery and the overlay flys in from off screen". Before, every frame of the way was the whole
    // screen written down, built and printed again, and the panel began outside the case.
    const bool moveNow = studioOn() && moveAsk;
    const auto blockWas = blockShown;
    struct Held { Stage* s; ~Held() { if (s != nullptr) s->hold (false); } } held { moveNow ? stage.get() : nullptr };
    if (moveNow) { moveAsk = false; stage->hold (true); sheetAll = true; }
    {
        juce::Image none (juce::Image::ARGB, 1, 1, true, juce::SoftwareImageType());
        G g (none);
        g.reduceClipRegion (juce::Rectangle<int>());
        recorded.clear();
        legendRects.clear();
        recorded.dark = dark;
        keepBoxes.clear();
        recording = true; collect = true;
        skin.setMode (Skin::Mode::record, &recorded);
        drawAll (g);
        skin.setMode (Skin::Mode::pictures);
        recording = false;
        if (zoom() != 1.0f)
        {
            recorded.place (zoom(), pageAt().x, pageAt().y);
            for (auto& r : legendRects) r = toCase (r);
            for (auto& r : keepBoxes) r = toCase (r);
        }
        recorded.settle();
        blockShown = studioOn() ? deckBlock : juce::Rectangle<float>();
        if (moveNow)
        {
            const bool slides = ! blockWas.isEmpty() && ! deckBlock.isEmpty() && blockWas.getPosition().getDistanceFrom (deckBlock.getPosition()) > 1.0f && moveSlides;
            if (slides) stage->moveBlock (toCase (deckBlock.expanded (7.0f, 6.0f)), (blockWas.getPosition() - deckBlock.getPosition()) * zoom(), kMoveMs);
            else stage->moveBlock ({}, {}, kFadeMs);
        }
        stage->setParts (recorded);
        // (the outline look keeps the colours of every display that shows colour, as the record pass drew them: the hundred and
        // fifty-eighth build. Before, two places at most, the side shown first's EQ and display filling both, so the other side's
        // EQ came out in the ink's one colour. Wiley, Dec 13: "the outline views still don't show full color on both EQs at the
        // same time. Any of the displays (EQ, groove, the config displays, etc.) that show color should be full color in all the
        // outline view modes. And both sides should always be full color active.")
        stage->keepColours (keepBoxes);
    }
    auto& img = stage->sheet();
    const juce::Rectangle<int> whole (0, 0, img.getWidth(), img.getHeight());
    juce::RectangleList<int> px;
    if (sheetAll) px.add (whole);
    else { px = sheetDirty; px.clipTo (whole); px.consolidate(); }
    sheetAll = false; sheetDirty.clear();
    if (px.isEmpty()) return;
    const double t0 = juce::Time::getMillisecondCounterHiRes();
    for (const auto& r : px) img.clear (r, juce::Colours::transparentBlack);
    {
        printing = true; collect = false;
        skin.setMode (Skin::Mode::print);
        // A fragmented software clip can rasterise paths over the entire
        // bounding box between distant meters. Keep small updates local.
        auto printRegion = [&](const auto& region){
            G g(img);
            g.reduceClipRegion(region);
            g.addTransform(juce::AffineTransform::scale(stage->sheetScale()));
            drawAll(g);
        };
        if(studioOn() && px.getNumRectangles()>1 && (desk==dClosed||desk==dSong)){
            for(auto box:px)printRegion(box);
        }else printRegion(px);
        skin.setMode (Skin::Mode::pictures);
        printing = false;
    }
    const double t1 = juce::Time::getMillisecondCounterHiRes();
    for (const auto& r : px) stage->sheetChanged (r);
    printMs = t1 - t0; sendMs = juce::Time::getMillisecondCounterHiRes() - t1;
}

void Screen::takeFinish()
{
    if (takeLane < 0) return;
    const int lane = takeLane; takeLane = -1;
    const bool cut = eng.takeWasCut();
    eng.takeStop();
    auto told = ses.recordInto (lane);
    if (cut) told = "THE AUDIO DEVICE STOPPED UNDER THE RECORDING: " + (told.isNotEmpty() ? told : String ("WHAT CAME IN BEFORE IT IS KEPT"));
    if (told.isNotEmpty())
    {
        recNote = told; recNoteAt = juce::Time::getMillisecondCounter();
        if (cfgOpen && cfg.kind == 0 && cfg.lane == lane) { cfgNote = told; loadOpen = false; }
    }
    cfgStale = true;
    if (onLook) onLook();
    repaint();
}

void Screen::timerCallback()
{
    // (R7) KILL is held only while a hand holds it. A let-go the window never heard of (the pointer taken by another
    // window, a touch that slid off the glass) left every tail effect passing dry until KILL was pressed again.
    if (killPressed && ! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown() && ! isMouseButtonDownAnywhere())
    { eng.holdTails = false; killPressed = false; repaint(); }
    if (studioOn()) gridTickUI();
    miniTick();
    ses.eqBankUp = rig();           // (THE RIG's one EQ is up: an EF44's press on the other bank's lane brings it there)
    const watch::Doing doing ("the screen's timer");
    // (the hundred and fifty-first build) a PBF4 button on the screen held a fifth of a second: its effect
    if (pbfDown >= 0 && ! pbfFired && (juce::int32) (juce::Time::getMillisecondCounter() - pbfDownAt) >= 200)      // (Grid::kFxHoldMs)
    {
        pbfFired = true;
        eng.punchHold (pbfDown, true, ses.transBars);
        repaint();
    }
    // THE BANKS: a bank moved by a controller (its lane, what it inspects, its EN16's page) is drawn at once
    if (banksOn && page == pMain)
        for (int b = 0; b < 2; ++b)
            if (const auto& bk = ses.banks[(size_t) b]; bk.revision != bankRevSeen[(size_t) b] || (bk.config ? bk.page : -1) != bankPageSeen[(size_t) b]) { repaint(); break; }
    // STEP REC (the hundred and thirty-fourth build): the strip counts in and along while a take is armed or made, and says
    // what it took when it ends
    if (eng.recState() != Engine::recIdle) dirty (seqRect);
    if (const int done = eng.recDone(); done != stepRecSeen)
    {
        stepRecSeen = done;
        const int nn = eng.recDoneNotes(), dl = eng.recDoneLane();
        const String name = dl >= 0 && dl < kLanes ? String (lanes()[(size_t) dl].name) : String();
        recNote = nn > 0 ? name + ": " + String (nn) + (nn == 1 ? " NOTE TAKEN, LOOPING" : " NOTES TAKEN, LOOPING") : nn == 0 ? "NOTHING PLAYED INTO " + name + ": ITS STEPS AS THEY WERE" : name + ": REC GIVEN UP, ITS STEPS AS THEY WERE";
        recNoteAt = juce::Time::getMillisecondCounter();
        dirty (seqRect); repaint();
    }
    // (the hundred and forty-eighth build) something that would have written NOTE REC's lane was refused: said
    if (const auto at = ses.recRefusedAt.load(); at != recRefusedSeen)
    {
        recRefusedSeen = at;
        const int l = ses.recRefusedLane.load();
        if (at != 0 && l >= 0 && l < kLanes) { recNote = "RECORDING: " + String (lanes()[(size_t) l].name) + "'S STEPS ARE THE TAKE'S. FINISH OR CANCEL IT FIRST"; recNoteAt = juce::Time::getMillisecondCounter(); repaint(); }
    }
    // (the workbench's status: its passing note gone by)
    if ((page == pLibrary || page == pMacros || page == pArrange) && stripNote && juce::Time::getMillisecondCounter() - recNoteAt >= recNoteMs()) repaint();
    // (the hundred and thirty-seventh build) a save that failed is said, and said again, until a save is made
    if (ses.saveFault.isNotEmpty() && (saveFaultSaid != ses.saveFault || juce::Time::getMillisecondCounter() - recNoteAt >= recNoteMs()))
    {
        saveFaultSaid = recNote = ses.saveFault; recNoteAt = juce::Time::getMillisecondCounter(); repaint();
    }
    else if (ses.saveFault.isEmpty()) saveFaultSaid = {};
    // RECORD (the hundred and thirty-second build): kept when it is full, when CONFIG shuts or goes to another panel;
    // while it takes, CONFIG's line says how long and how loud
    if (takeLane >= 0)
    {
        if (! eng.taking() || ! cfgOpen || cfg.kind != 0 || cfg.lane != takeLane) takeFinish();
        else
        {
            const float pk = juce::Decibels::gainToDecibels (eng.inputPeak(), -100.0f);
            takePeakDb = std::max (pk, takePeakDb - 1.5f);
            const String said = "RECORDING " + String (eng.takeSeconds(), 1) + " S   IN " + (takePeakDb <= -99.0f ? String ("SILENCE") : String ((int) std::lround (takePeakDb)) + " DB")
                              + (takePeakDb > -0.5f ? String ("   CLIPPING") : String()) + "   PRESS RECORD TO KEEP IT";
            if (said != cfgNote) { cfgNote = said; dirty (cfgRect); }
        }
    }
    // what a controller asked for: another screen; CONFIG opened, shut, or moved to another panel
    if (ses.wantShowing >= 0) { const int w = ses.wantShowing; ses.wantShowing = -1; if (w != (int) page && w <= (int) pArrange) setPage ((Page) w); }
    // A print: rendered here, a slice at a time, so the page can say how far it has got.
    if (ses.printing()) { ses.printStep (22.0); repaint(); }
    if (cfgOpen != cfgOpenSeen || cfg.kind != cfgSeen.kind || cfg.lane != cfgSeen.lane || cfg.slot != cfgSeen.slot)
    {
        if (cfgOpen) { cfgStale = true; cfgName = {}; cfgNote = {}; loadOpen = false; }
        cfgSeen = cfg; cfgOpenSeen = cfgOpen;
        repaint();
    }
    if (ses.cfgTouched.isNotEmpty()) { cfgName = ses.cfgTouched; ses.cfgTouched = {}; cfgStale = true; if (cfgOpen) dirty (cfgRect); }
    if (tapAct >= 0 && juce::Time::getMillisecondCounter() - tapAt >= kTapMs)
    {
        // the key an action pressed comes back up (in 3D only the parts are written down again: nothing is printed)
        tapAct = -1;
        if (three) triggerAsyncUpdate(); else juce::Component::repaint();
    }
    if (three) { followMoves(); showTags(); }
    if (three && ! settledSaid && stage != nullptr && stage->firstPictureSpread() != -1) settled();       // it is up and has drawn
    watchStart (juce::Time::getMillisecondCounter(), isShowing() && juce::Process::isForegroundProcess());
    if (lit && ! three && skin.settled()) { warm = false; repaint(); }     // the window has a new size and has held it: the pictures are made again for its pixels
    if (lit && ! three && ! warm && skin.ready() && ! mouseIsDown)
    {
        // CONFIG's plate and the cards of the other pages, made while nothing is waiting on them
        warm = true;
        skin.makePanel (554, 894, tone (col::grey));
        skin.makePanel (272, 66, tone (col::putty));
        skin.makePanel (272, 216, tone (col::putty));
    }
    // repaint what moved on its own: gliding knobs, the meters, the step that is playing
    bool ringsMoved = false;
    // The stage samples bound pointers directly from the engine. A glide
    // changes the printed LED colour only at its beginning and end.
    if(three && studioOn()){
        auto now=gridGliding;
        for(const auto& h:hits)if(h.kind==hKnob && juce::isPositiveAndBelow(h.a,cx::kCount)){
            now[h.a]=eng.isGliding(h.a);
            if(gridGliding[h.a]!=now[h.a])
                dirty(h.r.withSizeKeepingCentre(26,26).translated(0,-48));
        }
        gridGliding=now;
    }
    for (auto& h : hits)
        if (h.kind == hKnob || h.kind == hSnapKnob || h.kind == hToggle || h.kind == hHold)
        {
            if(studioOn() && desk==dClosed && h.kind==hSnapKnob && Session::isMacro(h.a))continue;
            const int ctl = h.kind == hSnapKnob ? cx::kSnap + h.a : h.a;
            if (ctl >= 0 && ctl < cx::kCount && shownOf (ctl) != lastShown[(size_t) ctl])
            {
                // (on the 3D stage a knob's lights are the drawing thread's own business, read from
                // the engine: nothing of the sheet or the record changes when one travels, so none
                // of either is made again. A snapshot gliding moves a hundred at once.)
                // (GLIDE is the one knob whose value is printed beside it, on the sheet: that is printed again, here as on the flat screen)
                if (three && h.kind==hKnob && ctl!=cx::kGlide
                    && (!studioOn() || (ctl!=cx::kTempo && gridAnchor(ctl,h.r)!=nullptr))) {
                    lastShown[(size_t)ctl]=shownOf(ctl);
                    ringsMoved=true;
                    continue;
                }
                if (three && h.kind == hKnob) ringsMoved = true;
                dirty (!studioOn() && ctl == cx::lane (ses.activeLane, cx::kSeqMute) ? seqRect : h.r.expanded (14, 6));       // a sequencer's mute greys its steps
            }
        }
    if (ringsMoved && stage != nullptr) stage->kick();
    // a take that ended by itself (the disk) says so
    if (recorder != nullptr)
        if (const bool r = recorder->recording(); r != recWas) { recWas = r; recNote = recorder->note(); recNoteAt = juce::Time::getMillisecondCounter(); }
    // CUE lit (on the module, in the designer, or by knob 4 of the E16) with nowhere for a cue to play: said, on the top
    // bar. And a stack knob come to a snapshot that has no sound kept with it: said too. (Otherwise the headphones
    // simply carry on as they were, and nothing says why.)
    // CONFIG's page on the E16: the panel shows that page's twelve at the top, as the E16's knobs have them
    if (ses.cfgE16Page != cfgE16Was)
    {
        cfgE16Was = ses.cfgE16Page;
        if (cfgOpen) { if (cfgE16Was >= 0) cfgSeek = cfgE16Was * e16::kCfgPer; dirty (cfgRect); }      // (the row its first knob is on comes to the top)
    }
    // A snapshot taken, by whatever hand (the SNAPSHOT key, S, the E16's 13 and 16 together): said on the top bar with
    // its name, for a few seconds. (The E16's own display says it only on firmware that shows the names it is sent.)
    if (ses.takes != takesWas)
    {
        takesWas = ses.takes;
        recNote = "SNAPSHOT TAKEN: " + ses.takenName; recNoteAt = juce::Time::getMillisecondCounter();
        dirty (R (8, 12, 1712, 52));
    }
    // KEY set, or a lane's KEY FOLLOW: the steps' notes read differently
    if (page == pMain && ses.keyMoves (ses.activeLane) != seqMovesWas) dirty (seqRect);
    if (ses.stackCue != cueLitWas)
    {
        cueLitWas = ses.stackCue;
        if (cueLitWas && ! eng.cueIsHeard()) { recNote = "CUE HAS NOWHERE TO PLAY. SETUP: TICK OUTPUTS 3 + 4 FOR THE HEADPHONES. OR H: PHONES ON ONE PAIR"; recNoteAt = juce::Time::getMillisecondCounter(); dirty (R (8, 12, 1712, 52)); }
    }
    if (ses.cueLacked != cueLackedWas)
    {
        cueLackedWas = ses.cueLacked;
        if (const auto* sn = cueLackedWas != 0 ? ses.findSnap (cueLackedWas) : nullptr)
        { recNote = "NO SOUND WAS KEPT WITH " + sn->name + " (TAKEN WITH THE CLOCK STOPPED): NOTHING TO HEAR"; recNoteAt = juce::Time::getMillisecondCounter(); dirty (R (8, 12, 1712, 52)); }
    }
    if (!studioOn() && barNow() != barSig) dirty (R (8, 12, 1712, 52));          // RUN and TEMPO, when an outside clock moves them; KEY; REC's time
    if (online != nullptr && page == pLibrary && online->stamp() != onlineStamp) dirty (R (23, 980, 1682, 110));    // what ONLINE has to say
    if (online != nullptr && loadAsked)
    {
        // LOAD, asked for from the snapshot module: its key is lit while it works, and what it did is said on the top bar (in full on the library screen)
        const bool busy = online->loading();
        if (busy != loadBusy) { loadBusy = busy; juce::Component::repaint(); }
        if (! busy && (loadSeen || online->loadLine() != loadWas))         // (done: it was seen at work, or was too quick to see and has said something new)
        {
            loadAsked = loadSeen = false;
            String said = online->loadLine();
            if (said.length() > 92) said = said.substring (0, said.substring (0, 74).lastIndexOfChar (' ')) + " (THE REST: LIBRARY)";
            sayOnBar (said);
        }
        loadSeen = loadSeen || busy;
    }
    const float want = cfgOpen && page == pMain ? 1.0f : 0.0f;
    if(studioOn())cfgT=want; // Grid uses its own lane transition.
    if (cfgT != want)
    {
        cfgT = want > cfgT ? std::min (want, cfgT + 0.2f) : std::max (want, cfgT - 0.2f);
        repaint();
    }
    // the rows travel to wherever CONFIG wants them, in step with its panel
    if (const float goal = slideGoal(); goal != slideTo) { slideFrom = slideX; slideTo = goal; slideT = 0.0f; }
    if(studioOn()){slideT=1.f;slideX=slideTo;}
    if (slideT < 1.0f)
    {
        slideT = std::min (1.0f, slideT + 0.2f);
        slideX = slideFrom + (slideTo - slideFrom) * slideT * slideT * (3.0f - 2.0f * slideT);
        repaint();
    }
    if (page == pArrange && arrangeSig() != arrSig) repaint();      // the part playing, the beat it is on, what the print last said
    if (page == pMain && ses.arrPlaying() != arrLit) { arrLit = ses.arrPlaying(); repaint(); }
    if (page == pMacros && motionSig() != motSig) repaint();       // MOTION turned from a controller: its words, and the marks on the knobs' cards
    // (the hundred and forty-fifth build) THE BANKS: the side not in hand is as alive as the one that is: its EQ drawn as the
    // lanes play, what it costs its lane, its mix page's meters (Wiley, Dec 9: "each side is always fully active")
    // (the hundred and sixty-seventh build) THE RIG has one EQ, in the centre, its owner's (eqSide), and the owner need not be
    // the side in hand: what follows looked for the EQ on the side in hand, found none there when the other side owned it, and
    // stopped the lanes being listened to (Wiley, Dec 14: "the eq displays nothing when left lanes are selected"). So here the
    // owner is "the side in hand" until this is done, and the other side has no EQ.
    const int sideInHand = cfgSide;
    const bool rigEqNow = rig() && page == pMain && (!studioOn() || (desk==dClosed && studioMode==sDesign));
    if (rigEqNow) sideTo (juce::jlimit (0, 1, eqSide));
    if (banksOn && page == pMain)
    {
        const int was = cfgSide;
        sideTo (1 - was);
        const bool eqShown = ! rigEqNow && cfgOpen && eqPage() && ! eqRect.isEmpty();
        const bool eqUp = eqShown && cfg.kind == 0;
        if (eqShown) dirty (eqRect);
        if (cfgOpen && cfg.kind == Engine::kMixPage) dirty (cfgRect);
        if (cfgOpen && ! cfgDisplay.isEmpty()) dirty (cfgDisplay);            // (its display: the wave, the synth, the sample)
        if (cfgOpen)
            if (auto* pr = eng.processorFor (cfg))
                if (const String st = pr->mod().statusLine(); st != cfgStatus) { cfgStatus = st; cfgStale = true; dirty (cfgRect); }
        const int want = eqUp ? cfg.lane : -1;
        if (eng.eqWatched (cfgSide) != want) eng.watchEq (want, cfgSide);
        eqCostShown = eqUp ? eng.eqCost (cfgSide) : 0.0f;
        sideTo (was);
        if (eqShown && ! eng.pocketsWatched()) eng.watchPockets (true);
    }
    // (the lane EQ's graph: POCKETS looks at the lanes while it is up, and it is drawn again as they play)
    {
        if (rigEqNow && eqRect.isEmpty()) eqRect = studioOn() ? studioEq : rigEq().reduced (5.0f);       // (not drawn yet: where it will be)
        const bool eqShown = rigEqNow || (page == pMain && cfgOpen && eqPage() && ! eqRect.isEmpty());       // (a lane's, or the master's on the mix page)
        const bool eqUp = eqShown && cfg.kind == 0;
        if (eng.pocketsWatched() != (page == pPockets || desk==dSpace || eqShown)) eng.watchPockets (page == pPockets || desk==dSpace || eqShown);
        if (eqShown) { eng.pocketsSeen (pkSeen); dirty (eqRect); }
        // (the mix page: its meters and its loudness move by themselves)
        if (page == pMain && cfgOpen && cfg.kind == Engine::kMixPage) dirty (cfgRect);
        // (and what the EQ costs the lane; or, with GROOVE up, every lane across the bar and the lane's pocket over it)
        const bool lowUp = eqUp && (lowView || (studioOn() && dualMeter));
        if (eng.eqWatched (banksOn ? cfgSide : 0) != (eqUp && ! lowView ? cfg.lane : -1)) eng.watchEq (eqUp && ! lowView ? cfg.lane : -1, banksOn ? cfgSide : 0);
        if (! banksOn && eng.eqWatched (1) >= 0) eng.watchEq (-1, 1);
        if (eng.lowWatched() != (lowUp ? cfg.lane : -1)) eng.watchLow (lowUp ? cfg.lane : -1);
        eqCostShown = eqUp && ! lowView ? eng.eqCost (banksOn ? cfgSide : 0) : 0.0f;
        if (eng.grooveWatched() != lowUp) eng.watchGroove (lowUp);
        if (lowUp)
        {
            for (int b = 0; b < Engine::kLowBins; ++b) lowPkSeen[(size_t) b] = eng.lowPocket (b);
            // GROOVE: a bar finished is taken (and again next time if one finished while it was copied); drawn a bar at a
            // time, and its pocket as it moves
            if (const auto d = eng.grooveDone(); d != grSeen)
            {
                if (grTake == nullptr) grTake = std::make_unique<Engine::GrooveCopy>();
                if (eng.grooveTake (*grTake) && grTake->bar >= 0) { grSeen = d; grooveTook(); }
            }
            // the sweep (Wiley, Dec 2: "could the graph drawl left to right along with the playhead, updating as it sweeps"):
            // while the rig runs, the bar going on up to where it has got, the bar before it from there on
            grSweeping = false;
            if (eng.isRunning())
            {
                if (grNow == nullptr) { grNow = std::make_unique<Engine::GrooveCopy>(); grView = std::make_unique<Engine::GrooveCopy>(); }
                double at = 0.0;
                if (eng.grooveNow (*grNow, at) && grNow->bar >= 0)
                {
                    const int upTo = juce::jlimit (0, Engine::kGrooveBins, (int) (at * Engine::kGrooveBins));
                    const Engine::GrooveCopy* before = grHist.empty() ? nullptr : grHist.back().get();
                    grView->bar = grNow->bar; grView->barMs = grNow->barMs;
                    for (int r = 0; r < Engine::kGrooveRows; ++r)
                        for (int b = 0; b < Engine::kGrooveBins; ++b)
                        {
                            const bool now = b < upTo;
                            grView->full[(size_t) r][(size_t) b] = now ? grNow->full[(size_t) r][(size_t) b] : before != nullptr ? before->full[(size_t) r][(size_t) b] : 0.0f;
                            grView->low[(size_t) r][(size_t) b] = now ? grNow->low[(size_t) r][(size_t) b] : before != nullptr ? before->low[(size_t) r][(size_t) b] : 0.0f;
                        }
                    grViewAt = at; grSweeping = true;
                }
                else if (grView != nullptr && grView->bar >= 0) grSweeping = true;     // (a bar finishing as it was copied: the last view, once more)
            }
        }
    }
    if (rigEqNow) sideTo (sideInHand);
    if (page == pPockets || desk==dSpace)
    {
        // each row's map is drawn again when a bar of it has moved by a pixel, or its pocket has
        eng.pocketsSeen (pkSeen);
        for (int q = 0; q < Pockets::kParts; ++q)
        {
            if (const auto sig = pocketSig (q); sig != pkSig[(size_t) q] && ! pkMaps[(size_t) q].isEmpty()) dirty (pkMaps[(size_t) q]);
            if (desk!=dSpace && q < kLanes && pkSaid[(size_t) q] != eng.target (cx::pk (q, 0)) + 2.0f * eng.target (cx::pk (q, 1))) dirty (R (82.0f, 217.0f + (float) q * 70.0f, 104.0f, 22.0f));
        }
        if (pkNote.isNotEmpty() && juce::Time::getMillisecondCounter() - pkNoteAt > 6000) { pkNote = {}; dirty (R (23, 78, 1682, 96)); }
    }
    if (page == pMain)
    {
        if (cfgOpen && ! cfgDisplay.isEmpty()) dirty (cfgDisplay);
        if (cfgOpen)
            if (auto* pr = eng.processorFor (cfg))
                if (const String st = pr->mod().statusLine(); st != cfgStatus) { cfgStatus = st; cfgStale = true; dirty (cfgRect); }     // an import finishing says so
        if (!studioOn() && metersNow() != meterSig) { dirty (masterRect); if (rig() && ! loudBarRect.isEmpty()) dirty (loudBarRect); }       // the meters, when a bar has moved by a pixel or a number has changed
        if (rig())
        {
            // (THE RIG: each strip's meter, when it has moved by a unit)
            for (int i = 0; i < 12; ++i)
            {
                if (mixMeterRect[(size_t) i].isEmpty()) continue;
                const int f = i < kLanes ? Session::surfaceOrder()[(size_t) i] : -1;
                const float db = f < 0 ? juce::jmax (eng.peakL.load(), eng.peakR.load()) : eng.mixDb[(size_t) f].load();
                const int px = (int) std::round (juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f) * (mixMeterRect[(size_t) i].getHeight() - 2.0f));
                if (px != mixMeterPx[(size_t) i]) dirty (mixMeterRect[(size_t) i]);
            }
        }
        // (each lane's loudness, in its title: a whole number, drawn again when it is another)
        for (int l = 0; l < kLanes; ++l)
        {
            const float lu = eng.laneLufs[(size_t) l].load();
            const int now = lu < -60.0f ? -70 : (int) std::lround (lu);
            if (now != laneLu[(size_t) l]) { laneLu[(size_t) l] = now; if (! laneLuRect[(size_t) l].isEmpty()) dirty (laneLuRect[(size_t) l]); }
        }
        const bool run = eng.isRunning();
        if (banksOn)
        {
            // (NOTE REC's and LIVE INPUT's words under each half: as they change, and as a message runs out)
            const auto nowMs = juce::Time::getMillisecondCounter();
            if (eng.recSaidCount() != recSaidSeen) { recSaidSeen = eng.recSaidCount(); recSaidAt = nowMs; }
            juce::int64 sig = (juce::int64) eng.recState() * 31 + eng.recLane() + 7 * (juce::int64) recSaidSeen + (nowMs - recSaidAt < 3000u ? 1000000 : 0);
            for (int l = 0; l < kLanes; ++l) sig = sig * 3 + (eng.liveInput (l) ? 1 : 0) + (eng.liveClosing (l) ? 2 : 0);
            sig = sig * 13 + eng.followLane() + (eng.recState() == Engine::recArmed ? (juce::int64) std::floor (eng.recHeardBeats() / kStepBeats) * 17 : 0);
            if (sig != recSig) { recSig = sig; for (auto& sr : seqRects) if (! sr.isEmpty()) dirty (sr); }
            // (the CUE STACK's row: as it moves, a cue is readied, a TAKE waits or is made, and as TAKE's word runs out)
            const juce::int64 cs = ((juce::int64) ses.cueCursor * 7919 + (juce::int64) ses.cueStack.size() * 131 + ses.readyCue.id * 3
                                   + (ses.takePending() ? 1 : 0) + (nowMs - ses.takeSaidAt < 3000u ? 2 : 0) + (juce::int64) ses.takeSaid * 17);
            if (cs != cueSig) { cueSig = cs; repaint(); }
        }
        {
            // (the hundred and forty-seventh build) the snapshot knobs whose sound is gliding: drawn green, and again as they stop
            int gm = 0;
            for (int k = 0; k < 16; ++k) if (ses.knobLive (k) && ses.knobGliding (k)) gm |= 1 << k;
            if (gm != glideMask) { glideMask = gm; repaint(); }
        }
        if ((run || wasRunning) && banksOn)
        {
            // (THE BANKS: each bank's steps, as its own lane's playing step moves)
            for (int sd = 0; sd < 2; ++sd)
            {
                const int lane = ses.banks[(size_t) sd].target;
                if (lane < 0 || lane >= kLanes || seqRects[(size_t) sd].isEmpty()) continue;
                const int len = std::max (1, ses.pattern (lane).length);
                const int now = run ? (int) (((juce::int64) std::floor (eng.songPos() / kStepBeats)) % len) : -1;
                if (!studioOn() && (now != seqLast[(size_t) sd] || run != wasRunning)) dirty (seqRects[(size_t) sd]);
            }
        }
        else if (run || wasRunning)
        {
            const int len = std::max (1, ses.pattern (ses.activeLane).length);
            const int now = run ? (int) (((juce::int64) std::floor (eng.songPos() / kStepBeats)) % len) : -1;
            if (now != lastStep || run != wasRunning) dirty (seqRect);
        }
        wasRunning = run;
        // (the hundred and fifty-seventh build) the steps as they are, whatever changed them: the Grid's SEQ (a step, its velocity,
        // note, octave, a tie, the length), the E16, a take. Drawn at once, not when the playhead next comes by. "The steps on screen
        // only update when the playhead sweeps passed, so no updated whne not playing and a lag when changing steps or notes. All
        // sequencer visualrs should be real time with the controls ... On both sequencers."
        {
            auto sigOf = [this] (int lane)
            {
                const Pattern p = ses.pattern (lane);
                juce::uint64 h = 1469598103934665603ull;
                auto mix = [&h] (juce::uint64 v) { h = (h ^ v) * 1099511628211ull; };
                mix ((juce::uint64) lane); mix ((juce::uint64) p.length); mix ((juce::uint64) (ses.selStep + 1)); mix ((juce::uint64) ses.activeLane);
                const int len = juce::jlimit (1, kMaxSteps, p.length);
                for (int i = 0; i < len; ++i)
                {
                    const auto& st = p.steps[(size_t) i];
                    mix ((juce::uint64) (st.on ? 1 : 0) | (juce::uint64) (st.lock ? 2 : 0) | ((juce::uint64) st.ratchet << 2) | ((juce::uint64) st.note << 5) | ((juce::uint64) st.octave << 9));
                    mix ((juce::uint64) std::lround (st.vel * 1000.0f) | ((juce::uint64) std::lround (st.gate * 1000.0f) << 16));
                    mix ((juce::uint64) std::lround (ses.stepVelPlayed (lane, i) * 250.0f));       // (and as the macro knobs have it now, a dark one too)
                }
                for (const auto& lk : p.locks) if (lk.step != 255) mix ((juce::uint64) lk.step | ((juce::uint64) lk.ctl << 8));
                return h;
            };
            if (banksOn)
            {
                for (int sd = 0; sd < 2; ++sd)
                {
                    const int lane = ses.banks[(size_t) sd].target;
                    const bool board = studioOn() && desk==dClosed && studioMode==sPerform && !ledArea[sd].isEmpty();
                    if (lane < 0 || lane >= kLanes || (!board && seqRects[sd].isEmpty())) continue;
                    if (const auto h = sigOf (lane); h != patSig[sd]) {
                        patSig[sd] = h;
                        if(!seqRects[sd].isEmpty())dirty(seqRects[sd]);
                        if(board)dirty(ledArea[sd]);
                    }
                }
            }
            else if (! seqRect.isEmpty())
                if (const auto h = sigOf (ses.activeLane); h != patSig[2]) { patSig[2] = h; dirty (seqRect); }
        }
    }
    if (mouseIsDown && drag.kind == hAct && drag.a == aRec && ! drag.fired && recorder != nullptr && recorder->recording()
        && juce::Time::getMillisecondCounter() - drag.t0 > 700)
    {
        drag.fired = true;
        recorder->stop();
        recWas = false; recNote = recorder->note(); recNoteAt = juce::Time::getMillisecondCounter();
        repaint();
    }
    // a key that is held: it is drawn again as it fills (the 3D stage lights the key itself), and when it is full what it does is done
    {
        const float f = mouseIsDown && drag.kind == hAct ? holdFill (drag.a) : 0.0f;
        if (f > 0.0f || holdLit)
        {
            dirty (holdDirty);
            if (stage != nullptr && three) stage->holdLight (holdRect, f);
            holdLit = f > 0.0f;
        }
    }
    if (mouseIsDown && drag.kind == hAct && drag.a == aClearKnob && ! drag.fired && juce::Time::getMillisecondCounter() - drag.t0 > kHoldMs)
    {
        drag.fired = true;
        const String was = ses.knobs[(size_t) selKnob].name;
        ses.knobClear (selKnob);
        colSel = -1;
        rackSay ("KNOB " + String (selKnob + 1) + (was.isNotEmpty() ? " (" + was + ")" : String()) + " HOLDS NOTHING NOW");
        repaint();
    }
    if (mouseIsDown && drag.kind == hAct && drag.a == aNewTrack && ! drag.fired && juce::Time::getMillisecondCounter() - drag.t0 > 700)
    {
        drag.fired = true;
        ses.newTrack();
        selSnap = 0; cfgStale = true;
        recNote = "A NEW TRACK: THE RIG AS IT STARTS. TEMPO AND THE SNAPSHOT MODULE ARE AS THEY WERE"; recNoteAt = juce::Time::getMillisecondCounter();
        repaint();
    }
    if (mouseIsDown && drag.kind == hAct && drag.a == aArrClear && ! drag.fired && juce::Time::getMillisecondCounter() - drag.t0 > 700)
    {
        drag.fired = true;
        while (! ses.arrangement.empty()) ses.arrRemove ((int) ses.arrangement.size() - 1);
        selPart = -1;
        repaint();
    }
    if (mouseIsDown && drag.kind == hAct && drag.a == aDelete && ! drag.fired && juce::Time::getMillisecondCounter() - drag.t0 > 700)
    {
        drag.fired = true;
        // (the hundred and forty-eighth build) deleted for good: only a chip that is archived and that nothing uses, with its sound
        const auto id = inspNow().chip;
        const auto* sn = ses.findSnap (id);
        const String name = sn != nullptr ? sn->name : String();
        String why;
        if (ses.deleteForGood (id, why)) { rackSay (name + " IS DELETED, WITH ITS SOUND"); if (handId == id) handId = 0; if (selSnap == id) selSnap = 0; }
        else rackSay ("NOT DELETED: " + why);
        repaint();
    }
    if (mouseIsDown && drag.kind == hAct && drag.a == aOpenDelete && ! drag.fired && juce::Time::getMillisecondCounter() - drag.t0 > 700)
    {
        drag.fired = true;
        rackOpenDo (4);
        repaint();
    }
}

// THE RIG (the hundred and sixty-second build): THE BANKS laid out as the hands have them. The handoff of Dec 13, its 10 to 12:
// "Twelve mixer faders at the top, in the same order as the three EF44 controllers", "A shared EQ/GROOVE area in the upper
// center", "The two 4x4 lane control banks on the left and right of the central performance module", "SEQ mode to turn the
// corresponding lane's 4x4 bank into its sequencer ... Remove the permanent sequencer strips", "Two always-visible CONFIG
// panels, one for each bank, with a fixed rectangle across pages". In the chassis's own units (1728 by 1117):
//
//      the bar                                     (as it was: 12 to 64)
//      MIX: twelve strips, KICK ... VOICE, MASTER  (16, 70, 1696, 124)
//      LEFT CONFIG  | MASTER, then EQ / GROOVE | RIGHT CONFIG        (y 206, 566 high; 554, 564, 554 wide)
//      LEFT 4x4     | THE PBF4                 | RIGHT 4x4           (y 784, 317 high)
//
// A bank is PERFORM (its lane's sixteen: the engine's eight, DECAY or GATE, DENSITY, FILTER, LEVEL, then SEND B, LOW, MID, HIGH;
// SEND A is the strip's), CONFIG (the sixteen of its EN16's CONFIG page) or SEQ (sixteen steps of its lane). One state, the
// session's, for the screen's hand and the EN16's (Session::Bank).

namespace
{
    // a HUE of the Grid's protocol as the screen draws it (sf000.lua's HUE: ROYGBIV, the five between, white)
    Colour hueColour (int h)
    {
        static const juce::uint32 c[13] = { 0xffff3030, 0xffff7a18, 0xffffd400, 0xff28d84a, 0xff2f74ff, 0xff6a3cff, 0xffb040ff,
                                            0xffff5a20, 0xff9be32a, 0xff1fd8a0, 0xff8a40ff, 0xffff3c8a, 0xffffffff };
        return Colour (c[juce::jlimit (0, 12, h)]);
    }
}

namespace
{
    // THE RIG's places, in its own units (Screen::zoom(): 2216 by 1432). CONFIG either side, as it was made; between them EQ /
    // GROOVE, MASTER, and the six modules as they sit on the table: three EF44s over EN16, PBF4, EN16.
    constexpr float kRgL = 20.0f, kRgR = 2196.0f, kRgTop = 78.0f, kRgBottom = 1404.0f;       // (the bar ends at 64; the page at 1424)
    constexpr float kRgCfgW = 554.0f, kRgCfgH = 608.0f, kRgGap = 12.0f;
    constexpr float kRgX0 = kRgL + kRgCfgW + 16.0f, kRgX1 = kRgR - kRgCfgW - 16.0f;
    constexpr float kRgColW = (kRgX1 - kRgX0 - 2.0f * kRgGap) / 3.0f;
    constexpr float kRgBankH = 377.0f, kRgMixH = 336.0f, kRgMasterH = 105.0f;
    constexpr float kRgBankY = kRgBottom - kRgBankH, kRgMixY = kRgBankY - kRgGap - kRgMixH, kRgMasterY = kRgMixY - kRgGap - kRgMasterH;
}

Screen::R Screen::rigMix()                  { return R (kRgX0, kRgMixY, kRgX1 - kRgX0, kRgMixH); }
Screen::R Screen::rigMixGroup (int g)       { return R (kRgX0 + (float) g * (kRgColW + kRgGap), kRgMixY, kRgColW, kRgMixH); }
Screen::R Screen::rigCfg (int side)         { return R (side == 0 ? kRgL : kRgR - kRgCfgW, kRgTop, kRgCfgW, kRgCfgH); }
Screen::R Screen::rigIns (int side, int slot)
{
    const float y0 = kRgTop + kRgCfgH + 6.0f, h = std::floor ((kRgBottom - y0 - 12.0f) / 3.0f);
    return R (side == 0 ? kRgL : kRgR - kRgCfgW, y0 + (float) slot * (h + 6.0f), kRgCfgW, h);
}
Screen::R Screen::rigBank (int side)        { return R (kRgX0 + (side == 0 ? 0.0f : 2.0f * (kRgColW + kRgGap)), kRgBankY, kRgColW, kRgBankH); }
Screen::R Screen::rigMaster()               { return R (kRgX0, kRgMasterY, kRgX1 - kRgX0, kRgMasterH); }
Screen::R Screen::rigEq()                   { return R (kRgX0, kRgTop, kRgX1 - kRgX0, kRgMasterY - kRgGap - kRgTop); }
Screen::R Screen::rigPbf()                  { return R (kRgX0 + kRgColW + kRgGap, kRgBankY, kRgColW, kRgBankH); }

void Screen::drawRig (G& g)
{
    if (insPick >= 0 && insPickLane != ses.banks[0].target && insPickLane != ses.banks[1].target) insPick = -1;      // (an insert's list, its lane no longer a bank's)
    bankCfgRect = { { rigCfg (0), rigCfg (1) } };
    colRect = { { rigBank (0), rigBank (1) } };
    // (a bank's CONFIG is its lane's: an insert's own panel is not opened from this page, and one a session or a controller left
    // open is put back)
    for (int b = 0; b < 2; ++b)
        if (const auto& bk = ses.banks[(size_t) b]; bk.inspect.kind == 1 && bk.target >= 0 && bk.target < kLanes) ses.inspectBank (b, { 0, bk.target, 0 });
    // (a bank in SEQ: its steps are its 4x4, drawn again as they change or the clock moves on)
    for (int s = 0; s < 2; ++s) seqRects[(size_t) s] = ses.seqLane (s) >= 0 ? rigBank (s) : R();
    syncBanks();
    if (collect) { masterRect = {}; for (auto& lr : laneLuRect) lr = {}; }
    rowsClip = R (8, 60, vw() - 16, vh() - 68);
    drawMixer (g, rigMix());
    {
        const R clipWas = rowsClip;
        rowsClip = rigMaster();
        skin.setClip (&rowsClip);
        drawRigMaster (g, rigMaster());
        rowsClip = rigPbf();
        skin.setClip (&rowsClip);
        drawRigPbf (g, rigPbf());
        rowsClip = clipWas;
        skin.setClip (nullptr);
    }
    const int was = cfgSide;
    for (int s : { 1 - was, was })
    {
        sideTo (s);
        const R r = rigCfg (s);
        if (collect || vis (g, r))
        {
            const juce::Graphics::ScopedSaveState state (g);
            g.reduceClipRegion (r.expanded (6.0f).getSmallestIntegerContainer());
            skin.setClip (&r);
            drawConfig (g, r);
            skin.setClip (nullptr);
        }
        // its lane's three inserts, each with all it has
        for (int sl = 0; sl < kSlots; ++sl)
        {
            const R ir = rigIns (s, sl);
            if (! collect && ! vis (g, ir.expanded (4.0f))) continue;
            const juce::Graphics::ScopedSaveState state (g);
            g.reduceClipRegion (ir.expanded (4.0f).getSmallestIntegerContainer());
            const R clipWas = rowsClip;
            rowsClip = ir;
            skin.setClip (&rowsClip);
            drawRigInsert (g, s, sl, ir);
            rowsClip = clipWas;
            skin.setClip (nullptr);
        }
        const R br = rigBank (s);
        if (collect || vis (g, br.expanded (4.0f)))
        {
            const juce::Graphics::ScopedSaveState state (g);
            g.reduceClipRegion (br.expanded (4.0f).getSmallestIntegerContainer());
            const R clipWas = rowsClip;
            rowsClip = br;
            skin.setClip (&rowsClip);
            drawBank (g, s, br);
            rowsClip = clipWas;
            skin.setClip (nullptr);
        }
    }
    // EQ / GROOVE in the centre, its owner's (the side last chosen on, or worked on by hand), drawn as that side's
    sideTo (juce::jlimit (0, 1, eqSide));
    drawRigEq (g, rigEq());
    sideTo (was);
    if (collect) seqRect = {};
}

// ------------------------------------------------------------------------------------------------------------- MIX
// Three EF44s, as they sit: KICK RUMBLE CH OH | CLAP PERC BASS LEAD | CHORD PAD VOICE MASTER. A strip is what the module has for
// it, where the hand finds it: its encoder (SEND A; MASTER's, the DUB return) over its fader (the mix's; MASTER's, the output)
// and its meter. Its name, between them: pressed, its lane for its bank (again: SEQ). Under the fader M and S, for the mouse.
void Screen::drawMixer (G& g, R r)
{
    if (off (g, r)) return;
    static const char* const groups[3] = { "EF44  MIX LEFT", "EF44  MIX CENTER", "EF44  MIX RIGHT" };
    for (int gi = 0; gi < 3; ++gi)
    {
        const R mr = rigMixGroup (gi);
        panel (g, mr, col::putty);
        hit (mr, hBlock);
        if (vis (g, R (mr.getX() + 10, mr.getY() + 5, 200, 16))) textRaw (g, groups[gi], R (mr.getX() + 10, mr.getY() + 5, 200, 16), fNote, tone (col::black).withAlpha (0.75f), juce::Justification::centredLeft);
        const float sw = (mr.getWidth() - 14.0f) / 4.0f;
        for (int k = 0; k < 4; ++k)
        {
            const int i = gi * 4 + k;
            const int target = i < kLanes ? Session::surfaceOrder()[(size_t) i] : (int) Session::kMasterTarget;
            drawMixStrip (g, target, R (mr.getX() + 8.0f + (float) k * sw, mr.getY() + 26.0f, sw - 2.0f, mr.getHeight() - 33.0f));
        }
    }
}

void Screen::drawMixStrip (G& g, int target, R r)
{
    if (! vis (g, r.expanded (4.0f)) && ! collect) return;
    const bool master = target == Session::kMasterTarget;
    const int bank = Session::bankOf (target);
    const auto& b = ses.banks[(size_t) juce::jmax (0, bank)];
    const bool chosen = bank >= 0 && b.target == target;
    const Colour hue = bank == 0 ? kLeftHue : kRightHue;
    // the encoder
    if (! master) control (g, cx::lane (target, cx::kSendA), r.getX(), r.getY(), r.getWidth(), col::blue, 40, 28.0f);
    else
    {
        const float cxm = r.getCentreX(), cym = r.getY() + 20;
        if (vis (g, R (r.getX(), r.getY(), r.getWidth(), 64)))
        {
            knobCtl = -1;
            knob (g, cxm, cym, 40, eng.mixFader (Engine::kMixDub), Kind::Knob, 0, col::blue);
            legend (g, cxm, r.getY() + 45, "DUB");
        }
        hit (R (cxm - 22, cym - 22, 44, 44), hMixFader, Engine::kMixDub, 1);
    }
    // its name: chosen, in its bank's colour
    const R nr (r.getX(), r.getY() + 68, r.getWidth(), 24);
    if (vis (g, nr))
    {
        if (chosen) { g.setColour (hue); g.fillRoundedRectangle (nr, 3.0f); }
        else window (g, nr, col::black);
        String t = master ? String ("MASTER") : String (lanes()[(size_t) target].name);
        auto f = fLbl;
        while (f.getHeight() > 10.0f && tw (f, t) > nr.getWidth() - 6.0f) f = f.withHeight (f.getHeight() - 0.5f);
        textRaw (g, t, nr, f, chosen ? col::black : col::lit);
    }
    hit (nr, hMixSel, target, 0);
    // the fader (the mix's own; MASTER: the output's), and its meter beside it
    const int f = master ? Engine::kMixFaders : target;
    const float v = master ? eng.outputMaster() : eng.mixFader (f);
    const R tr (r.getX() + 10, nr.getBottom() + 8, 34, r.getBottom() - nr.getBottom() - (master ? 12.0f : 42.0f));
    if (vis (g, tr))
    {
        const R slotR (tr.getCentreX() - 3.0f, tr.getY() + 8, 6, tr.getHeight() - 16);
        g.setColour (tone (col::black).withAlpha (0.75f)); g.fillRoundedRectangle (slotR, 2.5f);
        if (! master)
        {
            const float uy = slotR.getBottom() - Engine::kMixUnity * slotR.getHeight();
            g.setColour (tone (col::black)); g.fillRect (R (tr.getX() + 1, uy - 0.5f, tr.getWidth() - 2, 1.0f));
        }
        const float cy = slotR.getBottom() - juce::jlimit (0.0f, 1.0f, v) * slotR.getHeight();
        const R capR (tr.getX(), cy - 8, tr.getWidth(), 16);
        key (g, capR, eng.mixGliding (f) ? col::green : col::white, 2.0f);
        g.setColour (tone (col::black)); g.fillRect (R (capR.getX() + 4, capR.getCentreY() - 0.5f, capR.getWidth() - 8, 1.0f));
    }
    hit (tr, hMixFader, f, 0);
    {
        const R mr (tr.getRight() + 8, tr.getY() + 8, 8, tr.getHeight() - 16);
        const int mi = master ? 11 : juce::jlimit (0, 10, (int) (std::find (Session::surfaceOrder().begin(), Session::surfaceOrder().end(), target) - Session::surfaceOrder().begin()));
        const float db = master ? juce::jmax (eng.peakL.load(), eng.peakR.load()) : eng.mixDb[(size_t) f].load();
        const float h = std::round (juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f) * mr.getHeight());
        if (collect) mixMeterRect[(size_t) mi] = mr.expanded (1.0f);
        if (vis (g, mr))
        {
            mixMeterPx[(size_t) mi] = (int) h;
            g.setColour (glass (col::black)); g.fillRect (mr);
            g.setColour (db > -1.0f ? col::red : db > -9.0f ? col::amber : col::green);
            g.fillRect (R (mr.getX(), mr.getBottom() - h, mr.getWidth(), h));
        }
    }
    // M and S
    if (! master)
    {
        const float kw = (r.getWidth() - 4.0f) * 0.5f;
        const int ctls[2] = { cx::lane (target, cx::kMute), cx::lane (target, cx::kSolo) };
        for (int k = 0; k < 2; ++k)
        {
            const R kr (r.getX() + 1 + (float) k * (kw + 2), r.getBottom() - 26, kw, 26);
            const bool on = eng.shown (ctls[k]) > 0.5f;
            const Colour fill = on ? (k == 0 ? col::amber : col::green) : col::putty;
            if (vis (g, kr))
            {
                String letter (k == 0 ? "M" : "S");
                if (int ch = 0, num = 0; info && ccx::addressOf (ctls[k], ch, num)) letter = String (num);
                key (g, kr, fill, 2.0f, on);
                textRaw (g, letter, kr, fLbl, inkOn (cap (fill), col::black));
                if (seen (g, kr)) lastShown[(size_t) ctls[k]] = eng.shown (ctls[k]);
            }
            hit (kr.expanded (1), hToggle, ctls[k]);
        }
    }
    if (chosen && vis (g, r.expanded (4.0f))) { g.setColour (hue); g.drawRoundedRectangle (r.expanded (3.0f, 3.5f), 5.0f, 2.5f); }
}

// -------------------------------------------------------------------------------------------------------- A BANK
// An EN16, as it sits: sixteen knobs, four by four. Over them, small: whose it is and its lane; PERFORM or SEQ (a key); and for
// the mouse the lane before and the lane after.
void Screen::drawBank (G& g, int side, R r)
{
    if (off (g, r)) return;
    panel (g, r, col::putty);
    hit (r, hBlock);
    const auto& b = ses.banks[(size_t) side];
    const bool master = b.target == Session::kMasterTarget;
    const Colour hue = side == 0 ? kLeftHue : kRightHue;
    const float x0 = r.getX() + 7, y0 = r.getY() + 6, w = r.getWidth() - 14;
    if (vis (g, R (x0, y0, w, 5))) { g.setColour (hue); g.fillRoundedRectangle (R (x0, y0, w, 5), 2.5f); }
    {
        const float hy = y0 + 9;
        const String name = master ? String ("MASTER") : String (laneNumber (b.target)) + " " + lanes()[(size_t) b.target].name;
        const R nm (x0 + 2, hy, w - 140, 22);
        if (vis (g, nm)) textRaw (g, String (side == 0 ? "LEFT   " : "RIGHT   ") + name, nm, fLbl, tone (col::black), juce::Justification::centredLeft);
        if (! master) hit (nm, hLane, b.target, 0);
        for (int k = 0; k < 2; ++k)
        {
            const R kr (x0 + w - 52.0f + (float) k * 27.0f, hy, 25, 22);
            if (vis (g, kr))
            {
                key (g, kr, col::white, 2.0f);
                juce::Path tri;
                const float cxm = kr.getCentreX(), cym = kr.getCentreY();
                if (k == 0) tri.addTriangle (cxm - 6, cym + 4, cxm + 6, cym + 4, cxm, cym - 5);
                else tri.addTriangle (cxm - 6, cym - 4, cxm + 6, cym - 4, cxm, cym + 5);
                g.setColour (inkOn (cap (col::white), col::black)); g.fillPath (tri);
            }
            hit (kr.expanded (1), hBankStep, side, k == 0 ? -1 : 1);
        }
        if (! master)
        {
            const String md = b.seq ? String ("SEQ") : String ("PERFORM");
            const float mw = std::ceil (tw (fNote, md)) + 14.0f;
            const R mk (x0 + w - 58.0f - mw, hy, mw, 22);
            if (vis (g, mk)) { key (g, mk, b.seq ? col::yellow : col::white, 2.0f, b.seq); textRaw (g, md, mk, fNote, inkOn (cap (b.seq ? col::yellow : col::white), col::black)); }
            hit (mk.expanded (1), hBankMode, side, b.seq ? 0 : 2);
        }
    }
    const R body (x0, y0 + 38, w, r.getBottom() - 6 - (y0 + 38));
    if (b.seq && ! master) drawBankSeq (g, side, body);
    else drawBankPerform (g, side, body);
}

// PERFORM: what the EN16 turns on its lane (Grid::bankTurn): the engine's eight, DECAY or GATE, DENSITY, FILTER, LEVEL; then SEND B,
// LOW, MID, HIGH. MASTER: each lane's FILTER, the DUB, SPACE and BUS returns, GLIDE and TEMPO.
void Screen::drawBankPerform (G& g, int side, R r)
{
    const auto& b = ses.banks[(size_t) side];
    const float cw = r.getWidth() / 4.0f, rp = std::floor (r.getHeight() / 4.0f);
    if (b.target == Session::kMasterTarget)
    {
        for (int e = 0; e < 16; ++e)
        {
            const float cxl = r.getX() + (float) (e % 4) * cw, y = r.getY() + (float) (e / 4) * rp;
            if (e < kLanes) { control (g, cx::lane (Session::surfaceOrder()[(size_t) e], 10), cxl, y, cw, col::red, 40, 28.0f); continue; }
            if (e == 14) { control (g, cx::kGlide, cxl, y, cw, col::lit, 40, 28.0f); continue; }
            if (e == 15) { control (g, cx::kTempo, cxl, y, cw, col::lit, 40, 28.0f); continue; }
            const int mf = e == 11 ? Engine::kMixDub : e == 12 ? Engine::kMixSpace : Engine::kMixBus;
            const float cxm = cxl + cw * 0.5f, cym = y + 20.0f;
            if (vis (g, R (cxl, y, cw, 64)))
            {
                knobCtl = -1;
                knob (g, cxm, cym, 40, eng.mixFader (mf), Kind::Knob, 0, col::blue);
                textRaw (g, Engine::mixName (mf), R (cxl, cym + 24, cw, 16), fLbl, tone (col::black));
            }
            hit (R (cxm - 22, cym - 22, 44, 44), hMixFader, mf, 1);
        }
        // (the lanes' FILTERs are named by their lanes)
        for (int e = 0; e < kLanes; ++e)
        {
            const float cxl = r.getX() + (float) (e % 4) * cw, y = r.getY() + (float) (e / 4) * rp;
            const R lr (cxl, y + 62, cw, 12);
            if (vis (g, lr)) textRaw (g, lanes()[(size_t) Session::surfaceOrder()[(size_t) e]].name, lr, fNote.withHeight (12.0f), tone (col::black).withAlpha (0.7f));
        }
        return;
    }
    const int l = b.target;
    static constexpr int row4[4] = { cx::kSendB, cx::kEqLow, cx::kEqMid, cx::kEqHigh };
    for (int e = 0; e < 16; ++e)
    {
        const int ctl = mini::on ? ses.handCell (l, e) : cx::lane (l, e < kLaneKnobs ? e : row4[e - kLaneKnobs]);
        if (ctl < 0 || ctl >= cx::kCount) continue;
        const auto light = e < 8 ? col::lit : e < 11 ? col::red : col::blue;
        control (g, ctl, r.getX() + (float) (e % 4) * cw, r.getY() + (float) (e / 4) * rp, cw, light, 40, 28.0f);
    }
}

// SEQ: sixteen steps of its lane, a knob a step, as the EN16 shows them. A step's ring: its colour, the note's place in the key
// (a lane with no notes: yellow); as far round as it is loud; dark, a step not lit; white, a step a held note covers. A line
// runs from each step to the next, through all sixteen: thin where nothing holds, thick and in the note's colour where a note is
// held over (and where one runs into the next, tied). The playhead: a green ring. The chosen step: a black ring, its number on
// black. Pressed: lit, or chosen; twice quickly: put out. Dragged: its velocity. SHIFT and a later step: held to there (a lit
// one: tied into it).
void Screen::drawBankSeq (G& g, int side, R r)
{
    const auto& b = ses.banks[(size_t) side];
    const int l = b.target;
    const Pattern pat = ses.pattern (l);
    const int len = juce::jlimit (1, kMaxSteps, pat.length);
    const int pages = (len + 15) / 16, pg = juce::jmin (b.seqPage, pages - 1);
    const bool notes = eng.lanePlaysNotes (l), follows = eng.laneFollowsKey (l);
    const int keyRoot = ses.keyRoot(), moves = ses.keyMoves (l);
    const int playing = eng.isRunning() ? (int) (((juce::int64) std::floor (eng.songPos() / kStepBeats)) % len) : -1;
    seqLast[(size_t) side] = playing;
    const bool seqOff = eng.shown (cx::lane (l, cx::kSeqMute)) > 0.5f;
    const float cw = r.getWidth() / 4.0f, rp = std::floor (r.getHeight() / 4.0f), kr2 = 20.0f;
    auto cxAt = [&] (int e) { return r.getX() + ((float) (e % 4) + 0.5f) * cw; };
    auto cyAt = [&] (int e) { return r.getY() + (float) (e / 4) * rp + kr2 + 4.0f; };
    const float xl = r.getX() + 5.0f, xr = r.getRight() - 5.0f;
    if (vis (g, r))
    {
        for (int e = 0; e < 15; ++e)
        {
            const int i = pg * 16 + e;
            if (i + 1 >= len) break;
            const auto& nx = pat.steps[(size_t) (i + 1)];
            const int tie = nx.on ? seqx::tiedInto (pat, i + 1) : seqx::tieOver (pat, i + 1);
            juce::Path p;
            const float ax = cxAt (e), ay = cyAt (e), bx = cxAt (e + 1), by = cyAt (e + 1);
            if (e % 4 != 3) { p.startNewSubPath (ax, ay); p.lineTo (bx, by); }
            else
            {
                const float yl = ay + rp - kr2 - 12.0f;
                p.startNewSubPath (ax, ay); p.lineTo (xr, ay); p.lineTo (xr, yl); p.lineTo (xl, yl); p.lineTo (xl, by); p.lineTo (bx, by);
            }
            if (tie >= 0)
            {
                const Colour c = hueColour (seqx::hueOf (pat.steps[(size_t) tie], keyRoot, follows, notes));
                g.setColour (tone (col::black)); g.strokePath (p, juce::PathStrokeType (9.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setColour (seqOff ? c.withMultipliedBrightness (0.4f) : c); g.strokePath (p, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            else
            {
                g.setColour (tone (col::black).withAlpha (0.55f));
                g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
        }
    }
    const auto fSmall = fNote.withHeight (13.0f);
    for (int e = 0; e < 16; ++e)
    {
        const int i = pg * 16 + e;
        const float cxm = cxAt (e), cym = cyAt (e);
        const R cell (cxm - 30, cym - kr2 - 4, 60, kr2 * 2.0f + 26.0f);
        hit (cell, hBankCell, side, e);
        if (! vis (g, cell.expanded (8.0f))) continue;
        if (i >= len) { hollow (g, cxm, cym, 40, true); continue; }
        const auto& s = pat.steps[(size_t) i];
        const int tie = s.on ? -1 : seqx::tieOver (pat, i);
        const bool sounds = s.on || tie >= 0;
        // (the hundred and seventieth build) the ring is the velocity the step is played at, with what the macro knobs add;
        // a lit step that is silent is dim
        // (the hundred and seventy-third build: a dark step the knobs bring up shows as it is played, in its note's colour)
        const float played = ses.stepVelPlayed (l, i);
        const bool up = ! s.on && played > 0.0f;
        const float vel = (s.on || up) ? played : tie >= 0 ? pat.steps[(size_t) tie].vel : 0.0f;
        Colour light = (s.on || up) ? hueColour (seqx::hueOf (s, keyRoot, follows, notes)) : juce::Colours::white;
        if (seqOff || (s.on && vel <= 0.0f)) light = light.withMultipliedBrightness (0.4f);
        knobCtl = -1;
        knob (g, cxm, cym, 40, (sounds || up) ? juce::jlimit (0.08f, 1.0f, vel) : 0.0f, Kind::Knob, 0, light);
        if (i == playing) { g.setColour (col::green); g.drawEllipse (cxm - kr2 - 5.0f, cym - kr2 - 5.0f, kr2 * 2.0f + 10.0f, kr2 * 2.0f + 10.0f, 3.5f); }
        const bool chosen = i == b.seqChosen;
        if (chosen) { g.setColour (tone (col::black)); g.drawEllipse (cxm - kr2 - 7.0f, cym - kr2 - 7.0f, kr2 * 2.0f + 14.0f, kr2 * 2.0f + 14.0f, 2.5f); }
        String says = String (i + 1);
        if (s.on && notes) says << " " << Session::noteSays (s, moves);
        else if (s.on) says << " \xc2\xb7 " << String (juce::roundToInt (s.vel * 100.0f));
        if (s.on && s.ratchet > 1) says << " x" << String (s.ratchet);
        const float sw2 = std::ceil (tw (fSmall, says)) + 10.0f;
        const R nb (cxm - sw2 * 0.5f, cym + kr2 + 7.0f, sw2, 16);
        g.setColour (chosen ? tone (col::black) : cap (col::putty)); g.fillRoundedRectangle (nb, 2.5f);
        textRaw (g, says, nb, fSmall, chosen ? col::lit : tone (col::black));
    }
}

// The PBF4, as it sits between the EN16s: four pots (the stack knobs), four faders (the macros; beside each its bank of four, the
// one up lit), four buttons (tapped: the fader's next macro; held: RISER, IMPACT, TAPE STOP, STUTTER).
void Screen::drawRigPbf (G& g, R r)
{
    if (off (g, r)) return;
    panel (g, r, col::putty);
    hit (r, hFront, Session::fSnap, 0);
    if (vis (g, R (r.getX() + 10, r.getY() + 5, 200, 16))) textRaw (g, "PBF4  PERFORMANCE", R (r.getX() + 10, r.getY() + 5, 200, 16), fNote, tone (col::black).withAlpha (0.75f), juce::Justification::centredLeft);
    {
        const R kr (r.getRight() - 68, r.getY() + 4, 60, 20);
        if (vis (g, kr)) { key (g, kr, ses.recallNotes ? col::white : col::putty, pressed (aNotes) ? 6.0f : 2.0f, ses.recallNotes); textRaw (g, "NOTES", kr, fNote, inkOn (cap (ses.recallNotes ? col::white : col::putty), col::black)); }
        hit (kr.expanded (1), hAct, aNotes, 0);
    }
    const float sw = (r.getWidth() - 14.0f) / 4.0f, fx0 = r.getX() + 7;
    const float py = r.getY() + 30, fy = py + 66, by = r.getBottom() - 40, fh = by - fy - 26;
    static const char* const btn[4] = { "RISER", "IMPACT", "TAPE STOP", "STUTTER" };
    // (the hundred and sixty-fifth build: "when in sequencer mode, the two pbf4 buttons need to become note and octave buttons".
    // As on the PBF4: with a bank in SEQ the third and fourth, tapped, are the chosen step's NOTE and OCTAVE up; held, still
    // TAPE STOP and STUTTER.)
    const bool inSeq = ses.seqLane (0) >= 0 || ses.seqLane (1) >= 0;
    const int noteBank = ses.seqNoteBank();
    for (int i = 0; i < 4; ++i)
    {
        const float cxm = fx0 + ((float) i + 0.5f) * sw;
        // the pot: a stack knob
        {
            const int k = Session::kMacroKnobs + i;
            const R kr (cxm - 20, py, 40, 40), all (cxm - sw * 0.5f + 1, py, sw - 2, 58);
            if (! ses.knobLive (k)) { if (vis (g, kr)) hollow (g, cxm, py + 20, 40, true); }
            else
            {
                const float v = eng.shown (cx::kSnap + k);
                if (vis (g, all))
                {
                    if (seen (g, all)) lastShown[(size_t) (cx::kSnap + k)] = v;
                    const auto& kn = ses.knobs[(size_t) k];
                    const auto light = ses.knobGliding (k) ? col::green : ses.stackCue ? col::amber : col::teal;
                    knobCtl = cx::kSnap + k; knobLight = light;
                    knob (g, cxm, py + 20, 40, v, Kind::Knob, 0, light);
                    knobCtl = -1;
                    const Snapshot* on = kn.picked != 0 && (! ses.stackCue || ses.cueing() == kn.picked) ? ses.findSnap (kn.picked) : nullptr;
                    String says = on != nullptr ? on->name : kn.name;
                    while (says.length() > 1 && tw (fNote, says) > sw - 4.0f) says = says.dropLastCharacters (1);
                    textRaw (g, says, R (cxm - sw * 0.5f, py + 43, sw, 15), fNote, tone (col::black));
                }
                hit (kr.expanded (4, 2), hSnapKnob, k, 0);
            }
        }
        // the fader: a macro, and its bank of four
        {
            const int k = i;
            const R tr (cxm - 16, fy + 8, 6, fh - 16);
            const R all (cxm - sw * 0.5f + 1, fy, sw - 2, fh + 20);
            if (ses.knobLive (k))
            {
                const float v = eng.shown (cx::kSnap + k);
                if (vis (g, all))
                {
                    if (seen (g, all)) lastShown[(size_t) (cx::kSnap + k)] = v;
                    g.setColour (tone (col::black).withAlpha (0.75f)); g.fillRoundedRectangle (tr, 2.5f);
                    const float cy = tr.getBottom() - tr.getHeight() * juce::jlimit (0.0f, 1.0f, v);
                    const R capR (tr.getCentreX() - 17, cy - 8, 34, 16);
                    key (g, capR, ses.knobGliding (k) ? col::green : col::white, 2.0f);
                    g.setColour (tone (col::black)); g.fillRect (R (capR.getX() + 4, capR.getCentreY() - 0.5f, capR.getWidth() - 8, 1.0f));
                    for (int sl = 0; sl < Session::kBankSlots; ++sl)
                    {
                        const bool up = sl == ses.bankUp[(size_t) i];
                        const float ly = fy + 24 + (float) sl * 28.0f;
                        g.setColour (tone (col::black)); g.fillEllipse (cxm + 12, ly - 6, 12, 12);
                        g.setColour (up ? slotColour (sl) : slotColour (sl).withMultipliedBrightness (0.35f).withMultipliedSaturation (0.7f)); g.fillEllipse (cxm + 14, ly - 4, 8, 8);
                    }
                    String says = ses.knobs[(size_t) k].name;
                    while (says.length() > 1 && tw (fNote, says) > sw - 4.0f) says = says.dropLastCharacters (1);
                    textRaw (g, says, R (cxm - sw * 0.5f, fy + fh + 3, sw, 15), fNote, tone (col::black));
                }
                hit (all, hSnapKnob, k, 0);
            }
            else if (vis (g, tr)) { g.setColour (tone (col::black).withAlpha (0.25f)); g.drawRoundedRectangle (tr, 3.0f, 1.0f); }
        }
        // the button
        {
            const R kr (cxm - sw * 0.5f + 1, by, sw - 2, 32);
            const bool on = eng.punchOn (i);
            const bool noteKey = inSeq && i >= 2;
            const String label = noteKey ? String (i == 2 ? "NOTE" : "OCTAVE") : String (btn[i]);
            const Colour fill = on ? col::yellow : noteKey ? (noteBank >= 0 ? (noteBank == 0 ? kLeftHue : kRightHue) : col::putty) : col::white;
            if (vis (g, kr))
            {
                key (g, kr, fill, on ? 6.0f : 2.0f, on);
                auto f = fNote;
                while (f.getHeight() > 10.0f && tw (f, label) > kr.getWidth() - 6.0f) f = f.withHeight (f.getHeight() - 0.5f);
                textRaw (g, label, kr, f, inkOn (cap (fill), col::black));
            }
            hit (kr.expanded (1), hAct, i == 0 ? aPbfFill : i == 1 ? aPbfDub : i == 2 ? aPbfSpace : aPbfFillR, 0);
        }
    }
}

// MASTER, one row (Wiley, Dec 14: "make master a single knob row"): TAPE COMP LIMIT GAIN CLIP, the drum bus's four, the limiter's
// TRIM and POCKETS; FINISH and FAULT under its name. (How loud it is: the bar.)
void Screen::drawRigMaster (G& g, R r)
{
    if (off (g, r)) return;
    const float x0 = r.getX() + 6, y0 = r.getY() + 6, body = y0 + 10;
    stopAt (16, r.translated (shift, shiftY).getIntersection (rowsClip));
    hit (r, hFront, Session::fMaster, 0);
    panel (g, r, col::grey);
    const float wTitle = title (g, x0, y0, "MASTER", false);
    auto db = [] (float d) { if (std::abs (d) < 0.05f) d = 0.0f; return ((d > 0.0f ? "+" : "") + String (d, 1)).replaceCharacter ('-', (juce::juce_wchar) 0x2212); };
    {
        const float ly = y0 + 40;
        if (vis (g, R (x0, ly, 120, 22)))
        {
            g.setColour (tone (col::black)); g.fillRect (R (x0, ly + 1, 9, 18));
            g.setColour (ses.faultLit() || eng.overLately() ? col::amber : tone (col::grey)); g.fillRect (R (x0 + 2, ly + 3, 5, 14));
        }
        const String says = ses.finishAt > 0 ? "FIN " + String (ses.finishPct()) : String ("FIN OFF");
        const float fw = std::ceil (tw (fLbl, says)) + 8.0f, fx = x0 + 16;
        plate (g, fx, ly, says, fLbl, 4, ses.finishAt > 0 ? col::amber : col::putty, col::black, 20);
        hit (R (fx - 2, ly - 1, fw + 4, 22), hAct, aFinish, 0);
    }
    float x = x0 + std::max (wTitle, 100.0f) + 24;
    const float kx0 = x;
    for (int k = 0; k < 3; ++k) { control (g, cx::kMaster + k, x, body, 70, col::lit); x += 70; }
    control (g, cx::kGain, x, body, 70, col::lit); x += 70;
    control (g, cx::kClip, x, body, 70, col::lit); x += 70;
    {
        const R kr (kx0 + 70 + 52, body - 6, 18, 18);        // COMP's C: the rest of the master's compressor, in RIGHT's CONFIG
        const bool open = cfgOpen && cfg.kind == 4;
        if (vis (g, kr)) { key (g, kr, open ? col::black : col::white, 2.0f, open); textRaw (g, "C", kr, fLbl, inkOn (cap (open ? col::black : col::white), open ? col::lit : col::black)); }
        hit (kr.expanded (1), hConfig, 4, 0);
    }
    x += 18;
    if (vis (g, R (x - 10, y0, 2, r.getHeight() - 12))) { g.setColour (tone (col::black).withAlpha (0.3f)); g.fillRect (R (x - 9, y0 + 4, 1, r.getHeight() - 22)); }
    text (g, "DRUM", R (x, body + 4, 50, 18), fLegend, col::black, juce::Justification::centredLeft);
    text (g, "BUS", R (x, body + 22, 34, 18), fLegend, col::black, juce::Justification::centredLeft);
    {
        const R kr (x + 32, body + 22, 18, 18);
        const bool open = cfgOpen && cfg.kind == 3;
        if (vis (g, kr)) { key (g, kr, open ? col::black : col::white, 2.0f, open); textRaw (g, "C", kr, fLbl, inkOn (cap (open ? col::black : col::white), open ? col::lit : col::black)); }
        hit (kr.expanded (1), hConfig, 3, 0);
    }
    x += 58;
    for (int k = 0; k < kBusKnobs; ++k) { control (g, cx::kBus + k, x, body, 70, col::lit); x += 70; }
    x += 18;
    if (vis (g, R (x - 10, y0, 2, r.getHeight() - 12))) { g.setColour (tone (col::black).withAlpha (0.3f)); g.fillRect (R (x - 9, y0 + 4, 1, r.getHeight() - 22)); }
    {
        const bool held = eng.hold();
        const String says = (held ? "HELD " : "TRIM ") + db (held ? eng.heldDb() : eng.autoTrim.load());
        const R pr (x, body + 2, 96, 24);
        if (vis (g, pr)) { window (g, pr, held ? col::amber : col::putty); textRaw (g, says, pr, fLbl, inkOn (glass (held ? col::amber : col::putty), col::black)); }
        hit (pr.expanded (1, 2), hAct, aTrimHold, 0);
        const R kr (x, body + 36, 24, 24);
        const bool on = eng.target (cx::kPkG) > 0.0f;
        key (g, kr, on ? col::green : col::white, pressed (aPockets) ? 6.0f : 2.0f);
        if (on && vis (g, kr)) textRaw (g, eng.valueText (cx::kPkG).retainCharacters ("0123456789"), kr, fNote, inkOn (cap (col::green), col::black));
        text (g, "POCKETS", R (x + 30, body + 36, 70, 24), fLbl, col::black, juce::Justification::centredLeft);
        hit (R (x - 2, body + 34, 104, 28), hAct, aPockets, 0);
    }
    // MIX: the mixer's page (the returns, the drum bus, the master's EQ) in RIGHT's CONFIG
    {
        const R kr (r.getRight() - 62, y0 + 2, 54, 24);
        const bool open = ses.banks[1].target == Session::kMasterTarget && ses.banks[1].inspect.kind == Engine::kMixPage;
        if (vis (g, kr)) { key (g, kr, open ? col::yellow : col::white, 2.0f, open); text (g, "MIX", kr, fLbl, col::black); }
        hit (kr.expanded (1), hConfig, Engine::kMixPage, 0);
    }
    if (collect) if (const R mr = r.translated (shift, 0.0f).getIntersection (rowsClip); ! mr.isEmpty()) masterRect = masterRect.isEmpty() ? mr : masterRect.getUnion (mr);
}

// AN INSERT, under its lane's CONFIG, with everything it has (Wiley, Dec 14: "every insert contained all it's parameters in each
// slot, so no jump to a separate config screen for inserts... for confog things we can use more streamlined screen-based ui
// design"): its name (pressed: the list of what the slot can be), M and S; its eight knobs; the rest of its own; and its MOTION
// (1 and 2, a line each: WAVE, SPEED, TARGET, AMOUNT; and the envelope's four). Made for the mouse: a menu is pressed for its
// list or dragged, a number is dragged.
void Screen::drawRigInsert (G& g, int side, int slot, R r)
{
    const auto& bk = ses.banks[(size_t) side];
    if (bk.target == Session::kMasterTarget) return;
    if (off (g, r)) return;
    const int l = bk.target, t = eng.insertType (l, slot);
    hit (r, hDropFx, 1, slot + 8 * (l + 1));
    panel (g, r, col::putty);
    if(studioOn())gridPad(g,r,Colour(0xff1c2025));
    const float x0 = r.getX() + 8, y0 = r.getY() + 6, w = r.getWidth() - 16;
    // its name
    const String name = String (slot + 1) + "  " + (t >= 0 ? String (effects()[(size_t) t].name) : String ("EMPTY"));
    const float nw = std::ceil (tw (fLegend, name)) + 34.0f;
    const R nr (x0, y0, nw, 26);
    if (vis (g, nr))
    {
        window (g, nr, col::black);
        textRaw (g, name, nr.withTrimmedRight (18).withTrimmedLeft (4), fLegend, col::lit);
        juce::Path tri; tri.addTriangle (nr.getRight() - 18, nr.getCentreY() - 3, nr.getRight() - 8, nr.getCentreY() - 3, nr.getRight() - 13, nr.getCentreY() + 4);
        g.setColour (col::lit); g.fillPath (tri);
    }
    hit (nr, hInsHead, slot, l + 1);
    // (the hundred and seventy-first build) the list is this lane's slot's, or it is not here. It was put away where the other
    // side's slot of the same number was drawn: the list never stayed up, and no insert could be chosen (Wiley, Dec 15: "I
    // still can't add inserts to lanes. clicking the button does nothing"). One put up for a lane neither bank has now is put
    // away in drawRig.
    if (insPick == slot && insPickLane == l)
    {
        // the list of what the slot can be, in place of what it has: EMPTY, then every effect; one press makes the slot that
        const int count = (int) effects().size() + 1, cols = 4, rows = (count + cols - 1) / cols;
        const float kw = (w - 3.0f * 3.0f) / 4.0f, kh = std::min (36.0f, std::floor ((r.getBottom() - (y0 + 34) - 4.0f) / (float) rows) - 3.0f);
        for (int i = 0; i < count; ++i)
        {
            const R kr (x0 + (float) (i % cols) * (kw + 3.0f), y0 + 34 + (float) (i / cols) * (kh + 3.0f), kw, kh);
            const bool is = i - 1 == t;
            if (vis (g, kr)) { key (g, kr, is ? col::green : col::white, 2.0f, is); text (g, i == 0 ? String ("EMPTY") : String (effects()[(size_t) (i - 1)].name), kr, fNote, col::black); }
            hit (kr, hInsPick, slot + 8 * (l + 1), i);
        }
        return;
    }
    if (t < 0)
    {
        // (an empty slot: pressed anywhere, the list of what it can be)
        if (vis (g, R (x0, y0 + 40, w, 18))) textRaw (g, "PRESS FOR THE LIST OF EFFECTS, OR DROP ONE HERE", R (x0, y0 + 40, w, 18), fNote, tone (col::black).withAlpha (0.55f), juce::Justification::centredLeft);
        hit (r.reduced (4.0f), hInsHead, slot, l + 1);
        hit (nr, hInsHead, slot, l + 1);
        return;
    }
    // M and S; and which of the lane's knobs its MIX is held under on the EN16
    {
        const int ctls[2] = { cx::insMute (l, slot), cx::insSolo (l, slot) };
        for (int k = 0; k < 2; ++k)
        {
            const R kr (x0 + w - 54.0f + (float) k * 28.0f, y0, 26, 26);
            const bool on = eng.shown (ctls[k]) > 0.5f;
            const Colour fill = on ? (k == 0 ? col::amber : col::green) : col::white;
            if (vis (g, kr))
            {
                key (g, kr, fill, 2.0f, on);
                textRaw (g, k == 0 ? "M" : "S", kr, fLbl, inkOn (cap (fill), col::black));
                if (seen (g, kr)) lastShown[(size_t) ctls[k]] = eng.shown (ctls[k]);
            }
            hit (kr.expanded (1), hToggle, ctls[k]);
        }
        static const char* const enc[kSlots] = { "SEND B", "LOW", "MID" };
        const R hr (x0 + nw + 10, y0, w - nw - 74, 26);
        if (vis (g, hr)) textRaw (g, String ("MIX ON THE EN16: HOLD ") + enc[slot], hr, fNote, tone (col::black).withAlpha (0.6f), juce::Justification::centredRight);
    }
    // its eight knobs
    float y = y0 + 32;
    const float cw8 = w / 8.0f;
    for (int c = 0; c < kCells; ++c) control (g, cx::ins (l, slot, c), x0 + (float) c * cw8, y, cw8, col::lit, 34, 24.0f);
    y += 58;
    // the rest of its own, and its MOTION
    const auto ps = eng.setupParams ({ 1, l, slot });
    std::vector<int> own, mot;
    for (int i = 0; i < (int) ps.size(); ++i) (ps[(size_t) i].group.startsWith ("MOTION") ? mot : own).push_back (i);
    const int tag = side * 4 + slot;
    auto fitText = [&] (const String& s, R tr, Colour c, juce::Justification j = juce::Justification::centred)
    {
        auto f = fNote;
        while (f.getHeight() > 10.5f && tw (f, s) > tr.getWidth()) f = f.withHeight (f.getHeight() - 0.5f);
        textRaw (g, s, tr, f, c, j);
    };
    auto menu = [&] (R mr, int i)
    {
        if (vis (g, mr))
        {
            window (g, mr, col::white);
            String v = ps[(size_t) i].text.toUpperCase();
            while (v.length() > 2 && tw (fNote, v) > mr.getWidth() - 18.0f) v = v.dropLastCharacters (1);
            textRaw (g, v, mr.withTrimmedRight (13).withTrimmedLeft (4), fNote, inkOn (glass (col::white), col::black), juce::Justification::centredLeft);
            juce::Path tri; tri.addTriangle (mr.getRight() - 13, mr.getCentreY() - 2.5f, mr.getRight() - 5, mr.getCentreY() - 2.5f, mr.getRight() - 9, mr.getCentreY() + 3);
            g.setColour (inkOn (glass (col::white), col::black)); g.fillPath (tri);
        }
        hit (mr.expanded (1), hInsSetup, tag, i);
    };
    auto cell = [&] (int i, float cxm, float cy, float cwn)
    {
        const auto& q = ps[(size_t) i];
        if (q.kind == Kind::List) menu (R (cxm - cwn * 0.5f + 2, cy + 6, cwn - 4, 24), i);
        else if (q.kind == Kind::Toggle || q.kind == Kind::Hold)
        {
            const bool on = q.value > 0.5f;
            const R kr (cxm - 17, cy + 4, 34, 28);
            if (vis (g, kr)) key (g, kr, on ? col::green : col::white, 2.0f, on);
            hit (kr.expanded (2), hInsSetup, tag, i);
        }
        else
        {
            if (vis (g, R (cxm - 20, cy, 40, 40))) { knobCtl = -1; knob (g, cxm, cy + 18, 34, q.value, q.kind, 0, col::lit); }
            hit (R (cxm - 20, cy, 40, 38), hInsSetup, tag, i);
        }
        const R lr (cxm - cwn * 0.5f + 1, cy + 38, cwn - 2, 15);
        if (vis (g, lr)) fitText (q.name, lr, tone (col::black));
    };
    if (vis (g, R (x0, y - 3, w, 2))) { g.setColour (tone (col::black).withAlpha (0.25f)); g.fillRect (R (x0, y - 2, w, 1)); }
    if (! own.empty())
    {
        const float cwn = w / (float) std::max (8, (int) own.size());
        for (size_t k = 0; k < own.size(); ++k) cell (own[k], x0 + ((float) k + 0.5f) * cwn, y, cwn);
    }
    else if (vis (g, R (x0, y + 16, w, 16))) textRaw (g, "NOTHING MORE OF ITS OWN", R (x0, y + 16, w, 16), fNote, tone (col::black).withAlpha (0.4f), juce::Justification::centredLeft);
    y += 58;
    if (vis (g, R (x0, y - 3, w, 2))) { g.setColour (tone (col::black).withAlpha (0.25f)); g.fillRect (R (x0, y - 2, w, 1)); }
    if (mot.size() >= 12)
    {
        const float envW = 184.0f, lw = w - envW - 8.0f;
        static const char* const hd[4] = { "WAVE", "SPEED", "TARGET", "AMOUNT" };
        for (int m = 0; m < 2; ++m)
        {
            const float ly = y + 2 + (float) m * 28.0f;
            if (vis (g, R (x0, ly, 22, 24))) textRaw (g, String ("M") + String (m + 1), R (x0, ly, 22, 24), fNote, tone (col::black), juce::Justification::centredLeft);
            const float mx = x0 + 24, mwid = (lw - 24 - 58) / 3.0f;
            for (int k = 0; k < 3; ++k) menu (R (mx + (float) k * mwid, ly, mwid - 4, 24), mot[(size_t) (m * 4 + k)]);
            // AMOUNT: a number, dragged
            const int ai = mot[(size_t) (m * 4 + 3)];
            const R ar (mx + 3 * mwid, ly, 56, 24);
            if (vis (g, ar))
            {
                window (g, ar, col::black);
                const int pc = juce::roundToInt ((ps[(size_t) ai].value * 2.0f - 1.0f) * 100.0f);
                textRaw (g, String (pc > 0 ? "+" : "") + String (pc) + " %", ar, fNote, col::lit);
            }
            hit (ar.expanded (1), hInsSetup, tag, ai);
            if (m == 1) for (int k = 0; k < 4; ++k)
            {
                const R hr (mx + (float) k * mwid, y + 59, k == 3 ? 56.0f : mwid - 4, 13);
                if (vis (g, hr)) textRaw (g, hd[k], hr, fNote.withHeight (12.0f), tone (col::black).withAlpha (0.55f));
            }
        }
        static const char* const en[4] = { "A", "D", "S", "R" };
        const float ex = x0 + lw + 8;
        for (int k = 0; k < 4; ++k)
        {
            const int ei = mot[(size_t) (8 + k)];
            const float cxm = ex + ((float) k + 0.5f) * (envW / 4.0f);
            if (vis (g, R (cxm - 20, y, 40, 58)))
            {
                knobCtl = -1;
                knob (g, cxm, y + 20, 34, ps[(size_t) ei].value, Kind::Knob, 0, col::lit);
                textRaw (g, en[k], R (cxm - 14, y + 39, 28, 14), fNote, tone (col::black));
            }
            hit (R (cxm - 20, y, 40, 40), hInsSetup, tag, ei);
        }
        if (vis (g, R (ex, y + 59, envW, 13))) textRaw (g, "ENVELOPE", R (ex, y + 59, envW, 13), fNote.withHeight (12.0f), tone (col::black).withAlpha (0.55f));
    }
}

void Screen::actKeyAt (G& g, R kr, int act, const String& label) { actKeyAt (g, kr, act, label, col::white, false); }

void Screen::actKeyAt (G& g, R kr, int act, const String& label, Colour fill, bool on)
{
    if (vis (g, kr)) { key (g, kr, fill, pressed (act) || on ? 6.0f : 2.0f, on); textRaw (g, label, kr, fNote, inkOn (cap (fill), on && fill == col::red ? col::white : col::black)); }
    hit (kr.expanded (1), hAct, act, 0);
}

// EQ / GROOVE in the centre: the owner's (LEFT or RIGHT, and its lane), said over it
void Screen::drawRigEq (G& g, R r)
{
    if (off (g, r)) return;
    panel (g, r, col::grey);
    const auto& b = ses.banks[(size_t) cfgSide];
    const String owner = String (cfgSide == 0 ? "LEFT" : "RIGHT") + " · " + (b.target == Session::kMasterTarget ? String ("MASTER") : String (lanes()[(size_t) b.target].name));
    const R lab (r.getRight() - 200, r.getY() - 12, 200, 12);
    if (! studioOn() && vis (g, lab)) { g.setColour (cfgSide == 0 ? kLeftHue : kRightHue); g.fillRect (lab); textRaw (g, "EQ / GROOVE: " + owner, lab, fNote, col::black); }
    const juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (r.getSmallestIntegerContainer());
    drawEq (g, r.reduced (5.0f));
}


// ---- THE RIG's hand
void Screen::rigSeqTo (int side)
{
    const auto& b = ses.banks[(size_t) side];
    const int lane = b.target;
    if (lane < 0 || lane >= kLanes) return;
    if (ses.activeLane != lane) { ses.activeLane = lane; ses.touch(); }
    ses.selStep = b.seqChosen; ses.page = b.seqPage;
}

void Screen::rigDown (const Hit& h, juce::Point<float> p, bool shift)
{
    juce::ignoreUnused (p);
    drag.fired = false; drag.moved = false;
    rigDragDone = 0.0f;
    if (h.kind != hBankCell) rigCellTap = -1;          // (a double tap is two of the same step, nothing between)
    switch (h.kind)
    {
        case hMixSel:
        {
            // a strip's name: its lane for its bank; pressed again on the lane chosen, SEQ (as the EF44's press is)
            const int b = Session::bankOf (h.a);
            if (studioOn() && b==1) masterInspector=h.a==kLanes;
            if (studioOn() && h.a==kLanes && ses.banks[1].target!=kLanes) { formerRight=ses.banks[1].target;prevFocus=eqSide;wideSide=-1; }
            if (b < 0) break;
            // (the hundred and sixty-eighth build) the lane chosen already, and the EQ the other bank's: the EQ comes here, and that
            // is all the press does; again, SEQ
            if (ses.banks[(size_t) b].target == h.a) { if (eqSide == b && h.a >= 0 && h.a < kLanes) ses.seqSet (b, ! ses.banks[(size_t) b].seq); }
            else ses.selectTarget (b, h.a);
            eqSide = b; ses.eqBank = eqBankSeen = b;
            drag.fired = true;
            repaint();
            break;
        }
        case hMixFader:
            drag.v0 = h.a == Engine::kMixFaders ? eng.outputMaster() : eng.mixFader (h.a);
            break;
        case hInsSetup:
        {
            // one of an insert's own, under its lane's CONFIG: a switch is switched; a knob or a number waits to be dragged; a menu
            // waits too (let go where it was pressed: its list)
            Engine::Target t; int i = 0;
            if (! insSetupOf (h.a, h.b, t, i)) break;
            const auto ps = eng.setupParams (t);
            const auto& sp = ps[(size_t) i];
            drag.v0 = sp.value;
            if (sp.kind == Kind::Toggle) { ses.setupByHand (t, sp.id, sp.value > 0.5f ? 0.0f : 1.0f); drag.fired = true; ses.touch(); repaint(); }
            else if (sp.kind == Kind::List && sp.choices.size() == 2) { ses.setupByHand (t, sp.id, sp.value > 0.5f ? 0.0f : 1.0f); drag.fired = true; ses.touch(); repaint(); }
            break;
        }
        case hBankMode:
        {
            const int side = h.a;
            auto& b = ses.banks[(size_t) side];
            if (h.b == 2) ses.seqSet (side, true);
            else
            {
                ses.seqSet (side, false);
                int pg = b.page;
                if (h.b == 1)
                {
                    // (CONFIG: the page it was on, if the panel has it; else the panel's first)
                    sideTo (side);
                    std::vector<int> pages;
                    for (auto& sp : cfgParams) if (sp.grid >= 0 && ! sp.away && ! sp.group.startsWith ("EQ ") && std::find (pages.begin(), pages.end(), sp.grid) == pages.end()) pages.push_back (sp.grid);
                    std::sort (pages.begin(), pages.end());
                    if (! pages.empty() && std::find (pages.begin(), pages.end(), pg) == pages.end()) pg = pages.front();
                }
                ses.setBankPage (side, pg, h.b == 1);
            }
            eqSide = side;
            drag.fired = true;
            repaint();
            break;
        }
        case hBankCell:
        {
            const int side = h.a;
            if (ses.seqLane (side) < 0) break;
            rigSeqTo (side);
            const auto& b = ses.banks[(size_t) side];
            const int index=ses.seqStepAt(side,h.b);
            if(index<0){drag.fired=true;break;}
            drag.lane=b.target;drag.v0=float(index);
            if (!shift && b.seqChosen!=index) {
                ses.banks[side].seqChosen=index;ses.bankMoved(side);rigSeqTo(side);
            }
            if (shift && b.seqChosen >= 0)
            {
                // SHIFT: a tie from the chosen step to this one (on the EN16: the chosen step held, this one pressed)
                if (! ses.seqTie (side, b.seqChosen, h.b)) say ("A TIE GOES FROM THE CHOSEN STEP TO A LATER ONE");
                drag.fired = true;
            }
            repaint();
            break;
        }
        case hBankNav:
        {
            const int side = h.a;
            drag.fired = true;
            if (ses.seqLane (side) >= 0)
            {
                if (h.b < 2) ses.seqPageBy (side, h.b == 0 ? -1 : 1);
                else ses.seqLengthBy (side, h.b == 2 ? -1 : 1);
                rigSeqTo (side);
            }
            else
            {
                // CONFIG's pages, as the EN16's PAGE presses turn them
                sideTo (side);
                std::vector<int> pages;
                for (auto& sp : cfgParams) if (sp.grid >= 0 && ! sp.away && ! sp.group.startsWith ("EQ ") && std::find (pages.begin(), pages.end(), sp.grid) == pages.end()) pages.push_back (sp.grid);
                std::sort (pages.begin(), pages.end());
                if (! pages.empty())
                {
                    auto at = std::find (pages.begin(), pages.end(), ses.banks[(size_t) side].page);
                    int i = at == pages.end() ? 0 : (int) (at - pages.begin());
                    i = juce::jlimit (0, (int) pages.size() - 1, i + (h.b == 0 ? -1 : 1));
                    ses.setBankPage (side, pages[(size_t) i], true);
                }
            }
            repaint();
            break;
        }
        case hSeqField:
            if (! ses.seqEdit (h.a, h.b / 2, (h.b % 2) == 1 ? 1 : -1)) say (ses.banks[(size_t) h.a].seqChosen < 0 ? "CHOOSE A STEP FIRST" : "NOTHING TO CHANGE THERE");
            drag.fired = true;
            repaint();
            break;
        default: break;
    }
}

void Screen::rigDrag (float dy)
{
    switch (drag.kind)
    {
        case hMixFader:
        {
            const float v = juce::jlimit (0.0f, 1.0f, drag.v0 + dy / (drag.b == 1 ? 160.0f : studioOn() ? std::max(1.f,gridTracks[(size_t)drag.a].getHeight()-28.f)*(downShift?5.f:1.f) : 80.0f));
            if (drag.a == Engine::kMixFaders) ses.setupByHand ({ Engine::kMixPage, 0, 0 }, Engine::kOutputMasterId, v);
            else ses.setupByHand ({ Engine::kMixPage, 0, 0 }, Engine::mixId (drag.a), v);
            if(studioOn() && drag.b==0)gridWatchFaders();else repaint();
            break;
        }
        case hInsSetup:
        {
            if (drag.fired) break;
            Engine::Target t; int i = 0;
            if (! insSetupOf (drag.a, drag.b, t, i)) break;
            const auto ps = eng.setupParams (t);
            const auto& sp = ps[(size_t) i];
            if (sp.kind == Kind::Toggle || sp.kind == Kind::Hold) break;
            if (std::abs (dy) > 3.0f) drag.moved = true;
            if (! drag.moved) break;
            const int nc = sp.choices.size();
            const float v = sp.kind == Kind::List && nc > 1 ? drag.v0 + std::round (dy / (nc > 24 ? 4.0f : 14.0f)) / (float) (nc - 1)
                                                           : drag.v0 + dy / (downShift ? 800.0f : 160.0f);
            ses.setupByHand (t, sp.id, juce::jlimit (0.0f, 1.0f, v));
            ses.touch();
            repaint();
            break;
        }
        case hBankCell:
        {
            // dragged up or down: the step's velocity, a twentieth every six points (and it is chosen)
            if (drag.fired || ses.seqLane(drag.a)!=drag.lane || ses.seqStepAt(drag.a,drag.b)!=int(drag.v0)) break;
            const float want = std::trunc (dy / 6.0f);
            if (want != rigDragDone)
            {
                ses.seqTurn (drag.a, drag.b, (want - rigDragDone) * 0.05f);
                rigDragDone = want;
                drag.moved = true;
                repaint();
            }
            break;
        }
        default: break;
    }
}

// One of an insert's own (hInsSetup: a, the side and its slot; b, which of the insert's setup list): its insert, and the place in
// the list, if it is still there.
bool Screen::insSetupOf (int tag, int index, Engine::Target& t, int& i) const
{
    const int side = tag / 4, slot = tag % 4;
    if (side < 0 || side > 1 || slot < 0 || slot >= kSlots) return false;
    const int l = ses.banks[(size_t) side].target;
    if (l < 0 || l >= kLanes || eng.insertType (l, slot) < 0) return false;
    t = { 1, l, slot };
    i = index;
    return index >= 0 && index < (int) eng.setupParams (t).size();
}

void Screen::rigUp()
{
    if (drag.kind == hInsSetup && ! drag.fired && ! drag.moved)
    {
        // a menu, let go where it was pressed: its list
        Engine::Target t; int i = 0;
        if (! insSetupOf (drag.a, drag.b, t, i)) return;
        const auto ps = eng.setupParams (t);
        const auto sp = ps[(size_t) i];
        if (sp.kind != Kind::List || sp.choices.size() < 2 || recording || printing) return;
        juce::PopupMenu m;
        const int now = juce::jlimit (0, sp.choices.size() - 1, juce::roundToInt (sp.value * (float) (sp.choices.size() - 1)));
        for (int k = 0; k < sp.choices.size(); ++k) m.addItem (k + 1, sp.choices[k].toUpperCase(), true, k == now);
        juce::Component::SafePointer<Screen> me (this);
        const int n = sp.choices.size();
        const String id = sp.id;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [me, t, id, n] (int picked)
        {
            if (me == nullptr || picked <= 0) return;
            me->ses.setupByHand (t, id, (float) (picked - 1) / (float) (n - 1));
            me->ses.touch();
            me->repaint();
        });
        return;
    }
    if (drag.kind != hBankCell || drag.fired || drag.moved) return;
    // a tap: chooses, lights; twice within 350 ms, puts out (a tie's step: unties)
    const auto now = juce::Time::getMillisecondCounter();
    if(ses.seqLane(drag.a)!=drag.lane || ses.seqStepAt(drag.a,drag.b)!=int(drag.v0))return;
    int tap=drag.lane*kMaxSteps+int(drag.v0);
    const bool twice = rigCellSide == drag.a && rigCellTap == tap && now - rigCellAt <= 350u;
    rigCellSide = drag.a; rigCellTap = tap; rigCellAt = now;
    if (! ses.seqTap (drag.a, drag.b, twice)) say (ses.laneRecHeld (ses.seqLane (drag.a)) ? "RECORDING: THE LANE'S STEPS ARE THE TAKE'S" : "PAST LENGTH");
    if (twice) rigCellTap = -1;
    rigSeqTo (drag.a);
    repaint();
}

#include "GridStudio.inc"
} // namespace sf0
