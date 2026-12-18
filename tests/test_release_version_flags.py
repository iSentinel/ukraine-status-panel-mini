#!/usr/bin/env python3
"""Check that the release script refuses a version given in build flags.

tools/build_release_set.py takes the version for the file names and the
update lists from src/config.h. A build flag such as
-D FW_VERSION_SUFFIX=\\"-test\\" would change the version inside the image
only, so the panel would report a version that differs from its update
list (issue #105). The script must stop:
1. when PLATFORMIO_BUILD_FLAGS or PLATFORMIO_BUILD_SRC_FLAGS sets
   FW_VERSION or FW_VERSION_SUFFIX, written as "-D NAME" or "-DNAME";
2. when a release environment of platformio.ini sets one of them, also
   through "extends" or build_src_flags;
3. when one of these variables cannot be read (an unclosed quote).
Other flags, a name that only starts the same way and the real
platformio.ini do not stop it.

Run: python3 tests/test_release_version_flags.py (no device, no network,
no build).
Needs: loguru (pip install loguru).
"""
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import build_release_set as release  # noqa: E402
import page_builds  # noqa: E402

# A made-up platformio.ini: one clean environment, one that sets the
# suffix itself, one that gets it through "extends" and one through
# build_src_flags.
INI = """
[env:clean]
build_flags = -D USP_BOARD_C2 -D FW_VERSIONS=1
[env:own]
build_flags = -D FW_VERSION_SUFFIX=\\"-test\\"
[env:child]
extends = env:own
[env:src]
build_flags = -D USP_BOARD_C2
build_src_flags = -DFW_VERSION=\\"9.9.9\\"
"""


def stops(environ, envs=(), ini=None):
    """True when refuse_version_flags() stops the script (sys.exit)."""
    try:
        release.refuse_version_flags(environ, envs, ini or {})
    except SystemExit:
        return True
    return False


class VersionFlagTests(unittest.TestCase):
    """refuse_version_flags() in tools/build_release_set.py."""

    def test_environment_flags(self):
        for name in release.FLAG_VARIABLES:
            for text, refused in (
                    ("", False),
                    ("-D USP_MINI_FUEL=0", False),
                    ("-D FW_VERSIONS=1", False),   # only starts the same
                    ('-D FW_VERSION_SUFFIX=\\"-test\\"', True),
                    ('-DFW_VERSION_SUFFIX=\\"-test\\"', True),
                    ('-D X=1 -D FW_VERSION=\\"9.9.9\\"', True),
                    ('-D FW_VERSION_SUFFIX="-test', True)):   # unclosed
                with self.subTest(name=name, text=text):
                    self.assertIs(stops({name: text}), refused)

    def test_platformio_environments(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "platformio.ini"
            path.write_text(INI, encoding="utf-8")
            ini = page_builds.read_ini(path)
        self.assertFalse(stops({}, ["clean"], ini))
        for env in ("own", "child", "src"):
            with self.subTest(env=env):
                self.assertTrue(stops({}, ["clean", env], ini))

    def test_real_release_set_passes(self):
        envs = release.release_envs()
        self.assertIn(release.LOADER_ENV, envs)
        self.assertIn("usp_mini_release", envs)
        self.assertFalse(stops({}, envs, page_builds.read_ini()))


if __name__ == "__main__":
    unittest.main()
