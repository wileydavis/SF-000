// SF-000: THE BRIDGE (Bridge.h). docs/authoring/PROTOCOL.md is the public description of everything here.

#include "Bridge.h"
#include "Engine.h"
#include "Session.h"
#include "CueRig.h"
#include "BinaryData.h"
#include <juce_cryptography/juce_cryptography.h>
#if ! JUCE_WINDOWS
 #include <fcntl.h>
 #include <sys/stat.h>
 #include <unistd.h>
#endif

namespace sf0
{
using juce::var;
using juce::String;

namespace
{
var newObject()                      { return var (new juce::DynamicObject()); }
juce::DynamicObject& obj (var& v)    { return *v.getDynamicObject(); }
bool okOf (const var& a)             { return (bool) a.getProperty ("ok", false); }

// bytes nobody can guess, as hex (the system's own source; a secret is never made from the clock)
String secretHex (int bytes)
{
    juce::MemoryBlock mb ((size_t) bytes, true);
    bool got = false;
   #if ! JUCE_WINDOWS
    if (const int fd = ::open ("/dev/urandom", O_RDONLY); fd >= 0)
    {
        got = ::read (fd, mb.getData(), (size_t) bytes) == (ssize_t) bytes;
        ::close (fd);
    }
   #endif
    if (! got)
    {
        String s;
        while (s.length() < bytes * 2) s << juce::Uuid().toString();
        return juce::SHA256 ((s + String (juce::Time::getHighResolutionTicks())).toUTF8()).toHexString().substring (0, bytes * 2);
    }
    return String::toHexString (mb.getData(), bytes, 0);
}

// (the same time whatever is the same of them)
bool sameSecret (const String& a, const String& b)
{
    const auto ua = a.toStdString(), ub = b.toStdString();
    if (ua.size() != ub.size() || ua.empty()) return false;
    unsigned char diff = 0;
    for (size_t i = 0; i < ua.size(); ++i) diff = (unsigned char) (diff | (ua[i] ^ ub[i]));
    return diff == 0;
}

var args1 (const char* k, const var& v) { var a = newObject(); obj (a).setProperty (k, v); return a; }

const char* const kReadOps[]  = { "getCatalog", "getParameter", "getPattern", "getMacro", "getModule", "getSnapshots", "learnState", "status" };
const char* const kWriteOps[] = { "setParameter", "setStepVelocity", "setPattern", "setFader", "setStackKnob", "learnBegin", "learnCapture", "learnCancel",
                                  "activateMacroSlot", "setMacro", "setMacroTie", "removeMacroTie", "clearMacro", "setStackStops", "capture", "recall",
                                  "checkpoint", "restore", "dropCheckpoint" };
bool isOne (const String& op, const char* const* list, size_t n) { for (size_t i = 0; i < n; ++i) if (op == list[i]) return true; return false; }
bool isRead (const String& op)   { return isOne (op, kReadOps, std::size (kReadOps)); }
bool isWrite (const String& op)  { return isOne (op, kWriteOps, std::size (kWriteOps)); }

// which of a draft's commands are one thing being turned (the last of them is the one kept)
String gestureKey (const String& op, const var& a)
{
    if (op == "setParameter") return "p:" + a.getProperty ("target", "").toString();
    if (op == "setStepVelocity") return "s:" + a.getProperty ("lane", "").toString() + ":" + a.getProperty ("step", "").toString();
    if (op == "setFader") return "f:" + a.getProperty ("fader", "").toString();
    if (op == "setStackKnob") return "k:" + a.getProperty ("position", "").toString();
    return {};
}
}

// ================================================================================================ AUTHORING
var Authoring::error (const char* code, const String& message, const var& details, bool recoverable)
{
    var e = newObject();
    obj (e).setProperty ("code", code); obj (e).setProperty ("message", message);
    if (! details.isVoid()) obj (e).setProperty ("details", details);
    obj (e).setProperty ("recoverable", recoverable);
    var out = newObject();
    obj (out).setProperty ("ok", false); obj (out).setProperty ("error", e);
    return out;
}

Authoring::Authoring (Engine& e, Session& s, CueRig& r, const juce::File& dir)
    : serverEpoch (secretHex (8)), engine (e), ses (s), rig (r), draftsDir (dir)
{
    rig.onDraftLost = [w = juce::WeakReference<Authoring> (this)] (const String& why)
    {
        if (w == nullptr || w->draft == nullptr) return;
        auto& d = *w->draft;
        d.state = "suspended"; d.reason = "The draft's rig stopped (" + why.toLowerCase() + "). The draft is kept, and is given back to the rig when it is up.";
        d.playing = false; d.replaying = false; d.learning = false;
        w->say ("draft.state");
    };
    startTimer (250);
}

Authoring::~Authoring()
{
    stopTimer();
    rig.onDraftLost = nullptr;
    if (draft != nullptr) { writeCommands(); stopSound(); rig.draftClose(); }
    engine.setAuditionMain (false);
}

var Authoring::capabilities() const
{
    var c = newObject();
    obj (c).setProperty ("apiVersion", kApiVersion);
    obj (c).setProperty ("build", kBuildNumber);
    obj (c).setProperty ("serverEpoch", serverEpoch);
    obj (c).setProperty ("exchangeVersion", 1);
    obj (c).setProperty ("catalogVersion", 1);
    { juce::Array<var> a; for (auto& x : Session::exchangeCapabilities()) a.add (x); obj (c).setProperty ("exchangeCapabilities", a); }
    { juce::Array<var> a; for (auto* x : kReadOps) a.add (x); for (auto* x : kWriteOps) a.add (x); obj (c).setProperty ("operations", a); }
    var f = newObject();
    obj (f).setProperty ("library.read", true);
    obj (f).setProperty ("library.export", true);
    obj (f).setProperty ("library.import", true);
    obj (f).setProperty ("draft", true);
    obj (f).setProperty ("draft.recover", true);
    obj (f).setProperty ("draft.checkpoints", true);
    obj (f).setProperty ("learn", true);
    obj (f).setProperty ("audition", true);
    obj (f).setProperty ("audition.route.cue", engine.hasCueOutput());
    obj (f).setProperty ("audition.route.main", true);
    obj (f).setProperty ("events", true);
    // what a tool might look for and this build does not do: said, so that nothing is guessed
    obj (f).setProperty ("multipleDrafts", false);
    obj (f).setProperty ("multipleWriters", false);
    obj (f).setProperty ("events.replay", false);
    obj (f).setProperty ("assets.upload", false);
    obj (f).setProperty ("arrangement.draft", false);
    obj (f).setProperty ("motion.curveEdit", false);
    obj (f).setProperty ("hardwareDraftControl", false);
    obj (f).setProperty ("offlineRender", false);
    obj (f).setProperty ("lanAccess", false);
    obj (c).setProperty ("features", f);
    var l = newObject();
    obj (l).setProperty ("drafts", 1);
    obj (l).setProperty ("checkpoints", 8);
    obj (l).setProperty ("commandsPerDraft", 20000);
    obj (l).setProperty ("requestBytes", 64 * 1024 * 1024);
    obj (l).setProperty ("ownerSilenceSeconds", 20);
    obj (c).setProperty ("limits", l);
    return c;
}

void Authoring::say (const char* type, const var& more)
{
    if (! onEvent) return;
    var e = newObject();
    obj (e).setProperty ("type", type);
    if (draft != nullptr)
    {
        obj (e).setProperty ("draftId", draft->id); obj (e).setProperty ("rev", draft->rev);
        obj (e).setProperty ("state", draft->state);
        if (draft->reason.isNotEmpty()) obj (e).setProperty ("reason", draft->reason);
    }
    if (auto* m = more.getDynamicObject()) for (auto& p : m->getProperties()) obj (e).setProperty (p.name, p.value);
    onEvent (e);
}

var Authoring::auditionVar() const
{
    var a = newObject();
    if (draft == nullptr) return a;
    const bool cueOut = engine.hasCueOutput(), phones = engine.phones(), main = engine.auditionOnMain();
    obj (a).setProperty ("playing", draft->playing);
    obj (a).setProperty ("route", main ? "main" : (cueOut || phones) ? "cue" : "none");
    var routes = newObject();
    { var r = newObject(); obj (r).setProperty ("available", cueOut); obj (r).setProperty ("is", "The cue outputs (3 and 4): the draft alone, in stereo, beside the set."); obj (routes).setProperty ("cue", r); }
    { var r = newObject(); obj (r).setProperty ("available", true); obj (r).setProperty ("is", "Outputs 1 and 2, in stereo, added to the set if it is playing. For a device with one pair of outputs."); obj (routes).setProperty ("main", r); }
    { var r = newObject(); obj (r).setProperty ("lit", phones); obj (r).setProperty ("is", "The instrument's own PHONES: the set in the left ear, the cue in the right. Lit on the instrument, not from here."); obj (routes).setProperty ("phones", r); }
    obj (a).setProperty ("routes", routes);
    const bool audible = draft->playing && draft->state == "ready" && (main || cueOut || phones);
    obj (a).setProperty ("audible", audible);
    if (draft->playing && ! audible)
        obj (a).setProperty ("silentBecause", draft->state != "ready" ? "The draft's rig is not ready." : "No route: this device has one pair of outputs. Choose route \"main\" to hear the draft there.");
    obj (a).setProperty ("heard", engine.cueRigHeard());
    obj (a).setProperty ("clock", engine.isRunning() ? "main" : "own");
    obj (a).setProperty ("mainRunning", engine.isRunning());
    obj (a).setProperty ("tempo", engine.tempo());
    obj (a).setProperty ("sampleRate", engine.sampleRate());
    obj (a).setProperty ("rigRev", draft->rigRev); obj (a).setProperty ("heardRev", draft->heardRev);
    obj (a).setProperty ("load", rig.load());
    { var t = newObject(); obj (t).setProperty ("last", askLast); obj (t).setProperty ("mean", askMean); obj (t).setProperty ("most", askMost); obj (t).setProperty ("count", asks); obj (a).setProperty ("answerMs", t); }
    obj (a).setProperty ("openMs", draft->rigMs);
    obj (a).setProperty ("gaps", engine.cueRigGaps());
    return a;
}

var Authoring::draftInfo() const
{
    if (draft == nullptr) return {};
    const auto& d = *draft;
    var o = newObject();
    obj (o).setProperty ("id", d.id);
    obj (o).setProperty ("state", d.state);
    if (d.reason.isNotEmpty()) obj (o).setProperty ("reason", d.reason);
    obj (o).setProperty ("rev", d.rev);
    obj (o).setProperty ("serverEpoch", serverEpoch);
    var src = newObject(); obj (src).setProperty ("snapshotUid", d.sourceUid); obj (src).setProperty ("name", d.sourceName);
    obj (o).setProperty ("source", src);
    var mod = newObject(); obj (mod).setProperty ("id", d.moduleId); obj (mod).setProperty ("name", d.moduleName); obj (mod).setProperty ("from", d.moduleSpec);
    obj (o).setProperty ("module", mod);
    obj (o).setProperty ("learning", d.learning);
    if (d.learning) obj (o).setProperty ("learningFader", d.learningFader);
    obj (o).setProperty ("commands", (int) d.commands.size());
    obj (o).setProperty ("audition", auditionVar());
    obj (o).setProperty ("libraryId", ses.exchangeLibraryId());
    return o;
}

juce::File Authoring::fileOf (const String& id, const char* what) const
{
    return draftsDir.getChildFile (juce::File::createLegalFileName (id)).getChildFile (what);
}

var Authoring::drafts() const
{
    var out = newObject();
    obj (out).setProperty ("active", draftInfo());
    juce::Array<var> rec;
    for (const auto& dir : draftsDir.findChildFiles (juce::File::findDirectories, false))
    {
        const var meta = juce::JSON::parse (dir.getChildFile ("draft.json").loadFileAsString());
        if (! meta.isObject() || meta.getProperty ("libraryId", "").toString() != ses.exchangeLibraryId()) continue;
        if (draft != nullptr && meta.getProperty ("id", "").toString() == draft->id) continue;
        rec.add (meta);
    }
    obj (out).setProperty ("recoverable", rec);
    return out;
}

bool Authoring::own (const String& id, const String& lease, const Then& then)
{
    if (draft == nullptr || draft->id != id) { if (then) then (error ("INVALID_TARGET", "No draft " + id + " is open.")); return false; }
    if (lease != draft->lease)
    {
        if (then) then (error ("LEASE_EXPIRED", "This draft is another caller's now, or was opened again. Read it (GET /api/v1/drafts) and take it over if it is yours to (POST /api/v1/drafts/" + id + "/takeover)."));
        return false;
    }
    draft->seenAt = juce::Time::getMillisecondCounter();
    return true;
}

void Authoring::seen (const String& client)
{
    if (draft != nullptr && draft->owner == client) draft->seenAt = juce::Time::getMillisecondCounter();
}

void Authoring::stopSound()
{
    if (draft == nullptr) return;
    if (draft->playing) rig.draftAsk ("transport", args1 ("play", false), nullptr);
    draft->playing = false;
    rig.draftHear (false);
}

void Authoring::open (const var& request, const String& client, Then then)
{
    if (draft != nullptr)
    {
        var det = newObject(); obj (det).setProperty ("draftId", draft->id); obj (det).setProperty ("yours", draft->owner == client);
        then (error ("BUSY", "A draft is open already (" + draft->id + "). One draft at a time: close it, or take it over.", det));
        return;
    }
    auto d = std::make_unique<Draft>();
    const String recover = request.getProperty ("recover", "").toString();
    if (recover.isNotEmpty())
    {
        const var meta = juce::JSON::parse (fileOf (recover, "draft.json").loadFileAsString());
        const var cp = juce::JSON::parse (fileOf (recover, "checkpoint.json").loadFileAsString());
        if (! meta.isObject() || ! cp.isObject()) { then (error ("INVALID_TARGET", "No draft " + recover + " is kept to be recovered.")); return; }
        if (meta.getProperty ("libraryId", "").toString() != ses.exchangeLibraryId()) { then (error ("INVALID_TARGET", "That draft was of another library.")); return; }
        d->id = meta.getProperty ("id", "").toString();
        d->sourceUid = meta.getProperty ("sourceUid", "").toString(); d->sourceName = meta.getProperty ("sourceName", "").toString();
        d->moduleId = meta.getProperty ("moduleId", "").toString(); d->moduleName = meta.getProperty ("moduleName", "").toString(); d->moduleSpec = meta.getProperty ("moduleSpec", "").toString();
        d->moduleRev = (int) meta.getProperty ("moduleRev", 0);
        d->checkpoint = cp;
        // (its source's number is the one in what it began from: the library may have given the snapshot another since)
        if (auto* lib = cp.getProperty ("library", var()).getArray()) for (auto& s : *lib) if (s.getProperty ("uid", "").toString() == d->sourceUid) d->source = (juce::int64) s.getProperty ("id", 0);
        if (d->source == 0) { then (error ("MISSING_DEPENDENCY", "The kept draft does not hold its source snapshot.")); return; }
        const var keptCommands = juce::JSON::parse (fileOf (recover, "commands.json").loadFileAsString());
        if (auto* cs = keptCommands.getArray()) for (auto& c : *cs) d->commands.push_back (c);
        d->rev = (int) d->commands.size();
        const var keptSaves = juce::JSON::parse (fileOf (recover, "saves.json").loadFileAsString());
        if (auto* o = keptSaves.getDynamicObject()) for (auto& p : o->getProperties()) if (! operation (p.name.toString()).isObject()) remember (p.name.toString(), p.value);
    }
    else
    {
        const String uid = request.getProperty ("source", var()).getProperty ("snapshotUid", "").toString();
        const auto* s = ses.exchangeSnapByUid (uid);
        if (s == nullptr) { then (error ("MISSING_DEPENDENCY", uid.isEmpty() ? String ("A draft is opened on a snapshot: { \"source\": { \"snapshotUid\": ... } }.") : "Snapshot " + uid + " is not in the library.")); return; }
        // the draft's module: a new one, or one of the library's ("@chassis": the one loaded), as a copy of its own (as it is
        // unless asked otherwise) or as that module itself, to be saved over it
        const var mv = request.getProperty ("module", "new");
        String spec = mv.isObject() ? mv.getProperty ("from", "new").toString() : mv.toString();
        if (spec.isEmpty()) spec = "new";
        const String as = mv.isObject() ? mv.getProperty ("as", "copy").toString() : String ("copy");
        if (as != "copy" && as != "same") { then (error ("INVALID_TARGET", "\"module.as\" is \"copy\" (the draft's module is a new one, begun as a copy) or \"same\" (it is that module, and saving replaces it).")); return; }
        String why, moduleId;
        const var state = ses.draftState (s->id, spec, mv.isObject() ? mv.getProperty ("name", "").toString() : String(), as == "copy", moduleId, why);
        if (! state.isObject()) { then (error (why == "NO SUCH MODULE" ? "MISSING_DEPENDENCY" : "INVALID_TARGET", why == "NO SUCH MODULE" ? "No module " + spec + " is in the library (\"new\", \"@chassis\", or a module's id)." : "The draft could not be begun: " + why.toLowerCase() + ".")); return; }
        d->id = "draft-" + secretHex (6);
        d->source = s->id; d->sourceUid = uid; d->sourceName = s->name;
        d->moduleSpec = spec; d->moduleId = moduleId;
        d->moduleRev = (int) ses.exchangeThing ("module", moduleId).getProperty ("rev", 0);
        if (auto* ms = state.getProperty ("modules", var()).getArray()) for (auto& m : *ms) if (m.getProperty ("id", "").toString() == moduleId) d->moduleName = m.getProperty ("name", "").toString();
        d->checkpoint = state;
    }
    // (a snapshot's cue that is playing from the rig is let go: the rig is the draft's from here, and it is said, not left to
    // which asked last)
    if (ses.cueing() != 0) ses.cue (0);
    d->lease = secretHex (12);
    d->owner = client;
    d->seenAt = juce::Time::getMillisecondCounter();
    draft = std::move (d);
    // kept, to be recovered if the instrument goes
    {
        const auto dir = fileOf (draft->id, "draft.json").getParentDirectory();
        dir.createDirectory();
        var meta = newObject();
        obj (meta).setProperty ("id", draft->id); obj (meta).setProperty ("libraryId", ses.exchangeLibraryId());
        obj (meta).setProperty ("sourceUid", draft->sourceUid); obj (meta).setProperty ("sourceName", draft->sourceName);
        obj (meta).setProperty ("moduleId", draft->moduleId); obj (meta).setProperty ("moduleName", draft->moduleName); obj (meta).setProperty ("moduleSpec", draft->moduleSpec);
        obj (meta).setProperty ("moduleRev", draft->moduleRev);
        obj (meta).setProperty ("opened", juce::Time::getCurrentTime().toISO8601 (true));
        obj (meta).setProperty ("build", kBuildNumber);
        fileOf (draft->id, "draft.json").replaceWithText (juce::JSON::toString (meta));
        if (recover.isEmpty()) fileOf (draft->id, "checkpoint.json").replaceWithText (juce::JSON::toString (draft->checkpoint, true));
    }
    begin (recover.isNotEmpty(), std::move (then));
}

// the draft given to the rig: what it began from, then (a draft given back after the rig went, or one recovered) everything
// that had been asked of it, in order
void Authoring::begin (bool replay, Then then)
{
    if (draft == nullptr) { if (then) then (error ("INVALID_TARGET", "No draft is open.")); return; }
    draft->state = "preparing"; draft->reason.clear(); draft->playing = false; draft->replaying = replay;
    const String id = draft->id;
    rig.draftOpen (draft->checkpoint, draft->source, [w = juce::WeakReference<Authoring> (this), id, replay, then] (const var& a)
    {
        if (w == nullptr || w->draft == nullptr || w->draft->id != id) { if (then) then (error ("BUSY", "The draft was closed while it was being opened.")); return; }
        auto& d = *w->draft;
        if (! okOf (a))
        {
            d.state = "suspended"; d.reason = a.getProperty ("error", var()).getProperty ("message", "The draft's rig is not there.").toString();
            w->say ("draft.state");
            if (then) { var out = a; then (out); }
            return;
        }
        d.rigMs = (int) a.getProperty ("result", var()).getProperty ("ms", 0);
        d.rigRev = d.heardRev = 0;
        d.learning = false;
        if (replay && ! d.commands.empty()) { w->replayNext (0, then); return; }
        d.state = "ready"; d.replaying = false;
        w->say ("draft.state");
        if (then) { var out = newObject(); obj (out).setProperty ("ok", true); var info = w->draftInfo(); obj (info).setProperty ("lease", d.lease); obj (out).setProperty ("result", info); then (out); }
    });
}

void Authoring::replayNext (size_t at, Then then)
{
    if (draft == nullptr) return;
    auto& d = *draft;
    if (at >= d.commands.size())
    {
        d.state = "ready"; d.replaying = false;
        say ("draft.state");
        if (then) { var out = newObject(); obj (out).setProperty ("ok", true); var info = draftInfo(); obj (info).setProperty ("lease", d.lease); obj (out).setProperty ("result", info); then (out); }
        return;
    }
    const var c = d.commands[at];
    const String id = d.id;
    runOp (c.getProperty ("op", "").toString(), c.getProperty ("args", var()), false, {}, [w = juce::WeakReference<Authoring> (this), id, at, then] (const var& a)
    {
        if (w == nullptr || w->draft == nullptr || w->draft->id != id) return;
        // (the rig went again in the middle: it is given the draft from the start when it is back)
        if (! okOf (a) && a.getProperty ("error", var()).getProperty ("code", "").toString() == "AUDIO_UNAVAILABLE") { w->draft->state = "suspended"; w->draft->replaying = false; if (then) then (a); return; }
        w->replayNext (at + 1, then);
    });
}

void Authoring::record (const String& op, const var& args, const var& result, const String& gesture)
{
    if (draft == nullptr) return;
    auto& d = *draft;
    var a = args.isObject() ? args.clone() : newObject();
    if (op == "capture" && result.hasProperty ("asId")) obj (a).setProperty ("asId", result.getProperty ("asId", ""));      // (made again, it is the same snapshot)
    var c = newObject();
    obj (c).setProperty ("op", op); obj (c).setProperty ("args", a);
    const String key = gesture.isNotEmpty() ? gesture + "|" + gestureKey (op, a) : String();
    if (key.isNotEmpty()) obj (c).setProperty ("g", key);
    // one thing being turned is kept as where it came to
    if (key.isNotEmpty() && ! d.commands.empty() && d.commands.back().getProperty ("g", "").toString() == key) d.commands.back() = c;
    else if ((int) d.commands.size() < 20000) d.commands.push_back (c);
    if (op == "learnCancel")
    {
        // (the rig is back where it was when the macro's teaching began: what was asked since is not part of the draft)
        for (int i = (int) d.commands.size(); --i >= 0;)
            if (d.commands[(size_t) i].getProperty ("op", "").toString() == "learnBegin") { d.commands.erase (d.commands.begin() + i, d.commands.end()); break; }
    }
    ++d.rev;
    d.fileStale = true; d.staleAt = juce::Time::getMillisecondCounter();
}

void Authoring::writeCommands()
{
    if (draft == nullptr || ! draft->fileStale) return;
    juce::Array<var> cs;
    for (auto& c : draft->commands) cs.add (c);
    fileOf (draft->id, "commands.json").replaceWithText (juce::JSON::toString (var (cs), true));
    draft->fileStale = false;
}

// One thing asked of the draft's rig. record: it is part of the draft from now (not while the draft is being given back).
void Authoring::runOp (const String& op, const var& args, bool rec, const String& gesture, Then then)
{
    const String id = draft != nullptr ? draft->id : String();
    auto w = juce::WeakReference<Authoring> (this);
    const double askedAt = juce::Time::getMillisecondCounterHiRes();
    auto finish = [w, id, op, args, rec, gesture, then, askedAt] (const var& a)
    {
        if (w == nullptr || w->draft == nullptr || w->draft->id != id) { if (then) then (error ("BUSY", "The draft was closed.")); return; }
        auto& d = *w->draft;
        {
            const double ms = juce::Time::getMillisecondCounterHiRes() - askedAt;
            w->askLast = ms; w->askMost = std::max (w->askMost, ms); ++w->asks;
            w->askMean += (ms - w->askMean) / (double) std::min (w->asks, 200);
        }
        d.rigRev = (int) a.getProperty ("rigRev", d.rigRev); d.heardRev = (int) a.getProperty ("heardRev", d.heardRev);
        const bool changed = okOf (a) && ((bool) a.getProperty ("changed", false) || op == "checkpoint" || op == "dropCheckpoint");
        if (changed && rec)
        {
            w->record (op, args, a.getProperty ("result", var()), gesture);
            var more = newObject(); obj (more).setProperty ("op", op);
            w->say ("draft.changed", more);
        }
        var out = a;
        if (auto* o = out.getDynamicObject()) o->setProperty ("rev", d.rev);
        if (then) then (out);
    };
    if (op == "learnBegin")
    {
        // the whole rig kept first: cancelled, it is all put back, and not only what LEARN itself would put back
        rig.draftAsk ("checkpoint", args1 ("name", "@learn"), [w, id, args, finish] (const var& a)
        {
            if (w == nullptr || w->draft == nullptr || w->draft->id != id) { finish (a); return; }
            if (! okOf (a)) { finish (a); return; }
            w->rig.draftAsk ("learnBegin", args, [w, id, finish] (const var& b)
            {
                if (w != nullptr && w->draft != nullptr && w->draft->id == id)
                {
                    if (okOf (b))
                    {
                        w->draft->learning = true; w->draft->learningFader = (int) b.getProperty ("result", var()).getProperty ("fader", 0);
                        var more = newObject(); obj (more).setProperty ("phase", "began"); obj (more).setProperty ("fader", w->draft->learningFader);
                        w->say ("learn", more);
                    }
                    else w->rig.draftAsk ("dropCheckpoint", args1 ("name", "@learn"), nullptr);
                }
                finish (b);
            });
        });
        return;
    }
    if (op == "learnCapture")
    {
        rig.draftAsk ("learnCapture", args, [w, id, finish] (const var& a)
        {
            if (w != nullptr && w->draft != nullptr && w->draft->id == id && okOf (a))
            {
                w->draft->learning = false;
                w->rig.draftAsk ("dropCheckpoint", args1 ("name", "@learn"), nullptr);
                var more = newObject(); obj (more).setProperty ("phase", "captured");
                w->say ("learn", more);
            }
            finish (a);
        });
        return;
    }
    if (op == "learnCancel")
    {
        if (draft == nullptr || ! draft->learning) { rig.draftAsk ("learnCancel", args, finish); return; }
        rig.draftAsk ("learnCancel", args, [w, id, finish] (const var& a)
        {
            if (w == nullptr || w->draft == nullptr || w->draft->id != id || ! okOf (a)) { finish (a); return; }
            w->rig.draftAsk ("restore", args1 ("name", "@learn"), [w, id, finish] (const var& b)
            {
                if (w != nullptr && w->draft != nullptr && w->draft->id == id)
                {
                    w->draft->learning = false;
                    w->rig.draftAsk ("dropCheckpoint", args1 ("name", "@learn"), nullptr);
                    var more = newObject(); obj (more).setProperty ("phase", "cancelled");
                    w->say ("learn", more);
                }
                var out = b;
                if (okOf (b)) if (auto* o = out.getDynamicObject()) o->setProperty ("changed", true);
                finish (out);
            });
        });
        return;
    }
    if (op == "addSnapshots")
    {
        juce::StringArray uids;
        if (auto* a = args.getProperty ("uids", var()).getArray()) for (auto& u : *a) uids.add (u.toString());
        String missing;
        const var list = ses.draftSnapshots (uids, missing);
        if (missing.isNotEmpty()) { finish (error ("MISSING_DEPENDENCY", "Snapshot " + missing + " is not in the library.", missing)); return; }
        rig.draftAsk ("addSnapshots", args1 ("list", list), finish);
        return;
    }
    rig.draftAsk (op, args, finish);
}

void Authoring::command (const String& id, const String& lease, const var& body, Then then)
{
    if (! own (id, lease, then)) return;
    auto& d = *draft;
    if (d.state != "ready")
    {
        var det = newObject(); obj (det).setProperty ("state", d.state); obj (det).setProperty ("reason", d.reason);
        then (error ("AUDIO_UNAVAILABLE", d.state == "preparing" ? String ("The draft is being made ready.") : "The draft's rig is not running: " + d.reason + " The draft is kept.", det));
        return;
    }
    if (body.hasProperty ("expectedRevision") && (int) body.getProperty ("expectedRevision", -1) != d.rev)
    {
        var det = newObject(); obj (det).setProperty ("rev", d.rev);
        then (error ("REVISION_CONFLICT", "The draft is at revision " + String (d.rev) + ", not " + body.getProperty ("expectedRevision", var()).toString() + ". Read it again.", det));
        return;
    }
    // one thing being turned: only its newest is taken
    String gesture;
    if (const var g = body.getProperty ("gesture", var()); g.isObject())
    {
        gesture = g.getProperty ("id", "").toString().substring (0, 64);
        const int seq = (int) g.getProperty ("seq", 0);
        if (gesture.isNotEmpty())
        {
            auto it = d.gestures.find (gesture);
            if (it != d.gestures.end() && seq <= it->second)
            {
                var out = newObject(); obj (out).setProperty ("ok", true); obj (out).setProperty ("changed", false); obj (out).setProperty ("discarded", true); obj (out).setProperty ("rev", d.rev);
                then (out);
                return;
            }
            if (d.gestures.size() > 64) d.gestures.clear();
            d.gestures[gesture] = seq;
            if ((bool) g.getProperty ("end", false)) d.gestures.erase (gesture);
        }
    }
    auto allowed = [] (const String& op, const var& a) -> var
    {
        if (! isRead (op) && ! isWrite (op)) return error ("UNSUPPORTED_CAPABILITY", "This bridge has no draft operation called " + op + ". GET /api/v1/capabilities lists them.", {}, false);
        if ((op == "checkpoint" || op == "restore" || op == "dropCheckpoint") && a.getProperty ("name", "").toString().startsWithChar ('@')) return error ("INVALID_TARGET", "Names beginning @ are the bridge's own.");
        return {};
    };
    if (auto* batch = body.getProperty ("batch", var()).getArray())
    {
        if (batch->size() > 256) { then (error ("QUEUE_FULL", "A batch is at most 256 operations.")); return; }
        for (auto& c : *batch) if (const var no = allowed (c.getProperty ("op", "").toString(), c.getProperty ("args", var())); no.isObject()) { then (no); return; }
        // all of them or none: the rig is kept first and put back if one is refused (not while a macro is being taught, when
        // the rig cannot be kept whole: then they are done in order, and the answer says so)
        const bool atomic = ! d.learning;
        auto results = std::make_shared<juce::Array<var>>();
        auto list = std::make_shared<juce::Array<var>> (*batch);
        auto w = juce::WeakReference<Authoring> (this);
        const size_t commandsWas = d.commands.size(); const int revWas = d.rev;
        auto step = std::make_shared<std::function<void (int)>>();
        *step = [w, id, list, results, atomic, then, step, commandsWas, revWas] (int i)
        {
            if (w == nullptr || w->draft == nullptr || w->draft->id != id) { then (error ("BUSY", "The draft was closed.")); juce::MessageManager::callAsync ([step] { *step = nullptr; }); return; }
            auto end = [w, id, results, atomic, then, step] (bool ok, const var& failed)
            {
                if (w != nullptr && atomic) w->rig.draftAsk ("dropCheckpoint", args1 ("name", "@batch"), nullptr);
                var out = ok ? newObject() : failed.clone();       // (a copy: the one refused is among the results it is about to hold)
                if (auto* o = out.getDynamicObject())
                {
                    if (ok) { o->setProperty ("ok", true); o->setProperty ("changed", true); }
                    o->setProperty ("results", *results); o->setProperty ("atomic", atomic);
                    if (w != nullptr && w->draft != nullptr) o->setProperty ("rev", w->draft->rev);
                }
                then (out);
                juce::MessageManager::callAsync ([step] { *step = nullptr; });      // (the loop lets go of itself)
            };
            if (i >= list->size()) { end (true, {}); return; }
            const var c = list->getReference (i);
            w->runOp (c.getProperty ("op", "").toString(), c.getProperty ("args", var()), true, {}, [w, id, i, results, atomic, step, end, commandsWas, revWas] (const var& a)
            {
                results->add (a);
                if (okOf (a)) { if (*step) (*step) (i + 1); return; }
                if (w == nullptr || w->draft == nullptr || w->draft->id != id || ! atomic) { end (false, a); return; }
                w->rig.draftAsk ("restore", args1 ("name", "@batch"), [w, id, a, end, commandsWas, revWas] (const var&)
                {
                    if (w != nullptr && w->draft != nullptr && w->draft->id == id)
                    {
                        auto& dd = *w->draft;
                        if (dd.commands.size() > commandsWas) dd.commands.erase (dd.commands.begin() + (juce::int64) commandsWas, dd.commands.end());
                        dd.rev = revWas;
                    }
                    var out = a.clone();
                    if (auto* o = out.getDynamicObject()) o->setProperty ("rolledBack", true);
                    end (false, out);
                });
            });
        };
        if (atomic) rig.draftAsk ("checkpoint", args1 ("name", "@batch"), [step, then] (const var& a) { if (okOf (a)) (*step) (0); else { then (a); *step = nullptr; } });
        else (*step) (0);
        return;
    }
    const String op = body.getProperty ("op", "").toString();
    const var args = body.getProperty ("args", var());
    if (const var no = allowed (op, args); no.isObject()) { then (no); return; }
    runOp (op, args.isObject() ? args : newObject(), isWrite (op), gesture, std::move (then));
}

void Authoring::audition (const String& id, const String& lease, const var& body, Then then)
{
    if (! own (id, lease, then)) return;
    auto& d = *draft;
    auto answer = [w = juce::WeakReference<Authoring> (this), then] { var out = newObject(); obj (out).setProperty ("ok", true); obj (out).setProperty ("result", w != nullptr ? w->auditionVar() : var()); then (out); };
    if (body.hasProperty ("route"))
    {
        const String r = body.getProperty ("route", "").toString();
        if (r == "main") engine.setAuditionMain (true);
        else if (r == "cue")
        {
            if (! engine.hasCueOutput() && ! engine.phones()) { then (error ("AUDIO_UNAVAILABLE", "This device has one pair of outputs, so there are no cue outputs. Choose route \"main\" to hear the draft on outputs 1 and 2 (it is added to the set if the set is playing).")); return; }
            engine.setAuditionMain (false);
        }
        else if (r == "none") engine.setAuditionMain (false);
        else { then (error ("INVALID_TARGET", "\"route\" is \"cue\", \"main\" or \"none\".")); return; }
    }
    if (body.hasProperty ("play"))
    {
        const bool on = (bool) body.getProperty ("play", false);
        if (d.state != "ready") { then (error ("AUDIO_UNAVAILABLE", "The draft's rig is not ready: " + (d.reason.isNotEmpty() ? d.reason : String ("it is being prepared.")))); return; }
        var a = newObject(); obj (a).setProperty ("play", on); obj (a).setProperty ("restart", (bool) body.getProperty ("restart", false));
        rig.draftAsk ("transport", a, [w = juce::WeakReference<Authoring> (this), id, on, answer, then] (const var& r)
        {
            if (w == nullptr || w->draft == nullptr || w->draft->id != id) { then (error ("BUSY", "The draft was closed.")); return; }
            if (! okOf (r)) { then (r); return; }
            w->draft->playing = on;
            w->rig.draftHear (on);
            w->say ("audition", w->auditionVar());
            answer();
        });
        return;
    }
    say ("audition", auditionVar());
    answer();
}

void Authoring::addSnapshots (const String& id, const String& lease, const var& body, Then then)
{
    if (! own (id, lease, then)) return;
    if (draft->state != "ready") { then (error ("AUDIO_UNAVAILABLE", "The draft's rig is not ready.")); return; }
    runOp ("addSnapshots", body, true, {}, std::move (then));
}

void Authoring::catalog (const String& id, const var& filter, Then then)
{
    if (id.isEmpty())
    {
        var out = newObject(); obj (out).setProperty ("ok", true);
        obj (out).setProperty ("result", ses.authoringCatalog (! filter.hasProperty ("values") || (bool) filter.getProperty ("values", true), filter));
        then (out);
        return;
    }
    if (draft == nullptr || draft->id != id) { then (error ("INVALID_TARGET", "No draft " + id + " is open.")); return; }
    if (draft->state != "ready") { then (error ("AUDIO_UNAVAILABLE", "The draft's rig is not ready.")); return; }
    rig.draftAsk ("getCatalog", filter.isObject() ? filter : newObject(), std::move (then));
}

void Authoring::exportDraft (const String& id, const String& lease, const var& body, Then then)
{
    if (! own (id, lease, then)) return;
    if (draft->state != "ready") { then (error ("AUDIO_UNAVAILABLE", "The draft's rig is not ready.")); return; }
    var roots = body.getProperty ("roots", var());
    if (! roots.isArray()) { juce::Array<var> r; var m = newObject(); obj (m).setProperty ("kind", "module"); obj (m).setProperty ("id", "@chassis"); r.add (m); roots = var (r); }
    rig.draftAsk ("export", args1 ("roots", roots), std::move (then));
}

var Authoring::operation (const String& requestId) const
{
    for (auto& r : results) if (r.first == requestId) return r.second;
    return {};
}

void Authoring::remember (const String& requestId, const var& result)
{
    if (requestId.isEmpty()) return;
    results.push_back ({ requestId, result });
    if (results.size() > 64) results.erase (results.begin());
}

// what a draft's saves came to, kept with the draft: the instrument gone and back and the draft recovered, a save asked
// again by its id is answered as it was and nothing is made twice
void Authoring::keepSaves()
{
    if (draft == nullptr) return;
    var all = newObject();
    for (auto& r : results) if (r.second.getProperty ("draftId", "").toString() == draft->id) obj (all).setProperty (juce::Identifier (r.first), r.second);
    fileOf (draft->id, "saves.json").replaceWithText (juce::JSON::toString (all, true));
}

// The draft into the library: its sound as a new snapshot, its module as a new module or in place of the one it was opened
// from, a fader's macro kept by itself. Made into an exchange file by the draft's rig and taken in by the library as any
// file is: planned whole first, and nothing changed if anything is refused.
void Authoring::save (const String& id, const String& lease, const var& body, Then then)
{
    if (! own (id, lease, then)) return;
    auto& d = *draft;
    const String requestId = body.getProperty ("requestId", "").toString();
    if (const var was = operation (requestId); was.isObject()) { var out = was.clone(); obj (out).setProperty ("repeated", true); then (out); return; }
    if (d.state != "ready") { then (error ("AUDIO_UNAVAILABLE", "The draft's rig is not ready: nothing was saved. The draft is kept.")); return; }
    if (d.learning) { then (error ("BUSY", "A macro is being taught. Capture or cancel it, then save.")); return; }
    const var snapWant = body.getProperty ("snapshot", var());
    const var modWant = body.getProperty ("module", var());
    const bool wantModule = modWant.isObject() || (modWant.isBool() && (bool) modWant);
    const bool wantSnap = snapWant.isObject() || (snapWant.isBool() && (bool) snapWant);
    juce::Array<var> keep;
    if (auto* k = body.getProperty ("keepMacros", var()).getArray()) keep = *k;
    if (! wantSnap && ! wantModule && keep.isEmpty()) { then (error ("INVALID_TARGET", "Nothing to save: ask for a \"snapshot\", a \"module\" or \"keepMacros\".")); return; }
    auto w = juce::WeakReference<Authoring> (this);

    const var perfWant = body.getProperty ("performance", var());
    auto withBundle = [w, id, requestId, wantModule, modWant, keep, perfWant, then] (const String& snapUid, const var& exported)
    {
        if (w == nullptr || w->draft == nullptr || w->draft->id != id) { then (error ("BUSY", "The draft was closed.")); return; }
        if (! okOf (exported)) { then (exported); return; }
        auto& ses = w->ses;
        var bundle = exported.getProperty ("result", var()).clone();
        var native = bundle.getProperty ("native", var());
        var options = newObject();
        String moduleId;
        juce::Array<var> macroIds;
        auto* mods = native.getProperty ("modules", var()).getArray();
        if (mods != nullptr && mods->size() > 0)
        {
            var& m = mods->getReference (0);
            // a fader's macro kept by itself, as the panel's KEEP keeps one: the knob as it stands, without its bank
            for (auto& kv : keep)
            {
                const int f = (int) (kv.isObject() ? kv.getProperty ("fader", 0) : kv) - 1;
                if (f < 0 || f >= Session::kMacroKnobs) { then (error ("INVALID_TARGET", "\"keepMacros\" names faders 1 to 4.")); return; }
                var knob = m.getProperty ("knobs", var())[f].clone();
                if (auto* ko = knob.getDynamicObject()) { ko->removeProperty ("bank"); ko->removeProperty ("from"); if (kv.isObject() && kv.hasProperty ("name")) ko->setProperty ("name", kv.getProperty ("name", "").toString().trim().toUpperCase().substring (0, 24)); }
                if (! knob.getProperty ("links", var()).isArray() && ! knob.getProperty ("cfg", var()).isArray()) { then (error ("INVALID_TARGET", "Fader " + String (f + 1) + " has no macro to keep.")); return; }
                var kk = newObject();
                const String kid = "knob" + secretHex (7);
                obj (kk).setProperty ("id", kid); obj (kk).setProperty ("kind", "macro"); obj (kk).setProperty ("rev", 1); obj (kk).setProperty ("knob", knob);
                if (auto* ka = native.getProperty ("keptKnobs", var()).getArray()) ka->add (kk);
                else { juce::Array<var> one; one.add (kk); obj (native).setProperty ("keptKnobs", one); }
                macroIds.add (kid);
            }
            if (! wantModule) mods->clear();
            else
            {
                // the draft's module under its own id: new to the library, or in place of the one the library has, which must
                // be at the revision the draft last knew (someone else's change since is not written over)
                moduleId = m.getProperty ("id", "").toString();
                if (modWant.isObject() && modWant.hasProperty ("name")) obj (m).setProperty ("name", modWant.getProperty ("name", "").toString().trim().toUpperCase().substring (0, 24));
                if (ses.exchangeThing ("module", moduleId).isObject())
                {
                    obj (options).setProperty ("onConflict", "replace");
                    var ex = newObject();
                    obj (ex).setProperty (juce::Identifier (moduleId), w->draft->moduleRev);
                    obj (options).setProperty ("expected", ex);
                }
            }
        }
        else if (wantModule || ! keep.isEmpty()) { then (error ("INVALID_TARGET", "The draft's rig gave no module.")); return; }
        // a performance descriptor: where a set begins with this module (kept and carried; nothing applies it to the set)
        String perfId;
        if (perfWant.isObject())
        {
            if (moduleId.isEmpty()) { then (error ("INVALID_TARGET", "A performance names the module it is saved with: ask for \"module\" too.")); return; }
            perfId = perfWant.getProperty ("id", "").toString().trim();
            if (perfId.isEmpty()) perfId = "perf-" + secretHex (6);
            var p = newObject();
            obj (p).setProperty ("id", perfId); obj (p).setProperty ("name", perfWant.getProperty ("name", "").toString().trim().toUpperCase().substring (0, 32)); obj (p).setProperty ("rev", 1);
            obj (p).setProperty ("moduleId", moduleId);
            obj (p).setProperty ("initialSnapshotUid", snapUid.isNotEmpty() ? snapUid : w->draft->sourceUid);
            if (perfWant.getProperty ("context", var()).isObject()) obj (p).setProperty ("context", perfWant.getProperty ("context", var()));
            if (perfWant.getProperty ("ext", var()).isObject()) obj (p).setProperty ("ext", perfWant.getProperty ("ext", var()));
            juce::Array<var> ps; ps.add (p);
            obj (bundle).setProperty ("performances", ps);
            // (its first snapshot goes with it: the source's, if no new one was asked for, is in the library already)
            if (const var mine = ses.exchangeThing ("performance", perfId); mine.isObject())
            {
                obj (options).setProperty ("onConflict", "replace");
                var ex = options.getProperty ("expected", var()).isObject() ? options.getProperty ("expected", var()) : newObject();
                obj (ex).setProperty (juce::Identifier (perfId), (int) mine.getProperty ("rev", 1));
                obj (options).setProperty ("expected", ex);
            }
        }
        const var result = ses.exchangeImport (bundle, juce::File(), options);
        var out = newObject();
        const bool applied = (bool) result.getProperty ("applied", false);
        obj (out).setProperty ("ok", applied);
        obj (out).setProperty ("applied", applied);
        obj (out).setProperty ("persisted", (bool) result.getProperty ("persisted", false));
        if (applied)
        {
            var saved = newObject();
            if (snapUid.isNotEmpty()) obj (saved).setProperty ("snapshotUid", snapUid);
            if (moduleId.isNotEmpty())
            {
                obj (saved).setProperty ("moduleId", moduleId);
                w->draft->moduleRev = (int) ses.exchangeThing ("module", moduleId).getProperty ("rev", 1);
                obj (saved).setProperty ("moduleRev", w->draft->moduleRev);
                if (modWant.isObject() && modWant.hasProperty ("name")) w->draft->moduleName = modWant.getProperty ("name", "").toString().trim().toUpperCase().substring (0, 24);
            }
            if (! macroIds.isEmpty()) obj (saved).setProperty ("macroIds", macroIds);
            if (perfId.isNotEmpty()) obj (saved).setProperty ("performanceId", perfId);
            obj (out).setProperty ("saved", saved);
            if (! (bool) result.getProperty ("persisted", false))
                obj (out).setProperty ("warning", "It is in the library as the instrument runs, and the session file could not be written yet. The instrument tries again as it does for any save.");
        }
        else
        {
            // (the first thing refused is the error; all of them are in the plan)
            var first = result.getProperty ("errors", var())[0];
            var e = first.isObject() ? first.clone() : newObject();
            if (! e.hasProperty ("code")) { obj (e).setProperty ("code", "INVALID_TARGET"); obj (e).setProperty ("message", "The library did not take it."); }
            obj (e).setProperty ("recoverable", true);
            obj (out).setProperty ("error", e);
        }
        obj (out).setProperty ("plan", result);
        obj (out).setProperty ("draftId", id);
        w->remember (requestId, out);
        if (applied && requestId.isNotEmpty()) w->keepSaves();
        if (applied) { var more = newObject(); obj (more).setProperty ("saved", out.getProperty ("saved", var())); w->say ("library.changed", more); }
        then (out);
    };
    auto doExport = [w, id, wantSnap, withBundle, then] (const String& snapUid)
    {
        if (w == nullptr || w->draft == nullptr || w->draft->id != id) { then (error ("BUSY", "The draft was closed.")); return; }
        juce::Array<var> roots;
        { var m = newObject(); obj (m).setProperty ("kind", "module"); obj (m).setProperty ("id", "@chassis"); roots.add (m); }
        if (snapUid.isNotEmpty()) { var s = newObject(); obj (s).setProperty ("kind", "snapshot"); obj (s).setProperty ("id", snapUid); roots.add (s); }
        w->rig.draftAsk ("export", args1 ("roots", var (roots)), [withBundle, snapUid] (const var& a) { withBundle (snapUid, a); });
    };
    if (wantSnap)
    {
        var a = newObject();
        if (snapWant.isObject() && snapWant.hasProperty ("name")) obj (a).setProperty ("name", snapWant.getProperty ("name", ""));
        if (snapWant.isObject() && snapWant.hasProperty ("asHeard")) obj (a).setProperty ("asHeard", snapWant.getProperty ("asHeard", false));
        runOp ("capture", a, true, {}, [doExport, then] (const var& c)
        {
            if (! okOf (c)) { then (c); return; }
            doExport (c.getProperty ("result", var()).getProperty ("uid", "").toString());
        });
    }
    else doExport ({});
}

void Authoring::close (const String& id, const String& lease, bool keep, Then then)
{
    if (! own (id, lease, then)) return;
    writeCommands();
    stopSound();
    rig.draftClose();
    engine.setAuditionMain (false);
    const auto dir = fileOf (draft->id, "draft.json").getParentDirectory();
    if (! keep && dir.isAChildOf (draftsDir)) dir.deleteRecursively();
    var more = newObject(); obj (more).setProperty ("closed", true); obj (more).setProperty ("kept", keep);
    say ("draft.state", more);
    draft = nullptr;
    var out = newObject(); obj (out).setProperty ("ok", true); obj (out).setProperty ("kept", keep);
    then (out);
}

// a draft whose owner has gone quiet, taken by another caller: its lease is a new one, and the old one's late asks are refused
void Authoring::takeover (const String& id, const String& client, Then then)
{
    if (draft == nullptr || draft->id != id) { then (error ("INVALID_TARGET", "No draft " + id + " is open.")); return; }
    auto& d = *draft;
    const auto quiet = juce::Time::getMillisecondCounter() - d.seenAt;
    if (d.owner != client && quiet < 10000)
    {
        var det = newObject(); obj (det).setProperty ("retryAfterMs", (int) (10000 - quiet));
        then (error ("BUSY", "The draft's owner is at work on it. One writer at a time: it can be taken over once the owner has been quiet for ten seconds.", det));
        return;
    }
    d.owner = client; d.lease = secretHex (12); d.seenAt = juce::Time::getMillisecondCounter();
    d.gestures.clear();
    var more = newObject(); obj (more).setProperty ("takenOver", true);
    say ("draft.state", more);
    var out = newObject(); obj (out).setProperty ("ok", true);
    var info = draftInfo(); obj (info).setProperty ("lease", d.lease);
    obj (out).setProperty ("result", info);
    then (out);
}

void Authoring::rigChanged() {}

void Authoring::timerCallback()
{
    if (draft == nullptr) return;
    auto& d = *draft;
    const auto now = juce::Time::getMillisecondCounter();
    // the rig is back: the draft is given to it again, with everything asked of it since it began
    // (or it was stopped, for cues, while a draft had it: started again for the draft)
    if (d.state == "suspended" && ! d.replaying && (rig.up() || rig.idle())) begin (true, nullptr);
    if (d.state == "preparing" && rig.leftOff()) { d.state = "suspended"; d.reason = "The second rig could not be started (" + rig.says().toLowerCase() + ")."; say ("draft.state"); }
    // its owner has gone (the page shut, the program ended): it stops sounding. It is kept.
    if (d.playing && now - d.seenAt > 20000)
    {
        stopSound();
        engine.setAuditionMain (false);
        var more = auditionVar(); obj (more).setProperty ("stoppedBecause", "The draft's owner has not been heard from for twenty seconds.");
        say ("audition", more);
    }
    if (d.fileStale && now - d.staleAt > 2000) writeCommands();
    static int tick = 0;
    if (d.playing && (++tick & 1) == 0) say ("audition", auditionVar());       // (twice a second while it plays: how it is going)
}

// ================================================================================================ THE DOOR
namespace
{
struct Pending : public juce::ReferenceCountedObject
{
    juce::WaitableEvent done;
    Bridge::Reply reply;
    std::atomic<bool> given { false };
};

String statusText (int s)
{
    switch (s)
    {
        case 200: return "OK"; case 400: return "Bad Request"; case 401: return "Unauthorized"; case 403: return "Forbidden"; case 404: return "Not Found";
        case 405: return "Method Not Allowed"; case 409: return "Conflict"; case 411: return "Length Required"; case 413: return "Payload Too Large";
        case 422: return "Unprocessable Content"; case 429: return "Too Many Requests"; case 500: return "Internal Server Error"; case 503: return "Service Unavailable"; case 504: return "Gateway Timeout";
        default: return "OK";
    }
}

int statusFor (const String& code)
{
    if (code == "INVALID_TARGET" || code == "UNSUPPORTED_VERSION" || code == "UNSUPPORTED_CAPABILITY") return 400;
    if (code == "UNAUTHORIZED") return 401;
    if (code == "FORBIDDEN" || code == "LEASE_EXPIRED") return 403;
    if (code == "NOT_FOUND") return 404;
    if (code == "TARGET_CONTEXT_CHANGED" || code == "IDENTITY_CONFLICT" || code == "REVISION_CONFLICT" || code == "BUSY") return 409;
    if (code == "NOT_LEARNABLE" || code == "MISSING_DEPENDENCY" || code == "MISSING_ASSET") return 422;
    if (code == "QUEUE_FULL") return 429;
    if (code == "AUDIO_UNAVAILABLE") return 503;
    if (code == "PERSISTENCE_FAILED") return 500;
    return 400;
}

const char* typeOf (const String& name)
{
    if (name.endsWith (".html")) return "text/html; charset=utf-8";
    if (name.endsWith (".js") || name.endsWith (".mjs")) return "text/javascript; charset=utf-8";
    if (name.endsWith (".css")) return "text/css; charset=utf-8";
    if (name.endsWith (".json")) return "application/json";
    if (name.endsWith (".svg")) return "image/svg+xml";
    if (name.endsWith (".png")) return "image/png";
    if (name.endsWith (".woff2")) return "font/woff2";
    if (name.endsWith (".ts")) return "text/plain; charset=utf-8";
    if (name.endsWith (".md") || name.endsWith (".txt")) return "text/plain; charset=utf-8";
    return "application/octet-stream";
}
}

Bridge::Reply Bridge::json (const var& v, int status)
{
    Reply r;
    if (status == 0)
    {
        status = 200;
        if (v.isObject() && v.hasProperty ("ok") && ! (bool) v.getProperty ("ok", true)) status = statusFor (v.getProperty ("error", var()).getProperty ("code", "").toString());
    }
    r.status = status;
    const String text = juce::JSON::toString (v, true);
    r.body.append (text.toRawUTF8(), text.getNumBytesAsUTF8());
    return r;
}

Bridge::Reply Bridge::refuse (int status, const char* code, const String& message)
{
    return json (Authoring::error (code, message), status);
}

// ---- a connection: one caller, one ask after another
class Bridge::Conn : public juce::Thread
{
public:
    Conn (Bridge& b, juce::StreamingSocket* s) : juce::Thread ("SF-000 bridge"), bridge (b), socket (s) {}
    ~Conn() override { signalThreadShouldExit(); if (socket != nullptr) socket->close(); wake.signal(); stopThread (4000); }

    void push (const String& line)
    {
        const juce::ScopedLock sl (queueLock);
        if (! streaming) return;
        if (queue.size() >= 256) { queue.clear(); overflowed = true; }      // (a listener too slow to keep up is told to read again: nothing waits on it)
        queue.add (line);
        wake.signal();
    }
    bool finished() const { return ended.load(); }
    String client;
    std::atomic<bool> streaming { false };

private:
    bool readAll (juce::MemoryBlock& into, int bytes)
    {
        into.setSize ((size_t) bytes);
        int got = 0;
        while (got < bytes && ! threadShouldExit())
        {
            if (socket->waitUntilReady (true, 500) <= 0) { if (++idle > 60) return false; continue; }
            const int n = socket->read (juce::addBytesToPointer (into.getData(), got), bytes - got, false);
            if (n <= 0) return false;
            got += n; idle = 0;
        }
        return got == bytes;
    }

    bool writeAll (const void* data, int bytes)
    {
        int sent = 0;
        while (sent < bytes && ! threadShouldExit())
        {
            if (socket->waitUntilReady (false, 500) <= 0) { if (++idle > 30) return false; continue; }
            const int n = socket->write (juce::addBytesToPointer (data, sent), bytes - sent);
            if (n < 0) return false;
            sent += n; idle = 0;
        }
        return sent == bytes;
    }

    bool readRequest (Request& rq, int& refuseWith)
    {
        // the head: up to the empty line, a byte at a time past what is in hand (it is short)
        String head;
        {
            juce::MemoryOutputStream mo;
            char c = 0; int state = 0, waited = 0;
            while (! threadShouldExit())
            {
                const int ready = socket->waitUntilReady (true, 500);
                if (ready < 0) return false;
                if (ready == 0) { if (++waited > 120) return false; continue; }       // (a minute with nothing asked: the connection is let go)
                const int n = socket->read (&c, 1, false);
                if (n <= 0) return false;
                mo.writeByte (c);
                state = (c == '\r' && (state == 0 || state == 2)) ? state + 1 : (c == '\n' && (state == 1 || state == 3)) ? state + 1 : 0;
                if (state == 4) break;
                if (mo.getDataSize() > 16384) { refuseWith = 400; return true; }
            }
            if (threadShouldExit()) return false;
            head = mo.toUTF8();
        }
        juce::StringArray lines; lines.addLines (head);
        const auto first = juce::StringArray::fromTokens (lines[0], " ", "");
        if (first.size() < 3) { refuseWith = 400; return true; }
        rq.method = first[0].toUpperCase();
        const String target = first[1];
        rq.path = juce::URL::removeEscapeChars (target.upToFirstOccurrenceOf ("?", false, false));
        rq.query = target.fromFirstOccurrenceOf ("?", false, false);
        for (int i = 1; i < lines.size(); ++i)
        {
            const String l = lines[i];
            if (l.isEmpty()) break;
            rq.headers.set (l.upToFirstOccurrenceOf (":", false, false).trim().toLowerCase(), l.fromFirstOccurrenceOf (":", false, false).trim());
        }
        if (rq.headers["transfer-encoding"].isNotEmpty()) { refuseWith = 411; return true; }
        const auto length = rq.headers["content-length"].getLargeIntValue();
        if (length < 0 || length > 64 * 1024 * 1024) { refuseWith = 413; return true; }
        if (length > 0 && ! readAll (rq.body, (int) length)) return false;
        return true;
    }

    bool send (const Reply& r, bool keepAlive)
    {
        String h;
        h << "HTTP/1.1 " << r.status << " " << statusText (r.status) << "\r\n"
          << "Content-Type: " << r.type << "\r\n"
          << "Cache-Control: no-store\r\n"
          << "X-Content-Type-Options: nosniff\r\n"
          << "X-Frame-Options: DENY\r\n"
          << "Referrer-Policy: no-referrer\r\n"
          << "Cross-Origin-Resource-Policy: same-origin\r\n"
          << "Content-Security-Policy: default-src 'self'; connect-src 'self'; img-src 'self' data:; frame-ancestors 'none'; base-uri 'none'; form-action 'none'\r\n";
        if (r.events) h << "Connection: close\r\n\r\n";
        else h << "Content-Length: " << (juce::int64) r.body.getSize() << "\r\n" << (keepAlive ? "Connection: keep-alive\r\n\r\n" : "Connection: close\r\n\r\n");
        if (! writeAll (h.toRawUTF8(), (int) h.getNumBytesAsUTF8())) return false;
        if (! r.events && r.body.getSize() > 0) return writeAll (r.body.getData(), (int) r.body.getSize());
        return true;
    }

    void run() override
    {
        while (! threadShouldExit())
        {
            Request rq; int refuseWith = 0;
            if (! readRequest (rq, refuseWith)) break;
            if (refuseWith != 0) { send (refuse (refuseWith, "INVALID_TARGET", refuseWith == 413 ? "The request is too large." : refuseWith == 411 ? "A request's body is sent with its Content-Length." : "Not a request this service reads."), false); break; }
            Reply r = bridge.handle (rq, *this);
            if (r.events)
            {
                // the events: a line each, for as long as the caller listens
                client = r.client;
                { const juce::ScopedLock sl (queueLock); streaming = true; }
                if (! send (r, false)) break;
                {
                    var hello = newObject();
                    obj (hello).setProperty ("type", "hello"); obj (hello).setProperty ("serverEpoch", bridge.host->serverEpoch); obj (hello).setProperty ("seq", (juce::int64) bridge.eventSeq.load());
                    const String l = juce::JSON::toString (hello, true) + "\n";
                    if (! writeAll (l.toRawUTF8(), (int) l.getNumBytesAsUTF8())) break;
                }
                juce::uint32 saidAt = juce::Time::getMillisecondCounter();
                while (! threadShouldExit())
                {
                    wake.wait (500);
                    juce::StringArray lines; bool over = false;
                    { const juce::ScopedLock sl (queueLock); lines.swapWith (queue); over = overflowed; overflowed = false; }
                    String out;
                    if (over) out << "{\"type\": \"resync\", \"why\": \"Events were missed: read the state again.\"}\n";
                    for (auto& l : lines) out << l << "\n";
                    const auto now = juce::Time::getMillisecondCounter();
                    if (out.isEmpty() && now - saidAt > 2000) out << "{\"type\": \"ping\"}\n";
                    if (out.isNotEmpty())
                    {
                        saidAt = now;
                        if (! writeAll (out.toRawUTF8(), (int) out.getNumBytesAsUTF8())) break;
                        // (while its events are open, a caller is there)
                        juce::MessageManager::callAsync ([w = juce::WeakReference<Bridge> (&bridge), c = client] { if (w != nullptr) w->host->seen (c); });
                    }
                    // (the caller hung up: reading says so)
                    if (socket->waitUntilReady (true, 0) > 0) { char c; if (socket->read (&c, 1, false) <= 0) break; }
                }
                break;
            }
            const bool keep = ! rq.headers["connection"].equalsIgnoreCase ("close");
            if (! send (r, keep) || ! keep) break;
        }
        { const juce::ScopedLock sl (queueLock); streaming = false; }
        socket->close();
        ended = true;
    }

    Bridge& bridge;
    std::unique_ptr<juce::StreamingSocket> socket;
    juce::CriticalSection queueLock;
    juce::StringArray queue;
    bool overflowed = false;
    juce::WaitableEvent wake;
    std::atomic<bool> ended { false };
    int idle = 0;
};

class Bridge::Listener : public juce::Thread
{
public:
    Listener (Bridge& b) : juce::Thread ("SF-000 bridge listener"), bridge (b) {}
    ~Listener() override { signalThreadShouldExit(); socket.close(); stopThread (4000); }
    bool listen (int port) { return socket.createListener (port, "127.0.0.1"); }
    int boundPort() const { return socket.getBoundPort(); }
    void run() override
    {
        while (! threadShouldExit())
        {
            std::unique_ptr<juce::StreamingSocket> s (socket.waitForNextConnection());
            if (s == nullptr) { if (threadShouldExit()) break; juce::Thread::sleep (20); continue; }
            const juce::ScopedLock sl (bridge.lock);
            for (int i = bridge.conns.size(); --i >= 0;) if (bridge.conns.getUnchecked (i)->finished()) bridge.conns.remove (i);
            if (bridge.conns.size() >= 24) { s->close(); continue; }           // (more callers than a few tools make: turned away)
            auto* c = bridge.conns.add (new Conn (bridge, s.release()));
            c->startThread();
        }
    }
private:
    Bridge& bridge;
    juce::StreamingSocket socket;
};

Bridge::Bridge (Engine& e, Session& s, CueRig& r, const juce::File& dir, int preferredPort)
    : engine (e), ses (s), rig (r), runtimeDir (dir)
{
    host = std::make_unique<Authoring> (e, s, r, dir.getChildFile ("drafts"));
    host->onEvent = [this] (const var& ev) { broadcast (ev); };
    nativeSecret = secretHex (24);
    listener = std::make_unique<Listener> (*this);
    bool bound = false;
    if (preferredPort > 0) for (int p = preferredPort; p < preferredPort + 10 && ! bound; ++p) bound = listener->listen (p);
    if (! bound) bound = listener->listen (0);
    if (! bound) { listener = nullptr; return; }
    port = listener->boundPort();
    listener->startThread();
    // where it is, and the secret a program run by this user lets itself in with: a file only this user can read
    runtimeDir.createDirectory();
    var info = newObject();
    obj (info).setProperty ("port", port); obj (info).setProperty ("url", url());
    obj (info).setProperty ("serverEpoch", host->serverEpoch); obj (info).setProperty ("build", kBuildNumber); obj (info).setProperty ("apiVersion", Authoring::kApiVersion);
    obj (info).setProperty ("nativeSecret", nativeSecret);
   #if ! JUCE_WINDOWS
    obj (info).setProperty ("pid", (int) ::getpid());
    const auto f = runtimeDir.getChildFile ("bridge.json");
    f.deleteFile();
    if (const int fd = ::open (f.getFullPathName().toRawUTF8(), O_WRONLY | O_CREAT | O_EXCL, 0600); fd >= 0)
    {
        const String text = juce::JSON::toString (info);
        const auto wrote = ::write (fd, text.toRawUTF8(), text.getNumBytesAsUTF8());
        juce::ignoreUnused (wrote);
        ::close (fd);
    }
   #else
    runtimeDir.getChildFile ("bridge.json").replaceWithText (juce::JSON::toString (info));
   #endif
}

Bridge::~Bridge()
{
    listener = nullptr;
    {
        // (their threads are ended with none of this held: one of them may be waiting for it)
        juce::OwnedArray<Conn> going;
        { const juce::ScopedLock sl (lock); going.swapWith (conns); }
        going.clear();
    }
    runtimeDir.getChildFile ("bridge.json").deleteFile();
    host = nullptr;
}

String Bridge::issueLaunchSecret()
{
    const String s = secretHex (16);
    const juce::ScopedLock sl (lock);
    const auto now = juce::Time::getMillisecondCounter();
    for (auto it = launchSecrets.begin(); it != launchSecrets.end();) it = now - it->second > 60000 ? launchSecrets.erase (it) : std::next (it);
    if (launchSecrets.size() > 32) launchSecrets.clear();
    launchSecrets[s] = now;
    return s;
}

String Bridge::launchUrl()
{
    return up() ? url() + "#k=" + issueLaunchSecret() : String();
}

bool Bridge::openInBrowser()
{
    return up() && juce::URL (launchUrl()).launchInDefaultBrowser();
}

String Bridge::says() const
{
    if (! up()) return "THE BRIDGE FOR TOOLS IS NOT UP: NO PORT ON THIS COMPUTER COULD BE OPENED";
    String s = "TOOLS REACH THE INSTRUMENT AT 127.0.0.1:" + String (port) + ", FROM THIS COMPUTER ONLY";
    if (const var d = host->draftInfo(); d.isObject()) s << ". A DRAFT IS OPEN ON " << d.getProperty ("source", var()).getProperty ("name", "").toString();
    return s;
}

void Bridge::broadcast (const var& event)
{
    var e = event;
    if (auto* o = e.getDynamicObject()) o->setProperty ("seq", (juce::int64) ++eventSeq);
    const String line = juce::JSON::toString (e, true);
    const juce::ScopedLock sl (lock);
    for (auto* c : conns) if (c->streaming.load()) c->push (line);
}

// who is asking: the host it asked for and where a page that asks is from are this service's own, and it holds a token
String Bridge::authorised (const Request& rq, Reply& refusal)
{
    const String auth = rq.headers["authorization"];
    if (! auth.startsWithIgnoreCase ("Bearer ")) { refusal = refuse (401, "UNAUTHORIZED", "A token is needed: POST /api/v1/pair with a launch secret, then send Authorization: Bearer <token>."); return {}; }
    const String token = auth.substring (7).trim();
    const juce::ScopedLock sl (lock);
    const auto now = juce::Time::getMillisecondCounter();
    for (auto it = tokens.begin(); it != tokens.end();) it = now - it->second.seenAt > 12u * 3600u * 1000u ? tokens.erase (it) : std::next (it);
    for (auto& t : tokens)
        if (sameSecret (t.first, token))
        {
            t.second.seenAt = now;
            // a page's asks that change something say where the page is from; a program's have no Origin, and its token is a program's
            if (t.second.kind == "browser" && rq.method != "GET" && rq.headers["origin"].isEmpty()) { refusal = refuse (403, "FORBIDDEN", "A page's request says where it is from (Origin)."); return {}; }
            return "c" + juce::SHA256 (t.first.toUTF8()).toHexString().substring (0, 10);
        }
    refusal = refuse (401, "UNAUTHORIZED", "This token is not one this run of the instrument gave. Pair again.");
    return {};
}

// the pages of the reference tool (built in), and the tools put in the instrument's own folder
Bridge::Reply Bridge::staticFile (const String& pathIn) const
{
    String path = pathIn;
    if (path == "/") path = "/index.html";
    if (path.contains ("..") || path.containsChar ('\\') || path.contains ("//")) return refuse (404, "NOT_FOUND", "No such page.");
    Reply r;
    if (path.startsWith ("/tools/"))
    {
        // /tools/<id>/...: a folder a person put there, with a manifest that says it is a tool (sf000-tool.json)
        const auto root = runtimeDir.getChildFile ("tools");
        const String rest = path.substring (7);
        const String id = rest.upToFirstOccurrenceOf ("/", false, false);
        String inner = rest.fromFirstOccurrenceOf ("/", false, false);
        if (inner.isEmpty()) inner = "index.html";
        const auto tool = root.getChildFile (juce::File::createLegalFileName (id));
        if (id.isEmpty() || ! tool.getChildFile ("sf000-tool.json").existsAsFile()) return refuse (404, "NOT_FOUND", "No such tool.");
        const auto f = tool.getChildFile (inner);
        // (the file itself, where it really is, inside the tool's folder: a link out of it is not followed)
        const auto real = f.getLinkedTarget();
        if (! f.existsAsFile() || ! real.isAChildOf (tool.getLinkedTarget()) || f.getSize() > 32 * 1024 * 1024) return refuse (404, "NOT_FOUND", "No such page.");
        f.loadFileAsData (r.body);
        r.type = typeOf (f.getFileName());
        return r;
    }
    struct Built { const char* path; const char* data; int size; };
    static const Built built[] =
    {
        { "/index.html",        BinaryData::index_html,     BinaryData::index_htmlSize },
        { "/app.js",            BinaryData::app_js,         BinaryData::app_jsSize },
        { "/app.css",           BinaryData::app_css,        BinaryData::app_cssSize },
        { "/sdk/sf000.js",      BinaryData::sf000_js,       BinaryData::sf000_jsSize },
        { "/sdk/sf000.d.ts",    BinaryData::sf000_d_ts,     BinaryData::sf000_d_tsSize }
    };
    for (auto& b : built)
        if (path == b.path) { r.body.append (b.data, (size_t) b.size); r.type = typeOf (path); return r; }
    return refuse (404, "NOT_FOUND", "No such page.");
}

Bridge::Reply Bridge::handle (const Request& rq, Conn& conn)
{
    juce::ignoreUnused (conn);
    // ---- the host asked for is this service, by its own address: a name that only resolves here is not let in
    const String hostWanted = rq.headers["host"];
    const String p = String (port);
    if (hostWanted != "127.0.0.1:" + p && hostWanted != "localhost:" + p) return refuse (403, "FORBIDDEN", "This service answers to 127.0.0.1:" + p + " only.");
    // ---- a page that asks is one of this service's own pages
    const String origin = rq.headers["origin"];
    if (origin.isNotEmpty() && origin != "http://127.0.0.1:" + p && origin != "http://localhost:" + p) return refuse (403, "FORBIDDEN", "Pages from elsewhere are not let in.");
    if (rq.method != "GET" && rq.method != "POST" && rq.method != "DELETE") return refuse (405, "INVALID_TARGET", "GET, POST and DELETE are what this service takes.");

    if (! rq.path.startsWith ("/api/"))
    {
        if (rq.method != "GET") return refuse (405, "INVALID_TARGET", "Pages are read with GET.");
        return staticFile (rq.path);
    }
    if (! rq.path.startsWith ("/api/v1/")) return refuse (404, "UNSUPPORTED_VERSION", "This service speaks /api/v1.");
    const String route = rq.path.substring (8);

    // ---- before a token: what this is, and the exchange of a secret for a token
    if (route == "info" && rq.method == "GET")
    {
        var o = newObject();
        obj (o).setProperty ("app", "SF-000"); obj (o).setProperty ("build", kBuildNumber); obj (o).setProperty ("apiVersion", Authoring::kApiVersion);
        obj (o).setProperty ("serverEpoch", host->serverEpoch);
        obj (o).setProperty ("pair", "POST /api/v1/pair { \"secret\": ... }");
        return json (o);
    }
    if (route == "pair" && rq.method == "POST")
    {
        const var body = juce::JSON::parse (rq.body.toString());
        const String secret = body.getProperty ("secret", "").toString();
        String kind;
        {
            const juce::ScopedLock sl (lock);
            const auto now = juce::Time::getMillisecondCounter();
            for (auto it = launchSecrets.begin(); it != launchSecrets.end(); ++it)
                if (sameSecret (it->first, secret)) { if (now - it->second <= 60000) kind = "browser"; launchSecrets.erase (it); break; }      // (good once)
            if (kind.isEmpty() && origin.isEmpty() && sameSecret (nativeSecret, secret)) kind = "native";
            if (kind.isEmpty()) return refuse (401, "UNAUTHORIZED", "That secret is not one this instrument gave, or it has been used, or a minute has passed. Open the tool from the instrument again.");
            if (tokens.size() >= 32) { auto oldest = tokens.begin(); for (auto it = tokens.begin(); it != tokens.end(); ++it) if (it->second.seenAt < oldest->second.seenAt) oldest = it; tokens.erase (oldest); }
            const String token = secretHex (24);
            tokens[token] = { kind, now, now };
            var o = newObject();
            obj (o).setProperty ("ok", true); obj (o).setProperty ("token", token); obj (o).setProperty ("kind", kind);
            obj (o).setProperty ("serverEpoch", host->serverEpoch); obj (o).setProperty ("apiVersion", Authoring::kApiVersion);
            return json (o);
        }
    }
    Reply refusal;
    const String client = authorised (rq, refusal);
    if (client.isEmpty()) return refusal;

    if (route == "launch" && rq.method == "POST")
    {
        // a program of this user's (one that read bridge.json) asks for a page to be let in: the page's own secret, good once
        if (! rq.headers["origin"].isEmpty()) return refuse (403, "FORBIDDEN", "A page does not let another page in.");
        var o = newObject(); obj (o).setProperty ("ok", true); obj (o).setProperty ("url", launchUrl());
        return json (o);
    }
    if (route == "events" && rq.method == "GET")
    {
        Reply r; r.events = true; r.type = "application/x-ndjson"; r.client = client;
        return r;
    }
    // ---- everything else is the message thread's: asked there, and its answer waited for here
    juce::ReferenceCountedObjectPtr<Pending> pending (new Pending());
    const Request copy = rq;
    juce::MessageManager::callAsync ([w = juce::WeakReference<Bridge> (this), pending, copy, route, client]
    {
        if (w == nullptr) return;
        w->host->seen (client);
        w->api (copy, route, client, [pending] (Reply r)
        {
            if (pending->given.exchange (true)) return;
            pending->reply = std::move (r);
            pending->done.signal();
        });
    });
    const bool slow = route.startsWith ("library/import") || route.endsWith ("/save") || route == "drafts";
    const auto t0 = juce::Time::getMillisecondCounter();
    const juce::uint32 patience = slow ? 60000u : 15000u;
    while (! pending->done.wait (50))
    {
        if (juce::Thread::currentThreadShouldExit()) return refuse (503, "AUDIO_UNAVAILABLE", "The instrument is closing.");
        if (juce::Time::getMillisecondCounter() - t0 > patience)
        {
            if (pending->given.exchange (true)) { pending->done.wait (1000); break; }
            return refuse (504, "BUSY", "The instrument did not answer in time. What was asked may still be done: read the state again before asking again.");
        }
    }
    return std::move (pending->reply);
}

// What a caller with a token asks, said as calls on the session and on Authoring. The message thread.
void Bridge::api (const Request& rq, const String& route, const String& client, Finish finish)
{
    const bool get = rq.method == "GET", post = rq.method == "POST", del = rq.method == "DELETE";
    auto answer = [finish] (const var& v) { finish (json (v)); };
    auto okWith = [finish] (const var& result) { var o = newObject(); obj (o).setProperty ("ok", true); obj (o).setProperty ("result", result); finish (json (o)); };
    auto query = [&rq] (const char* name)
    {
        for (auto& kv : juce::StringArray::fromTokens (rq.query, "&", ""))
            if (kv.upToFirstOccurrenceOf ("=", false, false) == name) return juce::URL::removeEscapeChars (kv.fromFirstOccurrenceOf ("=", false, false));
        return String();
    };
    const bool zipBody = rq.headers["content-type"].startsWithIgnoreCase ("application/zip");
    const var body = zipBody || rq.body.getSize() == 0 ? var (new juce::DynamicObject()) : juce::JSON::parse (rq.body.toString());
    if (post && ! zipBody && ! body.isObject()) { finish (refuse (400, "INVALID_TARGET", "The body is one JSON object.")); return; }
    const String lease = rq.headers["x-sf-lease"].isNotEmpty() ? rq.headers["x-sf-lease"] : body.getProperty ("lease", "").toString();

    if (route == "capabilities" && get) { okWith (host->capabilities()); return; }
    if (route == "catalog" && get)
    {
        var filter = newObject();
        if (query ("lane").isNotEmpty()) obj (filter).setProperty ("lane", query ("lane"));
        if (query ("domain").isNotEmpty()) obj (filter).setProperty ("domain", query ("domain"));
        if (query ("learnable") == "1") obj (filter).setProperty ("learnable", true);
        if (query ("values") == "0") obj (filter).setProperty ("values", false);
        host->catalog ({}, filter, answer);
        return;
    }
    // ---- the library
    if (route == "library" && get)
    {
        var list = ses.exchangeList();
        // a long list is read a part at a time, and by what a name has in it
        const String q = query ("q").toUpperCase();
        const int offset = juce::jmax (0, query ("offset").getIntValue()), limit = query ("limit").isNotEmpty() ? juce::jlimit (1, 5000, query ("limit").getIntValue()) : 5000;
        if (auto* snaps = list.getProperty ("snapshots", var()).getArray())
        {
            juce::Array<var> out; int total = 0;
            for (auto& s : *snaps)
            {
                if (q.isNotEmpty() && ! s.getProperty ("name", "").toString().toUpperCase().contains (q)) continue;
                if (total >= offset && out.size() < limit) out.add (s);
                ++total;
            }
            obj (list).setProperty ("snapshots", out); obj (list).setProperty ("snapshotsTotal", total); obj (list).setProperty ("offset", offset);
        }
        okWith (list);
        return;
    }
    if (route == "library/export" && post)
    {
        String why;
        const var bundle = ses.exchangeExport (body.getProperty ("roots", var()), why);
        if (why.isNotEmpty()) { finish (refuse (400, "INVALID_TARGET", why)); return; }
        if (body.getProperty ("container", "json").toString() == "zip")
        {
            const auto tmp = juce::File::createTempFile (".sf000.zip");
            Reply r;
            if (! ses.exchangeWriteZip (bundle, tmp, why) || ! tmp.loadFileAsData (r.body)) { tmp.deleteFile(); finish (refuse (422, "MISSING_ASSET", why.isNotEmpty() ? why : String ("The file could not be made."))); return; }
            tmp.deleteFile();
            r.type = "application/zip";
            finish (std::move (r));
            return;
        }
        okWith (bundle);
        return;
    }
    if ((route == "library/plan" || route == "library/import") && post)
    {
        var options = newObject();
        var bundle; juce::File assetsRoot, tmp;
        String requestId;
        if (zipBody)
        {
            // (the file's own options are in the address: they are not secrets)
            if (query ("onConflict").isNotEmpty()) obj (options).setProperty ("onConflict", query ("onConflict"));
            requestId = query ("requestId");
            tmp = juce::File::createTempFile (".sf000.zip");
            String why;
            if (! tmp.replaceWithData (rq.body.getData(), rq.body.getSize())) { finish (refuse (500, "PERSISTENCE_FAILED", "The file could not be kept to be read.")); return; }
            bundle = Session::exchangeReadFile (tmp, assetsRoot, why);
            tmp.deleteFile();
            if (! bundle.isObject()) { if (assetsRoot.getFileName().startsWith ("sf000-exchange-")) assetsRoot.deleteRecursively(); finish (refuse (400, "INVALID_TARGET", why.isNotEmpty() ? why : String ("Not an exchange file."))); return; }
        }
        else
        {
            bundle = body.getProperty ("bundle", var());
            if (body.getProperty ("options", var()).isObject()) options = body.getProperty ("options", var());
            requestId = body.getProperty ("requestId", "").toString();
            if (! bundle.isObject()) { finish (refuse (400, "INVALID_TARGET", "Send { \"bundle\": <exchange file>, \"options\": { ... } }, or the .sf000.zip itself as application/zip.")); return; }
        }
        auto tidy = [&] { if (assetsRoot.getFileName().startsWith ("sf000-exchange-")) assetsRoot.deleteRecursively(); };
        if (route == "library/plan") { const var plan = ses.exchangePlan (bundle, assetsRoot, options); tidy(); finish (json (plan, 200)); return; }
        if (const var was = host->operation (requestId); was.isObject()) { tidy(); var out = was.clone(); obj (out).setProperty ("repeated", true); finish (json (out, 200)); return; }
        const var result = ses.exchangeImport (bundle, assetsRoot, options);
        tidy();
        host->remember (requestId, result);
        finish (json (result, (bool) result.getProperty ("applied", false) ? 200 : statusFor (result.getProperty ("errors", var())[0].getProperty ("code", "").toString())));
        if ((bool) result.getProperty ("applied", false)) { var ev = newObject(); obj (ev).setProperty ("type", "library.changed"); broadcast (ev); }
        return;
    }
    if (route.startsWith ("operations/") && get)
    {
        const var was = host->operation (route.substring (11));
        if (! was.isObject()) { finish (refuse (404, "NOT_FOUND", "Nothing is known of an operation by that id: it was not done, or it was long ago. It is safe to ask for it again.")); return; }
        finish (json (was, 200));
        return;
    }
    // ---- drafts
    if (route == "drafts" && get) { okWith (host->drafts()); return; }
    if (route == "drafts" && post) { host->open (body, client, answer); return; }
    if (route.startsWith ("drafts/"))
    {
        const String rest = route.substring (7);
        const String id = rest.upToFirstOccurrenceOf ("/", false, false), what = rest.fromFirstOccurrenceOf ("/", false, false);
        if (what.isEmpty() && get)
        {
            const var info = host->draftInfo();
            if (! info.isObject() || info.getProperty ("id", "").toString() != id) { finish (refuse (404, "NOT_FOUND", "No draft " + id + " is open.")); return; }
            okWith (info);
            return;
        }
        if (what.isEmpty() && del) { host->close (id, lease, query ("keep") == "1", answer); return; }
        if (what == "takeover" && post) { host->takeover (id, client, answer); return; }
        if (what == "commands" && post) { host->command (id, lease, body, answer); return; }
        if (what == "audition" && post) { host->audition (id, lease, body, answer); return; }
        if (what == "audition" && get) { const var info = host->draftInfo(); if (info.isObject() && info.getProperty ("id", "").toString() == id) okWith (info.getProperty ("audition", var())); else finish (refuse (404, "NOT_FOUND", "No draft " + id + " is open.")); return; }
        if (what == "snapshots" && post) { host->addSnapshots (id, lease, body, answer); return; }
        if (what == "save" && post) { host->save (id, lease, body, answer); return; }
        if (what == "catalog" && get)
        {
            var filter = newObject();
            if (query ("lane").isNotEmpty()) obj (filter).setProperty ("lane", query ("lane"));
            if (query ("domain").isNotEmpty()) obj (filter).setProperty ("domain", query ("domain"));
            if (query ("learnable") == "1") obj (filter).setProperty ("learnable", true);
            if (query ("values") == "0") obj (filter).setProperty ("values", false);
            host->catalog (id, filter, answer);
            return;
        }
        if (what == "export" && post)
        {
            const bool zip = body.getProperty ("container", "json").toString() == "zip";
            host->exportDraft (id, lease, body, [w = juce::WeakReference<Bridge> (this), zip, finish] (const var& a)
            {
                if (! zip || ! okOf (a) || w == nullptr) { finish (json (a)); return; }
                const auto tmp = juce::File::createTempFile (".sf000.zip");
                Reply r; String why;
                if (! w->ses.exchangeWriteZip (a.getProperty ("result", var()), tmp, why) || ! tmp.loadFileAsData (r.body)) { tmp.deleteFile(); finish (refuse (422, "MISSING_ASSET", why.isNotEmpty() ? why : String ("The file could not be made."))); return; }
                tmp.deleteFile();
                r.type = "application/zip";
                finish (std::move (r));
            });
            return;
        }
    }
    finish (refuse (404, "NOT_FOUND", "No such thing to ask of this service: " + rq.method + " /api/v1/" + route + "."));
}
} // namespace sf0
