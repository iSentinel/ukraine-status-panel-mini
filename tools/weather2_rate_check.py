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
    FAIL          a range ends below 60 seconds, a counter went down
                  without a restart, an alert check was too late, valid
                  alert answers stopped, or the last valid alert answer
                  was 60 seconds old or older
    NOT PROVEN    everything else: too few requests seen, the panel
                  restarted, two reads covered too much time (a slow
                  read counts in full), the counter grew by more than
                  one between two reads, a range includes 60 seconds
                  (for example "58 to 61"), the panel did not answer
                  for a while at the start or the end, or it did not
                  send a usable alert number in every read (a negative
                  or broken number is not usable)

The rule holds within one start of the panel, so the reads before and
after a restart are judged apart, and a restart is never a pass.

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

Exit codes: 0 PASS, 1 invalid input or a log that cannot be read or has
damaged clock values, 2 FAIL, 3 NOT PROVEN.

Needs: Python 3.8+, loguru and requests (pip install loguru requests).
See also docs/SECOND_WEATHER_QUALIFICATION.md, check 4b.
"""
import argparse
import json
import math
import sys
import time
from pathlib import Path

from loguru import logger

# The shortest allowed time between two requests, in seconds
MIN_GAP_SECONDS = 60.0
# At least this many requests must be seen, so that there are two gaps
MIN_REQUESTS_SEEN = 3
# Two reads that cover more than this, from the start of the first to the
# end of the second, leave a hole in the log
MAX_READ_SPAN_SECONDS = 10.0
# The last valid alert answer must be younger than this, in seconds
ALERT_GOOD_AGE_LIMIT_S = 60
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


def checked_rows(rows):
    """Return the rows when their clock values can be trusted.

    Every row needs "t0" and "t1" as finite numbers with t0 <= t1, and
    the rows must be in the order they were read. Anything else raises
    ValueError: a damaged log is not judged at all.
    """
    last_end = -math.inf
    for number, row in enumerate(rows, start=1):
        times = [row.get("t0"), row.get("t1")] if isinstance(row, dict) else []
        good = len(times) == 2 and all(
            isinstance(t, (int, float)) and not isinstance(t, bool) and math.isfinite(t)
            for t in times)
        if not good or times[0] > times[1] or times[0] < last_end:
            raise ValueError(f"row {number}: the clock values are missing or out of order")
        last_end = times[1]
    return rows


def read_log(path):
    """Return the rows of a saved log; ValueError when it is damaged."""
    with path.open(encoding="utf-8") as log:
        return checked_rows([json.loads(line) for line in log if line.strip()])


def is_amount(value):
    """True for a finite number of zero or more (not True/False, not NaN)."""
    return (isinstance(value, (int, float)) and not isinstance(value, bool)
            and math.isfinite(value) and value >= 0)


def is_count(value):
    """True for a whole number of zero or more, as a counter must be."""
    return isinstance(value, int) and is_amount(value)


# What each number of the panel must look like to be used at all
VALID = {
    "uptime": is_amount, "requests": is_count, "alert_good": is_count,
    "alert_good_age": is_amount, "alert_late_max": is_amount,
}


def known(read, name):
    """True when the read carries a usable value of `name`."""
    return VALID[name](read.get(name))


def usable(rows):
    """Return the reads that answered and carry the counter and the uptime."""
    return [
        row for row in rows
        if row.get("ok") and known(row, "requests") and known(row, "uptime")
    ]


def epochs(reads):
    """Split the reads at every restart of the panel (the uptime went down).

    The rule holds within one start only, so each part is judged alone.
    """
    parts = [[]]
    for read in reads:
        if parts[-1] and read["uptime"] < parts[-1][-1]["uptime"]:
            parts.append([])
        parts[-1].append(read)
    return [part for part in parts if part]


def longest_span(reads):
    """Return the longest time one pair of reads covers, in seconds.

    It runs from the start of one read to the end of the next, so a slow
    read counts in full: nothing is known about the time inside it.
    """
    return max((later["t1"] - earlier["t0"]
                for earlier, later in zip(reads, reads[1:])), default=0.0)


def went_down(reads, name):
    """Count how often the number `name` got smaller from one read to the next."""
    values = [read[name] for read in reads if known(read, name)]
    return sum(1 for earlier, later in zip(values, values[1:]) if later < earlier)


def request_windows(reads):
    """Find when the counter grew within one start of the panel.

    Returns the list of (earliest, latest, step): a request started after
    `earliest` (the start of the read before, which still showed the old
    count) and before `latest` (the end of the read that showed the new
    count). `step` is how much the counter grew; more than 1 means
    several requests between two reads.
    """
    return [
        (earlier["t0"], later["t1"], later["requests"] - earlier["requests"])
        for earlier, later in zip(reads, reads[1:])
        if later["requests"] > earlier["requests"]
    ]


def gap_ranges(windows):
    """Return (at_least, at_most) seconds between each two requests.

    Several requests inside one window (step above 1) were at most the
    width of the window apart, divided among them; nothing is known
    about the least, so it is 0.
    """
    ranges = []
    for index, (earliest, latest, step) in enumerate(windows):
        if step > 1:
            ranges.append((0.0, (latest - earliest) / (step - 1)))
        if index:
            before = windows[index - 1]
            ranges.append((max(0.0, earliest - before[1]), latest - before[0]))
    return ranges


def unread_ends(rows, reads):
    """Return the seconds at the start and the end of the log without an answer.

    Failed reads before the first good one and after the last good one
    are time the log does not cover, although the run was going on.
    """
    if not rows or not reads:
        return 0.0
    return (reads[0]["t0"] - rows[0]["t0"]) + (rows[-1]["t1"] - reads[-1]["t1"])


def alert_report(parts):
    """Summarize the alert checks seen in the log.

    `parts` are the reads of each start of the panel. The largest values
    come from every read that has them, so one read without a number
    cannot hide a bad value of another read. A number the panel did not
    send, or a negative or broken one, is "not known".
    """
    reads = [read for part in parts for read in part]

    def values(name):
        return [read[name] for read in reads if known(read, name)]

    late, ages = values("alert_late_max"), values("alert_good_age")
    grew = [counts[-1] > counts[0] for counts in
            ([r["alert_good"] for r in part if known(r, "alert_good")] for part in parts)
            if len(counts) > 1]
    return {
        "good_checks_grew": all(grew) if grew else None,
        "good_checks_went_down": sum(went_down(part, "alert_good") for part in parts),
        "late_max_ms": max(late) if late else None,
        "good_age_max_s": max(ages) if ages else None,
        "reads_without_good_checks": len(reads) - len(values("alert_good")),
        "reads_without_late_max": len(reads) - len(late),
        "reads_without_good_age": len(reads) - len(ages),
    }


def failures(gaps, counter_drops, alerts):
    """Return the reasons that make the run a FAIL."""
    found = []
    if counter_drops:
        found.append("the request counter went down without a restart")
    if any(at_most < MIN_GAP_SECONDS for _, at_most in gaps):
        found.append(f"two requests were less than {MIN_GAP_SECONDS:g} s apart")
    if alerts["late_max_ms"] is not None and alerts["late_max_ms"] > ALERT_LATE_LIMIT_MS:
        found.append(f"an alert check was more than {ALERT_LATE_LIMIT_MS} ms late")
    if alerts["good_checks_grew"] is False:
        found.append("no new valid alert answer during the run")
    if alerts["good_checks_went_down"]:
        found.append("the count of valid alert answers went down without a restart")
    if alerts["good_age_max_s"] is not None and alerts["good_age_max_s"] >= ALERT_GOOD_AGE_LIMIT_S:
        found.append(f"the last valid alert answer was {ALERT_GOOD_AGE_LIMIT_S} s old or older")
    return found


def alert_doubts(alerts):
    """Return what is not known about the alert checks."""
    found = []
    if (alerts["good_checks_grew"] is None or alerts["reads_without_good_checks"]
            or alerts["reads_without_late_max"]):
        found.append("the panel did not send the alert numbers in every read")
    if alerts["reads_without_good_age"]:
        found.append("the age of the last valid alert answer is not known in every read")
    return found


def doubts(gaps, windows, restarts, span, unread):
    """Return the reasons, other than the alerts, that keep the run from a PASS."""
    found = []
    if len(windows) < MIN_REQUESTS_SEEN:
        found.append(f"only {len(windows)} request(s) seen, {MIN_REQUESTS_SEEN} needed")
    if restarts:
        found.append("the panel restarted; the rule holds within one start only")
    if span > MAX_READ_SPAN_SECONDS:
        found.append(f"two reads covered {span:.1f} s, more than {MAX_READ_SPAN_SECONDS:g} s")
    if any(step > 1 for _, _, step in windows):
        found.append("the counter grew by more than 1 between two reads")
    if any(at_least < MIN_GAP_SECONDS for at_least, _ in gaps):
        found.append(f"a gap is not proven to be {MIN_GAP_SECONDS:g} s or more")
    if unread > MAX_READ_SPAN_SECONDS:
        found.append(f"the panel did not answer for {unread:.1f} s at the start or the end")
    return found


def review(rows):
    """Return the report of a log as a dict; "verdict" is the result."""
    reads = usable(checked_rows(rows))
    parts = epochs(reads)
    unread = unread_ends(rows, reads)
    windows = [window for part in parts for window in request_windows(part)]
    gaps = [gap for part in parts for gap in gap_ranges(request_windows(part))]
    span = max((longest_span(part) for part in parts), default=0.0)
    alerts = alert_report(parts)
    failed = failures(gaps, sum(went_down(part, "requests") for part in parts), alerts)
    unsure = doubts(gaps, windows, len(parts) - 1, span, unread) + alert_doubts(alerts)
    shortest = min(gaps, default=None)
    return {
        "verdict": "FAIL" if failed else "NOT PROVEN" if unsure else "PASS",
        "reasons": failed + unsure,
        "reads": len(rows),
        "reads_usable": len(reads),
        "unread_at_ends_s": round(unread, 1),
        "requests_seen": len(windows),
        "shortest_gap_s": None if shortest is None else [round(v, 1) for v in shortest],
        "longest_read_span_s": round(span, 1),
        "restarts": max(0, len(parts) - 1),
        "alerts": alerts,
    }


def positive(text):
    """Read a command line number that must be finite and above zero."""
    value = float(text)
    if not math.isfinite(value) or value <= 0:
        raise argparse.ArgumentTypeError(f"{text!r} is not a number above zero")
    return value


def parse_args(argv=None):
    """Read the command line."""
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--host", help="address of the panel in the home network")
    parser.add_argument("--output", type=Path, help="new log file (JSON lines)")
    parser.add_argument("--review", type=Path, help="only judge a saved log")
    parser.add_argument("--minutes", type=positive, default=12.0,
                        help="how long to watch (default 12)")
    parser.add_argument("--pause", type=positive, default=1.0,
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
        report = review(rows)
    except (OSError, ValueError) as problem:
        logger.error("{}", problem)
        return 1
    print(json.dumps(report, indent=2))
    return EXIT_CODES[report["verdict"]]


if __name__ == "__main__":
    sys.exit(main())
