#!/usr/bin/env python3
"""Try tools/make_history_lists.py on a copy of the released files.

Each case copies the folders the lists need into a temporary folder,
changes one thing and expects the tool to refuse it. The last case checks
the real lists in firmware/. Run from the repository folder:

    python3 tests/test_history_lists.py

Needs: Python 3.8+ and loguru (pip install loguru).
"""
import json
import shutil
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parent.parent
FIRMWARE = ROOT / "firmware"
sys.path.insert(0, str(ROOT / "tools"))
from check_release_dir import ReleaseError, sha256_of  # noqa: E402
import make_history_lists as tool  # noqa: E402

# Two real releases: the newer one is the current release of the copy.
OLD, NEW = "0.6.0", "0.6.2"


class HistoryListTests(unittest.TestCase):
    """The lists hold only checked files of the chosen releases."""

    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.root = Path(self._tmp.name)
        for version in (OLD, NEW):
            shutil.copytree(FIRMWARE / version, self.root / version)
        for name in ("latest.json", "latest-nmtv.json"):
            (self.root / name).write_text(json.dumps({"version": NEW}))
        chosen = mock.patch.object(tool, "EARLIER", {"sdc2": (OLD,)})
        chosen.start()
        self.addCleanup(chosen.stop)

    def replace_file(self, version, name, source):
        """Put `source` in place of a file and correct SHA256SUMS for it."""
        folder = self.root / version
        before = sha256_of(folder / name)
        shutil.copyfile(source, folder / name)
        sums = folder / "SHA256SUMS"
        sums.write_text(
            sums.read_text().replace(before, sha256_of(folder / name))
        )

    def test_current_and_chosen_releases_newest_first(self):
        paths = tool.write_lists(self.root)
        self.assertEqual([p.name for p in paths], ["history-sdc2.json"])
        releases = json.loads(paths[0].read_text())["versions"]
        self.assertEqual([r["version"] for r in releases], [NEW, OLD])
        for release in releases:
            self.assertEqual(
                set(release["files"]), {"sdc2-noshelly", "sdc2", "sdc2-nopower"}
            )
            for entry in release["files"].values():
                path = self.root / release["version"] / entry["name"]
                self.assertEqual(entry["size"], path.stat().st_size)
                self.assertEqual(entry["sha256"], sha256_of(path))
        self.assertEqual(tool.out_of_date(self.root), [])

    def test_current_release_is_listed_once(self):
        with mock.patch.object(tool, "EARLIER", {"sdc2": (NEW,)}):
            releases = json.loads(tool.list_text(self.root, "sdc2"))["versions"]
        self.assertEqual([r["version"] for r in releases], [NEW])

    def test_build_that_is_no_longer_made_is_left_out(self):
        with mock.patch.object(tool, "EARLIER", {"nmtv": ()}):
            releases = json.loads(tool.list_text(self.root, "nmtv"))["versions"]
        self.assertEqual(
            set(releases[0]["files"]), {"nmtv-noshelly", "nmtv-nopower"}
        )

    def test_changed_or_missing_file_is_refused(self):
        path = self.root / OLD / f"usp-mini-{OLD}-sdc2.bin"
        path.write_bytes(path.read_bytes() + b"x")
        with self.assertRaisesRegex(ReleaseError, "SHA-256"):
            tool.outputs(self.root)
        path.unlink()
        with self.assertRaises(OSError):
            tool.outputs(self.root)

    def test_file_of_another_board_or_build_is_refused(self):
        name = f"usp-mini-{OLD}-sdc2.bin"
        for other in (f"usp-mini-{OLD}-c2.bin", f"usp-mini-{OLD}-sdc2-shelly.bin"):
            self.replace_file(OLD, name, FIRMWARE / OLD / other)
            with self.assertRaisesRegex(ReleaseError, name):
                tool.outputs(self.root)

    def test_file_without_room_is_refused(self):
        size = (self.root / NEW / f"usp-mini-{NEW}-sdc2-shelly.bin").stat().st_size
        slot = {"sdc2": size + tool.ESP32_RESERVE - 1}
        with mock.patch.object(tool, "SLOT_BYTES", slot):
            with self.assertRaisesRegex(ReleaseError, "more than"):
                tool.outputs(self.root)

    def test_too_long_list_is_refused(self):
        with mock.patch.object(tool, "HISTORY_LIMIT", 100):
            with self.assertRaisesRegex(ReleaseError, "longer than"):
                tool.outputs(self.root)

    def test_page_reads_lists_of_the_same_length(self):
        page = (ROOT / "src" / "webui.html").read_text(encoding="utf-8")
        self.assertIn(f"var HISTORY_MAX={tool.HISTORY_LIMIT};", page)

    def test_old_and_foreign_lists_are_found(self):
        path = tool.write_lists(self.root)[0]
        path.write_text(path.read_text() + "\n")
        foreign = self.root / "history-pro.json"
        foreign.write_text("{}")
        self.assertEqual(tool.out_of_date(self.root), [path, foreign])


class PublishedListTests(unittest.TestCase):
    """The lists that panels read now."""

    def test_published_lists(self):
        self.assertEqual(tool.out_of_date(FIRMWARE), [])


if __name__ == "__main__":
    unittest.main()
