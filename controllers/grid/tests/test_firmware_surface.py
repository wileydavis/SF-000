"""Run the source-derived firmware API contract alongside the existing Twin scenarios.

This checks compact-only API names, System element bounds, and explicit SysEx RX.
It is a model test, not physical USB/hardware validation. Requires lupa >= 2.8.
"""
from pathlib import Path
import unittest

from lupa import lua55


class FirmwareSurface(unittest.TestCase):
    def test_helpers_on_compact_only_firmware_api(self):
        tests = Path(__file__).resolve().parent
        runtime = lua55.LuaRuntime(unpack_returned_tuples=True)
        runtime.globals().arg = runtime.table_from({1: str(tests.parent / "lua")})
        log = []
        runtime.globals().print = lambda *items: log.append(" ".join(map(str, items)))
        runtime.execute((tests / "firmware_surface_test.lua").read_text())
        self.assertTrue(any("IDENTIFY" in line for line in log), log)
        self.assertTrue(any("role 5" in line for line in log), log)


if __name__ == "__main__":
    unittest.main()
