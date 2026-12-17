#!/usr/bin/env python3
"""Checks of the request rate review (tools/weather2_rate_check.py).

No panel is needed: the logs are written here.
Run: python3 tests/test_weather2_rate_check.py
"""
import sys
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
import weather2_rate_check as rate  # noqa: E402


def log(request_times, seconds=200, pause=1.0, alert_every=10, **changes):
    """Build the log of a panel that started requests at `request_times`.

    One read per `pause` seconds, each taking 0.1 s. `changes` replace
    fields of every row (None removes the value, as an old firmware would).
    """
    rows = []
    for index in range(int(seconds / pause)):
        now = index * pause
        row = {
            "t0": now, "t1": now + 0.1, "ok": True, "uptime": 100 + int(now),
            "requests": sum(1 for moment in request_times if moment <= now),
            "error": "", "alert_checks": int(now // alert_every),
            "alert_good": int(now // alert_every), "alert_good_age": int(now % alert_every),
            "alert_late_max": 1200,
        }
        row.update(changes)
        rows.append(row)
    return rows


class VerdictTests(unittest.TestCase):
    """PASS needs proof; a doubt is NOT PROVEN; a broken rule is FAIL."""

    def verdict(self, rows):
        return rate.review(rows)["verdict"]

    def test_requests_a_minute_apart_pass(self):
        report = rate.review(log([5, 68, 131]))
        self.assertEqual(report["verdict"], "PASS", report["reasons"])
        self.assertEqual(report["requests_seen"], 3)
        self.assertGreaterEqual(report["shortest_gap_s"][0], 60)

    def test_request_every_12_seconds_fails(self):
        # The defect found on a panel: one request per screen switch
        self.assertEqual(self.verdict(log([5, 17, 29, 41])), "FAIL")

    def test_two_requests_between_two_reads_fail(self):
        self.assertEqual(self.verdict(log([5, 5.5, 70, 140])), "FAIL")

    def test_too_few_requests_are_not_a_pass(self):
        for times in ([], [5], [5, 70]):
            self.assertEqual(self.verdict(log(times)), "NOT PROVEN", times)

    def test_gap_around_the_limit_is_not_proven(self):
        # Reads 4 s apart: a real gap of 61 s can only be placed in 57..65.1
        report = rate.review(log([5, 66, 127], pause=4.0))
        self.assertEqual(report["verdict"], "NOT PROVEN", report)

    def test_hole_in_the_log_is_not_a_pass(self):
        rows = [row for row in log([5, 68, 131]) if not 80 <= row["t0"] <= 100]
        self.assertEqual(self.verdict(rows), "NOT PROVEN")

    def test_failed_reads_do_not_count_as_coverage(self):
        rows = log([5, 68, 131])
        for row in rows:
            if 80 <= row["t0"] <= 100:
                row["ok"] = False
        self.assertEqual(self.verdict(rows), "NOT PROVEN")

    def test_restart_is_not_a_pass(self):
        rows = log([5, 68, 131])
        for row in rows[100:]:
            row["uptime"] -= 100
        self.assertEqual(self.verdict(rows), "NOT PROVEN")

    def test_counter_going_down_fails(self):
        rows = log([5, 68, 131])
        rows[150]["requests"] = 0
        self.assertEqual(self.verdict(rows), "FAIL")


class AlertTests(unittest.TestCase):
    """Alert checks must go on; a missing number is "not known"."""

    def test_late_alert_check_fails(self):
        report = rate.review(log([5, 68, 131], alert_late_max=22001))
        self.assertEqual(report["verdict"], "FAIL")

    def test_no_new_valid_alert_answer_fails(self):
        self.assertEqual(rate.review(log([5, 68, 131], alert_good=7))["verdict"], "FAIL")

    def test_missing_alert_numbers_are_not_a_pass(self):
        for name in ("alert_good", "alert_late_max"):
            report = rate.review(log([5, 68, 131], **{name: None}))
            self.assertEqual(report["verdict"], "NOT PROVEN", name)

    def test_missing_age_is_counted_not_guessed(self):
        report = rate.review(log([5, 68, 131], alert_good_age=None))
        self.assertIsNone(report["alerts"]["good_age_max_s"])
        self.assertEqual(report["alerts"]["reads_without_good_age"], report["reads_usable"])
        self.assertEqual(report["verdict"], "PASS")


class ReadTests(unittest.TestCase):
    """One read of the status becomes one row."""

    def test_failed_read_is_written_down(self):
        def refuse(url, timeout):
            raise ConnectionError("no route")
        row = rate.read_once(refuse, "192.0.2.10")
        self.assertFalse(row["ok"])
        self.assertIn("ConnectionError", row["reason"])
        self.assertLessEqual(row["t0"], row["t1"])

    def test_exit_codes(self):
        self.assertEqual(rate.EXIT_CODES, {"PASS": 0, "FAIL": 2, "NOT PROVEN": 3})


if __name__ == "__main__":
    unittest.main()
