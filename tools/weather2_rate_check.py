#!/usr/bin/env python3
"""Check how often a panel asks for the weather of the second place.

The rule of the firmware: since one start of the panel, two requests for
the second weather place are at least 60 seconds apart, also when its
screen is switched off and on or the place is changed. This program
watches the request counter of the panel (miniWeather2Requests in
/api/status) while you do such switching, and tells what the log proves.

It only reads the status. It changes no setting and installs nothing.

What it can and cannot prove. The panel does not report the time of a
request, only a counter. The program reads the counter every --pause
seconds and notes the computer's clock before and after each read. A
request therefore happened somewhere between two reads, and the time
between two requests is known only as a range "at least A, at most B"
seconds. The verdict uses that range:

    PASS          every range starts at 60 seconds or more
    FAIL          a range ends below 60 seconds, the counter jumped by
                  more than one, the counter went down, an alert check
                  was too late, or valid alert answers stopped
    NOT PROVEN    everything else: too few requests seen, the panel
                  restarted, reads were too far apart, or a range
                  includes 60 seconds (for example "58 to 61")

NOT PROVEN is not a pass. Read faster (--pause 1) or run longer and try
again. A value the panel does not send is counted as "not known", never
as good.

Examples:
    python3 tools/weather2_rate_check.py --host 192.0.2.10 \\
        --output rate.jsonl --minutes 12
    python3 tools/weather2_rate_check.py --review rate.jsonl
    python3 tools/weather2_rate_check.py --help

Each read is appended to --output as one JSON line, so a stopped run
keeps everything done so far. An existing file is never overwritten.

Exit codes: 0 PASS, 1 invalid input or the log cannot be read, 2 FAIL,
3 NOT PROVEN.

Needs: Python 3.8+, loguru and requests (pip install loguru requests).
See also docs/SECOND_WEATHER_QUALIFICATION.md, check 4b.
"""
import argparse
import json
import sys
import time
from pathlib import Path

from loguru import logger

# The shortest allowed time between two requests, in seconds
MIN_GAP_SECONDS = 60.0
# At least this many requests must be seen, so that there are two gaps
MIN_REQUESTS_SEEN = 3
# Two valid reads further apart than this leave a hole in the log
MAX_READ_GAP_SECONDS = 10.0
# The same limit as in tools/panel_stress.py
ALERT_LATE_LIMIT_MS = 22000
# How long one status request may take
TIMEOUT_SECONDS = 15

# Status fields kept in the log: short name -> name in /api/status
FIELDS = {
    "uptime": "uptime",
    "requests": "miniWeather2Requests",
    "error": "miniWeather2Error",
    "alert_checks": "miniAlertChecks",
    "alert_good": "miniAlertGoodChecks",
    "alert_good_age": "miniAlertGoodAgeSec",
    "alert_late_max": "miniAlertLateMaxMs",
}

EXIT_CODES = {"PASS": 0, "FAIL": 2, "NOT PROVEN": 3}


def read_once(get, host):
    """Read the status once; return one log row.

    `get` is a function like requests.get. "t0" and "t1" are the
    computer's steady clock just before and after the request. A failed
    read gives a row with "ok": false and the reason.
    """
    row = {"t0": time.monotonic(), "ok": False}
    try:
        answer = get(f"http://{host}/api/status", timeout=TIMEOUT_SECONDS)
        answer.raise_for_status()
        status = answer.json()
        row.update({short: status.get(name) for short, name in FIELDS.items()})
        row["ok"] = True
    except Exception as problem:  # any failed read is only written down
        row["reason"] = f"{type(problem).__name__}: {problem}"[:200]
    row["t1"] = time.monotonic()
    return row


def record(host, output, minutes, pause):
    """Read the status every `pause` seconds for `minutes`; return the rows."""
    import requests  # only a real run needs the network library

    rows = []
    end = time.monotonic() + minutes * 60
    with output.open("x", encoding="utf-8") as log:
        while time.monotonic() < end:
            row = read_once(requests.get, host)
            log.write(json.dumps(row) + "\n")
            log.flush()
            rows.append(row)
            time.sleep(pause)
    logger.info("{} reads written to {}", len(rows), output)
    return rows


def read_log(path):
    """Return the rows of a saved log."""
    with path.open(encoding="utf-8") as log:
        return [json.loads(line) for line in log if line.strip()]


def usable(rows):
    """Return the reads that answered and carry the counter and the uptime."""
    return [
        row for row in rows
        if row.get("ok")
        and isinstance(row.get("requests"), int)
        and isinstance(row.get("uptime"), (int, float))
    ]


def continuity(reads):
    """Describe what breaks the log into pieces.

    Returns the number of restarts (the uptime went down), the number of
    times the counter went down without a restart, and the longest time
    between two reads in seconds.
    """
    restarts = counter_drops = 0
    longest = 0.0
    for earlier, later in zip(reads, reads[1:]):
        longest = max(longest, later["t0"] - earlier["t1"])
        if later["uptime"] < earlier["uptime"]:
            restarts += 1
        elif later["requests"] < earlier["requests"]:
            counter_drops += 1
    return restarts, counter_drops, longest


def request_windows(reads):
    """Find when the counter grew.

    Returns the list of (earliest, latest, step): a request started after
    `earliest` (the start of the read before, which still showed the old
    count) and before `latest` (the end of the read that showed the new
    count). `step` is how much the counter
    grew; more than 1 means several requests between two reads.
    """
    windows = []
    for earlier, later in zip(reads, reads[1:]):
        step = later["requests"] - earlier["requests"]
        if step > 0 and later["uptime"] >= earlier["uptime"]:
            windows.append((earlier["t0"], later["t1"], step))
    return windows


def gap_ranges(windows):
    """Return (at_least, at_most) seconds between each two requests."""
    return [
        (max(0.0, later[0] - earlier[1]), later[1] - earlier[0])
        for earlier, later in zip(windows, windows[1:])
    ]


def alert_report(reads):
    """Summarize the alert checks seen in the log.

    A number the panel did not send stays None ("not known").
    """
    def numbers(name):
        return [r[name] for r in reads if isinstance(r.get(name), (int, float))]

    good, late, ages = numbers("alert_good"), numbers("alert_late_max"), numbers("alert_good_age")
    return {
        "good_checks_grew": (good[-1] > good[0]) if len(good) > 1 else None,
        "late_max_ms": max(late) if late else None,
        "good_age_max_s": max(ages) if ages else None,
        "reads_without_good_age": len(reads) - len(ages),
    }


def failures(gaps, windows, counter_drops, alerts):
    """Return the reasons that make the run a FAIL."""
    found = []
    if any(step > 1 for _, _, step in windows):
        found.append("the counter grew by more than 1 between two reads")
    if counter_drops:
        found.append("the counter went down without a restart")
    if any(at_most < MIN_GAP_SECONDS for _, at_most in gaps):
        found.append(f"two requests were less than {MIN_GAP_SECONDS:g} s apart")
    if alerts["late_max_ms"] is not None and alerts["late_max_ms"] > ALERT_LATE_LIMIT_MS:
        found.append(f"an alert check was more than {ALERT_LATE_LIMIT_MS} ms late")
    if alerts["good_checks_grew"] is False:
        found.append("no new valid alert answer during the run")
    return found


def doubts(gaps, windows, restarts, longest_read_gap, alerts):
    """Return the reasons that keep the run from being a PASS."""
    found = []
    if len(windows) < MIN_REQUESTS_SEEN:
        found.append(f"only {len(windows)} request(s) seen, {MIN_REQUESTS_SEEN} needed")
    if restarts:
        found.append("the panel restarted; the rule holds within one start only")
    if longest_read_gap > MAX_READ_GAP_SECONDS:
        found.append(f"two reads were {longest_read_gap:.1f} s apart")
    if any(at_least < MIN_GAP_SECONDS for at_least, _ in gaps):
        found.append(f"a gap is not proven to be {MIN_GAP_SECONDS:g} s or more")
    if alerts["good_checks_grew"] is None or alerts["late_max_ms"] is None:
        found.append("the panel did not send the alert numbers")
    return found


def review(rows):
    """Return the report of a log as a dict; "verdict" is the result."""
    reads = usable(rows)
    restarts, counter_drops, longest = continuity(reads)
    windows = request_windows(reads)
    gaps = gap_ranges(windows)
    alerts = alert_report(reads)
    failed = failures(gaps, windows, counter_drops, alerts)
    unsure = doubts(gaps, windows, restarts, longest, alerts)
    shortest = min(gaps, default=None)
    return {
        "verdict": "FAIL" if failed else "NOT PROVEN" if unsure else "PASS",
        "reasons": failed + unsure,
        "reads": len(rows),
        "reads_usable": len(reads),
        "requests_seen": len(windows),
        "shortest_gap_s": None if shortest is None else [round(v, 1) for v in shortest],
        "longest_read_gap_s": round(longest, 1),
        "restarts": restarts,
        "alerts": alerts,
    }


def parse_args(argv=None):
    """Read the command line."""
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--host", help="address of the panel in the home network")
    parser.add_argument("--output", type=Path, help="new log file (JSON lines)")
    parser.add_argument("--review", type=Path, help="only judge a saved log")
    parser.add_argument("--minutes", type=float, default=12.0,
                        help="how long to watch (default 12)")
    parser.add_argument("--pause", type=float, default=1.0,
                        help="seconds between two reads (default 1)")
    args = parser.parse_args(argv)
    if args.review is None and not (args.host and args.output):
        parser.error("give --host and --output, or --review")
    return args


def main(argv=None):
    """Record or read a log, print the report, return the exit code."""
    args = parse_args(argv)
    try:
        if args.review:
            rows = read_log(args.review)
        else:
            rows = record(args.host, args.output, args.minutes, args.pause)
    except (OSError, ValueError) as problem:
        logger.error("{}", problem)
        return 1
    report = review(rows)
    print(json.dumps(report, indent=2))
    return EXIT_CODES[report["verdict"]]


if __name__ == "__main__":
    sys.exit(main())
