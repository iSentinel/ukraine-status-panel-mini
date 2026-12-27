#!/usr/bin/env python3
"""Measure which alert service shows an air raid alert first.

  alert_stats.py record            read all services until stopped
  alert_stats.py report --days 7   table of delays for the last 7 days

The data is kept in the folder given with --data (default: data): one file
of changes per month. The program only reads public pages.
"""
import argparse
import gzip
import json
import signal
import sys
import threading
import time
import urllib.request
from datetime import datetime, timezone
from pathlib import Path

from loguru import logger

from feeds import FEEDS, REGIONS_URL, Places
from report import print_report

MAX_BYTES = 1_000_000       # a longer answer is not read
REFUSED_PAUSE_S = 600       # pause after "too many requests" or "forbidden"
WRITE_LOCK = threading.Lock()


def download(url):
    """Return the text of a page; raise OSError or ValueError on trouble."""
    headers = {"User-Agent": "alert-delay-stats/1.0", "Accept-Encoding": "gzip"}
    request = urllib.request.Request(url, headers=headers)
    with urllib.request.urlopen(request, timeout=8) as answer:
        packed = answer.headers.get("Content-Encoding") == "gzip"
        body = (gzip.GzipFile(fileobj=answer) if packed else answer).read(MAX_BYTES + 1)
    if len(body) > MAX_BYTES:
        raise ValueError("the answer is too long")
    return body.decode("utf-8")


def load_places(folder):
    """Load the list of regions; use the saved copy when the site is silent."""
    saved = folder / "regions.json"
    try:
        text = download(REGIONS_URL)
        places = Places(json.loads(text))
        saved.write_text(text, encoding="utf-8")
        return places
    except (OSError, ValueError, KeyError) as error:
        logger.warning("The list of regions did not load, using the saved copy: {}", error)
        return Places(json.loads(saved.read_text(encoding="utf-8")))


def save(folder, record):
    """Add one record to the file of this month."""
    path = folder / f"changes-{record['at'][:7]}.jsonl"
    with WRITE_LOCK, path.open("a", encoding="utf-8") as out:
        out.write(json.dumps(record, ensure_ascii=False) + "\n")


def utc(seconds):
    """Return a time in seconds as UTC text."""
    return datetime.fromtimestamp(seconds, timezone.utc).isoformat(timespec="milliseconds")


class Watcher:
    """Reads one service again and again and saves every change."""

    def __init__(self, name, places, folder):
        """Prepare the watcher of the service called `name`."""
        self.name, self.feed = name, FEEDS[name]
        self.places, self.folder = places, folder
        self.known = None       # areas with an alert; None before the first read
        self.last_ok = 0.0      # when the last good answer came
        self.failed = False

    def read_once(self):
        """Read the page once. Return the pause before the next read."""
        try:
            now = self.feed.read(download(self.feed.url), self.places)
        except (OSError, ValueError, KeyError, IndexError, TypeError) as error:
            if not self.failed:
                logger.warning("{}: {!r}", self.name, error)
            self.failed = True
            refused = getattr(error, "code", 0) in (403, 429)
            return REFUSED_PAUSE_S if refused else self.feed.every
        self.compare(now, time.time())
        return self.feed.every

    def compare(self, now, seen):
        """Save what changed since the last good answer."""
        gap = seen - self.last_ok
        if self.known is None:
            save(self.folder, {"at": utc(seen), "feed": self.name, "kind": "on"})
        else:
            if gap > 3 * self.feed.every:
                save(self.folder, {"at": utc(seen), "feed": self.name, "kind": "gap",
                                   "from": utc(self.last_ok)})
            for area in now.keys() ^ self.known.keys():
                started = area in now
                save(self.folder, {
                    "at": utc(seen), "feed": self.name, "area": area,
                    "kind": "start" if started else "end",
                    "since": now[area] if started else self.known[area],
                    "gap": round(gap, 1)})
        if self.failed:
            logger.info("{}: answers again", self.name)
        self.known, self.last_ok, self.failed = now, seen, False

    def run(self):
        """Read the page for ever."""
        time.sleep(self.feed.shift)
        while True:
            began = time.monotonic()
            try:
                pause = self.read_once()
            except Exception:  # one bad answer must not stop the recording
                logger.exception("{}: unexpected trouble", self.name)
                pause = self.feed.every
            time.sleep(max(1.0, pause - (time.monotonic() - began)))


def record(folder):
    """Watch every service, each in its own thread."""
    folder.mkdir(parents=True, exist_ok=True)
    logger.add(folder / "alert-stats.log", rotation="5 MB", retention=3)
    places = load_places(folder)
    threads = [threading.Thread(target=Watcher(name, places, folder).run, daemon=True)
               for name in FEEDS]
    for thread in threads:
        thread.start()
    logger.info("Recording {} services to {}", len(threads), folder)
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))   # "systemctl stop"
    try:
        for thread in threads:
            thread.join()
    finally:
        save(folder, {"at": utc(time.time()), "feed": "all", "kind": "off"})
        WRITE_LOCK.acquire()   # let a write end, and start no new one
        logger.info("Recording stopped")


def main():
    """Read the command line and start the chosen command."""
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=["record", "report"])
    parser.add_argument("--data", type=Path, default=Path("data"), help="folder of the data")
    parser.add_argument("--days", type=float, default=7, help="days in the report")
    parser.add_argument("--list", action="store_true", help="also list every alert")
    args = parser.parse_args()
    if args.command == "record":
        record(args.data)
    else:
        print_report(args.data, args.days, args.list)


if __name__ == "__main__":
    main()
