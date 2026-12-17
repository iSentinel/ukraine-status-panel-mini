#!/usr/bin/env python3
"""Check tools/inspect_stock_dump.py on small made-up flash copies.

The copies are built here byte by byte; they are not real firmware.
"""
import hashlib
import os
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / "tools" / "inspect_stock_dump.py"
sys.path.insert(0, str(ROOT / "tools"))
from inspect_stock_dump import MIB, CheckFailed, inspect, parse_size

# A typical 16 MiB layout: nvs, otadata, two app slots, a file system.
ROWS = (
    (1, 2, 0x9000, 0x5000, b"nvs"),
    (1, 0, 0xE000, 0x2000, b"otadata"),
    (0, 16, 0x10000, 0x640000, b"app0"),
    (0, 17, 0x650000, 0x640000, b"app1"),
    (1, 130, 0xC90000, 0x360000, b"spiffs"),
)


def make_dump(size_mib=16, rows=ROWS, header_mib_code=4, md5=True):
    """Build an erased flash copy with a boot loader header and a table.

    md5=False leaves out the MD5 line, like some older tables.
    """
    dump = bytearray(b"\xff" * size_mib * MIB)
    dump[0x1000:0x1000 + 24] = bytes(24)
    dump[0x1000] = 0xE9
    dump[0x1003] = header_mib_code << 4
    entries = b"".join(
        struct.pack("<HBBII16sI", 0x50AA, *row, 0) for row in rows)
    md5_line = b"\xeb\xeb" + b"\xff" * 14 + hashlib.md5(entries).digest()
    table = entries + (md5_line if md5 else b"")
    dump[0x8000:0x8000 + len(table)] = table
    return dump


class InspectTests(unittest.TestCase):
    def test_good_pair_passes(self):
        dump = make_dump()
        report = inspect(dump, bytes(dump), 16 * MIB)
        self.assertEqual(report["status"], "PASS")
        self.assertEqual(report["copy"]["mib"], 16)
        self.assertEqual(report["boot_loader"]["chip"], "ESP32")
        self.assertEqual(report["boot_loader"]["header_flash_mib"], 16)
        self.assertEqual(report["apps"], 2)
        self.assertEqual(report["partitions"][4]["subtype"], "spiffs")

    def test_small_header_is_reported_not_failed(self):
        # Factory firmware built for 8 MiB on a 16 MiB chip is allowed.
        rows = ROWS[:2] + ((0, 16, 0x10000, 0x100000, b"app0"),)
        report = inspect(*[make_dump(16, rows, 3)] * 2)
        self.assertEqual(report["boot_loader"]["header_flash_mib"], 8)

    def test_different_copies_fail(self):
        first = make_dump()
        second = bytearray(first)
        second[-1] = 0
        with self.assertRaisesRegex(CheckFailed, "SHA-256"):
            inspect(first, second)

    def test_flash_id_mismatch_fails(self):
        dump = make_dump(8, ROWS[:3], 3)
        with self.assertRaisesRegex(CheckFailed, "flash-id"):
            inspect(dump, dump, 16 * MIB)

    def test_cut_copy_fails(self):
        dump = make_dump()[:-4096]
        with self.assertRaisesRegex(CheckFailed, "unusual copy length"):
            inspect(dump, dump)

    def test_broken_md5_fails(self):
        dump = make_dump()
        dump[0x8000 + 4] ^= 1
        with self.assertRaisesRegex(CheckFailed, "MD5"):
            inspect(dump, dump)

    def test_partition_past_end_fails(self):
        with self.assertRaisesRegex(CheckFailed, "past the copy"):
            inspect(*[make_dump(8, ROWS, 3)] * 2)

    def test_overlap_fails(self):
        rows = ROWS[:2] + ((1, 130, 0xA000, 0x1000, b"spiffs"),)
        with self.assertRaisesRegex(CheckFailed, "overlaps"):
            inspect(*[make_dump(16, rows)] * 2)

    def test_missing_boot_loader_fails(self):
        dump = make_dump()
        dump[0x1000] = 0xFF
        with self.assertRaisesRegex(CheckFailed, "boot loader"):
            inspect(dump, dump)

    def test_missing_md5_is_reported(self):
        report = inspect(*[make_dump(md5=False)] * 2)
        self.assertFalse(report["partition_md5"])
        self.assertTrue(inspect(*[make_dump()] * 2)["partition_md5"])

    def test_empty_partition_fails(self):
        rows = ROWS[:2] + ((0, 16, 0x10000, 0, b"app0"),)
        with self.assertRaisesRegex(CheckFailed, "is empty"):
            inspect(*[make_dump(16, rows)] * 2)

    def test_unaligned_partitions_fail(self):
        for row in ((0, 16, 0x11000, 0x10000, b"app0"),
                    (1, 130, 0x10800, 0x1000, b"spiffs")):
            with self.assertRaisesRegex(CheckFailed, "not aligned"):
                inspect(*[make_dump(16, ROWS[:2] + (row,))] * 2)

    def test_other_chip_is_not_supported(self):
        dump = make_dump()
        dump[0x1000 + 12] = 9
        with self.assertRaisesRegex(CheckFailed, "not supported"):
            inspect(dump, dump)

    def test_unknown_header_size_is_not_supported(self):
        with self.assertRaisesRegex(CheckFailed, "not supported"):
            inspect(*[make_dump(16, ROWS, 0xF)] * 2)

    def test_parse_size(self):
        self.assertEqual(parse_size("16MB"), 16 * MIB)
        self.assertEqual(parse_size("4"), 4 * MIB)


def digest(path):
    """SHA-256 of a file, to prove it was not changed."""
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


class CommandTests(unittest.TestCase):
    """Run the script itself on files, as a user would."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name)
        self.first = self.dir / "stock-a.bin"
        self.second = self.dir / "stock-b.bin"
        self.first.write_bytes(make_dump())
        self.second.write_bytes(make_dump())
        self.before = (digest(self.first), digest(self.second))

    def tearDown(self):
        self.tmp.cleanup()

    def run_tool(self, *args):
        """Run the script and return its exit code."""
        return subprocess.run([sys.executable, str(TOOL), *map(str, args)],
                              capture_output=True).returncode

    def assert_copies_untouched(self):
        self.assertEqual((digest(self.first), digest(self.second)),
                         self.before)

    def test_new_report_is_saved(self):
        report = self.dir / "report.json"
        self.assertEqual(
            self.run_tool(self.first, self.second, "--json", report), 0)
        self.assertIn('"PASS"', report.read_text())

    def test_report_never_overwrites_a_copy(self):
        symlink = self.dir / "link.bin"
        hardlink = self.dir / "hard.bin"
        symlink.symlink_to(self.first)
        os.link(self.second, hardlink)
        for target in (self.first, self.second, symlink, hardlink):
            code = self.run_tool(self.first, self.second, "--json", target)
            self.assertEqual(code, 2)
            self.assert_copies_untouched()

    def test_too_large_file_is_refused(self):
        big = self.dir / "big.bin"
        with open(big, "wb") as out:
            out.truncate(32 * MIB + 1)
        self.assertEqual(self.run_tool(big, self.second), 2)

    def test_same_file_twice_is_refused(self):
        symlink = self.dir / "link.bin"
        symlink.symlink_to(self.first)
        self.assertEqual(self.run_tool(self.first, self.first), 1)
        self.assertEqual(self.run_tool(self.first, symlink), 1)
        self.assert_copies_untouched()


if __name__ == "__main__":
    unittest.main()
