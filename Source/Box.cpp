#include "Box.h"
#include "SoundThread.h"
#include "Midi.h"
#include "LinkSync.h"

namespace sf0
{
using namespace mjl;

Box::Box (Engine& e, Session& s, Setup su) : Unit (std::move (su)), panel (s), eng (e), ses (s)
{
    panel.onSay = [this] (const juce::String& w) { say (w); };
    panel.onRun = [this] { eng.setRunning (! eng.isRunning()); say (eng.isRunning() ? "RUN" : "STOP"); };
    panel.onNextModule = [this]
    {
        const int n = (int) ses.modules.size(), at = ses.moduleIndex();
        for (int i = 1; i < n; ++i)
            if (ses.moduleLoad ((at + i) % n)) { say ("MODULE " + ses.moduleName()); break; }
        moduleShown = true; moduleShownAt = juce::Time::getMillisecondCounter(); moduleShownN = juce::jmax (0, ses.moduleIndex());       // (one module only: its own number again)
    };
    ses.tempoIsModules = false;
    if (set.link != nullptr) ses.othersPlay = [k = set.link] { return k->othersPlay(); };
    ses.takeModuleTempo();
    if (set.remote != 0)
    {
        remote = std::make_unique<RemoteHost> (juce::jmax (0, set.remote), set.web);
        remote->logsIn (set.logs);
        remote->onSay = [this] (const juce::String& w) { say (w); };
        remote->onKnob = [this] (int c, bool d) { panel.knob (c, d, juce::Time::getMillisecondCounter(), MiniPanel::kTwiceFarMs); };
        remote->onKnobGone = [this] (int c) { panel.leave (c); };
        remote->onKey = [this] (int c, bool d) { panel.key (c, d, juce::Time::getMillisecondCounter()); };
        remote->onTurn = [this] (int c, float by) { panel.turn (c, by); };
        remote->onFader = [this] (int c, float to) { parked[(size_t) c] = juce::jlimit (0.0f, 1.0f, to); panel.fader (c, to); };        // (a remote's fader stands where the macro is: it never has to be picked up. The board's own then has to.)
        remote->onRun = [this] { panel.onRun(); };
        remote->onNext = [this] { panel.onNextModule(); };
        remote->onDrop = [this] (int i, const juce::String& name) { dropModule (i, name); };
        remote->onPick = [this] (int i, const juce::String& name) { if (i >= 0 && i < (int) ses.modules.size() && ses.modules[(size_t) i].name.startsWith (name) && i != ses.moduleIndex() && ses.moduleLoad (i)) say ("MODULE " + ses.moduleName()); };
        remote->onFile = [this] (const juce::File& f, int who)
        {
            if (f.hasFileExtension ("minij"))      // (an update brought by a phone: it is looked at, and refused, by the one who does them)
            {
                const auto to = set.hereFor.getChildFile ("phone-" + juce::String (who) + "-" + juce::String (juce::Time::getMillisecondCounter()) + ".minij");
                const bool can = set.hereFor != juce::File() && ! eng.isRunning() && f.copyFileTo (to);
                f.getParentDirectory().deleteRecursively();
                if (can) { auto* o = new juce::DynamicObject(); o->setProperty ("do", "file"); o->setProperty ("file", to.getFileName()); wish (juce::var (o)); }
                remote->fileIs (who, can ? rl::fTaken : rl::fRefused, can ? "" : eng.isRunning() ? "Stop the music first" : "this Mini-J cannot take updates this way");
                return;
            }
            sent.push_back ({ f, who }); if (eng.isRunning()) remote->fileIs (who, rl::fWaits, "it is here: it is taken in when the music stops");
        };
        remote->onNet = [this] (int what, bool hidden, const juce::String& ssid, const juce::String& word) { netDo (what, hidden, ssid, word); };
        remote->onUpdate = [this] (int what) { updateDo (what); };
        remote->onSound = [this] (int what, int figure, const juce::String& s) { soundDo (what, figure, s); };
        if (remote->port() == 0) say ("no remote: its port is taken");
        if (const int w = remote->webPort(); w > 0) say ("played from a browser at http://" + juce::SystemStats::getComputerName() + ".local" + (w == 80 ? juce::String() : ":" + juce::String (w)));
    }
    build = (int) juce::JSON::parse (juce::File::getSpecialLocation (juce::File::currentExecutableFile).getLinkedTarget().getSiblingFile ("VERSION.json")).getProperty ("build", 0);
    begin();
}
Box::~Box() { remote = nullptr; for (auto& f : sent) f.first.getParentDirectory().deleteRecursively(); panel.letGo(); stop(); ses.othersPlay = nullptr; }

void Box::turned (int c, int by) { panel.turnClicks (c, by, juce::Time::getMillisecondCounter()); }
// As the box comes up its faders are the truth: each one's macro goes to where the fader stands (take). After that a fader
// stands where the hand left it, whatever its macro has come to since (another module). It
// takes hold when it comes to where the macro is, and until then its light blinks: nothing ever jumps.
void Box::fader (int c, float to, bool take)
{
    auto& f = faders[(size_t) c];
    const float from = f.at;
    f.at = to;
    if (! ses.knobLive (c)) { f.picked = false; return; }
    const float is = ses.value (cx::kSnap + c);
    if (f.picked && std::abs (is - f.sent) > 0.004f) f.picked = false;
    if (! f.picked) f.picked = std::abs (to - is) < 0.02f || (from >= 0.0f && (from - is) * (to - is) <= 0.0f);
    f.picked = f.picked || take;
    if (f.picked) { panel.fader (c, to); f.sent = ses.value (cx::kSnap + c); }
}

void Box::tick (juce::uint32 now)
{
    panel.tick (now);
    gapTick (now);
    for (int c = 0; c < 4; ++c)
    {
        auto& f = faders[(size_t) c];
        if (! ses.knobLive (c)) f.picked = false;
        else if (const float is = ses.value (cx::kSnap + c); std::abs (is - f.sent) > 0.004f) { f.picked = f.at >= 0.0f && std::abs (f.at - is) < 0.02f; if (f.picked) f.sent = is; }
    }
    if (askedRun.exchange (0) > 0) panel.onRun();
    if (askedNext.exchange (0) > 0) panel.onNextModule();
    if (! sent.empty() && ! eng.isRunning())
    {
        const auto one = sent.front(); sent.erase (sent.begin());
        takeFiles ({ one.first }, false); one.first.getParentDirectory().deleteRecursively();
        if (remote != nullptr) remote->fileIs (one.second, tookWhy.isEmpty() ? rl::fTaken : rl::fRefused, tookWhy.isEmpty() ? ses.moduleName() : tookWhy);
    }
    clockTick (now);
    if (now - updateAt >= 1000) { updateAt = now; updateTick (now); }
    if (now - stickAt >= 1000) { stickAt = now; stickTick(); }
}
void Box::lights (juce::uint8* w, juce::uint32 now)
{
    static constexpr uint8_t warm[3] = { 255, 214, 160 }, blue[3] = { 0, 120, 255 };
    static constexpr uint8_t slot[4][3] = { { 255, 0, 0 }, { 255, 95, 0 }, { 255, 200, 0 }, { 0, 255, 40 } };      // red, orange, yellow, green
    auto put = [&] (int light, const uint8_t* rgb, float v) { v = juce::jlimit (0.0f, 1.0f, v); for (int k = 0; k < 3; ++k) w[light * 3 + k] = (uint8_t) ((float) rgb[k] * v + 0.5f); };
    if (moduleShown && now - moduleShownAt > 1000) moduleShown = false;
    if (shownAt != 0 && now - shownAt > 2000) shownAt = 0;
    const float beat = panel.beat();
    const bool led = (set.midi != nullptr && set.midi->followsClock()) || (set.link != nullptr && set.link->withOthers());
    for (int c = 0; c < 4; ++c)
    {
        if (shownAt != 0)       // a stick has been read: every light green, or red if any of its files could not be
        {
            for (int i = 0; i < 12; ++i) put (ringLight (c, i), slot[shownBad > 0 ? 0 : 3], 0.5f);
            continue;
        }
        const auto mode = panel.mode (c);
        const auto* ink = mode == MiniPanel::parameter ? hand::colour (panel.param (c)) : mode == MiniPanel::level ? blue : warm;
        for (int i = 0; i < kArc; ++i) put (ringLight (c, i), ink, moduleShown ? (i <= moduleShownN % kArc ? 0.8f : 0.0f) : panel.ringAt (c, i, now) * 0.7f * panel.ringLevel (c) * panel.breath (c, now));
        if (panel.redFoot (c)) put (ringLight (c, kArc), slot[0], panel.footAt (c, now));
        else put (ringLight (c, kArc), ink, eng.isRunning() ? 0.12f + 0.88f * beat : led ? 0.6f : 0.12f);
        const auto* mine = mode == MiniPanel::parameter ? hand::colour (panel.param (c)) : slot[panel.slot (c)];
        const bool waits = mode != MiniPanel::parameter && ! faders[(size_t) c].picked && faders[(size_t) c].at >= 0.0f && ses.knobLive (c);
        put (keyLight (c), mine, panel.holding (c) ? 1.0f : waits ? (now / 160 % 2 ? 0.7f : 0.08f) : ses.knobLive (c) || mode == MiniPanel::parameter ? 0.7f * panel.keyGlow (c, now) : 0.0f);
    }
    remoteTick (w);
}

// What a remote shows: the lights as the board has them, and the words a box has no room for.
void Box::remoteTick (const juce::uint8* rgb)
{
    if (remote == nullptr || remote->players() == 0) return;
    const auto now = juce::Time::getMillisecondCounter();
    // (Bluetooth has the same aerial as the Wi-Fi: while the sound goes that way, a dozen pictures of the lights a second do)
    if (soundWish().how != SoundWish::bluetooth || now - litAt >= 80) { litAt = now; remote->lights (rgb); }
    for (int c = 0; c < 4; ++c)
    {
        rl::Col k; k.mode = panel.mode (c); k.param = panel.param (c); k.knobLive = panel.live (c); k.faderLive = ses.knobLive (c); k.muted = panel.muted (c);
        k.travels = ses.travels (MiniPanel::stackOf (c)); k.takes = ses.travelTakes (MiniPanel::stackOf (c)); k.own = ses.travelState (MiniPanel::stackOf (c)) == TravelRun::taken ? (int) TravelRun::manual : ses.travelOwn (MiniPanel::stackOf (c)); k.knob = juce::roundToInt (panel.value (c) * 1000.0f) / 1000.0f; k.knobSays = panel.shows (c);
        if (k.faderLive) { k.fader = juce::roundToInt (ses.value (cx::kSnap + c) * 4095.0f) / 4095.0f; k.faderSays = ses.knobs[(size_t) c].name; }
        else k.fader = parked[(size_t) c];
        k.shows = k.mode == MiniPanel::parameter && ! panel.tempoUp() && ! moduleShown && shownAt == 0; k.both = panel.bipolar (c); k.added = panel.added (c) != 0.0; k.held = panel.holding (c);
        k.mark = panel.markSeq (c); k.left = (int) (hand::kShownMs - panel.marked (c, now));
        remote->col (c, k);
    }
    if (ses.moduleIndex() != gapModule) { gapModule = ses.moduleIndex(); gapsThen = gaps; }        // (a remote is told of those since this module came on: which of them is too much is what is asked)
    { const juce::ScopedLock g (nameLock); logName = ses.moduleName(); }
    face.gaps = gaps - gapsThen;
    if (now - facedAt >= 1000) { facedAt = now; face.load = juce::roundToInt (eng.cpu.load() * 100.0f); face.temp = juce::roundToInt (boardTemp()); }
    face.run = eng.isRunning(); face.board = linked(); face.sound = heard(); face.tempo = (float) juce::roundToInt (eng.tempo() * 10.0) / 10.0f;
    face.module = ses.moduleIndex(); face.modules = (int) ses.modules.size(); face.name = ses.moduleName();
    remote->face (face);
    juce::StringArray names; for (auto& m : ses.modules) names.add (m.name);
    remote->modules (names);
    if (soundAskedAt != 0 && now - soundAskedAt < 8000 && now - soundToldAt >= 500) soundTell();
}

// Where the sound goes, asked for from a remote. (Anyone on the network can: it is only ever one of the places there are.)
void Box::soundDo (int what, int figure, const juce::String& s)
{
    auto w = soundWish(); soundAskedAt = juce::Time::getMillisecondCounter();
    switch (what)
    {
        case rl::dTell:       bluetooth(); break;
        case rl::dAny:        w.how = SoundWish::any; w.pair = 0; soundTo (w); break;
        case rl::dInterface:  if (interfaces (false).contains (s)) { if (w.how != SoundWish::interface_ || w.name != s) w.pair = 0; w.how = SoundWish::interface_; w.name = s; soundTo (w); } break;
        case rl::dHeadphones: for (auto& d : bluetooth()->devices()) if (d.mac == s && d.sound) { const bool again = w.how == SoundWish::bluetooth && w.mac == s; w.how = SoundWish::bluetooth; w.mac = s; w.name = d.name; w.pair = 0; soundTo (w); if (again) bluetooth()->use (s); break; } break;
        case rl::dLook:       bluetooth()->look(); interfaces (true); break;
        case rl::dForget:     bluetooth()->forget (s); if (w.how == SoundWish::bluetooth && w.mac == s) { w.how = SoundWish::any; soundTo (w); } break;
        case rl::dPair:       if (w.how != SoundWish::bluetooth && figure < pairs()) { if (w.how == SoundWish::any) { if (const auto* d = set.devices->getCurrentAudioDevice()) w.name = d->getName(); else break; } w.how = SoundWish::interface_; w.pair = figure; soundTo (w); } break;
        case rl::dLevel:      w.level = (float) juce::jmin (100, figure) / 100.0f; soundTo (w); break;
        default: break;
    }
    soundTell();
}
void Box::soundTell()
{
    if (remote == nullptr) return;
    soundToldAt = juce::Time::getMillisecondCounter(); const auto& w = soundWish(); auto* b = bluetooth();
    rl::Sound t; t.how = w.how; t.pair = w.pair; t.pairs = juce::jmin (32, pairs()); t.level = juce::roundToInt (w.level * 100.0f); t.bluetooth = b->there(); t.looking = b->looking(); t.heard = heard(); t.says = soundSays();
    for (auto& n : interfaces (false)) { rl::Out o; o.id = n; o.name = n.upToFirstOccurrenceOf (",", false, false); o.chosen = w.how == SoundWish::interface_ && w.name == n; if (n.getNumBytesAsUTF8() <= 120) t.outs.push_back (o); }
    for (auto& d : b->devices()) if (d.sound) { rl::Out o; o.blue = true; o.id = d.mac; o.name = d.name; o.paired = d.paired; o.connected = d.connected; o.chosen = w.how == SoundWish::bluetooth && w.mac == d.mac; t.outs.push_back (o); }
    remote->sound (t);
}

// ---- its updates
void Box::wish (const juce::var& w, const char* name) { const auto f = set.hereFor.getChildFile (juce::String (name) + ".new"); if (set.hereFor != juce::File() && f.replaceWithText (juce::JSON::toString (w))) f.moveFileTo (set.hereFor.getChildFile (juce::String (name) + ".json")); }
void Box::netDo (int what, bool hidden, const juce::String& ssid, const juce::String& word)
{
    static const char* const names[] = { "", "look", "join", "own", "forget", "country", "done" };
    if (what < rl::nLook || what > rl::nDone) return;
    auto* o = new juce::DynamicObject(); const juce::var w (o); o->setProperty ("do", names[what]);
    if (ssid.isNotEmpty()) o->setProperty ("ssid", ssid);
    if (what == rl::nJoin) { o->setProperty ("word", word); o->setProperty ("hidden", hidden); }
    wish (w, "net-wish");
}
void Box::updateDo (int what)
{
    auto* o = new juce::DynamicObject(); const juce::var w (o);
    switch (what)
    {
        case rl::uCheck:   o->setProperty ("do", "check"); break;
        case rl::uInstall: if (eng.isRunning()) return; o->setProperty ("do", "install"); break;
        case rl::uBack:    if (eng.isRunning()) return; o->setProperty ("do", "back"); break;
        case rl::uAutoOn: case rl::uAutoOff: o->setProperty ("do", "auto"); o->setProperty ("on", what == rl::uAutoOn); break;
        case rl::uSeen:    o->setProperty ("do", "seen"); break;
        default: return;
    }
    wish (w);
}
void Box::updateTick (juce::uint32 now)
{
    if (set.hereFor == juce::File()) return;
    if (upSince == 0) { upSince = now; stoppedAt = now; }
    if (eng.isRunning()) stoppedAt = now;
    // (well: it has been up a while, its modules are here, and whoever makes the sound is being asked for it, second after second)
    const auto calls = eng.cbCalls.load(); callsMoved = calls != callsThen ? callsMoved + 1 : 0; callsThen = calls;
    auto* o = new juce::DynamicObject(); const juce::var w (o);
    o->setProperty ("build", build); o->setProperty ("at", (double) juce::Time::currentTimeMillis() / 1000.0); o->setProperty ("run", eng.isRunning());
    o->setProperty ("stopped", (int) ((now - stoppedAt) / 1000)); o->setProperty ("well", now - upSince > 10000 && callsMoved >= 5 && ! ses.modules.empty());
    const auto f = set.hereFor.getChildFile ("box.new"); if (f.replaceWithText (juce::JSON::toString (w))) f.moveFileTo (set.hereFor.getChildFile ("box.json"));
    if (const auto file = set.updates.getSiblingFile ("net.json"); file.getLastModificationTime() != netRead)
    {
        netRead = file.getLastModificationTime(); const auto v = juce::JSON::parse (file);
        if (v.isObject())
        {
            auto text = [&v] (const char* k) { return v.getProperty (k, "").toString(); }; const auto s = text ("state");
            net.there = v.getProperty ("there", false); net.own = v.getProperty ("own", false); net.wire = v.getProperty ("wire", false); net.setup = v.getProperty ("setup", false); net.only = v.getProperty ("only", false);
            net.state = s == "looking" ? rl::Net::looking : s == "joining" ? rl::Net::joining : rl::Net::idle; net.ssid = text ("ssid"); net.says = text ("says"); net.country = text ("country"); net.name = text ("name"); net.word = text ("word"); net.list.clear();
            if (auto* a = v.getProperty ("list", juce::var()).getArray()) for (auto& x : *a)
            { rl::NetOne n; n.ssid = x.getProperty ("ssid", "").toString(); n.signal = x.getProperty ("signal", 0); n.locked = x.getProperty ("locked", false); n.can = x.getProperty ("can", true); n.known = x.getProperty ("known", false); n.on = x.getProperty ("on", false); net.list.push_back (n); }
            if (remote != nullptr) remote->net (net);
        }
    }
    if (const auto t = set.updates.getLastModificationTime(); t != updatesRead)
    {
        updatesRead = t; const auto v = juce::JSON::parse (set.updates); if (! v.isObject()) return;
        auto text = [&v] (const char* k) { return v.getProperty (k, "").toString(); };
        const auto s = text ("state"); const auto had = up.offer;
        up.there = true; up.automatic = v.getProperty ("auto", false); up.ready = v.getProperty ("ready", false); up.bad = v.getProperty ("lastBad", false); up.test = text ("channel") == "test";
        up.state = s == "looking" ? rl::Update::looking : s == "fetching" ? rl::Update::fetching : s == "installing" ? rl::Update::installing : rl::Update::idle; up.part = v.getProperty ("part", 0);
        up.version = text ("version"); up.offer = text ("offer"); up.back = text ("back"); up.says = text ("says"); up.last = text ("last"); up.notes = text ("notes");
        if (up.offer != had && up.offer.isNotEmpty()) say ("there is a newer version: " + up.offer);
        if (remote != nullptr) remote->update (up);
    }
}

// Whose clock. Its own, sent to every MIDI port while it runs; until another's arrives while it stands still: then it follows
// that one (its start, its stop, its tempo), and goes back to its own two seconds after the other's has gone. Only while it
// stands still, because one that follows Mini-J may send Mini-J's own clock back to it.
void Box::clockTick (juce::uint32 now)
{
    if (eng.isRunning()) ranAt = now;
    if (now - clockAt < 100) return;
    clockAt = now;
    // others on the network come before a MIDI clock
    const int n = set.link != nullptr ? set.link->others() : 0;
    if (n != withN) { withN = n; say (n > 0 ? "playing with " + juce::String (n) + " on the network, at " + juce::String (set.link->tempo(), 1) : juce::String ("no one else on the network")); }
    if (set.midi == nullptr) return;
    if (n > 0) { if (set.midi->followsClock()) set.midi->setFollowsClock (false); return; }
    const double age = set.midi->clockAgeMs();
    if (! set.midi->followsClock()) { if (! eng.isRunning() && now - ranAt > 1000 && age < 200.0) { set.midi->setOnBeat (true); set.midi->setFollowsClock (true); say ("following the clock from outside"); } }
    else if (age > 2000.0) { set.midi->setFollowsClock (false); say ("its own clock again"); }
}

// A module deleted, from a remote: with the music stopped, by its name as well as its place, and never the last there is. The
// snapshots that only it had go with it, and so do the recordings that only they had. (There is nothing else on the box that
// could hold them, and nowhere there to find them again.)
void Box::dropModule (int i, const juce::String& name)
{
    if (i < 0 || i >= (int) ses.modules.size() || ses.modules.size() < 2 || ses.modules[(size_t) i].name.substring (0, 100) != name) return;
    if (eng.isRunning()) { say ("Stop the music to delete a module"); return; }
    const auto id = ses.modules[(size_t) i].id; const auto called = ses.modules[(size_t) i].name;
    if (i == ses.moduleIndex()) ses.moduleLoad (i + 1 < (int) ses.modules.size() ? i + 1 : i - 1);
    auto snapsOf = [] (const juce::var& knobs, std::set<juce::int64>& to)
    { if (auto* ks = knobs.getArray()) for (auto& k : *ks) if (auto* sn = k.getProperty ("snaps", juce::var()).getArray()) for (auto& n : *sn) to.insert ((juce::int64) n); };
    std::set<juce::int64> its, others; int at = -1;
    for (int m = 0; m < (int) ses.modules.size(); ++m) { const bool it = ses.modules[(size_t) m].id == id; if (it) at = m; snapsOf (ses.modules[(size_t) m].knobs, it ? its : others); }
    if (at < 0 || ! ses.moduleRemove (at)) return;
    for (auto& k : ses.knobs) others.insert (k.snaps.begin(), k.snaps.end());
    for (auto& s : ses.stacks) others.insert (s.snaps.begin(), s.snaps.end());
    for (auto& p : ses.arrangement) others.insert (p.snap);
    for (auto& k : ses.keptKnobs) snapsOf (juce::Array<juce::var> { k.knob }, others);
    for (const auto n : its) if (others.count (n) == 0 && (n < kCueNowId || n > kInitId + 5)) ses.remove (n);
    say (called + " deleted");
}

// Modules from a USB stick. The system mounts it to be read only (box/pi/install.sh), so it can be pulled out at any time.
// Every module file at its top is added to what is here; or, if it has a folder called REPLACE, that folder's take the place
// of everything here. Then the first of them is loaded. Only while the music is stopped: a stick put in before is taken then.
void Box::stickTick()
{
    if (set.sticks == juce::File()) return;
    std::set<juce::String> there;
    for (auto& d : set.sticks.findChildFiles (juce::File::findDirectories, false)) if (d.getNumberOfChildFiles (juce::File::findFilesAndDirectories) > 0) there.insert (d.getFullPathName());
    for (auto it = sticksSeen.begin(); it != sticksSeen.end();) it = there.count (*it) ? std::next (it) : sticksSeen.erase (it);
    if (eng.isRunning()) return;
    for (auto& d : there) if (sticksSeen.insert (d).second) { takeStick (juce::File (d)); return; }
}
void Box::takeStick (const juce::File& dir)
{
    const auto instead = dir.getChildFile ("REPLACE");
    const bool replace = instead.isDirectory();
    juce::Array<juce::File> files;
    for (auto& f : (replace ? instead : dir).findChildFiles (juce::File::findFiles, false)) if (Session::exchangeNamed (f) && ! f.getFileName().startsWithChar ('.')) files.add (f);      // (not a Mac's ._ files)
    files.sort();
    if (files.isEmpty()) { say ("a USB stick with no modules on it"); return; }
    takeFiles (files, replace);
}
// Module files, from a stick or from a remote. What came of the last of them: in tookWhy, empty if it was taken in.
void Box::takeFiles (const juce::Array<juce::File>& files, bool replace)
{
    shownGood = shownBad = 0;
    juce::StringArray ids;
    auto place = [&] (const juce::String& id) { for (size_t i = 0; i < ses.modules.size(); ++i) if (id.isNotEmpty() && ses.modules[i].id == id) return (int) i; return -1; };
    for (auto& f : files)
    {
        juce::File assets; juce::String why; juce::var got;
        const auto bundle = Session::exchangeReadFile (f, assets, why);
        if (bundle.isObject())
            for (const char* how : { "fail", "copy" })
            {
                auto* o = new juce::DynamicObject(); const juce::var options (o);
                o->setProperty ("onConflict", how);
                got = ses.exchangeImport (bundle, assets, options);
                if ((bool) got.getProperty ("applied", false)) break;
            }
        if (assets.getFileName().startsWith ("sf000-exchange-")) assets.deleteRecursively();
        const bool ok = (bool) got.getProperty ("applied", false);
        ++(ok ? shownGood : shownBad);
        tookWhy = ok ? juce::String() : why.isNotEmpty() ? why : juce::String ("it could not be read");
        say (juce::String (ok ? "took in " : "could not take in ") + f.getFileName() + (why.isNotEmpty() ? ": " + why : juce::String()));
        if (auto* a = got.getProperty ("objects", juce::var()).getArray(); ok && a != nullptr)
            for (auto& x : *a)
                if (x.getProperty ("kind", juce::var()).toString() == "module")
                {
                    const auto id = x.getProperty ("id", juce::var()).toString(), made = x.getProperty ("newId", juce::var()).toString();
                    ids.addIfNotAlreadyThere (made.isNotEmpty() ? made : id);
                    // (the same module, changed since: the stick's takes the place and the name of the one here)
                    if (const int was = place (id), now = place (made); made.isNotEmpty() && was >= 0 && now >= 0)
                    {
                        const auto name = ses.modules[(size_t) was].name;
                        if (ses.moduleIndex() == was) ses.moduleLoad (now);
                        ses.moduleRemove (was); ses.moduleRename (place (made), name);
                    }
                }
    }
    if (! ids.isEmpty() && place (ids[0]) >= 0)
    {
        ses.moduleLoad (place (ids[0]));
        // (only when every one of them came in: a stick half read never empties the box)
        if (replace && shownBad == 0) for (int i = (int) ses.modules.size(); --i >= 0;) if (! ids.contains (ses.modules[(size_t) i].id)) ses.moduleRemove (i);
    }
    ses.save();
    shownAt = juce::Time::getMillisecondCounter();
}

// The holes in the sound, as near as can be told from in here: a buffer that was not ready in its time, and an interface that ran dry
// (both of the same hole: one). The first seconds of an interface are its own affair. (What a radio loses after it has left is not seen.)
void Box::gapTick (juce::uint32 now)
{
    if (now - gapAt < 250) return;
    gapAt = now;
    const auto* d = set.devices != nullptr ? set.devices->getCurrentAudioDevice() : nullptr;
    const int late = eng.overCount.load(), dry = d != nullptr ? std::max (0, d->getXRunCount()) : 0, starts = eng.devStarts.load();
    if (starts != gapStarts || late < gapLate || dry < gapDry) { gapStarts = starts; gapQuiet = now + 4000; }
    else if ((juce::int32) (now - gapQuiet) >= 0) { dries += dry - gapDry; gaps += std::max (late - gapLate, dry - gapDry); }
    gapLate = late; gapDry = dry;
}

void Box::logMore (juce::DynamicObject& o)
{
    auto num = [&] (const char* k, double v, double unit = 100.0) { o.setProperty (k, std::round (v * unit) / unit); };
    num ("cpu", eng.cpu.load(), 1000.0); num ("cpu_most", eng.cpuMost.load(), 1000.0);
    const int ov = eng.overCount.load(); o.setProperty ("late", ov - overs); overs = ov;
    { const int g = gaps.load(), y = dries.load(); o.setProperty ("gaps", g - gapsWrote); o.setProperty ("ran_dry", y - driesWrote); gapsWrote = g; driesWrote = y; }
    const int ow = eng.overOwn.load(); o.setProperty ("late_own", ow - oversOwn); oversOwn = ow;
    auto spent = [] (const Engine::Slowest& s)
    {
        static const char* const names[12] = { "before", "knobs", "notes", "t1", "t2", "t3", "t4", "effects", "returns", "pockets", "master", "all" };
        juce::String w; w << "own " << juce::String (s.own, 2) << " wall " << juce::String (s.wall, 2);
        for (int i = 0; i < 12; ++i) w << " " << names[i] << " " << juce::String (s.at[(size_t) i], 2);
        return w << " faults " << s.faults << " aside " << s.switches;
    };
    if (const auto s = eng.takeSlowest(); s.wall > 0.0f) o.setProperty ("slowest", spent (s));
    // each late buffer, on what: and where the song was, which tracks were between two instruments (1 the first, 2, 4, 8), how many notes began in it
    juce::Array<juce::var> each; const double now = juce::Time::getMillisecondCounterHiRes();
    for (Engine::Late l; eng.takeLate (l);)
    {
        int cross = 0; for (int c = 0; c < 4; ++c) if (const int lane = mini::laneAt (c); lane >= 0 && (l.crossing >> lane & 1u) != 0) cross |= 1 << c;
        if (each.size() < 24) each.add ("ago " + juce::String (now - l.ms, 0) + " beat " + juce::String (l.beat, 2) + " cross " + juce::String (cross) + " notes " + juce::String (l.notes) + " " + spent (l.was));
    }
    if (! each.isEmpty()) o.setProperty ("each_late", each);
    if (const int x = eng.lateLost.exchange (0); x > 0) o.setProperty ("late_unkept", x);
    if (eng.isRunning())
    {
        // where the four stacks and the four faders stand: a stack on its way between two snapshots is one that moves from line to line
        juce::Array<juce::var> st, fa; for (int c = 0; c < 4; ++c) { st.add (std::round (eng.target (cx::kSnap + MiniPanel::stackOf (c)) * 1000.0f) / 1000.0f); fa.add (std::round (eng.target (cx::kSnap + c) * 1000.0f) / 1000.0f); }
        o.setProperty ("stacks", st); o.setProperty ("faders", fa); o.setProperty ("space", eng.spaceModel()); num ("beat", eng.songPos());
    }
    { const juce::ScopedLock g (nameLock); o.setProperty ("module", logName); }
    o.setProperty ("rt", SoundThread::priority.load()); o.setProperty ("core", SoundThread::core.load());
    if (eng.second != nullptr) { o.setProperty ("shared", (int) eng.second->shared.exchange (0)); o.setProperty ("alone", (int) eng.second->alone.exchange (0)); }
    o.setProperty ("run", eng.isRunning()); num ("peak", juce::jmax (eng.peakL.load(), eng.peakR.load()), 10.0);
}
}
