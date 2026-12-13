"""Host fixtures for the bounded RC7 observer; no physical device traffic."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from observe_power_rc7 import snapshot, summarize
from test_power_admission_review import status


def fixture():
    """A failed post-trust attempt; all other fields are synthetic."""
    data = status()
    data.update(uptime=1000, heap=31000, maxblk=20000, lowHeap=6000,
                lowBlk=4000, miniStackNow=3200, miniPowerBodyBytes=0,
                miniPowerHandshakeMs=0, miniPowerElapsedMs=90,
                miniPowerHttp=0, miniPowerTls=0, miniPowerState=0,
                miniSafeMode=False, miniPowerError="private-error")
    return data


class ObserverTests(unittest.TestCase):
    def test_repeated_receipt(self):
        rows = [snapshot(dict(fixture(), uptime=1000+t), "esp8266", t)
                for t in (0, 60, 120)]
        result = summarize(rows, "esp8266")
        self.assertEqual(result["admission_observations"], {"POST_TRUST_RESOURCE": 3})
        self.assertIsNone(result["attempt_count"])
        self.assertFalse(result["hardware_qualified"])
        self.assertNotIn("private-error", str(rows))
        self.assertNotIn("PRIVATE", str(rows))

    def test_reported_is_not_admission(self):
        data = fixture()
        data["miniPowerTlsAdmission"].update(stage="admitted", postFree=28000)
        data.update(miniPowerHttp=200, miniPowerError="", miniPowerState=0)
        first = snapshot(data, "esp8266", 0)
        second = snapshot(dict(data, uptime=1060, miniPowerState=1), "esp8266", 60)
        result = summarize([first, second], "esp8266")
        self.assertEqual(result["reported_http200_samples"], 1)
        self.assertFalse(result["hardware_qualified"])

    def test_discontinuity(self):
        rows = [snapshot(fixture(), "esp8266", 0),
                snapshot(dict(fixture(), uptime=10), "esp8266", 120)]
        result = summarize(rows, "esp8266")
        self.assertEqual((result["gaps"], result["uptime_discontinuities"]), (1, 1))
        with self.assertRaises(ValueError):
            summarize(rows[::-1], "esp8266")

    def test_compact_profile_and_version(self):
        data = fixture()
        data["version"] = "0.6.0-rc9"
        data["miniPowerTlsAdmission"].update(
            stage="admitted", profile="ye1-x2", roots=2, postFree=29000)
        first = snapshot(data, "esp8266", 0, "0.6.0-rc9")
        with self.assertRaises(ValueError):
            summarize([first], "esp8266", "0.6.0-rc8")
        data["miniPowerTlsAdmission"].update(
            stage="post-trust", profile="full", roots=4, postFree=26000)
        second = snapshot(dict(data, uptime=1060), "esp8266", 60, "0.6.0-rc9")
        result = summarize([first, second], "esp8266", "0.6.0-rc9")
        compact, full = (result["trust_profiles"][k] for k in ("ye1-x2", "full"))
        self.assertEqual(compact["min_heap_delta"], 2000)
        self.assertEqual(compact["min_post_margin"], 2036)
        self.assertEqual(full["max_heap_delta"], 5000)
        self.assertEqual(full["max_post_margin"], -964)
        self.assertIsNone(result["attempt_count"])
        self.assertFalse(result["hardware_qualified"])

    def test_malformed_and_private_log(self):
        for changes in (dict(miniPowerState=3), dict(miniPowerHttp=True),
                        dict(miniPowerHandshakeMs=100), dict(version="0.6.0-rc4")):
            with self.assertRaises(ValueError):
                snapshot(dict(fixture(), **changes), "esp8266", 0)
        row = snapshot(fixture(), "esp8266", 0)
        with self.assertRaises(ValueError):
            summarize([dict(row, ssid="PRIVATE")], "esp8266")


if __name__ == "__main__":
    unittest.main(verbosity=2)
