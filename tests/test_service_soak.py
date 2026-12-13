"""Synthetic full-day observation coverage and fail-closed checks."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from service_soak import DAY, INTERVAL, capture, summarize
from test_observe_services import sample


def series():
    """Create 289 synthetic receipts, not real request evidence."""
    data = sample()
    data.update(miniCryptoHttp=200, miniCryptoError="")
    return [capture(dict(data, uptime=1000+t), "esp8266", t)
            for t in range(0, DAY+1, INTERVAL)]


class SoakTests(unittest.TestCase):
    def test_day(self):
        result = summarize(series(), "esp8266")
        self.assertEqual(result["status"], "OBSERVED_GATES_PASS")
        self.assertEqual(result["samples"], 289)
        self.assertFalse(result["hardware_qualified"])
        self.assertIsNone(result["unique_power_attempts"])

    def test_failure(self):
        for key, value in (("lowHeap", 5119), ("miniSafeMode", True),
                           ("miniPowerState", 0), ("uptime", 1)):
            rows = series()
            rows[10]["status"][key] = value
            self.assertEqual(summarize(rows, "esp8266")["status"], "INCOMPLETE")
        rows = series()
        rows[10]["status"]["services"]["weather"]["http"] = -1
        self.assertEqual(summarize(rows, "esp8266")["status"], "INCOMPLETE")
        self.assertEqual(summarize(rows[:5], "esp8266")["status"], "INCOMPLETE")

    def test_gaps_and_stale(self):
        rows = series()
        self.assertEqual(summarize(rows[:10]+rows[11:], "esp8266")["status"],
                         "INCOMPLETE")
        for row in rows:
            row["status"]["services"]["crypto"]["age_sec"] = 900
        self.assertEqual(summarize(rows, "esp8266")["status"], "INCOMPLETE")

    def test_identity(self):
        rows = series()
        rows[-1]["status"]["version"] = "0.6.0-rc7"
        with self.assertRaises(ValueError):
            summarize(rows, "esp8266")


if __name__ == "__main__":
    unittest.main(verbosity=2)
