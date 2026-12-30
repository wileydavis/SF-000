// SF-000: AUTHORING (the hundred and seventy-fifth build on).
//
// What a tool outside the instrument may ask of a rig: what can be turned (the catalog), and the turning itself, each a
// named operation with named targets, done by the same functions a hand on the panel reaches (userSet, setupByHand, LEARN,
// the stack's and the bank's own). Nothing here is a second way of doing any of it, and nothing here is reached by the
// set that is playing: these are run in the second rig (CueRig.h), on a copy.
//
// The public description is docs/authoring/ (PROTOCOL.md, CATALOG.md) and schemas/; this file is what they describe.
// Everything here is the message thread's.

#include "Session.h"
#include "Build.h"
#include <juce_cryptography/juce_cryptography.h>
#include <set>

namespace sf0
{
using juce::var;
using juce::String;

namespace
{
var newObject()                      { return var (new juce::DynamicObject()); }
juce::DynamicObject& obj (var& v)    { return *v.getDynamicObject(); }

const char* kindName (Kind k)
{
    switch (k) { case Kind::Knob: return "knob"; case Kind::Bipolar: return "bipolar"; case Kind::List: return "list"; case Kind::Toggle: return "toggle"; case Kind::Hold: return "hold"; }
    return "knob";
}

int laneOfSlug (const String& slug)
{
    for (int l = 0; l < kLanes; ++l) if (slug == lanes()[(size_t) l].slug) return l;
    return -1;
}

var fail (const char* code, const String& message, const String& path = {}, const var& details = {}, bool recoverable = true)
{
    var e = newObject();
    obj (e).setProperty ("code", code); obj (e).setProperty ("message", message);
    if (path.isNotEmpty()) obj (e).setProperty ("path", path);
    if (! details.isVoid()) obj (e).setProperty ("details", details);
    obj (e).setProperty ("recoverable", recoverable);
    var out = newObject();
    obj (out).setProperty ("ok", false); obj (out).setProperty ("error", e);
    return out;
}

var done (const var& result = {}, bool changed = true)
{
    var out = newObject();
    obj (out).setProperty ("ok", true);
    obj (out).setProperty ("changed", changed);
    if (! result.isVoid()) obj (out).setProperty ("result", result);
    return out;
}

// what a CONFIG place is called in a target's id, and Engine's kind for it
const char* const kCfgKinds[] = { "lane", "insert", "return", "bus", "master" };
}

// ------------------------------------------------------------------------------------------------- what is where
String Session::authoringLaneModel (int lane) const
{
    for (auto& sp : engine.setupParams ({ 0, lane, 0 }))
        if (sp.id == "model" && sp.kind == Kind::List && sp.choices.size() > 0)
            return sp.choices[juce::jlimit (0, sp.choices.size() - 1, (int) std::lround (sp.value * (float) (sp.choices.size() - 1)))];
    return lanes()[(size_t) lane].module;
}

// What has to be at a place for a target there to mean what the catalog said it means: a lane's model, an insert's effect,
// SPACE's model. A command that names another is refused (TARGET_CONTEXT_CHANGED), not done to what is there now.
String Session::authoringBinding (int kind, int lane, int slot) const
{
    if (kind == 0 && lane >= 0) return String (lanes()[(size_t) lane].slug) + "=" + authoringLaneModel (lane);
    if (kind == 1 && lane >= 0)
    {
        const int ty = engine.insertType (lane, slot);
        return String (lanes()[(size_t) lane].slug) + "." + String (slot + 1) + "=" + (ty >= 0 ? String (effects()[(size_t) ty].name) : String ("-"));
    }
    if (kind == 2) return slot == 1 ? "space=" + String (spaceModelName (engine.spaceModel())) : String ("dub");
    if (kind == 3) return "bus";
    if (kind == 4) return "master";
    return {};
}

// a control of the engine's table: whose it is
Session::AuthorCtl Session::authoringCtl (int i) const
{
    AuthorCtl a;
    if (i < 0 || i >= cx::kCount) return a;
    a.index = i;
    if (i < cx::kRet)
    {
        a.lane = i / cx::kPerLane;
        const int k = i % cx::kPerLane;
        a.binding = authoringBinding (0, a.lane, 0);
        if (k < kSoundKnobs) { a.domain = "panel.model"; }
        else if (k < kLaneKnobs) { a.domain = "panel.lane"; a.binding = lanes()[(size_t) a.lane].slug; }
        else if (k < cx::kEqLow) { a.domain = "send"; a.binding = lanes()[(size_t) a.lane].slug; }
        else if (k < cx::kIns) { a.domain = "eq"; a.binding = lanes()[(size_t) a.lane].slug; }
        else if (k < cx::kGen) { a.domain = "insert"; a.slot = (k - cx::kIns) / kCells; a.binding = authoringBinding (1, a.lane, a.slot); }
        else if (k < cx::kMute) { a.domain = "generator"; a.binding = lanes()[(size_t) a.lane].slug; }
        else if (k < cx::kInsMS) { a.domain = "mixer"; a.binding = lanes()[(size_t) a.lane].slug; }
        else if (k < cx::kSeqMute) { a.domain = "insert"; a.slot = (k - cx::kInsMS) / 2; a.binding = lanes()[(size_t) a.lane].slug; }
        else if (k < cx::kPk) { a.domain = "mixer"; a.binding = lanes()[(size_t) a.lane].slug; }
        else if (k < cx::kGr) { a.domain = "pocket"; a.binding = lanes()[(size_t) a.lane].slug; }
        else if (k < cx::kFl) { a.domain = "groove"; a.binding = lanes()[(size_t) a.lane].slug; }
        else if (k == cx::kDry) { a.domain = "mixer"; a.binding = lanes()[(size_t) a.lane].slug; }
        else { a.domain = "fill"; a.binding = lanes()[(size_t) a.lane].slug; }
    }
    else if (i < cx::kBus) { a.domain = "return"; a.ret = i < cx::kRet + 4 ? 0 : 1; a.binding = authoringBinding (2, 0, a.ret); }
    else if (i < cx::kPkG) { a.domain = "bus"; a.binding = "bus"; }
    else if (i < cx::kRetMS) { a.domain = "pocket"; a.binding = "rig"; }
    else if (i < cx::kMaster) { a.domain = "mixer"; a.ret = (i - cx::kRetMS) / 2; a.binding = "rig"; }
    else if (i < cx::kTempo) { a.domain = "master"; a.binding = "master"; }
    else if (i < cx::kMot) { a.domain = "transport"; a.binding = "rig"; }
    else if (i < cx::kSnap) { a.domain = "moduleMotion"; a.binding = "module"; }
    else { a.domain = "moduleKnob"; a.binding = "module"; }
    return a;
}

// ------------------------------------------------------------------------------------------------- what a thing is called
String Session::authoringDot() { return String (juce::CharPointer_UTF8 (" \xc2\xb7 ")); }

Session::AuthorName Session::authoringNamed (const String& place, const String& section, const String& label)
{
    AuthorName n; n.place = place; n.section = section; n.label = label;
    n.full = place;
    if (section.isNotEmpty()) n.full << (n.full.isEmpty() ? String() : authoringDot()) << section;
    if (label.isNotEmpty()) n.full << (n.full.isEmpty() ? String() : authoringDot()) << label;
    return n;
}

// a CONFIG value's name with the group it stands in, where the name alone could be another group's (AMP's ATTACK and the
// NOTE ENVELOPE's; MOTION 1's AMOUNT and MOTION 2's). Not where the name says the group already, or the group is the lane.
String Session::cfgGrouped (const String& group, const String& label)
{
    if (group.isEmpty() || group == "LANE" || label.startsWithIgnoreCase (group)) return label;
    return group + " " + label;
}

Session::AuthorName Session::authoringNameCtl (int i) const
{
    if (i < 0 || i >= cx::kCount) return {};
    const auto& c = engine.control (i);
    const AuthorCtl a = authoringCtl (i);
    String label = c.label.isNotEmpty() ? c.label : c.id.toUpperCase();
    if (i < cx::kRet)
    {
        const int k = i % cx::kPerLane;
        const String place = String (laneNumber (a.lane)) + " " + lanes()[(size_t) a.lane].name;
        String section;
        if (a.domain == "eq") section = "EQ";
        else if (a.domain == "insert")
        {
            const int ty = engine.insertType (a.lane, a.slot);
            section = "INSERT " + String (a.slot + 1) + (ty >= 0 ? " " + String (effects()[(size_t) ty].name) : String (" (EMPTY)"));
            if (k >= cx::kInsMS) label = (k - cx::kInsMS) % 2 == 0 ? "MUTE" : "SOLO";
            else if (c.label.isEmpty()) label = "KNOB " + String ((k - cx::kIns) % kCells + 1);
        }
        else if (a.domain == "generator") section = "GENERATOR";
        else if (a.domain == "pocket") section = "POCKET";
        else if (a.domain == "groove") section = "GROOVE";
        else if (k == cx::kMute) label = "MUTE";
        else if (k == cx::kSolo) label = "SOLO";
        else if (k == cx::kSeqMute) label = "SEQUENCER MUTE";
        return authoringNamed (place, section, label);
    }
    if (a.domain == "return")
    {
        if (a.ret == 0) return authoringNamed ("RETURN A", {}, label);       // (its knobs are DUB TIME, DUB FDBK ...: they say what they are)
        return authoringNamed ("RETURN B", String (spaceModelName ((i - cx::kRet - 4) / 4)), label);
    }
    if (a.domain == "bus") return authoringNamed ("MASTER", "DRUM BUS", label);
    if (a.domain == "pocket") return authoringNamed ("MASTER", "POCKETS", label);
    if (a.domain == "mixer") return authoringNamed (a.ret == 0 ? "RETURN A" : "RETURN B", {}, (i - cx::kRetMS) % 2 == 0 ? "MUTE" : "SOLO");
    if (a.domain == "master") return authoringNamed ("MASTER", {}, label);
    if (a.domain == "transport") return authoringNamed ("THE RIG", {}, label);
    if (a.domain == "moduleMotion") return authoringNamed ("THE MODULE", "MOTION " + String ((i - cx::kMot) / cx::kMotKnobs + 1), label);
    const int k = i - cx::kSnap;
    return authoringNamed ("THE MODULE", {}, c.label.isNotEmpty() ? c.label : k < 4 ? "FADER " + String (k + 1) : "KNOB " + String (k + 1));
}

Session::AuthorName Session::authoringNameCfg (Engine::Target t, const String& group, const String& label, const String& fxWas) const
{
    String place, section;
    if (t.kind <= 1)
    {
        place = String (laneNumber (t.lane)) + " " + lanes()[(size_t) t.lane].name;
        if (t.kind == 1)
        {
            const int ty = engine.insertType (t.lane, t.slot);
            section = "INSERT " + String (t.slot + 1) + " " + (fxWas.isNotEmpty() ? fxWas : ty >= 0 ? String (effects()[(size_t) ty].name) : String ("(EMPTY)")) + authoringDot();
        }
    }
    else if (t.kind == 2) { place = t.slot == 0 ? "RETURN A" : "RETURN B"; section = (t.slot == 0 ? String ("DUB DELAY") : fxWas.isNotEmpty() ? fxWas : "SPACE " + String (spaceModelName (engine.spaceModel()))) + authoringDot(); }
    else if (t.kind == 3) { place = "MASTER"; section = "DRUM BUS" + authoringDot(); }
    else { place = "MASTER"; section = "COMPRESSOR" + authoringDot(); }
    section << "CONFIG";
    if (group.isNotEmpty() && group != "LANE") section << authoringDot() << group;
    return authoringNamed (place, section, label);
}

// a macro's tie to a CONFIG value or a step, named: as far as can be told when what it was taught on is not there now
Session::AuthorName Session::authoringNameTie (const MacroKnob::CfgLink& c) const
{
    int lane = -1;
    for (int l = 0; l < kLanes; ++l) if (c.lane == lanes()[(size_t) l].slug) lane = l;
    if (c.kind == MacroKnob::kStepVel)
        return authoringNamed (lane >= 0 ? String (laneNumber (lane)) + " " + lanes()[(size_t) lane].name : c.lane.toUpperCase(), "STEPS", "STEP " + String (c.slot + 1) + " VELOCITY");
    Engine::Target t { juce::jlimit (0, 4, c.kind), juce::jmax (0, lane), c.slot };
    String group, label = c.id.toUpperCase();
    if (Engine::Target here; cfgTarget (c, here))
    {
        t = here;
        cfgNamed (here, c.id, group, label);
    }
    if ((c.kind == 0 || c.kind == 1) && lane < 0) { auto n = authoringNameCfg (t, group, label, c.fx); return authoringNamed (c.lane.toUpperCase(), n.section, label); }
    return authoringNameCfg (t, group, label, c.fx);
}

var Session::authoringCtlVar (int i, bool values) const
{
    const auto& c = engine.control (i);
    const AuthorCtl a = authoringCtl (i);
    var p = newObject();
    obj (p).setProperty ("id", "ctl:" + c.id);
    obj (p).setProperty ("domain", a.domain);
    var owner = newObject();
    if (a.lane >= 0) { obj (owner).setProperty ("lane", lanes()[(size_t) a.lane].slug); if (a.domain == "panel.model") obj (owner).setProperty ("model", authoringLaneModel (a.lane)); }
    if (a.slot >= 0)
    {
        obj (owner).setProperty ("insert", a.slot + 1);
        const int ty = engine.insertType (a.lane, a.slot);
        if (ty >= 0) obj (owner).setProperty ("effect", effects()[(size_t) ty].name);
    }
    if (a.ret >= 0) obj (owner).setProperty ("return", a.ret == 0 ? "dub" : "space");
    if (a.domain == "return" && a.ret == 1) obj (owner).setProperty ("model", String (spaceModelName (engine.spaceModel())));
    obj (p).setProperty ("owner", owner);
    var native = newObject();
    obj (native).setProperty ("control", c.id); obj (native).setProperty ("index", i);
    obj (p).setProperty ("native", native);
    obj (p).setProperty ("label", c.label);
    { const auto n = authoringNameCtl (i); obj (p).setProperty ("place", n.place); if (n.section.isNotEmpty()) obj (p).setProperty ("section", n.section); obj (p).setProperty ("fullName", n.full); }
    obj (p).setProperty ("kind", kindName (c.kind));
    if (c.kind == Kind::List) { juce::Array<var> ch; for (auto& s : c.choices) ch.add (s); obj (p).setProperty ("choices", ch); }
    obj (p).setProperty ("default", c.def);
    obj (p).setProperty ("binding", a.binding);
    // (a return's knobs are one model's: the other model's are there, and not what is playing)
    bool available = c.used;
    String why = c.used ? String() : String (a.domain == "insert" ? "No effect is in this insert slot, or the effect has nothing at this place." : "Nothing is at this place.");
    if (a.domain == "return" && i >= cx::kRet + 4)
    {
        const int model = (i - cx::kRet - 4) / 4;
        if (model != engine.spaceModel()) { available = false; why = "SPACE is playing another model: this is the " + String (spaceModelName (model)) + " model's knob."; obj (owner).setProperty ("model", String (spaceModelName (model))); }
    }
    obj (p).setProperty ("available", available);
    if (! available) obj (p).setProperty ("unavailableReason", why);
    const bool module = a.domain == "moduleMotion" || a.domain == "moduleKnob";
    var can = newObject();
    obj (can).setProperty ("write", available);
    obj (can).setProperty ("macroLearn", available && reaches (engine, i));
    obj (can).setProperty ("stackMorph", available && reaches (engine, i));
    obj (p).setProperty ("can", can);
    if (available && ! reaches (engine, i))
        obj (p).setProperty ("notLearnableReason", module ? "This is the module's own (a fader, a stack knob, MOTION on them): a macro is not taught another macro."
                                                          : c.kind == Kind::List || c.kind == Kind::Toggle || c.kind == Kind::Hold ? "A menu, a switch or a key: a macro is taught values that turn."
                                                          : "Not one of the sound's knobs: a macro reaches a lane's sound knobs, sends and EQ, its inserts' knobs, the returns' and the drum bus's.");
    obj (p).setProperty ("persistence", module ? "module" : c.snapshot ? "snapshot" : "session");
    obj (p).setProperty ("timing", c.kind == Kind::Knob || c.kind == Kind::Bipolar ? (c.glides ? "continuous.glides" : "continuous") : "stepped");
    if (values)
    {
        obj (p).setProperty ("value", engine.target (i));
        obj (p).setProperty ("text", engine.valueText (i));
        if (reaches (engine, i))
        {
            // (what stands under what the macros and the stacks add, and what sounds)
            obj (p).setProperty ("base", i < (int) base.size() ? base[(size_t) i] : engine.target (i));
            obj (p).setProperty ("motion", engine.motionPush (i));
        }
    }
    return p;
}

var Session::authoringCfgVar (Engine::Target t, const Engine::SetupParam& sp, bool values) const
{
    var p = newObject();
    const String laneSlug = t.kind <= 1 ? String (lanes()[(size_t) t.lane].slug) : String ("-");
    obj (p).setProperty ("id", "cfg:" + String (kCfgKinds[t.kind]) + ":" + laneSlug + ":" + String (t.kind == 1 ? t.slot + 1 : t.slot) + ":" + sp.id);
    obj (p).setProperty ("domain", "config");
    var owner = newObject();
    if (t.kind <= 1) obj (owner).setProperty ("lane", laneSlug);
    if (t.kind == 0) obj (owner).setProperty ("model", authoringLaneModel (t.lane));
    if (t.kind == 1) { obj (owner).setProperty ("insert", t.slot + 1); const int ty = engine.insertType (t.lane, t.slot); if (ty >= 0) obj (owner).setProperty ("effect", effects()[(size_t) ty].name); }
    if (t.kind == 2) { obj (owner).setProperty ("return", t.slot == 0 ? "dub" : "space"); if (t.slot == 1) obj (owner).setProperty ("model", String (spaceModelName (engine.spaceModel()))); }
    if (t.kind == 3) obj (owner).setProperty ("bus", true);
    if (t.kind == 4) obj (owner).setProperty ("master", "compressor");
    obj (p).setProperty ("owner", owner);
    // as a macro's tie to it is written in a knob (FORMAT.md: cfg)
    const auto link = cfgLinkOf (t, sp.id);
    var native = newObject();
    obj (native).setProperty ("k", link.kind); obj (native).setProperty ("l", link.lane); obj (native).setProperty ("s", link.slot);
    if (link.fx.isNotEmpty()) obj (native).setProperty ("fx", link.fx);
    obj (native).setProperty ("id", sp.id);
    obj (p).setProperty ("native", native);
    obj (p).setProperty ("label", sp.name);
    if (sp.group.isNotEmpty()) obj (p).setProperty ("group", sp.group);
    {
        // (a MOTION's amount to one of its targets is called by the target: ROUTE 3 TO PITCH SPREAD)
        String group = sp.group, name = sp.name;
        int m = 0, r = 0; String tid;
        if (Engine::motionRouteAmount (sp.id, m, r, tid) || (Engine::isMotionId (sp.id) && sp.id.contains ("_r") && sp.id.endsWith ("_target"))) cfgNamed (t, sp.id, group, name);
        const auto n = authoringNameCfg (t, group, name);
        obj (p).setProperty ("label", name);
        if (group.isNotEmpty()) obj (p).setProperty ("group", group);
        obj (p).setProperty ("place", n.place); obj (p).setProperty ("section", n.section); obj (p).setProperty ("fullName", n.full);
    }
    obj (p).setProperty ("kind", kindName (sp.kind));
    if (sp.kind == Kind::List) { juce::Array<var> ch; for (auto& s : sp.choices) ch.add (s); obj (p).setProperty ("choices", ch); }
    obj (p).setProperty ("default", sp.def);
    obj (p).setProperty ("binding", authoringBinding (t.kind, t.lane, t.slot));
    obj (p).setProperty ("available", ! sp.away);
    if (sp.away) obj (p).setProperty ("unavailableReason", "Left out by what this place is set to now (another model's, or a section that is off).");
    int expect = -1;
    const bool learn = ! sp.away && engine.cfgParam (t, sp.id, expect) >= 0;
    var can = newObject();
    obj (can).setProperty ("write", ! sp.away);
    obj (can).setProperty ("macroLearn", learn);
    obj (can).setProperty ("stackMorph", false);
    obj (p).setProperty ("can", can);
    if (! learn && ! sp.away)
        obj (p).setProperty ("notLearnableReason", sp.onPanel ? "A knob of the panel is this value: teach the macro the panel's knob (a ctl: target)."
                                                   : sp.kind == Kind::Knob || sp.kind == Kind::Bipolar ? "Not a value a macro reaches here (a model's choice, a file's, a pattern's, or one the engine keeps to itself)."
                                                   : "A menu or a switch: editable, and a structural change. A macro is taught values that turn.");
    if (sp.onPanel) obj (p).setProperty ("alsoOnPanel", true);
    obj (p).setProperty ("persistence", "snapshot");
    obj (p).setProperty ("timing", sp.kind == Kind::Knob || sp.kind == Kind::Bipolar ? "continuous" : "structural");
    if (values)
    {
        obj (p).setProperty ("value", sp.value);
        obj (p).setProperty ("text", sp.text);
        if (learn) obj (p).setProperty ("macro", engine.cfgPush (t, sp.id));
    }
    return p;
}

// every CONFIG place there is now
std::vector<Engine::Target> Session::authoringPlaces() const
{
    std::vector<Engine::Target> out;
    for (int n = 1; n <= kLanes; ++n)
    {
        const int l = laneAtNumber (n);
        out.push_back ({ 0, l, 0 });
        for (int s = 0; s < kSlots; ++s) if (engine.insertType (l, s) >= 0) out.push_back ({ 1, l, s });
    }
    out.push_back ({ 2, 0, 0 }); out.push_back ({ 2, 0, 1 }); out.push_back ({ 3, 0, 0 }); out.push_back ({ 4, 0, 0 });
    return out;
}

// THE CATALOG: what this rig, as it stands, has that a tool may read and turn. Built from the engine's own table and its
// CONFIG pages, so it cannot say other than the instrument does. filter: { lane, domain, learnable } (each optional).
var Session::authoringCatalog (bool values, const var& filter) const
{
    const String onlyLane = filter.getProperty ("lane", "").toString(), onlyDomain = filter.getProperty ("domain", "").toString();
    const bool onlyLearn = (bool) filter.getProperty ("learnable", false);
    var out = newObject();
    obj (out).setProperty ("format", "sf000.catalog");
    obj (out).setProperty ("version", 1);
    var producer = newObject();
    obj (producer).setProperty ("app", "SF-000"); obj (producer).setProperty ("build", kBuildNumber); obj (producer).setProperty ("commit", SF000_COMMIT);
    obj (out).setProperty ("producer", producer);

    juce::Array<var> ls;
    for (int n = 1; n <= kLanes; ++n)
    {
        const int l = laneAtNumber (n);
        const auto& d = lanes()[(size_t) l];
        var o = newObject();
        obj (o).setProperty ("slug", d.slug); obj (o).setProperty ("name", d.name); obj (o).setProperty ("number", n);
        obj (o).setProperty ("scopeBit", l);         // (its bit in a kept scope mask: for a tool that writes files with the instrument shut. The SDKs do the sum)
        obj (o).setProperty ("pitched", d.pitched); obj (o).setProperty ("model", authoringLaneModel (l));
        obj (o).setProperty ("playsNotes", engine.lanePlaysNotes (l));
        juce::Array<var> models;
        for (auto& sp : engine.setupParams ({ 0, l, 0 })) if (sp.id == "model") for (auto& c : sp.choices) models.add (c);
        obj (o).setProperty ("models", models);
        juce::Array<var> ins;
        for (int s = 0; s < kSlots; ++s) { const int ty = engine.insertType (l, s); ins.add (ty >= 0 ? var (effects()[(size_t) ty].name) : var()); }
        obj (o).setProperty ("inserts", ins);
        obj (o).setProperty ("binding", authoringBinding (0, l, 0));
        obj (o).setProperty ("patternLength", pattern (l).length);
        ls.add (o);
    }
    obj (out).setProperty ("lanes", ls);
    juce::Array<var> fx; for (auto& f : effects()) fx.add (f.name);
    obj (out).setProperty ("effects", fx);

    // the module's sixteen places (FORMAT.md): what each is, and what a tool calls it
    juce::Array<var> places;
    int stackNo = 0;
    for (int k = 0; k < 16; ++k)
    {
        var o = newObject();
        obj (o).setProperty ("position", k);
        if (k < kMacroKnobs) { obj (o).setProperty ("kind", "macro"); obj (o).setProperty ("fader", k + 1); obj (o).setProperty ("bankSlots", kBankSlots); }
        else if (isCorner (k)) obj (o).setProperty ("kind", "none");
        else { obj (o).setProperty ("kind", "stack"); obj (o).setProperty ("stack", ++stackNo); }
        places.add (o);
    }
    obj (out).setProperty ("modulePositions", places);

    var scope = newObject();
    { juce::Array<var> names; for (int n = 1; n <= kLanes; ++n) names.add (lanes()[(size_t) laneAtNumber (n)].slug); obj (scope).setProperty ("lanes", names); }
    { juce::Array<var> names; names.add ("returns"); names.add ("bus"); names.add ("master"); obj (scope).setProperty ("parts", names); }
    { juce::Array<var> names; names.add ("takeNotes"); names.add ("blendInstrument"); obj (scope).setProperty ("stackStopKeys", names); }
    {
        var bits = newObject();
        obj (bits).setProperty ("returns", kLanes); obj (bits).setProperty ("bus", kLanes + 1); obj (bits).setProperty ("master", kLanes + 2);
        obj (bits).setProperty ("takeNotes", kLanes + 3); obj (bits).setProperty ("blendInstrument", kLanes + 4);
        obj (scope).setProperty ("bits", bits);
        obj (scope).setProperty ("whole", (juce::int64) kAllLanes);
    }
    obj (out).setProperty ("scope", scope);

    var steps = newObject();
    obj (steps).setProperty ("idPattern", "step:<lane slug>:<step, from 0>:velocity");
    obj (steps).setProperty ("steps", kMaxSteps); obj (steps).setProperty ("zeroBased", true);
    obj (steps).setProperty ("silentBelow", 0.005);
    obj (steps).setProperty ("macroLearn", true);
    obj (out).setProperty ("stepVelocity", steps);

    var limits = newObject();
    obj (limits).setProperty ("patternSteps", kMaxSteps);
    obj (limits).setProperty ("arrangementParts", kArrMost);
    obj (limits).setProperty ("stackStops", Engine::KnobLaw::kNodes);
    obj (limits).setProperty ("insertSlots", kSlots);
    { juce::Array<var> m; for (double b : { 0.0, 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0, 32.0, 64.0, 128.0, 256.0 }) m.add (b); obj (limits).setProperty ("arrangementMorphBars", m); }
    { juce::Array<var> m; for (int q : { 0, 1, 2, 4 }) m.add (q); obj (limits).setProperty ("arrangementFillQuarters", m); }
    obj (out).setProperty ("limits", limits);

    juce::Array<var> params;
    auto wanted = [&] (const var& p)
    {
        if (onlyDomain.isNotEmpty() && ! p.getProperty ("domain", "").toString().startsWith (onlyDomain)) return false;
        if (onlyLane.isNotEmpty() && p.getProperty ("owner", var()).getProperty ("lane", "").toString() != onlyLane) return false;
        if (onlyLearn && ! (bool) p.getProperty ("can", var()).getProperty ("macroLearn", false)) return false;
        return true;
    };
    // the engine's table, a lane at a time in the mixer's order, then the rest
    // (asked for one lane's: only that lane's are gathered. The whole catalog is some two thousand entries; a lane's, two hundred.)
    const int only = onlyLane.isNotEmpty() ? laneOfSlug (onlyLane) : -1;
    for (int n = 1; n <= kLanes; ++n)
    {
        const int l = laneAtNumber (n);
        if (onlyLane.isNotEmpty() && l != only) continue;
        for (int k = 0; k < cx::kPerLane; ++k) { const var p = authoringCtlVar (cx::lane (l, k), values); if (wanted (p)) params.add (p); }
    }
    if (onlyLane.isEmpty()) for (int i = cx::kRet; i < cx::kCount; ++i) { const var p = authoringCtlVar (i, values); if (wanted (p)) params.add (p); }
    if (onlyDomain.isEmpty() || onlyDomain == "config")
        for (auto& t : authoringPlaces())
        {
            if (onlyLane.isNotEmpty() && (t.kind > 1 || t.lane != only)) continue;
            for (auto& sp : engine.setupParamsAll (t)) { const var p = authoringCfgVar (t, sp, values); if (wanted (p)) params.add (p); }
        }
    obj (out).setProperty ("parameters", params);

    // one print of what is there to be turned (ids, kinds, choices, what each may do; no values): a tool that kept a catalog
    // knows by this whether it still holds
    {
        String text;
        for (auto& p : params)
            text << p.getProperty ("id", "").toString() << "|" << p.getProperty ("kind", "").toString() << "|" << p.getProperty ("binding", "").toString() << "|"
                 << juce::JSON::toString (p.getProperty ("choices", var()), true) << "|" << ((bool) p.getProperty ("can", var()).getProperty ("macroLearn", false) ? "L" : "-") << "\n";
        obj (out).setProperty ("fingerprint", juce::SHA256 (text.toUTF8()).toHexString().substring (0, 16));
    }
    return out;
}

// ------------------------------------------------------------------------------------------------- a target by its id
// ctl:<control id> | cfg:<lane|insert|return|bus|master>:<lane slug or ->:<slot>:<value id> | step:<lane slug>:<step>:velocity
bool Session::authoringTarget (const String& id, AuthorTarget& t, var& error) const
{
    t = {};
    if (id.startsWith ("ctl:"))
    {
        const String native = id.substring (4);
        for (int i = 0; i < cx::kCount; ++i)
            if (engine.control (i).id == native)
            {
                t.what = 1; t.ctl = i; t.binding = authoringCtl (i).binding;
                return true;
            }
        error = fail ("INVALID_TARGET", "No control is called " + native + ". The catalog lists every one.", "target");
        return false;
    }
    if (id.startsWith ("cfg:"))
    {
        const auto parts = juce::StringArray::fromTokens (id.substring (4), ":", "");
        int kind = -1;
        if (parts.size() >= 4) for (int k = 0; k < 5; ++k) if (parts[0] == kCfgKinds[k]) kind = k;
        if (kind < 0) { error = fail ("INVALID_TARGET", "A CONFIG target is cfg:<lane|insert|return|bus|master>:<lane or ->:<slot>:<id>.", "target"); return false; }
        t.what = 2; t.place = { kind, 0, 0 };
        if (kind <= 1)
        {
            t.place.lane = laneOfSlug (parts[1]);
            if (t.place.lane < 0) { error = fail ("INVALID_TARGET", "No lane is called " + parts[1] + ".", "target"); return false; }
        }
        const int slot = parts[2].getIntValue();
        if (kind == 1)
        {
            if (slot < 1 || slot > kSlots) { error = fail ("INVALID_TARGET", "A lane has insert slots 1 to " + String (kSlots) + ".", "target"); return false; }
            t.place.slot = slot - 1;
            if (engine.insertType (t.place.lane, t.place.slot) < 0) { error = fail ("TARGET_CONTEXT_CHANGED", "No effect is in insert " + String (slot) + " of " + parts[1] + " now.", "target"); return false; }
        }
        if (kind == 2) { if (slot < 0 || slot > 1) { error = fail ("INVALID_TARGET", "The returns are 0 (DUB) and 1 (SPACE).", "target"); return false; } t.place.slot = slot; }
        t.cfgId = parts.joinIntoString (":", 3);
        t.binding = authoringBinding (kind, t.place.lane, t.place.slot);
        if (Engine::SetupParam sp; engine.setupParamOf (t.place, t.cfgId, sp) && ! sp.away) return true;
        error = fail ("TARGET_CONTEXT_CHANGED", "Nothing called " + t.cfgId + " is at that place now (" + t.binding + ").", "target");
        return false;
    }
    if (id.startsWith ("step:"))
    {
        const auto parts = juce::StringArray::fromTokens (id.substring (5), ":", "");
        t.what = 3; t.lane = parts.size() >= 3 ? laneOfSlug (parts[0]) : -1; t.step = parts.size() >= 3 ? parts[1].getIntValue() : -1;
        if (t.lane < 0 || parts[2] != "velocity" || ! parts[1].containsOnly ("0123456789") || t.step < 0 || t.step >= kMaxSteps)
        { error = fail ("INVALID_TARGET", "A step's velocity is step:<lane slug>:<step, from 0 to " + String (kMaxSteps - 1) + ">:velocity.", "target"); return false; }
        t.binding = lanes()[(size_t) t.lane].slug;
        return true;
    }
    error = fail ("INVALID_TARGET", "A target begins ctl:, cfg: or step:.", "target");
    return false;
}

// A step's velocity, said outright (the panel's knob turns it by a little at a time, and lets a touch in passing go:
// seqTurn). At or over what is heard, a dark step is brought in with the note it holds; under it, a lit one is at rest,
// as one turned all the way down is. LEARN is told, as it is of a turn.
bool Session::stepVelSet (int lane, int step, float v)
{
    if (lane < 0 || lane >= kLanes || step < 0 || step >= kMaxSteps) return false;
    if (laneRecHeld (lane)) return false;
    Pattern p = pattern (lane);
    auto& st = p.steps[(size_t) step];
    v = juce::jlimit (0.0f, 1.0f, v);
    if (v < 0.005f)
    {
        if (! st.on) return true;
        learnVelTouch (lane, step);
        putOut (p, step, lanes()[(size_t) lane].octave);
        p.steps[(size_t) step].vel = Step().vel;
        setPattern (lane, p);
        return true;
    }
    if (st.on && std::abs (st.vel - v) < 1.0e-6f) return true;
    learnVelTouch (lane, step);
    if (! st.on) lightStep (lane, st);
    st.vel = v;
    setPattern (lane, p);
    return true;
}

namespace
{
// a value asked for: a number from 0 to 1, or (a list's) one of its choices by name or by its place
bool valueOf (const var& args, Kind kind, const juce::StringArray& choices, float& v, var& error)
{
    if (args.hasProperty ("choice"))
    {
        if (kind != Kind::List || choices.size() < 1) { error = fail ("INVALID_TARGET", "\"choice\" is for a list: this is not one.", "choice"); return false; }
        const var c = args.getProperty ("choice", var());
        int at = c.isString() ? choices.indexOf (c.toString()) : (int) c;
        if (c.isString() && at < 0) for (int i = 0; i < choices.size(); ++i) if (choices[i].equalsIgnoreCase (c.toString())) at = i;
        if (at < 0 || at >= choices.size()) { error = fail ("INVALID_TARGET", "Not one of its choices: " + choices.joinIntoString (", ") + ".", "choice"); return false; }
        v = (float) at / (float) juce::jmax (1, choices.size() - 1);
        return true;
    }
    const var x = args.getProperty ("value", var());
    if (! (x.isDouble() || x.isInt() || x.isInt64() || x.isBool())) { error = fail ("INVALID_TARGET", "A \"value\" from 0 to 1 is needed (or, for a list, a \"choice\").", "value"); return false; }
    const double d = (double) x;
    if (! std::isfinite (d) || d < 0.0 || d > 1.0) { error = fail ("INVALID_TARGET", "A value is from 0 to 1 (the knob's whole travel).", "value"); return false; }
    v = (float) d;
    if (kind == Kind::Toggle) v = v >= 0.5f ? 1.0f : 0.0f;
    return true;
}
}

// a scope, as a tool says one, to the bits a knob keeps (and back)
bool Session::authoringMask (const var& stop, juce::uint32& mask, var& error) const
{
    const var scope = stop.getProperty ("scope", var());
    mask = 0;
    if (! scope.isObject() || (scope.getProperty ("all", false).isBool() && (bool) scope.getProperty ("all", false))) mask = kAllLanes;
    else
    {
        if (auto* ls = scope.getProperty ("lanes", var()).getArray())
            for (auto& s : *ls)
            {
                const int l = laneOfSlug (s.toString());
                if (l < 0) { error = fail ("INVALID_TARGET", "No lane is called " + s.toString() + ".", "scope.lanes"); return false; }
                mask |= 1u << l;
            }
        if ((bool) scope.getProperty ("returns", false)) mask |= 1u << kLanes;
        if ((bool) scope.getProperty ("bus", false)) mask |= 1u << (kLanes + 1);
        if ((bool) scope.getProperty ("master", false)) mask |= 1u << (kLanes + 2);
        if (mask == 0) { error = fail ("INVALID_TARGET", "A scope with nothing in it takes nothing: name a lane, or returns, bus or master.", "scope"); return false; }
    }
    if ((bool) stop.getProperty ("takeNotes", false)) mask |= kNotesKey;
    if ((bool) stop.getProperty ("blendInstrument", false)) mask |= kBlendKey;
    return true;
}

var Session::authoringScope (juce::uint32 mask, bool stackKeys)
{
    var scope = newObject();
    juce::Array<var> ls;
    for (int n = 1; n <= kLanes; ++n) { const int l = laneAtNumber (n); if ((mask & (1u << l)) != 0) ls.add (lanes()[(size_t) l].slug); }
    obj (scope).setProperty ("lanes", ls);
    obj (scope).setProperty ("returns", (mask & (1u << kLanes)) != 0);
    obj (scope).setProperty ("bus", (mask & (1u << (kLanes + 1))) != 0);
    obj (scope).setProperty ("master", (mask & (1u << (kLanes + 2))) != 0);
    var out = newObject();
    {
        var bits = newObject();
        obj (bits).setProperty ("returns", kLanes); obj (bits).setProperty ("bus", kLanes + 1); obj (bits).setProperty ("master", kLanes + 2);
        obj (bits).setProperty ("takeNotes", kLanes + 3); obj (bits).setProperty ("blendInstrument", kLanes + 4);
        obj (scope).setProperty ("bits", bits);
        obj (scope).setProperty ("whole", (juce::int64) kAllLanes);
    }
    obj (out).setProperty ("scope", scope);
    if (stackKeys) { obj (out).setProperty ("takeNotes", (mask & kNotesKey) != 0); obj (out).setProperty ("blendInstrument", (mask & kBlendKey) != 0); }
    return out;
}

// a macro as a tool reads one: its ties by target id, each with what it is called and how far the full turn takes it
var Session::authoringMacro (int f, int slot) const
{
    const MacroKnob& kn = slotKnob (f, slot);
    var m = newObject();
    obj (m).setProperty ("fader", f + 1); obj (m).setProperty ("slot", slot + 1);
    obj (m).setProperty ("active", slot == bankUp[(size_t) f]);
    obj (m).setProperty ("name", kn.name);
    obj (m).setProperty ("depth", kn.depth);
    obj (m).setProperty ("value", slot == bankUp[(size_t) f] ? engine.target (cx::kSnap + f) : bank[(size_t) f][(size_t) slot].at);
    juce::Array<var> ties;
    int index = 0;
    for (auto& l : kn.links)
    {
        var t = newObject();
        obj (t).setProperty ("index", index++);
        const bool is = l.ctl >= 0 && l.ctl < cx::kCount;
        obj (t).setProperty ("target", is ? "ctl:" + engine.control (l.ctl).id : String());
        obj (t).setProperty ("label", is ? engine.control (l.ctl).label : String());
        if (is) { const auto n = authoringNameCtl (l.ctl); obj (t).setProperty ("label", n.label); obj (t).setProperty ("place", n.place); if (n.section.isNotEmpty()) obj (t).setProperty ("section", n.section); obj (t).setProperty ("fullName", n.full); }
        if (is) { const auto a = authoringCtl (l.ctl); if (a.lane >= 0) obj (t).setProperty ("lane", lanes()[(size_t) a.lane].slug); obj (t).setProperty ("binding", a.binding); }
        obj (t).setProperty ("amount", l.amount); if (! l.shape.plain()) obj (t).setProperty ("shape", l.shape.toVar());
        if (is && slot == bankUp[(size_t) f])
        {
            // what the knob stands on, and where the full turn takes it (it stops at the end of the knob's travel)
            const float b = l.ctl < (int) base.size() ? base[(size_t) l.ctl] : engine.target (l.ctl);
            obj (t).setProperty ("base", b);
            const float full = b + (l.shape.plain() ? l.amount : l.shape.push (l.amount, 1.0f)) * kn.depth;
            obj (t).setProperty ("atFull", juce::jlimit (0.0f, 1.0f, full));
            if (! l.shape.plain()) obj (t).setProperty ("atRest", juce::jlimit (0.0f, 1.0f, b + l.shape.push (l.amount, 0.0f) * kn.depth));
            obj (t).setProperty ("clamped", full < -1.0e-4f || full > 1.0001f);
        }
        ties.add (t);
    }
    for (auto& c : kn.cfg)
    {
        var t = newObject();
        obj (t).setProperty ("index", index++);
        Engine::Target place;
        const bool reach = cfgTarget (c, place);
        if (c.kind == MacroKnob::kStepVel)
        {
            obj (t).setProperty ("target", "step:" + c.lane + ":" + String (c.slot) + ":velocity");
            obj (t).setProperty ("lane", c.lane);
            const int l = laneOfSlug (c.lane);
            if (l >= 0 && c.slot >= 0 && c.slot < kMaxSteps)
            {
                const Step st = pattern (l).steps[(size_t) c.slot];
                const float b = st.on ? st.vel : 0.0f;
                obj (t).setProperty ("base", b);
                obj (t).setProperty ("atFull", juce::jlimit (0.0f, 1.0f, b + (c.shape.plain() ? c.amount : c.shape.push (c.amount, 1.0f)) * kn.depth));
                obj (t).setProperty ("holdsNote", l >= 0 && (st.on || st.note != 0 || st.octave != lanes()[(size_t) l].octave));
            }
        }
        else
        {
            obj (t).setProperty ("target", "cfg:" + String (kCfgKinds[juce::jlimit (0, 4, c.kind)]) + ":" + (c.kind <= 1 ? c.lane : String ("-")) + ":" + String (c.kind == 1 ? c.slot + 1 : c.slot) + ":" + c.id);
            if (c.kind <= 1) obj (t).setProperty ("lane", c.lane);
            if (c.fx.isNotEmpty()) obj (t).setProperty ("needs", c.fx);
        }
        { const auto n = authoringNameTie (c); obj (t).setProperty ("label", n.label); obj (t).setProperty ("place", n.place); obj (t).setProperty ("section", n.section); obj (t).setProperty ("fullName", n.full); }
        obj (t).setProperty ("amount", c.amount); if (! c.shape.plain()) obj (t).setProperty ("shape", c.shape.toVar());
        obj (t).setProperty ("reaches", reach);
        if (! reach) obj (t).setProperty ("waitsBecause", "What it was taught on is not at that place now (another effect or model): it waits, and reaches when that is there again.");
        ties.add (t);
    }
    obj (m).setProperty ("ties", ties);
    return m;
}

// ------------------------------------------------------------------------------------------------- the operations
// One thing asked of this rig by a tool: { op, args }. Answers { ok, changed, result } or { ok: false, error: { code,
// message, path, details, recoverable } }. Nothing is done in part: an operation that is refused has changed nothing.
var Session::authoringDo (const String& op, const var& args)
{
    var error;
    auto faderOf = [&] (int& f) -> bool
    {
        f = (int) args.getProperty ("fader", 0) - 1;
        if (f < 0 || f >= kMacroKnobs) { error = fail ("INVALID_TARGET", "\"fader\" is 1 to " + String (kMacroKnobs) + ".", "fader"); return false; }
        return true;
    };
    auto slotOf = [&] (int f, int& s) -> bool
    {
        s = args.hasProperty ("slot") ? (int) args.getProperty ("slot", 0) - 1 : bankUp[(size_t) f];
        if (s < 0 || s >= kBankSlots) { error = fail ("INVALID_TARGET", "\"slot\" is 1 to " + String (kBankSlots) + ".", "slot"); return false; }
        return true;
    };
    auto snapOf = [&] (const var& uid, juce::int64& id, const String& path) -> bool
    {
        const auto* s = exchangeSnapByUid (uid.toString());
        if (s == nullptr) { error = fail ("MISSING_DEPENDENCY", "Snapshot " + uid.toString() + " is not in this draft. A draft holds the snapshots it was opened with and those added to it (addSnapshots).", path, uid); return false; }
        id = s->id;
        return true;
    };

    // ---- reading
    if (op == "getCatalog") return done (authoringCatalog ((bool) args.getProperty ("values", true), args), false);
    if (op == "getParameter")
    {
        AuthorTarget t;
        if (! authoringTarget (args.getProperty ("target", "").toString(), t, error)) return error;
        if (t.what == 1) return done (authoringCtlVar (t.ctl, true), false);
        if (t.what == 2) { Engine::SetupParam sp; if (engine.setupParamOf (t.place, t.cfgId, sp)) return done (authoringCfgVar (t.place, sp, true), false); }
        if (t.what == 3)
        {
            const Step st = pattern (t.lane).steps[(size_t) t.step];
            var r = newObject();
            obj (r).setProperty ("id", args.getProperty ("target", "").toString());
            obj (r).setProperty ("domain", "stepVelocity");
            obj (r).setProperty ("lit", st.on); obj (r).setProperty ("value", st.on ? st.vel : 0.0f);
            obj (r).setProperty ("macro", stepVelPush (t.lane, t.step)); obj (r).setProperty ("played", stepVelPlayed (t.lane, t.step));
            obj (r).setProperty ("note", st.note); obj (r).setProperty ("octave", st.octave);
            return done (r, false);
        }
        return fail ("INVALID_TARGET", "No such target.", "target");
    }
    if (op == "getPattern")
    {
        const int l = laneOfSlug (args.getProperty ("lane", "").toString());
        if (l < 0) return fail ("INVALID_TARGET", "No lane is called " + args.getProperty ("lane", "").toString() + ".", "lane");
        var r = newObject();
        obj (r).setProperty ("lane", lanes()[(size_t) l].slug);
        obj (r).setProperty ("pattern", testPatternVar (pattern (l)));      // (as a snapshot keeps one: FORMAT.md)
        const Pattern& p = pattern (l);
        juce::Array<var> vel, played;
        for (int i = 0; i < juce::jlimit (1, kMaxSteps, p.length); ++i) { vel.add (p.steps[(size_t) i].on ? p.steps[(size_t) i].vel : 0.0f); played.add (stepVelPlayed (l, i)); }
        obj (r).setProperty ("velocity", vel); obj (r).setProperty ("played", played);
        return done (r, false);
    }
    if (op == "getMacro")
    {
        int f = 0, s = 0;
        if (! faderOf (f) || ! slotOf (f, s)) return error;
        return done (authoringMacro (f, s), false);
    }
    if (op == "getModule")
    {
        var r = newObject();
        obj (r).setProperty ("id", moduleAt);
        const int mi = moduleIndex();
        obj (r).setProperty ("name", mi >= 0 ? modules[(size_t) mi].name : String());
        juce::Array<var> faders;
        for (int f = 0; f < kMacroKnobs; ++f)
        {
            var fo = newObject();
            obj (fo).setProperty ("fader", f + 1); obj (fo).setProperty ("activeSlot", bankUp[(size_t) f] + 1); obj (fo).setProperty ("value", engine.target (cx::kSnap + f));
            juce::Array<var> slots;
            for (int s = 0; s < kBankSlots; ++s) { if (s == bankUp[(size_t) f] || slotHolds (f, s)) slots.add (authoringMacro (f, s)); else slots.add (var()); }
            obj (fo).setProperty ("slots", slots);
            faders.add (fo);
        }
        obj (r).setProperty ("faders", faders);
        juce::Array<var> stacksOut;
        int no = 0;
        for (int k = kMacroKnobs; k < 16; ++k)
        {
            if (isCorner (k)) continue;
            ++no;
            const auto& kn = knobs[(size_t) k];
            var so = newObject();
            obj (so).setProperty ("stack", no); obj (so).setProperty ("position", k); obj (so).setProperty ("name", kn.name); obj (so).setProperty ("value", engine.target (cx::kSnap + k));
            juce::Array<var> stops;
            for (size_t i = 0; i < kn.snaps.size(); ++i)
            {
                var st = authoringScope (kn.lanesAt (i) == MacroKnob::kAll ? kAllLanes : kn.lanesAt (i), true);
                obj (st).setProperty ("snapshotUid", uidOf (kn.snaps[i]));
                if (const auto* sn = findSnap (kn.snaps[i])) obj (st).setProperty ("name", sn->name);
                stops.add (st);
            }
            obj (so).setProperty ("stops", stops);
            stacksOut.add (so);
        }
        obj (r).setProperty ("stacks", stacksOut);
        obj (r).setProperty ("native", moduleKnobsNow());       // (the sixteen as the file keeps them)
        obj (r).setProperty ("motion", moduleMotionNow());
        return done (r, false);
    }
    if (op == "getSnapshots")
    {
        juce::Array<var> out;
        for (auto& s : library)
        {
            if (s.id == kCueNowId) continue;
            var o = newObject();
            obj (o).setProperty ("uid", s.uid); obj (o).setProperty ("name", s.name);
            out.add (o);
        }
        return done (var (out), false);
    }

    // ---- a value
    if (op == "setParameter")
    {
        AuthorTarget t;
        if (! authoringTarget (args.getProperty ("target", "").toString(), t, error)) return error;
        const String asked = args.getProperty ("binding", "").toString();
        if (asked.isNotEmpty() && asked != t.binding)
            return fail ("TARGET_CONTEXT_CHANGED", "This target was read as " + asked + ", and what is there now is " + t.binding + ". Read the catalog again: the same id may mean another thing.", "binding", t.binding);
        float v = 0.0f;
        if (t.what == 1)
        {
            const auto& c = engine.control (t.ctl);
            const var one = authoringCtlVar (t.ctl, false);
            if (! (bool) one.getProperty ("available", false)) return fail ("TARGET_CONTEXT_CHANGED", one.getProperty ("unavailableReason", "Nothing is at this place now.").toString(), "target");
            if (! valueOf (args, c.kind, c.choices, v, error)) return error;
            if (learning >= 0 && ! reaches (engine, t.ctl) && ! (bool) args.getProperty ("outsideLearn", false))
                return fail ("NOT_LEARNABLE", one.getProperty ("notLearnableReason", "A macro is not taught this.").toString() + " While a macro is being taught, an edit it cannot learn is refused, so that what is kept is what was heard. Finish or cancel first, or send \"outsideLearn\": true to change it as part of the sound underneath.", "target");
            if (t.ctl >= cx::kSnap) turnSnapKnob (t.ctl - cx::kSnap, v);
            else userSet (t.ctl, v);
            return done (authoringCtlVar (t.ctl, true));
        }
        if (t.what == 2)
        {
            // (whichever MOTION the lane's page shows: every one of them is turned by its name)
            if (Engine::SetupParam sp; engine.setupParamOf (t.place, t.cfgId, sp))
                {
                    if (! valueOf (args, sp.kind, sp.choices, v, error)) return error;
                    int expect = -1;
                    const bool learnable = engine.cfgParam (t.place, sp.id, expect) >= 0;
                    if (learning >= 0 && ! learnable && ! (bool) args.getProperty ("outsideLearn", false))
                        return fail ("NOT_LEARNABLE", String (sp.onPanel ? "A knob of the panel is this value: turn that (a ctl: target). " : "This CONFIG value is editable, and a macro is not taught it. ")
                                     + "While a macro is being taught, an edit it cannot learn is refused. Finish or cancel first, or send \"outsideLearn\": true.", "target");
                    setupByHand (t.place, sp.id, v);
                    if (Engine::SetupParam now; engine.setupParamOf (t.place, t.cfgId, now)) return done (authoringCfgVar (t.place, now, true));
                    return done();      // (it is no longer on the page: the change took it off)
                }
            return fail ("TARGET_CONTEXT_CHANGED", "Nothing called " + t.cfgId + " is at that place now.", "target");
        }
        if (t.what == 3)
        {
            const var x = args.getProperty ("value", var());
            if (! (x.isDouble() || x.isInt() || x.isInt64()) || (double) x < 0.0 || (double) x > 1.0) return fail ("INVALID_TARGET", "A velocity is from 0 to 1.", "value");
            if (! stepVelSet (t.lane, t.step, (float) (double) x)) return fail ("BUSY", "That lane is being recorded into: its steps are not changed until it is let go.", "target");
            var a2 = newObject(); obj (a2).setProperty ("target", args.getProperty ("target", "").toString());
            return authoringDoneWith (authoringDo ("getParameter", a2));
        }
    }
    if (op == "setStepVelocity")
    {
        const int l = laneOfSlug (args.getProperty ("lane", "").toString()), step = (int) args.getProperty ("step", -1);
        const var x = args.getProperty ("value", var());
        if (l < 0) return fail ("INVALID_TARGET", "No lane is called " + args.getProperty ("lane", "").toString() + ".", "lane");
        if (step < 0 || step >= kMaxSteps) return fail ("INVALID_TARGET", "\"step\" is from 0 to " + String (kMaxSteps - 1) + " (the first step is 0).", "step");
        if (! (x.isDouble() || x.isInt() || x.isInt64()) || (double) x < 0.0 || (double) x > 1.0) return fail ("INVALID_TARGET", "A velocity is from 0 to 1.", "value");
        if (! stepVelSet (l, step, (float) (double) x)) return fail ("BUSY", "That lane is being recorded into: its steps are not changed until it is let go.", "lane");
        var a2 = newObject(); obj (a2).setProperty ("target", "step:" + String (lanes()[(size_t) l].slug) + ":" + String (step) + ":velocity");
        return authoringDoneWith (authoringDo ("getParameter", a2));
    }
    if (op == "setPattern")
    {
        // a lane's whole pattern, as a snapshot keeps one. A structural change: not while a macro is being taught.
        const int l = laneOfSlug (args.getProperty ("lane", "").toString());
        if (l < 0) return fail ("INVALID_TARGET", "No lane is called " + args.getProperty ("lane", "").toString() + ".", "lane");
        if (learning >= 0) return fail ("NOT_LEARNABLE", "A pattern put in whole is not something a macro learns (it learns steps' velocities: setStepVelocity). Finish or cancel the macro being taught first.", "pattern");
        const var pv = args.getProperty ("pattern", var());
        if (! pv.isObject() || ! pv.getProperty ("steps", var()).isArray()) return fail ("INVALID_TARGET", "A pattern is { length, steps: [...] } as FORMAT.md has it.", "pattern");
        const int len = (int) pv.getProperty ("length", 0);
        if (len < 1 || len > kMaxSteps) return fail ("INVALID_TARGET", "A pattern's length is 1 to " + String (kMaxSteps) + ".", "pattern.length");
        if (laneRecHeld (l)) return fail ("BUSY", "That lane is being recorded into.", "lane");
        setPattern (l, testPatternFrom (pv, lanes()[(size_t) l].octave));
        return done();
    }

    // ---- the faders and the stack knobs
    if (op == "setFader")
    {
        int f = 0;
        if (! faderOf (f)) return error;
        const var x = args.getProperty ("value", var());
        if (! (x.isDouble() || x.isInt() || x.isInt64()) || (double) x < 0.0 || (double) x > 1.0) return fail ("INVALID_TARGET", "A fader is from 0 to 1.", "value");
        if (learning == f) return fail ("BUSY", "This fader's macro is being taught: it stands at full until it is captured or cancelled.", "fader");
        turnSnapKnob (f, (float) (double) x);
        var r = newObject(); obj (r).setProperty ("fader", f + 1); obj (r).setProperty ("value", engine.target (cx::kSnap + f));
        return done (r);
    }
    if (op == "setStackKnob")
    {
        const int k = (int) args.getProperty ("position", -1);
        if (! isStack (k)) return fail ("INVALID_TARGET", "\"position\" is a stack knob's place among the module's sixteen (the catalog's modulePositions).", "position");
        const var x = args.getProperty ("value", var());
        if (! (x.isDouble() || x.isInt() || x.isInt64()) || (double) x < 0.0 || (double) x > 1.0) return fail ("INVALID_TARGET", "A knob is from 0 to 1.", "value");
        turnSnapKnob (k, (float) (double) x);
        var r = newObject(); obj (r).setProperty ("position", k); obj (r).setProperty ("value", engine.target (cx::kSnap + k));
        return done (r);
    }

    // ---- LEARN
    if (op == "learnBegin")
    {
        int f = 0, s = 0;
        if (! faderOf (f) || ! slotOf (f, s)) return error;
        if (learning >= 0) return fail ("BUSY", "Fader " + String (learning + 1) + "'s macro is being taught. Capture or cancel it first.", "fader");
        const String mode = args.getProperty ("mode", "new").toString();
        if (mode != "new" && mode != "extend") return fail ("INVALID_TARGET", "\"mode\" is \"new\" (the macro begins with nothing) or \"extend\" (what it has is kept and added to).", "mode");
        if (s != bankUp[(size_t) f] && ! macroToSlot (f, s)) return fail ("BUSY", "That slot could not be brought up.", "slot");
        if (mode == "new" && knobs[(size_t) f].tied()) knobClear (f, false);
        learnBegin (f);
        if (learning != f) return fail ("BUSY", "LEARN did not begin.", "fader");
        var r = authoringMacro (f, bankUp[(size_t) f]);
        obj (r).setProperty ("learning", true);
        return done (r);
    }
    if (op == "learnState")
    {
        var r = newObject();
        obj (r).setProperty ("learning", learning >= 0);
        if (learning >= 0) { obj (r).setProperty ("fader", learning + 1); obj (r).setProperty ("slot", bankUp[(size_t) learning] + 1); obj (r).setProperty ("moves", learnMoves()); }
        return done (r, false);
    }
    if (op == "learnCapture")
    {
        if (learning < 0) return fail ("INVALID_TARGET", "No macro is being taught.", "op");
        const int f = learning, moved = learnMoves();
        learnKeep();
        var r = authoringMacro (f, bankUp[(size_t) f]);
        obj (r).setProperty ("moves", moved);
        return done (r);
    }
    if (op == "learnCancel")
    {
        if (learning < 0) return done (var(), false);
        learnDrop();
        return done();
    }

    // ---- a macro as it stands
    if (op == "activateMacroSlot")
    {
        int f = 0, s = 0;
        if (! faderOf (f) || ! slotOf (f, s)) return error;
        if (learning == f) return fail ("BUSY", "This fader's macro is being taught.", "fader");
        if (s != bankUp[(size_t) f] && ! macroToSlot (f, s)) return fail ("BUSY", "That slot could not be brought up.", "slot");
        return done (authoringMacro (f, s));
    }
    if (op == "setMacro")
    {
        // its name, its depth
        int f = 0, s = 0;
        if (! faderOf (f) || ! slotOf (f, s)) return error;
        if (s != bankUp[(size_t) f]) return fail ("INVALID_TARGET", "A macro is changed where it stands: bring its slot up first (activateMacroSlot).", "slot");
        if (args.hasProperty ("name")) { knobs[(size_t) f].name = args.getProperty ("name", "").toString().trim().toUpperCase().substring (0, 24); touch(); if (onChange) onChange(); }
        if (args.hasProperty ("depth"))
        {
            const double d = (double) args.getProperty ("depth", 1.0);
            if (! std::isfinite (d) || d < 0.0 || d > 1.0) return fail ("INVALID_TARGET", "A macro's depth is from 0 to 1.", "depth");
            knobs[(size_t) f].depth = (float) d;
            applyMorph (0.0); touch();
        }
        return done (authoringMacro (f, s));
    }
    if (op == "setMacroTie" || op == "removeMacroTie")
    {
        int f = 0, s = 0;
        if (! faderOf (f) || ! slotOf (f, s)) return error;
        if (s != bankUp[(size_t) f]) return fail ("INVALID_TARGET", "A macro is changed where it stands: bring its slot up first (activateMacroSlot).", "slot");
        if (learning == f) return fail ("BUSY", "This fader's macro is being taught.", "fader");
        const String target = args.getProperty ("target", "").toString();
        const var m = authoringMacro (f, s);
        int at = -1;
        if (auto* ts = m.getProperty ("ties", var()).getArray()) for (auto& t : *ts) if (t.getProperty ("target", "").toString() == target) at = (int) t.getProperty ("index", -1);
        const PileAt pile { 3, moduleIndex(), f };
        if (op == "removeMacroTie")
        {
            if (at < 0) return fail ("INVALID_TARGET", "This macro has no tie to " + target + ".", "target");
            if (! tieDrop (pile, at)) return fail ("BUSY", "The tie could not be taken out.", "target");
            return done (authoringMacro (f, s));
        }
        const double amt = (double) args.getProperty ("amount", 0.0);
        // its shape (FORMAT.md). Not said: a tie that is there keeps the one it has; null: a plain line again
        MacroShape shape; const bool shaped = args.hasProperty ("shape");
        if (shaped) if (const auto why = MacroShape::read (args["shape"], shape); why.isNotEmpty()) return fail ("INVALID_TARGET", "The shape cannot be used: " + why + ".", "shape");
        if (! std::isfinite (amt) || amt < -1.0 || amt > 1.0 || (std::abs (amt) < 0.005 && std::abs (shape.from) < 0.005f)) return fail ("INVALID_TARGET", "A tie's amount is how far the full turn takes its target, from -1 to 1 of its travel, and never nothing (take the tie out instead).", "amount");
        if (at < 0)
        {
            // a new tie, written as LEARN would have written it
            AuthorTarget t;
            if (! authoringTarget (target, t, error)) return error;
            auto& kn = knobs[(size_t) f];
            if (t.what == 1)
            {
                if (! reaches (engine, t.ctl)) return fail ("NOT_LEARNABLE", authoringCtlVar (t.ctl, false).getProperty ("notLearnableReason", "A macro does not reach this.").toString(), "target");
                kn.links.push_back ({ t.ctl, (float) amt, shape });
            }
            else if (t.what == 2)
            {
                int expect = -1;
                if (engine.cfgParam (t.place, t.cfgId, expect) < 0) return fail ("NOT_LEARNABLE", "This CONFIG value is not one a macro reaches (a menu, a switch, a panel knob's own, a model, a file or a pattern).", "target");
                auto c = cfgLinkOf (t.place, t.cfgId); c.amount = (float) amt; c.shape = shape;
                kn.cfg.push_back (c);
            }
            else
            {
                MacroKnob::CfgLink c; c.kind = MacroKnob::kStepVel; c.lane = lanes()[(size_t) t.lane].slug; c.slot = t.step; c.id = "vel"; c.amount = (float) amt; c.shape = shape;
                kn.cfg.push_back (c);
            }
            applyMorph (0.0); touch();
            if (onChange) onChange();
            return done (authoringMacro (f, s));
        }
        if (shaped) tieShape (pile, at, shape, (float) amt);
        else tieSet (pile, at, juce::roundToInt (amt * 100.0));       // (false where it is that already)
        return done (authoringMacro (f, s));
    }
    if (op == "clearMacro")
    {
        int f = 0, s = 0;
        if (! faderOf (f) || ! slotOf (f, s)) return error;
        if (learning == f) return fail ("BUSY", "This fader's macro is being taught.", "fader");
        if (s != bankUp[(size_t) f]) return fail ("INVALID_TARGET", "A macro is cleared where it stands: bring its slot up first (activateMacroSlot).", "slot");
        knobClear (f, false);
        return done (authoringMacro (f, s));
    }

    // ---- a stack knob's stops
    if (op == "setStackStops")
    {
        const int k = (int) args.getProperty ("position", -1);
        if (! isStack (k)) return fail ("INVALID_TARGET", "\"position\" is a stack knob's place among the module's sixteen (the catalog's modulePositions).", "position");
        auto* stops = args.getProperty ("stops", var()).getArray();
        if (stops == nullptr) return fail ("INVALID_TARGET", "\"stops\" is a list of { snapshotUid, scope, takeNotes, blendInstrument }.", "stops");
        if (stops->size() > Engine::KnobLaw::kNodes) return fail ("QUEUE_FULL", "A stack knob holds at most " + String ((int) Engine::KnobLaw::kNodes) + " stops.", "stops");
        std::vector<std::pair<juce::int64, juce::uint32>> made;
        for (int i = 0; i < stops->size(); ++i)
        {
            const var& st = stops->getReference (i);
            juce::int64 id = 0; juce::uint32 mask = 0;
            if (! snapOf (st.getProperty ("snapshotUid", ""), id, "stops[" + String (i) + "].snapshotUid")) return error;
            if (! authoringMask (st, mask, error)) return error;
            made.push_back ({ id, mask });
        }
        knobClear (k, false);
        for (size_t i = 0; i < made.size(); ++i)
        {
            if (! stackAdd (k, made[i].first, made[i].second & kAllLanes)) return fail ("BUSY", "Stop " + String ((int) i + 1) + " could not be added.", "stops", var(), false);
            stackLanes (k, (int) i, made[i].second);
        }
        if (args.hasProperty ("name")) { knobs[(size_t) k].name = args.getProperty ("name", "").toString().trim().toUpperCase().substring (0, 24); touch(); if (onChange) onChange(); }
        var a2 = newObject();
        return authoringDoneWith (authoringDo ("getModule", a2));
    }

    // ---- the draft's own snapshots
    if (op == "capture")
    {
        // the rig as it stands under the macros and the stacks (what a recall would bring back), as a snapshot of this draft
        if (learning >= 0) return fail ("BUSY", "A macro is being taught: what would be captured is its endpoint, not the sound under it. Capture or cancel the macro first.", "op");
        // (a snapshot taken on the panel holds what is heard, a fader's push with it. Recalled under the same macro, that
        // push would be there twice: here the faders are put down for the taking, and back where they stood. "asHeard": true
        // takes it as the panel would.)
        std::array<float, kMacroKnobs> stood {};
        const bool under = ! (bool) args.getProperty ("asHeard", false);
        if (under) for (int f = 0; f < kMacroKnobs; ++f) { stood[(size_t) f] = engine.target (cx::kSnap + f); if (stood[(size_t) f] != 0.0f) turnSnapKnob (f, 0.0f); }
        // (a draft made again from what was asked of it, CueRig's replay: the snapshot it took then has the id it had)
        if (const auto asId = args.getProperty ("asId", "").toString().getLargeIntValue(); asId > 1000000 && findSnap (asId) == nullptr) takeIdNext = asId;
        const auto id = take();
        takeIdNext = 0;
        if (under) for (int f = 0; f < kMacroKnobs; ++f) if (stood[(size_t) f] != 0.0f) turnSnapKnob (f, stood[(size_t) f]);
        const String name = args.getProperty ("name", "").toString().trim();
        if (name.isNotEmpty()) rename (id, name.substring (0, 32).toUpperCase());
        var r = newObject();
        obj (r).setProperty ("uid", uidOf (id));
        obj (r).setProperty ("asId", String (id));
        if (const auto* s = findSnap (id)) obj (r).setProperty ("name", s->name);
        return done (r);
    }
    if (op == "recall")
    {
        juce::int64 id = 0;
        if (! snapOf (args.getProperty ("snapshotUid", ""), id, "snapshotUid")) return error;
        if (learning >= 0) return fail ("BUSY", "A macro is being taught on the sound as it stands: a recall would change what it is measured from. Capture or cancel it first.", "op");
        juce::uint32 mask = kAllLanes;
        if (args.hasProperty ("scope") && ! authoringMask (args, mask, error)) return error;
        recallOver (id, 0.0, (bool) args.getProperty ("notes", true), mask & kAllLanes);
        return done();
    }
    if (op == "export")
    {
        String why;
        const var bundle = exchangeExport (args.getProperty ("roots", var()), why);
        if (why.isNotEmpty()) return fail ("INVALID_TARGET", why, "roots");
        return done (bundle, false);
    }
    return fail ("UNSUPPORTED_CAPABILITY", "This build has no operation called " + op + ".", "op", var(), false);
}

var Session::authoringDoneWith (const var& read)
{
    if (! (bool) read.getProperty ("ok", false)) return read;
    return done (read.getProperty ("result", var()));
}

// ------------------------------------------------------------------------------------------------- a draft's rig
namespace
{
void knobSnapsOf (const var& knob, std::vector<juce::int64>& out)
{
    if (auto* a = knob.getProperty ("snaps", var()).getArray()) for (auto& id : *a) out.push_back ((juce::int64) id);
    if (auto* slots = knob.getProperty ("bank", var()).getProperty ("slots", var()).getArray())
        for (auto& sl : *slots) if (sl.getProperty ("knob", var()).isObject()) knobSnapsOf (sl.getProperty ("knob", var()), out);
}
}

// What a draft's rig is given to begin from (CueRig's "draft"): this rig as it stands, as a cue's is (cueState), with the
// module the draft is of and every snapshot that module and the draft's source need. The rest of the library stays here:
// a draft is a copy of what it works on, and nothing else. moduleSpec: "@chassis" (the one loaded, as it stands), "new"
// (an empty one, made here so that it has its name and id before the draft does), or a kept module's id.
var Session::draftState (juce::int64 source, const String& moduleSpec, const String& newName, bool asCopy, String& moduleIdOut, String& error)
{
    error.clear();
    if (findSnap (source) == nullptr) { error = "NO SUCH SNAPSHOT"; return {}; }
    modulesReady();
    var st = cueState (source);
    auto* o = st.getDynamicObject();
    if (o == nullptr) { error = "NO STATE"; return {}; }
    juce::Array<var> mods;
    const var chassisKnobs = moduleKnobsNow();
    String want = moduleSpec == "@chassis" || moduleSpec.isEmpty() ? moduleAt : moduleSpec;
    std::vector<juce::int64> need;
    if (auto* ks = chassisKnobs.getArray()) for (auto& k : *ks) knobSnapsOf (k, need);
    bool found = false;
    for (auto& m : modules)
    {
        const bool here = m.id == moduleAt;
        if (! here && m.id != want) continue;
        var mo = newObject();
        wrapperPut (obj (mo), m.more);
        obj (mo).setProperty ("id", m.id); obj (mo).setProperty ("name", m.name);
        obj (mo).setProperty ("knobs", here ? chassisKnobs : m.knobs);
        obj (mo).setProperty ("motion", here ? moduleMotionNow() : m.motion);
        mods.add (mo);
        if (m.id == want) { found = true; if (auto* ks = m.knobs.getArray()) if (! here) for (auto& k : *ks) knobSnapsOf (k, need); }
    }
    auto freshModuleId = [] { String id ("mod"); juce::Random r; for (int i = 0; i < 13; ++i) id << String::charToString ((juce::juce_wchar) "abcdefghijklmnopqrstuvwxyz0123456789"[r.nextInt (36)]); return id; };
    if (found && asCopy && moduleSpec != "new")
    {
        // a copy of that module, the draft's own from the start: another id, and a name that says whose copy
        for (auto& mo : mods)
            if (mo.getProperty ("id", "").toString() == want)
            {
                var copy = mo.clone();
                want = freshModuleId();
                obj (copy).setProperty ("id", want); obj (copy).removeProperty ("rev");
                const String was = mo.getProperty ("name", "").toString();
                obj (copy).setProperty ("name", newName.trim().isNotEmpty() ? newName.trim().toUpperCase().substring (0, 24) : (was + " COPY").substring (0, 24));
                mods.add (copy);
                break;
            }
    }
    if (moduleSpec == "new")
    {
        var mo = newObject();
        want = freshModuleId();
        juce::Array<var> kn; for (int k = 0; k < 16; ++k) kn.add (knobVar (MacroKnob()));
        obj (mo).setProperty ("id", want); obj (mo).setProperty ("name", newName.trim().isNotEmpty() ? newName.trim().toUpperCase().substring (0, 24) : String ("NEW MODULE"));
        obj (mo).setProperty ("knobs", kn);
        mods.add (mo);
        found = true;
    }
    if (! found) { error = "NO SUCH MODULE"; return {}; }
    moduleIdOut = want;
    o->setProperty ("modules", mods);
    o->setProperty ("moduleAt", moduleAt);
    o->setProperty ("draftModule", want);
    // (what else of the library names snapshots stays here: a draft has no palettes, kept knobs or arrangements of its own)
    for (auto* k : { "stacks", "keptKnobs", "arrangements", "arrangement", "arrangementAt", "performances" }) o->removeProperty (k);
    juce::Array<var> lib;
    if (auto* was = st.getProperty ("library", var()).getArray()) for (auto& s : *was) lib.add (s);     // (NOW, and the source)
    std::set<juce::int64> has { kCueNowId, source };
    for (auto id : need)
        if (has.insert (id).second) if (const auto* s = findSnap (id)) lib.add (written (*s));
    o->setProperty ("library", lib);
    return st;
}

// A draft's rig, given that state: the module the draft is of in its chassis with every knob at rest, and the source
// recalled whole. What sounds is the source snapshot and nothing over it.
void Session::draftBegin (const var& state, juce::int64 source)
{
    if (! state.isObject()) return;
    takeStateForRead (state);
    const String want = state.getProperty ("draftModule", "").toString();
    int index = -1;
    for (int i = 0; i < (int) modules.size(); ++i) if (modules[(size_t) i].id == want) index = i;
    if (index >= 0 && index != moduleIndex()) moduleLoad (index);
    else for (int k = 0; k < 16; ++k) if (! isCorner (k) && engine.target (cx::kSnap + k) != 0.0f) turnSnapKnob (k, 0.0f);
    // (only the draft's own module is the draft's: the other, there so that the state was whole, goes)
    for (int i = (int) modules.size(); --i >= 0;) if (modules[(size_t) i].id != moduleAt) modules.erase (modules.begin() + i);
    if (findSnap (source) != nullptr) recallOver (source, 0.0, true, kAllLanes);
    dirty = false;
}

// snapshots of this library as a draft's rig takes them in (draftTake), each with the definitions it names
var Session::draftSnapshots (const juce::StringArray& uids, String& error) const
{
    juce::Array<var> out;
    for (auto& uid : uids)
    {
        const auto* s = exchangeSnapByUid (uid);
        if (s == nullptr) { error = uid; return {}; }
        const var w = written (*s);
        var defs = newObject();
        if (auto* made = w.getProperty ("made", var()).getDynamicObject())
            for (auto& p : made->getProperties())
            {
                juce::StringArray prints;
                if (p.value.isString()) prints.add (p.value.toString());
                else if (auto* a = p.value.getArray()) { for (auto& x : *a) if (x.isString()) prints.add (x.toString()); }
                else if (auto* po = p.value.getDynamicObject()) { for (auto& q : po->getProperties()) if (q.value.isString()) prints.add (q.value.toString()); }
                for (auto& pr : prints) if (const var d = definition (pr); d.isObject()) obj (defs).setProperty (juce::Identifier (pr), d);
            }
        var one = newObject();
        obj (one).setProperty ("snapshot", w); obj (one).setProperty ("defs", defs);
        out.add (one);
    }
    return var (out);
}

int Session::draftTake (const var& list)
{
    int n = 0;
    if (auto* a = list.getArray())
        for (auto& one : *a)
            if (takeFromLibrary (one.getProperty ("snapshot", var()), one.getProperty ("snapshot", var()).getProperty ("name", "").toString(), one.getProperty ("defs", var())) != 0) ++n;
    return n;
}

// ------------------------------------------------------------------------------------------------- the library's lock
// One writer to a library at a time. The instrument holds this while it has the library open; a command that would write
// to it (--authoring import) takes it for as long as it writes, and is turned away while the instrument has it.
juce::String Session::libraryLockName (const juce::File& dir)
{
    return "sf000-library-" + juce::SHA256 (dir.getFullPathName().toUTF8()).toHexString().substring (0, 16);
}

// ------------------------------------------------------------------------------------------------- the command line
// SF-000 --authoring <command> ...: one JSON document on the standard output, and what happened in how it ends:
//   0 done    1 not a command (how to ask is printed)    2 the file is not sound, or would not go in whole
//   3 the library is open in a running SF-000 (ask that one: the bridge)    4 a file could not be read or written
// docs/authoring/CLI.md says each in full.
int authoringFixtures (const juce::File& outDir);

int authoringCli (const juce::StringArray& args)
{
    const int at = args.indexOf ("--authoring");
    const String cmd = at + 1 < args.size() ? args[at + 1] : String();
    auto optAfter = [&] (const char* name) { const int i = args.indexOf (name); return i >= 0 && i + 1 < args.size() ? args[i + 1].unquoted() : String(); };
    auto put = [] (const var& v) { std::printf ("%s\n", juce::JSON::toString (v).toRawUTF8()); std::fflush (stdout); };
    auto problem = [&] (int code, const char* error, const String& message)
    {
        var e = newObject(); obj (e).setProperty ("code", error); obj (e).setProperty ("message", message);
        juce::Array<var> errs; errs.add (e);
        var o = newObject(); obj (o).setProperty ("ok", false); obj (o).setProperty ("errors", errs);
        put (o);
        return code;
    };
    static const char* const usage =
        "SF-000 --authoring catalog  [--library DIR] [--out FILE]\n"
        "SF-000 --authoring list     [--library DIR]\n"
        "SF-000 --authoring validate FILE [--library DIR] [--on-conflict fail|copy|replace] [--expect ID=REV ...]\n"
        "SF-000 --authoring export   OUT.sf000|OUT.sf000.zip|OUT.sf000.json --root KIND:ID [--root KIND:ID ...] [--library DIR]\n"
        "SF-000 --authoring import   FILE [--library DIR] [--on-conflict fail|copy|replace] [--expect ID=REV ...]\n"
        "SF-000 --authoring bridge   (where the running instrument's bridge is: docs/authoring/QUICKSTART.md)\n"
        "SF-000 --authoring open     (the reference tool's page, opened in the browser and let in)\n"
        "SF-000 --authoring fixtures DIR  (the example files of authoring/fixtures, made again)\n"
        "KIND: snapshot (ID its uid), macro, stack, palette, module (ID, or @chassis), arrangement (ID, or @page), performance.\n"
        "Ends 0 done, 1 not a command, 2 not sound, 3 the library is open in a running SF-000, 4 a file could not be read or written.\n";
    if (cmd == "bridge")
    {
        const auto f = Session::homeDir().getChildFile ("authoring").getChildFile ("bridge.json");
        const var v = juce::JSON::parse (f.loadFileAsString());
        if (! v.isObject()) return problem (3, "AUDIO_UNAVAILABLE", "No SF-000 with its bridge up was found (no " + f.getFullPathName() + "). Start the instrument first.");
        var o = newObject();
        obj (o).setProperty ("ok", true); obj (o).setProperty ("url", "http://127.0.0.1:" + v.getProperty ("port", 0).toString() + "/"); obj (o).setProperty ("port", v.getProperty ("port", 0));
        obj (o).setProperty ("file", f.getFullPathName());
        put (o);
        return 0;
    }
    if (cmd == "open")
    {
        // the reference tool's page opened in the browser, let in: this program lets itself in by the file's secret, asks the
        // instrument for a page's secret (good once, for a minute), and opens the page with it
        const auto f = Session::homeDir().getChildFile ("authoring").getChildFile ("bridge.json");
        const var v = juce::JSON::parse (f.loadFileAsString());
        if (! v.isObject()) return problem (3, "AUDIO_UNAVAILABLE", "No SF-000 with its bridge up was found (no " + f.getFullPathName() + "). Start the instrument first.");
        const String base = "http://127.0.0.1:" + v.getProperty ("port", 0).toString();
        auto post = [&] (const String& path, const String& body, const String& token)
        {
            String headers = "Content-Type: application/json";
            if (token.isNotEmpty()) headers << "\r\nAuthorization: Bearer " << token;
            auto in = juce::URL (base + path).withPOSTData (body).createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inPostData).withExtraHeaders (headers).withConnectionTimeoutMs (4000));
            return in != nullptr ? juce::JSON::parse (in->readEntireStreamAsString()) : var();
        };
        var secret = newObject(); obj (secret).setProperty ("secret", v.getProperty ("nativeSecret", ""));
        const var paired = post ("/api/v1/pair", juce::JSON::toString (secret, true), {});
        const var launch = post ("/api/v1/launch", "{}", paired.getProperty ("token", "").toString());
        const String url = launch.getProperty ("url", "").toString();
        if (url.isEmpty()) return problem (3, "AUDIO_UNAVAILABLE", "The instrument's bridge did not answer at " + base + ".");
        const bool opened = juce::URL (url).launchInDefaultBrowser();
        var o = newObject(); obj (o).setProperty ("ok", opened); obj (o).setProperty ("url", base + "/"); obj (o).setProperty ("opened", opened);
        put (o);
        return opened ? 0 : 4;
    }
    if (cmd == "fixtures")
    {
        if (at + 2 >= args.size()) { std::printf ("%s", usage); return 1; }
        return authoringFixtures (juce::File::getCurrentWorkingDirectory().getChildFile (args[at + 2].unquoted()));
    }
    if (cmd != "catalog" && cmd != "list" && cmd != "validate" && cmd != "export" && cmd != "import") { std::printf ("%s", usage); return 1; }

    const juce::File libDir = optAfter ("--library").isNotEmpty() ? juce::File::getCurrentWorkingDirectory().getChildFile (optAfter ("--library")) : Session::libraryDir();
    const juce::File stateF = libDir.getChildFile ("session.json");
    var options = newObject();
    if (const String oc = optAfter ("--on-conflict"); oc.isNotEmpty())
    {
        if (oc != "fail" && oc != "copy" && oc != "replace") { std::printf ("%s", usage); return 1; }
        obj (options).setProperty ("onConflict", oc);
    }
    {
        var expected = newObject(); bool any = false;
        for (int i = 0; i + 1 < args.size(); ++i)
            if (args[i] == "--expect") { const String e = args[i + 1].unquoted(); if (e.contains ("=")) { obj (expected).setProperty (juce::Identifier (e.upToLastOccurrenceOf ("=", false, false)), e.fromLastOccurrenceOf ("=", false, false).getIntValue()); any = true; } }
        if (any) obj (options).setProperty ("expected", expected);
    }

    // The library as it was last saved, read and not written: a rig with no file of its own, given the file's content
    // (as the cue's rig is). A library that is open in the instrument is read as it was last written there.
    auto readOnly = [&] (Engine& e) -> std::unique_ptr<Session>
    {
        Session::placeForRig (libDir);
        auto ses = std::make_unique<Session> (e, false);
        if (stateF.existsAsFile()) { const var root = juce::JSON::parse (stateF.loadFileAsString()); if (root.isObject()) ses->takeStateForRead (root); }
        return ses;
    };

    if (cmd == "catalog")
    {
        Engine e; e.prepare (48000.0, 256);
        auto ses = readOnly (e);
        const var cat = ses->authoringCatalog (true);
        if (const String out = optAfter ("--out"); out.isNotEmpty())
        {
            const auto f = juce::File::getCurrentWorkingDirectory().getChildFile (out);
            if (! f.replaceWithText (juce::JSON::toString (cat))) return problem (4, "PERSISTENCE_FAILED", "Could not write " + f.getFullPathName() + ".");
            var o = newObject(); obj (o).setProperty ("ok", true); obj (o).setProperty ("file", f.getFullPathName());
            obj (o).setProperty ("parameters", cat.getProperty ("parameters", var()).size()); obj (o).setProperty ("fingerprint", cat.getProperty ("fingerprint", var()));
            put (o);
        }
        else put (cat);
        return 0;
    }
    if (cmd == "list")
    {
        Engine e; e.prepare (48000.0, 256);
        auto ses = readOnly (e);
        var o = ses->exchangeList();
        obj (o).setProperty ("ok", true); obj (o).setProperty ("library", libDir.getFullPathName());
        put (o);
        return 0;
    }
    if (cmd == "export")
    {
        const String outName = at + 2 < args.size() ? args[at + 2].unquoted() : String();
        juce::Array<var> roots;
        for (int i = 0; i + 1 < args.size(); ++i)
            if (args[i] == "--root")
            {
                const String r = args[i + 1].unquoted();
                var ro = newObject(); obj (ro).setProperty ("kind", r.upToFirstOccurrenceOf (":", false, false)); obj (ro).setProperty ("id", r.fromFirstOccurrenceOf (":", false, false));
                roots.add (ro);
            }
        if (outName.isEmpty() || outName.startsWith ("--") || roots.isEmpty()) { std::printf ("%s", usage); return 1; }
        Engine e; e.prepare (48000.0, 256);
        auto ses = readOnly (e);
        String why;
        const var bundle = ses->exchangeExport (var (roots), why);
        if (why.isNotEmpty()) return problem (2, "INVALID_TARGET", why);
        const auto f = juce::File::getCurrentWorkingDirectory().getChildFile (outName);
        bool wrote = false;
        // (a name ending .json is the file alone; any other is the bundle with its audio: .sf000, .sf000.zip)
        const bool asZip = ! f.getFileName().endsWithIgnoreCase (".json");
        if (asZip) wrote = ses->exchangeWriteZip (bundle, f, why);
        else wrote = f.replaceWithText (juce::JSON::toString (bundle));
        if (! wrote) return problem (4, "PERSISTENCE_FAILED", why.isNotEmpty() ? why : "Could not write " + f.getFullPathName() + ".");
        var o = newObject();
        obj (o).setProperty ("ok", true); obj (o).setProperty ("file", f.getFullPathName()); obj (o).setProperty ("bundleId", bundle.getProperty ("bundleId", var()));
        obj (o).setProperty ("snapshots", bundle.getProperty ("native", var()).getProperty ("library", var()).size());
        obj (o).setProperty ("assets", bundle.getProperty ("assets", var()));
        obj (o).setProperty ("requires", bundle.getProperty ("requires", var()));
        if (! asZip && bundle.getProperty ("assets", var()).size() > 0)
            obj (o).setProperty ("note", "A .json holds no audio: the files listed in \"assets\" must be beside it at those paths, or already in the library it goes into. A .sf000.zip carries them.");
        put (o);
        return 0;
    }
    // validate, import
    const String inName = at + 2 < args.size() ? args[at + 2].unquoted() : String();
    if (inName.isEmpty() || inName.startsWith ("--")) { std::printf ("%s", usage); return 1; }
    const auto inFile = juce::File::getCurrentWorkingDirectory().getChildFile (inName);
    juce::File assetsRoot; String why;
    const var bundle = Session::exchangeReadFile (inFile, assetsRoot, why);
    auto tidy = [&] { if (assetsRoot.getFileName().startsWith ("sf000-exchange-")) assetsRoot.deleteRecursively(); };
    if (! bundle.isObject()) { tidy(); return problem (inFile.existsAsFile() ? 2 : 4, inFile.existsAsFile() ? "INVALID_TARGET" : "PERSISTENCE_FAILED", why.isNotEmpty() ? why : "Could not read " + inFile.getFullPathName() + "."); }
    if (cmd == "validate")
    {
        Engine e; e.prepare (48000.0, 256);
        auto ses = readOnly (e);
        const var plan = ses->exchangePlan (bundle, assetsRoot, options);
        tidy();
        put (plan);
        return (bool) plan.getProperty ("ok", false) ? 0 : 2;
    }
    // import: the one command here that writes
    juce::InterProcessLock lock (Session::libraryLockName (libDir));
    if (! lock.enter (0))
    {
        tidy();
        return problem (3, "BUSY", "This library is open in a running SF-000. A library has one writer: import through that instrument (its bridge: docs/authoring/PROTOCOL.md, POST /api/v1/library/import), or quit it first.");
    }
    int ended = 0;
    {
        libDir.createDirectory();
        Session::stateFileForTests = stateF;
        Engine e; e.prepare (48000.0, 256);
        Session ses (e, true);
        const var result = ses.exchangeImport (bundle, assetsRoot, options);
        put (result);
        ended = (bool) result.getProperty ("applied", false) ? ((bool) result.getProperty ("persisted", false) ? 0 : 4) : 2;
    }
    Session::stateFileForTests = juce::File();
    lock.exit();
    tidy();
    return ended;
}

// ------------------------------------------------------------------------------------------------- the fixtures
// SF-000 --authoring fixtures DIR: six exchange files a tool's maker can read and try things on, made by the instrument
// itself through the same operations a tool uses, with the catalog they were made against and, for each of a few files
// that are wrong on purpose, what the instrument says of it. docs/authoring/README.md says what each is.
int authoringFixtures (const juce::File& outDir)
{
    const auto work = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("sf000_fixtures_" + String (juce::Random::getSystemRandom().nextInt (1 << 30)));
    work.deleteRecursively(); work.createDirectory();
    outDir.createDirectory();
    int bad = 0;
    auto say = [&bad] (bool ok, const String& what) { std::printf ("  %s: %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); if (! ok) ++bad; };
    auto args = [] (std::initializer_list<std::pair<const char*, var>> kv) { var o = newObject(); for (auto& p : kv) obj (o).setProperty (p.first, p.second); return o; };
    auto root = [&] (const char* kind, const String& id) { return args ({ { "kind", kind }, { "id", id } }); };
    var expected = newObject();
    juce::StringArray made;
    const auto libDir = work.getChildFile ("library");
    libDir.createDirectory();
    libDir.getChildFile ("library-id.txt").replaceWithText ("f1c7a5e5f1c7a5e5");      // (the fixtures' library is always this one: their snapshots' uids do not change from one making to the next)
    Session::stateFileForTests = libDir.getChildFile ("session.json");
    var bundle1, bundle4, bundle5;
    {
        Engine e; e.prepare (48000.0, 256);
        Session ses (e, true);
        auto run = [&] (const char* op, const var& a) { const var r = ses.authoringDo (op, a); if (! (bool) r.getProperty ("ok", false)) { say (false, String (op) + ": " + r.getProperty ("error", var()).getProperty ("message", "").toString()); } return r.getProperty ("result", var()); };
        auto lane = [] (const char* slug) { return laneOfSlug (slug); };
        const int kick = lane ("kick"), hat = lane ("closed_hat"), ohat = lane ("open_hat"), clap = lane ("clap"), bass = lane ("bass");
        // a short, plain loop made of the instrument's own sounds: no samples but the one transition, which is made here
        {
            Pattern k; k.length = 16; for (int i = 0; i < 16; i += 4) k.steps[(size_t) i].on = true;
            ses.setPattern (kick, k);
            Pattern h; h.length = 16; for (int i = 0; i < 16; i += 4) h.steps[(size_t) (i + 2)].on = true;      // (the off-beats; steps 1, 5, 9, 13 are dark)
            h.steps[6].on = false; h.steps[6].vel = 0.8f;                                                  // (dark, and waiting: a macro brings it in)
            ses.setPattern (hat, h);
            Pattern c; c.length = 16; c.steps[4].on = true; c.steps[12].on = true;
            ses.setPattern (clap, c);
            Pattern b; b.length = 16;
            const int notes[8] = { 0, 0, 3, 0, 7, 0, 10, 7 };
            for (int i = 0; i < 16; i += 2) { auto& st = b.steps[(size_t) i]; st.on = true; st.note = notes[i / 2]; st.octave = lanes()[(size_t) bass].octave; st.vel = i % 4 == 0 ? 0.9f : 0.6f; }
            b.steps[5].on = false; b.steps[5].note = 5; b.steps[5].octave = lanes()[(size_t) bass].octave + 1;   // (a dark step that holds a note an octave up)
            ses.setPattern (bass, b);
            for (int l = 0; l < kLanes; ++l) if (l != kick && l != hat && l != clap && l != bass) ses.setPattern (l, Pattern());
        }
        run ("setParameter", args ({ { "target", "ctl:bass.sy_cutoff" }, { "value", 0.45 } }));
        // MOTION 1 on the bass, with a wave, a rate and a target, and no amount yet: fixture 2's macro brings the amount up
        for (auto& kv : std::initializer_list<std::pair<const char*, const char*>> { { "m1_src", "SINE" }, { "m1_rate", "1/4" }, { "m1_target", "CUTOFF" } })
            run ("setParameter", args ({ { "target", String ("cfg:lane:bass:0:") + kv.first }, { "choice", kv.second } }));
        auto takeAs = [&] (juce::int64 id, const char* name) { ses.takeIdNext = id; const auto got = ses.take(); ses.takeIdNext = 0; ses.rename (got, name); return ses.uidOf (got); };
        const String uidA = takeAs (1800000000001, "FX BASE");
        run ("setParameter", args ({ { "target", "ctl:bass.sy_cutoff" }, { "value", 0.8 } }));
        run ("setParameter", args ({ { "target", "ctl:closed_hat.level" }, { "value", 0.8 } }));
        { Pattern o; o.length = 16; o.steps[2].on = true; o.steps[10].on = true; ses.setPattern (ohat, o); }
        const String uidB = takeAs (1800000000002, "FX BRIGHT");
        { Pattern k; k.length = 16; k.steps[0].on = true; k.steps[10].on = true; ses.setPattern (kick, k); }
        run ("setParameter", args ({ { "target", "ctl:bass.sy_cutoff" }, { "value", 0.2 } }));
        const String uidC = takeAs (1800000000003, "FX SPARSE");
        run ("recall", args ({ { "snapshotUid", uidA } }));

        auto out = [&] (const String& name, const juce::Array<var>& roots, var* keep = nullptr)
        {
            String why;
            const var b = ses.exchangeExport (var (roots), why);
            const auto f = outDir.getChildFile (name + ".sf000.zip");
            f.deleteFile();
            const bool wrote = why.isEmpty() && ses.exchangeWriteZip (b, f, why);
            say (wrote, name + ".sf000.zip" + (why.isNotEmpty() ? " (" + why + ")" : String()));
            if (keep != nullptr) *keep = b;
            made.add (name + ".sf000.zip");
        };
        auto tie = [&] (int fader, const String& target, double amount) { run ("setMacroTie", args ({ { "fader", fader }, { "target", target }, { "amount", amount } })); };
        auto name = [&] (int fader, const char* n) { run ("setMacro", args ({ { "fader", fader }, { "name", n } })); };

        // 1. one macro, one clearly heard thing: the bass lane's FILTER turned down (a low-pass closing)
        ses.moduleNew ("FX1 FILTER");
        tie (1, "ctl:bass.filter", -0.40); name (1, "FILTER DOWN");
        out ("01-filter-macro", { root ("module", "@chassis"), root ("snapshot", uidA) }, &bundle1);
        // 2. a macro on a CONFIG value: MOTION 1's AMOUNT on the bass, whose wave, rate and target the snapshot sets
        ses.moduleNew ("FX2 MOTION");
        tie (1, "cfg:lane:bass:0:m1_depth", 0.40); name (1, "MOTION UP");
        out ("02-config-motion-macro", { root ("module", "@chassis"), root ("snapshot", uidA) });
        // 3. a macro on steps' velocities: a dark closed-hat step brought in, and a lit one taken out
        ses.moduleNew ("FX3 HAT IN");
        tie (1, "step:closed_hat:6:velocity", 0.80); tie (1, "step:closed_hat:10:velocity", -0.75); name (1, "HAT MOVE");
        out ("03-velocity-macro", { root ("module", "@chassis"), root ("snapshot", uidA) });
        // 4. a whole module: four macros to each of the four faders, stack knobs with stops scoped by lane, N and M, MOTION
        ses.moduleNew ("FX4 FULL");
        {
            struct M { const char* name; const char* target; double amount; };
            const M bank[4][4] = {
                { { "FILTER DOWN", "ctl:bass.filter", -0.40 }, { "FILTER UP", "ctl:bass.filter", 0.35 }, { "RES", "ctl:bass.sy_res", 0.40 }, { "BASS OUT", "ctl:bass.level", -0.60 } },
                { { "HAT IN", "step:closed_hat:6:velocity", 0.80 }, { "HAT OUT", "step:closed_hat:10:velocity", -0.75 }, { "KICK OUT", "step:kick:8:velocity", -0.75 }, { "CLAP IN", "step:clap:14:velocity", 0.70 } },
                { { "MOTION UP", "cfg:lane:bass:0:m1_depth", 0.40 }, { "DUB", "ctl:closed_hat.send_a", 0.50 }, { "SPACE", "ctl:clap.send_b", 0.50 }, { "DRIVE", "ctl:bus.drive", 0.40 } },
                { { "HATS UP", "ctl:closed_hat.level", 0.20 }, { "LOW CUT", "ctl:kick.eq_low", -0.40 }, { "GROOVE", "ctl:closed_hat.groove_amount", 0.30 }, { "WIDTH", "ctl:bass.pk_width", 0.30 } } };
            for (int f = 0; f < 4; ++f)
                for (int s = 3; s >= 0; --s)       // (the first slot last: it is the one left up)
                {
                    run ("activateMacroSlot", args ({ { "fader", f + 1 }, { "slot", s + 1 } }));
                    tie (f + 1, bank[f][s].target, bank[f][s].amount); name (f + 1, bank[f][s].name);
                }
            auto stopOf = [&] (const String& uid, std::initializer_list<const char*> ls, bool n, bool m, bool returns = false, bool bus = false)
            {
                var st = args ({ { "snapshotUid", uid }, { "takeNotes", n }, { "blendInstrument", m } });
                if (ls.size() > 0 || returns || bus) { juce::Array<var> names; for (auto* l : ls) names.add (l); obj (st).setProperty ("scope", args ({ { "lanes", var (names) }, { "returns", returns }, { "bus", bus } })); }
                return st;
            };
            juce::Array<var> s1 { stopOf (uidA, {}, false, false), stopOf (uidB, { "closed_hat", "open_hat" }, true, false), stopOf (uidC, { "kick" }, true, false) };
            run ("setStackStops", args ({ { "position", 4 }, { "stops", var (s1) }, { "name", "DRUMS" } }));
            juce::Array<var> s2 { stopOf (uidA, { "bass" }, false, false), stopOf (uidB, { "bass" }, false, true), stopOf (uidC, { "bass" }, true, true) };
            run ("setStackStops", args ({ { "position", 5 }, { "stops", var (s2) }, { "name", "BASS" } }));
            juce::Array<var> s3 { stopOf (uidA, {}, false, false, true, true), stopOf (uidB, {}, false, false, true, false) };
            run ("setStackStops", args ({ { "position", 6 }, { "stops", var (s3) }, { "name", "RETURNS" } }));
            // MOTION on the module's own knobs: a slow triangle on fader 1
            run ("setParameter", args ({ { "target", "ctl:" + e.control (cx::mot (0, 0)).id }, { "choice", 2 } }));
            run ("setParameter", args ({ { "target", "ctl:" + e.control (cx::mot (0, 1)).id }, { "choice", 4 } }));
            run ("setParameter", args ({ { "target", "ctl:" + e.control (cx::mot (0, 2)).id }, { "choice", 1 } }));
            run ("setParameter", args ({ { "target", "ctl:" + e.control (cx::mot (0, 3)).id }, { "value", 0.65 } }));
        }
        const String mod4 = ses.moduleAt;
        out ("04-full-module", { root ("module", "@chassis"), root ("snapshot", uidA) }, &bundle4);
        // 5. an arrangement: a snapshot twice, a BREAK of three quarters of a bar, a part that takes two lanes and no notes,
        //    a fill, and a hit of its own (an audio file the bundle carries)
        const auto hitWav = work.getChildFile ("fx-hit.wav");
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (hitWav), 48000.0, 1, 16, {}, 0));
            juce::AudioBuffer<float> buf (1, 12000);
            for (int i = 0; i < 12000; ++i) { const float t = (float) i / 12000.0f; buf.setSample (0, i, 0.5f * std::sin (2.0f * juce::MathConstants<float>::pi * (220.0f - 150.0f * t) * (float) i / 48000.0f) * (1.0f - t) * (1.0f - t)); }
            if (w != nullptr) w->writeFromAudioSampleBuffer (buf, 0, 12000);
        }
        ses.arrsNew ("FX5 ARRANGEMENT");
        const auto idA = ses.exchangeSnapByUid (uidA)->id, idB = ses.exchangeSnapByUid (uidB)->id, idC = ses.exchangeSnapByUid (uidC)->id;
        ses.arrAdd (idA); ses.arrAdd (idB, -1, (1u << hat) | (1u << ohat)); const int br = ses.arrAddBreak (-1, 3); ses.arrAdd (idA); ses.arrAdd (idC, -1, (1u << kick) | (1u << bass));
        ses.arrSet (0, 8, -1); ses.arrSet (1, 8, -1); ses.arrSet (3, 16, -1); ses.arrSet (4, 8, -1);
        ses.arrFillStep (3);
        ses.arrNotes (4, false);
        say (br == 2 && ses.arrTransFile (3, 1, hitWav), "the arrangement's parts, and a hit of a part's own");
        const String arr5 = ses.arrAtId;
        out ("05-arrangement", { root ("arrangement", "@page") }, &bundle5);
        // 6. a performance: where a set begins (a module, an arrangement, a first snapshot, and what the returns and tempo are to be)
        {
            var pf = args ({ { "id", "perf-fx6" }, { "name", "FX6 PERFORMANCE" }, { "rev", 1 }, { "moduleId", mod4 }, { "arrangementId", arr5 }, { "initialSnapshotUid", uidA } });
            obj (pf).setProperty ("context", args ({ { "bpm", 132.0 }, { "returns", args ({ { "dub", "as the first snapshot has it" }, { "space", "REVERB" } }) }, { "note", "A descriptor is kept and carried. No import applies it to a running set." } }));
            ses.performances.push_back (pf);
        }
        out ("06-performance", { root ("performance", "perf-fx6") });
        // the catalog these were made against (a tool with the instrument shut reads targets and scopes from it)
        ses.recallOver (idA, 0.0, true, Session::kAllLanes);
        say (outDir.getChildFile ("catalog.json").replaceWithText (juce::JSON::toString (ses.authoringCatalog (true), true)), "catalog.json");
        juce::ignoreUnused (idC);
    }
    // ---- wrong on purpose, each a .json: what the instrument says of it into a library with nothing in it, and into one that
    //      has the six above
    auto clone = [] (const var& v) { return juce::JSON::parse (juce::JSON::toString (v, true)); };
    std::vector<std::pair<String, var>> wrong;
    { var b = clone (bundle4); if (auto* lib = b.getProperty ("native", var()).getProperty ("library", var()).getArray()) for (int i = lib->size(); --i >= 0;) if (lib->getReference (i).getProperty ("name", "").toString() == "FX BRIGHT") lib->remove (i);
      wrong.push_back ({ "neg-missing-dependency", b }); }
    { var b = clone (bundle1); b.getProperty ("native", var()).getProperty ("library", var())[0].getProperty ("values", var()).getDynamicObject()->setProperty ("bass.sy_cutoff", 0.99);
      wrong.push_back ({ "neg-conflicting-snapshot", b }); }
    { var b = clone (bundle1); b.getProperty ("native", var()).getProperty ("modules", var())[0].getProperty ("knobs", var())[0].getDynamicObject()->setProperty ("depth", 0.5);
      wrong.push_back ({ "neg-conflicting-module", b }); }
    wrong.push_back ({ "neg-missing-asset", clone (bundle5) });       // (the arrangement without its audio beside it)
    { var b = clone (bundle1); b.getProperty ("requires", var()).getProperty ("capabilities", var()).getArray()->add ("motion.future-thing.v9");
      wrong.push_back ({ "neg-unsupported-capability", b }); }
    { var b = clone (bundle5); auto parts = b.getProperty ("native", var()).getProperty ("arrangements", var())[0].getProperty ("arrangement", var()).getProperty ("parts", var());
      parts[0].getDynamicObject()->setProperty ("morph", 3.0); parts[1].getDynamicObject()->setProperty ("fill", 3); parts[2].getDynamicObject()->setProperty ("break", 99);
      if (auto* as = b.getProperty ("assets", var()).getArray()) as->clear();
      parts[3].getDynamicObject()->removeProperty ("hitFile"); parts[3].getDynamicObject()->setProperty ("transHit", 0);
      wrong.push_back ({ "neg-bad-arrangement", b }); }
    // (each a .sf000.zip that holds the file alone, with no audio: small, and read as any bundle is)
    for (auto& w : wrong)
    {
        const auto f = outDir.getChildFile (w.first + ".sf000.zip");
        f.deleteFile();
        juce::ZipFile::Builder zip;
        juce::MemoryBlock text; { const String t = juce::JSON::toString (w.second, true); text.append (t.toRawUTF8(), t.getNumBytesAsUTF8()); }
        zip.addEntry (new juce::MemoryInputStream (text, false), 9, "bundle.sf000.json", juce::Time::getCurrentTime());
        juce::FileOutputStream os (f);
        say (os.openedOk() && zip.writeToStream (os, nullptr), w.first + ".sf000.zip");
    }

    auto codes = [] (const var& plan)
    {
        juce::Array<var> out;
        if (auto* es = plan.getProperty ("errors", var()).getArray()) for (auto& x : *es) { const var c = x.getProperty ("code", ""); if (! out.contains (c)) out.add (c); }
        return var (out);
    };
    for (int pass = 0; pass < 2; ++pass)
    {
        // a library with nothing in it; then one the six have been taken into
        const auto dir = work.getChildFile (pass == 0 ? "fresh" : "with");
        dir.createDirectory();
        Session::stateFileForTests = dir.getChildFile ("session.json");
        Engine e; e.prepare (48000.0, 256);
        Session ses (e, true);
        const char* when = pass == 0 ? "intoAnEmptyLibrary" : "afterTheSixAreImported";
        for (auto& name : made)
        {
            juce::File ar; String why;
            const var b = Session::exchangeReadFile (outDir.getChildFile (name), ar, why);
            const var plan = ses.exchangePlan (b, ar, var());
            var ex = expected.getProperty (juce::Identifier (name), var());
            if (! ex.isObject()) { ex = newObject(); obj (expected).setProperty (juce::Identifier (name), ex); }
            if (pass == 0)
            {
                obj (ex).setProperty ("ok", (bool) plan.getProperty ("ok", false));
                say ((bool) plan.getProperty ("ok", false), name + " would go into an empty library whole");
            }
            else
            {
                const var done = ses.exchangeImport (b, ar, var());
                const var again = ses.exchangePlan (b, ar, var());
                bool allHere = (bool) again.getProperty ("ok", false);
                for (auto* list : { "snapshots", "objects" }) if (auto* a = again.getProperty (list, var()).getArray()) for (auto& x : *a) allHere = allHere && x.getProperty ("action", "").toString() == "reuse";
                say ((bool) done.getProperty ("applied", false) && allHere, name + " is taken in, and a second time changes nothing");
            }
            if (ar.getFileName().startsWith ("sf000-exchange-")) ar.deleteRecursively();
        }
        for (auto& w : wrong)
        {
            juce::File ar; String why;
            const String name = w.first + ".sf000.zip";
            const var b = Session::exchangeReadFile (outDir.getChildFile (name), ar, why);
            const var plan = ses.exchangePlan (b, ar, var());
            if (ar.getFileName().startsWith ("sf000-exchange-")) ar.deleteRecursively();
            var ex = expected.getProperty (juce::Identifier (name), var());
            if (! ex.isObject()) { ex = newObject(); obj (expected).setProperty (juce::Identifier (name), ex); }
            var one = newObject(); obj (one).setProperty ("ok", (bool) plan.getProperty ("ok", false)); obj (one).setProperty ("codes", codes (plan));
            obj (ex).setProperty (when, one);
        }
    }
    obj (expected).setProperty ("_about", "What `SF-000 --authoring validate FILE --library DIR` answers for each file: \"ok\" and the error codes, into an empty library and into one that already holds fixtures 01 to 06. Made by `SF-000 --authoring fixtures`.");
    say (outDir.getChildFile ("expected.json").replaceWithText (juce::JSON::toString (expected)), "expected.json");
    // (what the wrong ones must say, or this build has changed what it refuses)
    auto has = [&] (const char* file, const char* when, const char* code) { return expected.getProperty (juce::Identifier (file), var()).getProperty (when, var()).getProperty ("codes", var()).getArray() != nullptr && expected.getProperty (juce::Identifier (file), var()).getProperty (when, var()).getProperty ("codes", var()).getArray()->contains (code); };
    say (has ("neg-missing-dependency.sf000.zip", "intoAnEmptyLibrary", "MISSING_DEPENDENCY") && ! has ("neg-missing-dependency.sf000.zip", "afterTheSixAreImported", "MISSING_DEPENDENCY")
         && has ("neg-conflicting-snapshot.sf000.zip", "afterTheSixAreImported", "IDENTITY_CONFLICT") && ! has ("neg-conflicting-snapshot.sf000.zip", "intoAnEmptyLibrary", "IDENTITY_CONFLICT")
         && has ("neg-conflicting-module.sf000.zip", "afterTheSixAreImported", "IDENTITY_CONFLICT")
         && has ("neg-missing-asset.sf000.zip", "intoAnEmptyLibrary", "MISSING_ASSET") && ! has ("neg-missing-asset.sf000.zip", "afterTheSixAreImported", "MISSING_ASSET")
         && has ("neg-unsupported-capability.sf000.zip", "intoAnEmptyLibrary", "UNSUPPORTED_CAPABILITY") && has ("neg-bad-arrangement.sf000.zip", "intoAnEmptyLibrary", "INVALID_TARGET"),
         "the files that are wrong on purpose are refused for what is wrong with them");
    Session::stateFileForTests = juce::File();
    work.deleteRecursively();
    std::printf ("%s\n", bad == 0 ? "THE FIXTURES ARE MADE" : "THE FIXTURES WERE NOT ALL MADE");
    return bad == 0 ? 0 : 2;
}
} // namespace sf0
