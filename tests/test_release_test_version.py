#!/usr/bin/env python3
"""Check tools/build_release_set.py on a test version such as 0.6.1-dev2.

A test version is a release number with "-devN" after it. Issue #54: the
script stopped on such a version after writing only part of the update
lists. Issue #68 asked for two more checks, done here:

1. the version read from src/config.h must be "X.Y.Z" or "X.Y.Z-devN",
   and FW_VERSION and FW_VERSION_SUFFIX must each be one plain string;
   anything else stops the script before it builds or writes anything;
2. the whole path of the lists works on a test version: write_lists
   writes the same lists as for the release, each with the test version
   and the right file names, sizes and SHA-256; the boards not tested on
   hardware get a warning; tools/make_beta_lists.py cuts these lists into
   test lists, and its own check passes on them.

Run: python3 tests/test_release_test_version.py (no device, no network,
no build).
Needs: loguru (pip install loguru).
"""
import hashlib
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import build_release_set  # noqa: E402
import make_beta_lists  # noqa: E402
from check_release_dir import held_lists, lists_for, logger  # noqa: E402

# The test version used here and the release it leads to.
TEST_VERSION = "0.6.1-dev2"
RELEASE = "0.6.1"


def write_images(version, out):
    """Write one small made-up image for every build of `version`.

    The file holds only the build name: the lists carry names, sizes and
    SHA-256 values, not what is inside the files.

    Args:
        version: the firmware version, for example "0.6.1-dev2".
        out: the folder for the images.

    Returns:
        dict: build name ("variant") -> image file, as write_lists takes.
    """
    images = {}
    for builds in lists_for(version).values():
        for build, suffix in builds.items():
            path = out / f"usp-mini-{version}{suffix}.bin"
            path.write_bytes(build.encode())
            images[build] = path
    return images


def config_text(suffix):
    """Return a small src/config.h with FW_VERSION 0.6.1 and `suffix`."""
    return (
        f'#define FW_VERSION  "{RELEASE}"\n'
        f'#define FW_VERSION_SUFFIX "{suffix}"\n'
    )


# Made-up src/config.h texts whose version cannot be read for sure.
UNCLEAR_CONFIGS = {
    # The suffix is another macro ("-rc1"): not a plain string.
    "macro suffix": f'#define TEST_SUFFIX "-rc1"\n'
                    f'#define FW_VERSION "{RELEASE}"\n'
                    "#define FW_VERSION_SUFFIX TEST_SUFFIX\n",
    # Two strings joined by C++: the panel reports 0.6.1-dev2-x.
    "two strings": f'#define FW_VERSION "{RELEASE}"\n'
                   '#define FW_VERSION_SUFFIX "-dev2" "-x"\n',
    "defined twice": config_text("-dev2") + '#define FW_VERSION_SUFFIX ""\n',
    "no release": '#define FW_VERSION_SUFFIX "-dev2"\n',
}


class FirmwareVersionTests(unittest.TestCase):
    """Step 1: only "X.Y.Z" or "X.Y.Z-devN" is taken from src/config.h."""

    def version_of(self, text):
        """Read the version from a made-up src/config.h with `text`."""
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "src").mkdir()
            (root / "src" / "config.h").write_text(text)
            with patch.object(build_release_set, "ROOT", root):
                return build_release_set.firmware_version()

    def test_release_and_test_version_are_taken(self):
        self.assertEqual(self.version_of(config_text("")), RELEASE)
        self.assertEqual(self.version_of(config_text("-dev2")), TEST_VERSION)
        self.assertEqual(self.version_of(config_text("-dev14")),
                         "0.6.1-dev14")

    def test_comments_are_ignored(self):
        text = (
            '#define FW_VERSION  "0.6.1"  // the release number\n'
            '// #define FW_VERSION_SUFFIX "-rc1"\n'
            '/* #define FW_VERSION_SUFFIX "-rc2" */\n'
            "#ifndef FW_VERSION_SUFFIX\n"
            '#define FW_VERSION_SUFFIX "-dev2"  // test channel\n'
            "#endif\n"
        )
        self.assertEqual(self.version_of(text), TEST_VERSION)

    def test_other_labels_stop_the_script(self):
        for suffix in ("-rc1", "-dev", "-dev2-pr19", "-DEV2", "dev2", "-"):
            with self.subTest(suffix=suffix):
                with self.assertRaises(SystemExit):
                    self.version_of(config_text(suffix))

    def test_unclear_definitions_stop_the_script(self):
        for name, text in UNCLEAR_CONFIGS.items():
            with self.subTest(case=name):
                with self.assertRaises(SystemExit):
                    self.version_of(text)


class TestVersionListTests(unittest.TestCase):
    """Step 2: the update lists of a test version, from start to end."""

    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        # The set folder is named by its version, as tools/make_beta_lists.py
        # expects the files of a test list in <root>/<version>/.
        self.folder = self.root / TEST_VERSION
        self.folder.mkdir()
        self.images = write_images(TEST_VERSION, self.folder)
        self.warnings = []
        sink = logger.add(self.warnings.append, level="WARNING")
        self.addCleanup(logger.remove, sink)
        build_release_set.write_lists(TEST_VERSION, self.images, self.folder)

    def tearDown(self):
        self._tmp.cleanup()

    def written(self):
        """Return list file name -> its content, for every written list."""
        return {
            path.name: json.loads(path.read_text(encoding="utf-8"))
            for path in self.folder.glob("latest*.json")
        }

    def test_same_lists_as_the_release(self):
        lists = self.written()
        self.assertEqual(set(lists), set(lists_for(RELEASE)))
        for name, listing in lists.items():
            with self.subTest(list=name):
                self.assertEqual(listing["version"], TEST_VERSION)
                self.assertEqual(set(listing["files"]),
                                 set(lists_for(RELEASE)[name]))

    def test_entries_match_the_files(self):
        for name, listing in self.written().items():
            for build, entry in listing["files"].items():
                with self.subTest(list=name, build=build):
                    path = self.folder / entry["name"]
                    data = path.read_bytes()
                    self.assertTrue(
                        entry["name"].startswith(f"usp-mini-{TEST_VERSION}"))
                    self.assertEqual(entry["size"], len(data))
                    self.assertEqual(entry["sha256"],
                                     hashlib.sha256(data).hexdigest())

    def test_held_lists_get_a_warning(self):
        held = held_lists(TEST_VERSION)
        self.assertTrue(held, "0.6.1 holds the boards not tested on hardware")
        text = "\n".join(str(message) for message in self.warnings)
        for name in held:
            self.assertIn(f"{name}: board not tested on hardware", text)

    def test_test_lists_are_made_and_checked(self):
        sources = sorted(self.folder.glob("latest*.json"))
        written = make_beta_lists.write_lists(sources, None, self.root)
        self.assertTrue(written)
        self.assertEqual(make_beta_lists.check_lists(self.root), len(written))


if __name__ == "__main__":
    unittest.main(verbosity=2)
