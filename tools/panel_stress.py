#!/usr/bin/env python3
"""Keep a panel busy for a while and check that it stays healthy.

The test loads the panel the way people can: it opens the settings page
again and again, reads the settings and the status, switches the screens,
shows the test alert and a short message. With --burst it also sends
several status requests at the same moment, as several open browser tabs
would. It never changes a setting and installs nothing.

One round, repeated every --pause seconds for --minutes:
    GET  /                the settings page (the largest answer)
    GET  /api/config      the settings
    POST /api/screen      the next screen of the list (or, now and then,
                          the test alert for 3 seconds)
    POST /api/notify      every 10th round: the message "Stress test"
    GET  /api/status      --burst times at once; one answer is recorded

Each round is appended to --output as one JSON line (free memory, uptime,
which requests failed, why, and how long they took), so a stopped run keeps
everything done so far. An existing output file is never overwritten. At
the end, or with --review, a JSON summary is printed. For the status the
summary counts rounds as "requests" and shows the slowest answer of each
burst; "failed" counts single requests.

The run passes when the panel did not restart, did not go to safe mode,
answered the last status request, its alert source had no error at the
end, and no alert check started (or was still waiting) more than
ALERT_LATE_LIMIT_MS later than planned (miniAlertLateMaxMs and
miniAlertLateNowMs, from 0.6.1 on). A log without these numbers shows
"alert_checks_on_time": null and is not failed by them; with
--strict-timing it is failed, so a missing measurement is never a pass.
--qualify (a full timing qualification, docs/LOAD_TIMING.md) adds: at
least QUALIFY_SECONDS of run, a status answer in every round, no more than
QUALIFY_GAP_SECONDS between rounds, and the alert check count
(miniAlertChecks) must grow, so that alert checks really ran. Failed and slow requests to
the panel are counted and shown, but do not fail the run by themselves:
while the panel downloads data it answers late.

The summary also shows, under "slowest", the longest time of the panel's
own requests to the data sources (alerts, weather, power schedule, bank
and crypto rates) seen in the status during the run. To measure them on
a slow network, slow down the panel's Wi-Fi as described in
docs/LOAD_TIMING.md and run this test at the same time.

Examples:
    python3 tools/panel_stress.py --host 192.0.2.10 --output stress.jsonl
    python3 tools/panel_stress.py --host 192.0.2.10 --output stress.jsonl \\
        --minutes 30 --pause 2 --burst 3
    python3 tools/panel_stress.py --review stress.jsonl
    python3 tools/panel_stress.py --help

Exit codes: 0 passed, 1 invalid input or the log cannot be read,
2 the run did not pass.

Needs: Python 3.8+, loguru and requests (pip install loguru requests).
"""

import argparse
import json
import re
import statistics
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from loguru import logger

from panel_soak import HOST_RE, read_status, require

# Screens asked in turn. A screen that is switched off is simply not shown.
SCREENS = ("time", "weather", "power", "voltage", "currency", "crypto",
           "svitlobot", "fuel")
TIMEOUT = (4, 8)   # seconds to connect and to wait for an answer
NOTICE_EVERY = 10  # a message every 10th round
ALERT_EVERY = 7    # the test alert every 7th round
# Numbers copied from the status into the log (no names, no addresses).
NUMBERS = ("uptime", "heap", "maxblk", "lowHeap", "lowBlk", "contstk",
           "miniStackNow")
# Times of the panel's own requests and of its alert checks, in ms, copied
# into the log too. A firmware older than 0.6.1 has no miniAlertLateMaxMs.
TIMINGS = ("miniAlertLateMaxMs", "miniAlertLateNowMs",
           "miniAlertElapsedMs", "miniAlertHandshakeMs",
           "miniWeatherElapsedMs", "miniWeatherHandshakeMs",
           "miniPowerElapsedMs", "miniPowerHandshakeMs",
           "miniCryptoMs", "miniCurrencyMs")
# The latest an alert check may start. The longest request of the panel
# waits 10 s for the connection and 6 s for the answer (kHandshakeMs and
# kHttpMs in src/MiniClient.cpp), then 2 s pass before the next one
# (kNetworkGapMs); 4 s more are left for the name lookup and the web page.
ALERT_LATE_LIMIT_MS = 22000
# Alert checks started since boot (firmware 0.6.1 and later): it must grow
# during a qualification run, or no alert check was seen at all.
ALERT_CHECKS = "miniAlertChecks"
# Numbers that serve as evidence of the alert check times.
EVIDENCE = TIMINGS + (ALERT_CHECKS,)
# A qualification run (--qualify): at least 30 minutes, a status answer in
# every round and no more than 30 s between two rounds.
QUALIFY_SECONDS = 1800
QUALIFY_GAP_SECONDS = 30


def timed(action):
    """Run `action`; returns (True when it worked, milliseconds, its result).

    After a failure the result is a short reason instead: "HTTP 503" for an
    answer with another code, or the kind of the network error (its text
    could hold the address of the panel, so it is not kept).
    """
    import requests

    started = time.monotonic()
    try:
        result = action()
        ok = True
    except ValueError as error:
        result, ok = str(error), False
    except requests.RequestException as error:
        result, ok = type(error).__name__, False
    return ok, int((time.monotonic() - started) * 1000), result


def fetch(client, method, url, data=None):
    """One request; the answer is read to its end and must be HTTP 200."""
    reply = client.request(method, url, data=data, timeout=TIMEOUT,
                           allow_redirects=False)
    require(reply.status_code == 200, f"HTTP {reply.status_code}")
    return len(reply.content)


def screen_request(number):
    """The form of POST /api/screen for round `number`."""
    if number % ALERT_EVERY == ALERT_EVERY - 1:
        return {"test": "alert", "sec": 3}
    return {"page": SCREENS[number % len(SCREENS)]}


def status_burst(client, host, burst):
    """Ask the status `burst` times at once.

    Returns (how many failed, milliseconds of the slowest, the answers
    that came back; an empty list when all failed).
    """
    with ThreadPoolExecutor(max_workers=burst) as pool:
        results = list(pool.map(
            lambda _: timed(lambda: read_status(client, host)), range(burst)))
    answers = [result for ok, _, result in results if ok]
    failed = burst - len(answers)
    return failed, max(ms for _, ms, _ in results), answers


def merged_evidence(answers):
    """The evidence numbers (EVIDENCE) of all answers of one burst.

    Each number is the largest valid value of the answers (timing_value),
    so a larger delay seen by any answer is never lost, also when another
    answer lacks it. "evidence_complete" tells separately whether every
    answer had every number valid.
    """
    merged = {}
    complete = True
    for name in EVIDENCE:
        values = [answer.get(name) for answer in answers]
        valid = [value for value in values if timing_value(value)]
        complete = complete and len(valid) == len(values)
        merged[name] = max(valid) if valid else None
    merged["evidence_complete"] = complete
    return merged


def smallest_number(answers, name):
    """The smallest whole number `name` of the answers, or None."""
    values = [a.get(name) for a in answers if type(a.get(name)) is int]
    return min(values) if values else None


def health(answers):
    """The part of the status answers of one burst kept in the log.

    The answers are joined the careful way: the smallest free memory and
    uptime (a restarted panel answers with a small uptime), safe mode or a
    source error when any answer shows it, and the evidence numbers of
    merged_evidence(). No names or addresses are kept.
    """
    row = {name: smallest_number(answers, name) for name in NUMBERS}
    row["safe"] = any(a.get("miniSafeMode") is True for a in answers)
    row["alert_ok"] = all(not a.get("miniAlertError") for a in answers)
    row["weather_ok"] = all(not a.get("miniWeatherError") for a in answers)
    row.update(merged_evidence(answers))
    return row


def one_round(client, host, number, burst):
    """Do the requests of one round; returns its log row."""
    base = f"http://{host}"
    steps = [
        ("page", lambda: fetch(client, "GET", base + "/")),
        ("config", lambda: fetch(client, "GET", base + "/api/config")),
        ("screen", lambda: fetch(client, "POST", base + "/api/screen",
                                 screen_request(number))),
    ]
    if number % NOTICE_EVERY == NOTICE_EVERY - 1:
        steps.append(("notify", lambda: fetch(
            client, "POST", base + "/api/notify",
            {"text": "Stress test", "sec": 3})))
    row = {"n": number, "ms": {}, "failed": [], "why": {}}
    for name, action in steps:
        ok, row["ms"][name], result = timed(action)
        if not ok:
            row["failed"].append(name)
            row["why"][name] = result
    failed, row["ms"]["status"], answers = status_burst(client, host, burst)
    row["failed"] += ["status"] * failed
    row["status"] = health(answers) if answers else None
    return row


def run(host, output, minutes, pause, burst):
    """Load the panel for `minutes`; returns the rows written to `output`."""
    import requests

    require(re.fullmatch(HOST_RE, host), "invalid LAN host")
    rows = []
    start = time.monotonic()
    end = start + minutes * 60
    with output.open("x", encoding="utf-8") as log, \
            requests.Session() as client:
        client.trust_env = False   # never send panel requests through a proxy
        # A new connection for every request. The panel closes an idle
        # connection after 2 seconds; a request sent at that moment on the
        # old connection fails at once (a browser sends it again by itself),
        # and that would be counted as a failure of the panel.
        client.headers["Connection"] = "close"
        number = 0
        while time.monotonic() < end:
            row = one_round(client, host, number, burst)
            row["t"] = int(time.time())
            # Seconds since the start by a clock that never jumps; a
            # qualification measures the run by this (--qualify).
            row["mono"] = round(time.monotonic() - start, 3)
            log.write(json.dumps(row, sort_keys=True) + "\n")
            log.flush()
            rows.append(row)
            if row["failed"]:
                logger.warning("round {}: failed {}", number, row["failed"])
            number += 1
            time.sleep(pause)
    return rows


def read_log(path):
    """The rows of a log written by run()."""
    rows = [json.loads(line) for line in
            Path(path).read_text(encoding="utf-8").splitlines() if line.strip()]
    require(rows and all(isinstance(row, dict) and "ms" in row for row in rows),
            "not a stress log")
    return rows


def lowest(samples, name):
    """The smallest value of a status number, or None when never reported."""
    values = [s[name] for s in samples if isinstance(s.get(name), int)]
    return min(values) if values else None


def highest(samples, name):
    """The largest value of a status number, or None when never reported."""
    values = [s[name] for s in samples if isinstance(s.get(name), int)]
    return max(values) if values else None


def timing_value(value):
    """True for a time the panel can report: a whole number 0..2**32-1.

    True and False are refused even though Python counts them as numbers.
    """
    return type(value) is int and 0 <= value <= 0xFFFFFFFF


def alert_lateness(samples):
    """The most an alert check was late in the run, and whether it is known.

    Both the late checks that ended (miniAlertLateMaxMs) and a check still
    waiting at a sample (miniAlertLateNowMs) count. The value is known only
    when every status sample has both numbers and each one is a valid
    time (timing_value), and no answer of a burst lacked one
    ("evidence_complete"); otherwise only the valid ones are used.

    Returns:
        tuple: (largest lateness in ms or None, True when known).
    """
    names = ("miniAlertLateMaxMs", "miniAlertLateNowMs")
    found = [s.get(name) for s in samples for name in names]
    values = [value for value in found if timing_value(value)]
    known = bool(samples) and len(values) == len(found) and all(
        s.get("evidence_complete", True) is True for s in samples)
    return (max(values) if values else None), known


def alert_verdict(late_ms, known, strict):
    """True, False or None (no evidence) for the alert check times.

    True only when every sample has valid numbers within the limit. A
    delay over the limit is always False. Otherwise the evidence is missing
    or broken: None without --strict-timing (a log of an older firmware does
    not fail the run), False with it.
    """
    if late_ms is not None and late_ms > ALERT_LATE_LIMIT_MS:
        return False
    if late_ms is None or not known:
        return False if strict else None
    return True


def request_times(rows):
    """Per kind of request: how many, how many failed, median and slowest."""
    report = {}
    for kind in ("page", "config", "screen", "notify", "status"):
        times = [row["ms"][kind] for row in rows if kind in row["ms"]]
        if times:
            report[kind] = {
                "requests": len(times),
                "failed": sum(row["failed"].count(kind) for row in rows),
                "median_ms": int(statistics.median(times)),
                "max_ms": max(times),
            }
    return report


def failure_reasons(rows):
    """How often each failure was seen, such as {"config: HTTP 503": 5}.

    Rows of older logs have no reasons and add nothing.
    """
    counts = {}
    for row in rows:
        for kind, reason in row.get("why", {}).items():
            key = f"{kind}: {reason}"
            counts[key] = counts.get(key, 0) + 1
    return counts


def run_clock(rows):
    """The monotonic times ("mono") of the rounds, or None when unusable.

    Usable means: every round has one, as a number, never going back, and
    the rounds are numbered 0, 1, 2 ... without a gap. Logs written before
    "mono" was kept have none and cannot qualify.
    """
    times = [row.get("mono") for row in rows]
    if not all(type(t) in (int, float) and t >= 0 for t in times):
        return None
    if any(b < a for a, b in zip(times, times[1:])):
        return None
    if [row.get("n") for row in rows] != list(range(len(rows))):
        return None
    return times


def largest_gap(times):
    """The longest time between two rounds, in seconds (0 for one round)."""
    return max((b - a for a, b in zip(times, times[1:])), default=0)


def alert_checks_grew(samples):
    """True when the alert check count is valid in every sample, never goes
    down and grew from the first to the last sample.

    It counts alert checks that started, not answers that worked: whether
    the alert source answered is shown by "alert_ok" and the source errors.
    """
    counts = [s.get(ALERT_CHECKS) for s in samples]
    if not counts or not all(timing_value(c) for c in counts):
        return False
    steady = all(b >= a for a, b in zip(counts, counts[1:]))
    return steady and counts[-1] > counts[0]


def qualification(rows, report, healthy):
    """The checks of a full timing qualification run (--qualify).

    A run that passes the stress test can still be too short, miss status
    answers or never see an alert check; this tells such a run apart from
    a completed qualification. `healthy` is the verdict of the stress test
    itself (no restart, no safe mode, alerts working at the end), so the
    qualification never passes without it.
    """
    samples = [row["status"] for row in rows if row["status"]]
    times = run_clock(rows)
    gap = largest_gap(times) if times else None
    checks = {
        "stress_test_passed": healthy,
        "clock_usable": times is not None,
        "long_enough": bool(times) and times[-1] - times[0] >= QUALIFY_SECONDS,
        "status_every_round": report["rounds_without_status"] == 0,
        "no_long_gaps": gap is not None and gap <= QUALIFY_GAP_SECONDS,
        "alert_checks_started": alert_checks_grew(samples),
        "timing_complete": report["alert_timing_complete"],
        "alert_checks_on_time": report["alert_checks_on_time"] is True,
    }
    return {"checks": checks, "largest_gap_seconds": gap,
            "passed": all(checks.values())}


def summarize(rows, strict=False, qualify=False):
    """The summary of a run and its verdict ("passed": true or false).

    With `strict` (--strict-timing) the run passes only when every status
    sample reports the alert check times and they stay within the limit.
    With `qualify` (--qualify, which includes `strict`) it must also be a
    complete qualification run (see qualification()).
    """
    strict = strict or qualify
    samples = [row["status"] for row in rows if row["status"]]
    uptimes = [s["uptime"] for s in samples if isinstance(s.get("uptime"), int)]
    restarts = sum(later < earlier for earlier, later in zip(uptimes, uptimes[1:]))
    last = rows[-1]["status"]
    report = {
        "rounds": len(rows),
        "seconds": rows[-1]["t"] - rows[0]["t"],
        "requests": request_times(rows),
        "failure_reasons": failure_reasons(rows),
        "restarts": restarts,
        "safe_mode_seen": any(s["safe"] for s in samples),
        "rounds_without_status": sum(row["status"] is None for row in rows),
        "alert_source_errors": sum(not s["alert_ok"] for s in samples),
        "weather_source_errors": sum(not s["weather_ok"] for s in samples),
        "lowest": {name: lowest(samples, name) for name in NUMBERS[1:]},
        "slowest": {name: highest(samples, name) for name in TIMINGS},
        "answered_at_the_end": last is not None,
    }
    late_ms, known = alert_lateness(samples)
    report["alert_late_max_ms"] = late_ms
    report["alert_timing_complete"] = known
    report["alert_checks_on_time"] = alert_verdict(late_ms, known, strict)
    report["passed"] = bool(
        last and not restarts and not report["safe_mode_seen"]
        and last["alert_ok"] and report["alert_checks_on_time"] is not False)
    if qualify:
        report["qualification"] = qualification(rows, report,
                                                report["passed"])
        report["passed"] = report["qualification"]["passed"]
    return report


def parse_args(argv=None):
    """Read the command line."""
    parser = argparse.ArgumentParser(
        description=__doc__.split("\n")[0],
        epilog="The test only reads, switches screens and shows the test "
               "alert and a message. It never changes a setting.")
    parser.add_argument("--host", help="address of the panel in the home network")
    parser.add_argument("--output", type=Path, help="new log file (JSON lines)")
    parser.add_argument("--review", type=Path, help="summarize a saved log; "
                        "no panel is asked")
    parser.add_argument("--minutes", type=int, default=15,
                        help="how long to load the panel, 1 to 240 (15)")
    parser.add_argument("--pause", type=float, default=3.0,
                        help="seconds between rounds, 0.5 to 60 (3)")
    parser.add_argument("--burst", type=int, default=2,
                        help="status requests sent at once, 1 to 6 (2)")
    parser.add_argument("--strict-timing", action="store_true",
                        help="fail the run when the panel does not report "
                        "the alert check times (firmware 0.6.1 and later)")
    parser.add_argument("--qualify", action="store_true",
                        help="a full timing qualification: --strict-timing, "
                        "at least 30 minutes, a status answer every round, "
                        "no gap over 30 s and alert checks seen")
    args = parser.parse_args(argv)
    if bool(args.host) == bool(args.review) or bool(args.host) != bool(args.output):
        parser.error("use --host with --output, or --review alone")
    if not (1 <= args.minutes <= 240 and 0.5 <= args.pause <= 60
            and 1 <= args.burst <= 6):
        parser.error("--minutes, --pause or --burst is outside its limits")
    return args


def main(argv=None):
    """Run or review, print the summary and return the exit code."""
    args = parse_args(argv)
    try:
        rows = (run(args.host, args.output, args.minutes, args.pause, args.burst)
                if args.host else read_log(args.review))
        report = summarize(rows, args.strict_timing, args.qualify)
    except (OSError, ImportError, ValueError, TypeError, KeyError) as exc:
        logger.error("FAIL: {}", exc)
        return 1
    print(json.dumps(report, indent=2))
    if not report["passed"]:
        logger.warning("the run did not pass")
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
