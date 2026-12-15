"""Check resource observations without contacting hardware."""
import unittest

from test_weather_soak import weather_sample
from service_soak import WEATHER_VERSION, capture
from review_resource_trend import review


def rows():
    """Create three valid observations with new resource lows."""
    data = weather_sample()
    return [capture(dict(data, uptime=1000+t, lowHeap=heap,
                         lowBlk=block, contstk=stack),
                    "esp8266", t, WEATHER_VERSION)
            for t, heap, block, stack in (
                (0, 7500, 6500, 788),
                (300, 7000, 3504, 768),
                (600, 7000, 3504, 624))]


class TrendTests(unittest.TestCase):
    def test_lows(self):
        result = review(rows())
        self.assertEqual(result["wifi_margin_bytes"], 1880)
        self.assertEqual(result["new_lows"]["lowBlk"][-1],
                         {"elapsed_sec": 300, "bytes": 3504})
        self.assertEqual(result["new_lows"]["contstk"][-1]["bytes"], 624)
        self.assertEqual(result["post_trust_margin_bytes"]["weather"],
                         {"min": 2136, "max": 2136})
        self.assertFalse(result["hardware_qualified"])

    def test_counter_anomaly(self):
        data = rows()
        data[-1]["status"]["lowHeap"] = 8000
        self.assertEqual(review(data)["low_water_increases"]["lowHeap"], 1)

    def test_mixed_version(self):
        data = rows()
        data[-1]["status"]["version"] = "0.6.0-dev11"
        with self.assertRaises(ValueError):
            review(data)


if __name__ == "__main__":
    unittest.main(verbosity=2)
