"""Exercise soak review without connecting to any device."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from soak_rc import DAY, INTERVAL, METRICS, VERSION, snapshot, summarize


def status():
    """Mock a live ticker and arbitrary private fields."""
    data = dict.fromkeys(METRICS, 1000)
    data.update(fw="USP Mini", version=VERSION, variant="sdc2",
                imageTarget="@USP1:app:sdc2:dual180:S!", miniCryptoHttp=200,
                miniCryptoAgeSec=75, miniCryptoError="", ssid="PRIVATE", ip="PRIVATE")
    return data


class SoakTest(unittest.TestCase):
    def setUp(self):
        self.rows = [snapshot(dict(status(), uptime=2000+t), "sdc2", t)
                     for t in range(0, DAY+1, INTERVAL)]

    def test_complete(self):
        r = summarize(self.rows, "sdc2")
        self.assertEqual((r["status"], r["observed_refreshes"]), ("PASS", 289))
        self.assertNotIn("PRIVATE", str(self.rows))

    def test_incomplete(self):
        for data in (self.rows[:-1], self.rows[:7] + self.rows[8:],
                     [dict(s, fresh=False) for s in self.rows]):
            self.assertEqual(summarize(data, "sdc2")["status"], "INCOMPLETE")
        self.rows[25]["uptime"] = 1
        self.assertEqual(summarize(self.rows, "sdc2")["status"], "INCOMPLETE")

    def test_timing(self):
        rows = [dict(s, miniCryptoHandshakeMs=i, miniCryptoBytes=849)
                for i, s in enumerate(self.rows)]
        result = summarize(rows, "sdc2")
        self.assertEqual(result["handshake_ms"], {"p50": 144, "p95": 274})
        self.assertEqual(result["body_bytes"]["p50"], 849)
        rows[1]["miniCryptoAgeSec"] += 300
        self.assertEqual(summarize(rows, "sdc2")["observed_refreshes"], 288)
        rows[2]["miniCryptoHandshakeMs"] = 1001
        with self.assertRaises(ValueError):
            summarize(rows, "sdc2")

    def test_bad_status(self):
        for edit in (dict(variant="c2"), dict(heap=True), dict(imageTarget=""),
                     dict(version="0.6.0-rc1"), dict(variant=None)):
            with self.assertRaises(ValueError):
                snapshot(dict(status(), **edit), "sdc2", 0)
        for edit in (dict(miniCryptoError="disabled"), dict(miniCryptoAgeSec=0),
                     dict(miniCryptoAgeSec=900), dict(miniCryptoHttp=429)):
            self.assertFalse(snapshot(dict(status(), **edit), "sdc2", 0)["fresh"])
        with self.assertRaises(ValueError):
            summarize(self.rows, "c2")


if __name__ == "__main__":
    unittest.main()
