"""Exercise Kick Forge via actual snapshots, arrangement playback and offline stereo stems."""
import argparse
from array import array
from copy import deepcopy
import json
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import wave

ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "build-grid/SF000_artefacts/Release/SF-000 Grid.app/Contents/MacOS/SF-000 Grid"
RATE = 48000
BAR = RATE * 240 / 132
TIMES = (0, 10, 65, 220, 500, None)


def arrangement():
    data = json.loads((ROOT / "tests/fixtures/session-2026-11-11.json").read_text())
    data["controls"] = {}  # The fixture mutes the kick.
    seed = next(s for s in data["library"] if s["id"] == 1000)
    for lane in seed["patterns"]:
        lane["steps"] = []
    # Leave the snapshot crossfade clear of the two attacks.
    seed["patterns"][0]["steps"] = [[i, 1., .5, 1, 0, 3] for i in (1, 9)]
    seed["lists"] = 10
    seed["setup"]["lanes"][0] = {
        "model": "KICK FORGE", "fg_ground": 0., "fg_vary": 0., "fg_click": .55,
        "fg_drive": .24, "fg_impact": .5, "fg_char": .38, "fg_body": .6
    }
    seed["values"]["kick.decay"] = .31
    data["library"] = []
    data["arrangement"] = {"parts": []}
    for i, ms in enumerate(TIMES):
        snap = deepcopy(seed)
        snap["id"] = 1000 + i
        snap["name"] = "Legacy" if ms is None else "Attack %d" % ms
        if ms is not None:
            # JUCE skewed range, 25 ms at 0.5. Omit the field completely on the final recall.
            snap["setup"]["lanes"][0]["fg_attack"] = (ms / 500) ** (math.log(.5) / math.log(.05))
        data["library"].append(snap)
        data["arrangement"]["parts"].append({"snap": snap["id"], "bars": 1, "morph": 0.0})
    return data


def read_stem(path):
    chunks = {}
    with path.open("rb") as stream:
        assert stream.read(12)[8:] == b"WAVE"
        while True:
            header = stream.read(8)
            if not header:
                break
            name, size = struct.unpack("<4sI", header)
            chunks[name] = stream.read(size)
            if size & 1:
                stream.read(1)
    fmt, channels, rate, _, _, bits = struct.unpack_from("<HHIIHH", chunks[b"fmt "])
    assert (fmt, channels, rate, bits) == (3, 2, RATE, 32)
    pcm = array("f", chunks[b"data"])
    if sys.byteorder != "little":
        pcm.byteswap()
    assert len(pcm) >= 2 * int(BAR * len(TIMES))
    assert all(math.isfinite(x) for x in pcm)
    return pcm


def render(app, folder, data):
    folder.mkdir()
    src = folder / "fixture.json"
    src.write_text(json.dumps(data))
    output = folder / "print"
    output.mkdir()
    subprocess.run([str(app.resolve()), "--printsession", str(src), str(output),
                    "--rate", str(RATE)], check=True)
    stems = list(output.rglob("01 KICK.wav"))
    if len(stems) != 1:
        raise SystemExit("No isolated kick stem. Close running copies of Grid before testing.")
    return read_stem(stems[0])


def measure(samples):
    for i, ms in enumerate(TIMES):
        for step in (1, 9):
            start = round(BAR * (i + step / 16))
            attack = samples[2 * start:2 * (start + int(.75 * RATE)):2]
            mag = list(map(abs, attack))
            peak = max(mag)
            at = mag.index(peak) * 1000 / RATE
            onset = math.sqrt(sum(x*x for x in attack[:960]) / 960)
            print("Bar %d  step %02d  %-9s  peak %.4f at %6.2f ms  first 20 ms RMS %.5f" %
                  (i+1, step+1, "legacy" if ms is None else "%d ms" % ms, peak, at, onset))
            assert .2 < peak < 1. and abs(at - (ms or 0)) < 16., (ms, peak, at)
            if not ms:
                assert at < 5 and onset > .2, "Legacy snap inherited an attack"
            if ms and ms >= 65:
                assert onset < .1, "Early transient leaked through the rise"


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--grid", type=Path, default=APP)
    p.add_argument("--reference", type=Path, help="Optional R2 executable")
    p.add_argument("--demo", type=Path, help="Optional output path for the 16-bit kick stem")
    args = p.parse_args()
    with tempfile.TemporaryDirectory(prefix="sf-forge-check-") as tmp:
        root = Path(tmp)
        data = arrangement()
        pcm = render(args.grid, root / "grid", data)
        measure(pcm)
        if args.reference:
            for snap in data["library"]:
                snap["setup"]["lanes"][0].pop("fg_attack", None)
            old = render(args.reference, root / "reference", data)
            # Use identical arrangements throughout. A different second snapshot can already
            # crossfade in during the last audio buffer of bar one.
            missing = render(args.grid, root / "legacy", data)
            for snap in data["library"]:
                snap["setup"]["lanes"][0]["fg_attack"] = 0.
            zero = render(args.grid, root / "zero", data)
            assert missing.tobytes() == old.tobytes(), "An old snapshot changed the kick"
            assert zero.tobytes() == old.tobytes(), "Default attack changed the kick"
            print("Legacy and explicit zero both match the complete R2 stereo kick stem byte for byte.")
        if args.demo:
            # Keep the relative levels, including the tails, without per-hit normalisation.
            out = array("h", (round(32767 * x) for x in pcm))
            if sys.byteorder != "little":
                out.byteswap()
            with wave.open(str(args.demo), "wb") as f:
                f.setparams((2, 2, RATE, 0, "NONE", "not compressed"))
                f.writeframes(out.tobytes())
        print("Kick Forge attack checks passed.")


if __name__ == "__main__":
    main()
