#!/usr/bin/env python3
"""Build a complete module offline, with the instrument closed.

Reads a catalog and the snapshots of an exported bundle, builds a module with
macros on all four faders (two of them with more than one bank slot) and two
stack knobs with scoped stops, validates it and writes a .sf000.zip.

    python3 build_module.py [SOURCE.sf000.zip] [CATALOG.json] [OUT.sf000.zip]

With no arguments it uses the fixtures that ship with the SDK. Then:

    SF-000 --authoring validate OUT.sf000.zip      # the instrument's own check
    SF-000 --authoring import   OUT.sf000.zip      # into a library that is not open
"""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "sdk" / "python"))
import sf000  # noqa: E402

here = Path(__file__).resolve().parent
fixtures = here.parent / "fixtures"
source = Path(sys.argv[1]) if len(sys.argv) > 1 else fixtures / "04-full-module.sf000.zip"
catalog = sf000.Catalog.load(sys.argv[2] if len(sys.argv) > 2 else fixtures / "catalog.json")
out = Path(sys.argv[3]) if len(sys.argv) > 3 else Path("built-module.sf000.zip")

b = sf000.BundleBuilder(catalog, producer={"id": "example.build_module", "version": "1"})
uids = b.add_snapshots_from(source)          # every snapshot in the source bundle, with its audio
base, other = uids[0], uids[-1]

# Targets are found by name in the catalog. Nothing here knows a lane's bit or a knob's index.
bass_filter = "ctl:bass.filter"              # the lane FILTER: the same on every model
assert catalog.param(bass_filter)["can"]["macroLearn"]

# Fader 1: two macros in its bank. Slot 1 opens the bass filter; slot 2 is a hat fill.
filter_open = b.macro("FILTER").tie(bass_filter, +0.35).tie("ctl:bass.send_a", +0.30)
hat_fill = (b.macro("HAT FILL")
            .tie_step("closed_hat", 2, +0.8)      # steps count from 0: this is the third sixteenth
            .tie_step("closed_hat", 6, +0.8)
            .tie_step("closed_hat", 10, +0.6))
# Fader 2: remove the kick (velocity to nothing on its four steps) and thin the bass.
no_kick = b.macro("DROP")
for step in (0, 4, 8, 12):
    no_kick.tie_step("kick", step, -1.0)
no_kick.tie("ctl:bass.level", -0.25)
# Fader 3: a CONFIG value. The catalog says which CONFIG values a macro can learn.
learnable_cfg = [p for p in catalog.find(lane="bass", learnable=True, domain="config") if p["label"] == "AMOUNT" and p.get("group") == "MOTION 1"]
motion = b.macro("MOTION").tie(learnable_cfg[0]["id"], +0.4)
# Fader 4: sends.
space = b.macro("SPACE").tie("ctl:closed_hat.send_b", +0.5).tie("ctl:clap.send_b", +0.5)

module = b.module("EXAMPLE MODULE")
module.fader(1, filter_open, hat_fill)       # slot 1 is the one brought up
module.fader(2, no_kick)
module.fader(3, motion)
module.fader(4, space)

# Stack knob 1: the whole of `base`, then only the hats of `other`, taking its notes (N).
module.stack_knob(1, b.stack("HATS IN")
                  .stop(base)
                  .stop(other, lanes=["closed_hat", "open_hat"], take_notes=True))
# Stack knob 2: the bass of `other`, blending its instrument (M).
module.stack_knob(2, b.stack("BASS SWAP")
                  .stop(base, lanes=["bass"])
                  .stop(other, lanes=["bass"], blend_instrument=True))
module.ext["example.build_module"] = {"note": "made offline"}     # a tool's own data: carried, not interpreted

b.keep_macro(filter_open)                    # also in the library as a macro by itself

bundle = b.build()
report = sf000.validate(bundle, catalog)
print(json.dumps({"ok": report["ok"], "errors": report["errors"], "warnings": report["warnings"],
                  "requires": bundle["requires"]["capabilities"], "snapshots": len(bundle["native"]["library"])}, indent=1))
if not report["ok"]:
    sys.exit(2)
b.write(out, bundle)
print("wrote", out)
