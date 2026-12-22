"""Portable checks of the optional copy command with a disposable HOME."""
from pathlib import Path
import tempfile
import os
import subprocess
import sys
import json
import unittest

SCRIPT = Path(__file__).resolve().parents[1] / "copy-test-set.py"


class CopyTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.home = self.root / "Library" / "Application Support" / "SF-000"
        self.grid = self.home.with_name("SF-000 Grid")
        self.home.mkdir(parents=True)
        self.source = self.root / "External Drive" / "set"
        self.source.mkdir(parents=True)
        (self.home / "places.json").write_text(json.dumps({"library":str(self.source)}))
        (self.source / "clips").mkdir()
        (self.source / "samples").mkdir()
        self.sample = self.source / "samples" / "kick.wav"
        self.sample.write_bytes(b"sample")
        (self.source / "clips" / "77.ogg").write_bytes(b"clip")
        self.state = {"laneIn":[1], "laneOut":[2],"name":"set","media":str(self.sample),
                      "arrangement":[{"id":77,"lanes":4,"notes":True}]}
        (self.source / "session.json").write_text(json.dumps(self.state))
        for name in ("places.json","online.json","library-id.txt","audio.xml","midi.json","online-sent.json"):
            (self.source / name).write_text("private")

    def copy(self, *args):
        return subprocess.run([sys.executable,str(SCRIPT),*args],capture_output=True,
                              env=dict(os.environ, HOME=str(self.root))).returncode

    def test_isolation(self):
        self.assertEqual(self.copy(),0)
        new = json.loads((self.grid / "session.json").read_text())
        self.assertEqual(new["arrangement"],self.state["arrangement"])
        self.assertNotIn("laneOut",new)
        self.assertNotIn("laneIn",new)
        self.assertEqual({f.name for f in self.grid.iterdir()},{"session.json","clips","samples"})
        self.assertEqual(Path(new["media"]).resolve(),(self.grid / "samples" / "kick.wav").resolve())
        self.assertEqual((self.grid / "clips" / "77.ogg").read_bytes(),b"clip")
        Path(new["media"]).write_bytes(b"changed")
        self.assertEqual(self.sample.read_bytes(),b"sample")
        self.assertEqual(json.loads((self.source / "session.json").read_text()),self.state)
        self.assertNotEqual(self.copy(),0)
        self.assertEqual(Path(new["media"]).read_bytes(),b"changed")

    def test_link(self):
        (self.source / "clips" / "link").symlink_to(self.sample)
        self.assertNotEqual(self.copy(),0)
        self.assertFalse(self.grid.exists())

    def test_existing_link_to_stable(self):
        self.grid.symlink_to(self.source)
        self.assertNotEqual(self.copy(),0)
        self.assertEqual(json.loads((self.source / "session.json").read_text()),self.state)

    def test_unreadable(self):
        (self.source / "session.json").write_bytes(b"{broken")
        self.assertNotEqual(self.copy(),0)
        self.assertFalse(self.grid.exists())

    def test_default_library(self):
        (self.home / "places.json").unlink()
        (self.home / "session.json").write_text(json.dumps(self.state))
        self.assertEqual(self.copy(),0)
        self.assertEqual(json.loads((self.grid / "session.json").read_text())["name"],"set")


if __name__ == "__main__":
    unittest.main()
