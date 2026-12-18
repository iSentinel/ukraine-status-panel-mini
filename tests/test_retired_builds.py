#!/usr/bin/env python3
"""Check the SDC2 and C2 builds that are no longer made (RETIRED_BUILDS).

Since 0.6.1 the SDC2, C2 and NM-TV-154 have no Shelly build: the program
slot had no room left (owner's choice of 17.12.2026 for SDC2 and C2, the
project rule that Shelly is dropped first for NM-TV-154). The
owner chose to take them out of the update lists: a panel of the former
Shelly build is offered nothing and moves to the main build once by hand.
This test checks that:

1. platformio.ini has no build for a retired name, but has the main
   build of that board;
2. tools/build_release_set.py builds only the builds still made;
3. from 0.6.1 on a release has no file and no list entry for them, while
   the older releases (0.6.0) keep theirs;
4. the written lists have no entry for them. A panel of a retired build
   reads such a list as valid with nothing to offer: that side is covered
   by tests/test_update_check.cpp ("no file for this build: nothing").

Run: python3 tests/test_retired_builds.py (no device, no network).
Needs: loguru (pip install loguru).
"""
import configparser
import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from build_release_set import board_images, write_lists  # noqa: E402
from check_release_dir import (  # noqa: E402
    RETIRED_BUILDS,
    lists_for,
    release_files,
)
from test_release_test_version import write_images  # noqa: E402

# The first release without the retired builds, and the one before it.
NEW = "0.6.1"
OLD = "0.6.0"


def env_names():
    """Return the names of all PlatformIO environments in platformio.ini."""
    ini = configparser.ConfigParser(interpolation=None, strict=False)
    ini.read(ROOT / "platformio.ini", encoding="utf-8")
    return {name[4:] for name in ini.sections() if name.startswith("env:")}


class RetiredBuildTests(unittest.TestCase):
    def test_retired_builds(self):
        """Exactly the Shelly builds of SDC2, C2 and NM-TV-154 are retired."""
        self.assertEqual(set(RETIRED_BUILDS), {"sdc2", "c2", "nmtv"})

    def test_platformio_envs(self):
        """Step 1: no environment for a retired build, one for the main
        build of its board."""
        names = env_names()
        for board in RETIRED_BUILDS:
            self.assertNotIn(f"usp_mini_{board}", names)
            self.assertIn(f"usp_mini_{board}_noshelly", names)

    def test_board_images(self):
        """Step 2: only the builds still made are built."""
        self.assertEqual(
            set(board_images("sdc2")),
            {"usp_mini_sdc2_noshelly", "usp_mini_sdc2_nopower"},
        )
        self.assertEqual(
            set(board_images("c2")),
            {"usp_mini_c2_noshelly", "usp_mini_c2_nopower"},
        )
        self.assertEqual(
            set(board_images("nmtv")),
            {"usp_mini_nmtv_noshelly", "usp_mini_nmtv_nopower"},
        )
        # The Pro keeps all three builds.
        self.assertEqual(len(board_images("pro")), 3)

    def test_release_files(self):
        """Step 3: no -shelly file for SDC2 and C2 from 0.6.1 on; the
        older release and the other boards keep theirs."""
        new = release_files(NEW)
        old = release_files(OLD)
        for board in RETIRED_BUILDS:
            self.assertNotIn(f"usp-mini-{NEW}-{board}-shelly.bin", new)
            self.assertIn(f"usp-mini-{NEW}-{board}.bin", new)
            self.assertIn(f"usp-mini-{OLD}-{board}-shelly.bin", old)
        self.assertIn(f"usp-mini-{NEW}-pro-shelly.bin", new)
        self.assertIn(f"usp-mini-{NEW}-shelly.bin", new)

    def test_test_version(self):
        """Step 3: a test version of 0.6.1 follows 0.6.1."""
        self.assertEqual(lists_for("0.6.1-dev3"), lists_for(NEW))

    def test_written_lists(self):
        """Step 4: the written lists have no entry for a retired build."""
        with tempfile.TemporaryDirectory() as temp:
            out = Path(temp)
            write_lists(NEW, write_images(NEW, out), out)
            sdc2 = json.loads((out / "latest.json").read_text())["files"]
            c2 = json.loads((out / "latest-c2.json").read_text())["files"]
            self.assertNotIn("sdc2", sdc2)
            self.assertIn("sdc2-noshelly", sdc2)
            self.assertNotIn("c2", c2)
            self.assertIn("c2-noshelly", c2)
            nmtv = json.loads((out / "latest-nmtv.json").read_text())["files"]
            self.assertNotIn("nmtv", nmtv)
            self.assertIn("nmtv-noshelly", nmtv)


if __name__ == "__main__":
    unittest.main(verbosity=2)
