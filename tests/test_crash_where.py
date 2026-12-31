#!/usr/bin/env python3
"""Checks of tools/crash_where.py (nothing is built, no panel needed)."""
import json
import sys
import tempfile
import unittest
from argparse import Namespace
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import build_names  # noqa: E402
import crash_where as cw  # noqa: E402
from check_release_dir import RETIRED_BUILDS  # noqa: E402
from test_compare_build_size import tiny_elf  # noqa: E402

BUILD = "ab" * 32
STATUS = {
    "version": "0.6.2-dev1", "variant": "esp8266", "build": BUILD,
    "lastCrash": {"fw": "0.6.2", "epc": "0x40100012", "addr": "0x00000000",
                  "failAddr": "0x40100040", "trace": ["0x40100090"]},
}
FUNC, DATA = 2, 1
CODE, DEBUG = 1, 2          # sections of tiny_elf()
SYMBOLS = {
    "first": (0x40, CODE, 0x40100000, FUNC),
    "second": (0x20, CODE, 0x40100040, FUNC),
    ".L1": (0, CODE, 0x40100010, 0),
    "table": (0x80, CODE, 0x40100008, DATA),
    "elsewhere": (8, DEBUG, 0x40100010, FUNC),
    "chip_rom": (0, cw.SHN_ABS, 0x40000F00, 0),
}


class CrashWhereTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)
        (self.folder / "firmware.elf").write_bytes(tiny_elf(16, SYMBOLS))
        (self.folder / "firmware.bin").write_bytes(b"x" + BUILD.encode())

    def find(self, status, address=None):
        """Run the tool on `status` with the build of setUp()."""
        path = self.folder / "status.json"
        path.write_text(json.dumps(status), encoding="utf-8")
        return cw.find(Namespace(status=path, built=self.folder,
                                 address=address))

    def refused(self, words, **changes):
        """The status with `changes` is refused with `words`."""
        with self.assertRaisesRegex(cw.CrashError, words):
            self.find({**STATUS, **changes})

    def test_names_of_a_crash(self):
        """Each code address gets its function; a call may end a function."""
        self.assertEqual(self.find(STATUS).splitlines(), [
            "epc      0x40100012  first +0x12",
            "failAddr 0x40100040  first +0x40",
            "trace    0x40100090  unknown, after second",
        ])

    def test_only_functions_are_used(self):
        """Marks, data and other sections give no names; the chip does."""
        names = [s.name for s in cw.read_symbols(self.folder / "firmware.elf")]
        self.assertEqual(names, ["chip_rom", "first", "second"])

    def test_given_addresses(self):
        """--address needs no crash in the status."""
        status = {k: v for k, v in STATUS.items() if k != "lastCrash"}
        text = self.find(status, [0x40000F10, 0x40002000, 0x10])
        self.assertIn("0x40000f10  chip_rom +0x10\n", text)
        self.assertIn("0x40002000  unknown, after chip_rom\n", text)
        self.assertIn("0x00000010  unknown\n", text)

    def test_refused_statuses(self):
        """A status that cannot give the right names is refused."""
        self.refused("no crash", lastCrash=None)
        self.refused("no address", lastCrash={"fw": "0.6.2"})
        self.refused("from version 0.6.1",
                     lastCrash={**STATUS["lastCrash"], "fw": "0.6.1"})
        self.refused("not exactly one commit", build=BUILD + "-dirty")
        self.refused("no published build", variant="esp8266-mine")
        self.refused("is not made from", build="cd" * 32)
        with self.assertRaisesRegex(cw.CrashError, "has no build"):
            self.find({"version": "0.6.2", "variant": "esp8266"})

    def test_published_build_must_be_the_same(self):
        """Another file than the published one of that name is refused."""
        app = tuple(STATUS[k] for k in ("version", "variant"))
        with mock.patch.object(cw, "known_apps", lambda: {"0" * 64: app}):
            self.refused("differs from the published file")
        same = cw.sha256_of(self.folder / "firmware.bin")
        with mock.patch.object(cw, "known_apps", lambda: {same: app}):
            self.assertIn("first", self.find(STATUS))

    def test_every_build_has_an_environment(self):
        """Every build offered as an update can be made again."""
        ini = (ROOT / "platformio.ini").read_text(encoding="utf-8")
        builds = {board + kind for board in build_names.SLOT_BYTES
                  for kind in build_names.KINDS} - set(RETIRED_BUILDS)
        for build in builds:
            self.assertIn(f"[env:{cw.environment_of(build)}]", ini)


if __name__ == "__main__":
    unittest.main()
