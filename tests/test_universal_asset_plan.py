#!/usr/bin/env python3
"""Exercise the offline asset contract without executable test binaries."""
import hashlib
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from universal_asset_plan import plan_assets, write_plan
from test_universal_candidate_catalog import fixture


class AssetPlanTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.report = fixture()
        for variant, row in self.report["variants"].items():
            folder = self.root / variant
            folder.mkdir()
            raw = variant.encode() * 2
            digest = hashlib.sha256(raw).hexdigest()
            (folder / "firmware.bin").write_bytes(raw)
            row.update(bytes=len(raw), sha256=digest)
            if row["board"] != "esp8266" and row["mode"] == "noshelly":
                factory = bytes(0x10000) + raw
                (folder / "firmware.factory.bin").write_bytes(factory)
                row["factory"] = {"status": "PASS", "app_sha256": digest,
                                  "factory_bytes": len(factory),
                                  "install_authorized": False}

    def test_roles(self):
        doc = plan_assets(self.root, self.report, "0.5.4")
        self.assertFalse(doc["release_ready"])
        self.assertFalse(doc["install_authorized"])
        self.assertEqual(len(doc["assets"]), 18)
        for role, count in (("legacy-app", 3), ("ota-app", 11), ("serial-factory", 4)):
            self.assertEqual(sum(a["role"] == role for a in doc["assets"]), count)
        for a in doc["assets"]:
            self.assertFalse(a["install_authorized"])
            self.assertNotIn("touch", a["planned_name"])
            self.assertEqual(a["planned_name"].endswith("-factory.bin"),
                             a["role"] == "serial-factory")

    def test_modified_app(self):
        path = self.root / "pro-noshelly/firmware.bin"
        path.write_bytes(bytes(path.stat().st_size))
        with self.assertRaises(ValueError):
            plan_assets(self.root, self.report, "0.5.4")

    def test_wrong_factory(self):
        self.report["variants"]["pro-noshelly"]["factory"]["app_sha256"] = "c" * 64
        with self.assertRaises(ValueError):
            plan_assets(self.root, self.report, "0.5.4")

    def test_output_name(self):
        with self.assertRaises(ValueError):
            write_plan(self.root, self.report["source"], "", "0.5.4",
                       self.root / "latest.json")


if __name__ == "__main__":
    unittest.main(verbosity=2)
