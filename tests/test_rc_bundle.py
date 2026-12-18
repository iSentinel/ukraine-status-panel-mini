"""Check that two individually complete inventories cannot disagree."""
import sys
import unittest
from copy import deepcopy
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from audit_rc_bundle import reconcile
from hardware_qualification import draft_receipts, matrix_audit, validate
from image_target import expected
from universal_inventory import factory_count, matrix, require_current_rc


class BundleTest(unittest.TestCase):
    version = "0.6.1-rc1"

    def setUp(self):
        rows = matrix()
        self.report = dict(matrix_complete=True, variants=rows)
        images, entries = [], {}
        for i, (key, row) in enumerate(rows.items()):
            digest = f"{i:064x}"
            row.update(bytes=500, free_bytes=100, sha256=digest)
            images.append(dict(variant=key, board=row["board"], size=500,
                               free_bytes=100, sha256=digest, image_target=expected(key)))
            entries[digest] = [self.version, key]
        self.review = dict(hardware_verified=False, images=images, entries=entries)

    def test_cross_check(self):
        reconcile(self.report, self.review, self.version)
        for field in self.review["images"][0]:
            broken = deepcopy(self.review)
            broken["images"][0][field] = "invalid"
            with self.assertRaises(ValueError):
                reconcile(self.report, broken, self.version)

    def test_bound_forms(self):
        self.report["source"] = "a"*64
        for row in self.report["variants"].values():
            row.update(source=self.report["source"], status="STRUCTURE_PASS")
        document = dict(candidate=self.version, source=self.report["source"],
                        audit=self.report, review=self.review)
        drafts = draft_receipts(document)
        self.assertEqual(set(drafts), set(matrix()))
        for name, form in drafts.items():
            self.assertEqual(form["image_sha256"], self.report["variants"][name]["sha256"])
            self.assertIsNone(form["soak"]["seconds"])
            with self.assertRaisesRegex(ValueError, "check not passed"):
                validate(document, form, Path("."))
        with self.assertRaises(ValueError):
            matrix_audit(dict(document, source="b"*64))
        with self.assertRaises(ValueError):
            matrix_audit(dict(document, variants={}))
        self.review["images"][0]["sha256"] = "d"*64
        with self.assertRaises(ValueError):
            draft_receipts(document)

    def test_current_counts(self):
        """A 0.6.1 candidate has 12 apps, without the SDC2/C2/NM-TV Shelly builds."""
        self.assertEqual(len(self.review["images"]), 12)
        self.assertEqual(factory_count(), 9)
        reconcile(self.report, self.review, self.version)

    def test_historical_rc(self):
        """A 0.6.0 candidate (15 builds) is refused, not marked complete."""
        for version in ("0.6.0-rc4", "0.5.4-rc1"):
            with self.assertRaisesRegex(ValueError, "check_app.py"):
                reconcile(self.report, self.review, version)
        for version in ("0.6.1", "0.6.1-dev2", "0.6.1-rc0"):
            with self.assertRaisesRegex(ValueError, "expected an RC"):
                require_current_rc(version)
        require_current_rc("0.6.1-rc1")
        require_current_rc("1.0.0-rc12")

    def test_retired_build(self):
        """A review that still lists a retired build is refused."""
        extra = dict(self.review["images"][0], variant="c2")
        self.review["images"].append(extra)
        with self.assertRaises(ValueError):
            reconcile(self.report, self.review, self.version)

    def test_duplicate(self):
        self.review["images"][0] = self.review["images"][1]
        with self.assertRaises(ValueError):
            reconcile(self.report, self.review, self.version)

    def test_wrong_version(self):
        with self.assertRaises(ValueError):
            reconcile(self.report, self.review, "0.6.1-rc2")


if __name__ == "__main__":
    unittest.main()
