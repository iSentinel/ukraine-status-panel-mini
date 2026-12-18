#!/usr/bin/env python3
"""Validate inventory isolation, exact provenance and receipt checks."""
import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from universal_inventory import factory_count, inventory, matrix
from verify_esp32_app import verify
from verify_usp_mini_image import verify as verify_esp8266
from test_board_identity import fixture

SOURCE = "a" * 64


class InventoryTests(unittest.TestCase):
    def test_matrix(self):
        rows = matrix()
        # 5 boards x 3 variants, minus the retired SDC2, C2 and NM-TV-154
        # Shelly builds.
        self.assertEqual(len(rows), 12)
        self.assertEqual(len({r["environment"] for r in rows.values()}), 12)
        for retired in ("sdc2", "c2", "nmtv"):
            self.assertNotIn(retired, rows)
            self.assertIn(retired + "-noshelly", rows)
            self.assertIn(retired + "-nopower", rows)
        self.assertEqual(factory_count(), 9)
        self.assertTrue(all(not r["install_authorized"] for r in rows.values()))
        self.assertEqual(rows["pro"]["slot_bytes"], 2228224)
        self.assertEqual(rows["esp8266"]["environment"], "usp_mini_release")

    def test_empty(self):
        result = inventory(SOURCE, [])
        self.assertFalse(result["release_ready"])
        self.assertTrue(all(r["status"] == "NOT_BUILT"
                            for r in result["variants"].values()))

    def test_artifacts(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            raw = fixture("pro", "pro-noshelly")
            (path / "firmware.bin").write_bytes(raw)
            (path / "SOURCE.txt").write_text(SOURCE)
            (path / "ENV.txt").write_text("usp_mini_pro_noshelly")
            (path / "VERIFY.json").write_text(json.dumps(
                verify(raw, "pro", variant="pro-noshelly")))
            args = [("pro-noshelly", path)]
            result = inventory(SOURCE, args)
            self.assertEqual(result["variants"]["pro-noshelly"]["status"], "OFFLINE_PASS")
            self.assertFalse(result["release_ready"])
            for variant in ("pro", "nmtv-noshelly", "pro-noshelly-touch",
                            "sdc2", "c2"):
                with self.assertRaises(ValueError):
                    inventory(SOURCE, [(variant, path)])
            with self.assertRaises(ValueError):
                inventory(SOURCE, args + args)
            with self.assertRaises(ValueError):
                inventory("b" * 64, args)
            (path / "ENV.txt").write_text("usp_mini_pro_noshelly_touch")
            with self.assertRaises(ValueError):
                inventory(SOURCE, args)
            (path / "ENV.txt").write_text("usp_mini_pro_noshelly")
            (path / "VERIFY.json").write_text("{}")
            with self.assertRaises(ValueError):
                inventory(SOURCE, args)

    def test_legacy_structural_only(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            raw = (ROOT / "firmware/0.5.4/usp-mini-0.5.4.bin").read_bytes()
            (path / "firmware.bin").write_bytes(raw)
            (path / "SOURCE.txt").write_text(SOURCE)
            (path / "ENV.txt").write_text("usp_mini_release_noshelly")
            (path / "VERIFY.json").write_text(json.dumps(verify_esp8266(raw)))
            result = inventory(SOURCE, [("esp8266-noshelly", path)])
            row = result["variants"]["esp8266-noshelly"]
            self.assertEqual(row["status"], "STRUCTURE_PASS")
            self.assertIsNone(row["identity"])
            self.assertFalse(row["install_authorized"])

    def test_source(self):
        with self.assertRaises(ValueError):
            inventory("abc", [])


if __name__ == "__main__":
    unittest.main(verbosity=2)
