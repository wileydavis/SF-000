#!/usr/bin/env python3
"""Teach a macro on the running instrument, from a script.

Start SF-000 first. Then:

    python3 learn_macro.py ["SNAPSHOT NAME"] [--route main]

It opens a draft on a snapshot, plays it, teaches fader 1 to open the bass
filter and bring in a closed-hat step, sweeps the fader, saves the module and
closes the draft. The set that is playing is not touched.
"""
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "sdk" / "python"))
import sf000  # noqa: E402

argv = sys.argv[1:]
route = None
if "--route" in argv:
    i = argv.index("--route")
    route = argv[i + 1]
    del argv[i:i + 2]
args = argv

sf = sf000.Bridge.connect()
lib = sf.library(q=args[0] if args else None, limit=5)
if not lib["snapshots"]:
    sys.exit("No such snapshot in the library.")
snap = lib["snapshots"][-1]
print("source:", snap["name"], snap["uid"])

draft = sf.open_draft(snap["uid"], module={"from": "new", "name": "SCRIPTED"})
try:
    au = draft.audition(play=True, route=route) if route else draft.audition(play=True)
    if not au["audible"]:
        print("playing, but not audible:", au.get("silentBecause"), "(pass --route main to hear it on outputs 1/2)")

    cat = draft.catalog(lane="bass")
    cutoff = cat.param("ctl:bass.filter")                    # the lane FILTER; its binding guards against a changed model
    draft.learn_begin(1)                                     # fader 1 goes to full and waits
    draft.set_parameter(cutoff["id"], min(1.0, cutoff["value"] + 0.3), binding=cutoff["binding"])
    draft.set_step_velocity("closed_hat", 6, 0.8)            # steps count from 0
    macro = draft.learn_capture()["result"]
    print("learned:", [(t["target"], round(t["amount"], 2)) for t in macro["ties"]])

    for v in (0.0, 0.5, 1.0, 0.0):                           # sweep it and listen
        draft.set_fader(1, v)
        time.sleep(1.5)

    saved = draft.save(module={"name": "SCRIPTED"}, keep_macros=[{"fader": 1, "name": "OPEN UP"}])
    print("saved:", saved["saved"], "written to disk:", saved["persisted"])
finally:
    draft.close()
