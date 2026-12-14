#!/usr/bin/env python3
"""Try tools/make_beta_lists.py on a made-up set and on the repository.

Each case writes the test lists (beta-<board>.json) of a made-up set into
a temporary folder and checks them, then breaks one thing and expects the
check to fail. The last case checks the real lists in firmware/. Run from
the repository folder:

    python3 tests/test_beta_lists.py

Needs: Python 3.8+ and loguru (pip install loguru).
"""
import hashlib
import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from check_release_dir import ReleaseError, release_lists  # noqa: E402
import make_beta_lists as tool  # noqa: E402

# A made-up test version with every board of 0.6.0.
VERSION = "0.6.1-dev3"
BOARDS = {"esp8266", "sdc2", "c2", "nmtv", "pro"}


def make_set(work, version=VERSION):
    """Write a made-up set into `work`; return the paths of its lists.

    The set has the lists of a real one (latest.json for the ESP8266 and
    SDC2, one list for each newer board), kept in <work>/set/. The files
    hold only their own name: the lists carry names, sizes and SHA-256
    values, not what is inside the files.
    """
    folder = work / version
    folder.mkdir()
    (work / "set").mkdir(exist_ok=True)
    sources = []
    for list_name, builds in release_lists().items():
        files = {}
        for build, suffix in builds.items():
            name = f"usp-mini-{version}{suffix}.bin"
            (folder / name).write_text(name)
            files[build] = {
                "name": name,
                "size": len(name),
                "sha256": hashlib.sha256(name.encode()).hexdigest(),
            }
        source = work / "set" / list_name
        source.write_text(json.dumps({"version": version, "files": files}))
        sources.append(source)
    return sources


class BetaListTests(unittest.TestCase):
    """The test lists are written per board and checked against files."""

    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.work = Path(self._tmp.name)
        self.sources = make_set(self.work)

    def tearDown(self):
        self._tmp.cleanup()

    def read(self, board):
        """Return the written test list of one board."""
        return json.loads((self.work / f"beta-{board}.json").read_text())

    def test_every_board_gets_its_builds(self):
        written = tool.write_lists(self.sources, None, self.work)
        self.assertEqual({p.name for p in written},
                         {f"beta-{board}.json" for board in BOARDS})
        for board in BOARDS:
            listing = self.read(board)
            self.assertEqual(listing["version"], VERSION)
            self.assertEqual({tool.board_of(b) for b in listing["files"]},
                             {board})
        # The former "full" build stays with the ESP8266 builds.
        self.assertEqual(len(self.read("esp8266")["files"]), 4)
        self.assertEqual(len(self.read("sdc2")["files"]), 3)
        self.assertEqual(tool.check_lists(self.work), len(BOARDS))

    def test_one_board_only(self):
        written = tool.write_lists(self.sources, ["sdc2"], self.work)
        self.assertEqual([p.name for p in written], ["beta-sdc2.json"])
        self.assertEqual(tool.check_lists(self.work), 1)
        with self.assertRaises(ReleaseError):
            tool.write_lists(self.sources, ["nosuchboard"], self.work)

    def test_board_in_two_lists_refused(self):
        twice = self.sources + [self.sources[0]]
        with self.assertRaises(ReleaseError):
            tool.write_lists(twice, None, self.work)

    def test_lists_fit_the_panel(self):
        # The longest version the panel keeps, with every board.
        longest = "999.999.999-dev12345"
        sources = make_set(self.work, longest)
        for path in tool.write_lists(sources, None, self.work):
            self.assertLessEqual(path.stat().st_size, tool.LIST_LIMIT)

    def test_bad_versions_refused(self):
        for version in ("0.6.1-Dev3", "0.6.1-", "0.6.1--x", "v0.6.1",
                        "0.6", "999.999.999-dev123456", None):
            with self.assertRaises(ReleaseError):
                tool.split_by_board({"version": version, "files": {"c2": {}}})
        with self.assertRaises(ReleaseError):
            tool.split_by_board({"version": VERSION, "files": {}})

    def test_changed_file_found(self):
        tool.write_lists(self.sources, ["c2"], self.work)
        image = self.work / VERSION / f"usp-mini-{VERSION}-c2.bin"
        image.write_text("x" * image.stat().st_size)   # same size, other sum
        with self.assertRaises(ReleaseError):
            tool.check_lists(self.work)
        image.unlink()
        with self.assertRaises(ReleaseError):
            tool.check_lists(self.work)

    def test_other_board_in_list_found(self):
        tool.write_lists(self.sources, ["c2", "pro"], self.work)
        mixed = self.read("c2")
        mixed["files"]["pro"] = self.read("pro")["files"]["pro"]
        (self.work / "beta-c2.json").write_text(tool.list_text(mixed))
        with self.assertRaises(ReleaseError):
            tool.check_lists(self.work)

    def test_hand_edited_list_found(self):
        tool.write_lists(self.sources, ["c2"], self.work)
        path = self.work / "beta-c2.json"
        path.write_text(json.dumps(self.read("c2")))   # other spacing
        with self.assertRaises(ReleaseError):
            tool.check_lists(self.work)

    def test_repository_lists(self):
        # Every list in firmware/ matches the files it names. That each
        # released board has one, not older than its release, is checked
        # by tests/test_update_check.cpp with the panel's own rules.
        self.assertGreater(tool.check_lists(ROOT / "firmware"), 0)


if __name__ == "__main__":
    unittest.main(verbosity=2)
