"""The Grid package's own checks: python3 -m unittest discover -s controllers/grid/tests"""
import copy
import json
import os
import re
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
GRID = os.path.dirname(HERE)
sys.path.insert(0, GRID)
sys.path.insert(0, HERE)
import sfwire as W  # noqa: E402
import gridsim  # noqa: E402


def _load(path):
    with open(path, encoding="utf-8") as fh:
        return json.load(fh)


def _dump(obj, path):
    with open(path, "w", encoding="utf-8") as fh:
        json.dump(obj, fh)


M = W.MANIFEST
SCEN = os.path.join(GRID, "scenarios")
HELPER = open(os.path.join(GRID, "lua", "sf000.lua"), encoding="utf-8").read()


class Generated(unittest.TestCase):
    def test_up_to_date(self):
        r = subprocess.run([sys.executable, os.path.join(GRID, "make.py"), "--check"], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def test_limits(self):
        self.assertLess(len(HELPER.encode()), 15000, "helper over the 15 KB hardware recommendation")
        for f in os.listdir(os.path.join(GRID, "profiles")):
            p = _load(os.path.join(GRID, "profiles", f))
            self.assertLess(len(json.dumps(p, separators=(",", ":")).encode()), 256 * 1024)
            for c in p["configs"]:
                for ev in c["events"]:
                    self.assertLessEqual(len(ev["config"].encode()), 908, f)

    def test_every_element_and_event(self):
        want = {"EF44": "eeeeffff", "EN16": "e" * 16, "PBF4": "ppppffffbbbb"}
        evs = {"e": [0, 2, 3, 6], "f": [0, 1, 6], "p": [0, 1, 6], "b": [0, 3, 6]}
        for f in os.listdir(os.path.join(GRID, "profiles")):
            p = _load(os.path.join(GRID, "profiles", f))
            kinds = want[p["type"]]
            els = {c["controlElementNumber"]: [e["event"] for e in c["events"]] for c in p["configs"]}
            self.assertEqual(sorted(els), list(range(len(kinds))) + [255], f)
            self.assertEqual(els[255], [0, 4, 6])
            for i, k in enumerate(kinds):
                self.assertEqual(els[i], evs[k], "%s element %d" % (f, i))

    def test_inventory(self):
        # G01: three EF44, two EN16, one PBF4; every control has its own address
        mods = sorted(r["module"] for r in M["roles"])
        self.assertEqual(mods, ["EF44", "EF44", "EF44", "EN16", "EN16", "PBF4"])
        seen = set()
        kinds = {"EF44": "eeeeffff", "EN16": "e" * 16, "PBF4": "ppppffffbbbb"}
        for r in M["roles"]:
            ch = r["channel"] - 1
            self.assertEqual(ch, r["index"])
            for e, k in enumerate(kinds[r["module"]]):
                if k == "e":
                    addrs = [(ch, 20 + e), (ch, 40 + e)]
                elif k == "f":
                    addrs = [(ch, 60 + e - 4)]
                elif k == "p":
                    addrs = [(ch, 20 + e)]
                else:
                    addrs = [(ch, 40 + e - 8)]
                for a in addrs:
                    self.assertNotIn(a, seen)
                    seen.add(a)
        self.assertEqual(len(seen), 3 * 12 + 2 * 32 + 12)
        self.assertEqual(M["surface"]["faders"][:2], ["kick", "rumble"])
        self.assertEqual(M["surface"]["faders"][-1], "MASTER")

    def test_helper_numbers_match_manifest(self):
        ops = dict(re.findall(r"(\w+)\s*=\s*(\d+)", "\n".join(l for l in HELPER.splitlines() if l.startswith("local HELLO") or l.startswith("local WELCOME"))))
        names = re.findall(r"local (\w+(?:, \w+)*) = (\d+(?:, \d+)*)", HELPER)
        got = {}
        for ns, vs in names:
            for n, v in zip(ns.split(", "), vs.split(", ")):
                got[n] = int(v)
        for op, code in W.OPS.items():
            if op == "IDENT":
                continue
            self.assertEqual(got[op], code, op)
        self.assertEqual(got["LAYER"], M["feedback"]["layer"])
        self.assertEqual(got["SILENT"], M["timing"]["hostSilentTicks"])
        self.assertEqual(got["PULSE"], M["timing"]["pulseTimeoutLedTicks"])
        pal = re.search(r"local PAL = \{(.*?)\n\}", HELPER, re.S).group(1)
        rows = re.findall(r"\{(\d+), (\d+), (\d+), (\d+)\}", pal)
        self.assertEqual(len(rows), len(M["feedback"]["states"]))
        for s, row in zip(M["feedback"]["states"], rows):
            self.assertEqual([int(x) for x in row], s["rgb"] + [s["pattern"]], s["name"])
        self.assertIn("timer_start(S.n, %d)" % M["timing"]["tickMs"], HELPER)


class Codec(unittest.TestCase):
    def test_round_trip(self):
        for op in W.OPS:
            for p in ([], [0, 127, 5], list(range(100))):
                f = W.encode(op, 3, 2097151, 16383, p)
                d = W.decode(f)
                self.assertEqual((d["name"], d["role"], d["session"], d["seq"], d["payload"]), (op, 3, 2097151, 16383, p))

    def test_rejects(self):
        good = W.encode("INPUT", 0, 1000, 5, [0, 20, 1])
        bad = []
        for i in range(1, len(good) - 1):
            b = list(good)
            b[i] = (b[i] + 1) & 127
            bad.append(b)
        bad += [good[:-1], good[1:], good[:10] + good[11:], good + [0xF7], [0xF0] + [0x7D, 0x53, 0x46] + good[4:]]
        hi = list(good)
        hi[14] = 200
        bad.append(hi)
        for b in bad:
            with self.assertRaises(W.WireError, msg=str(b)):
                W.decode(b)
        with self.assertRaises(W.WireError):
            W.encode("INPUT", 0, 0, 0, [128])
        with self.assertRaises(W.WireError):
            W.encode("FEEDBACK", 0, 0, 0, [0] * 101)


class Scenarios(unittest.TestCase):
    def test_each(self):
        names = sorted(f for f in os.listdir(SCEN) if f.endswith(".json"))
        self.assertGreaterEqual(len(names), 9)
        for f in names:
            with self.subTest(f):
                gridsim.Sim().run(os.path.join(SCEN, f))

    def test_each_on_the_firmware(self):
        # every scenario again as firmware 1.5.8 meets a helper file: compact names only (event code compressed as the
        # Editor does), System counted with no LED, SysEx unheard until rx_mode turns it on. Revision 1 failed every one
        # of these at its first step.
        for f in sorted(f for f in os.listdir(SCEN) if f.endswith(".json")):
            with self.subTest(f):
                gridsim.Sim(firmware=True).run(os.path.join(SCEN, f))

    def test_identify_on_the_firmware(self):
        # the IDENTIFY profiles start, light the control touched, and report it, under the firmware's names
        for typ, role in (("EF44", "MIX_LEFT"), ("EN16", "BANK_LEFT"), ("PBF4", "PERFORMANCE")):
            with self.subTest(typ):
                sim = gridsim.Sim(firmware=True)
                m = sim.mods[role]
                m.profiles[0] = _load(os.path.join(GRID, "profiles", "SF-000 IDENTIFY %s.json" % typ))
                m.activate(0, 0)
                if typ == "PBF4":
                    m.button(8, True)
                else:
                    m.encoder(0, 1)
                self.assertTrue(sim.queue, "nothing reported")
                self.assertEqual(sim.queue[-1][1][:7], [240, 125, 83, 71, 1, 6, 127])
                self.assertEqual(m.led(8 if typ == "PBF4" else 0, 1)["r"], 255)

    def test_a_wrong_byte_fails(self):
        # the harness really compares: one changed byte in an expectation fails the scenario
        sc = _load(os.path.join(SCEN, "02-mixer.json"))
        for i, s in enumerate(sc["steps"]):
            if s["type"] == "expect_midi" and s["bytes"][5] == W.OPS["INPUT"]:
                break
        bad = copy.deepcopy(sc)
        bad["steps"][i]["bytes"][15] ^= 1
        with tempfile.TemporaryDirectory() as d:
            os.makedirs(os.path.join(d, "scenarios"))
            os.symlink(os.path.join(GRID, "profiles"), os.path.join(d, "profiles"))
            p = os.path.join(d, "scenarios", "bad.json")
            _dump(bad, p)
            with self.assertRaises(gridsim.Fail):
                gridsim.Sim().run(p)

    def test_every_frame_decodes(self):
        for f in sorted(os.listdir(SCEN)):
            sc = _load(os.path.join(SCEN, f))
            for s in sc["steps"]:
                if s["type"] == "expect_midi":
                    W.decode(s["bytes"])

    def test_no_input_before_ready(self):
        # a turn and a fader move before the handshake send nothing
        sim = gridsim.Sim()
        sc = {"schema": "org.gridtwin.scenario", "version": 1, "layout": "SF_PRESET",
              "profiles": [{"role": r, "path": "../profiles/SF-000 %s.json" % r, "page": "all"} for r, *_ in gridsim.Sim.LAYOUT],
              "steps": [{"t": 0, "type": "clear_midi"},
                        {"t": 1, "type": "encoder", "role": "BANK_LEFT", "element": 3, "delta": 4},
                        {"t": 2, "type": "absolute", "role": "MIX_LEFT", "element": 5, "value": 0.5},
                        {"t": 3, "type": "button", "role": "PERFORMANCE", "element": 8, "down": True}]}
        with tempfile.TemporaryDirectory() as d:
            os.makedirs(os.path.join(d, "scenarios"))
            os.symlink(os.path.join(GRID, "profiles"), os.path.join(d, "profiles"))
            p = os.path.join(d, "scenarios", "x.json")
            _dump(sc, p)
            sim.run(p)


if __name__ == "__main__":
    unittest.main()
