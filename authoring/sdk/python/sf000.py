#!/usr/bin/env python3
"""SF-000 authoring SDK for Python. Standard library only.

Two things, usable separately:

1. Offline: inspect, construct, validate and pack exchange files while the
   instrument is closed. Needs a catalog exported from the instrument
   (`SF-000 --authoring catalog --out catalog.json`) to resolve targets and
   scopes by name.

2. Online: a small client for the running instrument's bridge
   (`Bridge.connect()`), for scripts that want real audition and Learn.

Formats and rules: docs/authoring/EXCHANGE.md, CATALOG.md, PROTOCOL.md.

Offline validation is structural. It says a file is well formed and
self-consistent. Whether it installs into a particular library, whether its
audio is present and how it sounds are answered by the instrument
(`SF-000 --authoring validate`, or the bridge).
"""
from __future__ import annotations

import hashlib
import io
import json
import os
import secrets
import sys
import urllib.error
import urllib.request
import zipfile
from pathlib import Path
from typing import Any, Dict, Iterable, Iterator, List, Optional

EXCHANGE_VERSION = 1
API_VERSION = 1
MORPH_BARS = (0, 0.25, 0.5, 1, 2, 4, 8, 16, 32, 64, 128, 256)
CAPABILITIES = (
    "macro.panel-links.v1", "macro.config-links.v1", "macro.step-velocity.v2", "macro.banks.v1",
    "stack.scopes.v1", "stack.velocity-morph.v1", "stack.instrument-blend.v1", "pattern.rest.v1",
    "module.motion.v1", "arrangement.native.v1", "performance.descriptor.v1",
    "macro.shapes.v1", "module.room.v1",
)
_ALNUM = "abcdefghijklmnopqrstuvwxyz0123456789"


def _shaped(tie: Dict[str, Any], shape: Optional[Dict[str, Any]]) -> Dict[str, Any]:
    """The tie with its shape, checked as the instrument checks it."""
    if not shape:
        return tie
    def no(why: str) -> SF000Error:
        return SF000Error("INVALID_TARGET", f"The shape cannot be used: {why}.", "shape")
    def num(v: Any, lo: float, hi: float) -> bool:
        return isinstance(v, (int, float)) and not isinstance(v, bool) and lo <= v <= hi
    if set(shape) - {"in", "from", "curve", "points"}:
        raise no("it has only in, from, curve and points")
    span, curve, pts = shape.get("in", [0, 1]), shape.get("curve", "linear"), shape.get("points")
    if len(span) != 2 or not all(num(v, 0, 1) for v in span) or span[1] - span[0] < 0.001:
        raise no("in is two numbers from 0 to 1, going up")
    if not num(shape.get("from", 0), -1, 1):
        raise no("from is a number from -1 to 1")
    if curve not in ("linear", "slow-start", "slow-end", "smooth", "points"):
        raise no("curve is linear, slow-start, slow-end, smooth or points")
    if (curve == "points") != (pts is not None):
        raise no("points goes with the curve points, and only with it")
    if pts is not None:
        if not 2 <= len(pts) <= 12 or not all(len(p) == 2 and num(p[0], 0, 1) and num(p[1], 0, 1) for p in pts):
            raise no("points is 2 to 12 pairs of numbers from 0 to 1")
        if pts[0][0] != 0 or pts[-1][0] != 1 or any(b[0] - a[0] < 0.0005 for a, b in zip(pts, pts[1:])):
            raise no("points go from 0 to 1, left to right")
    return {**tie, "shape": dict(shape)}


def new_id(prefix: str) -> str:
    """A fresh object id in the instrument's own style (mod…, knob…, arr…, here…)."""
    return prefix + "".join(secrets.choice(_ALNUM) for _ in range(13))


class SF000Error(Exception):
    """An error answered by the bridge, or raised by the builder."""

    def __init__(self, code: str, message: str, path: str = "", details: Any = None, status: int = 0, body: Any = None):
        super().__init__(f"{code}: {message}")
        self.code, self.message, self.path, self.details, self.status, self.body = code, message, path, details, status, body


# --------------------------------------------------------------------------- catalog
class Catalog:
    """A catalog exported by the instrument. Resolves names to native bindings."""

    def __init__(self, data: Dict[str, Any]):
        if data.get("format") != "sf000.catalog":
            raise SF000Error("UNSUPPORTED_VERSION", "Not an sf000.catalog file.")
        self.data = data
        self.lanes = {l["slug"]: l for l in data["lanes"]}
        self.params = {p["id"]: p for p in data["parameters"]}
        self._bits = data["scope"]["bits"]

    @classmethod
    def load(cls, path: os.PathLike) -> "Catalog":
        return cls(json.loads(Path(path).read_text(encoding="utf-8")))

    def param(self, target: str) -> Dict[str, Any]:
        p = self.params.get(target)
        if p is None:
            raise SF000Error("INVALID_TARGET", f"The catalog has no target {target}.", "target")
        return p

    def find(self, lane: Optional[str] = None, label: Optional[str] = None, learnable: Optional[bool] = None,
             domain: Optional[str] = None) -> List[Dict[str, Any]]:
        """Parameters by lane slug, label (case-insensitive), domain prefix and whether a macro can learn them."""
        out = []
        for p in self.data["parameters"]:
            if lane is not None and p.get("owner", {}).get("lane") != lane:
                continue
            if label is not None and p.get("label", "").upper() != label.upper():
                continue
            if domain is not None and not p["domain"].startswith(domain):
                continue
            if learnable is not None and p["can"]["macroLearn"] != learnable:
                continue
            out.append(p)
        return out

    def scope_mask(self, lanes: Optional[Iterable[str]] = None, returns: bool = False, bus: bool = False,
                   master: bool = False, take_notes: bool = False, blend_instrument: bool = False) -> int:
        """The native mask for a scope given by name. No lanes and no parts means the whole rig."""
        mask = 0
        lanes = list(lanes or [])
        if not lanes and not (returns or bus or master):
            mask = int(self.data["scope"]["whole"])
        else:
            for slug in lanes:
                if slug not in self.lanes:
                    raise SF000Error("INVALID_TARGET", f"No lane is called {slug}.", "scope.lanes")
                mask |= 1 << int(self.lanes[slug]["scopeBit"])
            if returns:
                mask |= 1 << self._bits["returns"]
            if bus:
                mask |= 1 << self._bits["bus"]
            if master:
                mask |= 1 << self._bits["master"]
        if take_notes:
            mask |= 1 << self._bits["takeNotes"]
        if blend_instrument:
            mask |= 1 << self._bits["blendInstrument"]
        return mask

    def scope_names(self, mask: int) -> Dict[str, Any]:
        """A native mask read back as names."""
        return {
            "lanes": [l["slug"] for l in self.data["lanes"] if mask & (1 << int(l["scopeBit"]))],
            "returns": bool(mask & (1 << self._bits["returns"])), "bus": bool(mask & (1 << self._bits["bus"])),
            "master": bool(mask & (1 << self._bits["master"])),
            "takeNotes": bool(mask & (1 << self._bits["takeNotes"])), "blendInstrument": bool(mask & (1 << self._bits["blendInstrument"])),
        }

    def position(self, fader: Optional[int] = None, stack: Optional[int] = None) -> int:
        """The native module position of fader 1..4 or stack knob 1..10."""
        for p in self.data["modulePositions"]:
            if fader is not None and p.get("fader") == fader:
                return p["position"]
            if stack is not None and p.get("stack") == stack:
                return p["position"]
        raise SF000Error("INVALID_TARGET", "No such fader or stack knob.", "position")


# --------------------------------------------------------------------------- reading files
def _is_zip(path: Path) -> bool:
    try:
        with open(path, "rb") as f:
            return f.read(4) == b"PK\x03\x04"
    except OSError:
        return False


def read_bundle(path: os.PathLike) -> Dict[str, Any]:
    """An exchange file's envelope, from a .sf000, a .sf000.zip or a .sf000.json. A bundle is known by what it is (a zip),
    not by its name: .sf000 is the same zip under the name macOS opens with SF-000."""
    path = Path(path)
    if _is_zip(path):
        with zipfile.ZipFile(path) as z:
            return json.loads(z.read("bundle.sf000.json").decode("utf-8"))
    return json.loads(path.read_text(encoding="utf-8"))


def inspect(bundle: Dict[str, Any]) -> Dict[str, Any]:
    """A short summary of what a bundle holds."""
    n = bundle.get("native", {})
    return {
        "format": bundle.get("format"), "version": bundle.get("version"), "producer": bundle.get("producer"),
        "requires": bundle.get("requires"),
        "roots": bundle.get("roots", []),
        "snapshots": [{"uid": s.get("uid"), "name": s.get("name")} for s in n.get("library", [])],
        "modules": [{"id": m.get("id"), "name": m.get("name")} for m in n.get("modules", [])],
        "keptKnobs": [{"id": k.get("id"), "kind": k.get("kind"), "name": k.get("knob", {}).get("name")} for k in n.get("keptKnobs", [])],
        "palettes": [{"id": s.get("id"), "name": s.get("name")} for s in n.get("stacks", [])],
        "arrangements": [{"id": a.get("id"), "name": a.get("name"), "parts": len(a.get("arrangement", {}).get("parts", []))} for a in n.get("arrangements", [])],
        "performances": [{"id": p.get("id"), "name": p.get("name")} for p in bundle.get("performances", [])],
        "assets": bundle.get("assets", []),
    }


# --------------------------------------------------------------------------- building
class Macro:
    """A macro knob: signed offsets from wherever the sound stands, in normalized travel."""

    def __init__(self, catalog: Catalog, name: str = "", depth: float = 1.0):
        self.catalog, self.name, self.depth = catalog, name.upper()[:24], float(depth)
        self.links: List[Dict[str, Any]] = []
        self.cfg: List[Dict[str, Any]] = []

    def tie(self, target: str, amount: float, shape: Optional[Dict[str, Any]] = None) -> "Macro":
        """Tie to a ctl: or cfg: target. amount: -1..1 of the target's travel at the fader's full turn.

        shape: how it goes there, {"in", "from", "curve", "points"} (FORMAT.md, A shape). None: a straight line from nothing."""
        _check_amount(amount)
        if target.startswith("step:"):
            _, lane, step, what = target.split(":")
            return self.tie_step(lane, int(step), amount, shape)
        p = self.catalog.param(target)
        if not p["can"]["macroLearn"]:
            raise SF000Error("NOT_LEARNABLE", p.get("notLearnableReason", f"A macro cannot be tied to {target}."), "target")
        if target.startswith("ctl:"):
            self.links.append(_shaped({"c": p["native"]["control"], "d": float(amount)}, shape))
        else:
            n = p["native"]
            link = {"k": n["k"], "l": n.get("l", ""), "s": n.get("s", 0), "id": n["id"], "d": float(amount)}
            if n.get("fx"):
                link["fx"] = n["fx"]
            self.cfg.append(_shaped(link, shape))
        return self

    def tie_step(self, lane: str, step: int, amount: float, shape: Optional[Dict[str, Any]] = None) -> "Macro":
        """Tie to a step's velocity. step counts from 0. A positive amount raises a dark step from nothing."""
        _check_amount(amount)
        if lane not in self.catalog.lanes:
            raise SF000Error("INVALID_TARGET", f"No lane is called {lane}.", "lane")
        if not 0 <= step < int(self.catalog.data["stepVelocity"]["steps"]):
            raise SF000Error("INVALID_TARGET", "A step is from 0 to 127.", "step")
        self.cfg.append(_shaped({"k": 5, "l": lane, "s": int(step), "id": "vel", "d": float(amount)}, shape))
        return self

    def native(self) -> Dict[str, Any]:
        k: Dict[str, Any] = {"name": self.name, "depth": self.depth, "snaps": []}
        if self.links:
            k["links"] = list(self.links)
        if self.cfg:
            k["cfg"] = list(self.cfg)
        return k


class Stack:
    """A stack knob (or a palette): an ordered list of stops, each a snapshot and the part of the rig it takes."""

    def __init__(self, catalog: Catalog, name: str = ""):
        self.catalog, self.name = catalog, name.upper()[:24]
        self.stops: List[Dict[str, Any]] = []

    def stop(self, snapshot_uid: str, lanes: Optional[Iterable[str]] = None, returns: bool = False, bus: bool = False,
             master: bool = False, take_notes: bool = False, blend_instrument: bool = False) -> "Stack":
        self.stops.append({"uid": snapshot_uid, "mask": self.catalog.scope_mask(lanes, returns, bus, master, take_notes, blend_instrument)})
        return self


def _check_amount(amount: float) -> None:
    if not (-1.0 <= amount <= 1.0) or abs(amount) < 0.005:
        raise SF000Error("INVALID_TARGET", "A tie's amount is from -1 to 1 and never nothing.", "amount")


def _empty_knob() -> Dict[str, Any]:
    return {"name": "", "depth": 1.0, "snaps": []}


class Module:
    """A module: four faders (each with up to four macros) and ten stack knobs."""

    def __init__(self, catalog: Catalog, name: str, module_id: Optional[str] = None):
        self.catalog, self.name, self.id = catalog, name.upper()[:24], module_id or new_id("mod")
        self.faders: Dict[int, List[Optional[Macro]]] = {}
        self.stacks: Dict[int, Stack] = {}
        self.motion: Dict[str, Any] = {}
        self.ext: Dict[str, Any] = {}

    def fader(self, fader: int, *macros: Optional[Macro], active_slot: int = 1) -> "Module":
        """Put up to four macros on fader 1..4. The first is slot 1. active_slot is the one brought up."""
        if not 1 <= fader <= 4 or not 1 <= len(macros) <= 4 or not 1 <= active_slot <= len(macros) or macros[active_slot - 1] is None:
            raise SF000Error("INVALID_TARGET", "A fader is 1 to 4 and holds 1 to 4 macros; the active slot must hold one.", "fader")
        self.faders[fader] = list(macros) + [None] * (4 - len(macros))
        self._active = getattr(self, "_active", {})
        self._active[fader] = active_slot
        return self

    def stack_knob(self, stack: int, stack_def: Stack) -> "Module":
        """Put a stack on stack knob 1..10."""
        self.catalog.position(stack=stack)
        self.stacks[stack] = stack_def
        return self


class Arrangement:
    def __init__(self, catalog: Catalog, name: str, arrangement_id: Optional[str] = None):
        self.catalog, self.name, self.id = catalog, name.upper()[:24], arrangement_id or new_id("arr")
        self.parts: List[Dict[str, Any]] = []
        self.ext: Dict[str, Any] = {}

    def part(self, snapshot_uid: str, bars: int = 8, morph: float = 0, lanes: Optional[Iterable[str]] = None, returns: bool = False,
             bus: bool = False, master: bool = False, notes: bool = True, fill: int = 0, in_file: Optional[str] = None,
             hit_file: Optional[str] = None, in_db: int = 0, hit_db: int = 0) -> "Arrangement":
        """A part. bars 1..256. morph in bars (0, 0.25 … 256). fill: 0, 1, 2 or 4 quarter-bars. in_file / hit_file:
        library-relative paths of the part's own transition audio (must also be assets of the bundle)."""
        p: Dict[str, Any] = {"uid": snapshot_uid, "bars": int(bars), "morph": morph}
        if lanes or returns or bus or master:
            p["lanes"] = self.catalog.scope_mask(lanes, returns, bus, master)
        if not notes:
            p["notes"] = False
        if fill:
            p["fill"] = int(fill)
        if in_file:
            p.update({"transIn": 2, "inFile": in_file, "inDb": int(in_db)})
        if hit_file:
            p.update({"transHit": 2, "hitFile": hit_file, "hitDb": int(hit_db)})
        self.parts.append(p)
        return self

    def break_(self, quarters: int) -> "Arrangement":
        """A BREAK of 1..64 quarter-bars."""
        self.parts.append({"break": int(quarters)})
        return self


class BundleBuilder:
    """Builds an exchange file from snapshots taken out of exported bundles and objects made here."""

    def __init__(self, catalog: Catalog, producer: Optional[Dict[str, Any]] = None):
        self.catalog = catalog
        self.producer = producer or {"id": "sf000-python-sdk", "version": "1"}
        self.snapshots: Dict[str, Dict[str, Any]] = {}      # uid -> native snapshot
        self.defs: Dict[str, Any] = {}
        self.assets: Dict[str, Dict[str, Any]] = {}
        self.asset_sources: Dict[str, Path] = {}
        self.modules: List[Module] = []
        self.macros: List[Macro] = []
        self.palettes: List[Stack] = []
        self.arrangements: List[Arrangement] = []
        self.performances: List[Dict[str, Any]] = []
        self.ext: Dict[str, Any] = {}
        self._next_id = 2_000_000

    # -- sources
    def add_snapshots_from(self, source: os.PathLike, uids: Optional[Iterable[str]] = None) -> List[str]:
        """Take snapshots (all, or the uids named), their definitions and their audio from an exported bundle."""
        source = Path(source)
        bundle = read_bundle(source)
        want = set(uids) if uids is not None else None
        taken = []
        for s in bundle.get("native", {}).get("library", []):
            if want is not None and s.get("uid") not in want:
                continue
            self.snapshots[s["uid"]] = s
            taken.append(s["uid"])
        self.defs.update(bundle.get("native", {}).get("defs", {}))
        for a in bundle.get("assets", []):
            self.assets[a["file"]] = a
            self.asset_sources[a["file"]] = source
        if want is not None and want - set(taken):
            raise SF000Error("MISSING_DEPENDENCY", f"The bundle does not hold: {sorted(want - set(taken))}", "snapshots")
        return taken

    def add_asset(self, file_path: os.PathLike) -> str:
        """Add an audio file. Returns its library-relative path (samples/<8 hex>/<name>)."""
        file_path = Path(file_path)
        data = file_path.read_bytes()
        sha = hashlib.sha256(data).hexdigest()
        rel = f"samples/{sha[:8]}/{file_path.name}"
        self.assets[rel] = {"file": rel, "sha256": sha, "bytes": len(data), "required": True}
        self.asset_sources[rel] = file_path
        return rel

    def snapshot_uids(self) -> List[str]:
        return list(self.snapshots)

    def snapshot_named(self, name: str) -> str:
        for uid, s in self.snapshots.items():
            if s.get("name", "").upper() == name.upper():
                return uid
        raise SF000Error("MISSING_DEPENDENCY", f"No snapshot called {name} has been added.", "snapshot")

    # -- objects
    def macro(self, name: str = "", depth: float = 1.0) -> Macro:
        return Macro(self.catalog, name, depth)

    def stack(self, name: str = "") -> Stack:
        return Stack(self.catalog, name)

    def module(self, name: str, module_id: Optional[str] = None) -> Module:
        m = Module(self.catalog, name, module_id)
        self.modules.append(m)
        return m

    def keep_macro(self, macro: Macro) -> str:
        """Also put the macro in the library by itself. Returns its id."""
        macro._kept_id = new_id("knob")       # type: ignore[attr-defined]
        self.macros.append(macro)
        return macro._kept_id                 # type: ignore[attr-defined]

    def palette(self, stack: Stack) -> str:
        stack._palette_id = new_id("here")    # type: ignore[attr-defined]
        self.palettes.append(stack)
        return stack._palette_id              # type: ignore[attr-defined]

    def arrangement(self, name: str, arrangement_id: Optional[str] = None) -> Arrangement:
        a = Arrangement(self.catalog, name, arrangement_id)
        self.arrangements.append(a)
        return a

    def performance(self, performance_id: str, name: str, module: Optional[Module] = None, arrangement: Optional[Arrangement] = None,
                    initial_snapshot_uid: Optional[str] = None, context: Optional[Dict[str, Any]] = None) -> Dict[str, Any]:
        p: Dict[str, Any] = {"id": performance_id, "name": name.upper(), "rev": 1}
        if module is not None:
            p["moduleId"] = module.id
        if arrangement is not None:
            p["arrangementId"] = arrangement.id
        if initial_snapshot_uid:
            p["initialSnapshotUid"] = initial_snapshot_uid
        if context:
            p["context"] = context
        self.performances.append(p)
        return p

    # -- out
    def _local(self, uid: str, where: str) -> int:
        s = self.snapshots.get(uid)
        if s is None:
            raise SF000Error("MISSING_DEPENDENCY", f"Snapshot {uid} has not been added to the builder (add_snapshots_from).", where)
        return int(s["id"])

    def _stack_native(self, st: Stack, where: str) -> Dict[str, Any]:
        k = _empty_knob()
        k["name"] = st.name
        k["snaps"] = [self._local(s["uid"], where) for s in st.stops]
        k["lanes"] = [int(s["mask"]) for s in st.stops]
        return k

    def build(self) -> Dict[str, Any]:
        """The exchange envelope, with exactly the snapshots, definitions and assets its objects use."""
        native: Dict[str, Any] = {"library": [], "modules": [], "keptKnobs": [], "stacks": [], "arrangements": [], "defs": {}}
        roots: List[Dict[str, str]] = []
        used: List[str] = []

        def use(uid: str) -> None:
            if uid not in used:
                used.append(uid)

        for m in self.modules:
            knobs = [_empty_knob() for _ in range(16)]
            for fader, slots in m.faders.items():
                up = m._active[fader] - 1                       # type: ignore[attr-defined]
                outer = slots[up].native()                      # type: ignore[union-attr]
                if sum(1 for s in slots if s is not None) > 1 or up != 0:
                    outer["bank"] = {"up": up, "slots": [None if (i == up or s is None) else {"knob": s.native(), "at": 0.0} for i, s in enumerate(slots)]}
                knobs[self.catalog.position(fader=fader)] = outer
            for stack_no, st in m.stacks.items():
                for s in st.stops:
                    use(s["uid"])
                knobs[self.catalog.position(stack=stack_no)] = self._stack_native(st, f"module {m.name} stack {stack_no}")
            mo: Dict[str, Any] = {"id": m.id, "name": m.name, "rev": 1, "knobs": knobs, "motion": m.motion}
            if m.ext:
                mo["ext"] = m.ext
            native["modules"].append(mo)
            roots.append({"kind": "module", "id": m.id})
        for mac in self.macros:
            native["keptKnobs"].append({"id": mac._kept_id, "kind": "macro", "rev": 1, "knob": mac.native()})   # type: ignore[attr-defined]
            roots.append({"kind": "macro", "id": mac._kept_id})                                                 # type: ignore[attr-defined]
        for st in self.palettes:
            for s in st.stops:
                use(s["uid"])
            n = self._stack_native(st, f"palette {st.name}")
            native["stacks"].append({"id": st._palette_id, "name": st.name, "kind": "stack", "rev": 1, "snaps": n["snaps"], "lanes": n["lanes"]})  # type: ignore[attr-defined]
            roots.append({"kind": "palette", "id": st._palette_id})                                             # type: ignore[attr-defined]
        files_used: List[str] = []
        for a in self.arrangements:
            parts = []
            for i, p in enumerate(a.parts):
                if "break" in p:
                    parts.append({"snap": 0, "bars": 0, "break": p["break"], "morph": 0.0})
                    continue
                use(p["uid"])
                q = {k: v for k, v in p.items() if k != "uid"}
                q["snap"] = self._local(p["uid"], f"arrangement {a.name} part {i + 1}")
                for fk in ("inFile", "hitFile"):
                    if fk in q:
                        files_used.append(q[fk])
                parts.append(q)
            ao: Dict[str, Any] = {"id": a.id, "name": a.name, "rev": 1, "arrangement": {"parts": parts}}
            if a.ext:
                ao["ext"] = a.ext
            native["arrangements"].append(ao)
            roots.append({"kind": "arrangement", "id": a.id})
        for p in self.performances:
            if p.get("initialSnapshotUid"):
                use(p["initialSnapshotUid"])
            roots.append({"kind": "performance", "id": p["id"]})
        if not roots:
            for uid in self.snapshots:
                use(uid)
                roots.append({"kind": "snapshot", "id": uid})

        ids: Dict[str, str] = {}
        for uid in used:
            s = self.snapshots.get(uid)
            if s is None:
                raise SF000Error("MISSING_DEPENDENCY", f"Snapshot {uid} has not been added to the builder.", "snapshots")
            native["library"].append(s)
            ids[str(s["id"])] = uid
            for prints in _made_prints(s):
                if prints in self.defs:
                    native["defs"][prints] = self.defs[prints]
                    eng = self.defs[prints].get("engine") if isinstance(self.defs[prints], dict) else None
                    if eng and eng in self.defs:
                        native["defs"][eng] = self.defs[eng]
            files_used.extend(_snapshot_files(s))
        assets = []
        for f in dict.fromkeys(files_used):
            a = self.assets.get(f)
            assets.append(a if a is not None else {"file": f, "sha256": "", "bytes": 0, "required": True, "missing": True})
        bundle = {
            "format": "sf000.exchange", "version": EXCHANGE_VERSION, "bundleId": "urn:uuid:" + _uuid4(),
            "producer": self.producer,
            "requires": {"nativeSessionFormat": 1, "moduleLayout": 3, "capabilities": []},
            "roots": roots, "snapshotIds": ids, "native": native, "performances": list(self.performances), "assets": assets,
            "ext": self.ext,
        }
        bundle["requires"]["capabilities"] = capabilities_used(bundle, self.catalog)
        return bundle

    def write(self, path: os.PathLike, bundle: Optional[Dict[str, Any]] = None) -> Path:
        """Write a .sf000.json (envelope only), or for any other name (.sf000, .sf000.zip) the zip with every asset that can be found."""
        path = Path(path)
        bundle = bundle or self.build()
        if path.suffix == ".json":
            path.write_text(json.dumps(bundle, indent=1), encoding="utf-8")
            return path
        with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr("bundle.sf000.json", json.dumps(bundle))
            for a in bundle["assets"]:
                data = self._asset_bytes(a["file"])
                if data is None:
                    raise SF000Error("MISSING_ASSET", f"The audio file {a['file']} could not be found to pack.", "assets", a["file"])
                z.writestr(zipfile.ZipInfo(a["file"]), data, zipfile.ZIP_STORED)
        return path

    def _asset_bytes(self, rel: str) -> Optional[bytes]:
        src = self.asset_sources.get(rel)
        if src is None:
            return None
        if src.is_file() and _is_zip(src):
            with zipfile.ZipFile(src) as z:
                try:
                    return z.read(rel)
                except KeyError:
                    return None
        if src.suffix == ".json":
            f = src.parent / rel
            return f.read_bytes() if f.is_file() else None
        return src.read_bytes() if src.is_file() else None


def _uuid4() -> str:
    import uuid
    return str(uuid.uuid4())


def _made_prints(snap: Dict[str, Any]) -> List[str]:
    made = snap.get("made") or {}
    out: List[str] = []
    for k in ("lanes", "fx", "returns"):
        v = made.get(k)
        if isinstance(v, dict):
            out.extend(x for x in v.values() if isinstance(x, str) and x)
    for k in ("bus", "pockets", "chassis"):
        if isinstance(made.get(k), str) and made[k]:
            out.append(made[k])
    return out


def _snapshot_files(snap: Dict[str, Any]) -> List[str]:
    """Library-relative audio paths a snapshot names (anything under samples/)."""
    out: List[str] = []

    def walk(v: Any) -> None:
        if isinstance(v, str):
            if v.startswith("samples/"):
                out.append(v)
        elif isinstance(v, list):
            for x in v:
                walk(x)
        elif isinstance(v, dict):
            for x in v.values():
                walk(x)

    for key in ("laneFiles", "insertFiles", "setup", "inserts", "files"):
        walk(snap.get(key))
    return list(dict.fromkeys(out))


def _knobs_of(bundle: Dict[str, Any]) -> Iterator[Dict[str, Any]]:
    n = bundle.get("native", {})

    def with_bank(k: Dict[str, Any]) -> Iterator[Dict[str, Any]]:
        yield k
        for slot in (k.get("bank") or {}).get("slots") or []:
            if isinstance(slot, dict) and isinstance(slot.get("knob"), dict):
                yield slot["knob"]

    for m in n.get("modules", []):
        for k in m.get("knobs", []):
            if isinstance(k, dict):
                yield from with_bank(k)
    for kk in n.get("keptKnobs", []):
        if isinstance(kk.get("knob"), dict):
            yield from with_bank(kk["knob"])
    for st in n.get("stacks", []):
        yield st


def capabilities_used(bundle: Dict[str, Any], catalog: Optional[Catalog] = None) -> List[str]:
    """The capabilities a bundle's content uses, in the order EXCHANGE.md lists them."""
    caps = set()
    notes_bit = blend_bit = None
    whole = None
    if catalog is not None:
        notes_bit, blend_bit = catalog._bits["takeNotes"], catalog._bits["blendInstrument"]
        whole = int(catalog.data["scope"]["whole"])
    n = bundle.get("native", {})
    for k in _knobs_of(bundle):
        if k.get("links"):
            caps.add("macro.panel-links.v1")
        if any("shape" in t for key in ("links", "cfg") for t in k.get(key) or []):
            caps.add("macro.shapes.v1")
        for c in k.get("cfg") or []:
            caps.add("macro.step-velocity.v2" if c.get("k") == 5 else "macro.config-links.v1")
        if isinstance(k.get("bank"), dict):
            caps.add("macro.banks.v1")
        for m in k.get("lanes") or []:
            if notes_bit is not None:
                if m & (1 << notes_bit):
                    caps.add("stack.velocity-morph.v1")
                if m & (1 << blend_bit):
                    caps.add("stack.instrument-blend.v1")
                if (m & whole) != whole:
                    caps.add("stack.scopes.v1")
            else:
                caps.add("stack.scopes.v1")
    for m in n.get("modules", []):
        if m.get("motion"):
            caps.add("module.motion.v1")
    if n.get("arrangements"):
        caps.add("arrangement.native.v1")
    if bundle.get("performances"):
        caps.add("performance.descriptor.v1")
    for s in n.get("library", []):
        for p in s.get("patterns") or []:
            if isinstance(p, dict) and p.get("rest"):
                caps.add("pattern.rest.v1")
    return [c for c in CAPABILITIES if c in caps]


# --------------------------------------------------------------------------- validating
def validate(bundle: Dict[str, Any], catalog: Optional[Catalog] = None, library_uids: Optional[Iterable[str]] = None,
             assets_root: Optional[os.PathLike] = None) -> Dict[str, Any]:
    """Structural validation. Returns { ok, errors, warnings, checked }.

    library_uids: uids known to be in the destination library (from `--authoring list`); references to them are
    then accepted, otherwise a reference that is not in the file is an error.
    assets_root: a folder (or the .zip itself) to check asset hashes against.
    """
    errors: List[Dict[str, Any]] = []
    warnings: List[Dict[str, Any]] = []

    def err(code: str, message: str, path: str = "", details: Any = None) -> None:
        errors.append({"code": code, "message": message, "path": path, **({"details": details} if details is not None else {})})

    def warn(code: str, message: str, path: str = "") -> None:
        warnings.append({"code": code, "message": message, "path": path})

    if bundle.get("format") != "sf000.exchange":
        err("UNSUPPORTED_VERSION", "This is not an sf000.exchange file.", "format")
        return {"ok": False, "errors": errors, "warnings": warnings, "checked": "structure"}
    if bundle.get("version") != EXCHANGE_VERSION:
        err("UNSUPPORTED_VERSION", f"Exchange version {bundle.get('version')} is not version 1.", "version")
    rq = bundle.get("requires") or {}
    for c in rq.get("capabilities") or []:
        if c not in CAPABILITIES:
            err("UNSUPPORTED_CAPABILITY", f'"{c}" is not a capability of exchange version 1.', "requires.capabilities")
    for c in capabilities_used(bundle, catalog):
        if c not in (rq.get("capabilities") or []):
            warn("UNDECLARED_CAPABILITY", f'The file uses "{c}" without listing it in requires.capabilities.', "requires.capabilities")
    n = bundle.get("native") or {}
    ids = {int(k): v for k, v in (bundle.get("snapshotIds") or {}).items() if str(k).isdigit()}
    in_file = set()
    for i, s in enumerate(n.get("library") or []):
        path = f"native.library[{i}]"
        if not isinstance(s, dict) or not s.get("id") or not s.get("uid"):
            err("INVALID_TARGET", 'A snapshot needs an "id" and a "uid".', path)
            continue
        if s["uid"] in in_file:
            err("INVALID_TARGET", f"The file holds snapshot {s['uid']} twice.", path)
        in_file.add(s["uid"])
        if ids.get(int(s["id"]), s["uid"]) != s["uid"]:
            err("INVALID_TARGET", f"snapshotIds and the snapshot disagree about {s['id']}.", path)
        ids[int(s["id"])] = s["uid"]
        if not isinstance(s.get("values"), dict) or not isinstance(s.get("patterns"), list):
            err("INVALID_TARGET", 'A snapshot needs its "values" and "patterns".', path)
    known = set(library_uids or [])

    def need(local: Any, path: str) -> None:
        uid = ids.get(int(local)) if isinstance(local, (int, float)) else None
        if uid is None:
            err("MISSING_DEPENDENCY", f"Snapshot number {local} is not in snapshotIds.", path, local)
        elif uid not in in_file and uid not in known:
            (warn if library_uids is None else err)("MISSING_DEPENDENCY", f"Snapshot {uid} is not in the file" + (" (it must already be in the destination library)." if library_uids is None else " nor in the library."), path)

    def knob(k: Dict[str, Any], path: str) -> None:
        for sid in k.get("snaps") or []:
            need(sid, path + ".snaps")
        if k.get("lanes") and len(k["lanes"]) != len(k.get("snaps") or []):
            warn("INVALID_TARGET", "A knob's lanes list should have one mask per stop.", path + ".lanes")
        for j, l in enumerate(k.get("links") or []):
            if not isinstance(l.get("c"), str) or not -1 <= l.get("d", 9) <= 1:
                err("INVALID_TARGET", "A link is { c: control id, d: -1..1 }.", f"{path}.links[{j}]")
            elif catalog is not None:
                p = catalog.params.get("ctl:" + l["c"])
                if p is None:
                    err("INVALID_TARGET", f"No control {l['c']} is in the catalog.", f"{path}.links[{j}]")
                elif not p["can"]["macroLearn"]:
                    err("NOT_LEARNABLE", f"A macro cannot reach {l['c']}.", f"{path}.links[{j}]")
        for j, c in enumerate(k.get("cfg") or []):
            if c.get("k") not in (0, 1, 2, 3, 4, 5) or not isinstance(c.get("id"), str) or not -1 <= c.get("d", 9) <= 1:
                err("INVALID_TARGET", "A cfg tie is { k: 0..5, l, s, id, d: -1..1 }.", f"{path}.cfg[{j}]")
            elif c["k"] == 5 and not 0 <= int(c.get("s", -1)) < 128:
                err("INVALID_TARGET", "A step velocity tie's step (s) is 0 to 127.", f"{path}.cfg[{j}]")
        for j, slot in enumerate((k.get("bank") or {}).get("slots") or []):
            if isinstance(slot, dict) and isinstance(slot.get("knob"), dict):
                knob(slot["knob"], f"{path}.bank.slots[{j}].knob")

    seen_ids = set()

    def ident(o: Dict[str, Any], path: str) -> bool:
        if not o.get("id"):
            err("INVALID_TARGET", 'It needs an "id".', path)
            return False
        if o["id"] in seen_ids:
            err("INVALID_TARGET", f"The id {o['id']} is used twice in the file.", path)
        seen_ids.add(o["id"])
        return True

    for i, m in enumerate(n.get("modules") or []):
        path = f"native.modules[{i}]"
        if ident(m, path):
            ks = m.get("knobs")
            if not isinstance(ks, list) or len(ks) != 16:
                err("INVALID_TARGET", "A module has sixteen knobs (positions 12 and 15 empty).", path + ".knobs")
            else:
                for j, k in enumerate(ks):
                    if isinstance(k, dict):
                        knob(k, f"{path}.knobs[{j}]")
    for i, kk in enumerate(n.get("keptKnobs") or []):
        path = f"native.keptKnobs[{i}]"
        if ident(kk, path):
            if kk.get("kind") not in ("macro", "stack") or not isinstance(kk.get("knob"), dict):
                err("INVALID_TARGET", 'A kept knob needs a "kind" (macro or stack) and its "knob".', path)
            else:
                knob(kk["knob"], path + ".knob")
    for i, st in enumerate(n.get("stacks") or []):
        path = f"native.stacks[{i}]"
        if ident(st, path):
            knob(st, path)
    asset_files = {a.get("file") for a in bundle.get("assets") or []}
    for i, a in enumerate(n.get("arrangements") or []):
        path = f"native.arrangements[{i}]"
        if not ident(a, path):
            continue
        parts = (a.get("arrangement") or {}).get("parts")
        if not isinstance(parts, list):
            err("INVALID_TARGET", 'An arrangement needs "arrangement": { "parts": [...] }.', path)
            continue
        if len(parts) > 64:
            err("QUEUE_FULL", "An arrangement has at most 64 parts.", path)
        for j, p in enumerate(parts):
            pp = f"{path}.arrangement.parts[{j}]"
            if "break" in p:
                if not 1 <= int(p["break"]) <= 64:
                    err("INVALID_TARGET", "A BREAK is 1 to 64 quarter-bars.", pp + ".break")
                continue
            need(p.get("snap"), pp + ".snap")
            if not 1 <= int(p.get("bars", 8)) <= 256:
                err("INVALID_TARGET", "A part is 1 to 256 bars.", pp + ".bars")
            if p.get("morph", 0) not in MORPH_BARS:
                err("INVALID_TARGET", "A part's morph is 0, 0.25, 0.5, 1, 2, 4 … 256 bars.", pp + ".morph")
            if p.get("fill", 0) not in (0, 1, 2, 4):
                err("INVALID_TARGET", "A part's fill is 0, 1, 2 or 4 quarter-bars.", pp + ".fill")
            for tk, fk, dk in (("transIn", "inFile", "inDb"), ("transHit", "hitFile", "hitDb")):
                if p.get(tk, 0) not in (0, 1, 2):
                    err("INVALID_TARGET", f"{tk} is 0, 1 or 2.", pp + "." + tk)
                if p.get(tk, 0) == 2 and (not p.get(fk) or p.get(fk) not in asset_files):
                    err("MISSING_ASSET", f"The part's own {fk} must be named and listed in assets.", pp + "." + fk)
                if not -24 <= int(p.get(dk, 0)) <= 12:
                    err("INVALID_TARGET", f"{dk} is -24 to 12.", pp + "." + dk)
    for i, p in enumerate(bundle.get("performances") or []):
        path = f"performances[{i}]"
        if ident(p, path):
            if p.get("moduleId") and p["moduleId"] not in {m.get("id") for m in n.get("modules") or []}:
                warn("MISSING_DEPENDENCY", f"Module {p['moduleId']} is not in the file (it must be in the destination library).", path + ".moduleId")
            if p.get("arrangementId") and p["arrangementId"] not in {a.get("id") for a in n.get("arrangements") or []}:
                warn("MISSING_DEPENDENCY", f"Arrangement {p['arrangementId']} is not in the file.", path + ".arrangementId")
            if p.get("initialSnapshotUid") and p["initialSnapshotUid"] not in in_file and p["initialSnapshotUid"] not in known:
                (warn if library_uids is None else err)("MISSING_DEPENDENCY", f"Snapshot {p['initialSnapshotUid']} is not in the file.", path + ".initialSnapshotUid")
    checked = "structure"
    for i, a in enumerate(bundle.get("assets") or []):
        f = a.get("file", "")
        if f.startswith("/") or ".." in f.split("/") or "\\" in f or ":" in f:
            err("INVALID_TARGET", "An asset's file is a relative path inside a library.", f"assets[{i}].file")
        if a.get("missing"):
            warn("MISSING_ASSET", f"The exporter did not have {f}.", f"assets[{i}]")
        if assets_root is not None and not a.get("missing"):
            data = _read_asset(Path(assets_root), f)
            checked = "structure and asset hashes"
            if data is None:
                err("MISSING_ASSET", f"{f} is not with the file.", f"assets[{i}]")
            elif a.get("sha256") and hashlib.sha256(data).hexdigest() != a["sha256"]:
                err("MISSING_ASSET", f"{f} is not the file its sha256 says it is.", f"assets[{i}]")
    return {"ok": not errors, "errors": errors, "warnings": warnings, "checked": checked,
            "notChecked": "Whether it installs into a given library, and how it sounds: ask the instrument (--authoring validate, or the bridge)."}


def _read_asset(root: Path, rel: str) -> Optional[bytes]:
    if root.is_file() and _is_zip(root):
        with zipfile.ZipFile(root) as z:
            try:
                return z.read(rel)
            except KeyError:
                return None
    f = (root if root.is_dir() else root.parent) / rel
    return f.read_bytes() if f.is_file() else None


# --------------------------------------------------------------------------- the bridge
def bridge_file() -> Path:
    """Where the running instrument says its bridge is."""
    if os.environ.get("SF000_BRIDGE_FILE"):
        return Path(os.environ["SF000_BRIDGE_FILE"])
    if sys.platform == "darwin":
        return Path.home() / "Library" / "Application Support" / "SF-000" / "authoring" / "bridge.json"
    return Path(os.environ.get("XDG_CONFIG_HOME", Path.home() / ".config")) / "SF-000" / "authoring" / "bridge.json"


class Bridge:
    """A client for the running instrument. Loopback only; pairs with the secret in bridge.json."""

    def __init__(self, base_url: str, token: str, info: Dict[str, Any]):
        self.base_url, self.token, self.info = base_url.rstrip("/"), token, info

    @classmethod
    def connect(cls, path: Optional[os.PathLike] = None) -> "Bridge":
        f = Path(path) if path else bridge_file()
        if not f.is_file():
            raise SF000Error("AUDIO_UNAVAILABLE", f"No running SF-000 was found ({f} is not there). Start the instrument.")
        b = json.loads(f.read_text(encoding="utf-8"))
        base = f"http://127.0.0.1:{b['port']}"
        info = _http("GET", base + "/api/v1/info")
        if info.get("apiVersion") != API_VERSION:
            raise SF000Error("UNSUPPORTED_VERSION", f"This SDK speaks API {API_VERSION}; the instrument speaks {info.get('apiVersion')}.")
        paired = _http("POST", base + "/api/v1/pair", {"secret": b["nativeSecret"]})
        return cls(base, paired["token"], info)

    def request(self, method: str, path: str, body: Any = None, lease: Optional[str] = None, raw: bool = False, query: Optional[Dict[str, Any]] = None) -> Any:
        url = self.base_url + "/api/v1/" + path
        if query:
            from urllib.parse import urlencode
            q = urlencode({k: v for k, v in query.items() if v not in (None, "")})
            if q:
                url += "?" + q
        headers = {"Authorization": "Bearer " + self.token}
        if lease:
            headers["X-SF-Lease"] = lease
        return _http(method, url, body, headers, raw)

    def capabilities(self) -> Dict[str, Any]:
        return self.request("GET", "capabilities")["result"]

    def catalog(self, lane: Optional[str] = None, domain: Optional[str] = None, learnable: bool = False, values: bool = True) -> Catalog:
        return Catalog(self.request("GET", "catalog", query={"lane": lane, "domain": domain, "learnable": 1 if learnable else None, "values": None if values else 0})["result"])

    def library(self, q: Optional[str] = None, offset: Optional[int] = None, limit: Optional[int] = None) -> Dict[str, Any]:
        return self.request("GET", "library", query={"q": q, "offset": offset, "limit": limit})["result"]

    def export(self, roots: List[Dict[str, str]], container: str = "json") -> Any:
        r = self.request("POST", "library/export", {"roots": roots, "container": container}, raw=container == "zip")
        return r if container == "zip" else r["result"]

    def plan(self, bundle: Any, on_conflict: Optional[str] = None, expected: Optional[Dict[str, int]] = None) -> Dict[str, Any]:
        if isinstance(bundle, (bytes, bytearray)):
            return self.request("POST", "library/plan", bytes(bundle), query={"onConflict": on_conflict})
        return self.request("POST", "library/plan", {"bundle": bundle, "options": _options(on_conflict, expected)})

    def import_bundle(self, bundle: Any, on_conflict: Optional[str] = None, expected: Optional[Dict[str, int]] = None, request_id: Optional[str] = None) -> Dict[str, Any]:
        """Import, all or nothing. Safe to retry with the same request_id."""
        request_id = request_id or "req-" + secrets.token_hex(12)
        if isinstance(bundle, (bytes, bytearray)):
            return self.request("POST", "library/import", bytes(bundle), query={"onConflict": on_conflict, "requestId": request_id})
        return self.request("POST", "library/import", {"bundle": bundle, "options": _options(on_conflict, expected), "requestId": request_id})

    def drafts(self) -> Dict[str, Any]:
        return self.request("GET", "drafts")["result"]

    def open_draft(self, snapshot_uid: str, module: Any = "new") -> "Draft":
        return Draft(self, self.request("POST", "drafts", {"source": {"snapshotUid": snapshot_uid}, "module": module})["result"])

    def recover_draft(self, draft_id: str) -> "Draft":
        return Draft(self, self.request("POST", "drafts", {"recover": draft_id})["result"])

    def events(self) -> Iterator[Dict[str, Any]]:
        """Events as they come (blocks). There is no replay: after 'hello' or 'resync', read state again."""
        rq = urllib.request.Request(self.base_url + "/api/v1/events", headers={"Authorization": "Bearer " + self.token})
        with urllib.request.urlopen(rq) as r:
            for line in r:
                line = line.strip()
                if line:
                    ev = json.loads(line)
                    if ev.get("type") != "ping":
                        yield ev


class Draft:
    def __init__(self, bridge: Bridge, info: Dict[str, Any]):
        self.bridge, self.info, self.id, self.lease, self.rev = bridge, info, info["id"], info["lease"], info.get("rev", 0)

    def _call(self, method: str, what: str, body: Any = None, raw: bool = False, query: Optional[Dict[str, Any]] = None) -> Any:
        return self.bridge.request(method, "drafts/" + self.id + ("/" + what if what else ""), body, lease=self.lease, raw=raw, query=query)

    def command(self, op: str, **args: Any) -> Dict[str, Any]:
        r = self._call("POST", "commands", {"op": op, "args": args})
        self.rev = r.get("rev", self.rev)
        return r

    def batch(self, commands: List[Dict[str, Any]]) -> Dict[str, Any]:
        r = self._call("POST", "commands", {"batch": commands})
        self.rev = r.get("rev", self.rev)
        return r

    def catalog(self, lane: Optional[str] = None, learnable: bool = False) -> Catalog:
        return Catalog(self._call("GET", "catalog", query={"lane": lane, "learnable": 1 if learnable else None})["result"])

    def set_parameter(self, target: str, value: Optional[float] = None, choice: Any = None, binding: Optional[str] = None) -> Dict[str, Any]:
        a: Dict[str, Any] = {"target": target}
        if choice is not None:
            a["choice"] = choice
        else:
            a["value"] = value
        if binding:
            a["binding"] = binding
        return self.command("setParameter", **a)

    def set_step_velocity(self, lane: str, step: int, value: float) -> Dict[str, Any]:
        """step counts from 0."""
        return self.command("setStepVelocity", lane=lane, step=step, value=value)

    def learn_begin(self, fader: int, slot: Optional[int] = None, mode: str = "new") -> Dict[str, Any]:
        a: Dict[str, Any] = {"fader": fader, "mode": mode}
        if slot:
            a["slot"] = slot
        return self.command("learnBegin", **a)

    def learn_capture(self) -> Dict[str, Any]:
        return self.command("learnCapture")

    def learn_cancel(self) -> Dict[str, Any]:
        return self.command("learnCancel")

    def set_fader(self, fader: int, value: float) -> Dict[str, Any]:
        return self.command("setFader", fader=fader, value=value)

    def get_module(self) -> Dict[str, Any]:
        return self.command("getModule")["result"]

    def get_macro(self, fader: int, slot: Optional[int] = None) -> Dict[str, Any]:
        return self.command("getMacro", **({"fader": fader, "slot": slot} if slot else {"fader": fader}))["result"]

    def add_snapshots(self, uids: List[str]) -> Dict[str, Any]:
        return self._call("POST", "snapshots", {"uids": uids})

    def set_stack_stops(self, position: int, stops: List[Dict[str, Any]], name: Optional[str] = None) -> Dict[str, Any]:
        have = {s["uid"] for s in self.command("getSnapshots")["result"]}
        need = [u for u in dict.fromkeys(s["snapshotUid"] for s in stops) if u not in have]
        if need:
            self.add_snapshots(need)
        a: Dict[str, Any] = {"position": position, "stops": stops}
        if name is not None:
            a["name"] = name
        return self.command("setStackStops", **a)

    def audition(self, play: Optional[bool] = None, route: Optional[str] = None, restart: bool = False) -> Dict[str, Any]:
        body: Dict[str, Any] = {}
        if play is not None:
            body["play"] = play
        if route:
            body["route"] = route
        if restart:
            body["restart"] = True
        return self._call("POST", "audition", body)["result"]

    def save(self, snapshot: Any = None, module: Any = None, keep_macros: Optional[List[Any]] = None, performance: Optional[Dict[str, Any]] = None,
             request_id: Optional[str] = None) -> Dict[str, Any]:
        """Save into the library, all or nothing. Safe to retry with the same request_id."""
        body: Dict[str, Any] = {"requestId": request_id or "req-" + secrets.token_hex(12)}
        if snapshot:
            body["snapshot"] = snapshot
        if module:
            body["module"] = module
        if keep_macros:
            body["keepMacros"] = keep_macros
        if performance:
            body["performance"] = performance
        return self._call("POST", "save", body)

    def export(self, roots: Optional[List[Dict[str, str]]] = None, container: str = "json") -> Any:
        body: Dict[str, Any] = {"container": container}
        if roots:
            body["roots"] = roots
        r = self._call("POST", "export", body, raw=container == "zip")
        return r if container == "zip" else r["result"]

    def close(self, keep: bool = False) -> Dict[str, Any]:
        return self._call("DELETE", "", query={"keep": 1 if keep else None})


def stop(snapshot_uid: str, lanes: Optional[List[str]] = None, returns: bool = False, bus: bool = False, master: bool = False,
         take_notes: bool = False, blend_instrument: bool = False) -> Dict[str, Any]:
    """A stack stop for Draft.set_stack_stops, by lane name."""
    s: Dict[str, Any] = {"snapshotUid": snapshot_uid, "takeNotes": take_notes, "blendInstrument": blend_instrument}
    if lanes or returns or bus or master:
        s["scope"] = {"lanes": list(lanes or []), "returns": returns, "bus": bus, "master": master}
    return s


def _options(on_conflict: Optional[str], expected: Optional[Dict[str, int]]) -> Dict[str, Any]:
    o: Dict[str, Any] = {}
    if on_conflict:
        o["onConflict"] = on_conflict
    if expected:
        o["expected"] = expected
    return o


def _http(method: str, url: str, body: Any = None, headers: Optional[Dict[str, str]] = None, raw: bool = False) -> Any:
    headers = dict(headers or {})
    data = None
    if isinstance(body, (bytes, bytearray)):
        data, headers["Content-Type"] = bytes(body), "application/zip"
    elif body is not None:
        data, headers["Content-Type"] = json.dumps(body).encode("utf-8"), "application/json"
    rq = urllib.request.Request(url, data=data, method=method, headers=headers)
    opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))     # loopback: never through a proxy
    try:
        with opener.open(rq, timeout=90) as r:
            payload = r.read()
            if raw and not r.headers.get("Content-Type", "").startswith("application/json"):
                return payload
            j = json.loads(payload)
            status = r.status
    except urllib.error.HTTPError as e:
        payload = e.read()
        status = e.code
        try:
            j = json.loads(payload)
        except ValueError:
            raise SF000Error("UNKNOWN", f"HTTP {status}", status=status)
    if status >= 400 or j.get("ok") is False:
        first = j.get("error") or (j.get("errors") or [{}])[0] or {}
        raise SF000Error(first.get("code", "UNKNOWN"), first.get("message", f"HTTP {status}"), first.get("path", ""), first.get("details"), status, j)
    return j


# --------------------------------------------------------------------------- command line
def _main(argv: List[str]) -> int:
    usage = ("sf000.py inspect FILE\n"
             "sf000.py validate FILE [--catalog CATALOG.json] [--library-list LIST.json]\n"
             "sf000.py pack BUNDLE.sf000.json OUT.sf000         (assets are read from beside the .json; OUT may also end .sf000.zip)\n")
    if len(argv) < 3:
        sys.stdout.write(usage)
        return 1
    cmd, file = argv[1], Path(argv[2])
    opt = lambda name: argv[argv.index(name) + 1] if name in argv and argv.index(name) + 1 < len(argv) else None
    try:
        bundle = read_bundle(file)
    except (OSError, ValueError, KeyError, zipfile.BadZipFile) as e:
        print(json.dumps({"ok": False, "errors": [{"code": "INVALID_TARGET", "message": f"Could not read {file}: {e}"}]}, indent=1))
        return 4
    if cmd == "inspect":
        print(json.dumps(inspect(bundle), indent=1))
        return 0
    if cmd == "validate":
        cat = Catalog.load(opt("--catalog")) if opt("--catalog") else None
        uids = None
        if opt("--library-list"):
            uids = [s["uid"] for s in json.loads(Path(opt("--library-list")).read_text(encoding="utf-8")).get("snapshots", [])]
        r = validate(bundle, cat, uids, assets_root=file)
        print(json.dumps(r, indent=1))
        return 0 if r["ok"] else 2
    if cmd == "pack" and len(argv) >= 4:
        out = Path(argv[3])
        with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr("bundle.sf000.json", json.dumps(bundle))
            for a in bundle.get("assets", []):
                data = _read_asset(file, a["file"])
                if data is None:
                    print(json.dumps({"ok": False, "errors": [{"code": "MISSING_ASSET", "message": f"{a['file']} is not beside {file}."}]}, indent=1))
                    return 2
                z.writestr(zipfile.ZipInfo(a["file"]), data, zipfile.ZIP_STORED)
        print(json.dumps({"ok": True, "file": str(out)}, indent=1))
        return 0
    sys.stdout.write(usage)
    return 1


if __name__ == "__main__":
    sys.exit(_main(sys.argv))
