// SF-000: THE EXCHANGE (the hundred and seventy-fifth build).
//
// Things of the library as one file a tool can read and write: snapshots, macro and stack knobs kept, palettes (rack
// stacks), whole modules, arrangements and performance descriptors, with every snapshot, definition and audio file they
// need. The payloads are the session file's own (FORMAT.md): nothing here is a second reading of what a knob or a pattern
// means. What this adds is the envelope, the closure of what a thing needs, and taking one in whole or not at all.
//
// The public description is docs/authoring/EXCHANGE.md and schemas/exchange.schema.json; this file is what they describe.
// Everything here is the message thread's.

#include "Session.h"
#include "Build.h"
#include <map>
#include <set>
#include <juce_cryptography/juce_cryptography.h>

namespace sf0
{
using juce::var;
using juce::String;

namespace
{
constexpr int kExchangeVersion = 1;
constexpr int kMaxSnapshots = 4096, kMaxObjects = 1024, kMaxAssets = 4096;

// what a file may say it needs that this build can do
const char* const kCapabilities[] =
{
    "macro.panel-links.v1",         // a macro knob's ties to knobs of the rig
    "macro.config-links.v1",        // ... to CONFIG values (k 0 to 4)
    "macro.step-velocity.v2",       // ... to steps' velocities (k 5), a dark step brought up from nothing
    "macro.banks.v1",               // four macros to a fader
    "stack.scopes.v1",              // a stack's stops each with the parts it takes
    "stack.velocity-morph.v1",      // N lit: steps' velocities on the way
    "stack.instrument-blend.v1",    // M lit: models and samples
    "pattern.rest.v1",              // dark steps that hold a note
    "module.motion.v1",             // MOTION on a module's knobs
    "arrangement.native.v1",        // an arrangement as the instrument keeps one
    "performance.descriptor.v1",    // a performance descriptor (kept and carried; applied by no import)
    "macro.shapes.v1",              // a macro's ties each with a shape: its range, its curve, its points
    "module.room.v1"                // (Mini-J) a module with a room of its own: SPACE's reverb, its settings and its files
};

var newObject()                      { return var (new juce::DynamicObject()); }
juce::DynamicObject& obj (var& v)    { return *v.getDynamicObject(); }
var copyOf (const var& v)            { return juce::JSON::parse (juce::JSON::toString (v, true)); }

String freshId (const char* prefix)
{
    String id (prefix);
    juce::Random r;
    for (int i = 0; i < 13; ++i) id << String::charToString ((juce::juce_wchar) "abcdefghijklmnopqrstuvwxyz0123456789"[r.nextInt (36)]);
    return id;
}

// One text for one meaning: an object's keys in order, whatever order they were written in. Arrays keep their order.
void canonInto (const var& v, String& out)
{
    if (auto* o = v.getDynamicObject())
    {
        juce::StringArray keys;
        for (auto& p : o->getProperties()) keys.add (p.name.toString());
        keys.sort (false);
        out << "{";
        for (int i = 0; i < keys.size(); ++i)
        {
            if (i > 0) out << ",";
            out << juce::JSON::toString (var (keys[i]), true) << ":";
            canonInto (o->getProperty (juce::Identifier (keys[i])), out);
        }
        out << "}";
    }
    else if (auto* a = v.getArray())
    {
        out << "[";
        for (int i = 0; i < a->size(); ++i) { if (i > 0) out << ","; canonInto (a->getReference (i), out); }
        out << "]";
    }
    else if (v.isDouble())  out << String ((double) v, 6);                // (a float's figures, and no more: the same value read from two files)
    else if (v.isBool())    out << ((bool) v ? "true" : "false");
    else if (v.isInt() || v.isInt64()) out << String ((juce::int64) v);
    else if (v.isVoid() || v.isUndefined()) out << "null";
    else out << juce::JSON::toString (v, true);
}
String canon (const var& v) { String s; canonInto (v, s); return s; }

struct Diag
{
    juce::Array<var> errors, warnings;
    void add (juce::Array<var>& to, const char* code, const String& message, const String& path, const var& details)
    {
        var e = newObject();
        obj (e).setProperty ("code", code); obj (e).setProperty ("message", message);
        if (path.isNotEmpty()) obj (e).setProperty ("path", path);
        if (! details.isVoid()) obj (e).setProperty ("details", details);
        to.add (e);
    }
    void error (const char* code, const String& message, const String& path = {}, const var& details = {}) { add (errors, code, message, path, details); }
    void warn (const char* code, const String& message, const String& path = {}, const var& details = {})  { add (warnings, code, message, path, details); }
};

// every snapshot a knob (as the file keeps one) names: its own, and those of the macros parked in its bank
void knobSnaps (const var& knob, std::vector<juce::int64>& out)
{
    if (auto* a = knob.getProperty ("snaps", var()).getArray()) for (auto& id : *a) out.push_back ((juce::int64) id);
    if (auto* slots = knob.getProperty ("bank", var()).getProperty ("slots", var()).getArray())
        for (auto& s : *slots) if (s.getProperty ("knob", var()).isObject()) knobSnaps (s.getProperty ("knob", var()), out);
}
// the same knob with each snapshot's number put through `to` (0: it has none there, and the knob is not whole)
bool knobMap (var& knob, const std::function<var (juce::int64)>& to)
{
    bool whole = true;
    if (auto* a = knob.getProperty ("snaps", var()).getArray())
        for (auto& id : *a) { const var n = to ((juce::int64) id); if (n.isVoid()) whole = false; else id = n; }
    if (auto* slots = knob.getProperty ("bank", var()).getProperty ("slots", var()).getArray())
        for (auto& s : *slots) if (s.getProperty ("knob", var()).isObject()) { var inner = s.getProperty ("knob", var()); whole = knobMap (inner, to) && whole; }
    return whole;
}

// every audio file a snapshot (as the file keeps one) names, as written there
void snapFiles (const var& snap, juce::StringArray& out)
{
    if (auto* a = snap.getProperty ("laneFiles", var()).getArray()) for (auto& f : *a) if (f.toString().isNotEmpty()) out.addIfNotAlreadyThere (f.toString());
    if (auto* a = snap.getProperty ("insertFiles", var()).getArray())
        for (auto& e : *a)
            if (auto* fs = e.getProperty ("files", var()).getArray())
                for (auto& r : *fs)
                {
                    if (auto* inner = r.getProperty ("files", var()).getArray()) { for (auto& f : *inner) if (f.toString().isNotEmpty()) out.addIfNotAlreadyThere (f.toString()); }
                    else if (r.isString() && r.toString().isNotEmpty()) out.addIfNotAlreadyThere (r.toString());
                }
}
// ... and a module: the files of its room, and its lanes' samples no snapshot names. (The one walk: what goes out with a module
// and what is asked for when it comes in.) whose: what each is for, for whoever has to look for one that is missing.
void moduleFiles (const var& module, juce::StringArray& out, std::map<String, String>& whose)
{
    const var room = module.getProperty ("room", var());
    const String of = "module \"" + module.getProperty ("name", "").toString() + "\", ";
    auto take = [&] (const String& f, const String& what) { if (f.isEmpty()) return; out.addIfNotAlreadyThere (f); if (whose.count (f) == 0) whose[f] = of + what; };
    if (auto* ps = room.getProperty ("places", var()).getArray())
        for (auto& p : *ps)
            if (auto* fs = p.getProperty ("files", var()).getArray()) for (auto& f : *fs) take (f.toString(), "SPACE, place " + String ((int) p.getProperty ("place", 0) + 1));
    if (auto* sm = room.getProperty ("samples", var()).getArray())
        for (auto& x : *sm) take (x.getProperty ("file", "").toString(), "track " + String ((int) x.getProperty ("lane", 0) + 1));
}
void snapFilesOf (const var& snap, juce::StringArray& out, std::map<String, String>& whose)
{
    juce::StringArray mine; snapFiles (snap, mine);
    const String of = "snapshot \"" + snap.getProperty ("name", "").toString() + "\"";
    for (auto& f : mine)
    {
        out.addIfNotAlreadyThere (f); if (whose.count (f) != 0) continue;
        String what = of;
        if (auto* a = snap.getProperty ("laneFiles", var()).getArray()) for (int l = 0; l < a->size(); ++l) if ((*a)[l].toString() == f) { what << ", track " << (l + 1); break; }
        whose[f] = what;
    }
}
void arrFiles (const var& arrangement, juce::StringArray& out)
{
    if (auto* parts = arrangement.getProperty ("parts", var()).getArray())
        for (auto& p : *parts)
            for (auto* k : { "inFile", "hitFile" })
                if (const String f = p.getProperty (k, "").toString(); f.isNotEmpty()) out.addIfNotAlreadyThere (f);
}
void arrSnaps (const var& arrangement, std::vector<juce::int64>& out)
{
    if (auto* parts = arrangement.getProperty ("parts", var()).getArray())
        for (auto& p : *parts) if ((int) p.getProperty ("break", 0) <= 0) out.push_back ((juce::int64) p.getProperty ("snap", 0));
}

// the definitions a snapshot names (FORMAT.md, `made`), and the engines those name
void madePrints (const var& snap, juce::StringArray& out)
{
    const var made = snap.getProperty ("made", var());
    auto take = [&out] (const var& v) { if (v.isString() && v.toString().isNotEmpty()) out.addIfNotAlreadyThere (v.toString()); };
    for (auto* k : { "lanes", "fx", "returns" })
        if (auto* o = made.getProperty (k, var()).getDynamicObject()) for (auto& p : o->getProperties()) take (p.value);
    for (auto* k : { "bus", "pockets", "chassis" }) take (made.getProperty (k, var()));
}

bool safeRelative (const String& ref)
{
    if (ref.isEmpty() || ref.startsWithChar ('/') || ref.startsWithChar ('\\') || ref.containsChar ('\\') || ref.containsChar (':')) return false;
    juce::StringArray parts; parts.addTokens (ref, "/", "");
    for (auto& p : parts) if (p.isEmpty() || p == "." || p == "..") return false;
    return true;
}

// (a thing with no revision written on it is at its first)
int revOf (const var& more) { return juce::jmax (1, (int) more.getProperty ("rev", 1)); }

// what is wrong with the shapes of a macro's ties, and of the macros in its bank: where, and why
void shapesWrong (const var& knob, const String& path, const std::function<void (const String& why, const String& at)>& say, bool top = true)
{
    for (auto* key : { "links", "cfg" })
        if (auto* l = knob.getProperty (key, var()).getArray())
            for (int i = 0; i < l->size(); ++i)
                if (const var& t = l->getReference (i); t.hasProperty ("shape"))
                {
                    const String at = path + "." + key + "[" + String (i) + "]";
                    MacroShape s; if (const auto why = MacroShape::read (t["shape"], s); why.isNotEmpty()) say (why, at + ".shape");
                    // (its end, as the file has it: reading it would hold it to -1 to 1, and take what is no number for nothing)
                    const var d = t["d"]; const double end = (double) d;
                    if (! (d.isDouble() || d.isInt() || d.isInt64()) || ! std::isfinite (end) || end < -1.0 || end > 1.0) say ("its end, \"d\", is a number from -1 to 1", at + ".d");
                }
    if (top) if (auto* q = knob.getProperty ("bank", var()).getProperty ("slots", var()).getArray())
        for (int i = 0; i < q->size(); ++i) if (const var& o = q->getReference (i); o.isObject()) shapesWrong (o.getProperty ("knob", var()), path + ".bank.slots[" + String (i) + "].knob", say, false);
}

// the capabilities a file's content calls for
void capsOf (const var& native, const juce::Array<var>& performances, juce::StringArray& caps)
{
    std::function<void (const var&)> knob = [&] (const var& k)
    {
        if (auto* l = k.getProperty ("links", var()).getArray(); l != nullptr && l->size() > 0) caps.addIfNotAlreadyThere ("macro.panel-links.v1");
        if (auto* c = k.getProperty ("cfg", var()).getArray())
            for (auto& t : *c) caps.addIfNotAlreadyThere ((int) t.getProperty ("k", 0) == 5 ? "macro.step-velocity.v2" : "macro.config-links.v1");
        for (auto* key : { "links", "cfg" }) if (auto* l = k.getProperty (key, var()).getArray()) for (auto& t : *l) if (t.hasProperty ("shape")) caps.addIfNotAlreadyThere ("macro.shapes.v1");
        if (k.getProperty ("bank", var()).isObject()) { caps.addIfNotAlreadyThere ("macro.banks.v1"); if (auto* s = k.getProperty ("bank", var()).getProperty ("slots", var()).getArray()) for (auto& q : *s) if (q.getProperty ("knob", var()).isObject()) knob (q.getProperty ("knob", var())); }
        if (auto* ln = k.getProperty ("lanes", var()).getArray())
            for (auto& m : *ln)
            {
                const auto bits = (juce::uint32) (juce::int64) m;
                caps.addIfNotAlreadyThere ("stack.scopes.v1");
                if ((bits & MacroKnob::kNotes) != 0) caps.addIfNotAlreadyThere ("stack.velocity-morph.v1");
                if ((bits & MacroKnob::kBlend) != 0) caps.addIfNotAlreadyThere ("stack.instrument-blend.v1");
            }
    };
    if (auto* ms = native.getProperty ("modules", var()).getArray())
        for (auto& m : *ms)
        {
            if (auto* ks = m.getProperty ("knobs", var()).getArray()) for (auto& k : *ks) knob (k);
            if (m.getProperty ("room", var()).isObject()) caps.addIfNotAlreadyThere ("module.room.v1");
            if (auto* mo = m.getProperty ("motion", var()).getDynamicObject(); mo != nullptr && ! mo->getProperties().isEmpty()) caps.addIfNotAlreadyThere ("module.motion.v1");
        }
    if (auto* ks = native.getProperty ("keptKnobs", var()).getArray()) for (auto& k : *ks) knob (k.getProperty ("knob", var()));
    if (auto* ss = native.getProperty ("stacks", var()).getArray()) for (auto& s : *ss) knob (s);
    if (auto* as = native.getProperty ("arrangements", var()).getArray(); as != nullptr && as->size() > 0) caps.addIfNotAlreadyThere ("arrangement.native.v1");
    if (auto* lib = native.getProperty ("library", var()).getArray())
        for (auto& s : *lib)
            if (auto* ps = s.getProperty ("patterns", var()).getArray())
                for (auto& p : *ps) if (p.hasProperty ("rest")) caps.addIfNotAlreadyThere ("pattern.rest.v1");
    if (performances.size() > 0) caps.addIfNotAlreadyThere ("performance.descriptor.v1");
}
} // namespace

// ------------------------------------------------------------------------------------------------ what the library holds
var Session::exchangeList() const
{
    var out = newObject();
    obj (out).setProperty ("libraryId", libraryId);
    obj (out).setProperty ("changes", (juce::int64) changes);
    juce::Array<var> sn, mo, ma, st, pa, ar, pe;
    for (auto& s : library)
    {
        if (s.id == kCueNowId) continue;
        var o = newObject();
        obj (o).setProperty ("uid", s.uid.isNotEmpty() ? s.uid : libraryId + "-" + String::toHexString (s.id));
        obj (o).setProperty ("name", s.name); obj (o).setProperty ("time", s.time.toMilliseconds());
        if (isArchived (s.id)) obj (o).setProperty ("archived", true);
        if (s.id == baseId) obj (o).setProperty ("onTheSet", true);
        sn.add (o);
    }
    for (auto& m : modules)
    {
        var o = newObject();
        obj (o).setProperty ("id", m.id); obj (o).setProperty ("name", m.name); obj (o).setProperty ("rev", revOf (m.more));
        if (m.id == moduleAt) obj (o).setProperty ("inChassis", true);
        if (isArchived (m.id)) obj (o).setProperty ("archived", true);
        mo.add (o);
    }
    for (auto& k : keptKnobs)
    {
        var o = newObject();
        obj (o).setProperty ("id", k.id); obj (o).setProperty ("name", k.name()); obj (o).setProperty ("rev", revOf (k.more));
        if (isArchived (k.id)) obj (o).setProperty ("archived", true);
        if (k.stack) { std::vector<juce::int64> ids; knobSnaps (k.knob, ids); obj (o).setProperty ("stops", (int) ids.size()); st.add (o); }
        else
        {
            const int links = k.knob.getProperty ("links", var()).isArray() ? k.knob.getProperty ("links", var()).size() : 0;
            const int cfg = k.knob.getProperty ("cfg", var()).isArray() ? k.knob.getProperty ("cfg", var()).size() : 0;
            obj (o).setProperty ("ties", links + cfg); ma.add (o);
        }
    }
    for (auto& s : stacks)
    {
        var o = newObject();
        obj (o).setProperty ("id", s.id); obj (o).setProperty ("name", s.name); obj (o).setProperty ("kind", s.kind);
        obj (o).setProperty ("rev", revOf (s.kept)); obj (o).setProperty ("stops", (int) s.snaps.size());
        if (isArchived (s.id)) obj (o).setProperty ("archived", true);
        pa.add (o);
    }
    for (auto& a : arrs)
    {
        var o = newObject();
        obj (o).setProperty ("id", a.id); obj (o).setProperty ("name", a.name); obj (o).setProperty ("rev", revOf (a.more));
        const var parts = a.id == arrAtId ? arrToVar() : a.parts;
        obj (o).setProperty ("parts", parts.getProperty ("parts", var()).isArray() ? parts.getProperty ("parts", var()).size() : 0);
        if (a.id == arrAtId) obj (o).setProperty ("onThePage", true);
        if (isArchived (a.id)) obj (o).setProperty ("archived", true);
        ar.add (o);
    }
    for (auto& p : performances)
    {
        var o = newObject();
        for (auto* k : { "id", "name", "rev", "moduleId", "arrangementId", "initialSnapshotUid" }) if (p.hasProperty (k)) obj (o).setProperty (k, p.getProperty (k, var()));
        pe.add (o);
    }
    obj (out).setProperty ("snapshots", sn); obj (out).setProperty ("modules", mo); obj (out).setProperty ("macros", ma); obj (out).setProperty ("stackKnobs", st);
    obj (out).setProperty ("palettes", pa); obj (out).setProperty ("arrangements", ar); obj (out).setProperty ("performances", pe);
    return out;
}

// A plan (exchangePlan) in the instrument's own words, for the panel that asks before a file dropped on it is taken in:
// what would come in, what is here already, and, refused, whether that is only because the library has other things by
// the same ids (which can be taken as copies) or because the file is not sound.
Session::ExchangeSays Session::exchangePlanSays (const var& plan)
{
    ExchangeSays out;
    out.ok = (bool) plan.getProperty ("ok", false);
    auto count = [&] (const char* list, const char* action) { int n = 0; if (auto* a = plan.getProperty (list, var()).getArray()) for (auto& x : *a) if (x.getProperty ("action", "").toString() == action) ++n; return n; };
    auto plural = [] (int n, const char* one, const char* many) { return String (n) + " " + (n == 1 ? one : many); };
    juce::StringArray lines;
    int things = 0;
    if (auto* objs = plan.getProperty ("objects", var()).getArray())
        for (auto& o : *objs)
        {
            const String action = o.getProperty ("action", "").toString();
            if (action != "new" && action != "copy" && action != "update") continue;
            const String kind = o.getProperty ("kind", "").toString(), name = o.getProperty ("name", "").toString().toUpperCase();
            const String what = kind == "module" ? "MODULE" : kind == "arrangement" ? "ARRANGEMENT" : kind == "macro" ? "MACRO" : kind == "stack" ? "STACK KNOB" : kind == "palette" ? "PALETTE" : kind == "performance" ? "PERFORMANCE" : kind.toUpperCase();
            if (lines.size() < 12) lines.add (what + (name.isNotEmpty() ? " " + name : String()) + (action == "copy" ? " (AS A COPY)" : String()));
            ++things;
        }
    if (things > 12) lines.add ("AND " + String (things - 12) + " MORE");
    const int snapNew = count ("snapshots", "new") + count ("snapshots", "copy"), snapHere = count ("snapshots", "reuse");
    const int here = count ("objects", "reuse"), audio = count ("assets", "copy");
    if (snapNew > 0) lines.add (plural (snapNew, "SNAPSHOT", "SNAPSHOTS") + (snapHere > 0 ? " (" + String (snapHere) + " MORE THAT IT NAMES " + (snapHere == 1 ? "IS" : "ARE") + " HERE ALREADY)" : String()));
    if (audio > 0) lines.add (plural (audio, "AUDIO FILE", "AUDIO FILES"));
    out.nothingNew = out.ok && things == 0 && snapNew == 0;
    if (out.ok)
    {
        if (out.nothingNew)
        {
            out.title = "ALL OF IT IS IN THE LIBRARY ALREADY";
            out.text = "NOTHING IN THIS FILE IS NEW TO THE LIBRARY, AND NOTHING IS CHANGED.";
            return out;
        }
        out.title = "TAKE THIS INTO THE LIBRARY?";
        out.text = lines.joinIntoString ("\n");
        if (here > 0) out.text << "\n(" << plural (here, "THING IN THE FILE IS", "THINGS IN THE FILE ARE") << " HERE ALREADY, AND LEFT AS " << (here == 1 ? "IT IS" : "THEY ARE") << ")";
        out.text << "\n\nNOTHING THAT IS LOADED OR PLAYING IS CHANGED. A MODULE IS THEN IN LIBRARY, MODULES; AN ARRANGEMENT AMONG THE ARRANGEMENTS KEPT; SNAPSHOTS IN THE LIBRARY'S LIST.";
        return out;
    }
    // refused: by what?
    juce::StringArray whys; bool onlyConflicts = true; int conflicts = 0;
    if (auto* errs = plan.getProperty ("errors", var()).getArray())
        for (auto& e : *errs)
        {
            const String code = e.getProperty ("code", "").toString();
            if (code == "IDENTITY_CONFLICT") ++conflicts; else onlyConflicts = false;
            if (whys.size() < 5) whys.add (e.getProperty ("message", "").toString().toUpperCase());
        }
    out.conflictsOnly = onlyConflicts && conflicts > 0;
    if (out.conflictsOnly)
    {
        out.title = "THE LIBRARY HAS SOME OF THIS, AND NOT THE SAME";
        out.text = plural (conflicts, "THING IN THE FILE HAS", "THINGS IN THE FILE HAVE") + " THE NAME OF SOMETHING THE LIBRARY HOLDS, AND " + (conflicts == 1 ? "IS" : "ARE") + " NOT WHAT THE LIBRARY HOLDS:\n\n"
                 + whys.joinIntoString ("\n") + "\n\nTAKEN IN AS COPIES, THE FILE'S COME IN BESIDE THE LIBRARY'S, AND THE LIBRARY'S ARE LEFT AS THEY ARE.";
        return out;
    }
    out.title = "THIS FILE CANNOT BE TAKEN IN";
    out.text = whys.joinIntoString ("\n") + "\n\nNOTHING WAS CHANGED.";
    return out;
}

// what was taken in, for the top bar
String Session::exchangeDoneSays (const var& result)
{
    juce::StringArray names; int snaps = 0;
    if (auto* objs = result.getProperty ("objects", var()).getArray())
        for (auto& o : *objs)
            if (const String a = o.getProperty ("action", "").toString(); a == "new" || a == "copy" || a == "update")
                if (names.size() < 3) names.add ((o.getProperty ("kind", "").toString() + " " + o.getProperty ("name", "").toString()).trim().toUpperCase());
    if (auto* sn = result.getProperty ("snapshots", var()).getArray()) for (auto& x : *sn) if (x.getProperty ("action", "").toString() != "reuse") ++snaps;
    String s = "TAKEN IN";
    if (names.size() > 0) s << ": " << names.joinIntoString (", ");
    if (snaps > 0) s << (names.size() > 0 ? ", " : ": ") << snaps << (snaps == 1 ? " SNAPSHOT" : " SNAPSHOTS");
    return s;
}

bool Session::moduleExport (const juce::File& to, juce::String& why) const
{
    auto* o = new juce::DynamicObject(); o->setProperty ("kind", "module"); o->setProperty ("id", "@chassis");
    juce::Array<var> roots; roots.add (var (o));
    const var bundle = const_cast<Session*> (this)->exchangeExport (var (roots), why);
    return why.isEmpty() && exchangeWriteZip (bundle, to, why);
}

juce::StringArray Session::exchangeCapabilities()
{
    juce::StringArray out;
    for (auto* c : kCapabilities) out.add (c);
    return out;
}

// --------------------------------------------------------------------------------------------------------------- out
var Session::exchangeExport (const var& roots, String& error)
{
    error.clear();
    sign();
    roomKept();
    auto* rootList = roots.getArray();
    if (rootList == nullptr || rootList->isEmpty()) { error = "NO ROOTS: SAY WHAT TO EXPORT, AS [ { \"kind\", \"id\" } ]"; return {}; }
    juce::Array<var> mods, kept, stks, arrsOut, perfs, rootsOut;
    std::vector<juce::int64> wanted;
    std::map<String, String> whose;
    juce::StringArray files, doneMod, doneKept, doneStack, doneArr, donePerf;

    std::function<bool (const String&, String)> take = [&] (const String& kind, String id) -> bool
    {
        if (kind == "snapshot")
        {
            for (auto& s : library) if (s.uid == id && s.id != kCueNowId) { wanted.push_back (s.id); return true; }
            error = "NO SNAPSHOT " + id; return false;
        }
        if (kind == "module")
        {
            if (id.isEmpty() || id == "@chassis") id = moduleAt;
            if (doneMod.contains (id)) return true;
            for (auto& m : modules)
                if (m.id == id)
                {
                    const bool here = m.id == moduleAt;
                    var o = newObject();
                    wrapperPut (obj (o), m.more); obj (o).setProperty ("rev", revOf (m.more));
                    obj (o).setProperty ("id", m.id); obj (o).setProperty ("name", m.name);
                    obj (o).setProperty ("knobs", copyOf (here ? moduleKnobsNow() : m.knobs));         // (the one in the chassis: as it stands, not as it was last kept)
                    obj (o).setProperty ("motion", copyOf (here ? moduleMotionNow() : m.motion));
                    if (auto* ks = o.getProperty ("knobs", var()).getArray()) for (auto& k : *ks) knobSnaps (k, wanted);
                    moduleFiles (o, files, whose);
                    mods.add (o); doneMod.add (id);
                    return true;
                }
            error = "NO MODULE " + id; return false;
        }
        if (kind == "macro" || kind == "stack" || kind == "knob")
        {
            if (doneKept.contains (id)) return true;
            for (auto& k : keptKnobs)
                if (k.id == id)
                {
                    if ((kind == "macro" && k.stack) || (kind == "stack" && ! k.stack)) { error = id + " IS A " + (k.stack ? "STACK" : "MACRO") + " KNOB"; return false; }
                    var o = newObject();
                    wrapperPut (obj (o), k.more); obj (o).setProperty ("rev", revOf (k.more));
                    obj (o).setProperty ("id", k.id); obj (o).setProperty ("kind", k.stack ? "stack" : "macro"); obj (o).setProperty ("knob", copyOf (k.knob));
                    knobSnaps (k.knob, wanted);
                    kept.add (o); doneKept.add (id);
                    return true;
                }
            error = "NO KNOB KEPT " + id; return false;
        }
        if (kind == "palette")
        {
            if (doneStack.contains (id)) return true;
            for (auto& s : stacks)
                if (s.id == id)
                {
                    var o = newObject();
                    wrapperPut (obj (o), s.kept); obj (o).setProperty ("rev", revOf (s.kept));
                    for (auto* k : { "here", "mark", "lanes" }) obj (o).removeProperty (k);        // (the web library's own marks are this library's, not the file's)
                    obj (o).setProperty ("id", s.id); obj (o).setProperty ("name", s.name); obj (o).setProperty ("kind", s.kind);
                    juce::Array<var> ids, ln;
                    for (size_t i = 0; i < s.snaps.size(); ++i) { ids.add (s.snaps[i]); ln.add ((int) s.keysAt (i)); wanted.push_back (s.snaps[i]); }
                    obj (o).setProperty ("snaps", ids);
                    if (! s.lanes.empty()) obj (o).setProperty ("lanes", ln);
                    stks.add (o); doneStack.add (id);
                    return true;
                }
            error = "NO PALETTE " + id; return false;
        }
        if (kind == "arrangement")
        {
            if (id.isEmpty() || id == "@page") id = arrAtId;
            if (doneArr.contains (id)) return true;
            for (auto& a : arrs)
                if (a.id == id)
                {
                    var o = newObject();
                    wrapperPut (obj (o), a.more); obj (o).setProperty ("rev", revOf (a.more));
                    obj (o).setProperty ("id", a.id); obj (o).setProperty ("name", a.name);
                    const var parts = copyOf (a.id == arrAtId ? arrToVar() : a.parts);              // (the one on the page: as it stands)
                    obj (o).setProperty ("arrangement", parts);
                    arrSnaps (parts, wanted); arrFiles (parts, files);
                    arrsOut.add (o); doneArr.add (id);
                    return true;
                }
            error = "NO ARRANGEMENT " + id; return false;
        }
        if (kind == "performance")
        {
            if (donePerf.contains (id)) return true;
            for (auto& p : performances)
                if (p.getProperty ("id", "").toString() == id)
                {
                    perfs.add (copyOf (p)); donePerf.add (id);
                    if (const String m = p.getProperty ("moduleId", "").toString(); m.isNotEmpty() && ! take ("module", m)) return false;
                    if (const String a = p.getProperty ("arrangementId", "").toString(); a.isNotEmpty() && ! take ("arrangement", a)) return false;
                    if (const String u = p.getProperty ("initialSnapshotUid", "").toString(); u.isNotEmpty() && ! take ("snapshot", u)) return false;
                    if (auto* fs = p.getProperty ("files", var()).getArray()) for (auto& f : *fs) if (f.toString().isNotEmpty()) files.addIfNotAlreadyThere (f.toString());
                    return true;
                }
            error = "NO PERFORMANCE " + id; return false;
        }
        error = "NO SUCH KIND OF THING: " + kind + " (snapshot, macro, stack, palette, module, arrangement, performance)";
        return false;
    };

    for (auto& r : *rootList)
    {
        const String kind = r.getProperty ("kind", "").toString(), id = r.getProperty ("id", "").toString();
        if (! take (kind, id)) return {};
        var o = newObject();
        obj (o).setProperty ("kind", kind == "knob" ? String (kept.size() > 0 ? kept.getLast().getProperty ("kind", "macro").toString() : "macro") : kind);
        obj (o).setProperty ("id", kind == "module" && (id.isEmpty() || id == "@chassis") ? moduleAt : kind == "arrangement" && (id.isEmpty() || id == "@page") ? arrAtId : id);
        rootsOut.add (o);
    }

    // the snapshots they need, once each, in the order first named
    juce::Array<var> lib;
    var ids = newObject(), defs = newObject();
    std::set<juce::int64> seen;
    juce::StringArray prints;
    for (auto id : wanted)
    {
        if (id == 0 || seen.count (id) != 0) continue;
        seen.insert (id);
        const auto* s = findSnap (id);
        if (s == nullptr) continue;                 // (a stop whose snapshot has gone: the knob has it no more either)
        const var w = copyOf (written (*s));
        lib.add (w);
        obj (ids).setProperty (juce::Identifier (String (id)), s->uid);
        snapFilesOf (w, files, whose);
        madePrints (w, prints);
    }
    for (int i = 0; i < prints.size(); ++i)
        if (const var d = definition (prints[i]); d.isObject())
        {
            obj (defs).setProperty (juce::Identifier (prints[i]), d);
            if (const String eng = d.getProperty ("engine", "").toString(); eng.isNotEmpty()) prints.addIfNotAlreadyThere (eng);
        }

    // the audio they need: where it is in a library, how long it is, and what it is
    juce::Array<var> assets;
    for (auto& ref : files)
    {
        var a = newObject();
        const String full = pathOf (ref);
        const String rel = refOf (full);
        obj (a).setProperty ("file", rel);
        const juce::File f (full);
        String hash; juce::int64 bytes = 0;
        for (auto& sm : samples) if (sm.file == rel && sm.hash.isNotEmpty()) { hash = sm.hash; bytes = sm.bytes; }
        if (f.existsAsFile()) { if (hash.isEmpty()) hash = juce::SHA256 (f).toHexString(); bytes = f.getSize(); }
        else obj (a).setProperty ("missing", true);
        obj (a).setProperty ("sha256", hash); obj (a).setProperty ("bytes", bytes);
        obj (a).setProperty ("required", true);
        if (whose.count (ref) != 0) obj (a).setProperty ("for", whose[ref]);
        assets.add (a);
    }

    var native = newObject();
    obj (native).setProperty ("library", lib); obj (native).setProperty ("modules", mods); obj (native).setProperty ("keptKnobs", kept);
    obj (native).setProperty ("stacks", stks); obj (native).setProperty ("arrangements", arrsOut); obj (native).setProperty ("defs", defs);

    var out = newObject();
    obj (out).setProperty ("format", "sf000.exchange");
    obj (out).setProperty ("version", kExchangeVersion);
    obj (out).setProperty ("bundleId", "urn:uuid:" + juce::Uuid().toDashedString());
    { var p = newObject(); obj (p).setProperty ("id", "sf000"); obj (p).setProperty ("version", String (JUCE_APPLICATION_VERSION_STRING) + " " + SF000_COMMIT); obj (p).setProperty ("build", kBuildNumber); obj (out).setProperty ("producer", p); }
    {
        var rq = newObject();
        obj (rq).setProperty ("nativeSessionFormat", kFormat); obj (rq).setProperty ("moduleLayout", 3);
        juce::StringArray caps; capsOf (native, perfs, caps);
        juce::Array<var> cv; for (auto& c : caps) cv.add (c);
        obj (rq).setProperty ("capabilities", cv);
        obj (out).setProperty ("requires", rq);
    }
    obj (out).setProperty ("roots", rootsOut);
    obj (out).setProperty ("sourceLibraryId", libraryId);
    obj (out).setProperty ("snapshotIds", ids);
    obj (out).setProperty ("native", native);
    obj (out).setProperty ("performances", perfs);
    obj (out).setProperty ("assets", assets);
    obj (out).setProperty ("ext", newObject());
    return out;
}

bool Session::exchangeWriteZip (const var& bundle, const juce::File& to, String& error) const
{
    juce::ZipFile::Builder zip;
    juce::MemoryBlock text;
    { const String s = juce::JSON::toString (bundle); text.append (s.toRawUTF8(), s.getNumBytesAsUTF8()); }
    zip.addEntry (new juce::MemoryInputStream (text, false), 6, "bundle.sf000.json", juce::Time::getCurrentTime());
    if (auto* as = bundle.getProperty ("assets", var()).getArray())
        for (auto& a : *as)
        {
            const String ref = a.getProperty ("file", "").toString();
            if (! safeRelative (ref)) { error = "A FILE'S PLACE IS NOT ONE A BUNDLE CAN HOLD: " + ref; return false; }
            const juce::File f (pathOf (ref));
            if (! f.existsAsFile()) { error = "AN AUDIO FILE IT NEEDS IS NOT IN THE LIBRARY: " + ref + (a.hasProperty ("for") ? " (" + a.getProperty ("for", "").toString().toUpperCase() + ")" : String()); return false; }
            zip.addFile (f, 0, ref);
        }
    to.deleteFile();
    juce::FileOutputStream os (to);
    if (! os.openedOk() || ! zip.writeToStream (os, nullptr)) { error = "IT COULD NOT BE WRITTEN: " + to.getFullPathName(); return false; }
    return true;
}

var Session::exchangeReadFile (const juce::File& from, juce::File& assetsRoot, String& error)
{
    error.clear();
    if (! from.existsAsFile()) { error = "NO SUCH FILE: " + from.getFullPathName(); return {}; }
    // (the hundred and seventy-sixth build: a bundle is known by what it is, not by what it is called. .sf000 is the same
    // file under the name the Finder gives to the instrument.)
    bool isZip = false;
    { juce::FileInputStream in (from); char magic[4] = { 0, 0, 0, 0 }; isZip = in.openedOk() && in.read (magic, 4) == 4 && magic[0] == 'P' && magic[1] == 'K' && magic[2] == 3 && magic[3] == 4; }
    if (isZip)
    {
        juce::ZipFile zip (from);
        if (zip.getNumEntries() <= 0 || zip.getNumEntries() > kMaxAssets + 1) { error = "NOT A BUNDLE (OR IT HOLDS TOO MANY FILES)"; return {}; }
        juce::int64 total = 0; int jsonAt = -1;
        for (int i = 0; i < zip.getNumEntries(); ++i)
        {
            const auto* e = zip.getEntry (i);
            if (e == nullptr || e->isSymbolicLink || ! safeRelative (e->filename.trimCharactersAtEnd ("/"))) { error = "THE BUNDLE HOLDS A FILE WHOSE PLACE IS NOT ALLOWED: " + (e != nullptr ? e->filename : String()); return {}; }
            total += e->uncompressedSize;
            if (e->filename == "bundle.sf000.json") jsonAt = i;
        }
        if (total > (juce::int64) 4 * 1024 * 1024 * 1024LL) { error = "THE BUNDLE IS TOO LARGE UNPACKED"; return {}; }
        if (jsonAt < 0) { error = "THE BUNDLE HAS NO bundle.sf000.json"; return {}; }
        assetsRoot = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("sf000-exchange-" + freshId (""));
        if (! assetsRoot.createDirectory() || zip.uncompressTo (assetsRoot).failed()) { error = "THE BUNDLE COULD NOT BE UNPACKED"; return {}; }
        const var v = juce::JSON::parse (assetsRoot.getChildFile ("bundle.sf000.json").loadFileAsString());
        if (! v.isObject()) error = "bundle.sf000.json IS NOT JSON";
        return v;
    }
    if (from.getSize() > (juce::int64) 256 * 1024 * 1024) { error = "THE FILE IS TOO LARGE"; return {}; }
    assetsRoot = from.getParentDirectory();
    const var v = juce::JSON::parse (from.loadFileAsString());
    if (! v.isObject()) error = "THE FILE IS NOT JSON";
    return v;
}

// ---------------------------------------------------------------------------------------------------------------- in
namespace
{
struct PlanObject { String kind, id, name, action, newId; var payload; int rev = 0; };
struct Plan
{
    Diag diag;
    std::vector<std::pair<juce::int64, String>> snapNew;       // (bundle number, action: "new" or "copy") in the file's order
    std::map<juce::int64, String> uidOfLocal;                   // bundle number -> uid
    std::map<String, juce::int64> destOfUid;                    // uid -> this library's number (those here already)
    std::map<juce::int64, var> snapVar;                         // bundle number -> the snapshot
    juce::Array<var> snapReport, assetReport, objectReport;
    std::vector<PlanObject> objects;
    std::vector<std::pair<String, String>> assetCopies;         // (from, ref)
    std::vector<std::pair<String, var>> defsNew;
    juce::StringArray capsWanted, capsMissing;
    int defsReused = 0;
};
}

static void planInto (const Session& ses, const Engine& engine, const var& bundle, const juce::File& assetsRoot, const var& options, Plan& plan,
                      const std::function<var (juce::int64)>& uidHere, const std::function<String (const String&)>& pathOf)
{
    auto& d = plan.diag;
    const String onConflict = options.getProperty ("onConflict", "fail").toString();
    if (bundle.getProperty ("format", "").toString() != "sf000.exchange") { d.error ("UNSUPPORTED_VERSION", "This is not an sf000.exchange file.", "format"); return; }
    if ((int) bundle.getProperty ("version", 0) != kExchangeVersion) { d.error ("UNSUPPORTED_VERSION", "Exchange version " + bundle.getProperty ("version", var()).toString() + " is not one this build reads (it reads 1).", "version"); return; }
    const var rq = bundle.getProperty ("requires", var());
    if ((int) rq.getProperty ("nativeSessionFormat", 1) > Session::kExchangeFormat()) d.error ("UNSUPPORTED_VERSION", "The file was made for a newer session format.", "requires.nativeSessionFormat");
    if (rq.hasProperty ("moduleLayout") && (int) rq.getProperty ("moduleLayout", 3) != 3) d.error ("UNSUPPORTED_VERSION", "Module layout " + rq.getProperty ("moduleLayout", var()).toString() + " is not this build's (3).", "requires.moduleLayout");
    if (auto* cs = rq.getProperty ("capabilities", var()).getArray())
        for (auto& c : *cs)
        {
            bool known = false;
            for (auto* k : kCapabilities) known = known || c.toString() == k;
            plan.capsWanted.add (c.toString());
            if (! known) { plan.capsMissing.add (c.toString()); d.error ("UNSUPPORTED_CAPABILITY", "The file needs \"" + c.toString() + "\", which this build does not have.", "requires.capabilities"); }
        }
    const var native = bundle.getProperty ("native", var());
    if (! native.isObject()) { d.error ("INVALID_TARGET", "The file has no \"native\" payload.", "native"); return; }
    {
        juce::StringArray found; juce::Array<var> perfs;
        if (auto* p = bundle.getProperty ("performances", var()).getArray()) perfs = *p;
        capsOf (native, perfs, found);
        for (auto& c : found) if (! plan.capsWanted.contains (c)) d.warn ("UNDECLARED_CAPABILITY", "The file uses \"" + c + "\" without saying so in requires.capabilities.", "requires.capabilities");
    }

    // ---- the snapshots
    const var idMap = bundle.getProperty ("snapshotIds", var());
    if (auto* m = idMap.getDynamicObject())
        for (auto& p : m->getProperties()) plan.uidOfLocal[p.name.toString().getLargeIntValue()] = p.value.toString();
    auto* lib = native.getProperty ("library", var()).getArray();
    if (lib != nullptr && lib->size() > kMaxSnapshots) { d.error ("QUEUE_FULL", "The file holds more snapshots than one import takes (" + String (kMaxSnapshots) + ").", "native.library"); return; }
    std::set<String> uidsInFile;
    juce::StringArray filesWanted; std::map<String, String> whose;
    if (lib != nullptr)
        for (int i = 0; i < lib->size(); ++i)
        {
            const var& s = lib->getReference (i);
            const String path = "native.library[" + String (i) + "]";
            const auto local = (juce::int64) s.getProperty ("id", 0);
            const String uid = s.getProperty ("uid", "").toString();
            if (! s.isObject() || local == 0 || uid.isEmpty()) { d.error ("INVALID_TARGET", "A snapshot needs an \"id\" (its number in this file) and a \"uid\".", path); continue; }
            if (plan.uidOfLocal.count (local) == 0) plan.uidOfLocal[local] = uid;
            else if (plan.uidOfLocal[local] != uid) { d.error ("INVALID_TARGET", "snapshotIds says " + String (local) + " is " + plan.uidOfLocal[local] + ", and the snapshot says " + uid + ".", path); continue; }
            if (uidsInFile.count (uid) != 0) { d.error ("INVALID_TARGET", "The file holds snapshot " + uid + " twice.", path); continue; }
            uidsInFile.insert (uid);
            if (! s.getProperty ("values", var()).isObject() || ! s.getProperty ("patterns", var()).isArray()) { d.error ("INVALID_TARGET", "A snapshot needs its \"values\" and \"patterns\".", path); continue; }
            plan.snapVar[local] = s;
            var rep = newObject();
            obj (rep).setProperty ("uid", uid); obj (rep).setProperty ("name", s.getProperty ("name", "").toString());
            const var here = uidHere (-1 - (juce::int64) 0);        // (unused: the lambda answers by uid below)
            juce::ignoreUnused (here);
            String action = "new";
            if (const auto* mine = ses.exchangeSnapByUid (uid))
            {
                plan.destOfUid[uid] = mine->id;
                if (canon (Session::normalSnapshot (ses.written (*mine), engine)) == canon (Session::normalSnapshot (s, engine))) action = "reuse";
                else if (onConflict == "copy") action = "copy";
                else { action = "conflict"; d.error ("IDENTITY_CONFLICT", "Snapshot " + uid + " (" + s.getProperty ("name", "").toString() + ") is in this library with different content. A snapshot's content never changes under its uid: import as a copy, or give the new one a uid of its own.", path, uid); }
            }
            obj (rep).setProperty ("action", action);
            plan.snapReport.add (rep);
            if (action == "new" || action == "copy") { plan.snapNew.push_back ({ local, action }); snapFilesOf (s, filesWanted, whose); }
        }

    // a snapshot's number in the file, as something this library can keep: here already, coming in, or missing
    auto resolvable = [&] (juce::int64 local) -> int      // 0 missing, 1 here already, 2 coming in with this file
    {
        const auto it = plan.uidOfLocal.find (local);
        if (it == plan.uidOfLocal.end()) return 0;
        if (plan.snapVar.count (local) != 0) return 2;
        if (ses.exchangeSnapByUid (it->second) != nullptr) { plan.destOfUid[it->second] = ses.exchangeSnapByUid (it->second)->id; return 1; }
        return 0;
    };
    auto needSnaps = [&] (const std::vector<juce::int64>& ids, const String& path)
    {
        bool all = true;
        for (size_t i = 0; i < ids.size(); ++i)
            if (resolvable (ids[i]) == 0)
            {
                all = false;
                const auto it = plan.uidOfLocal.find (ids[i]);
                var det = newObject(); obj (det).setProperty ("index", (int) i); obj (det).setProperty ("snapshot", ids[i]);
                if (it != plan.uidOfLocal.end()) obj (det).setProperty ("uid", it->second);
                d.error ("MISSING_DEPENDENCY", it != plan.uidOfLocal.end() ? "Snapshot " + it->second + " is neither in the file nor in this library." : "Snapshot number " + String (ids[i]) + " is not in snapshotIds.", path, det);
            }
        return all;
    };
    // a thing with its snapshots' numbers put as their uids: what two libraries' copies of it are compared by
    auto byUid = [&plan] (juce::int64 local) -> var { const auto it = plan.uidOfLocal.find (local); return it != plan.uidOfLocal.end() ? var (it->second) : var ("?" + String (local)); };

    // ---- the definitions
    if (auto* defs = native.getProperty ("defs", var()).getDynamicObject())
        for (auto& p : defs->getProperties())
        {
            const var mine = ses.definition (p.name.toString());
            if (! mine.isObject()) plan.defsNew.push_back ({ p.name.toString(), p.value });
            else if (canon (mine) == canon (p.value)) ++plan.defsReused;
            else d.error ("IDENTITY_CONFLICT", "Definition " + p.name.toString() + " is in this library with different content.", "native.defs." + p.name.toString());
        }

    // ---- modules, knobs kept, palettes, arrangements, performances
    auto decide = [&] (PlanObject& po, const String& path, bool exists, bool same, bool inUse, int revHere, const var& expected)
    {
        if (! exists) po.action = "new";
        else if (same) po.action = "reuse";
        else if (onConflict == "copy") { po.action = "copy"; po.newId = freshId (po.kind == "module" ? "mod" : po.kind == "arrangement" ? "arr" : po.kind == "palette" ? "here" : po.kind == "performance" ? "perf" : "knob"); }
        else if (onConflict == "replace")
        {
            const var want = expected.getProperty (juce::Identifier (po.id), var());
            if (inUse) { po.action = "conflict"; d.error ("BUSY", "The " + po.kind + " \"" + po.name + "\" is the one in use on the instrument, and an import does not change what is playing. Import it as a copy, or put another one in first.", path, po.id); }
            else if (want.isVoid() || (int) want != revHere)
            {
                po.action = "conflict";
                var det = newObject(); obj (det).setProperty ("id", po.id); obj (det).setProperty ("revision", revHere);
                d.error ("REVISION_CONFLICT", "The " + po.kind + " \"" + po.name + "\" is at revision " + String (revHere) + " here. To replace it, say so: options.expected[\"" + po.id + "\"] = " + String (revHere) + ".", path, det);
            }
            else { po.action = "update"; po.rev = revHere + 1; }
        }
        else
        {
            po.action = "conflict";
            var det = newObject(); obj (det).setProperty ("id", po.id); obj (det).setProperty ("revision", revHere);
            d.error ("IDENTITY_CONFLICT", "The " + po.kind + " \"" + po.name + "\" (" + po.id + ") is in this library with different content. Import as a copy (onConflict: \"copy\") or replace it (onConflict: \"replace\" with its revision).", path, det);
        }
        var rep = newObject();
        obj (rep).setProperty ("kind", po.kind); obj (rep).setProperty ("id", po.id); obj (rep).setProperty ("name", po.name); obj (rep).setProperty ("action", po.action);
        if (po.newId.isNotEmpty()) obj (rep).setProperty ("newId", po.newId);
        plan.objectReport.add (rep);
    };
    const var expected = options.getProperty ("expected", var());
    int count = 0;

    if (auto* ms = native.getProperty ("modules", var()).getArray())
        for (int i = 0; i < ms->size(); ++i)
        {
            const var& m = ms->getReference (i);
            const String path = "native.modules[" + String (i) + "]";
            PlanObject po; po.kind = "module"; po.id = m.getProperty ("id", "").toString(); po.name = m.getProperty ("name", "").toString(); po.payload = m;
            auto* ks = m.getProperty ("knobs", var()).getArray();
            if (po.id.isEmpty() || ks == nullptr || ks->size() != 16) { d.error ("INVALID_TARGET", "A module needs an \"id\" and sixteen \"knobs\" (the native positions; 13 and 16 are empty).", path); continue; }
            if (++count > kMaxObjects) { d.error ("QUEUE_FULL", "The file holds too many things for one import.", path); break; }
            std::vector<juce::int64> ids; for (auto& k : *ks) knobSnaps (k, ids);
            needSnaps (ids, path + ".knobs");
            for (int k = 0; k < ks->size(); ++k) shapesWrong ((*ks)[k], path + ".knobs[" + String (k) + "]", [&d] (const String& why, const String& at) { d.error ("INVALID_TARGET", "A macro's shape cannot be used: " + why + ".", at); });
            var a = copyOf (m); if (auto* ka = a.getProperty ("knobs", var()).getArray()) for (auto& k : *ka) knobMap (k, byUid);
            // (Mini-J) its room: a build that does not have that reverb, or a file that is not a place in a library, is said now
            const var room = m.getProperty ("room", var());
            if (room.isObject())
            {
                if ((int) room.getProperty ("v", 0) != 1) d.error ("UNSUPPORTED_VERSION", "The module's room is version " + room.getProperty ("v", var()).toString() + "; this build reads 1.", path + ".room.v");
                bool known = false; for (int k = 0; k < kSpaceModels; ++k) known = known || room.getProperty ("space", "").toString() == spaceModelName (k);
                if (! known) d.error ("INVALID_TARGET", "The module's room names a SPACE this build does not have: \"" + room.getProperty ("space", "").toString() + "\".", path + ".room.space");
                std::set<int> places;
                if (auto* ps = room.getProperty ("places", var()).getArray())
                    for (int k = 0; k < ps->size(); ++k)
                    {
                        const int at = (int) (*ps)[k].getProperty ("place", -1); const auto* fs = (*ps)[k].getProperty ("files", var()).getArray();
                        if (at < 0 || at > 7 || fs == nullptr || fs->isEmpty() || ! places.insert (at).second) d.error ("INVALID_TARGET", "A place of a room is 0 to 7, once each, with its \"files\".", path + ".room.places[" + String (k) + "]");
                    }
                moduleFiles (m, filesWanted, whose);
            }
            const var mine = ses.exchangeThing ("module", po.id);
            decide (po, path, mine.isObject(), mine.isObject() && canon (a.getProperty ("room", var())) == canon (mine.getProperty ("room", var())) && canon (a.getProperty ("knobs", var())) == canon (mine.getProperty ("knobs", var())) && canon (a.getProperty ("motion", var())) == canon (mine.getProperty ("motion", var())) && po.name == mine.getProperty ("name", "").toString(),
                    (bool) mine.getProperty ("inUse", false), (int) mine.getProperty ("rev", 0), expected);
            plan.objects.push_back (po);
        }
    if (auto* ks = native.getProperty ("keptKnobs", var()).getArray())
        for (int i = 0; i < ks->size(); ++i)
        {
            const var& k = ks->getReference (i);
            const String path = "native.keptKnobs[" + String (i) + "]";
            const String kind = k.getProperty ("kind", "").toString();
            PlanObject po; po.kind = kind == "stack" ? "stack" : "macro"; po.id = k.getProperty ("id", "").toString(); po.payload = k;
            const var knob = k.getProperty ("knob", var());
            po.name = knob.getProperty ("name", "").toString();
            if (po.id.isEmpty() || ! knob.isObject() || (kind != "stack" && kind != "macro")) { d.error ("INVALID_TARGET", "A knob kept needs an \"id\", a \"kind\" (macro or stack) and its \"knob\".", path); continue; }
            if (++count > kMaxObjects) { d.error ("QUEUE_FULL", "The file holds too many things for one import.", path); break; }
            std::vector<juce::int64> ids; knobSnaps (knob, ids);
            shapesWrong (knob, path + ".knob", [&d] (const String& why, const String& at) { d.error ("INVALID_TARGET", "A macro's shape cannot be used: " + why + ".", at); });
            if (ids.size() > 128) d.error ("INVALID_TARGET", "A stack knob holds at most 128 stops.", path + ".knob.snaps");
            if (auto* ln = knob.getProperty ("lanes", var()).getArray(); ln != nullptr && knob.getProperty ("snaps", var()).isArray() && ln->size() != knob.getProperty ("snaps", var()).size())
                d.error ("INVALID_TARGET", "A stack's \"lanes\" has one number for each of its \"snaps\".", path + ".knob.lanes");
            needSnaps (ids, path + ".knob.snaps");
            var a = copyOf (knob); knobMap (a, byUid);
            const var mine = ses.exchangeThing (po.kind, po.id);
            decide (po, path, mine.isObject(), mine.isObject() && canon (a) == canon (mine.getProperty ("knob", var())), false, (int) mine.getProperty ("rev", 0), expected);
            plan.objects.push_back (po);
        }
    if (auto* ss = native.getProperty ("stacks", var()).getArray())
        for (int i = 0; i < ss->size(); ++i)
        {
            const var& s = ss->getReference (i);
            const String path = "native.stacks[" + String (i) + "]";
            PlanObject po; po.kind = "palette"; po.id = s.getProperty ("id", "").toString(); po.name = s.getProperty ("name", "").toString(); po.payload = s;
            if (po.id.isEmpty() || ! s.getProperty ("snaps", var()).isArray()) { d.error ("INVALID_TARGET", "A palette needs an \"id\" and its \"snaps\".", path); continue; }
            if (++count > kMaxObjects) { d.error ("QUEUE_FULL", "The file holds too many things for one import.", path); break; }
            std::vector<juce::int64> ids; knobSnaps (s, ids);
            if (auto* ln = s.getProperty ("lanes", var()).getArray(); ln != nullptr && ln->size() != s.getProperty ("snaps", var()).size())
                d.error ("INVALID_TARGET", "A palette's \"lanes\" has one number for each of its \"snaps\".", path + ".lanes");
            needSnaps (ids, path + ".snaps");
            var a = newObject();
            { var sn = copyOf (s); knobMap (sn, byUid); obj (a).setProperty ("snaps", sn.getProperty ("snaps", var())); obj (a).setProperty ("lanes", sn.getProperty ("lanes", var())); obj (a).setProperty ("name", po.name); obj (a).setProperty ("kind", s.getProperty ("kind", "stack").toString()); }
            const var mine = ses.exchangeThing ("palette", po.id);
            decide (po, path, mine.isObject(), mine.isObject() && canon (a) == canon (mine.getProperty ("compare", var())), false, (int) mine.getProperty ("rev", 0), expected);
            plan.objects.push_back (po);
        }
    if (auto* as = native.getProperty ("arrangements", var()).getArray())
        for (int i = 0; i < as->size(); ++i)
        {
            const var& a = as->getReference (i);
            const String path = "native.arrangements[" + String (i) + "]";
            PlanObject po; po.kind = "arrangement"; po.id = a.getProperty ("id", "").toString(); po.name = a.getProperty ("name", "").toString(); po.payload = a;
            const var arr = a.getProperty ("arrangement", var());
            auto* parts = arr.getProperty ("parts", var()).getArray();
            if (po.id.isEmpty() || parts == nullptr) { d.error ("INVALID_TARGET", "An arrangement needs an \"id\" and \"arrangement\": { \"parts\": [...] }.", path); continue; }
            if (++count > kMaxObjects) { d.error ("QUEUE_FULL", "The file holds too many things for one import.", path); break; }
            if (parts->size() > Session::kArrMost) d.error ("INVALID_TARGET", "An arrangement holds at most " + String (Session::kArrMost) + " parts; this one has " + String (parts->size()) + ".", path + ".arrangement.parts");
            static const double morphs[] = { 0, 0.25, 0.5, 1, 2, 4, 8, 16, 32, 64, 128, 256 };
            for (int k = 0; k < parts->size(); ++k)
            {
                const var& p = parts->getReference (k);
                const String pp = path + ".arrangement.parts[" + String (k) + "]";
                if (const int q = (int) p.getProperty ("break", 0); p.hasProperty ("break"))
                {
                    if (q < 1 || q > 64) d.error ("INVALID_TARGET", "A BREAK is 1 to 64 quarters of a bar.", pp + ".break");
                    continue;
                }
                const auto sid = (juce::int64) p.getProperty ("snap", 0);
                if (resolvable (sid) == 0)
                {
                    const auto it = plan.uidOfLocal.find (sid);
                    var det = newObject(); obj (det).setProperty ("part", k); if (it != plan.uidOfLocal.end()) obj (det).setProperty ("uid", it->second);
                    d.error ("MISSING_DEPENDENCY", "Part " + String (k + 1) + "'s snapshot " + (it != plan.uidOfLocal.end() ? it->second : String (sid)) + " is neither in the file nor in this library.", pp + ".snap", det);
                }
                if (const int bars = (int) p.getProperty ("bars", 8); bars < 1 || bars > Session::kArrMaxBars) d.error ("INVALID_TARGET", "A part is 1 to 256 bars.", pp + ".bars");
                { const double mb = (double) p.getProperty ("morph", 0.0); bool ok = false; for (double m : morphs) ok = ok || std::abs (m - mb) < 1.0e-9; if (! ok) d.error ("INVALID_TARGET", "A part's \"morph\" is a length in bars: 0, 0.25, 0.5, 1, 2, 4, 8, 16, 32, 64, 128 or 256.", pp + ".morph"); }
                if (const int f = (int) p.getProperty ("fill", 0); f != 0 && f != 1 && f != 2 && f != 4) d.error ("INVALID_TARGET", "A part's \"fill\" is 0, 1, 2 or 4 quarters of a bar.", pp + ".fill");
                for (auto* tk : { "transIn", "transHit" }) if (const int t = (int) p.getProperty (tk, 0); t < 0 || t > 2) d.error ("INVALID_TARGET", String (tk) + " is 0 (off), 1 (the shared transition) or 2 (the part's own file).", pp + "." + tk);
                for (auto* dk : { "inDb", "hitDb" }) if (const int db = (int) p.getProperty (dk, 0); db < -24 || db > 12) d.error ("INVALID_TARGET", String (dk) + " is -24 to 12.", pp + "." + dk);
                if ((int) p.getProperty ("transIn", 0) == 2 && p.getProperty ("inFile", "").toString().isEmpty()) d.error ("MISSING_ASSET", "Part " + String (k + 1) + " plays a lead-in of its own and names no file.", pp + ".inFile");
                if ((int) p.getProperty ("transHit", 0) == 2 && p.getProperty ("hitFile", "").toString().isEmpty()) d.error ("MISSING_ASSET", "Part " + String (k + 1) + " plays a hit of its own and names no file.", pp + ".hitFile");
            }
            arrFiles (arr, filesWanted);
            var cmp = copyOf (arr);
            if (auto* cp = cmp.getProperty ("parts", var()).getArray()) for (auto& p : *cp) if (! p.hasProperty ("break") && p.isObject()) p.getDynamicObject()->setProperty ("snap", byUid ((juce::int64) p.getProperty ("snap", 0)));
            const var mine = ses.exchangeThing ("arrangement", po.id);
            decide (po, path, mine.isObject(), mine.isObject() && canon (cmp) == canon (mine.getProperty ("compare", var())) && po.name == mine.getProperty ("name", "").toString(),
                    (bool) mine.getProperty ("inUse", false), (int) mine.getProperty ("rev", 0), expected);
            plan.objects.push_back (po);
        }
    if (auto* ps = bundle.getProperty ("performances", var()).getArray())
        for (int i = 0; i < ps->size(); ++i)
        {
            const var& p = ps->getReference (i);
            const String path = "performances[" + String (i) + "]";
            PlanObject po; po.kind = "performance"; po.id = p.getProperty ("id", "").toString(); po.name = p.getProperty ("name", "").toString(); po.payload = p;
            if (po.id.isEmpty() || ! p.isObject()) { d.error ("INVALID_TARGET", "A performance needs an \"id\".", path); continue; }
            auto has = [&] (const char* listKey, const String& id, const char* kind)
            {
                if (id.isEmpty()) return true;
                if (auto* l = native.getProperty (listKey, var()).getArray()) for (auto& o : *l) if (o.getProperty ("id", "").toString() == id) return true;
                return ses.exchangeThing (kind, id).isObject();
            };
            if (const String m = p.getProperty ("moduleId", "").toString(); ! has ("modules", m, "module")) d.error ("MISSING_DEPENDENCY", "The performance's module " + m + " is neither in the file nor in this library.", path + ".moduleId");
            if (const String a = p.getProperty ("arrangementId", "").toString(); ! has ("arrangements", a, "arrangement")) d.error ("MISSING_DEPENDENCY", "The performance's arrangement " + a + " is neither in the file nor in this library.", path + ".arrangementId");
            if (const String u = p.getProperty ("initialSnapshotUid", "").toString(); u.isNotEmpty() && uidsInFile.count (u) == 0 && ses.exchangeSnapByUid (u) == nullptr)
                d.error ("MISSING_DEPENDENCY", "The performance's starting snapshot " + u + " is neither in the file nor in this library.", path + ".initialSnapshotUid");
            if (auto* fs = p.getProperty ("files", var()).getArray()) for (auto& f : *fs) if (f.toString().isNotEmpty()) filesWanted.addIfNotAlreadyThere (f.toString());
            const var mine = ses.exchangeThing ("performance", po.id);
            var a = copyOf (p), b = copyOf (mine.getProperty ("compare", var()));
            for (auto* v : { &a, &b }) if (auto* o = v->getDynamicObject()) o->removeProperty ("rev");
            decide (po, path, mine.isObject(), mine.isObject() && canon (a) == canon (b), false, (int) mine.getProperty ("rev", 0), expected);
            plan.objects.push_back (po);
        }

    // ---- the audio
    std::map<String, var> listed;
    if (auto* as = bundle.getProperty ("assets", var()).getArray())
    {
        if (as->size() > kMaxAssets) { d.error ("QUEUE_FULL", "The file names more audio files than one import takes.", "assets"); return; }
        for (auto& a : *as) listed[a.getProperty ("file", "").toString()] = a;
    }
    for (auto& ref : filesWanted)
    {
        var rep = newObject();
        obj (rep).setProperty ("file", ref);
        String action;
        if (! safeRelative (ref))
        {
            // (a whole path, written by a build from before copies were kept: it is this machine's or it is nothing)
            action = juce::File::isAbsolutePath (ref) && juce::File (ref).existsAsFile() ? "present" : "missing";
            if (action == "missing") d.error ("MISSING_ASSET", "The audio file " + ref + " is not a place in a library, and is not on this machine.", "assets", ref);
        }
        else
        {
            const juce::File dest (pathOf (ref));
            const auto it = listed.find (ref);
            const String want = it != listed.end() ? it->second.getProperty ("sha256", "").toString() : String();
            const juce::File src = assetsRoot.getChildFile (ref);
            if (dest.existsAsFile() && (want.isEmpty() || juce::SHA256 (dest).toHexString() == want)) action = "present";
            else if (dest.existsAsFile()) { action = "conflict"; d.error ("IDENTITY_CONFLICT", "The library has another file at " + ref + " (its content is not the one the bundle names).", "assets", ref); }
            else if (assetsRoot != juce::File() && src.existsAsFile() && src.isAChildOf (assetsRoot))
            {
                const String got = juce::SHA256 (src).toHexString();
                if (want.isNotEmpty() && got != want) { action = "corrupt"; d.error ("MISSING_ASSET", "The bundle's copy of " + ref + (whose.count (ref) != 0 ? " (" + whose[ref] + ")" : String()) + " is not the file it says it is (its SHA-256 differs).", "assets", ref); }
                else if (! ref.startsWith ("samples/" + got.substring (0, 8) + "/")) { action = "corrupt"; d.error ("MISSING_ASSET", "The file " + ref + " is not in the folder its content names (samples/" + got.substring (0, 8) + "/).", "assets", ref); }
                else { action = "copy"; plan.assetCopies.push_back ({ src.getFullPathName(), ref }); }
            }
            else
            {
                action = "missing";
                const bool optional = it != listed.end() && ! (bool) it->second.getProperty ("required", true);
                if (! optional) d.error ("MISSING_ASSET", "The audio file " + ref + (whose.count (ref) != 0 ? " (" + whose[ref] + ")" : String()) + " is neither in the bundle nor in this library.", "assets", ref);
                else d.warn ("MISSING_ASSET", "The optional file " + ref + " is not here.", "assets", ref);
            }
        }
        obj (rep).setProperty ("action", action);
        plan.assetReport.add (rep);
    }
}

static var planReport (const Session& ses, const Plan& plan)
{
    var out = newObject();
    obj (out).setProperty ("ok", plan.diag.errors.isEmpty());
    obj (out).setProperty ("errors", plan.diag.errors); obj (out).setProperty ("warnings", plan.diag.warnings);
    obj (out).setProperty ("snapshots", plan.snapReport); obj (out).setProperty ("objects", plan.objectReport); obj (out).setProperty ("assets", plan.assetReport);
    { var dv = newObject(); obj (dv).setProperty ("new", (int) plan.defsNew.size()); obj (dv).setProperty ("reused", plan.defsReused); obj (out).setProperty ("definitions", dv); }
    {
        var cv = newObject(); juce::Array<var> w, m;
        for (auto& c : plan.capsWanted) w.add (c);
        for (auto& c : plan.capsMissing) m.add (c);
        obj (cv).setProperty ("required", w); obj (cv).setProperty ("unsupported", m); obj (out).setProperty ("capabilities", cv);
    }
    { var lv = newObject(); obj (lv).setProperty ("id", ses.exchangeLibraryId()); obj (lv).setProperty ("changes", (juce::int64) ses.changes); obj (out).setProperty ("library", lv); }
    return out;
}

var Session::exchangePlan (const var& bundle, const juce::File& assetsRoot, const var& options) const
{
    Plan plan;
    planInto (*this, engine, bundle, assetsRoot, options, plan, [] (juce::int64) { return var(); }, [this] (const String& r) { return pathOf (r); });
    var out = planReport (*this, plan);
    obj (out).setProperty ("applied", false);
    return out;
}

var Session::exchangeImport (const var& bundle, const juce::File& assetsRoot, const var& options)
{
    sign();
    Plan plan;
    planInto (*this, engine, bundle, assetsRoot, options, plan, [] (juce::int64) { return var(); }, [this] (const String& r) { return pathOf (r); });
    var out = planReport (*this, plan);
    obj (out).setProperty ("applied", false);
    if (! plan.diag.errors.isEmpty()) return out;                   // (not whole: nothing is changed)

    // 1. the audio, into the library's own places (nothing names it yet: a copy left by a failure is swept as any unused one is)
    for (auto& c : plan.assetCopies)
    {
        const juce::File from (c.first), to (pathOf (c.second));
        if (! to.getParentDirectory().createDirectory() || ! from.copyFileTo (to))
        {
            Diag d; d.error ("PERSISTENCE_FAILED", "The audio file " + c.second + " could not be copied into the library. Nothing was imported.", "assets", c.second);
            obj (out).setProperty ("ok", false); obj (out).setProperty ("errors", d.errors);
            return out;
        }
        bool has = false;
        for (auto& s : samples) has = has || s.file == c.second;
        if (! has) samples.push_back ({ c.second, {}, juce::SHA256 (to).toHexString(), to.getSize() });
    }
    // 2. the definitions and the snapshots
    for (auto& dn : plan.defsNew) defsKept.push_back (dn);
    std::map<juce::int64, juce::int64> here;                        // the file's number -> this library's
    for (auto& u : plan.destOfUid) for (auto& l : plan.uidOfLocal) if (l.second == u.first) here[l.first] = u.second;
    auto savedOnLibrary = onLibrary; onLibrary = nullptr;           // (told once, at the end)
    for (auto& sn : plan.snapNew)
    {
        var v = copyOf (plan.snapVar[sn.first]);
        if (sn.second == "copy")
        {
            // (another snapshot from now on: a uid of its own, and where it came from)
            const String was = v.getProperty ("uid", "").toString();
            obj (v).setProperty ("id", 0);
            obj (v).removeProperty ("uid");
            var ext = v.getProperty ("ext", var()).isObject() ? v.getProperty ("ext", var()) : newObject();
            var mine = newObject(); obj (mine).setProperty ("copiedFrom", was);
            obj (ext).setProperty ("sf000.exchange", mine); obj (v).setProperty ("ext", ext);
            obj (v).setProperty ("uid", libraryId + "-x" + freshId (""));
        }
        const auto id = takeFromLibrary (v, v.getProperty ("name", "").toString(), var());
        here[sn.first] = id;
    }
    onLibrary = savedOnLibrary;
    auto toHere = [&here] (juce::int64 local) -> var { const auto it = here.find (local); return it != here.end() && it->second != 0 ? var (it->second) : var(); };

    // 3. the things, each whole
    std::map<String, String> renamed;                               // a thing's id in the file -> its id here, where it came in as a copy
    for (auto& po : plan.objects) if (po.action == "copy") renamed[po.id] = po.newId;
    juce::Array<var> done;
    for (auto& po : plan.objects)
    {
        if (po.action == "reuse" || po.action == "conflict") continue;
        const String id = po.action == "copy" ? po.newId : po.id;
        const String name = po.action == "copy" && po.name.isNotEmpty() ? po.name + " COPY" : po.name;
        var p = copyOf (po.payload);
        const int rev = po.action == "update" ? po.rev : juce::jmax (1, (int) p.getProperty ("rev", 1));
        if (po.kind == "module")
        {
            Module m; m.id = id; m.name = name;
            if (auto* ks = p.getProperty ("knobs", var()).getArray()) for (auto& k : *ks) knobMap (k, toHere);
            m.knobs = p.getProperty ("knobs", var()); m.motion = p.getProperty ("motion", var());
            m.more = wrapperMore (p, { "id", "name", "knobs", "motion" });
            if (! m.more.isObject()) m.more = newObject();
            obj (m.more).setProperty ("rev", rev);
            bool put = false;
            for (auto& x : modules) if (x.id == id) { x = m; put = true; }
            if (! put) modules.push_back (m);
        }
        else if (po.kind == "macro" || po.kind == "stack")
        {
            KeptKnob k; k.id = id; k.stack = po.kind == "stack";
            var knob = p.getProperty ("knob", var()); knobMap (knob, toHere);
            if (po.action == "copy" && knob.isObject()) obj (knob).setProperty ("name", name);
            k.knob = knob;
            k.more = wrapperMore (p, { "id", "kind", "knob" });
            if (! k.more.isObject()) k.more = newObject();
            obj (k.more).setProperty ("rev", rev);
            bool put = false;
            for (auto& x : keptKnobs) if (x.id == id) { x = k; put = true; }
            if (! put) keptKnobs.push_back (k);
        }
        else if (po.kind == "palette")
        {
            Stack st; st.id = id; st.name = name; st.kind = p.getProperty ("kind", "stack").toString(); st.here = true;
            const var ln = p.getProperty ("lanes", var());
            bool parts = false;
            if (auto* ids = p.getProperty ("snaps", var()).getArray())
                for (int i = 0; i < ids->size(); ++i)
                    if (const var n = toHere ((juce::int64) (*ids)[i]); ! n.isVoid())
                    {
                        st.snaps.push_back ((juce::int64) n);
                        st.lanes.push_back (ln.isArray() && i < ln.size() ? ((juce::uint32) (int) ln[i] & kAllKeys) : kAllLanes);
                        parts = parts || st.lanes.back() != kAllLanes;
                    }
            if (! parts) st.lanes.clear();
            var keep = wrapperMore (p, { "id", "name", "kind", "snaps", "lanes", "here", "mark" });
            if (! keep.isObject()) keep = newObject();
            obj (keep).setProperty ("rev", rev);
            st.kept = keep;
            bool put = false;
            for (auto& x : stacks) if (x.id == id) { x = st; put = true; }
            if (! put) stacks.push_back (st);
        }
        else if (po.kind == "arrangement")
        {
            KeptArr a; a.id = id; a.name = name;
            var arr = p.getProperty ("arrangement", var());
            if (auto* parts = arr.getProperty ("parts", var()).getArray())
                for (auto& part : *parts) if (part.isObject() && ! part.hasProperty ("break")) part.getDynamicObject()->setProperty ("snap", toHere ((juce::int64) part.getProperty ("snap", 0)));
            a.parts = arr;
            a.more = wrapperMore (p, { "id", "name", "arrangement" });
            if (! a.more.isObject()) a.more = newObject();
            obj (a.more).setProperty ("rev", rev);
            bool put = false;
            for (auto& x : arrs) if (x.id == id) { x = a; put = true; }
            if (! put) arrs.push_back (a);
        }
        else if (po.kind == "performance")
        {
            obj (p).setProperty ("id", id); obj (p).setProperty ("name", name); obj (p).setProperty ("rev", rev);
            for (auto* k : { "moduleId", "arrangementId" })
                if (const auto it = renamed.find (p.getProperty (k, "").toString()); it != renamed.end()) obj (p).setProperty (k, it->second);
            bool put = false;
            for (auto& x : performances) if (x.getProperty ("id", "").toString() == id) { x = p; put = true; }
            if (! put) performances.push_back (p);
        }
        var dn = newObject(); obj (dn).setProperty ("kind", po.kind); obj (dn).setProperty ("id", id); obj (dn).setProperty ("rev", rev); obj (dn).setProperty ("action", po.action);
        done.add (dn);
    }
    touch();
    if (onLibrary) onLibrary();
    if (onChange) onChange();
    obj (out).setProperty ("applied", true);
    obj (out).setProperty ("installed", done);
    { juce::Array<var> sn; for (auto& h : here) { var o = newObject(); obj (o).setProperty ("uid", uidOf (h.second)); obj (o).setProperty ("fileNumber", h.first); sn.add (o); } obj (out).setProperty ("resolved", sn); }
    // 4. kept, now
    bool persisted = true;
    if (useDisk) { save(); persisted = ! dirty; }
    obj (out).setProperty ("persisted", persisted);
    if (! persisted) { Diag d; d.warn ("PERSISTENCE_FAILED", "The import is in the library as it runs, and the session file could not be written yet (" + notSavingWhy + saveFault + "). It is tried again as any save is.", "library"); obj (out).setProperty ("warnings", d.warnings); }
    { var lv = newObject(); obj (lv).setProperty ("id", libraryId); obj (lv).setProperty ("changes", (juce::int64) changes); obj (out).setProperty ("library", lv); }
    return out;
}

// what the plan asks of the library (the plan itself is no member, and reads no more than this)
const Snapshot* Session::exchangeSnapByUid (const String& uid) const
{
    for (auto& s : library) if (s.id != kCueNowId && (s.uid == uid || (s.uid.isEmpty() && libraryId + "-" + String::toHexString (s.id) == uid))) return &s;
    return nullptr;
}

var Session::exchangeThing (const String& kind, const String& id) const
{
    auto byUid = [this] (juce::int64 n) -> var { const String u = uidOf (n); return u.isNotEmpty() ? var (u) : var ("?" + String (n)); };
    var out = newObject();
    if (kind == "module")
    {
        for (auto& m : modules)
            if (m.id == id)
            {
                const bool here = m.id == moduleAt;
                var knobs = copyOf (here ? moduleKnobsNow() : m.knobs);
                if (auto* ks = knobs.getArray()) for (auto& k : *ks) knobMap (k, byUid);
                obj (out).setProperty ("name", m.name); obj (out).setProperty ("knobs", knobs); if (const var room = m.more.getProperty ("room", var()); room.isObject()) obj (out).setProperty ("room", copyOf (room)); obj (out).setProperty ("motion", copyOf (here ? moduleMotionNow() : m.motion));
                obj (out).setProperty ("rev", revOf (m.more)); obj (out).setProperty ("inUse", here);
                return out;
            }
        return {};
    }
    if (kind == "macro" || kind == "stack")
    {
        for (auto& k : keptKnobs)
            if (k.id == id)
            {
                var knob = copyOf (k.knob); knobMap (knob, byUid);
                obj (out).setProperty ("knob", knob); obj (out).setProperty ("rev", revOf (k.more));
                return out;
            }
        return {};
    }
    if (kind == "palette")
    {
        for (auto& s : stacks)
            if (s.id == id)
            {
                var c = newObject(); juce::Array<var> ids, ln;
                for (size_t i = 0; i < s.snaps.size(); ++i) { ids.add (byUid (s.snaps[i])); ln.add ((int) s.keysAt (i)); }
                obj (c).setProperty ("snaps", ids); obj (c).setProperty ("lanes", s.lanes.empty() ? var() : var (ln)); obj (c).setProperty ("name", s.name); obj (c).setProperty ("kind", s.kind);
                obj (out).setProperty ("compare", c); obj (out).setProperty ("rev", revOf (s.kept));
                return out;
            }
        return {};
    }
    if (kind == "arrangement")
    {
        for (auto& a : arrs)
            if (a.id == id)
            {
                var c = copyOf (a.id == arrAtId ? arrToVar() : a.parts);
                if (auto* cp = c.getProperty ("parts", var()).getArray()) for (auto& p : *cp) if (p.isObject() && ! p.hasProperty ("break")) p.getDynamicObject()->setProperty ("snap", byUid ((juce::int64) p.getProperty ("snap", 0)));
                obj (out).setProperty ("compare", c); obj (out).setProperty ("name", a.name); obj (out).setProperty ("rev", revOf (a.more)); obj (out).setProperty ("inUse", a.id == arrAtId);
                return out;
            }
        return {};
    }
    if (kind == "performance")
    {
        for (auto& p : performances)
            if (p.getProperty ("id", "").toString() == id) { obj (out).setProperty ("compare", p); obj (out).setProperty ("rev", (int) p.getProperty ("rev", 0)); return out; }
        return {};
    }
    return {};
}
} // namespace sf0
