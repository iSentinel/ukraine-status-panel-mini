#!/usr/bin/env python3
"""Synthetic receipt tests; no real hardware qualification is claimed."""
import copy
import hashlib
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from hardware_qualification import checks_for, validate


class HardwareReceiptTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        data = b"synthetic observation\n"
        (self.root / "observation.txt").write_bytes(data)
        self.ev = {"file": "observation.txt", "sha256": hashlib.sha256(data).hexdigest()}
        self.audit = {"source": "a"*64, "variants": {"pro-noshelly": {
            "source": "a"*64, "board": "pro", "sha256": "b"*64, "status": "OFFLINE_PASS"}}}
        self.receipt = {"schema": 1, "source": "a"*64, "board": "pro",
                        "variant": "pro-noshelly", "image_sha256": "b"*64,
                        "checks": {k: {"result": "PASS", **self.ev}
                                   for k in checks_for("pro-noshelly")},
                        "soak": {"seconds": 86400, "unexpected_reboots": 0,
                                 "watchdog_resets": 0, "alert_failures": 0, **self.ev}}

    def test_complete(self):
        report = validate(self.audit, self.receipt, self.root)
        self.assertEqual(report["status"], "EVIDENCE_COMPLETE")
        self.assertTrue(report["independent_review_required"])
        self.assertFalse(report["install_authorized"])

    def test_feature_checks(self):
        self.assertNotIn("power_schedule", checks_for("pro-nopower"))
        self.assertIn("power_schedule", checks_for("pro"))
        self.assertIn("shelly_voltage", checks_for("pro"))
        self.assertNotIn("shelly_voltage", checks_for("pro-noshelly"))

    def test_mismatches(self):
        for field, value in (("source", "c"*64), ("board", "nmtv"),
                             ("image_sha256", "c"*64), ("variant", "pro-noshelly-touch"),
                             ("schema", 2)):
            receipt = copy.deepcopy(self.receipt)
            receipt[field] = value
            with self.assertRaises(ValueError):
                validate(self.audit, receipt, self.root)

    def test_malformed_binding(self):
        for field, value in (("source", None), ("image_sha256", "bad"), ("schema", True)):
            receipt = copy.deepcopy(self.receipt)
            audit = copy.deepcopy(self.audit)
            receipt[field] = value
            row = audit["variants"]["pro-noshelly"]
            if field == "source":
                row["source"] = audit["source"] = value
            if field == "image_sha256":
                row["sha256"] = value
            with self.assertRaises(ValueError):
                validate(audit, receipt, self.root)

    def test_incomplete(self):
        for field, value in (("seconds", 86399), ("unexpected_reboots", 1),
                             ("watchdog_resets", 1), ("alert_failures", 1),
                             ("seconds", True)):
            receipt = copy.deepcopy(self.receipt)
            receipt["soak"][field] = value
            with self.assertRaises(ValueError):
                validate(self.audit, receipt, self.root)
        self.receipt["checks"].pop("display")
        with self.assertRaises(ValueError):
            validate(self.audit, self.receipt, self.root)

    def test_evidence(self):
        for name in ("../observation.txt", "missing.txt"):
            receipt = copy.deepcopy(self.receipt)
            receipt["soak"]["file"] = name
            with self.assertRaises(ValueError):
                validate(self.audit, receipt, self.root)
        (self.root / "alias").symlink_to(self.root / "observation.txt")
        self.receipt["soak"]["file"] = "alias"
        with self.assertRaises(ValueError):
            validate(self.audit, self.receipt, self.root)
        (self.root / "observation.txt").write_bytes(b"changed")
        with self.assertRaises(ValueError):
            validate(self.audit, self.receipt, self.root)


if __name__ == "__main__":
    unittest.main(verbosity=2)
