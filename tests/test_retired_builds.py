#!/usr/bin/env python3
"""Check the build that is no longer made (RETIRED_BUILDS).

Since 0.6.1 the NM-TV-154 has no Shelly build: the program slot had no
room left (project rule that Shelly is dropped first). It is not in the
update lists: a panel of the former Shelly build is offered nothing and
moves to the main build once by hand. The SDC2 and C2 have their Shelly
build under the old name, so their panels of 0.6.0 find the update.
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
        """Exactly the Shelly build of NM-TV-154 is retired."""
        self.assertEqual(set(RETIRED_BUILDS), {"nmtv"})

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
            set(board_images("nmtv")),
            {"usp_mini_nmtv_noshelly", "usp_mini_nmtv_nopower"},
        )
        # The other boards have all three builds.
        for board in ("sdc2", "c2", "pro"):
            self.assertEqual(
                set(board_images(board)),
                {f"usp_mini_{board}{kind}" for kind in ("", "_noshelly", "_nopower")},
            )

    def test_release_files(self):
        """Step 3: no -shelly file for NM-TV-154 from 0.6.1 on; the
        older release and the other boards keep theirs."""
        new = release_files(NEW)
        old = release_files(OLD)
        for board in RETIRED_BUILDS:
            self.assertNotIn(f"usp-mini-{NEW}-{board}-shelly.bin", new)
            self.assertIn(f"usp-mini-{NEW}-{board}.bin", new)
            self.assertIn(f"usp-mini-{OLD}-{board}-shelly.bin", old)
        for board in ("sdc2", "c2", "pro"):
            self.assertIn(f"usp-mini-{NEW}-{board}-shelly.bin", new)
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
            self.assertEqual(sdc2["sdc2"]["name"], f"usp-mini-{NEW}-sdc2-shelly.bin")
            self.assertIn("sdc2-noshelly", sdc2)
            self.assertEqual(c2["c2"]["name"], f"usp-mini-{NEW}-c2-shelly.bin")
            self.assertIn("c2-noshelly", c2)
            nmtv = json.loads((out / "latest-nmtv.json").read_text())["files"]
            self.assertNotIn("nmtv", nmtv)
            self.assertIn("nmtv-noshelly", nmtv)


if __name__ == "__main__":
    unittest.main(verbosity=2)
