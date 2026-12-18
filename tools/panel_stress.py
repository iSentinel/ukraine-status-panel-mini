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
(miniAlertChecks) must grow, so that alert checks really ran, and every
answer must send the alert error as text ("" when none). The count of
valid alert answers (miniAlertGoodChecks) must grow too, and the last
valid answer must stay younger than ALERT_GOOD_AGE_LIMIT_S (60 s) in every
sample (miniAlertGoodAgeSec): checks that start on time but all fail do
not qualify. Only in the first FIRST_ANSWER_SECONDS after a restart, before
the first valid answer, may the age be missing. Failed and slow requests to
the panel are counted and shown, but do not fail the run by themselves:
while the panel downloads data it answers late. Each request waits up to
TIMEOUT for its answer, longer than the panel can be busy with one of its
own requests (PANEL_BUSY_SECONDS).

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
import math
import re
import statistics
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from loguru import logger

from panel_soak import HOST_RE, read_limited, read_status, require
from weather2_rate_check import ALERT_GOOD_AGE_LIMIT_S

# Screens asked in turn. A screen that is switched off is simply not shown.
SCREENS = ("time", "weather", "power", "voltage", "currency", "crypto",
           "svitlobot", "fuel")
# The longest the panel can be busy with one request of its own and serve
# no web request: 10 s for the connection and the TLS handshake plus 6 s
# for the answer (kHandshakeMs and kHttpMs in src/MiniClient.cpp). The
# panel does one thing at a time, so a request that arrives then waits.
PANEL_BUSY_SECONDS = 16
# Seconds to connect and to wait for the next piece of an answer. This is
# a limit for each single wait, not for the whole request (see
# REQUEST_SECONDS). It covers one busy time of the panel plus 4 s, so a
# request that arrives during a long alert check is counted as slow, not
# as lost. A browser waits much longer than this.
TIMEOUT = (4, PANEL_BUSY_SECONDS + 4)
# Time budget for one whole request, from asking to the last byte: one
# busy time of the panel plus 8 s for the answer. It is a checked budget,
# not a hard deadline: the time is checked when the headers have come and
# after every piece of the body (panel_soak.read_limited). The network
# library can read several times between two checks, so a request can run
# past the budget; it then counts as failed, with its real time.
REQUEST_SECONDS = PANEL_BUSY_SECONDS + 8
# Largest answer read for the small answers (settings, screen, notice).
MAX_ANSWER = 65536
# Largest settings page read. The panel sends the page compressed (gzip,
# about 64 KB in 0.6.1) and the size here counts the unpacked bytes: about
# 210 KB in 0.6.1, while src/webui.html is about 230 KB. 384 KB leaves room
# for the page to grow and still stops an answer that never ends.
MAX_PAGE = 384 * 1024
# An answer slower than this counts as slow in the summary: 4 s was the
# old status wait, so slow answers stay visible next to the failed ones.
SLOW_REQUEST_MS = 4000
# Version of the pass rules, written to every log row and the summary.
# 2: waits of TIMEOUT and REQUEST_SECONDS, restarts found by boot time.
# 3: a qualification also needs valid alert answers that keep coming
#    (miniAlertGoodChecks grows, miniAlertGoodAgeSec stays young).
CRITERIA_VERSION = 3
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
# Alert checks that got a valid answer since boot, and the age in seconds
# of the last valid answer (firmware 0.6.1 and later). The panel leaves the
# age out while alerts are off or before the first valid answer.
ALERT_GOOD = "miniAlertGoodChecks"
ALERT_GOOD_AGE = "miniAlertGoodAgeSec"
# After a restart the panel needs Wi-Fi, the exact time and one alert check
# before its first valid answer. Until then, and only during the first
# FIRST_ANSWER_SECONDS of uptime, a missing age is accepted.
FIRST_ANSWER_SECONDS = 180
# The alert check times every timing check needs (--strict-timing).
ALERT_TIMES = ("miniAlertLateMaxMs", "miniAlertLateNowMs")
# Groups of evidence numbers, each with its own flag in the log that tells
# whether every answer of a burst had all of them valid. The other numbers
# of TIMINGS are only shown: a build without the power schedule
# (USP_MINI_POWER 0) never sends the power times, and that is fine.
EVIDENCE = {"alert_times_complete": ALERT_TIMES,
            "alert_checks_complete": (ALERT_CHECKS,),
            "alert_good_complete": (ALERT_GOOD,)}
# Spare seconds on each side of a boot time window (boot_window): the two
# clocks and the rounding of the times in the log.
BOOT_SLACK_SECONDS = 0.5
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


def fetch(client, method, url, data=None, max_bytes=None):
    """One request; the answer must be HTTP 200 and is read to its end
    within REQUEST_SECONDS and `max_bytes` bytes (MAX_ANSWER unless given;
    the settings page uses MAX_PAGE). Returns its size."""
    limit = MAX_ANSWER if max_bytes is None else max_bytes
    asked = time.monotonic()
    with client.request(method, url, data=data, timeout=TIMEOUT,
                        allow_redirects=False, stream=True) as reply:
        require(reply.status_code == 200, f"HTTP {reply.status_code}")
        return len(read_limited(reply, asked, REQUEST_SECONDS, limit))


def screen_request(number):
    """The form of POST /api/screen for round `number`."""
    if number % ALERT_EVERY == ALERT_EVERY - 1:
        return {"test": "alert", "sec": 3}
    return {"page": SCREENS[number % len(SCREENS)]}


def status_burst(client, host, burst, start):
    """Ask the status `burst` times at once.

    `start` is the time.monotonic() value of the start of the run.
    Returns (the reasons of the failed requests, milliseconds of the
    slowest, the answers that came back, the boot time window of each
    answer; the lists are empty when all failed).
    """
    def ask(_):
        asked = time.monotonic() - start
        ok, ms, result = timed(lambda: read_status(
            client, host, TIMEOUT, REQUEST_SECONDS))
        return ok, ms, result, (asked, time.monotonic() - start)

    with ThreadPoolExecutor(max_workers=burst) as pool:
        results = list(pool.map(ask, range(burst)))
    answers = [result for ok, _, result, _ in results if ok]
    windows = [boot_window(result, when)
               for ok, _, result, when in results if ok]
    reasons = [result for ok, _, result, _ in results if not ok]
    return reasons, max(r[1] for r in results), answers, windows


def boot_window(answer, when):
    """When the panel started, in seconds of the run, by one answer.

    The panel reads its uptime (whole seconds) between the moment it was
    asked and the moment the answer ended, `when` = (asked, ended). So it
    started between asked - uptime - 1 and ended - uptime. Returns that
    window as (earliest, latest), widened by BOOT_SLACK_SECONDS, or None
    when the answer has no valid uptime.
    """
    uptime = answer.get("uptime")
    if type(uptime) is not int or uptime < 0:
        return None
    asked, ended = when
    return (asked - uptime - 1 - BOOT_SLACK_SECONDS,
            ended - uptime + BOOT_SLACK_SECONDS)


def common_boot(windows):
    """The part shared by all boot time windows, as [earliest, latest].

    Returns None when no window is known, and an empty window (earliest
    after latest) when they share nothing: the panel restarted.
    """
    known = [w for w in windows if w is not None]
    if not known:
        return None
    return [round(max(w[0] for w in known), 3),
            round(min(w[1] for w in known), 3)]


def merged_evidence(answers):
    """The times (TIMINGS) and the alert numbers of one burst.

    Each number is the largest valid value of the answers (timing_value),
    so a larger delay or an older alert answer seen by any answer is never
    lost, also when another answer lacks it. For each group of EVIDENCE a flag tells separately
    whether every answer had every number of the group valid.
    """
    merged = {}
    for name in TIMINGS + (ALERT_CHECKS, ALERT_GOOD, ALERT_GOOD_AGE):
        valid = [a.get(name) for a in answers if timing_value(a.get(name))]
        merged[name] = max(valid) if valid else None
    for flag, names in EVIDENCE.items():
        merged[flag] = all(timing_value(answer.get(name))
                           for answer in answers for name in names)
    return merged


def smallest_number(answers, name):
    """The smallest whole number `name` of the answers, or None."""
    values = [a.get(name) for a in answers if type(a.get(name)) is int]
    return min(values) if values else None


def health(answers, windows=()):
    """The part of the status answers of one burst kept in the log.

    The answers are joined the careful way: the smallest free memory and
    uptime (a restarted panel answers with a small uptime), safe mode or a
    source error when any answer shows it, and the evidence numbers of
    merged_evidence(). `windows` are the boot time windows of the answers
    (boot_window); "boot" keeps the part they share, and when they share
    nothing the panel restarted during the burst. An alert error that is
    not text counts as an error; "alert_error_reported" tells whether
    every answer sent it as text ("" means no error). "alert_fresh" tells
    whether every answer had a fresh alert source (answer_fresh). No names or
    addresses are kept.
    """
    errors = [a.get("miniAlertError") for a in answers]
    row = {name: smallest_number(answers, name) for name in NUMBERS}
    row["safe"] = any(a.get("miniSafeMode") is True for a in answers)
    row["boot"] = common_boot(windows)
    row["restart_in_burst"] = bool(row["boot"]) and \
        row["boot"][0] > row["boot"][1]
    # Every answer of the burst gave a valid boot time window.
    row["boot_complete"] = len(windows) == len(answers) > 0 and \
        all(w is not None for w in windows)
    row["alert_ok"] = all(error in (None, "") for error in errors)
    row["alert_error_reported"] = all(type(e) is str for e in errors)
    row["weather_ok"] = all(not a.get("miniWeatherError") for a in answers)
    # Judged per answer: joined numbers of a burst could hide a stale one.
    row["alert_fresh"] = all(answer_fresh(a) for a in answers)
    row.update(merged_evidence(answers))
    return row


def one_round(client, host, number, burst, start):
    """Do the requests of one round; returns its log row.

    `start` is the time.monotonic() value of the start of the run.
    """
    base = f"http://{host}"
    steps = [
        ("page", lambda: fetch(client, "GET", base + "/",
                               max_bytes=MAX_PAGE)),
        ("config", lambda: fetch(client, "GET", base + "/api/config")),
        ("screen", lambda: fetch(client, "POST", base + "/api/screen",
                                 screen_request(number))),
    ]
    if number % NOTICE_EVERY == NOTICE_EVERY - 1:
        steps.append(("notify", lambda: fetch(
            client, "POST", base + "/api/notify",
            {"text": "Stress test", "sec": 3})))
    row = {"n": number, "ms": {}, "failed": [], "why": {},
           "criteria": CRITERIA_VERSION}
    for name, action in steps:
        ok, row["ms"][name], result = timed(action)
        if not ok:
            row["failed"].append(name)
            row["why"][name] = result
    reasons, row["ms"]["status"], answers, windows = status_burst(
        client, host, burst, start)
    row["failed"] += ["status"] * len(reasons)
    if reasons:
        # Why each failed status request failed, for example "ReadTimeout".
        row["why"]["status"] = reasons
    row["status"] = health(answers, windows) if answers else None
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
            row = one_round(client, host, number, burst, start)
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
    ("alert_times_complete"; logs of 0.6.1 test tools before it was kept
    have no such flag); otherwise only the valid ones are used. Other
    times, such as those of the power schedule, are not needed.

    Returns:
        tuple: (largest lateness in ms or None, True when known).
    """
    found = [s.get(name) for s in samples for name in ALERT_TIMES]
    values = [value for value in found if timing_value(value)]
    known = bool(samples) and len(values) == len(found) and all(
        s.get("alert_times_complete", True) is True for s in samples)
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
    """Per kind of request: how many, how many failed, how many were slow
    (longer than SLOW_REQUEST_MS), median and slowest. For the status a
    round counts once, by the slowest answer of its burst."""
    report = {}
    for kind in ("page", "config", "screen", "notify", "status"):
        times = [row["ms"][kind] for row in rows if kind in row["ms"]]
        if times:
            report[kind] = {
                "requests": len(times),
                "failed": sum(row["failed"].count(kind) for row in rows),
                "slow": sum(ms > SLOW_REQUEST_MS for ms in times),
                "median_ms": int(statistics.median(times)),
                "max_ms": max(times),
            }
    return report


def failure_reasons(rows):
    """How often each failure was seen, such as {"config: HTTP 503": 5}.

    Rows of older logs have no reasons and add nothing. The status has a
    list of reasons, one for each failed request of its burst.
    """
    counts = {}
    for row in rows:
        for kind, reasons in row.get("why", {}).items():
            if isinstance(reasons, str):
                reasons = [reasons]
            for reason in reasons:
                key = f"{kind}: {reason}"
                counts[key] = counts.get(key, 0) + 1
    return counts


def uptime_went_down(earlier, later):
    """True when the uptime of `later` is below that of `earlier`."""
    up = (earlier.get("uptime"), later.get("uptime"))
    return all(type(u) is int for u in up) and up[1] < up[0]


def valid_boot(sample):
    """The boot time window of a sample as (earliest, latest), or None
    when it has none (logs before criteria 2) or an empty one."""
    boot = sample.get("boot")
    if not (isinstance(boot, list) and len(boot) == 2 and
            all(type(b) in (int, float) and math.isfinite(b)
                for b in boot)):
        return None
    return tuple(boot) if boot[0] <= boot[1] else None


def restarts_seen(samples):
    """How many restarts the status samples show.

    Counted are: a restart inside a burst ("restart_in_burst"), an uptime
    that goes down, and a boot time window that shares nothing with the
    part shared by all windows since the last restart. Comparing with all
    of them, not only with the sample before, also finds windows that
    overlap two by two but have no boot time in common.
    """
    count = sum(s.get("restart_in_burst") is True for s in samples)
    common = None   # the boot time shared since the last restart
    for earlier, later in zip([{}] + samples, samples):
        window = valid_boot(later)
        apart = window and common and \
            (window[1] < common[0] or common[1] < window[0])
        if uptime_went_down(earlier, later) or apart:
            count += 1
            common = window
        elif window:
            common = window if common is None else \
                (max(common[0], window[0]), min(common[1], window[1]))
    return count


def run_clock(rows):
    """The monotonic times ("mono") of the rounds, or None when unusable.

    Usable means: every round has one, as a finite number (not Infinity
    or NaN), never going back, and the rounds are numbered 0, 1, 2 ...
    with whole numbers and without a gap. Logs written before "mono" was
    kept have none and cannot qualify.
    """
    times = [row.get("mono") for row in rows]
    if not all(type(t) in (int, float) and math.isfinite(t) and t >= 0
               for t in times):
        return None
    if any(b < a for a, b in zip(times, times[1:])):
        return None
    numbers = [row.get("n") for row in rows]
    # True counts as 1 in Python, so the type is checked too.
    if not all(type(n) is int for n in numbers) or \
            numbers != list(range(len(rows))):
        return None
    return times


def largest_gap(times):
    """The longest time between two rounds, in seconds (0 for one round)."""
    return max((b - a for a, b in zip(times, times[1:])), default=0)


def count_grew(samples, name, flag):
    """True when the count `name` is valid in every sample, never goes
    down and grew from the first to the last sample.

    `flag` is the EVIDENCE flag that tells whether every answer of a burst
    had the count. Used for miniAlertChecks (alert checks that started)
    and for miniAlertGoodChecks (alert checks with a valid answer).
    """
    counts = [s.get(name) for s in samples]
    if not counts or not all(timing_value(c) for c in counts):
        return False
    if not all(s.get(flag) is True for s in samples):
        return False   # an answer of a burst lacked the count
    steady = all(b >= a for a, b in zip(counts, counts[1:]))
    return steady and counts[-1] > counts[0]


def count_change(samples, name):
    """How much the count `name` grew from the first to the last sample
    that has it, or None when fewer than two samples have it or it went
    down somewhere (a restart or a reset of the count)."""
    counts = [s[name] for s in samples if timing_value(s.get(name))]
    if len(counts) < 2 or any(b < a for a, b in zip(counts, counts[1:])):
        return None
    return counts[-1] - counts[0]


def answer_fresh(answer):
    """True when one status answer shows a fresh enough alert source.

    Fresh means: the last valid alert answer is younger than
    ALERT_GOOD_AGE_LIMIT_S (miniAlertGoodAgeSec). The panel leaves the age
    out while alerts are off and before its first valid answer. A missing
    age is accepted only right after a restart: no valid answer yet
    (miniAlertGoodChecks 0) and less than FIRST_ANSWER_SECONDS of uptime.
    A broken age counts as missing. Each answer is judged on its own,
    before the answers of a burst are joined (health()).
    """
    age = answer.get(ALERT_GOOD_AGE)
    if timing_value(age):
        return age < ALERT_GOOD_AGE_LIMIT_S
    uptime = answer.get("uptime")
    return answer.get(ALERT_GOOD) == 0 and type(uptime) is int and \
        0 <= uptime < FIRST_ANSWER_SECONDS


def alert_answers_fresh(samples):
    """True when every answer of every sample was fresh (answer_fresh).

    The age counts from the last answer that worked, so it grows while
    checks start on time but fail (for example "TLS heap after trust").
    So alerts that are off, a broken number or a long time without any
    valid answer never pass. Logs without "alert_fresh" (older pass
    rules) do not pass either.
    """
    return bool(samples) and all(
        sample.get("alert_fresh") is True for sample in samples)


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
        # Every status sample proves the panel kept running: each answer
        # gave a valid boot time window (restarts_seen uses them).
        "boot_evidence_complete": bool(samples) and all(
            s.get("boot_complete") is True and valid_boot(s)
            for s in samples),
        # Every round was made with the current pass rules: an older log
        # keeps the verdict of its own rules and is no qualification now.
        "criteria_current": all(
            row.get("criteria") == CRITERIA_VERSION for row in rows),
        "alert_checks_started": count_grew(samples, ALERT_CHECKS,
                                           "alert_checks_complete"),
        "alert_answers_grew": count_grew(samples, ALERT_GOOD,
                                         "alert_good_complete"),
        "alert_answers_fresh": alert_answers_fresh(samples),
        "alert_error_reported": all(
            s.get("alert_error_reported") is True for s in samples),
        "timing_complete": report["alert_timing_complete"],
        "alert_checks_on_time": report["alert_checks_on_time"] is True,
    }
    return {"checks": checks, "largest_gap_seconds": gap,
            "passed": all(checks.values())}


def alert_summary(samples, strict):
    """The alert part of the summary.

    How late the alert checks were (alert_lateness, alert_verdict), how
    many alert checks started and how many got a valid answer during the
    run (None after a restart), and the oldest the last valid alert answer
    was at a sample (None when the panel never sent the age).
    """
    late_ms, known = alert_lateness(samples)
    return {
        "alert_late_max_ms": late_ms,
        "alert_timing_complete": known,
        "alert_checks_on_time": alert_verdict(late_ms, known, strict),
        "alert_checks_started": count_change(samples, ALERT_CHECKS),
        "alert_answers_good": count_change(samples, ALERT_GOOD),
        "alert_good_age_max_s": highest(samples, ALERT_GOOD_AGE),
    }


def summarize(rows, strict=False, qualify=False):
    """The summary of a run and its verdict ("passed": true or false).

    With `strict` (--strict-timing) the run passes only when every status
    sample reports the alert check times and they stay within the limit.
    With `qualify` (--qualify, which includes `strict`) it must also be a
    complete qualification run (see qualification()).
    """
    strict = strict or qualify
    samples = [row["status"] for row in rows if row["status"]]
    restarts = restarts_seen(samples)
    last = rows[-1]["status"]
    report = {
        "criteria_versions": sorted({row.get("criteria", 1) for row in rows}),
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
    report.update(alert_summary(samples, strict))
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
        # Only standard JSON: no Infinity or NaN in the summary.
        text = json.dumps(report, indent=2, allow_nan=False)
    except (OSError, ImportError, ValueError, TypeError, KeyError) as exc:
        logger.error("FAIL: {}", exc)
        return 1
    print(text)
    if not report["passed"]:
        logger.warning("the run did not pass")
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
