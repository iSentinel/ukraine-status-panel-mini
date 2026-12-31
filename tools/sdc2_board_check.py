#!/usr/bin/env python3
"""Measure how an SDC2 panel behaves under load and after a Wi-Fi loss.

The two measurements of issue 553. The script only reads
http://PANEL/api/status and sends pings: it never changes a setting and
never restarts the panel. The results have no network names, addresses or
passwords in them. docs/SDC2_BOARD_CHECK.md explains every step.

Commands:
    load      memory and alert checks during one kind of load. Restart the
              panel before each run, so that all runs start equally:
                idle    nothing reads the panel, only pings
                page    you keep the settings page open and visible
                second  this script reads the status once a second
    compare   print the results of several load runs side by side
    return    watch how the panel comes back after you switch the Wi-Fi off
              and on; the panel must have exactly two saved networks

Examples:
    python3 tools/sdc2_board_check.py load --host 192.168.1.57 \\
        --mode idle --minutes 30 --output idle.json
    python3 tools/sdc2_board_check.py compare idle.json page.json second.json
    python3 tools/sdc2_board_check.py return --host 192.168.1.57 \\
        --minutes 15 --output return.jsonl

Exit codes: 0 done, 1 the panel did not answer or a file is not usable,
2 wrong options.

Needs: Python 3.9+, loguru and requests (pip install loguru requests).
"""

import argparse
import ipaddress
import json
import math
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from loguru import logger

from panel_soak import read_status, require
from usp_link_check import PRIVATE, ping_once, whole_numbers, wifi_drops

MODES = ("idle", "page", "second")
PING_EVERY = 10  # seconds between two pings
PING_BYTES = 32  # payload of one ping
WATCH_EVERY = 5  # seconds between two reads of the "return" command
READ_SECONDS = 4  # longest time one status request may take
LAST_READS = 3  # attempts for the closing read, a lost one spoils the run
FRESH_START = 300  # largest uptime at the start of a load run, seconds

# Fields of /api/status that a load run keeps. `heap` and `maxblk` are
# samples of one moment, `lowHeap` and `lowBlk` the lowest values since the
# start of the panel.
SNAPSHOT = ("uptime", "heap", "maxblk", "lowHeap", "lowBlk", "rssi",
            "miniAlertChecks", "miniAlertGoodChecks", "miniAlertLateMaxMs",
            "loopWebAnswered")

# Rows of the comparison: the title and where the number is in a result.
ROWS = (
    ("Length of the run, s", "seconds"),
    ("Free memory at the end", "after.heap"),
    ("Largest block at the end", "after.maxblk"),
    ("Lowest free memory since the start", "after.lowHeap"),
    ("Lowest largest block since the start", "after.lowBlk"),
    ("Alert checks", "during.miniAlertChecks"),
    ("Good alert checks", "during.miniAlertGoodChecks"),
    ("Latest alert check since the start, ms", "after.miniAlertLateMaxMs"),
    ("Web requests answered by the panel", "during.loopWebAnswered"),
    ("Wi-Fi losses", "during.wifiDrops"),
    ("Pings sent", "pings.sent"),
    ("Pings without an answer", "pings.no_reply"),
    ("Status reads by this script", "reads.sent"),
    ("Status reads that failed", "reads.failed"),
    ("Seconds skipped by slow answers", "reads.skipped"),
)


def snapshot(status):
    """Keep the known numbers of one status reply, nothing else."""
    kept = whole_numbers(status, SNAPSHOT)
    drops = wifi_drops(status)
    if drops is not None:
        kept.update(whole_numbers({"wifiDrops": drops.get("count")}, ("wifiDrops",)))
    return kept


def growth(before, after):
    """Return how much each counter grew; a missing one is left out."""
    counters = ("miniAlertChecks", "miniAlertGoodChecks", "loopWebAnswered")
    grown = {name: after[name] - before[name]
             for name in counters if name in before and name in after}
    # The panel does not send its Wi-Fi losses before the first one.
    if "wifiDrops" in after:
        grown["wifiDrops"] = after["wifiDrops"] - before.get("wifiDrops", 0)
    return grown


def wait_until(moment):
    """Sleep until time.monotonic() reaches `moment`."""
    time.sleep(max(0, moment - time.monotonic()))


def ping_window(host, seconds):
    """Ping the panel every PING_EVERY seconds and count the answers."""
    counts = {"sent": 0, "reply": 0, "no_reply": 0, "unavailable": 0, "error": 0}
    start = time.monotonic()
    for offset in range(0, seconds, PING_EVERY):
        wait_until(start + offset)
        counts["sent"] += 1
        counts[ping_once(host, PING_BYTES)] += 1
    wait_until(start + seconds)
    if counts["unavailable"] or counts["error"]:
        # The ping of this computer does not work: that says nothing about the panel.
        return {}
    return {"sent": counts["sent"], "no_reply": counts["no_reply"]}


def read_every_second(client, host, seconds):
    """Read the status once a second, one request at a time.

    A slow answer uses up the seconds that pass meanwhile. They are counted
    as skipped and are not made up for with a burst of requests.
    """
    import requests

    counts = {"sent": 0, "failed": 0, "skipped": 0}
    start = time.monotonic()
    second = 0
    while second < seconds:
        wait_until(start + second)
        counts["sent"] += 1
        try:
            read_status(client, host, (READ_SECONDS, READ_SECONDS), READ_SECONDS)
        except (requests.RequestException, ValueError):
            counts["failed"] += 1
        due = max(second + 1, math.ceil(time.monotonic() - start))
        counts["skipped"] += min(due, seconds) - second - 1
        second = due
    return counts


def read_last(client, host):
    """Read the closing status; try again when one answer is lost."""
    import requests

    for attempt in range(1, LAST_READS + 1):
        try:
            return read_status(client, host)
        except (requests.RequestException, ValueError):
            logger.warning("closing read {} of {} failed", attempt, LAST_READS)
            time.sleep(WATCH_EVERY)
    raise ValueError("the panel does not answer at the end of the run")


def load_run(client, host, mode, seconds):
    """Run one kind of load for `seconds` and return its result."""
    first = read_status(client, host)
    before = snapshot(first)
    require("uptime" in before, "this is not the status of a panel")
    require(before["uptime"] <= FRESH_START,
            f"restart the panel first: it must run for less than {FRESH_START} s")
    start = time.monotonic()
    with ThreadPoolExecutor(max_workers=1) as pool:
        pings = pool.submit(ping_window, host, seconds)
        reads = read_every_second(client, host, seconds) if mode == "second" else {}
        pings = pings.result()
    after = snapshot(read_last(client, host))
    ran = after.get("uptime", 0) - before["uptime"]
    restarted = ran < time.monotonic() - start - WATCH_EVERY
    return {
        "mode": mode,
        "seconds": seconds,
        "version": first.get("version"),
        "variant": first.get("variant"),
        "build": first.get("build"),
        "restarted": restarted,
        "before": before,
        # After a restart every counter began again: nothing to compare.
        "after": {} if restarted else after,
        "during": {} if restarted else growth(before, after),
        "pings": pings,
        "reads": reads,
    }


def value_of(result, path):
    """Return the number at `path` ("after.heap") as text for the table."""
    for name in path.split("."):
        result = result.get(name) if isinstance(result, dict) else None
    if result is None:
        # No field can also mean that there was no loss since the start.
        return "none reported" if path == "during.wifiDrops" else "not measured"
    return str(result)


def comparison(results):
    """Return the lines of a table with one column for each result."""
    for name in ("version", "variant", "build", "seconds"):
        if len({result.get(name) for result in results}) > 1:
            logger.warning("the runs differ in '{}': do not compare them", name)
    table = [["", *(result["mode"] for result in results)],
             ["Restarted during the run",
              *("YES, repeat it" if result["restarted"] else "no" for result in results)]]
    table += [[title, *(value_of(result, path) for result in results)]
              for title, path in ROWS]
    widths = [max(map(len, column)) for column in zip(*table)]
    return ["  ".join(cell.ljust(width) for cell, width in zip(row, widths)).rstrip()
            for row in table]


class ReturnWatch:
    """Finds the Wi-Fi losses in the status replies and completes them.

    The names of the networks are compared in memory and never saved.
    """

    def __init__(self):
        self.uptime = None  # of the last reply
        self.network = None  # name of the network before the loss
        self.count = 0  # losses that the panel has counted so far
        self.waiting = None  # the last loss, while no good alert check followed

    def see(self, status):
        """Take one status reply and return the rows that are complete now."""
        uptime = status.get("uptime")
        require(type(uptime) is int, "this is not the status of a panel")
        # The panel does not send its losses before the first one.
        drops = wifi_drops(status) or {}
        count, rows = drops.get("count", 0), []
        if self.uptime is None:
            self.count = count  # losses from before the watch are not part of it
        elif uptime < self.uptime:
            rows = [*self.finish(), {"restarted": True}]
            self.count = 0
        self.uptime = uptime
        rows += self._add(count - self.count, drops.get("last", []), status.get("ssid"))
        self.count = count
        return rows + self._complete(uptime, status.get("miniAlertGoodAgeSec"))

    def finish(self):
        """Return the waiting loss as it is: nothing more will be known of it."""
        rows = [self.waiting] if self.waiting else []
        self.waiting = None
        return rows

    def _add(self, new, kept, network):
        """Take the `new` latest losses; return the rows that end with that."""
        before, self.network = self.network, network or self.network
        if new <= 0:
            return []
        rows = self.finish()  # a later check says nothing exact about it
        losses = [loss for loss in kept[-new:] if "at" in loss and "ms" in loss]
        if len(losses) < new:
            # The panel keeps only the last few losses.
            rows.append({"missedLosses": new - len(losses)})
        joined = network != before if new == 1 and before and network else None
        rows += [self._row(loss, joined) for loss in losses]
        if losses:
            self.waiting = rows.pop()
        return rows

    @staticmethod
    def _row(loss, joined):
        """Return the result of one loss, without the alert check after it."""
        # With two saved networks an odd number of moves ends at the other one.
        asked = loss["moves"] % 2 == 1 if "moves" in loss else None
        wrong = None if asked is None or joined is None else asked != joined
        return {**loss, "askedOther": asked, "joinedOther": joined,
                "wrongNetwork": wrong, "goodAlertAtMostSec": None}

    def _complete(self, uptime, age):
        """Return the waiting loss when a good alert check came after it.

        The panel tells only its latest good check. There can have been an
        earlier one between two reads, so the time is an upper limit.
        """
        if not self.waiting or type(age) is not int:
            return []
        good_at, loss = uptime - age, self.waiting
        if good_at < loss["at"] + loss["ms"] // 1000:
            return []
        loss["goodAlertAtMostSec"] = good_at - loss["at"]
        return self.finish()


def watch_return(client, host, seconds, save):
    """Watch the panel for `seconds` and give each complete row to `save`."""
    import requests

    watch = ReturnWatch()
    for row in watch.see(read_status(client, host)):
        save(row)
    logger.info("Watching. Switch the Wi-Fi off for 10 or 60 seconds and on again.")
    start = time.monotonic()
    while time.monotonic() - start < seconds:
        time.sleep(WATCH_EVERY)
        try:
            status = read_status(client, host, (READ_SECONDS, READ_SECONDS), READ_SECONDS)
        except (requests.RequestException, ValueError):
            logger.info("no answer")
            continue
        for row in watch.see(status):
            save(row)
    for row in watch.finish():
        save(row)


def home_address(text):
    """Accept only an IPv4 address of a home network."""
    address = ipaddress.IPv4Address(text)
    if not any(address in network for network in PRIVATE):
        raise ValueError("not a home network address")
    return str(address)


def parse_args(argv=None):
    """Read and check the command line."""
    head, rest = __doc__.split("\n\n", 1)
    parser = argparse.ArgumentParser(
        description=head, epilog=rest,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    for name, text, minutes in (("load", "one run under a load", 30),
                                ("return", "watch the return to the Wi-Fi", 15)):
        command = commands.add_parser(name, help=text)
        command.add_argument("--host", type=home_address, required=True,
                             help="address of the panel, for example 192.168.1.57")
        command.add_argument("--minutes", type=int, choices=range(1, 241),
                             metavar="1..240", default=minutes,
                             help=f"length of the run (default {minutes})")
        command.add_argument("--output", type=Path, required=True,
                             help="new file for the result, never overwritten")
        if name == "load":
            command.add_argument("--mode", choices=MODES, required=True)
    compare = commands.add_parser("compare", help="results side by side")
    compare.add_argument("files", nargs="+", type=Path, help="files of 'load'")
    return parser.parse_args(argv)


def measure(args):
    """Run "load" or "return" and write the result to a new file."""
    import requests

    require(not args.output.exists(), f"{args.output} exists already")
    with requests.Session() as client:
        client.trust_env = False  # never send panel reads through a proxy

        def save(row):
            """Write one row at once, so that a stopped run keeps it."""
            line = json.dumps(row, sort_keys=True)
            with args.output.open("a", encoding="utf-8") as file:
                file.write(line + "\n")
            print(line)

        if args.command == "return":
            watch_return(client, args.host, args.minutes * 60, save)
        else:
            save(load_run(client, args.host, args.mode, args.minutes * 60))


def main(argv=None):
    """Run the chosen command and return the exit code."""
    args = parse_args(argv)
    try:
        if args.command == "compare":
            results = [json.loads(path.read_text(encoding="utf-8")) for path in args.files]
            require(all(isinstance(result, dict) and "mode" in result for result in results),
                    "a file is not a result of 'load'")
            print("\n".join(comparison(results)))
        else:
            measure(args)
    except (OSError, ValueError, KeyError, TypeError) as exc:
        # requests.RequestException is an OSError too.
        logger.error("{}", exc)
        return 1
    except KeyboardInterrupt:
        logger.warning("stopped; an unfinished load run has no result")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
