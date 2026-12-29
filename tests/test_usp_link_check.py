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


class LinkDiagnosticTests(unittest.TestCase):
    def test_older_panel(self):
        self.assertEqual(kept(), STATUS)

    def test_alert_skip_and_gate_are_distinct(self):
        skip = {"at": 4500, "stage": "pre-trust", "free": 30000, "block": 20000}
        gate = {"free": 33000, "block": 21000, "skipped": 5}
        fields = dict(miniAlertSkip=skip, tlsGate=gate, miniAlertStatus=0,
                      miniAlertRx=8192, miniAlertTls=-1, lowBlk=6200, lowHeap=8072)
        self.assertEqual(kept(**fields), {**STATUS, **fields})
        skip.update(stage="post-trust", goodAfterMs=3100)
        self.assertEqual(kept(**fields)["miniAlertSkip"], skip)

    def test_only_known_types(self):
        raw = kept(miniAlertSkip={"stage": "home", "at": True, "block": 0},
                   tlsGate={"free": False, "block": "123", "skipped": 0},
                   miniAlertRx=True, miniAlertError="private", loopPasses=1.5,
                   connEnds="bad", lowHeap=None, miniLink={"last": "bad"})
        self.assertEqual(raw, {**STATUS, "miniAlertSkip": {"block": 0}, "tlsGate": {"skipped": 0}})
        self.assertEqual(kept(miniAlertSkip=[], tlsGate=0, connEnds={}), STATUS)

    def test_no_ports_or_arbitrary_text(self):
        ends = [{"port": 1234, "awayMs": i, "download": 87, "raw": "secret"} for i in range(6)]
        last = {"at": 4800, "checks": 2, "home": 0, "internet": 1}
        raw = kept(connEnds=ends, loopDownloadsMaxMs=4400, connEndCount=6,
                   miniLink={"last": {**last, "name": "home"}, "state": "suspect"})
        self.assertEqual(raw["connEnds"], [{"awayMs": i, "download": 87} for i in range(4)])
        self.assertEqual(raw["miniLink.last"], last)
        self.assertEqual(raw["miniLink.state"], "suspect")
        self.assertEqual(raw["loopDownloadsMaxMs"], 4400)
        self.assertEqual(raw["connEndCount"], 6)

    def test_invalid_list_entries_and_missing_age(self):
        self.assertEqual(kept(connEnds=[1, None, {"openMs": 0}])["connEnds"], [{"openMs": 0}])
        self.assertEqual(kept(miniLink={"last": {"checks": 1}})["miniLink.last"], {"checks": 1})


if __name__ == "__main__":
    unittest.main()
