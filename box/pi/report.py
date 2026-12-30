#!/usr/bin/env python3
"""How the box did: reads the newest log (or the one named) and says whether it passes the closed-box test."""
import glob, json, os, sys

want = float(os.environ.get("MINIJ_MINUTES", "60"))
args = sys.argv[1:]
files = args or sorted(glob.glob(os.path.expanduser("~/.config/Mini-J/box/box-*.jsonl")))
if not files:
    sys.exit("No log yet.")
rows, said = [], []
for line in open(files[-1], encoding="utf-8"):
    try:
        r = json.loads(line)
    except ValueError:
        continue                                    # (the power went in the middle of a line)
    (said if "say" in r else rows).append(r)
if not rows:
    sys.exit("Nothing in " + files[-1])

mins = (rows[-1]["t"] - rows[0]["t"]) / 60
playing = sum(1 for r in rows if r["run"]) / 60
steady = [r for r in rows if r["t"] > 15] or rows   # (the start, with the interface being opened, aside)
hot = max(r["temp"] for r in rows)
late = sum(r["late"] for r in steady)
power, known = 0, any(r["power"] >= 0 for r in rows)
for r in rows:
    if r["power"] >= 0:
        power |= r["power"]
silent = sum(1 for r in steady if r["run"] and (r["peak"] < -60 or (r.get("interface", True) and not r["sound"])))
bench = not any(r["board"] for r in rows)           # (no control board on it yet: its lines are not counted)
alone = sum(1 for r in steady if not r.get("interface", True))
gone = sum(1 for r in steady if not r["board"])
b0, b1 = steady[0]["bad"], steady[-1]["bad"]
checks = [
    (playing >= want, f"played for {playing:.0f} of the {mins:.0f} minutes it was on (wanted {want:.0f})"),
    (0 < hot < 80, f"hottest {hot:.1f} C (the Pi slows itself from 80)"),
    (late == 0, f"{late} buffers late (each can be a click)" + ("" if not late or "late_own" not in rows[0] else f": {sum(r.get('late_own', 0) for r in steady)} by the sound's own work, the rest kept waiting")),
    (not any(r.get("ran_dry", 0) for r in steady), f"the sound interface ran dry {sum(r.get('ran_dry', 0) for r in steady)} times (each one is heard)"),
    (known and not power & 0x70007, "supply and speed: " + ("not known" if not known else "nothing wrong" if not power & 0x70007 else
        ", ".join(n for b, n in ((0, "voltage too low"), (1, "speed capped"), (2, "slowed down")) if power & (0x10001 << b)))),
    (silent == 0, f"{silent} s silent while playing"),
    (bench or gone == 0, "no control board on it: not counted" if bench else f"control board missing for {gone} s"),
    (b1 - b0 == 0, f"{b1 - b0} damaged messages from the board"),
    (not any(r["light_fault"] for r in rows), "lights: " + ("the supply complained" if any(r["light_fault"] for r in rows) else "within their current")),
]
print(files[-1])
for ok, what in checks:
    print("  ok   " if ok else "  FAIL ", what)
print(f"  processor: {100 * sum(r['cpu'] for r in steady) / len(steady):.0f} % of the time there is on average, {100 * max(r['cpu_most'] for r in steady):.0f} % at worst")
if alone:
    print(f"  no sound interface for {alone / 60:.0f} of those minutes (it plays on, to the network only)")
for r in said:
    print(f"  {r['t'] / 60:6.1f} min  {r['say']}")
sys.exit(0 if all(ok for ok, _ in checks) else 1)
