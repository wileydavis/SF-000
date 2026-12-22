"""Render the repository fixture twice into disposable folders and compare every WAV."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "build-grid/SF000_artefacts/Release/SF-000 Grid.app/Contents/MacOS/SF-000 Grid"
FIXTURE = ROOT / "tests/fixtures/session-2026-11-11.json"


def render(app, source, output):
    output.mkdir()
    subprocess.run([str(app), "--printsession", str(source), str(output), "--rate", "48000"],
                   check=True)
    files = {f.name: hashlib.sha256(f.read_bytes()).hexdigest() for f in output.rglob("*.wav")}
    if not files or "00 SET.wav" not in files:
        raise SystemExit("No mix file. Close the app before running the check.")
    return files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--grid", type=Path, default=APP)
    parser.add_argument("--reference", type=Path,
                        help="Optional path to a separate Build 178 command-line executable")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="sf-grid-check-") as tmp:
        folder = Path(tmp).resolve()
        data = json.loads(FIXTURE.read_text())
        data["arrangement"] = {"parts": [
            {"snap":1000, "bars":1},
            {"snap":1003, "bars":1, "morph":0.5, "lanes":16381, "notes":False},
        ]}
        source = folder / "test.json"
        source.write_text(json.dumps(data))
        runs = [render(args.grid.resolve(),source,folder / "grid-1"),
                render(args.grid.resolve(),source,folder / "grid-2")]
        if args.reference:
            runs.append(render(args.reference.resolve(),source,folder / "reference"))
        unstable = set()
        for other in runs[1:]:
            unstable.update(name for name in set(other) | set(runs[0])
                            if runs[0].get(name) != other.get(name))
        if unstable:
            raise SystemExit("Different or missing WAV files\n" + "\n".join(sorted(unstable)))
        print(len(runs[0]),"identical WAV files across",len(runs),"renders")
        print("00 SET.wav",runs[0]["00 SET.wav"])


if __name__ == "__main__":
    main()
