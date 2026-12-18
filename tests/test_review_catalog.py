"""The review command cannot promote a partial build or overwrite the catalog."""
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import package_universal_rc as rc


def synthetic(archive, sums, images, board, feature, version):
    """Only exercise the reporting layer. Binary checks are run on the RC set."""
    name = board + rc.FEATURES[feature].replace("_", "-")
    return dict(variant=name, sha256=rc.hashlib.sha256(name.encode()).hexdigest())


class Review(unittest.TestCase):
    def test_new_file(self):
        with tempfile.TemporaryDirectory() as d, patch.object(rc, "add_target", synthetic):
            report = Path(d) / "review.json"
            rc.review_catalog(Path(d), report, "0.6.1-rc1")
            raw = report.read_bytes()
            result = json.loads(raw)
            self.assertFalse(result["hardware_verified"])
            self.assertEqual(len(result["entries"]), 12)
            for retired in ("sdc2", "c2", "nmtv"):
                self.assertNotIn(retired, {v for _, v in result["entries"].values()})
            with self.assertRaises(FileExistsError):
                rc.review_catalog(Path(d), report, "0.6.1-rc1")
            self.assertEqual(raw, report.read_bytes())
            with self.assertRaises(ValueError):
                rc.review_catalog(Path(d), rc.CATALOG, "0.6.1-rc1")

    def test_historical_rc(self):
        """A 0.6.0 candidate had 15 builds; this tool refuses it."""
        with tempfile.TemporaryDirectory() as d, patch.object(rc, "add_target", synthetic):
            report = Path(d) / "review.json"
            with self.assertRaisesRegex(ValueError, "check_app.py"):
                rc.review_catalog(Path(d), report, "0.6.0-rc3")
            self.assertFalse(report.exists())

    def test_missing_or_duplicate(self):
        with tempfile.TemporaryDirectory() as d:
            report = Path(d) / "report.json"
            with self.assertRaises(FileNotFoundError):
                rc.review_catalog(Path(d), report, "0.6.1-rc1")
            with patch.object(rc, "add_target", return_value={"variant": "pro", "sha256": "0"*64}):
                with self.assertRaises(ValueError):
                    rc.review_catalog(Path(d), report, "0.6.1-rc1")
            self.assertFalse(report.exists())


if __name__ == "__main__":
    unittest.main()
