#!/usr/bin/env python3
"""Build an arrangement and a performance descriptor offline.

    python3 build_arrangement.py [SOURCE.sf000.zip] [CATALOG.json] [OUT.sf000.zip]

The arrangement repeats a snapshot, has a BREAK of three quarter-bars, a part
that takes only two lanes without notes, and a fill. Validate the result with
`SF-000 --authoring validate OUT.sf000.zip`.
"""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "sdk" / "python"))
import sf000  # noqa: E402

here = Path(__file__).resolve().parent
fixtures = here.parent / "fixtures"
source = Path(sys.argv[1]) if len(sys.argv) > 1 else fixtures / "05-arrangement.sf000.zip"
catalog = sf000.Catalog.load(sys.argv[2] if len(sys.argv) > 2 else fixtures / "catalog.json")
out = Path(sys.argv[3]) if len(sys.argv) > 3 else Path("built-arrangement.sf000.zip")

b = sf000.BundleBuilder(catalog, producer={"id": "example.build_arrangement", "version": "1"})
uids = b.add_snapshots_from(source)
a_uid, b_uid = uids[0], uids[-1]

arr = b.arrangement("EXAMPLE SET")
arr.part(a_uid, bars=8)                                             # the whole rig, with its notes
arr.part(b_uid, bars=8, morph=2, lanes=["closed_hat", "open_hat"])  # only the hats change, over two bars
arr.break_(3)                                                       # three quarters of a bar of nothing
arr.part(a_uid, bars=16, morph=0.5, fill=1)                         # back, with a quarter-bar fill before it
arr.part(b_uid, bars=8, lanes=["kick", "bass"], notes=False)        # the sound of two lanes, keeping the pattern playing
arr.ext["example.build_arrangement"] = {"note": "made offline"}

b.performance("perf-example-set", "EXAMPLE SET", arrangement=arr, initial_snapshot_uid=a_uid,
              context={"bpm": 132, "note": "Start with the returns as the first snapshot has them."})

bundle = b.build()
report = sf000.validate(bundle, catalog)
print(json.dumps({"ok": report["ok"], "errors": report["errors"], "warnings": report["warnings"],
                  "parts": len(bundle["native"]["arrangements"][0]["arrangement"]["parts"])}, indent=1))
if not report["ok"]:
    sys.exit(2)
b.write(out, bundle)
print("wrote", out)
