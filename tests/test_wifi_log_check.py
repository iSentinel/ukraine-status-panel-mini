#!/usr/bin/env python3
"""Host test for tools/wifi_log_check.py: the series plan and what one run
records, with the panel replaced by a stand-in (no network is used)."""

from pathlib import Path
import sys
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import wifi_log_check as check


class FakePanel:
    """Gives the status before and after one restart, in that order."""

    def __init__(self, before, after):
        self.answers = [before, after]

    def read(self, host, auth):
        """Stand-in for ota_upload.read_status()."""
        return (
            self.answers.pop(0) if len(self.answers) > 1 else self.answers[0]
        )


def status(uptime, lines, crash=False):
    """A minimal /api/status answer of a journal build."""
    answer = {"uptime": uptime, "version": "0.6.2-dev", "wifiLog": lines}
    if crash:
        answer["lastCrash"] = {"reason": "Exception"}
    return answer


class PlanTest(unittest.TestCase):
    def test_updates_take_the_images_in_turn(self):
        a, b = Path("a.bin"), Path("b.bin")
        runs = check.plan_runs(3, 1, [a, b])
        self.assertEqual(
            runs, [("flash", a), ("flash", b), ("flash", a), ("restart", None)]
        )

    def test_updates_need_an_image(self):
        with self.assertRaises(ValueError):
            check.plan_runs(1, 0, [])


class BootTest(unittest.TestCase):
    def test_only_the_newest_boot(self):
        lines = [
            "b1 +0s boot 4",
            "b1 +33s ap 1",
            "b2 +0s boot 4",
            "b2 +5s ip 3",
        ]
        self.assertEqual(check.this_boot(lines), lines[2:])


class RunTest(unittest.TestCase):
    def run_once(self, before, after, expect_reset=False):
        panel = FakePanel(before, after)
        with mock.patch.object(
            check, "read_status", panel.read
        ), mock.patch.object(check, "start_restart"), mock.patch.object(
            check.time, "sleep"
        ):
            return check.one_run("panel", None, "restart", None, expect_reset)

    def test_journal_kept_across_a_restart(self):
        old = ["b1 +0s boot 4", "b1 +600s restart 1"]
        new = old + ["b2 +0s boot 4", "b2 +33s ap 1", "b2 +90s ip 3"]
        record = self.run_once(status(600, old), status(100, new))
        self.assertTrue(record["journal_kept"] and record["journal_ok"])
        self.assertTrue(record["setup_mode"])
        self.assertFalse(record["crash_before"] or record["crash_after"])

    def test_lost_journal_is_reported(self):
        old = ["b1 +0s boot 4", "b1 +600s restart 1"]
        record = self.run_once(
            status(600, old), status(100, ["b0 +0s boot 4"])
        )
        self.assertFalse(record["journal_kept"] or record["journal_ok"])

    def test_empty_journal_expected_after_layout_change(self):
        old = ["b1 +0s boot 4"]
        record = self.run_once(
            status(600, old), status(100, []), expect_reset=True
        )
        self.assertTrue(record["journal_ok"])

    def test_crash_record_seen_on_both_sides(self):
        lines = ["b1 +0s boot 2"]
        record = self.run_once(
            status(600, lines, True),
            status(100, lines + ["b2 +0s boot 4"], True),
        )
        self.assertTrue(record["crash_before"] and record["crash_after"])

    def test_build_without_journal_stops(self):
        with self.assertRaises(RuntimeError):
            check.journal({"uptime": 5})


if __name__ == "__main__":
    unittest.main()
