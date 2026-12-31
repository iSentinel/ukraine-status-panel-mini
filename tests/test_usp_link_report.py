#!/usr/bin/env python3
"""Checks the report on the link of a panel (tools/usp_link_report.py).

Run: python3 tests/test_usp_link_report.py
"""
import contextlib
from datetime import datetime, timedelta, timezone
import io
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import usp_link_report as report  # noqa: E402

START = datetime(2026, 12, 31, 8, 0, tzinfo=timezone.utc)
GOOD = {"panel": "P1", "path": "/api/status", "result": "OK", "stage": "done", "code": 200,
        "tcp_ms": 5.0, "first_ms": 40.0, "total_ms": 50.0,
        "ping32": "reply", "ping1400": "reply"}
NO_ANSWER = {"result": "TimeoutError", "total_ms": 4000.0, "stage": "connect"}


def row(minute=0, without=(), **changes):
    """One measurement, as usp_link_check.py writes it."""
    fields = {**GOOD, **changes, "utc": (START + timedelta(minutes=minute)).isoformat()}
    return {key: value for key, value in fields.items() if key not in without}


def lost(minute, **changes):
    """A measurement without a connection."""
    return row(minute, without=("tcp_ms", "first_ms", "code"), **{**NO_ANSWER, **changes})


def summary(*rows):
    """The report on rows that went through a file."""
    with tempfile.TemporaryDirectory() as folder:
        path = Path(folder) / "log.jsonl"
        path.write_text("\n".join(map(json.dumps, rows)), encoding="utf-8")
        return report.summarize(report.read_rows(path)[0])


class ReasonTests(unittest.TestCase):
    def check(self, expected, measured):
        self.assertEqual(report.reason(measured), expected)

    def test_good(self):
        self.check("", row())
        self.check("", row(result="AUTH", code=401))

    def test_no_connection(self):
        self.check("away", lost(0, ping32="no_reply", ping1400="no_reply"))
        self.check("no_connection", lost(0))
        self.check("long_packets", lost(0, ping1400="no_reply"))
        for state in ("unavailable", "error"):
            self.check("unknown", lost(0, ping32=state, ping1400=state))

    def test_late_or_broken_answer(self):
        self.check("busy", row(first_ms=9000.0, total_ms=9100.0))
        self.check("busy", row(without=("first_ms",), result="DEADLINE", total_ms=25000.0))
        self.check("broken", row(first_ms=30.0, total_ms=9000.0))
        self.check("broken", row(result="INCOMPLETE"))
        self.check("broken", row(without=("first_ms",), result="ConnectionError"))
        self.check("refused", row(result="HTTP_ERROR", code=503))

    def test_every_reason_is_explained(self):
        self.assertTrue(all(len(text) == 2 for text in report.REASONS.values()))


class SummaryTests(unittest.TestCase):
    def test_times_of_answers_only(self):
        facts = summary(*(row(n, total_ms=float(n)) for n in range(1, 101)), lost(101))
        self.assertEqual(facts["times"]["status"]["total_ms"],
                         {"half": 50.0, "p95": 95.0, "max": 100.0})
        self.assertEqual(facts["times"]["page"], {})
        self.assertEqual((facts["samples"], facts["failed"]), (101, 1))

    def test_pings(self):
        facts = summary(row(), row(1, ping1400="no_reply"), row(2, ping32="error"))
        self.assertEqual(facts["pings"], {"ping32": {"sent": 2, "lost": 0},
                                          "ping1400": {"sent": 3, "lost": 1}})

    def test_restart_and_counters(self):
        drops = [{"count": 1}, {"count": 3}, {"count": 1}]
        states = zip((100, 700, 20), (10, 60, 2), drops)
        facts = summary(*(row(n, uptime=up, miniAlertChecks=checks, miniWifiDrops=drop)
                          for n, (up, checks, drop) in enumerate(states)))["panel"]
        self.assertEqual(len(facts["restarts"]), 1)
        self.assertEqual(facts["grown"], {"miniAlertChecks": 52, "miniWifiDrops": 3})

    def test_first_loss_after_the_field_appeared(self):
        facts = summary(row(0, uptime=1), row(1, uptime=2, miniWifiDrops={"count": 1}))["panel"]
        self.assertEqual(facts["grown"], {"miniWifiDrops": 1})

    def test_bad_intervals(self):
        facts = summary(row(0), lost(1), lost(2, ping1400="no_reply"), row(3), lost(4), lost(30))
        self.assertEqual([item["count"] for item in facts["bad"]], [2, 1, 1])
        self.assertEqual(facts["bad"][0]["reasons"], {"no_connection": 1, "long_packets": 1})


class ProgramTests(unittest.TestCase):
    def run_main(self, text, *options):
        """Run the script on a file with `text`: (exit code, output, errors)."""
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "log.jsonl"
            path.write_text(text, encoding="utf-8")
            out, err = io.StringIO(), io.StringIO()
            with mock.patch.object(sys, "argv", ["report", str(path), *options]), \
                    contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
                return report.main(), out.getvalue(), err.getvalue()

    def test_two_panels(self):
        rows = [lost(1), row(2), {**lost(1), "panel": "P2"}, {**row(2), "panel": "P2"}]
        code, text, _ = self.run_main("\n".join(map(json.dumps, rows)))
        self.assertEqual(code, 1)
        self.assertIn("P1 had 1 of its 1 bad intervals together with P2", text)
        self.assertIn(report.REASONS["no_connection"][1], text)

    def test_cut_and_foreign_lines(self):
        lines = [json.dumps(row()), "[1]", "{}", '{"utc": "2026', json.dumps(row(1))[:40],
                 json.dumps(row(2, total_ms="x")), json.dumps(row(3, panel=[]))]
        code, text, _ = self.run_main("\n".join(lines))
        self.assertEqual(code, 0)
        self.assertIn("6 lines could not be read", text)

    def test_json(self):
        code, text, _ = self.run_main(json.dumps(row()), "--json")
        self.assertEqual((code, json.loads(text)["panels"]["P1"]["samples"]), (0, 1))

    def test_no_data(self):
        code, _, errors = self.run_main("nothing")
        self.assertEqual(code, 2)
        self.assertIn("No measurements", errors)


if __name__ == "__main__":
    unittest.main()
