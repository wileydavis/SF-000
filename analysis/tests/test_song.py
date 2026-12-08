"""SONG checked on stems made here, whose notes are known. python3 -m unittest discover -s tests"""
from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np
import soundfile as sf

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from sfa import song  # noqa: E402

RATE = 44100
BPM = 124.0


def stems(bars=16, change=8):
    """Made-up stems, Ableton's way: DRUMS (a kick on every beat; a clap on 2 and 4; hats on the offbeats from bar `change`
    on) and BASS (D#2 on the eighths, E2 in the second half of each bar), and VOCALS with nothing in them."""
    step = 60.0 / BPM / 4
    n = int(RATE * step * 16 * bars) + RATE
    drums = np.zeros(n); bass = np.zeros(n)
    rng = np.random.default_rng(1)
    k = np.arange(int(0.22 * RATE)) / RATE
    kick = np.sin(2 * np.pi * (48 + 140 * np.exp(-k * 35)) * k) * np.exp(-k * 14)
    h = np.arange(int(0.04 * RATE)) / RATE
    hat = rng.standard_normal(len(h)) * np.exp(-h * 120)
    hat = np.diff(np.diff(hat, prepend=0), prepend=0) * 0.4             # (bright: noise, twice differenced)
    c = np.arange(int(0.12 * RATE)) / RATE
    clap = rng.standard_normal(len(c)) * np.exp(-c * 30) * 0.35
    clap = np.convolve(clap, np.ones(3) / 3, mode="same")
    nb = np.arange(int(step * 2 * RATE * 0.8)) / RATE
    env = np.minimum(1, nb / 0.004) * np.exp(-nb * 3)
    def put(x, at, s):
        i = int(at * RATE); x[i:i + len(s)] += s[: max(0, len(x) - i)]
    for b in range(bars):
        for st in range(16):
            t = (b * 16 + st) * step
            if st % 4 == 0:
                put(drums, t, kick)
            if st in (4, 12):
                put(drums, t, clap)
            if b >= change and st % 4 == 2:
                put(drums, t, hat)
            if st % 2 == 0:
                f = 77.78 if st < 8 else 82.41                             # (D#2, E2)
                tone = sum(np.sin(2 * np.pi * f * h_ * nb) / h_ for h_ in range(1, 8)) * env * 0.25
                put(bass, t, tone)
    return drums.astype(np.float32), bass.astype(np.float32)


class SongCheck(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = Path(tempfile.mkdtemp())
        d, b = stems()
        sf.write(cls.dir / "TEST [x] (Drums).wav", d, RATE)
        sf.write(cls.dir / "TEST [x] (Bass).wav", b, RATE)
        sf.write(cls.dir / "TEST [x] (Vocals).wav", np.zeros_like(b), RATE)
        cls.out = cls.dir / "out" / "TEST.sfsong"
        cls.rc = song.run(str(cls.dir), None, str(cls.out), "TEST", None)
        cls.doc = json.loads(cls.out.read_text())

    def test_written(self):
        self.assertEqual(self.rc, 0)
        self.assertEqual(self.doc["sf000song"], 1)
        self.assertTrue(self.out.with_suffix(".txt").exists())
        self.assertIn("vocals", self.doc["heard"]["silent"], "a silent stem is left out")

    def test_grid(self):
        self.assertAlmostEqual(self.doc["bpm"], BPM, delta=0.1)
        self.assertLess(self.doc["heard"]["first beat (s)"], 0.02, "bar 1 where the stems begin")

    def test_parts(self):
        parts = self.doc["song"]["parts"]
        self.assertEqual([p["bars"] for p in parts], [8, 8], "the hats coming in make a second part")
        self.assertNotEqual(parts[0]["chip"], parts[1]["chip"])

    def test_drums(self):
        a, b = (next(c for c in self.doc["chips"] if c["key"] == p["chip"]) for p in self.doc["song"]["parts"])
        kick = a["patterns"]["kick"]
        self.assertEqual(kick["len"], 16, "a bar, repeated")
        self.assertEqual([s[0] for s in kick["steps"]], [0, 4, 8, 12])
        self.assertNotIn("closed_hat", a["patterns"], "no hats in the first part")
        self.assertEqual([s[0] for s in b["patterns"]["closed_hat"]["steps"]], [2, 6, 10, 14])
        self.assertEqual([s[0] for s in b["patterns"]["clap"]["steps"]], [4, 12])
        self.assertTrue(all(s[3] == 1 for s in kick["steps"]), "no ratchets that are not there")

    def test_bass(self):
        a = next(c for c in self.doc["chips"] if c["key"] == self.doc["song"]["parts"][0]["chip"])
        steps = a["patterns"]["bass"]["steps"]
        notes = {s[0]: 12 * (s[5] + 2) + s[4] for s in steps}
        self.assertEqual(sorted(notes)[:8], [0, 2, 4, 6, 8, 10, 12, 14], "a note on every eighth")
        self.assertEqual(notes[0], 39, "D#2")
        self.assertEqual(notes[8], 40, "E2 in the second half")
        self.assertTrue(all(0.5 <= s[2] <= 2.0 for s in steps), "held about as long as it sounds")


if __name__ == "__main__":
    unittest.main()
