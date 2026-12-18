#!/usr/bin/env python3
"""Catalog contract; synthetic metadata is not hardware evidence."""
import copy
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from universal_candidate_catalog import build_catalog
from universal_inventory import matrix


def fixture():
    """Create a synthetic complete offline report for contract tests."""
    source = "a" * 64
    rows = {}
    for variant, row in matrix().items():
        rows[variant] = {**row, "source": source, "bytes": 1024,
                         "sha256": "b" * 64,
                         "status": "STRUCTURE_PASS" if row["board"] == "esp8266"
                         else "OFFLINE_PASS"}
    return {"source": source, "variants": rows, "matrix_complete": True,
            "completed_count": len(rows), "release_ready": False, "install_authorized": False}


class CatalogTests(unittest.TestCase):
    def test_complete(self):
        result = build_catalog(fixture(), "0.5.4")
        self.assertFalse(result["release_ready"])
        self.assertFalse(result["install_authorized"])
        self.assertEqual(len(result["boards"]), 5)
        names = set()
        for board, doc in result["boards"].items():
            for variant, row in doc["files"].items():
                if variant != "esp8266-full":
                    names.add(row["planned_name"])
                self.assertNotIn("touch", row["planned_name"])
                self.assertEqual(row["sha256"], "b" * 64)
        self.assertEqual(len(names), 12)
        self.assertNotIn("sdc2", result["boards"]["sdc2"]["files"])
        self.assertNotIn("c2", result["boards"]["c2"]["files"])
        self.assertNotIn("nmtv", result["boards"]["nmtv"]["files"])
        legacy = result["boards"]["esp8266"]["files"]
        self.assertEqual(legacy["esp8266-full"], legacy["esp8266"])

    def test_incomplete(self):
        for field, value in (("matrix_complete", False), ("completed_count", 11),
                             ("release_ready", True), ("install_authorized", True)):
            doc = fixture()
            doc[field] = value
            with self.assertRaises(ValueError):
                build_catalog(doc, "0.5.4")
        doc = fixture()
        doc["variants"]["pro-noshelly-touch"] = doc["variants"]["pro-noshelly"]
        with self.assertRaises(ValueError):
            build_catalog(doc, "0.5.4")

    def test_mismatch(self):
        for field, value in (("source", "c" * 64), ("environment", "touch"),
                             ("board", "nmtv"), ("status", "NOT_BUILT"),
                             ("bytes", 2228224)):
            doc = copy.deepcopy(fixture())
            doc["variants"]["pro-noshelly"][field] = value
            with self.assertRaises(ValueError):
                build_catalog(doc, "0.5.4")
        with self.assertRaises(ValueError):
            build_catalog(fixture(), "0.5.4-dev")


if __name__ == "__main__":
    unittest.main(verbosity=2)
