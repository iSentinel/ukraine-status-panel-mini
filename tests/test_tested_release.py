#!/usr/bin/env python3
"""Check the record of the panel test and the check of published files.

Light part of audit A05: the release must hold the files that were tested
on a real panel, and the published files must be those same bytes.

* tools/record_tested.py records only a panel image whose bytes are a
  file of SHA256SUMS, with its build and an explicit PASS or FAIL;
* check_tested() in tools/check_release_dir.py refuses, from 0.6.1 on, a
  release without TESTED.json, with a changed or failed file, or with a
  required board (ESP8266, SDC2) that has neither a passed test nor a
  stated reason;
* tools/check_published_release.py refuses downloaded release files that
  are missing, extra or changed, TESTED.json included.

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
ULTRA = "usp-mini-0.6.1-shelly.bin"
ULTRA_PLAIN = "usp-mini-0.6.1.bin"
SDC2 = "usp-mini-0.6.1-sdc2.bin"
LOADER = "usp-mini-loader-0.6.1.bin"
FILES = (ULTRA_PLAIN, ULTRA, SDC2, LOADER)
SKIP_SDC2 = {"board": "sdc2", "reason": "the test panel is offline"}
logger.remove()   # the cases need no log lines


def make_release(root):
    """Write a made-up release folder root/0.6.1 with a few files.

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


def record(root, tested_file, *extra, result="PASS"):
    """Run tools/record_tested.py; return its exit code."""
    command = [sys.executable, str(ROOT / "tools" / "record_tested.py"),
               VERSION, str(tested_file), "--panel", "SmallTV Ultra",
               "--result", result, "--root", str(root), *extra]
    return subprocess.run(command, capture_output=True).returncode


class RecordTestedTests(unittest.TestCase):
    """tools/record_tested.py and check_tested() together."""

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.folder = make_release(self.root)
        self.sums = read_sums(self.folder / "SHA256SUMS")

    def data(self):
        """The whole parsed TESTED.json."""
        return json.loads((self.folder / "TESTED.json").read_text())

    def write(self, data):
        """Replace TESTED.json with `data`."""
        (self.folder / "TESTED.json").write_text(json.dumps(data))

    def refused(self):
        """True when check_tested() refuses the release."""
        try:
            check_tested(self.folder, VERSION, self.sums)
        except ReleaseError:
            return True
        return False

    def record_both(self):
        """Record a passed test of the Ultra and of the SDC2 build."""
        self.assertEqual(record(self.root, self.folder / ULTRA), 0)
        self.assertEqual(record(self.root, self.folder / SDC2), 0)

    def test_both_boards_tested_pass(self):
        # The tested copy lies elsewhere (dist/); it is found by its bytes
        copy = self.root / "flashed.bin"
        shutil.copy(self.folder / ULTRA, copy)
        self.assertEqual(record(self.root, copy, "--date", "2026-12-17",
                                "--note", "31 minutes"), 0)
        self.assertEqual(record(self.root, self.folder / SDC2), 0)
        first = self.data()["tested"][0]
        self.assertEqual((first["file"], first["build"], first["result"]),
                         (ULTRA, "esp8266", "PASS"))
        self.assertFalse(self.refused())

    def test_sdc2_left_out_with_a_reason_passes(self):
        self.assertEqual(record(self.root, self.folder / ULTRA), 0)
        self.assertTrue(self.refused())   # SDC2: no test, no reason
        self.write(dict(self.data(), not_tested=[SKIP_SDC2]))
        self.assertFalse(self.refused())
        # A later record keeps the stated reason
        self.assertEqual(record(self.root, self.folder / ULTRA_PLAIN), 0)
        self.assertEqual(self.data()["not_tested"], [SKIP_SDC2])

    def test_board_both_tested_and_not_tested_is_refused(self):
        self.record_both()
        self.write(dict(self.data(), not_tested=[SKIP_SDC2]))
        self.assertTrue(self.refused())

    def test_reason_without_text_is_refused(self):
        self.assertEqual(record(self.root, self.folder / ULTRA), 0)
        self.write(dict(self.data(), not_tested=[{"board": "sdc2",
                                                  "reason": " "}]))
        self.assertTrue(self.refused())

    def test_ultra_cannot_be_left_out(self):
        # No hardware test at all: both boards waived, no record
        self.write({"tested": [], "not_tested": [
            SKIP_SDC2, {"board": "esp8266", "reason": "busy"}]})
        self.assertTrue(self.refused())
        self.write({"tested": [], "not_tested": [SKIP_SDC2]})
        self.assertTrue(self.refused())

    def test_board_left_out_twice_is_refused(self):
        self.assertEqual(record(self.root, self.folder / ULTRA), 0)
        other = {"board": "sdc2", "reason": "another reason"}
        self.write(dict(self.data(), not_tested=[SKIP_SDC2, other]))
        self.assertTrue(self.refused())

    def test_failed_test_is_refused(self):
        self.record_both()
        self.assertEqual(
            record(self.root, self.folder / ULTRA_PLAIN, result="FAIL"), 0)
        self.assertTrue(self.refused())

    def test_loader_cannot_be_recorded(self):
        self.assertEqual(record(self.root, self.folder / LOADER), 1)

    def test_loader_record_written_by_hand_is_refused(self):
        self.record_both()
        data = self.data()
        data["tested"][0].update(file=LOADER, sha256=self.sums[LOADER])
        self.write(data)
        self.assertTrue(self.refused())

    def test_wrong_build_is_refused(self):
        self.record_both()
        data = self.data()
        data["tested"][0]["build"] = "sdc2"
        self.write(data)
        self.assertTrue(self.refused())

    def test_rebuilt_file_is_refused(self):
        rebuilt = self.root / ULTRA
        rebuilt.write_text("other bytes, same name")
        self.assertEqual(record(self.root, rebuilt), 1)
        self.assertFalse((self.folder / "TESTED.json").exists())

    def test_bad_date_or_result_is_refused(self):
        self.assertEqual(
            record(self.root, self.folder / ULTRA, "--date", "17.12"), 1)
        self.assertNotEqual(
            record(self.root, self.folder / ULTRA, result="OK"), 0)
        self.assertFalse((self.folder / "TESTED.json").exists())

    def test_release_without_record_is_refused(self):
        self.assertTrue(self.refused())

    def test_older_release_needs_no_record(self):
        check_tested(self.folder, "0.6.0", self.sums)

    def test_file_changed_after_the_test_is_refused(self):
        self.record_both()
        self.sums[ULTRA] = "0" * 64
        self.assertTrue(self.refused())

    def test_record_without_panel_is_refused(self):
        self.record_both()
        data = self.data()
        del data["tested"][0]["panel"]
        self.write(data)
        self.assertTrue(self.refused())


class PublishedFilesTests(unittest.TestCase):
    """tools/check_published_release.py on a downloaded copy."""

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        self.folder = make_release(root)
        (self.folder / "TESTED.json").write_text('{"tested": []}')
        # The downloaded release: every .bin file, SHA256SUMS, TESTED.json
        self.published = root / "published"
        shutil.copytree(self.folder, self.published)

    def refused(self):
        """True when check_published() refuses the downloaded copy."""
        try:
            check_published(self.folder, self.published)
        except ReleaseError:
            return True
        return False

    def test_same_files_pass(self):
        self.assertFalse(self.refused())

    def test_changed_file_is_refused(self):
        (self.published / ULTRA).write_text("changed")
        self.assertTrue(self.refused())

    def test_missing_file_is_refused(self):
        (self.published / SDC2).unlink()
        self.assertTrue(self.refused())

    def test_missing_test_record_is_refused(self):
        (self.published / "TESTED.json").unlink()
        self.assertTrue(self.refused())

    def test_extra_file_is_refused(self):
        (self.published / "extra.bin").write_text("extra")
        self.assertTrue(self.refused())

    def test_changed_sums_or_record_is_refused(self):
        for name in ("SHA256SUMS", "TESTED.json"):
            path = self.published / name
            original = path.read_text()
            path.write_text(original + "\n")
            self.assertTrue(self.refused(), name)
            path.write_text(original)


if __name__ == "__main__":
    unittest.main(verbosity=2)
