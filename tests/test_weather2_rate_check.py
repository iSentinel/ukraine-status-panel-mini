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
        # Two requests inside 1.1 s of the log are proven to be too close
        self.assertEqual(self.verdict(log([5, 5.5, 70, 140])), "FAIL")

    def test_counter_jump_over_a_long_hole_is_not_proven(self):
        # Two requests somewhere in 100 s of silence: may be 60 s apart or not
        rows = [row for row in log([5, 120, 190, 260], seconds=330)
                if not 100 <= row["t0"] <= 199]
        report = rate.review(rows)
        self.assertEqual(report["verdict"], "NOT PROVEN", report)

    def test_slow_read_is_a_hole(self):
        # One read took 30 s: its end is close to the next read, but
        # nothing is known about the time inside it
        rows = [row for row in log([5, 68, 131]) if not 80 < row["t0"] < 110]
        slow = next(row for row in rows if row["t0"] == 80)
        slow["t1"] = 109.9
        report = rate.review(rows)
        self.assertEqual(report["verdict"], "NOT PROVEN", report)
        self.assertGreater(report["longest_read_span_s"], 29)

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

    def test_failed_reads_at_the_ends_are_not_coverage(self):
        for silent in (range(0, 30), range(170, 200)):
            rows = log([40, 103, 166] if silent[0] == 0 else [5, 68, 131])
            for index in silent:
                rows[index]["ok"] = False
            report = rate.review(rows)
            self.assertEqual(report["verdict"], "NOT PROVEN", report)
            self.assertGreater(report["unread_at_ends_s"], 29)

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

    def test_requests_before_and_after_a_restart_are_judged_apart(self):
        # 20 s apart, but the panel restarted in between and its counters
        # started again: the rule does not hold across a restart
        rows = log([5, 68, 131, 160, 225, 290], seconds=330)
        for row in rows[150:]:
            row["uptime"] -= 140
            row["requests"] -= 3
            row["alert_good"] -= 15
        report = rate.review(rows)
        self.assertEqual(report["verdict"], "NOT PROVEN", report)
        self.assertEqual(report["restarts"], 1)
        self.assertGreaterEqual(report["shortest_gap_s"][0], 60)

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

    def test_stale_alert_answer_fails(self):
        # Review of #64: this log passed although the alert data was old
        report = rate.review(log([5, 68, 131], alert_good_age=120))
        self.assertEqual(report["verdict"], "FAIL", report)
        self.assertEqual(rate.review(log([5, 68, 131], alert_good_age=60))["verdict"], "FAIL")
        self.assertEqual(rate.review(log([5, 68, 131], alert_good_age=59))["verdict"], "PASS")

    def test_missing_age_is_not_known_and_not_a_pass(self):
        report = rate.review(log([5, 68, 131], alert_good_age=None))
        self.assertIsNone(report["alerts"]["good_age_max_s"])
        self.assertEqual(report["alerts"]["reads_without_good_age"], report["reads_usable"])
        self.assertEqual(report["verdict"], "NOT PROVEN")

    def test_age_missing_in_one_read_is_not_a_pass(self):
        rows = log([5, 68, 131])
        rows[50]["alert_good_age"] = None
        self.assertEqual(rate.review(rows)["verdict"], "NOT PROVEN")

    def test_known_late_check_fails_also_when_another_read_lacks_it(self):
        rows = log([5, 68, 131])
        rows[30]["alert_late_max"] = 25000
        rows[90]["alert_late_max"] = None
        self.assertEqual(rate.review(rows)["verdict"], "FAIL")

    def test_known_stale_answer_fails_also_when_another_read_lacks_it(self):
        rows = log([5, 68, 131])
        rows[30]["alert_good_age"] = 300
        rows[90]["alert_good_age"] = None
        self.assertEqual(rate.review(rows)["verdict"], "FAIL")

    def test_negative_or_fractional_numbers_are_not_known(self):
        for name, value in (("alert_good_age", -1), ("alert_late_max", -5),
                            ("alert_good", -3), ("alert_good", 2.5)):
            report = rate.review(log([5, 68, 131], **{name: value}))
            self.assertEqual(report["verdict"], "NOT PROVEN", (name, value))

    def test_negative_request_counter_is_not_used(self):
        report = rate.review(log([5, 68, 131], requests=-1))
        self.assertEqual((report["reads_usable"], report["verdict"]), (0, "NOT PROVEN"))

    def test_good_alert_count_going_down_fails(self):
        rows = log([5, 68, 131])
        rows[120]["alert_good"] = 1
        self.assertEqual(rate.review(rows)["verdict"], "FAIL")


class DamagedLogTests(unittest.TestCase):
    """A log with broken clock values is refused, not judged."""

    def test_broken_clock_values_are_refused(self):
        for change in ({"t0": float("nan")}, {"t1": float("inf")}, {"t0": None},
                       {"t1": "12"}, {"t0": True}, {"t0": 51.0, "t1": 50.0}):
            rows = log([5, 68, 131])
            rows[50].update(change)
            with self.assertRaises(ValueError, msg=change):
                rate.review(rows)

    def test_rows_out_of_order_are_refused(self):
        rows = log([5, 68, 131])
        rows[40], rows[41] = rows[41], rows[40]
        with self.assertRaises(ValueError):
            rate.review(rows)

    def test_row_that_is_not_an_object_is_refused(self):
        with self.assertRaises(ValueError):
            rate.review(log([5, 68, 131]) + [[1, 2]])

    def test_broken_numbers_of_the_panel_are_not_used(self):
        report = rate.review(log([5, 68, 131], uptime=float("nan")))
        self.assertEqual((report["reads_usable"], report["verdict"]), (0, "NOT PROVEN"))

    def test_damaged_file_gives_exit_code_1(self):
        import tempfile
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "bad.jsonl"
            path.write_text('{"t0": 2, "t1": 1, "ok": true}\n', encoding="utf-8")
            self.assertEqual(rate.main(["--review", str(path)]), 1)


class ArgumentTests(unittest.TestCase):
    """--minutes and --pause must be finite numbers above zero."""

    def test_bad_numbers_are_refused(self):
        import contextlib
        import io
        for option in ("--minutes", "--pause"):
            for value in ("0", "-1", "nan", "inf", "x"):
                with self.assertRaises(SystemExit), contextlib.redirect_stderr(io.StringIO()):
                    rate.parse_args(["--host", "h", "--output", "o", option, value])

    def test_good_numbers_are_taken(self):
        args = rate.parse_args(["--host", "h", "--output", "o", "--pause", "0.5"])
        self.assertEqual((args.pause, args.minutes), (0.5, 12.0))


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
