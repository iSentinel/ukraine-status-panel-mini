#!/usr/bin/env python3
"""V1 identity tests using synthetic ESP32 images, not runnable firmware."""
import hashlib
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from board_image_identity import LAYOUTS
from verify_esp32_app import verify


def fixture(board, variant=None, schema=1, role=1, flash=None, reserved=0,
            tail=bytes(8), board_field=None, chip=None):
    """Construct a structurally valid image with a custom descriptor."""
    expected_flash, slot = LAYOUTS[board]
    header = bytearray(24)
    header[:2] = b"\xe9\x01"
    if chip is None:
        chip = 12 if board in ("c2", "sdc2") else 0
    struct.pack_into("<H", header, 12, chip)
    header[23] = 1
    identity = struct.pack("<8sBBHII12s24s8s", b"USPMETA1", schema,
                           role, reserved, expected_flash if flash is None else flash,
                           slot, board_field or board.encode(),
                           (variant or board).encode(), tail)
    segment = struct.pack("<I", 0xABCD5432) + bytes(252) + identity
    raw = header + struct.pack("<II", 0x3C000020, len(segment)) + segment
    checksum = 0xEF
    for value in segment:
        checksum ^= value
    raw += bytes(15 - len(raw) % 16) + bytes([checksum])
    return bytes(raw) + hashlib.sha256(raw).digest()


class IdentityTests(unittest.TestCase):
    """Exact identity must be enforced separately from chip integrity."""

    def test_variants(self):
        for board in LAYOUTS:
            for suffix in ("", "-noshelly", "-nopower", "-custom"):
                variant = board + suffix
                with self.subTest(variant=variant):
                    result = verify(fixture(board, variant), board, variant=variant)
                    self.assertTrue(result["board_identity_verified"])
                    self.assertFalse(result["install_authorized"])

    def test_same_chip_wrong_board(self):
        for source, target in (("c2", "sdc2"), ("sdc2", "c2"),
                               ("pro", "nmtv"), ("nmtv", "pro")):
            with self.subTest(source=source, target=target):
                with self.assertRaises(ValueError):
                    verify(fixture(source), target, require_identity=True)

    def test_malformed(self):
        cases = ({"schema": 2}, {"role": 2}, {"reserved": 1},
                 {"flash": 0x800000}, {"tail": bytes([1])*8},
                 {"variant": "sdc2"}, {"board_field": b"c2\0bad"},
                 {"board_field": b"\xff"})
        for case in cases:
            with self.subTest(case=case):
                with self.assertRaises(ValueError):
                    verify(fixture("c2", **case), "c2", require_identity=True)

    def test_variant_mismatch(self):
        with self.assertRaises(ValueError):
            verify(fixture("c2", "c2-noshelly"), "c2", variant="c2")

    def test_own_build_only_when_named(self):
        """A build with a chosen set of features is never taken for another."""
        with self.assertRaises(ValueError):
            verify(fixture("c2", "c2-custom"), "c2", require_identity=True)
        with self.assertRaises(ValueError):
            verify(fixture("c2", "c2-custom"), "c2", variant="c2")
        with self.assertRaises(ValueError):
            verify(fixture("c2", "sdc2-custom"), "c2", variant="c2-custom")

    def test_legacy(self):
        path = ROOT / "firmware/0.5.4/usp-mini-0.5.4-sdc2.bin"
        raw = path.read_bytes()
        self.assertFalse(verify(raw, "sdc2")["board_identity_verified"])
        with self.assertRaises(ValueError):
            verify(raw, "sdc2", require_identity=True)


if __name__ == "__main__":
    unittest.main(verbosity=2)
