// Mini-J Remote: the box, on another machine's screen, playing the box itself over the network. There is no instrument in
// here: every sound, light and name is the box's own (Source/RemoteLink.h). Beside the picture there are only the words the
// box has no room for.
#include "Client.h"
#include "View.h"
#include <RemoteAssets.h>
#include <juce_gui_extra/juce_gui_extra.h>

namespace sf0
{
namespace ui
{
const juce::Colour ground (0xff1b1a16), plate (0xff26251f), line (0xff3a382f), bone (0xffe9e1cd), dim (0xff8b8672), rust (0xffe2672a), ice (0xff4aa8ff), green (0xff6fce62);
const juce::Colour slots[4] { juce::Colour (0xffff5040), juce::Colour (0xffff9a3a), juce::Colour (0xffffd84a), juce::Colour (0xff4ade5e) };
inline juce::Font face (float h, bool heavy = false)
{
    static const auto a = juce::Typeface::createSystemTypefaceFor (RemoteAssets::BarlowSemiCondensedMedium_ttf, RemoteAssets::BarlowSemiCondensedMedium_ttfSize);
    static const auto b = juce::Typeface::createSystemTypefaceFor (RemoteAssets::BarlowSemiCondensedSemiBold_ttf, RemoteAssets::BarlowSemiCondensedSemiBold_ttfSize);
    return juce::Font (juce::FontOptions (heavy ? b : a)).withHeight (h);
}
}

// The hand. A mouse has one finger, so it is the app's way of playing the box (Source/MiniFront.inc) here too: an encoder is
// dragged up and down or turned with the wheel, clicked twice for its press, and held on the second click for its hold; SHIFT
// holds a key down for the next one. The computer's keys are fingers: 1 2 3 4 are the four keys, Q W E R the encoders' presses.
class Remote : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit Remote (juce::String where = {}, int port = rl::kPort) : client (where, port)
    {
        setOpaque (true); setWantsKeyboardFocus (true);
        addAndMakeVisible (view); view.addMouseListener (this, false);
        for (auto* b : { &runKey, &nextKey, &addKey }) { addAndMakeVisible (*b); b->setWantsKeyboardFocus (false); }
        runKey.onClick = [this] { client.run(); }; nextKey.onClick = [this] { client.next(); };
        addKey.onClick = [this] { choose(); };
        addKey.setTooltip ("Or drop module files on this window"); runKey.setTooltip ("Space"); nextKey.setTooltip ("M");
        client.onChange = [this] { changed(); };
        since = juce::Time::getMillisecondCounter();
        changed(); startTimerHz (60);
    }
    ~Remote() override { client.onChange = nullptr; view.removeMouseListener (this); }

    RemoteClient client; View view;

    void resized() override
    {
        auto r = getLocalBounds(); top = r.removeFromTop (58); foot = r.removeFromBottom (98); view.setBounds (r);
        auto k = top.reduced (12, 11); addKey.setBounds (k.removeFromRight (108)); k.removeFromRight (8); nextKey.setBounds (k.removeFromRight (64)); k.removeFromRight (8); runKey.setBounds (k.removeFromRight (64));
    }
    void paint (juce::Graphics& g) override
    {
        using namespace ui;
        g.fillAll (ground); g.setColour (line); g.fillRect (0, top.getBottom() - 1, getWidth(), 1); g.fillRect (0, foot.getY(), getWidth(), 1);
        const bool in = client.state() == RemoteClient::joined; const auto& f = client.face();
        auto r = top.reduced (16, 0); r.setRight (runKey.getX() - 12);
        g.setColour (in ? green : rust); g.fillEllipse ((float) r.getX(), (float) r.getCentreY() - 4.0f, 8, 8); r.removeFromLeft (18);
        auto text = [&] (juce::Rectangle<int> q, const juce::String& t, float h, juce::Colour c, juce::Justification j = juce::Justification::centredLeft, bool heavy = false) { g.setFont (face (h, heavy)); g.setColour (c); g.drawText (t, q, j, true); };
        if (in)
        {
            auto left = r.removeFromLeft (r.getWidth() * 62 / 100);
            auto title = left.removeFromTop (top.getHeight() / 2 + 6).withTrimmedTop (9); nameAt = title.getUnion (left);
            const auto name = f.name.isEmpty() ? juce::String ("NO MODULE") : f.name; text (title, name, 22, overName ? juce::Colours::white : bone, juce::Justification::centredLeft, true);
            if (canChoose()) { const float x = juce::jmin ((float) title.getRight() - 12.0f, (float) title.getX() + juce::GlyphArrangement::getStringWidth (face (22, true), name) + 9.0f), y = (float) title.getCentreY() - 1.0f; juce::Path a; a.addTriangle (x, y, x + 9, y, x + 4.5f, y + 5.5f); g.setColour (overName ? juce::Colours::white : dim); g.fillPath (a); }
            const auto& s = client.sending();
            if (s.how != RemoteClient::Sending::none && (s.how <= RemoteClient::Sending::waits || juce::Time::getMillisecondCounter() - s.at < 6000))
            {
                using S = RemoteClient::Sending;
                const auto what = s.file.upToFirstOccurrenceOf (".sf000", false, true).toUpperCase();
                text (left.withTrimmedBottom (8), s.how == S::going ? "SENDING " + what + "  " + juce::String (juce::roundToInt (s.part * 100.0f)) + "%" + (queue.isEmpty() ? juce::String() : "  (" + juce::String (queue.size()) + " MORE)") : s.how == S::waits ? what + " IS THERE: STOP THE MUSIC TO TAKE IT IN" : s.how == S::taken ? what + " IS ON THE MINI-J" : what + " WAS NOT TAKEN: " + s.words.toUpperCase(), 14, s.how == S::refused ? rust : s.how == S::taken ? green : bone);
                if (s.how == S::going) { g.setColour (green); g.fillRect (0.0f, (float) top.getBottom() - 3.0f, (float) getWidth() * s.part, 3.0f); }
            }
            else text (left.withTrimmedBottom (8), (client.units().size() > 1 ? client.unit() + "  (1 OF " + juce::String (client.units().size()) + " HERE)" : client.unit()) + (f.modules > 1 ? "    MODULE " + juce::String (f.module + 1) + " OF " + juce::String (f.modules) : juce::String()), 14, dim);
            text (r.removeFromTop (top.getHeight() / 2 + 6).withTrimmedTop (9), juce::String (f.tempo, 1) + " BPM", 22, bone, juce::Justification::centredRight, true);
            juce::StringArray how; if (! f.sound) how.add ("NO SOUND INTERFACE"); how.add ("LOAD " + juce::String (f.load) + "%"); if (f.temp > 0) how.add (juce::String (f.temp) + juce::String::fromUTF8 ("\xc2\xb0""C"));
            if (f.sound && f.gaps >= 0) how.add (f.gaps == 0 ? juce::String ("NO DROPOUTS") : juce::String (f.gaps) + (f.gaps == 1 ? " DROPOUT" : " DROPOUTS"));
            text (r.withTrimmedBottom (8), how.joinIntoString ("   "), 14, f.gaps > 0 || f.load > 85 || f.temp >= 78 || ! f.sound ? rust : dim, juce::Justification::centredRight);
        }
        else text (r, client.state() == RemoteClient::otherVersion ? "THIS MINI-J HAS ANOTHER VERSION: UPDATE BOTH" : "LOOKING FOR A MINI-J ON THIS NETWORK", 20, bone, juce::Justification::centredLeft, true);

        if (over) { g.setColour (green.withAlpha (0.16f)); g.fillRect (top); g.fillRect (foot); g.setColour (green); g.drawRect (top.toFloat().reduced (1), 2.0f); text (foot, "LET GO TO PUT IT ON THE MINI-J", 20, green, juce::Justification::centred, true); return; }
        if (view.trouble().isNotEmpty()) { text (foot, "THE PICTURE CANNOT BE DRAWN: " + view.trouble().upToFirstOccurrenceOf ("\n", false, false), 15, rust, juce::Justification::centred); return; }
        if (! in)
        {
            if (juce::Time::getMillisecondCounter() - since > 6000)
            {
                text (foot.withHeight (foot.getHeight() / 2 + 4).withTrimmedTop (10), "Is the Pi on, and on the same Wi-Fi as this computer?", 16, dim, juce::Justification::centred);
                text (foot.withTrimmedTop (foot.getHeight() / 2 - 2).withTrimmedBottom (8), "On a Mac: System Settings, Privacy & Security, Local Network, Mini-J Remote on.", 16, dim, juce::Justification::centred);
            }
            return;
        }
        // under each column, what its encoder is on and which macro its fader has
        const float gap = view.columnX (1) - view.columnX (0); const bool fits = gap > 100.0f && view.columnX (3) - view.columnX (2) > 100.0f && view.columnX (0) > 40.0f && view.columnX (3) < (float) getWidth() - 40.0f;
        for (int c = 0; c < 4; ++c)
        {
            const auto& k = client.col (c); const float w = fits ? gap : (float) getWidth() / 4.0f, x = fits ? view.columnX (c) : w * ((float) c + 0.5f);
            auto q = juce::Rectangle<float> (x - w * 0.5f, (float) foot.getY(), w, (float) foot.getHeight()).reduced (5, 0).toNearestInt();
            const auto ink = k.muted ? slots[0] : k.mode == 2 ? bone : k.mode == 1 ? ice : bone;
            text (q.removeFromTop (38).withTrimmedTop (12), k.muted ? "MUTED" : k.knobSays.isEmpty() ? (k.knobLive ? "STACK " + juce::String (c + 1) : juce::String ("EMPTY")) : k.knobSays, 18, k.knobLive || k.muted ? ink : dim, juce::Justification::centred, true);
            text (q.removeFromTop (22), k.faderLive ? k.faderSays : "NO MACRO", 15, dim.brighter (k.faderLive ? 0.25f : 0.0f), juce::Justification::centred);
            if (k.mode == 2 && ! k.muted) { const auto* p = hand::colour (k.param); g.setColour (juce::Colour (p[0], p[1], p[2])); g.fillRoundedRectangle (juce::Rectangle<float> (x - 16, (float) foot.getY() + 4.0f, 32, 4), 2.0f); }       // (its colour beside its name, and the name as easy to read as any)
            takeAt[(size_t) c] = {};
            if (k.takes && k.mode == 0 && ! k.muted)
            {
                // whose the stack is, and the way to change that
                const bool mine = k.own == 1; const auto r = q.removeFromTop (30).withSizeKeepingCentre (juce::jmin (118, q.getWidth()), 26); takeAt[(size_t) c] = r;
                g.setColour (mine ? bone : green.withAlpha (0.18f)); g.fillRoundedRectangle (r.toFloat(), 6.0f); g.setColour (mine ? bone : green); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 6.0f, 1.2f);
                text (r, mine ? "LET GO" : k.own == 2 ? "RETURNING" : "TAKE OVER", 14, mine ? juce::Colour (0xff1b1a16) : green, juce::Justification::centred);
            }
            else if (k.travels) { g.setColour (green); g.fillRoundedRectangle (juce::Rectangle<float> (x - 11, (float) foot.getY() + 5.0f, 22, 3), 1.5f); }
        }
    }

    // ---- the mouse
    void mouseDown (const juce::MouseEvent& e) override
    {
        grabKeyboardFocus(); last = e.position; start = e.position; moved = false; hold = View::Hit();
        if (e.eventComponent != &view) for (int c = 0; c < 4; ++c) if (takeAt[(size_t) c].contains (e.getPosition()) && client.state() == RemoteClient::joined) { client.takeOver (c); return; }
        if (e.eventComponent != &view) { if (canChoose() && nameAt.contains (e.getPosition())) menu(); return; }
        const auto h = view.at (e.position);
        if (e.mods.isPopupMenu() || h.what == View::nothing) { orbit = true; return; }
        if (client.state() != RemoteClient::joined) return;
        hold = h;
        if (h.what == View::aKnob) { twice = e.getNumberOfClicks() % 2 == 0 && still && stillAt == h.c; if (twice) client.knob (h.c, true); }
        else if (h.what == View::aFader) { from = client.col (h.c).fader; grip = view.faderPlace (e.position); }
        else if (e.mods.isShiftDown()) { hold = View::Hit(); if (latched == h.c) { press (h.c, false); latched = -1; } else { if (latched >= 0) press (latched, false); latched = h.c; press (h.c, true); } }
        else if (latched >= 0)
        {
            // (the key held for the mouse is let go with this one; but the left two are the tempo, which stays up until either is clicked)
            if (latched == h.c || tempoHeld) { press (latched, false); press (tempoWith, false); latched = -1; tempoHeld = false; hold = View::Hit(); }
            else { press (h.c, true); if (latched < 2 && h.c < 2) { tempoHeld = true; tempoWith = h.c; hold = View::Hit(); } }
        }
        else press (h.c, true);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.eventComponent != &view) return;
        const auto d = e.position - last; const float fine = e.mods.isShiftDown() ? 5.0f : 1.0f;
        if (orbit) { auto y = view.eye(); y.turn -= d.x * 0.35f; y.tilt += d.y * 0.3f; view.setEye (y); last = e.position; return; }
        if (hold.what == View::aKnob)
        {
            if (! moved && e.position.getDistanceFrom (start) < 3.0f) return;
            if (! moved) { moved = true; last = e.position; return; }
            turn (hold.c, -d.y / ((client.col (hold.c).mode == 0 ? 900.0f : 300.0f) * fine)); last = e.position;
        }
        else if (hold.what == View::aFader)
        {
            const float now = view.faderPlace (e.position); from += (now - grip) / fine; grip = now;
            client.fader (hold.c, from); mine[(size_t) hold.c] = juce::jlimit (0.0f, 1.0f, from); mineAt[(size_t) hold.c] = juce::Time::getMillisecondCounter(); draw();
        }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.eventComponent != &view) return;
        if (orbit) { orbit = false; return; }
        if (hold.what == View::aKnob) { still = ! moved; stillAt = hold.c; if (twice) client.knob (hold.c, false); twice = false; }
        else still = false;
        if (hold.what == View::aKey) { press (hold.c, false); if (latched >= 0 && ! tempoHeld) { press (latched, false); latched = -1; } }
        hold = View::Hit();
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override { if (e.eventComponent == &view && view.at (e.position).what == View::nothing) view.setEye ({}); }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (e.eventComponent != &view) return;
        const float d = (w.deltaY != 0 ? w.deltaY : w.deltaX) * (w.isReversed ? -1.0f : 1.0f); const auto h = view.at (e.position);
        if (h.what == View::aKnob) { turn (h.c, d * (client.col (h.c).mode == 0 ? 0.15f : 0.3f) / (e.mods.isShiftDown() ? 5.0f : 1.0f)); return; }
        if (h.what == View::nothing) { auto y = view.eye(); y.near_ *= std::exp (d * 0.8f); view.setEye (y); }
    }
    void mouseMagnify (const juce::MouseEvent&, float s) override { auto y = view.eye(); y.near_ *= s; view.setEye (y); }

    void mouseMove (const juce::MouseEvent& e) override { const bool o = e.eventComponent == this && canChoose() && nameAt.contains (e.getPosition()); if (o != overName) { overName = o; repaint (top); } }
    void mouseExit (const juce::MouseEvent&) override { if (overName) { overName = false; repaint (top); } }

    // ---- its modules: every one it has, to be chosen from; and more of them, from files
    bool canChoose() const { return client.state() == RemoteClient::joined; }
    void menu()
    {
        // (what it knows of its sound's ways out is asked for here: a moment, and the menu has it)
        client.soundDo (rl::dTell); juce::Component::SafePointer<Remote> me (this); juce::Timer::callAfterDelay (150, [me] { if (me != nullptr) me->menuNow(); });
    }
    juce::PopupMenu soundMenu (std::vector<std::function<void()>>& does)
    {
        juce::PopupMenu m; const auto s = client.sound(); auto add = [&] (const juce::String& t, bool on, std::function<void()> f) { does.push_back (std::move (f)); m.addItem (2000 + (int) does.size() - 1, t, true, on); };
        m.addSectionHeader (s.says); add ("Any USB interface", s.how == SoundHow::any, [this] { client.soundDo (rl::dAny); });
        for (auto& o : s.outs) if (! o.blue) add (o.name, o.chosen, [this, o] { client.soundDo (rl::dInterface, 0, o.id); });
        if (s.how != SoundHow::bluetooth && s.pairs > 1) { m.addSectionHeader ("Outputs"); for (int i = 0; i < juce::jmin (16, s.pairs); ++i) add (juce::String (i * 2 + 1) + " and " + juce::String (i * 2 + 2), s.pair == i, [this, i] { client.soundDo (rl::dPair, i); }); }
        if (s.bluetooth)
        {
            m.addSectionHeader ("Bluetooth (heard late)"); for (auto& o : s.outs) if (o.blue) add (o.name + (o.paired ? "" : "  (new)"), o.chosen, [this, o] { client.soundDo (rl::dHeadphones, 0, o.id); });
            if (s.how == SoundHow::bluetooth) for (const int v : { 100, 80, 60, 40, 20 }) add ("Level " + juce::String (v) + " %", std::abs (s.level - v) < 10, [this, v] { client.soundDo (rl::dLevel, v); });
            add (s.looking ? "Looking..." : "Look for headphones, then open this again", false, [this] { client.soundDo (rl::dLook); });
        }
        return m;
    }
    struct SoundHow { enum { any = 0, interface_, bluetooth }; };
    void menuNow()
    {
        juce::PopupMenu m; const auto mods = client.modules(); const auto units = client.units();
        for (int i = 0; i < mods.size(); ++i) m.addItem (i + 1, juce::String (i + 1) + "   " + mods[i], true, i == client.face().module);
        if (units.size() > 1) { m.addSectionHeader ("Mini-Js on this network"); for (int i = 0; i < units.size(); ++i) m.addItem (1000 + i, units[i], true, units[i] == client.unit()); }
        auto does = std::make_shared<std::vector<std::function<void()>>>(); m.addSeparator(); m.addSubMenu ("Sound output", soundMenu (*does));
        juce::Component::SafePointer<Remote> me (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (nameAt)), [me, units, does] (int r) { if (me == nullptr || r <= 0) return; if (r >= 2000) { if (r - 2000 < (int) does->size()) (*does)[(size_t) (r - 2000)](); return; } if (r >= 1000) me->client.choose (units[r - 1000]); else me->client.pick (r - 1); });
    }
    static bool isModule (const juce::String& f) { const auto n = f.toLowerCase(); return n.endsWith (".sf000") || n.endsWith (".sf000.zip") || n.endsWith (".sf000.json"); }
    void add (const juce::StringArray& files) { for (auto& f : files) if (isModule (f)) queue.addIfNotAlreadyThere (f); sendNext(); }
    void sendNext()
    {
        const auto how = client.sending().how; if (queue.isEmpty() || client.state() != RemoteClient::joined || how == RemoteClient::Sending::going || how == RemoteClient::Sending::waits) return;
        const auto f = queue[0]; queue.remove (0); client.send (juce::File (f)); repaint (top);
    }
    void choose()
    {
        chooser = std::make_unique<juce::FileChooser> ("Modules for the Mini-J", juce::File(), "*.sf000;*.sf000.zip;*.sf000.json");
        juce::Component::SafePointer<Remote> me (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems, [me] (const juce::FileChooser& c) { if (me == nullptr) return; juce::StringArray a; for (auto& f : c.getResults()) a.add (f.getFullPathName()); me->add (a); });
    }
    bool isInterestedInFileDrag (const juce::StringArray& files) override { if (client.state() != RemoteClient::joined) return false; for (auto& f : files) if (isModule (f)) return true; return false; }
    void fileDragEnter (const juce::StringArray&, int, int) override { over = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { over = false; repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override { over = false; add (files); repaint(); }

    // ---- the computer's keys
    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k.getModifiers().isCommandDown()) return false;
        if (k == juce::KeyPress::spaceKey) { client.run(); return true; }
        const auto t = juce::CharacterFunctions::toLowerCase (k.getTextCharacter());
        if (t == 'm') { client.next(); return true; }
        if (t == '0') { view.setEye ({}); return true; }
        return juce::String ("1234qwer!@#$").containsChar (t);
    }
    bool keyStateChanged (bool) override
    {
        const bool other = juce::ModifierKeys::currentModifiers.isCommandDown();
        static constexpr int nums[4] { '1', '2', '3', '4' }, lets[4] { 'q', 'w', 'e', 'r' };
        auto isDown = [] (int c) { return juce::KeyPress::isKeyCurrentlyDown (c) || juce::KeyPress::isKeyCurrentlyDown (juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) c)); };
        for (int c = 0; c < 4; ++c)
        {
            fingers (c, ! other && isDown (nums[c]));
            const bool d = ! other && isDown (lets[c]);
            if (d != knobs[(size_t) c]) { knobs[(size_t) c] = d; client.knob (c, d); }
        }
        return false;
    }
    void focusLost (FocusChangeType) override { if (! isMouseButtonDownAnywhere()) letGo(); }
    void letGo() { for (int c = 0; c < 4; ++c) { fingers (c, false); if (knobs[(size_t) c]) { knobs[(size_t) c] = false; client.knob (c, false); } } }
    void fingers (int c, bool d) { if (d != byKey[(size_t) c]) { byKey[(size_t) c] = d; press (c, d); } }

    void press (int c, bool d) { if (down[(size_t) c] == d) return; down[(size_t) c] = d; client.key (c, d); }
    void turn (int c, float by) { client.turn (c, by); look.knob[(size_t) c] = std::fmod (look.knob[(size_t) c] + by * (client.col (c).mode == 0 ? 720.0f : 300.0f), 360.0f); draw(); }

private:
    struct Key : juce::Button
    {
        explicit Key (const juce::String& n) : juce::Button (n) {}
        void paintButton (juce::Graphics& g, bool over, bool dn) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f); const bool on = getToggleState(), en = isEnabled();
            g.setColour (on ? ui::green.withAlpha (dn ? 0.7f : 1.0f) : ui::plate.brighter (dn ? 0.25f : over && en ? 0.12f : 0.0f)); g.fillRoundedRectangle (r, 5);
            g.setColour (on ? ui::green : ui::line.brighter (over && en ? 0.3f : 0.0f)); g.drawRoundedRectangle (r, 5, 1);
            g.setColour (on ? ui::ground : ui::bone.withAlpha (en ? 1.0f : 0.35f)); g.setFont (ui::face (17, true)); g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred);
        }
    };
    void changed()
    {
        const bool in = client.state() == RemoteClient::joined; const auto now = juce::Time::getMillisecondCounter();
        if (in != wasIn) { wasIn = in; since = now; if (! in) { down.fill (false); byKey.fill (false); knobs.fill (false); latched = -1; tempoHeld = false; hold = View::Hit(); mineAt.fill (0); } }
        addKey.setEnabled (in); if (! in) queue.clear(); sendNext();
        runKey.setEnabled (in); nextKey.setEnabled (in && client.face().modules > 1);
        runKey.setButtonText (in && client.face().run ? "STOP" : "RUN"); runKey.setToggleState (in && client.face().run, juce::dontSendNotification);
        draw();
        repaint (top); repaint (foot);
    }
    void draw()
    {
        const auto now = juce::Time::getMillisecondCounter(); const bool in = client.state() == RemoteClient::joined;
        for (int c = 0; c < 4; ++c)
        {
            const auto i = (size_t) c;
            // (what a hand here has just done to a fader is true at once; the box's own word for it is a moment behind)
            const float is = in ? client.col (c).fader : 0.0f, to = mineAt[i] != 0 && now - mineAt[i] < 400 ? mine[i] : is;
            look.fader[i] = std::abs (to - look.fader[i]) < 0.002f || (mineAt[i] != 0 && now - mineAt[i] < 400) ? to : look.fader[i] + (to - look.fader[i]) * 0.35f;
            const float k = down[i] ? 1.0f : 0.0f; look.key[i] = std::abs (k - look.key[i]) < 0.02f ? k : look.key[i] + (k - look.key[i]) * 0.45f;
        }
        look.awake += ((in ? 1.0f : 0.0f) - look.awake) * 0.12f; if (std::abs ((in ? 1.0f : 0.0f) - look.awake) < 0.01f) look.awake = in ? 1.0f : 0.0f;
        look.lights = client.lights(); view.set (look);
    }
    void timerCallback() override
    {
        draw();
        if (client.state() != RemoteClient::joined && juce::Time::getMillisecondCounter() - since > 6000 && ! told) { told = true; repaint (foot); }
        else if (client.state() == RemoteClient::joined) told = false;
        if (const auto& s = client.sending(); s.at != saidAt && s.how > RemoteClient::Sending::waits && juce::Time::getMillisecondCounter() - s.at > 6000) { saidAt = s.at; repaint (top); }      // (said long enough)
        if (! hasKeyboardFocus (true) && (byKey != std::array<bool, 4>() || knobs != std::array<bool, 4>())) letGo();
    }

    Key runKey { "RUN" }, nextKey { "NEXT" }, addKey { "ADD MODULE" }; juce::Rectangle<int> top, foot, nameAt; std::array<juce::Rectangle<int>, 4> takeAt; juce::StringArray queue; std::unique_ptr<juce::FileChooser> chooser; bool over = false, overName = false; juce::uint32 saidAt = 0; View::Look look;
    juce::Point<float> last, start; View::Hit hold; bool moved = false, orbit = false, twice = false, still = false, tempoHeld = false, wasIn = false, told = false; int stillAt = -1, latched = -1, tempoWith = 0; float from = 0, grip = 0;
    std::array<bool, 4> down {}, byKey {}, knobs {}; std::array<float, 4> mine {}; std::array<juce::uint32, 4> mineAt {}; juce::uint32 since = 0;
    juce::TooltipWindow tips { this };
};

class App : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "Mini-J Remote"; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override { return true; }
    void initialise (const juce::String& line) override
    {
        const auto args = juce::JUCEApplicationBase::getCommandLineParameterArray(); juce::ignoreUnused (line);
        auto arg = [&] (const char* n) { const int i = args.indexOf (n); return i >= 0 && i + 1 < args.size() ? args[i + 1].unquoted() : juce::String(); };
        const auto where = arg ("--at"); const int port = arg ("--port").isNotEmpty() ? arg ("--port").getIntValue() : rl::kPort;
        window = std::make_unique<Window> (where, port);
        // --shot FILE [--turn DEG --tilt DEG --near N] [--size WxH] [--after MS] [--strips]: a picture, and it ends
        if (const auto f = arg ("--shot"); f.isNotEmpty())
        {
            auto& r = window->remote; const auto size = juce::StringArray::fromTokens (arg ("--size"), "x", ""); if (size.size() == 2) window->setContentComponentSize (size[0].getIntValue(), size[1].getIntValue());
            juce::MessageManager::getInstance()->runDispatchLoopUntil (arg ("--after").isNotEmpty() ? arg ("--after").getIntValue() : 2500);
            View::Eye e; if (arg ("--turn").isNotEmpty()) e.turn = arg ("--turn").getFloatValue(); if (arg ("--tilt").isNotEmpty()) e.tilt = arg ("--tilt").getFloatValue(); if (arg ("--near").isNotEmpty()) e.near_ = arg ("--near").getFloatValue();
            r.view.setEye (e);
            r.view.picture(); juce::MessageManager::getInstance()->runDispatchLoopUntil (400); auto im = r.view.picture(); std::printf ("%s\n", im.isValid() ? "drawn" : r.view.trouble().toRawUTF8());
            if (im.isValid())
            {
                auto all = r.createComponentSnapshot (r.getLocalBounds()); { juce::Graphics g (all); g.drawImage (im, r.view.getBounds().toFloat()); }
                const auto file = juce::File::getCurrentWorkingDirectory().getChildFile (f); file.deleteFile(); juce::FileOutputStream o (file); juce::PNGImageFormat().writeImageToStream (args.contains ("--bare") ? im : all, o);
            }
            setApplicationReturnValue (im.isValid() ? 0 : 1); quit();
        }
    }
    void shutdown() override { window = nullptr; }
    void systemRequestedQuit() override { quit(); }

private:
    struct Window : juce::DocumentWindow
    {
        Window (const juce::String& w, int p) : juce::DocumentWindow ("Mini-J Remote", ui::ground, juce::DocumentWindow::allButtons), remote (w, p)
        {
            juce::PropertiesFile::Options o; o.applicationName = "Mini-J Remote"; o.folderName = "Strange Frequencies"; o.filenameSuffix = ".settings"; o.osxLibrarySubFolder = "Application Support"; kept.setStorageParameters (o);
            setUsingNativeTitleBar (true); remote.setSize (760, 960); setContentNonOwned (&remote, true); setResizable (true, false); setResizeLimits (520, 560, 3000, 3000);
            const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay(); const auto room = d != nullptr ? d->userArea : juce::Rectangle<int> (0, 0, 1280, 800);
            if (! restoreWindowStateFromString (kept.getUserSettings()->getValue ("window"))) centreWithSize (juce::jmin (getWidth(), room.getWidth()), juce::jmin (getHeight(), room.getHeight() - 20));
            setVisible (true); remote.grabKeyboardFocus();
        }
        ~Window() override { kept.getUserSettings()->setValue ("window", getWindowStateAsString()); kept.saveIfNeeded(); clearContentComponent(); }
        void closeButtonPressed() override { juce::JUCEApplicationBase::quit(); }
        void activeWindowStatusChanged() override { if (isActiveWindow()) remote.grabKeyboardFocus(); else remote.letGo(); }
        juce::ApplicationProperties kept; Remote remote;
    };
    std::unique_ptr<Window> window;
};
}
START_JUCE_APPLICATION (sf0::App)
