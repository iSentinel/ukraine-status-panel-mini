#!/usr/bin/env python3
"""Check the SDC2 and C2 builds that are no longer made (RETIRED_BUILDS).

Since 0.6.1 the SDC2 and C2 have no Shelly build: the program slot had no
room left (owner's choice of 17.12.2026, Shelly is dropped first). Panels
that run the former Shelly build accept only a file with that build's own
name (src/MiniUpdateCheck.h). So a release keeps the file name, as an
exact copy of the main build, and the update lists keep the entry. This
test checks that:

1. platformio.ini has no build for a retired name, but has the build that
   replaces it;
2. tools/build_release_set.py builds only the builds still made and adds
   the copy under the old name;
3. the update lists and the panel's own table keep the old name and file
   name, so released panels still find their update;
4. the release image check takes the old build or the copy in that file,
   and refuses another build there.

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
from build_release_set import (  # noqa: E402
    board_images,
    copy_retired,
    write_lists,
)
from check_release_dir import (  # noqa: E402
    RETIRED_BUILDS,
    board_builds,
    release_lists,
)
from verify_release_images import check_build  # noqa: E402

# A released version that still has the real C2 Shelly build.
OLD_RELEASE = ROOT / "firmware" / "0.6.0"


def env_names():
    """Return the names of all PlatformIO environments in platformio.ini."""
    ini = configparser.ConfigParser(interpolation=None, strict=False)
    ini.read(ROOT / "platformio.ini", encoding="utf-8")
    return {name[4:] for name in ini.sections() if name.startswith("env:")}


def env_of(build):
    """Return the environment of a build, e.g. c2-noshelly -> usp_mini_c2_noshelly."""
    return "usp_mini_" + build.replace("-", "_")


class RetiredBuildTests(unittest.TestCase):
    def test_retired_builds(self):
        """Exactly the Shelly builds of SDC2 and C2 are retired."""
        self.assertEqual(
            RETIRED_BUILDS, {"sdc2": "sdc2-noshelly", "c2": "c2-noshelly"}
        )

    def test_platformio_envs(self):
        """Step 1: no environment for a retired build, one for its
        replacement."""
        names = env_names()
        for old, new in RETIRED_BUILDS.items():
            self.assertNotIn(env_of(old), names)
            self.assertIn(env_of(new), names)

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
        # The other boards keep all three builds.
        self.assertEqual(len(board_images("nmtv")), 3)
        self.assertEqual(len(board_images("pro")), 3)

    def test_copy_retired(self):
        """Step 2: the old file name gets an exact copy of the main build."""
        with tempfile.TemporaryDirectory() as temp:
            out = Path(temp)
            main = out / "usp-mini-0.6.1-c2.bin"
            main.write_bytes(b"main build of c2")
            images = {"c2-noshelly": main}
            copy_retired("c2", "0.6.1", images, out)
            self.assertEqual(images["c2"].name, "usp-mini-0.6.1-c2-shelly.bin")
            self.assertEqual(images["c2"].read_bytes(), main.read_bytes())
            # A board without retired builds gets nothing added.
            before = dict(images)
            copy_retired("pro", "0.6.1", images, out)
            self.assertEqual(images, before)

    def test_lists_keep_old_names(self):
        """Step 3: the lists still name the old build and its file."""
        lists = release_lists()
        self.assertEqual(lists["latest.json"]["sdc2"], "-sdc2-shelly")
        self.assertEqual(lists["latest-c2.json"]["c2"], "-c2-shelly")

    def test_panel_table_keeps_old_names(self):
        """Step 3: the panel's table (src/MiniUpdateCheck.h) has the same
        file name for the old build, so the lists stay valid for it."""
        text = (ROOT / "src" / "MiniUpdateCheck.h").read_text(encoding="utf-8")
        for old in RETIRED_BUILDS:
            suffix = board_builds(old)[old]
            row = r'\{"%s", "%s",' % (old, suffix)
            self.assertRegex(text, row)

    def test_written_lists(self):
        """Step 3: in the written lists the old build gets the copy, with
        the same SHA-256 as the main build."""
        with tempfile.TemporaryDirectory() as temp:
            out = Path(temp)
            images = {}
            for builds in release_lists().values():
                for build, suffix in builds.items():
                    path = out / f"usp-mini-0.6.1{suffix}.bin"
                    path.write_bytes(build.encode())
                    images[build] = path
            for board in ("sdc2", "c2"):
                copy_retired(board, "0.6.1", images, out)
            write_lists("0.6.1", images, out)
            for name, board in (("latest.json", "sdc2"),
                                ("latest-c2.json", "c2")):
                files = json.loads((out / name).read_text())["files"]
                self.assertEqual(
                    files[board]["name"], f"usp-mini-0.6.1-{board}-shelly.bin"
                )
                self.assertEqual(
                    files[board]["sha256"],
                    files[f"{board}-noshelly"]["sha256"],
                )

    def test_image_check(self):
        """Step 4: the old build or its replacement passes in the file of a
        retired build; another build there is refused."""
        old = (OLD_RELEASE / "usp-mini-0.6.0-c2-shelly.bin").read_bytes()
        main = (OLD_RELEASE / "usp-mini-0.6.0-c2.bin").read_bytes()
        nopower = (OLD_RELEASE / "usp-mini-0.6.0-c2-nopower.bin").read_bytes()
        self.assertEqual(check_build(old, "c2")["status"], "PASS")
        self.assertEqual(check_build(main, "c2")["status"], "PASS")
        with self.assertRaises(ValueError):
            check_build(nopower, "c2")
        # A build that is still made takes only its own image.
        with self.assertRaises(ValueError):
            check_build(main, "c2-nopower")


if __name__ == "__main__":
    unittest.main(verbosity=2)
