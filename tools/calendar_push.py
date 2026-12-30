#!/usr/bin/env python3
"""Send the next events of a calendar to the panel.

Run it on a computer at home (a home server, a Raspberry Pi) every 15 to 60
minutes. It reads a calendar in the ICS format, from a file or a link,
picks the nearest events and sends them to the panel's address
/api/events. The panel shows them on the screen "Sport and events" (view
"My events") and reminds of them. The calendar goes from your computer to
the panel only.

Google Calendar, Outlook, iCloud and Nextcloud all give a calendar as an
ICS link. In Google Calendar it is "Secret address in iCal format" in the
settings of the calendar. Keep such a link secret: everybody who has it can
read the calendar. To keep it out of the list of running programs, put it
into the environment variable USP_PANEL_CALENDAR, and the web password of the
panel into USP_PANEL_PASSWORD.

The panel drops the list when nobody has renewed it for 24 hours. The
format of the list is described in docs/EVENTS.md.

Examples:
    python3 tools/calendar_push.py --host 192.168.1.50 --calendar home.ics
    python3 tools/calendar_push.py --host 192.168.1.50 --remind 60 --days 7
    python3 tools/calendar_push.py --calendar home.ics --dry-run
    python3 tools/calendar_push.py --help

Needs: Python 3.10+ and
    pip install loguru requests icalendar recurring-ical-events
"""

import argparse
import os
import sys
from datetime import datetime, timedelta
from pathlib import Path
from zoneinfo import ZoneInfo

import recurring_ical_events
import requests
from loguru import logger
from requests.auth import HTTPDigestAuth

# Limits of the panel (src/MiniEvents.h).
MAX_EVENTS = 8
MAX_LIST_BYTES = 512
MAX_TEXT_BYTES = 48
MAX_REMIND_MIN = 7 * 24 * 60
SHOWN_AFTER_START = timedelta(hours=1)

MAX_CALENDAR_BYTES = 16 * 1024 * 1024   # a longer answer is not a home calendar
TIMEOUT_SEC = 20
NO_EVENTS = "\n"   # the panel removes its list for an empty line


def remind_minutes(text):
    """The value of --remind: "none", or minutes from 0 to a week."""
    if text == "none":
        return "-"
    if not text.isdigit() or int(text) > MAX_REMIND_MIN:
        raise argparse.ArgumentTypeError(f"0 to {MAX_REMIND_MIN} minutes, or none")
    return str(int(text))


def parse_args():
    """Read the command line options."""
    parser = argparse.ArgumentParser(
        description="Send the next events of a calendar (ICS) to the panel.",
        epilog="More: docs/EVENTS.md")
    parser.add_argument("--host", help="panel address, for example 192.168.1.50")
    parser.add_argument("--calendar", default=os.environ.get("USP_PANEL_CALENDAR"),
                        help="ICS file or link (or the variable USP_PANEL_CALENDAR)")
    parser.add_argument("--remind", type=remind_minutes, default="30", metavar="MIN",
                        help="minutes the reminder comes before an event, or none (30)")
    parser.add_argument("--days", type=int, default=30, help="how many days ahead to look (30)")
    parser.add_argument("--tz", type=ZoneInfo, metavar="ZONE",
                        help="time zone of the panel, for example Europe/Kyiv "
                             "(the zone of this computer)")
    parser.add_argument("--user", default="admin", help="web login name (admin)")
    parser.add_argument("--password", default=os.environ.get("USP_PANEL_PASSWORD", ""),
                        help="web password, if one is set (or the variable USP_PANEL_PASSWORD)")
    parser.add_argument("--dry-run", action="store_true",
                        help="only print the list, send nothing")
    args = parser.parse_args()
    if not args.calendar:
        parser.error("name the calendar: --calendar or USP_PANEL_CALENDAR")
    if not args.host and not args.dry_run:
        parser.error("name the panel: --host")
    return args


def read_calendar(source):
    """The bytes of the ICS file or link `source`."""
    # Phones give a link that begins with webcal://; it is a usual https one.
    if source.startswith("webcal://"):
        source = "https://" + source[len("webcal://"):]
    if not source.startswith(("http://", "https://")):
        return Path(source).read_bytes()
    with requests.get(source, timeout=TIMEOUT_SEC, stream=True) as answer:
        if answer.status_code != 200:
            raise RuntimeError(f"the calendar link answered HTTP {answer.status_code}")
        body = b""
        for part in answer.iter_content(65536):
            body += part
            if len(body) > MAX_CALENDAR_BYTES:
                raise RuntimeError("the calendar is too large")
    return body


def short_text(summary):
    """`summary` in one line, cut to what the panel takes at a whole letter."""
    text = "".join(c for c in " ".join(str(summary or "").split()) if c.isprintable())
    return text.encode("utf-8")[:MAX_TEXT_BYTES].decode("utf-8", "ignore").strip()


def event_line(event, now, zone, remind):
    """(start, line) of one calendar event, or None when it is not to be shown.

    `zone` is the time zone of the panel; None is the one of this computer.
    """
    text = short_text(event.get("SUMMARY"))
    if not text or str(event.get("STATUS", "")).upper() == "CANCELLED":
        return None
    start = event.start
    if not isinstance(start, datetime):
        # A whole day. A holiday that began earlier is shown under today.
        day = max(start, now.date())
        return (datetime(day.year, day.month, day.day, tzinfo=zone).astimezone(zone),
                f"{day} --:-- n {remind if day == start else '-'} {text}")
    if start.tzinfo is None:   # a time without a zone is the panel's own
        start = start.replace(tzinfo=zone)
    start = start.astimezone(zone)
    if start <= now - SHOWN_AFTER_START:
        return None
    return start, f"{start:%Y-%m-%d %H:%M} n {remind} {text}"


def event_list(calendar, now, zone, days, remind):
    """The text for the panel: the nearest events of `calendar`, one a line."""
    found = recurring_ical_events.of(calendar, skip_bad_series=True).between(
        now - SHOWN_AFTER_START, now + timedelta(days=days))
    lines = [line for line in (event_line(e, now, zone, remind) for e in found) if line]
    text = ""
    for _, line in sorted(lines)[:MAX_EVENTS]:
        if len((text + line).encode("utf-8")) > MAX_LIST_BYTES:
            break
        text += line + "\n"
    return text.rstrip("\n") or NO_EVENTS


def send(host, text, auth):
    """Send the list to the panel; RuntimeError when it is refused."""
    answer = requests.post(f"http://{host}/api/events", data=text.encode("utf-8"),
                           headers={"Content-Type": "text/plain; charset=utf-8"},
                           auth=auth, timeout=TIMEOUT_SEC, allow_redirects=False)
    if answer.status_code != 200:
        raise RuntimeError(f"the panel answered HTTP {answer.status_code}: {answer.text[:200]}")


def main():
    """Read the calendar and send its next events; the exit code."""
    args = parse_args()
    now = datetime.now().astimezone(args.tz)
    try:
        text = event_list(read_calendar(args.calendar), now, args.tz, args.days, args.remind)
        if args.dry_run:
            print(text)
            return 0
        send(args.host, text, HTTPDigestAuth(args.user, args.password) if args.password else None)
    except requests.RequestException as error:
        # The text of the error would show the secret link of the calendar.
        logger.error("no connection to the calendar or the panel ({})", type(error).__name__)
        return 1
    except (OSError, ValueError, RuntimeError) as error:
        logger.error("{}", error)
        return 1
    logger.success("Sent to the panel: {} events", len(text.split("\n")) if text.strip() else 0)
    return 0


if __name__ == "__main__":
    sys.exit(main())
