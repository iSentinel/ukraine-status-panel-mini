"""Version-specific weather admission evidence and failure attribution."""
import unittest

from test_service_soak import sample
from service_soak import WEATHER_VERSION, capture, summarize


def weather_sample():
    """Create one synthetic dev13 observation."""
    data = sample()
    data.update(version=WEATHER_VERSION, miniWeatherTlsAdmission=dict(
        stage="admitted", profile="x1", roots=1, preFree=30600, preBlock=17000,
        preNeed=29012, blockNeed=6400, postFree=29100, postBlock=16000, postNeed=26964))
    return data


class WeatherReview(unittest.TestCase):
    def test_versions(self):
        for version in ("0.6.0-dev11", "0.6.0-dev12"):
            row = capture(dict(sample(), version=version), "esp8266", 0, version)
            self.assertIsNone(summarize([row], "esp8266", version)["weather_admission"])
            with self.assertRaises(ValueError):
                summarize([row], "esp8266", WEATHER_VERSION)

    def test_later_versions_same_receipts(self):
        """dev14, its test builds and the 0.6.0 release report the weather
        admission as dev13."""
        for version in (
            "0.6.0-dev14", "0.6.0-dev14-pr19", "0.6.0-dev14-pr19b",
            "0.6.0-dev14-pr19c", "0.6.0-dev14-pr19d",
            "0.6.0-dev14-pr19e", "0.6.0",
        ):
            data = dict(weather_sample(), version=version)
            row = capture(data, "esp8266", 0, version)
            self.assertIn("weather_gate", row)
            result = summarize([row], "esp8266", version)
            self.assertEqual(result["weather_admission"]["stages"], {"ADMITTED": 1})

    def test_gate(self):
        data = weather_sample()
        first = capture(data, "esp8266", 0, WEATHER_VERSION)
        data.update(miniWeatherStatus=0, miniWeatherBodyBytes=0,
                    miniWeatherHandshakeMs=0, miniWeatherError="TLS heap after trust")
        data["miniWeatherTlsAdmission"].update(
            stage="post-trust", profile="full", roots=4, postFree=26000, postBlock=6000)
        second = capture(dict(data, uptime=data["uptime"]+300), "esp8266", 300, WEATHER_VERSION)
        result = summarize([first, second], "esp8266", WEATHER_VERSION)
        self.assertEqual(result["status"], "INCOMPLETE")
        metrics = result["weather_admission"]
        self.assertEqual(metrics["stages"], {"ADMITTED": 1, "POST_TRUST_RESOURCE": 1})
        self.assertEqual(metrics["free_drop_bytes"]["x1"], {"min": 1500, "max": 1500})
        self.assertEqual(metrics["max_shortfall"], {"heap_bytes": 964, "block_bytes": 400})

    def test_inconsistent(self):
        for change in (dict(roots=4), dict(profile="ye1-x2"), dict(postNeed=26963),
                       dict(stage="post-trust", postFree=25000), dict(private="secret"),
                       dict(preFree=True), dict(postBlock=40000)):
            data = weather_sample()
            data["miniWeatherTlsAdmission"].update(change)
            with self.assertRaises(ValueError):
                capture(data, "esp8266", 0, WEATHER_VERSION)
        row = capture(weather_sample(), "esp8266", 0, WEATHER_VERSION)
        row["weather_gate"]["roots"] = 2
        with self.assertRaises(ValueError):
            summarize([row], "esp8266", WEATHER_VERSION)


if __name__ == "__main__":
    unittest.main()
