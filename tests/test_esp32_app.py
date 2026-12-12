#!/usr/bin/env python3
"""Synthetic structure checks plus the pinned 0.5.2 SDC2 release."""
import hashlib
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from verify_esp32_app import verify


def image(chip):
    """Minimal structurally valid hashed app fixture, not executable firmware."""
    header = bytearray(24)
    header[:2] = b"\xe9\x01"
    struct.pack_into("<H", header, 12, chip)
    header[23] = 1
    segment = struct.pack("<I", 0xABCD5432) + bytes(252)
    data = header + struct.pack("<II", 0x3C000020, len(segment)) + segment
    checksum = 0xEF
    for byte in segment:
        checksum ^= byte
    data += bytes(15 - len(data) % 16) + bytes([checksum])
    return bytes(data) + hashlib.sha256(data).digest()


class AppTest(unittest.TestCase):
    """Never accept a factory image or a corrupt app as structurally valid."""

    def test_valid_profiles(self):
        for board, chip in (("sdc2", 12), ("c2", 12), ("nmtv", 0), ("pro", 0)):
            result = verify(image(chip), board)
            self.assertEqual(result["status"], "PASS")
            self.assertFalse(result["board_identity_verified"])
            self.assertFalse(result["install_authorized"])

    def test_wrong_chip(self):
        for board, chip in (("c2", 0), ("pro", 12)):
            with self.assertRaises(ValueError):
                verify(image(chip), board)

    def test_invalid(self):
        raw = image(12)
        variants = [raw[:128], raw + b"x", raw[:-1], raw[:-1] + bytes([raw[-1] ^ 1]),
                    raw[:23] + b"\x00" + raw[24:],
                    raw[:32] + b"\x00" + raw[33:],
                    raw[:100] + bytes([raw[100] ^ 1]) + raw[101:],
                    raw + bytes(0x180000)]
        for variant in variants:
            with self.assertRaises(ValueError):
                verify(variant, "c2")

    def test_external_hash(self):
        with self.assertRaises(ValueError):
            verify(image(12), "c2", "0" * 64)

    def test_existing_release(self):
        for path in sorted((ROOT / "firmware/0.5.2").glob("*-sdc2*.bin")):
            self.assertEqual(verify(path.read_bytes(), "sdc2")["status"], "PASS")


if __name__ == "__main__":
    unittest.main(verbosity=2)
