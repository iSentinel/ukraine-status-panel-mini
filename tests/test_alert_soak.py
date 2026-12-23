#!/usr/bin/env python3
"""Exact candidate alert-day gates and legacy CLI compatibility."""
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import alert_soak as soak
from test_panel_soak import run

BUILD = "a" * 40
BIN = "b" * 64
CONFIG = soak.policy("esp8266", "0.6.1-dev2", BUILD, BIN, "normal", 1000, 60)
ARGS = ["--kind", "alert-day", "--variant", "esp8266", "--version",
        "0.6.1-dev2", "--build", BUILD, "--bin-sha256", BIN,
        "--scenario", "normal", "--max-alert-late-ms", "1000",
        "--max-alert-age-sec", "60"]


def status(i=0):
    """A normal warm, recently booted panel with monotonic counters."""
    return dict(
        fw="USP Mini", **{k: CONFIG[k] for k in soak.IDENTITY},
        uptime=120 + 60 * i, heap=33000, maxblk=25000, lowHeap=12000,
        lowBlk=10000, contstk=948, miniAlertChecks=10 + 5 * i,
        miniAlertGoodChecks=10 + 5 * i, miniAlertGoodAgeSec=10,
        miniAlertLateMaxMs=122, miniAlertLateNowMs=0, miniAlertError="",
        connected=True, synced=True, miniDisplayReady=True, miniSafeMode=False,
        ssid="not evidence", ip="not evidence",
    )


def series():
    """Synthetic 24-hour data, not hardware observations."""
    return [soak.capture(status(i), 60 * i, CONFIG)
            for i in range(soak.MAX_ROWS)]


class AlertSoakTests(unittest.TestCase):
    def test_full_day(self):
        result = soak.summarize(series(), CONFIG)
        self.assertEqual(result["status"], "ALERT_GATES_PASS")
        self.assertEqual(result["alert_started_delta"], 7200)
        self.assertFalse(result["hardware_qualified"])
        self.assertFalse(result["running_bin_verified"])
        self.assertFalse(result["install_authorized"])

    def test_wrong_identity_or_missing_fields(self):
        for key, value in (("build", BUILD + "-dirty"), ("build", "unknown"),
                           ("version", "other"), ("variant", "c2"),
                           ("imageTarget", "other"), ("miniAlertGoodAgeSec", None),
                           ("contstk", True), ("miniAlertError", None)):
            with self.subTest(key=key, value=value):
                bad = status()
                bad[key] = value
                with self.assertRaises(ValueError):
                    soak.capture(bad, 0, CONFIG)

    def test_no_private_fields(self):
        row = soak.capture(status(), 0, CONFIG)
        self.assertNotIn("ssid", row)
        self.assertNotIn("ip", row)

    def test_partial_and_missing_sample(self):
        for rows in (series()[:10], series()[:10] + series()[11:]):
            self.assertEqual(soak.summarize(rows, CONFIG)["status"], "INCOMPLETE")

    def test_stack_and_late_and_health(self):
        for key, value, gate in (("contstk", 899, "stack"),
                                 ("miniAlertLateNowMs", 1001, "alert_lateness"),
                                 ("miniAlertGoodAgeSec", 61, "alert_freshness"),
                                 ("miniSafeMode", True, "health"),
                                 ("lowHeap", 5000, "heap")):
            with self.subTest(key=key):
                rows = series()
                rows[8][key] = value
                if key == "lowHeap":
                    rows[8]["lowBlk"] = 4000
                result = soak.summarize(rows, CONFIG)
                self.assertFalse(result["gates"][gate])

    def test_reboot_counter_regression_and_failure(self):
        rows = series()
        rows[3]["uptime"] = 5
        rows[3]["miniAlertChecks"] = 0
        rows[3]["miniAlertGoodChecks"] = 0
        result = soak.summarize(rows, CONFIG)
        self.assertFalse(result["gates"]["continuity"])
        self.assertGreater(result["counter_regressions"], 0)
        rows = series()
        rows[-1]["miniAlertGoodChecks"] -= 1
        self.assertFalse(soak.summarize(rows, CONFIG)["gates"]["alert_counts"])

    def test_mixed_evidence(self):
        rows = series()
        rows[-1]["evidence"]["bin_sha256"] = "c" * 64
        with self.assertRaises(ValueError):
            soak.summarize(rows, CONFIG)

    def test_review_cli_and_size_bound(self):
        with TemporaryDirectory() as work:
            log = Path(work) / "day.jsonl"
            rows = series()
            log.write_text("".join(json.dumps(r) + "\n" for r in rows))
            code, output = run(ARGS + ["--review", str(log)])
            self.assertEqual(code, 0)
            self.assertEqual(json.loads(output)["samples"], 1441)
            log.write_text(json.dumps(rows[0]) + "\n")
            self.assertEqual(run(ARGS + ["--review", str(log)])[0], 2)
        self.assertEqual(run(ARGS[:-2] + ["--review", "a"])[0], 2)

    def test_fresh_boot_and_no_progress(self):
        rows = series()
        for row in rows:
            row["uptime"] += 600
            row["miniAlertChecks"] = row["miniAlertGoodChecks"] = 10
        result = soak.summarize(rows, CONFIG)
        self.assertFalse(result["gates"]["fresh_boot"])
        self.assertFalse(result["gates"]["alert_counts"])


if __name__ == "__main__":
    unittest.main()
