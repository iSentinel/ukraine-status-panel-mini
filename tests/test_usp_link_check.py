#!/usr/bin/env python3
"""Check what tools/usp_link_check.py keeps of a panel's status (#436).

Run: python3 tests/test_usp_link_check.py
"""
import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import usp_link_check

STATUS = {"version": "0.6.2-dev2", "uptime": 5000}
DROP = {"at": 4200, "ms": 75000, "addressMs": 900, "reason": 200, "lastReason": 2,
        "fails": 7, "joins": 3, "moves": 0}


def kept(**fields):
    """Return the saved fields of a status with `fields` added."""
    return usp_link_check.selected_metrics(json.dumps({**STATUS, **fields}))


class WifiDropsTests(unittest.TestCase):
    def test_losses_are_kept(self):
        drops = {"count": 1, "longestMs": 75000, "last": [DROP]}
        self.assertEqual(kept(miniWifiDrops=drops)["miniWifiDrops"], drops)

    def test_no_field_differs_from_zero(self):
        self.assertNotIn("miniWifiDrops", kept())
        self.assertEqual(kept(miniWifiDrops={"count": 0})["miniWifiDrops"],
                         {"count": 0, "last": []})

    def test_only_known_numbers(self):
        """Names, addresses and texts never get into the file."""
        drops = {"count": "1", "ssid": "home", "last": [
            {**DROP, "bssid": "aa:bb", "reason": "192.168.1.1"}, "text"]}
        without_reason = {key: DROP[key] for key in DROP if key != "reason"}
        self.assertEqual(kept(miniWifiDrops=drops)["miniWifiDrops"], {"last": [without_reason]})

    def test_the_newest_four(self):
        many = [{"at": number} for number in range(9)]
        self.assertEqual(kept(miniWifiDrops={"last": many})["miniWifiDrops"]["last"], many[-4:])

    def test_unexpected_shapes(self):
        self.assertNotIn("miniWifiDrops", kept(miniWifiDrops=[1]))
        self.assertEqual(kept(miniWifiDrops={"last": 5})["miniWifiDrops"], {"last": []})


if __name__ == "__main__":
    unittest.main()
