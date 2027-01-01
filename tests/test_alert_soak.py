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


SDC2 = soak.policy("sdc2", "0.7.0", BUILD, BIN, "normal", 1000, 60)


def loss(number):
    """The Wi-Fi loss `number`: a different length for each."""
    return dict({k: 1 for k in soak.DROP}, ms=1000 * number)


def sdc2_series(losses=lambda i: 0, samples=soak.MAX_ROWS):
    """The same day on an SDC2; losses(i) is the number of losses so far."""
    rows = []
    for i in range(samples):
        text = dict(status(i), **{k: SDC2[k] for k in soak.IDENTITY},
                    contstk=0)
        count = losses(i)
        if count:
            last = range(max(1, count - soak.DROPS_KEPT + 1), count + 1)
            text["miniWifiDrops"] = dict(count=count, longestMs=1,
                                         last=[loss(n) for n in last])
        rows.append(soak.capture(text, 60 * i, SDC2))
    return rows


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

    def test_sdc2_is_not_judged_by_the_limits_of_the_ultra(self):
        """What is not measured or has no limit is told, and is no pass."""
        result = soak.summarize(sdc2_series(), SDC2)
        self.assertEqual(result["gates"]["stack"], soak.NOT_MEASURED)
        self.assertEqual(result["min_cont_stack"], soak.NOT_MEASURED)
        self.assertEqual(result["gates"]["heap"], soak.NO_LIMIT)
        self.assertEqual(result["firmware_low_heap"], 12000)
        self.assertEqual(result["status"], "INCOMPLETE")
        others = {k: v for k, v in result["gates"].items()
                  if k not in ("stack", "heap")}
        self.assertTrue(all(v is True for v in others.values()), others)

    def test_sdc2_without_the_lowest_memory(self):
        """A missing value is accepted for the SDC2 only."""
        text = dict(status(), **{k: SDC2[k] for k in soak.IDENTITY})
        for key in soak.OPTIONAL:
            del text[key]
        result = soak.summarize([soak.capture(text, 0, SDC2)], SDC2)
        self.assertEqual(result["gates"]["heap"], soak.NOT_MEASURED)
        self.assertEqual(result["firmware_low_block"], soak.NOT_MEASURED)
        text.update({k: CONFIG[k] for k in soak.IDENTITY})
        with self.assertRaises(ValueError):
            soak.capture(text, 0, CONFIG)

    def test_sdc2_wifi_losses(self):
        """Losses before the start do not count; unlisted ones do."""
        rows = sdc2_series(lambda i: (2, 2, 3, 9)[min(i, 3)], 6)
        found = soak.summarize(rows, SDC2)["wifi_losses"]
        self.assertEqual((found["count"], found["unlisted"]), (7, 2))
        self.assertEqual(found["unclear"], [])
        self.assertEqual([x["ms"] for x in found["losses"]],
                         [3000, 6000, 7000, 8000, 9000])
        self.assertEqual(found["longest_ms"], 9000)
        self.assertNotIn("wifi_losses", soak.summarize(series(), CONFIG))

    def test_sdc2_wifi_losses_after_a_restart(self):
        """Around a restart nothing is guessed, and the count goes on.

        The uptimes 30 and 40 with 60 seconds between them: the panel
        restarted, although its uptime is higher than before.
        """
        for uptime, after in ((5, 1), (40, 0), (40, 3)):
            with self.subTest(uptime=uptime, after=after):
                rows = sdc2_series(lambda i: (2, after, after + 1)[i], 3)
                for row, seconds in zip(rows, (30, uptime, uptime + 60)):
                    row["uptime"] = seconds
                found = soak.wifi_losses(rows)
                self.assertEqual(found["unclear"],
                                 [dict(elapsed=60, before=2, now=after)])
                self.assertEqual(found["count"], 1)
                self.assertEqual(soak.transitions(rows)[1], 1)

    def test_sdc2_losses_cannot_fall_without_a_restart(self):
        """Such a log is damaged."""
        with self.assertRaises(ValueError):
            soak.wifi_losses(sdc2_series(lambda i: (5, 4)[i], 2))

    def test_sdc2_damaged_log(self):
        """Wrong types in a saved row are refused, not a program error."""
        for bad in (None, 7, [], dict(count=1, last=None),
                    dict(count=1, last=7), dict(count=1, last=[7]),
                    dict(count=1, last=[None]), dict(count=1, last="x"),
                    dict(count=1, last=[["ms"]]), dict(count=1)):
            with self.subTest(bad=bad):
                row = sdc2_series(samples=1)[0]
                row["wifi_drops"] = bad
                with self.assertRaises(ValueError):
                    soak.validate(row, SDC2)

    def test_sdc2_bad_losses(self):
        """Damaged records are refused, other fields are not saved."""
        good = dict(count=1, last=[dict(loss(1), ssid="home")])
        text = dict(status(), **{k: SDC2[k] for k in soak.IDENTITY})
        row = soak.capture(dict(text, miniWifiDrops=good), 0, SDC2)
        self.assertEqual(row["wifi_drops"], dict(count=1, last=[loss(1)]))
        for bad in (None, [], dict(count=1), dict(count=2, last=[loss(1)]),
                    dict(count=1, last=[dict(loss(1), ms="long")]),
                    dict(count=None, last=[]), dict(count=1, last=[7])):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                soak.capture(dict(text, miniWifiDrops=bad), 0, SDC2)


if __name__ == "__main__":
    unittest.main()
