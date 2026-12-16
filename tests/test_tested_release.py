#!/usr/bin/env python3
"""Check the record of the panel test and the check of published files.

Light part of audit A05: the release must hold the files that were tested
on a real panel, and the published files must be those same bytes.

* tools/record_tested.py records a file only when its bytes are a file of
  SHA256SUMS;
* check_tested() in tools/check_release_dir.py refuses, from 0.6.1 on, a
  release without TESTED.json or with a record whose SHA-256 differs;
* tools/check_published_release.py refuses downloaded release files that
  are missing, extra or changed.

Made-up files in a temporary folder; nothing in firmware/ is touched.
Run from any folder:

    python3 tests/test_tested_release.py

Needs: Python 3.8+ and loguru (pip install loguru).
"""
import hashlib
import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from check_published_release import check_published  # noqa: E402
from check_release_dir import (  # noqa: E402
    ReleaseError,
    check_tested,
    logger,
    read_sums,
)

VERSION = "0.6.1"
FILES = ("usp-mini-0.6.1.bin", "usp-mini-0.6.1-shelly.bin")
logger.remove()   # the cases need no log lines


def make_release(root):
    """Write a made-up release folder root/0.6.1 with two files.

    Each file holds only its own name. Returns the folder.
    """
    folder = root / VERSION
    folder.mkdir()
    lines = ""
    for name in FILES:
        (folder / name).write_text(name)
        lines += f"{hashlib.sha256(name.encode()).hexdigest()}  {name}\n"
    (folder / "SHA256SUMS").write_text(lines)
    return folder


def record(root, tested_file, *extra):
    """Run tools/record_tested.py; return its exit code."""
    command = [sys.executable, str(ROOT / "tools" / "record_tested.py"),
               VERSION, str(tested_file), "--panel", "SmallTV Ultra",
               "--root", str(root), *extra]
    return subprocess.run(command, capture_output=True).returncode


class RecordTestedTests(unittest.TestCase):
    """tools/record_tested.py and check_tested() together."""

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.folder = make_release(self.root)
        self.sums = read_sums(self.folder / "SHA256SUMS")

    def records(self):
        """The records now in TESTED.json."""
        text = (self.folder / "TESTED.json").read_text()
        return json.loads(text)["tested"]

    def test_recorded_file_passes_the_release_check(self):
        # The tested copy lies elsewhere (dist/); it is found by its bytes
        copy = self.root / "flashed.bin"
        shutil.copy(self.folder / FILES[1], copy)
        self.assertEqual(record(self.root, copy, "--date", "2026-12-17",
                                "--note", "31 minutes"), 0)
        self.assertEqual(self.records()[0]["file"], FILES[1])
        self.assertEqual(self.records()[0]["date"], "2026-12-17")
        check_tested(self.folder, VERSION, self.sums)

    def test_second_test_is_added(self):
        for name in FILES:
            self.assertEqual(record(self.root, self.folder / name), 0)
        self.assertEqual([e["file"] for e in self.records()], list(FILES))

    def test_rebuilt_file_is_refused(self):
        rebuilt = self.root / FILES[0]
        rebuilt.write_text("other bytes, same name")
        self.assertEqual(record(self.root, rebuilt), 1)
        self.assertFalse((self.folder / "TESTED.json").exists())

    def test_bad_date_is_refused(self):
        self.assertEqual(
            record(self.root, self.folder / FILES[0], "--date", "17.12"), 1)

    def test_release_without_record_is_refused(self):
        with self.assertRaises(ReleaseError):
            check_tested(self.folder, VERSION, self.sums)

    def test_older_release_needs_no_record(self):
        check_tested(self.folder, "0.6.0", self.sums)

    def test_empty_record_is_refused(self):
        (self.folder / "TESTED.json").write_text('{"tested": []}')
        with self.assertRaises(ReleaseError):
            check_tested(self.folder, VERSION, self.sums)

    def test_file_changed_after_the_test_is_refused(self):
        self.assertEqual(record(self.root, self.folder / FILES[0]), 0)
        changed = dict(self.sums, **{FILES[0]: "0" * 64})
        with self.assertRaises(ReleaseError):
            check_tested(self.folder, VERSION, changed)

    def test_record_without_panel_is_refused(self):
        self.assertEqual(record(self.root, self.folder / FILES[0]), 0)
        records = self.records()
        del records[0]["panel"]
        (self.folder / "TESTED.json").write_text(
            json.dumps({"tested": records}))
        with self.assertRaises(ReleaseError):
            check_tested(self.folder, VERSION, self.sums)


class PublishedFilesTests(unittest.TestCase):
    """tools/check_published_release.py on a downloaded copy."""

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        self.folder = make_release(root)
        # The downloaded release: every .bin file and SHA256SUMS
        self.published = root / "published"
        shutil.copytree(self.folder, self.published)

    def test_same_files_pass(self):
        check_published(self.folder, self.published)

    def test_changed_file_is_refused(self):
        (self.published / FILES[0]).write_text("changed")
        with self.assertRaises(ReleaseError):
            check_published(self.folder, self.published)

    def test_missing_file_is_refused(self):
        (self.published / FILES[1]).unlink()
        with self.assertRaises(ReleaseError):
            check_published(self.folder, self.published)

    def test_extra_file_is_refused(self):
        (self.published / "extra.bin").write_text("extra")
        with self.assertRaises(ReleaseError):
            check_published(self.folder, self.published)

    def test_changed_sums_file_is_refused(self):
        sums = self.published / "SHA256SUMS"
        sums.write_text(sums.read_text() + "\n")
        with self.assertRaises(ReleaseError):
            check_published(self.folder, self.published)


if __name__ == "__main__":
    unittest.main(verbosity=2)
