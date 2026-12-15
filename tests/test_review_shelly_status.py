"""Test that missing or cached voltage is never reported as a new measurement."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from review_shelly_status import review


def sample(**changes):
    """Synthetic device status without live network access."""
    result = dict(fw="USP Mini", version="0.6.0-dev13", variant="esp8266",
                  imageTarget="@USP1:app:esp8266:4m1m:S!", uptime=1000,
                  miniShelly="reported", miniShellyError="", miniShellyVoltage=207.8,
                  ssid="PRIVATE")
    result.update(changes)
    return result


class MeterReviewTests(unittest.TestCase):
    def test_reported(self):
        result = review(sample())
        self.assertEqual(result["voltage"], 207.8)
        self.assertTrue(result["measurement_available"])
        self.assertIsNone(result["independent_request_count"])
        self.assertNotIn("PRIVATE", str(result))

    def test_missing_and_cached(self):
        for state in ("off", "unknown", "stale"):
            for volts in (0, 207.8):
                result = review(sample(miniShelly=state, miniShellyVoltage=volts))
                self.assertIsNone(result["voltage"])
        result = review(sample(miniShellyError="temporary failure"))
        self.assertFalse(result["measurement_available"])
        self.assertIsNone(result["voltage"])

    def test_real_zero(self):
        self.assertEqual(review(sample(miniShellyVoltage=0))["voltage"], 0)
        self.assertEqual(review(sample(miniShellyVoltage=400))["voltage"], 400)
        for value in (-0.1, 400.1, 500):
            with self.assertRaises(ValueError):
                review(sample(miniShellyVoltage=value))

    def test_bad_identity_or_fields(self):
        for changes in (dict(version="0.6.0-dev11"), dict(variant="c2"),
                        dict(miniShelly="invalid"), dict(miniShellyVoltage=True),
                        dict(miniShellyVoltage=float("nan")), dict(uptime=-1)):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                review(sample(**changes))


if __name__ == "__main__":
    unittest.main(verbosity=2)
