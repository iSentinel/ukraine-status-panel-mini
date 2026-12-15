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
--strict-timing it is failed, so a missing measurement is never a pass. Failed and slow requests to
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

    Returns (how many failed, milliseconds of the slowest, one answer or
    None when all failed).
    """
    with ThreadPoolExecutor(max_workers=burst) as pool:
        results = list(pool.map(
            lambda _: timed(lambda: read_status(client, host)), range(burst)))
    answers = [result for ok, _, result in results if ok]
    failed = burst - len(answers)
    return failed, max(ms for _, ms, _ in results), answers[0] if answers else None


def health(status):
    """The part of a status answer kept in the log."""
    row = {name: status.get(name) for name in NUMBERS + TIMINGS}
    row["safe"] = status.get("miniSafeMode") is True
    row["alert_ok"] = not status.get("miniAlertError")
    row["weather_ok"] = not status.get("miniWeatherError")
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
    failed, row["ms"]["status"], status = status_burst(client, host, burst)
    row["failed"] += ["status"] * failed
    row["status"] = health(status) if status else None
    return row


def run(host, output, minutes, pause, burst):
    """Load the panel for `minutes`; returns the rows written to `output`."""
    import requests

    require(re.fullmatch(HOST_RE, host), "invalid LAN host")
    rows = []
    end = time.monotonic() + minutes * 60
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
    time (timing_value); otherwise only the valid ones are used.

    Returns:
        tuple: (largest lateness in ms or None, True when known).
    """
    names = ("miniAlertLateMaxMs", "miniAlertLateNowMs")
    found = [s.get(name) for s in samples for name in names]
    values = [value for value in found if timing_value(value)]
    known = bool(samples) and len(values) == len(found)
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


def summarize(rows, strict=False):
    """The summary of a run and its verdict ("passed": true or false).

    With `strict` (--strict-timing) the run passes only when every status
    sample reports the alert check times and they stay within the limit.
    """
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
        report = summarize(rows, args.strict_timing)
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
