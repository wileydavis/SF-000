// (Mini-J) Each module's own room: which reverb SPACE is, its CONFIG and four knobs, and the impulse responses given to it;
// and any lane's sample its snapshots play without naming. Included by Session.cpp.
//
// Kept in the module's wrapper as "room" (FORMAT.md, "A module's room"). A module without one is from before there were any,
// or has not been given one: it plays in whatever room it finds, as it always did, and nothing is made up for it. One is given
// by a hand (a file put on SPACE, another MODEL, or BIND), and from then on goes wherever the module goes.

// a setup as a file has it, read for a processor of a kind: its numbers, then what it names
static Engine::SetupState namedSetup (const var& v, const juce::String& module)
{
    NamedValues named;
    auto st = setupFromVar (v, &named);
    for (auto& nv : named)
    {
        float x = 0.0f;
        if (! Engine::fromName (module, nv.first, nv.second, x)) continue;
        st.push_back ({ nv.first, x });
        if (nv.first.startsWith ("m") && nv.first.endsWith ("_target")) st.push_back ({ nv.first.replace ("_target", "_to"), Engine::motionTo (module, x) });
    }
    Engine::motionRead (st, module, juce::Time::currentTimeMillis(), Session::kListsNow);
    return st;
}

juce::var Session::moduleRoom (int index) const
{
    if (index < 0 || index >= (int) modules.size()) return {};
    const var r = modules[(size_t) index].more.getProperty ("room", var());
    return r.isObject() && (int) r.getProperty ("v", 0) >= 1 ? r : var();
}

void Session::moduleRoomPut (int index, const var& room)
{
    if (index < 0 || index >= (int) modules.size()) return;
    auto& m = modules[(size_t) index];
    juce::DynamicObject::Ptr o = new juce::DynamicObject();
    if (auto* was = m.more.getDynamicObject()) for (auto& p : was->getProperties()) o->setProperty (p.name, p.value);
    if (room.isObject()) o->setProperty ("room", room); else o->removeProperty ("room");
    m.more = juce::var (o.get());
}

// The room as it stands: what a hand has set, and nothing of what the knobs, a macro or a wash are adding.
juce::var Session::roomNow() const
{
    const int model = engine.spaceModel();
    auto* o = new juce::DynamicObject(); const var out (o);
    o->setProperty ("v", 1);
    o->setProperty ("space", spaceModelName (model));
    auto st = engine.getSetup ({ 2, 0, 1 });
    st.erase (std::remove_if (st.begin(), st.end(), [] (const auto& kv) { return kv.first == "freeze" || kv.first == "throw"; }), st.end());      // (played, not set)
    o->setProperty ("setup", setupToVar (st, returnB (model).module));
    auto* kn = new juce::DynamicObject(); o->setProperty ("knobs", var (kn));
    for (int k = 0; k < 4; ++k) kn->setProperty (engine.control (cx::space (model, k)).id, base[(size_t) cx::space (model, k)]);
    o->setProperty ("places", refsToVar (engine.heldFiles ({ 2, 0, 1 })));
    return out;
}

// A room as SPACE is out of the box: what a new module opens in, whatever the one before it was in.
juce::var Session::roomPlain() const
{
    auto* o = new juce::DynamicObject(); const var out (o);
    o->setProperty ("v", 1); o->setProperty ("space", spaceModelName (0));
    o->setProperty ("setup", setupToVar (engine.initialSpace (0), returnB (0).module));
    auto* kn = new juce::DynamicObject(); o->setProperty ("knobs", var (kn));
    for (int k = 0; k < 4; ++k) { const auto& c = engine.control (cx::space (0, k)); kn->setProperty (c.id, c.def); }
    o->setProperty ("places", juce::Array<var>());
    return out;
}

// The samples the lanes hold that a snapshot of the module's plays without saying which: it would play whatever was there.
juce::var Session::roomSamples (int index) const
{
    juce::Array<var> out;
    if (index < 0 || index >= (int) modules.size()) return out;
    std::vector<juce::int64> ids;
    const var knobsOf = index == moduleIndex() ? moduleKnobsNow() : modules[(size_t) index].knobs;
    std::function<void (const var&)> walk = [&] (const var& knob)
    {
        if (auto* a = knob.getProperty ("snaps", var()).getArray()) for (auto& id : *a) ids.push_back ((juce::int64) id);
        if (auto* slots = knob.getProperty ("bank", var()).getProperty ("slots", var()).getArray()) for (auto& s : *slots) walk (s.getProperty ("knob", var()));
    };
    if (auto* a = knobsOf.getArray()) for (auto& k : *a) walk (k);
    for (int l = 0; l < kLanes; ++l)
    {
        if (engine.laneFile (l).isEmpty()) continue;
        bool wants = false;
        for (auto id : ids)
            if (const auto* s = findSnap (id); s != nullptr && s->hasSetup && (! s->hasFiles || s->laneFiles[(size_t) l].isEmpty()))
                for (auto* m : { "SAMPLE", "GRANULAR" }) wants = wants || engine.setupPlays ({ 0, l, 0 }, s->setup[(size_t) l], m);
        if (! wants) continue;
        auto* o = new juce::DynamicObject(); o->setProperty ("lane", l); o->setProperty ("file", refOf (engine.laneFile (l))); out.add (var (o));
    }
    return out;
}

// The module in the chassis is given the room it is heard in. Files of places it never goes to are another's, and are left out.
void Session::roomBind()
{
    if (roomWait) return;                       // (one is on its way in: that is its room)
    modulesReady();
    const int at = moduleIndex();
    var room = roomNow();
    if (auto* pl = room.getProperty ("places", var()).getArray(); pl != nullptr && pl->size() > 1)
    {
        std::array<bool, 8> goes {}; bool any = false;
        auto here = [&] (const Engine::SetupState& st)
        {
            float place = 0.0f; bool bands = false; std::array<float, 3> b {};
            for (auto& kv : st)
            {
                if (kv.first == "place") place = kv.second; else if (kv.first == "bands") bands = kv.second > 0.5f;
                else for (int k = 0; k < 3; ++k) if (kv.first == "b" + juce::String (k + 1) + "_place") b[(size_t) k] = kv.second;
            }
            goes[(size_t) juce::jlimit (0, 7, juce::roundToInt (place * 7.0f))] = true;
            if (bands) for (float x : b) if (const int k = juce::roundToInt (x * 8.0f); k > 0) goes[(size_t) juce::jlimit (0, 7, k - 1)] = true;
        };
        here (engine.getSetup ({ 2, 0, 1 }));
        for (auto& k : knobs)
        {
            for (auto id : k.snaps) if (const auto* s = findSnap (id); s != nullptr && s->hasSetup) here (s->retSetup[1]);
            for (auto& c : k.cfg) any = any || c.id == "place" || c.id.endsWith ("_place");       // (a macro that goes through them: all)
        }
        if (! any) for (int i = pl->size(); --i >= 0;) if (! goes[(size_t) juce::jlimit (0, 7, (int) (*pl)[i].getProperty ("place", 0))]) pl->remove (i);
    }
    if (const var sm = roomSamples (at); sm.size() > 0) room.getDynamicObject()->setProperty ("samples", sm);
    moduleRoomPut (at, room);
    roomWhy.clear();
    touch();
}

// One of its settings moved by a hand: that one, in the block it has. (Not the whole of it again: what else stands differently by
// then is what a snapshot put there.)
void Session::roomEdited (const juce::String& id, float v)
{
    const int at = moduleIndex(); const var was = moduleRoom (at);
    if (! was.isObject() || roomWait || id == "freeze" || id == "throw") return;
    var room = was.clone(); auto* o = room.getDynamicObject();
    const int model = engine.spaceModel();
    if (id.startsWith ("ret.")) { if (auto* k = room.getProperty ("knobs", var()).getDynamicObject()) k->setProperty (id, v); }
    else if (auto* s = o->getProperty ("setup").getDynamicObject()) s->setProperty (id, Engine::namedOf (returnB (model).module, id, v));
    moduleRoomPut (at, room);
}

// Before the module in the chassis is put away, copied or sent out: what it plays by that no snapshot of it says.
void Session::roomKept()
{
    const int at = moduleIndex(); const var was = moduleRoom (at);
    if (! was.isObject() || roomWait) return;
    const var sm = roomSamples (at), had = was.getProperty ("samples", var());
    if (juce::JSON::toString (sm) == juce::JSON::toString (had) || (sm.size() == 0 && ! had.isArray())) return;
    var room = was.clone();
    if (sm.size() > 0) room.getDynamicObject()->setProperty ("samples", sm); else room.getDynamicObject()->removeProperty ("samples");
    moduleRoomPut (at, room);
}

static juce::String roomPlaceSays (const Engine::FileRef& r) { return "SPACE, PLACE " + juce::String (r.place + 1); }

// The module just put in: its room asked for. It is in at once where there is nothing to read; otherwise what plays goes on where
// it is until it is ready.
void Session::roomLoad()
{
    roomWait = false; roomWhy.clear(); roomTimer.stopTimer();
    const int at = moduleIndex(); const var r = moduleRoom (at);
    if (! r.isObject()) return;                 // (from before there were rooms: it plays in the one it finds)
    Engine::Room room;
    const juce::String space = r.getProperty ("space", "REVERB").toString();
    room.model = -1;
    for (int m = 0; m < kSpaceModels; ++m) if (space == spaceModelName (m)) room.model = m;
    if (room.model < 0) { roomWhy = "ITS SPACE IS \"" + space.toUpperCase() + "\", WHICH THIS BUILD DOES NOT HAVE"; return; }
    room.setup = engine.initialSpace (room.model);              // (what the block does not name is as that reverb opens)
    for (auto& kv : namedSetup (r.getProperty ("setup", var()), returnB (room.model).module))
    {
        bool put = false; for (auto& s : room.setup) if (s.first == kv.first) { s.second = kv.second; put = true; }
        if (! put) room.setup.push_back (kv);
    }
    for (int k = 0; k < 4; ++k)
        if (const var v = r.getProperty ("knobs", var()).getProperty (juce::Identifier (engine.control (cx::space (room.model, k)).id), var()); ! v.isVoid()) room.knobs[(size_t) k] = juce::jlimit (0.0f, 1.0f, (float) v);
    room.files = refsFromVar (r.getProperty ("places", var()));
    juce::StringArray gone;
    for (auto& f : room.files) for (auto& p : f.files) { p = pathOf (p); if (! juce::File (p).existsAsFile()) gone.add (roomPlaceSays (f) + ": " + juce::File (p).getFileName()); }
    // its lanes' samples that no snapshot names
    if (auto* sm = r.getProperty ("samples", var()).getArray())
        for (auto& s : *sm)
        {
            const int l = (int) s.getProperty ("lane", -1); const juce::File f (pathOf (s.getProperty ("file", "").toString()));
            if (l < 0 || l >= kLanes) continue;
            if (! f.existsAsFile()) gone.add ("TRACK " + juce::String (l + 1) + ": " + f.getFileName());
            else if (engine.laneFile (l) != f.getFullPathName()) engine.loadFile (l, f);
        }
    if (! gone.isEmpty())
    {
        // (nothing is put in the place of what is missing, and the room that plays stays)
        roomWhy = "MISSING, " + gone.joinIntoString ("; ") + ". PUT THE FILE ON SPACE AGAIN TO GIVE IT BACK.";
        for (auto& f : room.files) for (auto& p : f.files) if (! juce::File (p).existsAsFile()) return;
    }
    roomNext = room; roomWait = true;
    if (juce::String why; engine.roomReady (room, why) != 1 || ! (room.files == engine.heldFiles ({ 2, 0, 1 }))) engine.roomStage (room);
    roomSettle (0);
}

// Is it ready? Then it is in, with the macros' ties to it made again. ms: how long this may be waited for (a start of the music).
bool Session::roomSettle (int ms)
{
    if (! roomWait) return true;
    const auto t0 = juce::Time::getMillisecondCounter();
    for (;;)
    {
        juce::String why;
        const int is = engine.roomReady (roomNext, why);
        if (is < 0) { roomWait = false; roomTimer.stopTimer(); roomWhy = "ITS ROOM COULD NOT BE READ: " + why; if (onChange) onChange(); return false; }
        if (is > 0) break;
        if (juce::Time::getMillisecondCounter() - t0 >= (juce::uint32) ms) { if (! roomTimer.isTimerRunning()) roomTimer.startTimer (15); return false; }
        juce::Thread::sleep (2);
    }
    roomWait = false; roomTimer.stopTimer();
    engine.roomTake (roomNext);
    for (int k = 0; k < 4; ++k) if (roomNext.knobs[(size_t) k] >= 0.0f) base[(size_t) cx::space (roomNext.model, k)] = roomNext.knobs[(size_t) k];
    // (a snapshot chosen since the module came on was for this room, and could not be put on another)
    if (baseId != 0) if (const auto* s = findSnap (baseId); s != nullptr && s->hasSetup)
    {
        engine.applySetup ({ 2, 0, 1 }, withMotion (engine, { 2, 0, 1 }, s->retSetup[1]));
        for (int k = 0; k < 4; ++k) base[(size_t) cx::space (roomNext.model, k)] = s->values[(size_t) cx::space (roomNext.model, k)];
    }
    roomNext = {};
    lawsSig = 0; motionLaws(); cfgLaws();
    applyMorph (0.0);
    touch();                                    // (a save made while it was on its way has the room before it)
    if (onChange) onChange();
    return true;
}

// What a module needs that is not in its own text: each audio file, for what, and how long it is.
std::vector<Session::Need> Session::moduleNeeds (int index) const
{
    std::vector<Need> out;
    if (index < 0 || index >= (int) modules.size()) return out;
    auto add = [&] (const juce::String& ref, const juce::String& what)
    {
        if (ref.isEmpty()) return;
        const juce::File f (pathOf (ref));
        for (auto& n : out) if (n.file == f.getFullPathName()) { if (! n.what.contains (what)) n.what << ", " << what; return; }
        out.push_back ({ f.getFullPathName(), what, f.existsAsFile() ? f.getSize() : -1 });
    };
    const var room = moduleRoom (index);
    for (auto& r : refsFromVar (room.getProperty ("places", var()))) for (auto& f : r.files) add (f, roomPlaceSays (r));
    if (auto* sm = (index == moduleIndex() && room.isObject() ? roomSamples (index) : room.getProperty ("samples", var())).getArray())
        for (auto& s : *sm) add (s.getProperty ("file", "").toString(), "TRACK " + juce::String ((int) s.getProperty ("lane", 0) + 1));
    std::set<juce::int64> seen;
    std::function<void (const var&)> walk = [&] (const var& knob)
    {
        if (auto* a = knob.getProperty ("snaps", var()).getArray())
            for (auto& id : *a)
                if (const auto* s = findSnap ((juce::int64) id); s != nullptr && seen.insert (s->id).second)
                {
                    for (int l = 0; l < kLanes; ++l) add (s->laneFiles[(size_t) l], "TRACK " + juce::String (l + 1));
                    for (int l = 0; l < kLanes; ++l) for (int k = 0; k < kSlots; ++k) for (auto& r : s->insFiles[(size_t) l][(size_t) k]) for (auto& f : r.files) add (f, "TRACK " + juce::String (l + 1) + ", EFFECT " + juce::String (k + 1));
                }
        if (auto* slots = knob.getProperty ("bank", var()).getProperty ("slots", var()).getArray()) for (auto& s : *slots) walk (s.getProperty ("knob", var()));
    };
    const var kn = index == moduleIndex() ? moduleKnobsNow() : modules[(size_t) index].knobs;
    if (auto* a = kn.getArray()) for (auto& k : *a) walk (k);
    return out;
}

// the same in words, for whoever is about to send it out
juce::String Session::moduleNeedsSay (int index) const
{
    juce::String t; const var room = moduleRoom (index);
    t << (room.isObject() ? "SPACE IS " + room.getProperty ("space", "").toString() + ", AS THIS MODULE HAS IT.\n"
                          : juce::String ("THIS MODULE HAS NO ROOM OF ITS OWN: IT WILL PLAY IN WHATEVER SPACE IT FINDS.\n"));
    const auto needs = moduleNeeds (index);
    juce::int64 all = 0; int missing = 0;
    auto size = [] (juce::int64 b) { return b >= 1000000 ? juce::String ((double) b / 1.0e6, 1) + " MB" : juce::String (juce::jmax ((juce::int64) 1, b / 1000)) + " KB"; };
    for (size_t i = 0; i < needs.size(); ++i)
    {
        const auto& n = needs[i];
        if (n.bytes < 0) ++missing; else all += n.bytes;
        if (i < 14) t << "\n" << juce::File (n.file).getFileName() << "  (" << n.what << (n.bytes < 0 ? "): MISSING" : ", " + size (n.bytes) + ")");
    }
    if (needs.size() > 14) t << "\nAND " << (int) needs.size() - 14 << " MORE";
    if (needs.empty()) t << "\nIT NEEDS NO AUDIO FILES.";
    else t << "\n\n" << (int) needs.size() << (needs.size() == 1 ? " AUDIO FILE, " : " AUDIO FILES, ") << size (all) << " IN ALL.";
    if (missing > 0) t << " " << missing << (missing == 1 ? " IS" : " ARE") << " MISSING: IT CANNOT BE EXPORTED UNTIL " << (missing == 1 ? "IT IS" : "THEY ARE") << " PUT BACK.";
    return t;
}
