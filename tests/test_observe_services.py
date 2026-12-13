"""Exercise cross-service observations with synthetic RC10 status receipts."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from observe_services import SERVICES, snapshot, summarize
from test_observe_power_rc7 import fixture


def sample():
    """Create a compact-trust successful receipt with one timed-out service."""
    data = fixture()
    data["version"] = "0.6.0-rc10"
    data["miniPowerTlsAdmission"].update(
        stage="admitted", profile="ye1-x2", roots=2, postFree=29000)
    data.update(miniPowerHttp=200, miniPowerState=1, miniPowerError="")
    for fields in SERVICES.values():
        http, elapsed, handshake, size, age, error = fields
        data.update({http: 200, elapsed: 1000, handshake: 900, size: 700})
        if age:
            data[age] = 42
        if error:
            data[error] = ""
    data.update(miniCryptoHttp=-1, miniCryptoError="PRIVATE timeout")
    return data


class ServicesTest(unittest.TestCase):
    def test_samples_not_requests(self):
        data = sample()
        rows = [snapshot(dict(data, uptime=1000+t), "esp8266", t, "0.6.0-rc10")
                for t in (0, 60)]
        result = summarize(rows, "esp8266", "0.6.0-rc10")
        self.assertEqual(result["services"]["crypto"]["http_observations"], {"-1": 2})
        self.assertEqual(result["services"]["alert"]["http200_without_known_error_samples"], 2)
        self.assertIsNone(result["attempt_count"])
        self.assertFalse(result["hardware_qualified"])
        self.assertNotIn("PRIVATE", str(rows))
        with self.assertRaises(ValueError):
            summarize(rows, "esp8266", "0.6.0-rc9")

    def test_reject_corruption(self):
        data = sample()
        for changes in (dict(miniCryptoBytes=2049), dict(miniAlertStatus=True),
                        dict(miniWeatherHandshakeMs=2000)):
            with self.assertRaises(ValueError):
                snapshot(dict(data, **changes), "esp8266", 0, "0.6.0-rc10")
        row = snapshot(data, "esp8266", 0, "0.6.0-rc10")
        row["services"]["crypto"]["secret"] = "PRIVATE"
        with self.assertRaises(ValueError):
            summarize([row], "esp8266", "0.6.0-rc10")


if __name__ == "__main__":
    unittest.main(verbosity=2)
