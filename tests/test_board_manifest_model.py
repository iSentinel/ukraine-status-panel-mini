#!/usr/bin/env python3
"""Check naming and bounded per-board synthetic manifest payloads."""
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from board_manifest_model import BOARDS, LIMIT, filename, model_bytes


class ManifestModelTests(unittest.TestCase):
    def test_all_boards(self):
        for board in BOARDS:
            for version in ("0.5.4", "999.999.999"):
                raw = model_bytes(version, board)
                self.assertLessEqual(len(raw), LIMIT)
                doc = json.loads(raw)
                self.assertEqual(doc["purpose"], "offline-size-model")
                self.assertFalse(doc["install_authorized"])
                self.assertEqual(doc["board"], board)
                # ESP8266 also lists "esp8266-full"; the SDC2, C2 and
                # NM-TV-154 have no Shelly build any more.
                files = {"esp8266": 4, "sdc2": 2, "c2": 2, "nmtv": 2}.get(board, 3)
                self.assertEqual(len(doc["files"]), files)
                for variant, record in doc["files"].items():
                    self.assertEqual(variant.split("-")[0], board)
                    self.assertEqual(record["sha256"], "0" * 64)
                    self.assertEqual(record["size"], BOARDS[board][1] - 8192)

    def test_existing_names(self):
        doc = json.loads((ROOT / "firmware/latest.json").read_text())
        for board in ("esp8266", "sdc2"):
            model = json.loads(model_bytes(doc["version"], board))
            for variant, record in model["files"].items():
                self.assertEqual(record["name"], doc["files"][variant]["name"])

    def test_new_names(self):
        for board in ("c2", "pro", "nmtv"):
            self.assertEqual(filename("0.5.4", board, "noshelly"),
                             f"usp-mini-0.5.4-{board}.bin")
            self.assertEqual(filename("0.5.4", board, "shelly"),
                             f"usp-mini-0.5.4-{board}-shelly.bin")
            self.assertEqual(filename("0.5.4", board, "nopower"),
                             f"usp-mini-0.5.4-{board}-nopower.bin")

    def test_invalid(self):
        for version in ("0.5.4-dev", "01.0.0", "../x", "1000.0.0"):
            with self.assertRaises(ValueError):
                model_bytes(version, "pro")
        with self.assertRaises(ValueError):
            model_bytes("0.5.4", "../pro")


if __name__ == "__main__":
    unittest.main(verbosity=2)
