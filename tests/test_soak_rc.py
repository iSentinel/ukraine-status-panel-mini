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

    def test_sparse_data(self):
        for i, row in enumerate(self.rows):
            row["fresh"] = i in (0, 1, len(self.rows) - 1)
        result = summarize(self.rows, "sdc2")
        self.assertEqual(result["status"], "INCOMPLETE")
        self.assertGreater(result["longest_refresh_gap_sec"], 900)

    def test_device_lows(self):
        sample = dict(status(), variant="esp8266", imageTarget="@USP1:app:esp8266:4m1m:S!",
                      lowHeap=5448, lowBlk=3944, miniStackNow=3280, heap=32248,
                      tlsGate=dict(skipped=3, private="PRIVATE"))
        rows = [snapshot(dict(sample, uptime=2000+t), "esp8266", t)
                for t in range(0, DAY+1, INTERVAL)]
        rows[-1]["tlsSkipped"] = 9
        result = summarize(rows, "esp8266")
        self.assertNotIn("PRIVATE", str(rows))
        self.assertEqual(result["wifi_margin_bytes"], 328)
        self.assertEqual(result["min_heap"], 32248)
        self.assertEqual(result["tls_skips_delta"], 6)
        self.assertEqual(result["status"], "PASS")
        rows[-1]["lowHeap"] = 5119
        self.assertEqual(summarize(rows, "esp8266")["status"], "INCOMPLETE")
        for row in rows:
            del row["lowHeap"]
        self.assertEqual(summarize(rows, "esp8266")["status"], "INCOMPLETE")

    def test_optional_fields(self):
        self.assertIsNone(summarize(self.rows, "sdc2")["wifi_margin_bytes"])
        for edit in (dict(lowHeap=False), dict(lowBlk=-1), dict(tlsGate=None),
                     dict(tlsGate=dict(skipped="3"))):
            with self.assertRaises(ValueError):
                snapshot(dict(status(), **edit), "sdc2", 0)
        self.rows[-1]["miniStackNow"] = True
        with self.assertRaises(ValueError):
            summarize(self.rows, "sdc2")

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
