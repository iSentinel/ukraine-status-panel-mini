#!/usr/bin/env python3
"""Exercise factory geometry with synthetic non-executable fixtures."""
import hashlib
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from verify_factory_layout import check_factory, check_table, partition_table
from test_board_identity import fixture


def components(board):
    """Construct synthetic layout evidence."""
    app = fixture(board, board + "-noshelly")
    boot = bytearray(256)
    boot[0] = 0xE9
    boot[3] = 0x30 if board == "pro" else 0x20
    offset = 0 if board in ("sdc2", "c2") else 0x1000
    struct.pack_into("<H", boot, 12, 12 if offset == 0 else 0)
    entries = partition_table(board)
    table = entries + b"\xeb\xeb" + b"\xff" * 14 + hashlib.md5(entries).digest()
    table = table.ljust(0xC00, b"\xff")
    factory = bytearray(b"\xff" * 0x10000) + app
    factory[offset:offset + len(boot)] = boot
    factory[0x8000:0x8000 + len(table)] = table
    return factory, boot, table, app


class FactoryTests(unittest.TestCase):
    def test_profiles(self):
        for board in ("c2", "sdc2", "nmtv", "pro"):
            report = check_factory(*components(board), board, board + "-noshelly")
            self.assertEqual(report["status"], "PASS")
            self.assertFalse(report["install_authorized"])

    def test_corruption(self):
        f, b, t, a = components("pro")
        for offset in (0x1000, 0x8000, 0x10000):
            bad = bytearray(f)
            bad[offset] ^= 1
            with self.assertRaises(ValueError):
                check_factory(bad, b, t, a, "pro", "pro-noshelly")
        with self.assertRaises(ValueError):
            check_factory(f + b"x", b, t, a, "pro", "pro-noshelly")

    def test_geometry(self):
        _, _, t, _ = components("pro")
        with self.assertRaises(ValueError):
            check_table(t, "nmtv")
        for offset in (8, 176, 200):
            bad = bytearray(t)
            bad[offset] ^= 1
            with self.assertRaises(ValueError):
                check_table(bad, "pro")


if __name__ == "__main__":
    unittest.main(verbosity=2)
