"""Check that two individually complete inventories cannot disagree."""
import sys
import unittest
from copy import deepcopy
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from audit_rc_bundle import reconcile
from image_target import expected
from universal_inventory import matrix


class BundleTest(unittest.TestCase):
    version = "0.6.0-rc4"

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

    def test_duplicate(self):
        self.review["images"][0] = self.review["images"][1]
        with self.assertRaises(ValueError):
            reconcile(self.report, self.review, self.version)

    def test_wrong_version(self):
        with self.assertRaises(ValueError):
            reconcile(self.report, self.review, "0.6.0-rc3")


if __name__ == "__main__":
    unittest.main()
