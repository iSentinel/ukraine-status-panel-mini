#!/usr/bin/env python3
"""Host test for tools/wifi_log_check.py: the series plan, the checks of
one run and the exit code, with the panel replaced by a stand-in (no
network is used)."""

import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import wifi_log_check as check  # noqa: E402

OLD = ["b1 +0s boot 4", "b1 +600s restart 1"]
CRASH = {"reason": "Exception", "epc": "0x40201234"}


class FakePanel:
    """Gives the status before and after one restart, in that order."""

    def __init__(self, before, after):
        self.answers = [before, after]

    def read(self, host, auth):
        """Stand-in for ota_upload.read_status()."""
        if len(self.answers) > 1:
            return self.answers.pop(0)
        return self.answers[0]


def status(uptime, lines, build="abc1234", crash=None):
    """A minimal /api/status answer of a journal build."""
    answer = {"uptime": uptime, "build": build, "wifiLog": lines}
    if crash is not None:
        answer["lastCrash"] = crash
    return answer


def run_once(before, after, kind="restart", image=None, expect_reset=False):
    """One run of the script against the stand-in panel."""
    panel = FakePanel(before, after)
    with mock.patch.object(
        check, "read_status", panel.read
    ), mock.patch.object(check, "start_restart"), mock.patch.object(
        check.time, "sleep"
    ):
        return check.one_run("panel", None, kind, image, expect_reset)


class PlanTest(unittest.TestCase):
    def test_updates_take_the_images_in_turn(self):
        a, b = Path("a.bin"), Path("b.bin")
        runs = check.plan_runs(3, 1, [a, b])
        expected = [("flash", a), ("flash", b), ("flash", a)]
        self.assertEqual(runs, expected + [("restart", None)])

    def test_updates_need_an_image(self):
        with self.assertRaises(ValueError):
            check.plan_runs(1, 0, [])


class GoodRunTest(unittest.TestCase):
    def test_journal_kept_across_a_restart(self):
        new = OLD + ["b2 +0s boot 4", "b2 +33s ap 1", "b2 +90s ip 3"]
        record = run_once(status(600, OLD), status(100, new))
        self.assertEqual(record["problems"], [])
        self.assertTrue(record["setup_mode"])

    def test_new_boot_only_after_layout_change(self):
        new = ["b0 +0s boot 4", "b0 +2s found 9", "b0 +5s ip 3"]
        record = run_once(status(600, OLD), status(90, new), expect_reset=True)
        self.assertEqual(record["problems"], [])

    def test_crash_record_kept(self):
        new = OLD + ["b2 +0s boot 4"]
        record = run_once(
            status(600, OLD, crash=CRASH), status(100, new, crash=dict(CRASH))
        )
        self.assertEqual(record["problems"], [])

    def test_update_to_the_build_in_the_image(self):
        with TemporaryDirectory() as folder:
            image = Path(folder) / "b.bin"
            image.write_bytes(b"\x00\x00def5678\x00\x00")
            new = OLD + ["b2 +0s boot 4"]
            record = run_once(
                status(600, OLD),
                status(50, new, "def5678"),
                kind="flash",
                image=image,
            )
        self.assertEqual(record["problems"], [])


class RecordTest(unittest.TestCase):
    def test_start_reason_and_build_before(self):
        before = status(600, OLD, "aaa1111")
        after = dict(
            status(50, OLD + ["b2 +0s boot 4"], "aaa1111"),
            miniRestart="update",
            reset="Software/System restart",
        )
        record = run_once(before, after)
        self.assertEqual(record["from_build"], "aaa1111")
        self.assertEqual(record["start_reason"], "update")
        self.assertEqual(record["reset"], "Software/System restart")

    def stopped_line(self, error):
        """Run a series whose first run raises `error`; return the line."""
        argv = ["x", "--host", "panel", "--restarts", "2"]
        with TemporaryDirectory() as folder:
            out = Path(folder) / "runs.jsonl"
            with mock.patch.object(
                sys, "argv", argv + ["--out", str(out)]
            ), mock.patch.object(check, "one_run", side_effect=error):
                self.assertEqual(check.main(), 1)
            lines = out.read_text(encoding="utf-8").splitlines()
        self.assertEqual(len(lines), 1)
        return json.loads(lines[0])

    def test_refused_restart_is_no_slow_join(self):
        line = self.stopped_line(RuntimeError("restart refused: HTTP 401"))
        self.assertIn("error", line)
        self.assertNotIn("not_back", line)

    def test_timeout_is_not_back(self):
        line = self.stopped_line(check.NotBackError("not back"))
        self.assertIn("not_back", line)
        self.assertNotIn("error", line)

    def test_refused_restart_raises_before_waiting(self):
        answer = mock.Mock(status_code=401)
        with mock.patch.object(check.requests, "post", return_value=answer):
            with self.assertRaises(RuntimeError) as caught:
                check.start_restart("panel", None, "restart", None)
        self.assertNotIsInstance(caught.exception, check.NotBackError)

    def test_setup_mode_in_an_earlier_boot_of_the_run(self):
        # The setup-mode retry joined and restarted once more: setup mode
        # is in the boot before the last one, but still in this run.
        new = OLD + [
            "b2 +0s boot 4",
            "b2 +33s ap 1",
            "b2 +200s restart 2",
            "b3 +0s boot 4",
            "b3 +5s ip 3",
        ]
        record = run_once(status(600, OLD), status(10, new))
        self.assertTrue(record["setup_mode"])
        self.assertEqual(record["problems"], [])

    def test_full_journal_pushed_the_old_line_out(self):
        new = ["b2 +%ds disc 4" % i for i in range(30)] + ["b3 +0s boot 4"]
        record = run_once(status(600, OLD), status(10, new))
        self.assertEqual(record["problems"], [])

    def test_run_not_back_is_written_and_stops(self):
        argv = ["x", "--host", "panel", "--restarts", "2"]
        with TemporaryDirectory() as folder:
            out = Path(folder) / "runs.jsonl"
            with mock.patch.object(
                sys, "argv", argv + ["--out", str(out)]
            ), mock.patch.object(
                check, "one_run", side_effect=RuntimeError("not back")
            ):
                self.assertEqual(check.main(), 1)
            lines = out.read_text(encoding="utf-8").splitlines()
        self.assertEqual(len(lines), 1)
        self.assertIn("not back", lines[0])


class FailedRunTest(unittest.TestCase):
    def test_lost_journal(self):
        record = run_once(status(600, OLD), status(100, ["b0 +0s boot 4"]))
        self.assertIn("lost", record["problems"][0])

    def test_old_line_only_in_the_new_boot_is_not_kept(self):
        new = ["b2 +0s boot 4", OLD[-1]]
        record = run_once(status(600, OLD), status(100, new))
        self.assertIn("lost", record["problems"][0])

    def test_old_entries_after_layout_change(self):
        new = OLD + ["b2 +0s boot 4"]
        record = run_once(status(600, OLD), status(90, new), expect_reset=True)
        self.assertIn("layout change", record["problems"][0])

    def test_no_boot_line(self):
        record = run_once(status(600, OLD), status(100, []))
        self.assertIn("no boot line", record["problems"][0])

    def test_crash_record_changed_or_gone(self):
        new = OLD + ["b2 +0s boot 4"]
        changed = dict(CRASH, epc="0x40209999")
        for after in (status(100, new, crash=changed), status(100, new)):
            record = run_once(status(600, OLD, crash=CRASH), after)
            self.assertIn("crash record", record["problems"][0])

    def test_build_changed_on_restart(self):
        new = OLD + ["b2 +0s boot 4"]
        record = run_once(status(600, OLD), status(100, new, "fff0000"))
        self.assertIn("build changed", record["problems"][0])

    def test_unknown_build(self):
        new = OLD + ["b2 +0s boot 4"]
        for build in ("unknown", None):
            record = run_once(status(600, OLD, build), status(100, new, build))
            self.assertIn("no build id", record["problems"][0])

    def test_update_to_another_build(self):
        with TemporaryDirectory() as folder:
            image = Path(folder) / "b.bin"
            image.write_bytes(b"\x00def5678\x00")
            new = OLD + ["b2 +0s boot 4"]
            record = run_once(
                status(600, OLD),
                status(50, new, "abc1234"),
                kind="flash",
                image=image,
            )
        self.assertIn("is not the one", record["problems"][0])

    def test_missing_or_bad_uptime(self):
        for value in (None, "12", -1, True):
            with self.assertRaises(ValueError):
                check.uptime({"uptime": value})

    def test_build_without_journal_stops(self):
        with self.assertRaises(RuntimeError):
            check.journal({"uptime": 5})


class ExitCodeTest(unittest.TestCase):
    def exit_code(self, records):
        argv = ["wifi_log_check.py", "--host", "panel", "--restarts", "1"]
        with mock.patch.object(sys, "argv", argv), mock.patch.object(
            check, "run_series", return_value=records
        ):
            return check.main()

    def test_failed_check_gives_1(self):
        bad = {
            "kind": "restart",
            "seconds": 40.0,
            "slow": False,
            "problems": ["the crash record changed during this run"],
        }
        self.assertEqual(self.exit_code([bad]), 1)

    def test_slow_join_alone_gives_0(self):
        slow = {
            "kind": "restart",
            "seconds": 400.0,
            "slow": True,
            "problems": [],
        }
        self.assertEqual(self.exit_code([slow]), 0)


if __name__ == "__main__":
    unittest.main()
