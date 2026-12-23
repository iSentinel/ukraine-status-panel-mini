#!/usr/bin/env python3
"""Watch a panel over its read-only status page, or review a saved log.

One tool for all long observations of a panel (replaces the separate
observe_power.py, observe_services.py, service_soak.py and soak_rc.py
command lines). It only reads http://PANEL/api/status: it never changes
a setting, never installs anything and never retries a failed read.

Kinds of observation (--kind):
    power     schedule (power) requests, one read a minute, up to 30 min
    services  all data sources, one read a minute, up to 30 min
    day       the legacy full-day check: one read every 5 minutes for 24 hours
    alert-day exact-candidate alert/resource check: one read a minute for 24 h

Each read is appended to --output as one JSON line, so a stopped run
keeps everything read so far. An existing output file is never
overwritten. At the end, or with --review, a JSON summary is printed.

Examples:
    python3 tools/panel_soak.py --kind services --variant esp8266 \\
        --version 0.6.0-dev13 --host 192.0.2.10 --output services.jsonl
    python3 tools/panel_soak.py --kind day --variant esp8266 \\
        --version 0.6.0-dev13 --review day.jsonl

Exit codes: 0 summary written (for "day": all gates passed),
1 invalid input or a failed read, 2 a day-kind summary is not a full observed pass.

Needs: Python 3.8+, loguru and requests (pip install loguru requests).
"""

import argparse
import json
import re
import sys
import time
from pathlib import Path

from loguru import logger

import observe_power as power
import observe_services as services
import service_soak as day
import alert_soak

MAX_REPLY = 32768  # largest status reply accepted, bytes
REPLY_SECONDS = 8  # longest time one status reply may take
STATUS_TIMEOUT = (4, 4)  # seconds to connect and to wait for the answer
HOST_RE = r"[a-zA-Z0-9.-]+(?::[0-9]{1,5})?"


class Kind:
    """How one kind of observation reads, checks and summarizes."""

    def __init__(self, row, summarize, interval, longest, fixed=False):
        self.row = row  # (status, variant, elapsed, version)
        self.summarize = summarize  # (rows, variant, version) -> dict
        self.interval = interval  # seconds between reads
        self.longest = longest  # longest allowed duration, seconds
        self.fixed = fixed  # True: always runs `longest` seconds


KINDS = {
    "power": Kind(
        power.snapshot, power.summarize, power.INTERVAL, power.MAX_DURATION
    ),
    "services": Kind(
        services.snapshot,
        services.summarize,
        power.INTERVAL,
        power.MAX_DURATION,
    ),
    "day": Kind(day.capture, day.summarize, day.INTERVAL, day.DAY, True),
    "alert-day": Kind(alert_soak.capture, alert_soak.summarize,
                      alert_soak.INTERVAL, alert_soak.DAY, True),
}


def require(condition, message):
    """Stop with `message` when `condition` is false."""
    if not condition:
        raise ValueError(message)


def read_limited(reply, started, seconds, max_bytes):
    """Read the whole body of `reply`, bounded in size and time.

    Raises ValueError when the body is larger than `max_bytes` bytes or
    more than `seconds` passed since `started` (a time.monotonic() value).
    This is a checked budget, not a hard deadline: the time is checked
    when the headers have come and after every piece of the body, and the
    network library can wait and read several times between two checks.
    A request that runs past the budget fails, but only at the next check.
    """
    def in_time():
        return time.monotonic() - started <= seconds

    require(in_time(), "reply exceeds time budget")
    raw = bytearray()
    for chunk in reply.iter_content(4096):
        raw.extend(chunk)
        require(len(raw) <= max_bytes, "reply exceeds size budget")
        require(in_time(), "reply exceeds time budget")
    return bytes(raw)


def read_status(client, host, timeout=STATUS_TIMEOUT, total_seconds=None):
    """Read /api/status once, bounded in size and time, without retries.

    `timeout` is (seconds to connect, seconds to wait for the answer).
    Without `total_seconds` the body may take REPLY_SECONDS once the
    headers have come; with it, the whole request may take that long.
    """
    asked = time.monotonic()
    with client.get(
        f"http://{host}/api/status",
        timeout=timeout,
        allow_redirects=False,
        stream=True,
    ) as reply:
        require(reply.status_code == 200, "status request failed")
        if total_seconds is None:
            asked, total_seconds = time.monotonic(), REPLY_SECONDS
        raw = read_limited(reply, asked, total_seconds, MAX_REPLY)
    return json.loads(raw)


def collect(host, output, duration, interval, make_row):
    """Read the panel every `interval` seconds for `duration` seconds.

    Every row is written to `output` (a new file) as soon as it is read.
    The clock starts after the first read, so a slow first answer does
    not shift the later ones. Stops at the first failed read.
    """
    import requests

    require(re.fullmatch(HOST_RE, host), "invalid LAN host")
    rows = []
    with output.open(
        "x", encoding="utf-8"
    ) as log, requests.Session() as client:
        client.trust_env = False  # never send panel reads through a proxy
        start = time.monotonic()
        for offset in range(0, duration + 1, interval):
            time.sleep(max(0, start + offset - time.monotonic()))
            try:
                status = read_status(client, host)
            except requests.RequestException as exc:
                raise ValueError("status read failed") from exc
            if not offset:
                start = time.monotonic()
            row = make_row(status, int(time.monotonic() - start))
            log.write(json.dumps(row, sort_keys=True) + "\n")
            log.flush()
            rows.append(row)
    return rows


def candidate_options(parser):
    """Add options specific to a candidate alert-day observation."""
    parser.add_argument("--build", help="full clean source commit (alert-day)")
    parser.add_argument("--bin-sha256", help="candidate BIN digest (alert-day)")
    parser.add_argument("--scenario", choices=("normal", "slow"))
    parser.add_argument("--max-alert-late-ms", type=int)
    parser.add_argument("--max-alert-age-sec", type=int)


def candidate_policy(parser, args):
    """Validate candidate metadata before opening any network connection."""
    if args.kind == "alert-day":
        try:
            args.alert_policy = alert_soak.policy(
                args.variant, args.version, args.build, args.bin_sha256,
                args.scenario, args.max_alert_late_ms, args.max_alert_age_sec)
        except ValueError as exc:
            parser.error(str(exc))
    elif any(value is not None for value in (
        args.build, args.bin_sha256, args.scenario,
        args.max_alert_late_ms, args.max_alert_age_sec,
    )):
        parser.error("candidate options are only for alert-day")


def parse_args(argv=None):
    """Read and check the command line."""
    parser = argparse.ArgumentParser(
        description=__doc__.split("\n")[0],
        epilog=__doc__.split("\n\n", 1)[1],
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    parser.add_argument("--kind", choices=KINDS, required=True)
    parser.add_argument(
        "--variant",
        required=True,
        help="firmware variant, for example esp8266",
    )
    parser.add_argument(
        "--version",
        required=True,
        help="firmware version the panel must report",
    )
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--host", help="panel address in the home network")
    mode.add_argument("--review", type=Path, help="saved log to review")
    parser.add_argument("--output", type=Path, help="new log file (--host)")
    parser.add_argument(
        "--duration",
        type=int,
        default=1200,
        help="seconds to observe (power, services)",
    )
    candidate_options(parser)
    args = parser.parse_args(argv)
    candidate_policy(parser, args)
    kind = KINDS[args.kind]
    if kind.fixed:
        args.duration = kind.longest
    if bool(args.host) != bool(args.output):
        parser.error("use --output together with --host")
    if not (
        kind.interval <= args.duration <= kind.longest
        and args.duration % kind.interval == 0
    ):
        parser.error(
            f"duration must be {kind.interval}..{kind.longest} s "
            f"in steps of {kind.interval} s"
        )
    return args


def main(argv=None):
    """Observe or review, print the summary and return the exit code."""
    args = parse_args(argv)
    kind = KINDS[args.kind]

    def make_row(status, elapsed):
        if args.kind == "alert-day":
            return kind.row(status, elapsed, args.alert_policy)
        return kind.row(status, args.variant, elapsed, args.version)

    try:
        rows = (
            collect(
                args.host, args.output, args.duration, kind.interval, make_row
            )
            if args.host
            else day.read_log(args.review)
        )
        if args.kind == "alert-day":
            report = kind.summarize(rows, args.alert_policy)
        else:
            report = kind.summarize(rows, args.variant, args.version)
    except (
        OSError,
        ImportError,
        ValueError,
        TypeError,
        KeyError,
        AttributeError,
    ) as exc:
        logger.error("FAIL: {}", exc)
        return 1
    print(json.dumps(report, indent=2))
    if args.kind in ("day", "alert-day") and report["status"] not in (
        "OBSERVED_GATES_PASS", "ALERT_GATES_PASS"
    ):
        logger.warning("day check is not a full pass: {}", report["status"])
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
