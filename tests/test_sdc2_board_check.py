#!/usr/bin/env python3
"""Checks of tools/sdc2_board_check.py without a panel (#553).

Run: python3 tests/test_sdc2_board_check.py
"""
import contextlib
import io
import json
import sys
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch

import requests

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import sdc2_board_check as check  # noqa: E402

STATUS = {"version": "0.7.0", "variant": "sdc2", "ssid": "Home", "ip": "192.168.1.57",
          "uptime": 60, "heap": 90000, "maxblk": 60000, "lowHeap": 70000, "lowBlk": 50000,
          "miniAlertChecks": 5, "miniAlertGoodChecks": 5, "loopWebAnswered": 2}
LOSS = {"at": 100, "ms": 12000, "reason": 200, "joins": 1, "moves": 1}


class Clock:
    """A clock for the script: sleeping only moves the time forward."""

    def __init__(self):
        self.now = 0.0

    def monotonic(self):
        return self.now

    def sleep(self, seconds):
        self.now += seconds


def losses(*items, count=None):
    """Return the status field with these Wi-Fi losses, `count` in all."""
    return {"miniWifiDrops": {"count": count or len(items), "longestMs": 1, "last": list(items)}}


class LoadTests(unittest.TestCase):
    def setUp(self):
        self.clock = Clock()
        for change in (patch.object(check, "time", self.clock),
                       patch.object(check, "ping_once", return_value="reply")):
            change.start()
            self.addCleanup(change.stop)

    def run_load(self, mode, after, seconds=60):
        """Run a load with the made-up closing status `after`."""
        replies = [STATUS] + [after] * (seconds + 1)
        with patch.object(check, "read_status", side_effect=replies):
            return check.load_run(None, "192.168.1.57", mode, seconds)

    def test_idle_only_pings(self):
        result = self.run_load("idle", {**STATUS, "uptime": 120, "miniAlertChecks": 9})
        self.assertEqual(result["pings"], {"sent": 6, "no_reply": 0})
        self.assertEqual(result["reads"], {})
        self.assertEqual(result["during"]["miniAlertChecks"], 4)
        self.assertFalse(result["restarted"])

    def test_no_names_or_addresses(self):
        text = json.dumps(self.run_load("idle", {**STATUS, "uptime": 120}))
        self.assertNotIn("Home", text)
        self.assertNotIn("192.168", text)

    def test_restart_cannot_look_like_better_memory(self):
        result = self.run_load("page", {**STATUS, "uptime": 20, "lowHeap": 99000})
        self.assertTrue(result["restarted"])
        self.assertEqual((result["after"], result["during"]), ({}, {}))

    def test_old_start_is_refused(self):
        with patch.object(check, "read_status", return_value={**STATUS, "uptime": 4000}):
            with self.assertRaisesRegex(ValueError, "restart the panel"):
                check.load_run(None, "192.168.1.57", "idle", 60)

    def test_broken_ping_is_not_a_result(self):
        with patch.object(check, "ping_once", return_value="unavailable"):
            self.assertEqual(check.ping_window("192.168.1.57", 60), {})

    def test_slow_answers_skip_seconds(self):
        """An answer of 2.5 s skips two seconds, and no burst follows."""
        begun = []

        def slow(*_):
            begun.append(self.clock.now)
            self.clock.now += 2.5 if len(begun) == 1 else 0.1

        with patch.object(check, "read_status", side_effect=slow):
            counts = check.read_every_second(None, "192.168.1.57", 6)
        self.assertEqual(begun, [0, 3, 4, 5])
        self.assertEqual(counts, {"sent": 4, "failed": 0, "skipped": 2})

    def test_failed_reads_are_counted(self):
        with patch.object(check, "read_status", side_effect=requests.Timeout):
            counts = check.read_every_second(None, "192.168.1.57", 3)
        self.assertEqual(counts, {"sent": 3, "failed": 3, "skipped": 0})

    def test_closing_read_is_repeated(self):
        with patch.object(check, "read_status", side_effect=[requests.Timeout, STATUS]):
            self.assertEqual(check.read_last(None, "192.168.1.57"), STATUS)


class CompareTests(unittest.TestCase):
    def test_missing_is_not_zero(self):
        result = {"mode": "idle", "seconds": 60, "restarted": False, "after": {"heap": 0}}
        lines = check.comparison([result])
        self.assertTrue(any(line.startswith("Free memory") and line.endswith(" 0")
                            for line in lines))
        self.assertTrue(any(line.startswith("Largest block") and
                            line.endswith("not measured") for line in lines))
        self.assertTrue(any(line.startswith("Wi-Fi losses") and
                            line.endswith("none reported") for line in lines))

    def test_unusable_file(self):
        with TemporaryDirectory() as work:
            path = Path(work) / "x.json"
            path.write_text("[]")
            self.assertEqual(check.main(["compare", str(path)]), 1)


class ReturnTests(unittest.TestCase):
    def see(self, *replies):
        """Give the replies to a new watch; return the rows and the watch."""
        watch, rows = check.ReturnWatch(), []
        for reply in replies:
            rows += watch.see({**STATUS, **reply})
        return rows, watch

    def test_good_alert_after_the_loss(self):
        rows, _ = self.see(
            {"uptime": 95, "miniAlertGoodAgeSec": 3},
            {"uptime": 115, "miniAlertGoodAgeSec": 23, "ssid": "Other", **losses(LOSS)},
            {"uptime": 120, "miniAlertGoodAgeSec": 2, "ssid": "Other", **losses(LOSS)},
            {"uptime": 125, "miniAlertGoodAgeSec": 7, "ssid": "Other", **losses(LOSS)})
        self.assertEqual(len(rows), 1)
        self.assertEqual(rows[0]["goodAlertAtMostSec"], 18)
        self.assertEqual((rows[0]["askedOther"], rows[0]["joinedOther"]), (True, True))
        self.assertFalse(rows[0]["wrongNetwork"])

    def test_driver_joined_the_first_network(self):
        """The fault of the issue: one network asked for, the other joined."""
        rows, _ = self.see({"uptime": 95}, {"uptime": 115, "miniAlertGoodAgeSec": 1,
                                            **losses(LOSS)})
        self.assertTrue(rows[0]["wrongNetwork"])
        self.assertNotIn("Home", json.dumps(rows))

    def test_two_losses_between_reads(self):
        """Only one network name is known, so the join is not judged."""
        rows, _ = self.see({"uptime": 95}, {"uptime": 200, "miniAlertGoodAgeSec": 1,
                                            **losses(LOSS, {**LOSS, "at": 150})})
        self.assertEqual([row["wrongNetwork"] for row in rows], [None, None])
        # The good check at 199 s came after the second loss: it is no result
        # for the first one.
        self.assertEqual([row["goodAlertAtMostSec"] for row in rows], [None, 49])

    def test_next_loss_before_a_good_check(self):
        """A check after the second loss is not counted for the first one."""
        second = {**LOSS, "at": 150}
        rows, _ = self.see({"uptime": 95}, {"uptime": 115, **losses(LOSS)},
                           {"uptime": 200, "miniAlertGoodAgeSec": 5, **losses(LOSS, second)})
        self.assertEqual([(row["at"], row["goodAlertAtMostSec"]) for row in rows],
                         [(100, None), (150, 45)])

    def test_several_checks_between_reads(self):
        """Only the latest check is known: the time is an upper limit."""
        rows, _ = self.see({"uptime": 95}, {"uptime": 175, "miniAlertGoodAgeSec": 2,
                                            **losses(LOSS)})
        self.assertEqual(rows[0]["goodAlertAtMostSec"], 73)

    def test_more_losses_than_the_panel_keeps(self):
        kept = [{**LOSS, "at": at} for at in (300, 320, 340, 360)]
        rows, _ = self.see({"uptime": 95, **losses(LOSS)},
                           {"uptime": 400, "miniAlertGoodAgeSec": 1, **losses(*kept, count=7)})
        self.assertEqual(rows[0], {"missedLosses": 2})
        self.assertEqual([row["at"] for row in rows[1:]], [300, 320, 340, 360])

    def test_earlier_losses_are_left_out(self):
        rows, watch = self.see({"uptime": 300, "miniAlertGoodAgeSec": 1, **losses(LOSS)})
        self.assertEqual((rows, watch.waiting), ([], None))

    def test_restart_ends_the_waiting(self):
        rows, _ = self.see({"uptime": 95}, {"uptime": 115, **losses(LOSS)}, {"uptime": 9})
        self.assertIsNone(rows[0]["goodAlertAtMostSec"])
        self.assertEqual(rows[1], {"restarted": True})

    def test_watch_survives_the_outage(self):
        """Reads without an answer do not end the watch, open rows are saved."""
        clock, rows = Clock(), []
        replies = [{**STATUS, "uptime": 95}, requests.ConnectionError,
                   {**STATUS, "uptime": 115, **losses(LOSS)}]
        with patch.object(check, "time", clock), \
                patch.object(check, "read_status", side_effect=replies):
            check.watch_return(None, "192.168.1.57", 10, rows.append)
        self.assertEqual([row["ms"] for row in rows], [12000])


class OptionTests(unittest.TestCase):
    def test_wrong_options(self):
        good = ["load", "--host", "192.168.1.57", "--mode", "idle", "--output", "x"]
        self.assertEqual(check.parse_args(good).minutes, 30)
        for bad in (["load", "--host", "8.8.8.8", *good[3:]], [*good, "--minutes", "0"], []):
            with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
                check.parse_args(bad)

    def test_file_is_not_overwritten(self):
        with TemporaryDirectory() as work:
            path = Path(work) / "idle.json"
            path.write_text("kept")
            self.assertEqual(check.main(["load", "--host", "192.168.1.57", "--mode", "idle",
                                         "--output", str(path)]), 1)
            self.assertEqual(path.read_text(), "kept")


if __name__ == "__main__":
    unittest.main()
