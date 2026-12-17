#!/usr/bin/env python3
"""Check tools/inspect_stock_dump.py on small made-up flash copies.

The copies are built here byte by byte; they are not real firmware.
"""
import hashlib
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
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


def make_dump(size_mib=16, rows=ROWS, header_mib_code=4):
    """Build an erased flash copy with a boot loader header and a table."""
    dump = bytearray(b"\xff" * size_mib * MIB)
    dump[0x1000:0x1000 + 24] = bytes(24)
    dump[0x1000] = 0xE9
    dump[0x1003] = header_mib_code << 4
    entries = b"".join(
        struct.pack("<HBBII16sI", 0x50AA, *row, 0) for row in rows)
    md5_line = b"\xeb\xeb" + b"\xff" * 14 + hashlib.md5(entries).digest()
    table = entries + md5_line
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
        rows = ROWS[:2] + ((0, 16, 0xF000, 0x10000, b"app0"),)
        with self.assertRaisesRegex(CheckFailed, "overlaps"):
            inspect(*[make_dump(16, rows)] * 2)

    def test_missing_boot_loader_fails(self):
        dump = make_dump()
        dump[0x1000] = 0xFF
        with self.assertRaisesRegex(CheckFailed, "boot loader"):
            inspect(dump, dump)

    def test_parse_size(self):
        self.assertEqual(parse_size("16MB"), 16 * MIB)
        self.assertEqual(parse_size("4"), 4 * MIB)


if __name__ == "__main__":
    unittest.main()
