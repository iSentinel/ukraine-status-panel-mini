#!/usr/bin/env python3
"""Checks of tools/panel_stress.py (no panel needed)."""
import contextlib
import gzip
import io
import json
import re
import sys
import threading
import time
import unittest
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import panel_stress  # noqa: E402

panel_stress.logger.remove()   # the checks need no log lines


def row(number, uptime, failed=(), heap=30000, alert_ok=True, safe=False):
    """One log row of a round; `uptime` None means no status answer."""
    status = None if uptime is None else {
        "uptime": uptime, "heap": heap, "maxblk": 20000, "lowHeap": 6000,
        "lowBlk": 3000, "contstk": 1200, "miniStackNow": 3000,
        "safe": safe, "alert_ok": alert_ok, "weather_ok": True}
    return {"n": number, "t": 1000 + 3 * number, "failed": list(failed),
            "ms": {"page": 400, "config": 90, "screen": 30, "status": 60 + number},
            "status": status, "criteria": panel_stress.CRITERIA_VERSION}


def run(argv):
    """Run the tool with `argv`; return (exit code, printed text)."""
    out = io.StringIO()
    with contextlib.redirect_stdout(out), \
            contextlib.redirect_stderr(io.StringIO()):
        try:
            code = panel_stress.main(argv)
        except SystemExit as stop:
            code = stop.code
    return code, out.getvalue()


class SummaryTests(unittest.TestCase):
    def test_healthy_run_passes(self):
        report = panel_stress.summarize(
            [row(0, 100), row(1, 103, heap=28000), row(2, 106)])
        self.assertTrue(report["passed"])
        self.assertEqual(report["restarts"], 0)
        self.assertEqual(report["lowest"]["heap"], 28000)
        self.assertEqual(report["requests"]["status"],
                         {"requests": 3, "failed": 0, "slow": 0,
                          "median_ms": 61, "max_ms": 62})

    def test_restart_fails(self):
        report = panel_stress.summarize([row(0, 500), row(1, 503), row(2, 4)])
        self.assertEqual(report["restarts"], 1)
        self.assertFalse(report["passed"])

    def test_safe_mode_fails(self):
        report = panel_stress.summarize([row(0, 10), row(1, 13, safe=True), row(2, 16)])
        self.assertFalse(report["passed"])

    def test_silent_at_the_end_fails(self):
        report = panel_stress.summarize(
            [row(0, 10), row(1, None, failed=["status", "status"])])
        self.assertFalse(report["answered_at_the_end"])
        self.assertFalse(report["passed"])
        self.assertEqual(report["requests"]["status"]["failed"], 2)

    def test_late_answers_do_not_fail(self):
        report = panel_stress.summarize(
            [row(0, 10), row(1, None, failed=["page", "status"]),
             row(2, 16, alert_ok=False), row(3, 19)])
        self.assertTrue(report["passed"])
        self.assertEqual(report["rounds_without_status"], 1)
        self.assertEqual(report["alert_source_errors"], 1)

    def test_failure_reasons_are_counted(self):
        rows = [row(0, 10), row(1, 13, failed=["config"]), row(2, 16, failed=["config", "page"])]
        rows[1]["why"] = {"config": "HTTP 503"}
        rows[2]["why"] = {"config": "HTTP 503", "page": "ConnectionError"}
        report = panel_stress.summarize(rows)
        self.assertEqual(report["failure_reasons"],
                         {"config: HTTP 503": 2, "page: ConnectionError": 1})

    def test_status_reasons_of_a_burst_are_counted(self):
        rows = [row(0, 10), row(1, 13, failed=["status", "status"])]
        rows[1]["why"] = {"status": ["ReadTimeout", "ConnectTimeout"]}
        report = panel_stress.summarize(rows)
        self.assertEqual(report["failure_reasons"],
                         {"status: ReadTimeout": 1,
                          "status: ConnectTimeout": 1})

    def test_alert_error_at_the_end_fails(self):
        report = panel_stress.summarize([row(0, 10), row(1, 13, alert_ok=False)])
        self.assertFalse(report["passed"])


class BusyPanelTests(unittest.TestCase):
    """The panel serves no web request while it waits for a source."""

    def test_busy_time_matches_the_firmware(self):
        # kHandshakeMs + kHttpMs in src/MiniClient.cpp: if the firmware
        # waits longer, the stress test must wait longer too.
        source = (ROOT / "src" / "MiniClient.cpp").read_text(encoding="utf-8")
        limits = [int(re.search(rf"{name} = (\d+);", source).group(1))
                  for name in ("kHandshakeMs", "kHttpMs")]
        self.assertEqual(panel_stress.PANEL_BUSY_SECONDS * 1000, sum(limits))

    def test_status_waits_longer_than_a_busy_panel(self):
        # Round 234 of the 800 ms run: all status requests gave up after
        # 4 s while an alert check held the panel for 14.5 s.
        _, wait = panel_stress.TIMEOUT
        self.assertGreater(wait, panel_stress.PANEL_BUSY_SECONDS)
        self.assertGreater(panel_stress.REQUEST_SECONDS, wait)

    def test_burst_uses_the_long_wait_and_keeps_reasons(self):
        import requests

        def read(client, host, timeout, total_seconds):
            self.assertEqual(timeout, panel_stress.TIMEOUT)
            self.assertEqual(total_seconds, panel_stress.REQUEST_SECONDS)
            if host == "slow":
                raise requests.ReadTimeout()
            return {"uptime": 5}

        with patch("panel_stress.read_status", side_effect=read):
            reasons, _, answers, windows = panel_stress.status_burst(
                None, "slow", 2, 0)
            self.assertEqual((reasons, answers, windows),
                             (["ReadTimeout"] * 2, [], []))
            reasons, _, answers, windows = panel_stress.status_burst(
                None, "ok", 2, 0)
            self.assertEqual((reasons, len(answers), len(windows)), ([], 2, 2))


class BootWindowTests(unittest.TestCase):
    """Restarts are found by comparing uptime with the run's own clock."""

    def test_slow_answers_of_one_boot_share_a_window(self):
        # Both answers waited for a busy panel, one 20 s longer.
        first = panel_stress.boot_window({"uptime": 100}, (50.0, 51.0))
        late = panel_stress.boot_window({"uptime": 120}, (50.0, 71.0))
        kept = panel_stress.health([{"uptime": 100}, {"uptime": 120}],
                                   [first, late])
        self.assertFalse(kept["restart_in_burst"])
        self.assertLessEqual(kept["boot"][0], kept["boot"][1])

    @staticmethod
    def sample(uptime, asked):
        """The status sample of one answer asked at second `asked`."""
        answer = {"uptime": uptime}
        window = panel_stress.boot_window(answer, (asked, asked + 0.5))
        return panel_stress.health([answer], [window])

    def test_restart_between_rounds_with_larger_uptime_is_seen(self):
        # Uptime 10 at second 20, then uptime 30 at second 60: the uptime
        # grew, but by 20 s in 40 s, so the panel started again.
        samples = [self.sample(10, 20.0), self.sample(30, 60.0)]
        self.assertEqual(panel_stress.restarts_seen(samples), 1)

    def test_windows_that_only_overlap_two_by_two_are_a_restart(self):
        # Boot windows [8.5, 11], [10, 12.5], [11.5, 14]: each one
        # meets the one before, but no boot time is shared by all three.
        samples = [self.sample(10, 20.0), self.sample(10, 21.5),
                   self.sample(10, 23.0)]
        self.assertEqual(panel_stress.restarts_seen(samples), 1)

    def test_one_boot_over_a_long_run_is_no_restart(self):
        samples = [self.sample(100 + 3 * n, 3.0 * n) for n in range(600)]
        self.assertEqual(panel_stress.restarts_seen(samples), 0)

    def test_old_logs_without_windows_still_count_uptime(self):
        rows = [row(0, 500), row(1, 3)]
        for one in rows:
            del one["criteria"]
        report = panel_stress.summarize(rows)
        self.assertEqual(report["restarts"], 1)
        self.assertEqual(report["criteria_versions"], [1])


class SlowServerTests(unittest.TestCase):
    """Real HTTP answers that are late or trickle in (a local server)."""

    @classmethod
    def setUpClass(cls):
        cls.server = ThreadingHTTPServer(("127.0.0.1", 0), SlowHandler)
        cls.thread = threading.Thread(target=cls.server.serve_forever,
                                      daemon=True)
        cls.thread.start()
        cls.base = f"http://127.0.0.1:{cls.server.server_port}"

    @classmethod
    def tearDownClass(cls):
        cls.server.shutdown()
        cls.server.server_close()

    def ask(self, path, timeout=(1, 2), total=1.0, max_bytes=None):
        import requests

        with requests.Session() as client, \
                patch.object(panel_stress, "TIMEOUT", timeout), \
                patch.object(panel_stress, "REQUEST_SECONDS", total):
            return panel_stress.timed(lambda: panel_stress.fetch(
                client, "GET", self.base + path, max_bytes=max_bytes))

    def test_large_packed_page_fits_its_own_budget(self):
        # Issue 51: the page is sent packed, but unpacked it is larger
        # than MAX_ANSWER; the page budget must still take it.
        ok, _, size = self.ask("/big-page", total=5,
                               max_bytes=panel_stress.MAX_PAGE)
        self.assertTrue(ok)
        self.assertEqual(size, BIG_PAGE_BYTES)

    def test_large_page_fails_the_small_budget(self):
        ok, _, why = self.ask("/big-page", total=5)
        self.assertEqual((ok, why), (False, "reply exceeds size budget"))

    def test_packed_page_over_the_page_budget_fails(self):
        # Issue 68: the packed answer is small, but unpacked it is one byte
        # over MAX_PAGE; the page budget counts the unpacked bytes.
        ok, _, why = self.ask("/huge-page", total=5,
                              max_bytes=panel_stress.MAX_PAGE)
        self.assertEqual((ok, why), (False, "reply exceeds size budget"))

    def test_late_headers_within_the_limit_are_slow_not_lost(self):
        ok, ms, size = self.ask("/late-headers")
        self.assertTrue(ok)
        self.assertEqual(size, 2)
        self.assertGreaterEqual(ms, 500)

    def test_late_headers_past_the_total_limit_fail(self):
        ok, _, why = self.ask("/late-headers", total=0.3)
        self.assertEqual((ok, why), (False, "reply exceeds time budget"))

    def test_trickling_body_past_the_total_limit_fails(self):
        # Every piece comes well within the single wait (2 s), but the
        # whole answer takes about 1.6 s: longer than the 1 s limit.
        ok, ms, why = self.ask("/trickle")
        self.assertEqual((ok, why), (False, "reply exceeds time budget"))
        self.assertLess(ms, 1500)

    def test_single_wait_longer_than_timeout_fails(self):
        ok, _, why = self.ask("/late-headers", timeout=(1, 0.2), total=5)
        self.assertEqual((ok, why), (False, "ReadTimeout"))


# Unpacked size of the made-up page of /big-page: more than MAX_ANSWER.
BIG_PAGE_BYTES = 200 * 1024
# Made-up pages of the local server, by path: unpacked size in bytes.
# /huge-page is one byte over MAX_PAGE.
PACKED_PAGES = {"/big-page": BIG_PAGE_BYTES,
                "/huge-page": panel_stress.MAX_PAGE + 1}


class SlowHandler(BaseHTTPRequestHandler):
    """Answers late (/late-headers), in slow pieces (/trickle) or as a
    large packed page (/big-page, /huge-page), like the settings page of
    the panel."""

    def do_GET(self):
        try:
            self.answer()
        except (BrokenPipeError, ConnectionResetError):
            pass   # the test stopped reading, as it should

    def answer(self):
        """Send the answer of self.path, late or in pieces."""
        if self.path in PACKED_PAGES:
            self.send_packed(b"x" * PACKED_PAGES[self.path])
            return
        if self.path == "/late-headers":
            time.sleep(0.5)
        self.send_response(200)
        self.send_header("Content-Length",
                         "8" if self.path == "/trickle" else "2")
        self.end_headers()
        pieces = 8 if self.path == "/trickle" else 1
        for _ in range(pieces):
            self.wfile.write(b"x" * (1 if pieces > 1 else 2))
            self.wfile.flush()
            if pieces > 1:
                time.sleep(0.2)

    def send_packed(self, body):
        """Send `body` packed with gzip, as the panel sends its page."""
        packed = gzip.compress(body)
        self.send_response(200)
        self.send_header("Content-Encoding", "gzip")
        self.send_header("Content-Length", str(len(packed)))
        self.end_headers()
        self.wfile.write(packed)

    def log_message(self, *args):
        """Keep the test output clean."""


class RoundTests(unittest.TestCase):
    def test_screens_and_test_alert_take_turns(self):
        asked = [panel_stress.screen_request(n) for n in range(16)]
        self.assertEqual(asked[0], {"page": "time"})
        self.assertEqual(asked[6], {"test": "alert", "sec": 3})
        self.assertEqual(asked[7], {"page": "fuel"})
        self.assertEqual(asked[8], {"page": "time"})
        self.assertEqual(sum("test" in form for form in asked), 2)

    def timed_rows(self, late_max=(0, 0, 0), late_now=(0, 0, 0)):
        """Three rounds whose status reports the alert check times."""
        rows = [row(0, 100), row(1, 103), row(2, 106)]
        for one, most, now in zip(rows, late_max, late_now):
            one["status"].update(miniAlertLateMaxMs=most, miniAlertLateNowMs=now)
        return rows

    def test_slowest_requests_are_shown(self):
        rows = self.timed_rows(late_max=(0, 4000, 5000))
        rows[1]["status"]["miniWeatherElapsedMs"] = 9000
        rows[2]["status"]["miniWeatherElapsedMs"] = 3000
        report = panel_stress.summarize(rows, strict=True)
        self.assertEqual(report["slowest"]["miniAlertLateMaxMs"], 5000)
        self.assertEqual(report["slowest"]["miniWeatherElapsedMs"], 9000)
        self.assertIsNone(report["slowest"]["miniCryptoMs"])
        self.assertEqual(report["alert_late_max_ms"], 5000)
        self.assertIs(report["alert_checks_on_time"], True)
        self.assertTrue(report["passed"])

    def test_late_alert_check_fails(self):
        limit = panel_stress.ALERT_LATE_LIMIT_MS
        report = panel_stress.summarize(self.timed_rows(late_max=(0, limit + 1, 0)))
        self.assertIs(report["alert_checks_on_time"], False)
        self.assertFalse(report["passed"])

    def test_check_still_waiting_at_the_end_fails(self):
        # No later check ended, so only the waiting time shows the delay.
        limit = panel_stress.ALERT_LATE_LIMIT_MS
        report = panel_stress.summarize(self.timed_rows(late_now=(0, 0, limit + 1)))
        self.assertIs(report["alert_checks_on_time"], False)
        self.assertFalse(report["passed"])

    def test_older_firmware_is_no_evidence(self):
        report = panel_stress.summarize([row(0, 100), row(1, 103)])
        self.assertIsNone(report["alert_late_max_ms"])
        self.assertIsNone(report["alert_checks_on_time"])
        self.assertTrue(report["passed"])

    def test_strict_mode_needs_the_numbers(self):
        report = panel_stress.summarize([row(0, 100), row(1, 103)], strict=True)
        self.assertIs(report["alert_checks_on_time"], False)
        self.assertFalse(report["passed"])

    def test_strict_mode_refuses_broken_numbers(self):
        for bad in (False, True, -1, 1.5, "0", None, 2 ** 32, [0]):
            with self.subTest(value=bad):
                rows = self.timed_rows()
                rows[1]["status"]["miniAlertLateNowMs"] = bad
                strict = panel_stress.summarize(rows, strict=True)
                self.assertIs(strict["alert_checks_on_time"], False)
                self.assertFalse(strict["passed"])
                # Without the strict mode it is no evidence, not on time.
                loose = panel_stress.summarize(rows)
                self.assertIsNone(loose["alert_checks_on_time"])

    def test_strict_mode_needs_every_sample(self):
        rows = self.timed_rows()
        del rows[1]["status"]["miniAlertLateNowMs"]
        report = panel_stress.summarize(rows, strict=True)
        self.assertFalse(report["alert_timing_complete"])
        self.assertFalse(report["passed"])

    def qualify_rows(self, rounds=601, step=3, checks_step=1):
        """A run of `rounds` rounds, `step` s apart, with full evidence."""
        rows = []
        for n in range(rounds):
            one = row(n, 100 + step * n)
            one["t"] = 1000 + step * n
            one["mono"] = float(step * n)
            one["status"].update(miniAlertLateMaxMs=0, miniAlertLateNowMs=0,
                                 miniAlertChecks=10 + checks_step * n,
                                 miniAlertGoodChecks=9 + checks_step * n,
                                 miniAlertGoodAgeSec=2,
                                 alert_times_complete=True,
                                 alert_checks_complete=True,
                                 alert_good_complete=True,
                                 alert_fresh=True,
                                 alert_error_reported=True,
                                 boot=[-100.6, -99.4], boot_complete=True)
            rows.append(one)
        return rows

    def qualify(self, rows):
        """The summary of `rows` as a qualification run."""
        return panel_stress.summarize(rows, qualify=True)

    def test_full_qualification_passes(self):
        report = self.qualify(self.qualify_rows())
        self.assertTrue(report["qualification"]["passed"])
        self.assertTrue(report["passed"])

    def test_short_run_is_no_qualification(self):
        report = self.qualify(self.qualify_rows(rounds=2))
        self.assertFalse(report["qualification"]["checks"]["long_enough"])
        self.assertFalse(report["passed"])
        # The same run still passes as a plain strict stress test.
        self.assertTrue(panel_stress.summarize(
            self.qualify_rows(rounds=2), strict=True)["passed"])

    def test_missing_status_round_is_no_qualification(self):
        rows = self.qualify_rows()
        rows[300]["status"] = None
        report = self.qualify(rows)
        self.assertFalse(report["qualification"]["checks"]["status_every_round"])
        self.assertFalse(report["passed"])

    def test_missing_boot_evidence_is_no_qualification(self):
        # An answer without a valid uptime gives no boot time window: the
        # run cannot show that the panel kept running.
        for broken in ({"boot": None}, {"boot_complete": False},
                       {"boot": [5.0, 1.0]}):
            with self.subTest(broken=broken):
                rows = self.qualify_rows()
                rows[300]["status"].update(broken)
                checks = self.qualify(rows)["qualification"]["checks"]
                self.assertFalse(checks["boot_evidence_complete"])

    def test_answer_without_uptime_leaves_burst_incomplete(self):
        kept = panel_stress.health(
            [{"uptime": 10}, {"heap": 1}],
            [panel_stress.boot_window({"uptime": 10}, (20.0, 20.5)),
             panel_stress.boot_window({"heap": 1}, (20.0, 20.5))])
        self.assertFalse(kept["boot_complete"])

    def test_log_of_old_rules_is_no_qualification(self):
        # The 800 ms run was made with rules version 1: it must be run
        # again, not reviewed again with the new waits.
        rows = self.qualify_rows()
        for one in rows:
            del one["criteria"]
        report = self.qualify(rows)
        self.assertFalse(report["qualification"]["checks"]["criteria_current"])
        self.assertFalse(report["passed"])

    def test_long_gap_is_no_qualification(self):
        rows = self.qualify_rows()
        extra = panel_stress.QUALIFY_GAP_SECONDS + 1
        for one in rows[300:]:
            one["mono"] += extra
        report = self.qualify(rows)
        self.assertEqual(report["qualification"]["largest_gap_seconds"],
                         extra + 3)
        self.assertFalse(report["passed"])

    def test_wall_clock_jump_does_not_count(self):
        # The wall clock jumps an hour; the monotonic times decide.
        rows = self.qualify_rows()
        for one in rows[300:]:
            one["t"] += 3600
        self.assertTrue(self.qualify(rows)["passed"])

    def test_broken_run_clock_is_no_qualification(self):
        for change in ("missing", "back", "round_skipped"):
            with self.subTest(change=change):
                rows = self.qualify_rows()
                if change == "missing":
                    del rows[10]["mono"]
                elif change == "back":
                    rows[10]["mono"] = 1.0
                else:
                    rows[10]["n"] = 11
                report = self.qualify(rows)
                self.assertFalse(report["qualification"]["checks"]["clock_usable"])
                self.assertFalse(report["passed"])

    def test_no_alert_check_is_no_qualification(self):
        report = self.qualify(self.qualify_rows(checks_step=0))
        self.assertFalse(report["qualification"]["checks"]["alert_checks_started"])
        self.assertFalse(report["passed"])

    def test_broken_alert_check_count_is_no_qualification(self):
        for middle in (None, 2, True, -1):
            with self.subTest(middle=middle):
                rows = self.qualify_rows(rounds=601)
                rows[0]["status"]["miniAlertChecks"] = 10
                rows[300]["status"]["miniAlertChecks"] = middle
                report = self.qualify(rows)
                self.assertFalse(
                    report["qualification"]["checks"]["alert_checks_started"])
                self.assertFalse(report["passed"])

    def test_unhealthy_run_is_no_qualification(self):
        for problem in ("safe", "restart", "alert_error"):
            with self.subTest(problem=problem):
                rows = self.qualify_rows()
                if problem == "safe":
                    rows[200]["status"]["safe"] = True
                elif problem == "restart":
                    rows[200]["status"]["uptime"] = 1
                else:
                    rows[-1]["status"]["alert_ok"] = False
                report = self.qualify(rows)
                self.assertFalse(
                    report["qualification"]["checks"]["stress_test_passed"])
                self.assertFalse(report["qualification"]["passed"])
                self.assertFalse(report["passed"])

    def test_burst_keeps_the_largest_delay(self):
        merged = panel_stress.merged_evidence([
            {"miniAlertLateMaxMs": 0, "miniAlertLateNowMs": 100, "miniAlertChecks": 5},
            {"miniAlertLateMaxMs": 0, "miniAlertLateNowMs": 9000, "miniAlertChecks": 5}])
        self.assertEqual(merged["miniAlertLateNowMs"], 9000)
        self.assertEqual(merged["miniAlertChecks"], 5)

    def test_burst_marks_missing_evidence(self):
        merged = panel_stress.merged_evidence([
            {"miniAlertLateNowMs": 100}, {"miniAlertLateNowMs": True}])
        self.assertEqual(merged["miniAlertLateNowMs"], 100)
        self.assertIsNone(merged["miniAlertLateMaxMs"])
        self.assertFalse(merged["alert_times_complete"])
        self.assertFalse(merged["alert_checks_complete"])

    def test_late_check_beside_broken_answer_fails_in_both_modes(self):
        limit = panel_stress.ALERT_LATE_LIMIT_MS
        for broken in (None, True):
            with self.subTest(broken=broken):
                answers = [{"uptime": 50, "miniAlertLateMaxMs": 0,
                            "miniAlertLateNowMs": limit + 3000,
                            "miniAlertChecks": 3},
                           {"uptime": 50, "miniAlertLateMaxMs": 0,
                            "miniAlertLateNowMs": broken, "miniAlertChecks": 3}]
                rows = [row(0, 40), row(1, 50)]
                rows[1]["status"] = panel_stress.health(answers)
                for strict in (False, True):
                    report = panel_stress.summarize(rows, strict=strict)
                    self.assertIs(report["alert_checks_on_time"], False)
                    self.assertFalse(report["passed"])

    def test_later_answer_in_a_burst_is_not_hidden(self):
        kept = panel_stress.health([
            {"uptime": 500, "heap": 30000, "miniSafeMode": False, "miniAlertError": ""},
            {"uptime": 3, "heap": 9000, "miniSafeMode": True,
             "miniAlertError": "timeout"}])
        self.assertTrue(kept["safe"])
        self.assertFalse(kept["alert_ok"])
        self.assertEqual((kept["uptime"], kept["heap"]), (3, 9000))

    def test_health_keeps_no_names(self):
        kept = panel_stress.health([{
            "uptime": 5, "heap": 1, "ssid": "Home", "ip": "192.0.2.1",
            "miniAlertError": "", "miniWeatherError": "timeout",
            "miniSafeMode": False}])
        self.assertNotIn("ssid", kept)
        self.assertNotIn("ip", kept)
        self.assertEqual((kept["alert_ok"], kept["weather_ok"], kept["safe"]),
                         (True, False, False))


def nopower_answer(uptime, checks=5, error=""):
    """A status answer shaped like one of usp_mini_release_nopower.

    A build without the power schedule (USP_MINI_POWER 0) sends no
    miniPower* fields at all (statusPower in src/WebPortal.cpp).
    """
    return {"uptime": uptime, "heap": 30000, "maxblk": 20000,
            "lowHeap": 6000, "lowBlk": 3000, "contstk": 1200,
            "miniStackNow": 3000, "miniSafeMode": False,
            "miniAlertError": error, "miniWeatherError": "",
            "miniAlertLateMaxMs": 0, "miniAlertLateNowMs": 0,
            "miniAlertChecks": checks, "miniAlertGoodChecks": checks,
            "miniAlertGoodAgeSec": 3, "miniAlertElapsedMs": 900,
            "miniAlertHandshakeMs": 400, "miniWeatherElapsedMs": 800,
            "miniWeatherHandshakeMs": 300, "miniCryptoMs": 500,
            "miniCurrencyMs": 600}


class StatusShapeTests(unittest.TestCase):
    def nopower_rows(self, rounds=601, answers=3):
        """A qualification run of a NoPower panel, built by health()."""
        rows = []
        for n in range(rounds):
            one = row(n, 100 + 3 * n)
            one["mono"] = float(3 * n)
            answer = nopower_answer(100 + 3 * n, 10 + n)
            window = panel_stress.boot_window(answer, (3.0 * n, 3.0 * n + 1))
            one["status"] = panel_stress.health([answer] * answers,
                                                [window] * answers)
            rows.append(one)
        return rows

    def test_nopower_build_passes_strict_and_qualify(self):
        rows = self.nopower_rows()
        self.assertTrue(rows[0]["status"]["alert_times_complete"])
        self.assertIsNone(rows[0]["status"]["miniPowerElapsedMs"])
        self.assertTrue(panel_stress.summarize(rows, strict=True)["passed"])
        report = panel_stress.summarize(rows, qualify=True)
        self.assertTrue(report["qualification"]["passed"], report)

    def test_log_of_the_first_timing_tool_passes_strict(self):
        # Rows as the tool of 0.6.1 before qualification wrote them: the
        # alert check times, no completeness flags, no alert check count.
        rows = [row(n, 100 + 3 * n) for n in range(3)]
        for one in rows:
            one["status"].update(miniAlertLateMaxMs=0, miniAlertLateNowMs=0)
        self.assertTrue(panel_stress.summarize(rows, strict=True)["passed"])
        # It has no alert check count and no clock, so it cannot qualify.
        self.assertFalse(panel_stress.summarize(rows, qualify=True)["passed"])

    def test_strict_timing_does_not_need_the_check_count(self):
        answers = [nopower_answer(50)]
        del answers[0]["miniAlertChecks"]
        rows = [row(0, 40), row(1, 50)]
        rows[1]["status"] = panel_stress.health(answers)
        rows[0]["status"] = panel_stress.health(answers)
        self.assertFalse(rows[1]["status"]["alert_checks_complete"])
        self.assertTrue(panel_stress.summarize(rows, strict=True)["passed"])

    def test_answer_without_the_count_is_no_qualification(self):
        rows = self.nopower_rows()
        answers = [nopower_answer(400, 200), nopower_answer(400, 200)]
        del answers[1]["miniAlertChecks"]
        rows[100]["status"] = panel_stress.health(answers)
        report = panel_stress.summarize(rows, qualify=True)
        self.assertFalse(
            report["qualification"]["checks"]["alert_checks_started"])

    def test_restart_inside_the_first_burst_is_seen(self):
        rows = self.nopower_rows()
        rows[0]["status"] = panel_stress.health(
            [nopower_answer(900), nopower_answer(2)],
            [panel_stress.boot_window(nopower_answer(900), (1.0, 2.0)),
             panel_stress.boot_window(nopower_answer(2), (1.0, 3.0))])
        report = panel_stress.summarize(rows)
        self.assertEqual(report["restarts"], 1)
        self.assertFalse(report["passed"])

    def test_alert_error_must_be_text(self):
        for error in (None, "missing", 0, False, ["x"]):
            with self.subTest(error=error):
                rows = self.nopower_rows()
                answer = nopower_answer(400, 200)
                if error == "missing":
                    del answer["miniAlertError"]
                else:
                    answer["miniAlertError"] = error
                rows[100]["status"] = panel_stress.health([answer])
                report = panel_stress.summarize(rows, qualify=True)
                self.assertFalse(
                    report["qualification"]["checks"]["alert_error_reported"])
                self.assertFalse(report["passed"])
        # An empty text is an explicit "no error".
        kept = panel_stress.health([nopower_answer(5, error="")])
        self.assertTrue(kept["alert_ok"] and kept["alert_error_reported"])
        # A broken error value counts as an error, not as "no error".
        self.assertFalse(
            panel_stress.health([nopower_answer(5, error=0)])["alert_ok"])

    def test_broken_clock_values_are_refused(self):
        for change, value in (("mono", float("inf")), ("mono", float("nan")),
                              ("mono", True), ("n", True), ("n", 10.0),
                              ("n", "10"), ("n", None)):
            with self.subTest(change=change, value=value):
                rows = self.nopower_rows()
                if change == "n" and value is True:
                    rows = rows[:2]   # True would equal 1 here
                    rows[1]["n"] = True
                else:
                    rows[10][change] = value
                self.assertIsNone(panel_stress.run_clock(rows))


def fresh_answer(t, good, age, error=""):
    """A status answer at second `t` of a run, one alert check per 10 s,
    with `good` valid alert answers and `age` (None: left out)."""
    answer = nopower_answer(100 + t, checks=10 + t // 10, error=error)
    answer.update(miniAlertGoodChecks=good, miniAlertGoodAgeSec=age)
    if age is None:
        del answer["miniAlertGoodAgeSec"]
    return answer


def gap_answers(start, end, seconds=1801):
    """One answer per second; alert checks start every 10 s, but from
    second `start` to `end` none of them works ("TLS heap after trust")
    and the valid answer count stops while its age grows."""
    answers, good, last = [], 9, 0
    for t in range(seconds):
        failing = start <= t < end
        if t % 10 == 0 and not failing:
            good, last = good + 1, t
        error = "TLS heap after trust" if failing else ""
        answers.append(fresh_answer(t, good, t - last, error))
    return answers


def rows_of(answers):
    """Log rows, one round per second, each with one status answer."""
    rows = []
    for n, answer in enumerate(answers):
        one = row(n, answer["uptime"])
        one["mono"] = float(n)
        window = panel_stress.boot_window(answer, (float(n), n + 0.5))
        one["status"] = panel_stress.health([answer], [window])
        rows.append(one)
    return rows


class FreshnessTests(unittest.TestCase):
    def qualify(self, answers):
        """The qualification summary of a run with these answers."""
        return panel_stress.summarize(rows_of(answers), qualify=True)

    def test_healthy_run_passes(self):
        report = self.qualify(gap_answers(0, 0))
        self.assertTrue(report["passed"], report["qualification"])
        self.assertEqual(report["alert_good_age_max_s"], 9)
        self.assertEqual(report["alert_checks_started"], 180)
        self.assertEqual(report["alert_answers_good"], 180)

    def test_long_gap_without_valid_answers_fails(self):
        # Checks start on time, the run recovers at 720 s and ends with no
        # error, but for 219 s no alert answer worked (PR #117).
        report = self.qualify(gap_answers(510, 720))
        checks = report["qualification"]["checks"]
        self.assertFalse(checks["alert_answers_fresh"])
        self.assertTrue(checks["alert_checks_started"])
        self.assertTrue(checks["alert_answers_grew"])
        self.assertTrue(checks["alert_checks_on_time"])
        self.assertEqual(report["alert_good_age_max_s"], 219)
        self.assertEqual(report["alert_answers_good"], 159)
        self.assertFalse(report["passed"])
        # The plain stress test, without --qualify, keeps its old verdict.
        self.assertTrue(panel_stress.summarize(rows_of(
            gap_answers(510, 720)))["passed"])

    def test_age_limit(self):
        for age, passed in ((59, True), (60, False)):
            with self.subTest(age=age):
                answers = gap_answers(0, 0)
                answers[900]["miniAlertGoodAgeSec"] = age
                self.assertIs(self.qualify(answers)["passed"], passed)

    def test_broken_or_missing_age_fails(self):
        for age in (None, True, -1, "5", 2 ** 32):
            with self.subTest(age=age):
                answers = gap_answers(0, 0)
                answers[900]["miniAlertGoodAgeSec"] = age
                if age is None:
                    del answers[900]["miniAlertGoodAgeSec"]
                checks = self.qualify(answers)["qualification"]["checks"]
                self.assertFalse(checks["alert_answers_fresh"])

    def burst_verdict(self, answers):
        """The freshness check of a healthy run with one burst replaced."""
        rows = rows_of(gap_answers(0, 0))
        rows[900]["status"] = panel_stress.health(answers)
        report = panel_stress.summarize(rows, qualify=True)
        return report["qualification"]["checks"]["alert_answers_fresh"]

    def test_answer_of_a_burst_without_age_fails(self):
        self.assertFalse(self.burst_verdict(
            [fresh_answer(900, 99, 2), fresh_answer(900, 99, None)]))

    def test_mixed_bursts_are_judged_per_answer(self):
        # Review of PR #124: after the first valid answer the burst holds
        # one answer without the age (still allowed) and one with it.
        early = fresh_answer(0, 0, None)
        early["uptime"] = 20
        later = fresh_answer(0, 1, 0)
        later["uptime"] = 21
        self.assertTrue(self.burst_verdict([early, later]))
        # Two answers without the age: the second is past the allowance.
        first, second = fresh_answer(0, 0, None), fresh_answer(0, 0, None)
        first["uptime"] = panel_stress.FIRST_ANSWER_SECONDS - 1
        second["uptime"] = panel_stress.FIRST_ANSWER_SECONDS
        self.assertFalse(self.burst_verdict([first, second]))

    def test_alerts_off_fail(self):
        # With alerts off the panel sends no age and no valid answers come.
        answers = [fresh_answer(t, 0, None) for t in range(1801)]
        checks = self.qualify(answers)["qualification"]["checks"]
        self.assertFalse(checks["alert_answers_fresh"])
        self.assertFalse(checks["alert_answers_grew"])

    def test_missing_age_before_the_first_answer(self):
        for first, passed in ((60, True),
                              (panel_stress.FIRST_ANSWER_SECONDS + 1, False)):
            with self.subTest(first=first):
                answers = gap_answers(0, 0)
                for t, answer in enumerate(answers):
                    answer["uptime"] = t   # the run starts at a restart
                    if t < first:
                        answer.update(miniAlertGoodChecks=0)
                        del answer["miniAlertGoodAgeSec"]
                self.assertIs(self.qualify(answers)["passed"], passed)

    def test_valid_answer_count_reset_fails(self):
        answers = gap_answers(0, 0)
        for answer in answers[900:]:
            answer["miniAlertGoodChecks"] -= 50
        report = self.qualify(answers)
        self.assertFalse(
            report["qualification"]["checks"]["alert_answers_grew"])
        self.assertIsNone(report["alert_answers_good"])


class CommandLineTests(unittest.TestCase):
    def test_wrong_arguments(self):
        for argv in ([], ["--host", "a"], ["--review", "a", "--host", "b"],
                     ["--host", "a", "--output", "b", "--minutes", "0"],
                     ["--host", "a", "--output", "b", "--burst", "9"]):
            self.assertEqual(run(argv)[0], 2)

    def test_review_of_a_saved_log(self):
        with TemporaryDirectory() as folder:
            log = Path(folder) / "stress.jsonl"
            log.write_text("".join(json.dumps(r) + "\n" for r in
                                   (row(0, 10), row(1, 13))), encoding="utf-8")
            code, text = run(["--review", str(log)])
            self.assertEqual(code, 0)
            self.assertTrue(json.loads(text)["passed"])
            # The same log of an older firmware has no alert check times.
            self.assertEqual(run(["--review", str(log), "--strict-timing"])[0], 2)
            log.write_text("not a log\n", encoding="utf-8")
            self.assertEqual(run(["--review", str(log)])[0], 1)

    def test_infinite_time_in_a_log_gives_standard_json(self):
        rows = [row(n, 10 + 3 * n) for n in range(3)]
        for n, one in enumerate(rows):
            one["mono"] = float(3 * n)
        with TemporaryDirectory() as folder:
            log = Path(folder) / "stress.jsonl"
            text = "".join(json.dumps(r) + "\n" for r in rows)
            log.write_text(text.replace('"mono": 6.0', '"mono": Infinity'),
                           encoding="utf-8")
            code, printed = run(["--review", str(log), "--qualify"])
            self.assertEqual(code, 2)
            self.assertNotIn("Infinity", printed)
            json.loads(printed, parse_constant=self.fail)

    def test_existing_output_is_kept(self):
        with TemporaryDirectory() as folder:
            log = Path(folder) / "old.jsonl"
            log.write_text("keep me\n", encoding="utf-8")
            code, _ = run(["--host", "192.0.2.1", "--output", str(log),
                           "--minutes", "1"])
            self.assertEqual(code, 1)
            self.assertEqual(log.read_text(encoding="utf-8"), "keep me\n")


if __name__ == "__main__":
    unittest.main()
