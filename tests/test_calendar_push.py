#!/usr/bin/env python3
"""Checks of tools/calendar_push.py on a small made-up calendar.

A stand-in panel on this computer takes the list; no real calendar and no
internet are used. The list for the panel is also compared with
tests/samples/events.txt, which tests/test_events.cpp reads with the
panel's own reader: both sides agree on the format.

Run: python3 tests/test_calendar_push.py [--update]
(--update writes the sample again)
Needs: pip install loguru requests icalendar recurring-ical-events
"""
import http.server
import sys
import tempfile
import threading
import unittest
from datetime import datetime
from pathlib import Path
from unittest import mock
from zoneinfo import ZoneInfo

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import calendar_push as push   # noqa: E402  (after the path is set)

SAMPLE = ROOT / "tests" / "samples" / "events.txt"
KYIV = ZoneInfo("Europe/Kyiv")
NOW = datetime(2027, 1, 5, 12, 0, tzinfo=KYIV)   # a Tuesday


def calendar(*events):
    """An ICS file of events, each a text of its lines."""
    body = "".join(f"BEGIN:VEVENT\nUID:{i}\n{e}\nEND:VEVENT\n" for i, e in enumerate(events))
    text = f"BEGIN:VCALENDAR\nVERSION:2.0\nPRODID:test\n{body}END:VCALENDAR\n"
    return text.replace("\n", "\r\n").encode("utf-8")


HOME = calendar(
    "DTSTART:20270105T163000Z\nSUMMARY:Стоматолог\\, кабінет 12",
    "DTSTART;VALUE=DATE:20270108\nSUMMARY:Свято",
    # Every Wednesday; the one of 6 January is left out.
    "DTSTART:20261202T070000Z\nRRULE:FREQ=WEEKLY\nEXDATE:20270106T070000Z\nSUMMARY:Басейн",
    "DTSTART:20270105T080000Z\nSUMMARY:Over long ago",
    "DTSTART:20270107T100000Z\nSTATUS:CANCELLED\nSUMMARY:Cancelled",
    "DTSTART:20270107T100000Z\nDESCRIPTION:no title",
)


def listed(ics, remind="30", days=14, now=NOW):
    """The lines for the panel made from `ics`."""
    return push.event_list(ics, now, KYIV, days, remind).split("\n")


class ListTests(unittest.TestCase):
    def test_events_in_order(self):
        self.assertEqual(listed(HOME), [
            "2027-01-05 18:30 n 30 Стоматолог, кабінет 12",
            "2027-01-08 --:-- n 30 Свято",
            "2027-01-13 09:00 n 30 Басейн",
        ])

    def test_sample_is_current(self):
        self.assertEqual("\n".join(listed(HOME)), SAMPLE.read_text(encoding="utf-8"))

    def test_summer_time(self):
        """A weekly event keeps its hour after the clocks change (28 March)."""
        ics = calendar("DTSTART;TZID=Europe/Kyiv:20270322T090000\nRRULE:FREQ=WEEKLY\nSUMMARY:A",
                       "DTSTART:20270330T060000Z\nSUMMARY:B",
                       "DTSTART:20270331T100000\nSUMMARY:no zone")
        lines = listed(ics, now=datetime(2027, 3, 25, 12, tzinfo=KYIV), days=7)
        self.assertEqual([line[:16] for line in lines],
                         ["2027-03-29 09:00", "2027-03-30 09:00", "2027-03-31 10:00"])

    def test_event_that_goes_on(self):
        """An event stays for an hour after its start; a longer holiday is
        under today, without a reminder."""
        ics = calendar("DTSTART:20270105T093000Z\nDTEND:20270105T150000Z\nSUMMARY:Now",
                       "DTSTART:20270105T083000Z\nDTEND:20270105T150000Z\nSUMMARY:Before",
                       "DTSTART;VALUE=DATE:20270101\nDTEND;VALUE=DATE:20270110\nSUMMARY:Holiday")
        self.assertEqual(listed(ics), ["2027-01-05 --:-- n - Holiday", "2027-01-05 11:30 n 30 Now"])

    def test_limits(self):
        """At most 8 events and 512 bytes; a text is cut at a whole letter."""
        long = calendar(*(f"DTSTART:202701{d:02}T100000Z\nSUMMARY:{d} {'я' * 60}"
                          for d in range(6, 18)))
        text = "\n".join(listed(long))
        self.assertLessEqual(len(text.encode("utf-8")), push.MAX_LIST_BYTES)
        self.assertLessEqual(len(text.split("\n")[0].split(" ", 4)[4].encode("utf-8")), 48)
        short = calendar(*(f"DTSTART:202701{d:02}T100000Z\nSUMMARY:{d}" for d in range(6, 18)))
        self.assertEqual(len(listed(short)), push.MAX_EVENTS)

    def test_no_events(self):
        self.assertEqual(push.event_list(calendar(), NOW, KYIV, 14, "30"), push.NO_EVENTS)

    def test_remind_option(self):
        self.assertEqual(push.remind_minutes("none"), "-")
        self.assertEqual(push.remind_minutes("060"), "60")
        for wrong in ("-5", "10081", "1h"):
            with self.assertRaises(push.argparse.ArgumentTypeError):
                push.remind_minutes(wrong)


class Panel(http.server.BaseHTTPRequestHandler):
    """Takes the list like the panel; `answer` is the HTTP code it gives."""
    answer = 200
    seen = []

    def do_POST(self):
        body = self.rfile.read(int(self.headers["Content-Length"]))
        self.seen.append((self.path, self.headers["Content-Type"], body.decode("utf-8")))
        self.send_response(self.answer)
        self.send_header("Content-Length", "0")
        self.end_headers()

    def log_message(self, *_):
        """Keep the output of the test short."""


class SendTests(unittest.TestCase):
    def setUp(self):
        self.server = http.server.HTTPServer(("127.0.0.1", 0), Panel)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.host = f"127.0.0.1:{self.server.server_port}"
        Panel.seen.clear()
        Panel.answer = 200

    def tearDown(self):
        self.server.shutdown()
        self.server.server_close()

    def run_tool(self, *options):
        """Run the script as from the command line; its exit code."""
        with mock.patch.object(sys, "argv", ["calendar_push.py", *options]):
            return push.main()

    def test_send(self):
        push.send(self.host, "2027-01-05 18:30 n 30 Є", None)
        self.assertEqual(Panel.seen, [("/api/events", "text/plain; charset=utf-8",
                                       "2027-01-05 18:30 n 30 Є")])

    def test_refused_list_ends_with_an_error(self):
        with tempfile.TemporaryDirectory() as folder:
            ics = Path(folder) / "home.ics"
            ics.write_bytes(calendar())
            self.assertEqual(self.run_tool("--host", self.host, "--calendar", str(ics)), 0)
            Panel.answer = 400
            self.assertEqual(self.run_tool("--host", self.host, "--calendar", str(ics)), 1)
        self.assertEqual([body for _, _, body in Panel.seen], [push.NO_EVENTS] * 2)

    def test_secret_link_is_not_logged(self):
        """The link of a calendar that cannot be read stays out of the log."""
        with mock.patch.object(push.logger, "error") as error:
            code = self.run_tool("--host", self.host, "--calendar", "http://127.0.0.1:1/secret.ics")
        self.assertEqual(code, 1)
        self.assertNotIn("secret", str(error.call_args))
        self.assertEqual(Panel.seen, [])


if __name__ == "__main__":
    if "--update" in sys.argv:
        sys.argv.remove("--update")
        SAMPLE.write_text("\n".join(listed(HOME)), encoding="utf-8")
    unittest.main()
