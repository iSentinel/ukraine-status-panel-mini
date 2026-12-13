"""Synthetic paired observations; no hardware qualification claim."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from compare_service_profiles import compare
from observe_services import snapshot
from test_observe_services import sample


def series(version, compact):
    """Construct repeated receipts to test coverage, not actual attempts."""
    data = sample()
    data["version"] = version
    if not compact:
        data["miniPowerTlsAdmission"].update(
            profile="full", roots=4, postFree=26400, stage="post-trust")
        data["miniPowerHttp"] = 0
        data["miniPowerState"] = 0
        data["miniPowerError"] = "synthetic deficit"
    return [snapshot(dict(data, uptime=1000+t), "esp8266", t, version)
            for t in range(0, 1201, 60)]


class ComparisonTests(unittest.TestCase):
    def test_complete_diagnostic_only(self):
        baseline = series("0.6.0-rc7", False)
        candidate = series("0.6.0-rc10", True)
        result = compare(baseline, candidate, "esp8266")
        self.assertEqual(result["status"], "COMPARISON_AVAILABLE")
        self.assertEqual(result["profile_comparison"]
                         ["observed_heap_delta_reduction_range"], [2600, 2600])
        self.assertEqual(result["profile_comparison"]
                         ["minimum_post_margin_change"], 2600)
        self.assertIsNone(result["independent_request_count"])
        self.assertFalse(result["hardware_qualified"])

    def test_short_and_discontinuous(self):
        baseline = series("0.6.0-rc7", False)
        candidate = series("0.6.0-rc10", True)
        self.assertEqual(compare(baseline[:2], candidate, "esp8266")["status"],
                         "INCOMPLETE")
        self.assertEqual(compare(baseline, candidate[:10]+candidate[11:],
                                 "esp8266")["status"], "INCOMPLETE")

    def test_mixed_and_missing_profile(self):
        baseline = series("0.6.0-rc7", False)
        candidate = series("0.6.0-rc10", True)
        with self.assertRaises(ValueError):
            compare(candidate, baseline, "esp8266")
        for row in candidate:
            row["admission"].update(profile="full", roots=4)
        self.assertEqual(compare(baseline, candidate, "esp8266")["status"],
                         "INCOMPLETE")


if __name__ == "__main__":
    unittest.main(verbosity=2)
