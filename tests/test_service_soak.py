"""Synthetic full-day observation coverage and fail-closed checks."""
import sys
import unittest
from tempfile import TemporaryDirectory
from types import SimpleNamespace
from unittest.mock import MagicMock, patch
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from service_soak import DAY, INTERVAL, capture, read_log, summarize
import panel_soak
from test_observe_services import sample as short_sample


def sample():
    data = short_sample()
    data.update(connected=True, synced=True, miniDisplayReady=True, miniWeatherFresh=True,
                miniAlertError="", miniWeatherError="", contstk=772, tlsGate={"skipped": 3})
    return data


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

    def test_slow_first_read(self):
        clock = [0.0]
        data = sample()
        data.update(miniCryptoHttp=200, miniCryptoError="")

        def advance(seconds):
            clock[0] += seconds

        def read(client, host):
            advance(2.75 if clock[0] == 0 else 0.1)
            return dict(data, uptime=1000 + int(clock[0]))

        with TemporaryDirectory() as work, patch.dict(sys.modules, {"requests": MagicMock()}), \
                patch("panel_soak.read_status", side_effect=read), \
                patch("panel_soak.time") as timer:
            timer.monotonic.side_effect = lambda: clock[0]
            timer.sleep.side_effect = advance
            args = SimpleNamespace(output=Path(work)/"day.jsonl", host="test", variant="esp8266")

            def collect(args):
                return panel_soak.collect(
                    args.host, args.output, DAY, INTERVAL,
                    lambda status, elapsed: capture(status, args.variant, elapsed))
            rows = collect(args)
            self.assertEqual(read_log(args.output), rows)
            self.assertEqual(rows[0]["elapsed"], 0)
            self.assertEqual(rows[-1]["elapsed"], DAY)
            self.assertEqual(summarize(rows, args.variant)["status"], "OBSERVED_GATES_PASS")
            with self.assertRaises(FileExistsError):
                collect(args)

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

    def test_hourly_fiat(self):
        rows = series()
        for row in rows:
            row["status"]["services"]["currency"]["age_sec"] = row["elapsed"] % 3600 + 42
        report = summarize(rows, "esp8266")
        self.assertEqual(report["status"], "OBSERVED_GATES_PASS")
        bank = report["refresh"]["currency"]
        self.assertEqual(bank["observed_refreshes"], 25)
        self.assertEqual(bank["longest_observed_refresh_gap_sec"], 3600)
        self.assertEqual(bank["handshake_ms"], {"p50": 900, "p95": 900})
        for row in rows[12:24]:
            row["status"]["services"]["currency"]["age_sec"] += 3600
        self.assertEqual(summarize(rows, "esp8266")["status"], "INCOMPLETE")

    def test_distinct_updates(self):
        rows = series()
        rows[1]["status"]["services"]["crypto"].update(age_sec=342, elapsed_ms=9999)
        report = summarize(rows, "esp8266")["refresh"]["crypto"]
        self.assertEqual(report["observed_refreshes"], 288)
        self.assertEqual(report["elapsed_ms"]["p95"], 1000)

    def test_invalid_rate_receipt(self):
        for name, patch in (("crypto", dict(age_sec=900)), ("currency", dict(age_sec=10800)),
                            ("currency", dict(bytes=0)), ("currency", dict(age_sec=1001))):
            rows = series()
            rows[0]["status"]["services"][name].update(patch)
            self.assertEqual(summarize(rows, "esp8266")["status"], "INCOMPLETE")

    def test_health(self):
        rows = series()
        rows[-1]["health"]["skipped"] = 5
        report = summarize(rows, "esp8266")
        self.assertEqual(report["health"]["tls_skips_delta"], 2)
        self.assertEqual(report["health"]["min_cont_stack"], 772)
        status = sample()
        status.update(miniWeatherError="PRIVATE", miniDisplayReady=False)
        rows[0] = capture(status, "esp8266", 0)
        self.assertNotIn("PRIVATE", str(rows[0]))
        report = summarize(rows, "esp8266")
        self.assertEqual(report["status"], "INCOMPLETE")
        self.assertEqual(report["health"]["failures"]["miniDisplayReady"], 1)
        self.assertEqual(report["health"]["failures"]["weather_error_clear"], 1)
        rows[0]["health"]["miniDisplayReady"] = 1
        with self.assertRaises(ValueError):
            summarize(rows, "esp8266")

    def test_missing_health(self):
        rows = series()
        del rows[0]["health"]
        with self.assertRaises(ValueError):
            summarize(rows, "esp8266")
        for row in rows[1:]:
            del row["health"]
        report = summarize(rows, "esp8266")
        self.assertIsNone(report["health"])
        self.assertEqual(report["status"], "INCOMPLETE")

    def test_identity(self):
        rows = series()
        rows[-1]["status"]["version"] = "0.6.0-rc7"
        with self.assertRaises(ValueError):
            summarize(rows, "esp8266")


if __name__ == "__main__":
    unittest.main(verbosity=2)
