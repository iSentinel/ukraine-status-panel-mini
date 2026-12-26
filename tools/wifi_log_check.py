#!/usr/bin/env python3
"""Check the Wi-Fi journal on a real panel (issue 42, PR 66).

The script restarts a panel many times, either by a firmware update over
Wi-Fi or by a plain restart, and after each restart it notes:

* how many seconds the panel needed to answer on the network again,
* the Wi-Fi journal (``wifiLog`` in ``/api/status``) of that boot,
* whether the last journal line from before the restart is still there
  (the journal must survive a restart of the same build),
* whether the panel runs the expected build (the build id it reports must
  be in the image sent, or unchanged after a plain restart),
* whether the crash record came through unchanged (the journal must not
  disturb it).

The script ends with exit code 1 when any of these checks failed, so it
can be used in a test series. A slow join alone is not a failure: it is
what the series measures.

Every run becomes one line of JSON in the output file, so a long series
can be read later or compared between builds. At the end a short summary
is printed.

Examples:
    # 6 plain restarts
    python tools/wifi_log_check.py --host 192.168.1.50 --restarts 6

    # 6 updates, switching between two images, then 6 restarts
    python tools/wifi_log_check.py --host 192.168.1.50 --yes \\
        --image a.bin --image b.bin --flashes 6 --restarts 6

The first boot after an update from a build with the old journal layout
(words 42..75) starts an empty journal, which then holds only the events
of that new boot: pass --expect-reset for that run.

Run with --help to see every option. The script needs the "requests" and
"loguru" packages:  pip install requests loguru
"""

import argparse
import json
import sys
import time
from pathlib import Path

import requests
from loguru import logger
from requests.auth import HTTPDigestAuth

from ota_upload import check_panel, read_status, upload

# A join slower than this counts as slow (normal joins take 40 to 50 s
# after an update, issue 42).
SLOW_SECONDS = 90
# How long to wait for the panel after one restart: 10 minutes, so that in
# a bad moment the panel gets the time to join by itself. After that the
# series stops and a person has to look at the panel.
COME_BACK_SECONDS = 600
# Number of lines the journal keeps (wifilog::kSlots in src/WifiLog.h).
JOURNAL_SLOTS = 31
# Pause between two checks while the panel is away.
POLL_SECONDS = 2
# Pause after the panel is back, before the next restart, so the router
# sees a normal stay and not a burst of restarts.
SETTLE_SECONDS = 30


def parse_args():
    """Read the command line options.

    Returns:
        argparse.Namespace: the options chosen by the user.
    """
    parser = argparse.ArgumentParser(
        description="Restart a panel many times and record its Wi-Fi journal."
    )
    parser.add_argument("--host", required=True, help="panel address")
    parser.add_argument("--user", default="admin", help="web login name")
    parser.add_argument("--password", default="", help="web password, if set")
    parser.add_argument(
        "--image",
        action="append",
        type=Path,
        default=[],
        help="firmware for the update runs; give it twice to switch builds",
    )
    parser.add_argument("--flashes", type=int, default=0, help="update runs")
    parser.add_argument(
        "--restarts", type=int, default=0, help="plain restarts"
    )
    parser.add_argument(
        "--out",
        type=Path,
        default=Path("wifi_log_runs.jsonl"),
        help="file the results are added to (one JSON line per run)",
    )
    parser.add_argument(
        "--expect-reset",
        action="store_true",
        help="the first run changes the journal layout, so expect it empty",
    )
    parser.add_argument(
        "--yes", action="store_true", help="do not ask before updates"
    )
    return parser.parse_args()


def plan_runs(flashes, restarts, images):
    """List the runs in order: the updates first, then the plain restarts.

    Args:
        flashes: number of update runs.
        restarts: number of plain restarts.
        images: firmware files; the update runs take them in turn.

    Returns:
        list of (kind, image) pairs, kind "flash" or "restart".
    """
    if flashes and not images:
        raise ValueError("--flashes needs at least one --image")
    runs = [("flash", images[i % len(images)]) for i in range(flashes)]
    runs += [("restart", None)] * restarts
    return runs


def journal(status):
    """Return the journal lines of a status answer (empty list if none)."""
    lines = status.get("wifiLog")
    if lines is None:
        raise RuntimeError("the panel has no wifiLog: is it a journal build?")
    return list(lines)


def this_boot(lines):
    """Return the journal lines of the newest boot only.

    Each boot starts with a "boot" line (for example "b3 +0s boot 4"), so
    the newest boot is everything from the last such line on.
    """
    starts = [
        i for i, line in enumerate(lines) if line.split()[2:3] == ["boot"]
    ]
    return lines[starts[-1] :] if starts else list(lines)


def start_restart(host, auth, kind, image):
    """Start one run: send the update or ask for a plain restart.

    Args:
        host: panel address.
        auth: login for the web page, or None.
        kind: "flash" or "restart".
        image: firmware file for an update run.
    """
    if kind == "flash":
        data = image.read_bytes()
        check_panel(read_status(host, auth), len(data))
        upload(host, auth, image, data)
        return
    answer = requests.post(f"http://{host}/api/reboot", auth=auth, timeout=8)
    if answer.status_code != 200:
        raise RuntimeError(f"restart refused: HTTP {answer.status_code}")


def uptime(status):
    """Return the uptime of a status answer in seconds.

    Raises:
        ValueError: the answer has no whole-number uptime, so a restart
            could not be told from a slow answer.
    """
    value = status.get("uptime")
    if not isinstance(value, int) or isinstance(value, bool) or value < 0:
        raise ValueError(f"the panel gave no valid uptime: {value!r}")
    return value


class NotBackError(RuntimeError):
    """The panel did not answer again within COME_BACK_SECONDS."""


def since_restart(last_line, lines):
    """Return the journal lines written after the restart of this run.

    These are the lines after the last line seen before the restart. A
    setup-mode retry that joins restarts the panel once more, so they can
    span more than one boot. Without that line (empty or pushed out) all
    lines are returned.
    """
    if last_line in lines:
        return lines[len(lines) - lines[::-1].index(last_line) :]
    return list(lines)


def wait_back(host, auth, old_uptime):
    """Wait until the panel answers again after its restart.

    The panel counts as back once it answers with an uptime smaller than
    before, so an answer from just before the restart is not taken.

    Returns:
        tuple: (seconds until it answered, its status).
    """
    started = time.monotonic()
    while time.monotonic() - started < COME_BACK_SECONDS:
        try:
            status = read_status(host, auth)
            if uptime(status) < old_uptime:
                return time.monotonic() - started, status
        except (requests.RequestException, RuntimeError, ValueError):
            pass  # still away: the restart or the join is not done yet
        time.sleep(POLL_SECONDS)
    raise NotBackError(f"the panel was not back after {COME_BACK_SECONDS} s")


def identity_problems(kind, image, before, after):
    """Check that the panel runs the build this run expects.

    After an update the build id the panel reports must be written in the
    image that was sent; after a plain restart it must be the same as
    before. An unknown build id cannot be checked and counts as a problem.

    Returns:
        list of str: what is wrong (empty when all is right).
    """
    build = after.get("build")
    if not isinstance(build, str) or not build or build == "unknown":
        return [f"the panel reports no build id: {build!r}"]
    if kind == "restart" and build != before.get("build"):
        return [f"build changed on a plain restart: {build}"]
    if kind == "flash" and build.encode() not in image.read_bytes():
        return [f"build {build} is not the one in {image.name}"]
    return []


def journal_problems(last_line, lines, expect_reset):
    """Check the journal after a restart.

    The lines are split in two: the entries of earlier boots and the
    entries of the new boot (from its "boot" line on). With the same
    layout the last line from before the restart must be among the
    earlier entries. After a layout change there must be no earlier
    entries at all: only the new boot has written to the empty journal.

    Returns:
        list of str: what is wrong (empty when all is right).
    """
    new_boot = this_boot(lines)
    if not new_boot or new_boot[0].split()[2:3] != ["boot"]:
        return ["the new boot wrote no boot line"]
    earlier = lines[: len(lines) - len(new_boot)]
    if expect_reset:
        return ["entries from before the layout change"] if earlier else []
    if last_line and last_line not in earlier:
        # A full journal is not a lost one: many new events (a long stay
        # in setup mode) can push the old line out. A lost journal starts
        # again almost empty.
        if len(lines) >= JOURNAL_SLOTS:
            return []
        return ["the last line from before the restart is lost"]
    return []


def crash_problems(before, after):
    """The crash record must come through a restart unchanged.

    Returns:
        list of str: what is wrong (empty when all is right).
    """
    if before.get("lastCrash") != after.get("lastCrash"):
        return ["the crash record changed during this run"]
    return []


def one_run(host, auth, kind, image, expect_reset):
    """Do one restart and describe what the panel shows after it.

    Returns:
        dict: the record of this run (written as one JSON line).
    """
    before = read_status(host, auth)
    last_line = (journal(before) or [""])[-1]
    start_restart(host, auth, kind, image)
    seconds, after = wait_back(host, auth, uptime(before))
    lines = journal(after)
    problems = identity_problems(kind, image, before, after)
    problems += journal_problems(last_line, lines, expect_reset)
    problems += crash_problems(before, after)
    return {
        "time": time.strftime("%Y-%m-%d %H:%M:%S"),
        "kind": kind,
        "image": image.name if image else None,
        "build": after.get("build"),
        # The build that ran before: it is the one that left the network.
        "from_build": before.get("build"),
        "start_reason": after.get("miniRestart"),
        "reset": after.get("reset"),
        "seconds": round(seconds, 1),
        "slow": seconds > SLOW_SECONDS,
        "setup_mode": any(
            line.split()[2:3] == ["ap"]
            for line in since_restart(last_line, lines)
        ),
        "problems": problems,
        "wifiLog": lines,
    }


def report(record):
    """Log one run in a single readable line, then each problem."""
    logger.info(
        "{} {}: back after {} s ({}), setup mode: {}",
        record["kind"],
        record["image"] or "",
        record["seconds"],
        "SLOW" if record["slow"] else "ok",
        record["setup_mode"],
    )
    for problem in record["problems"]:
        logger.error("Check failed: {}", problem)


def summary(records):
    """Log the totals of the whole series."""
    slow = sum(r["slow"] for r in records)
    bad = sum(bool(r["problems"]) for r in records)
    logger.info(
        "{} runs, {} slow, {} with a failed check",
        len(records),
        slow,
        bad,
    )
    for kind in ("flash", "restart"):
        times = [r["seconds"] for r in records if r["kind"] == kind]
        if times:
            logger.info(
                "{}: {} runs, {} to {} s",
                kind,
                len(times),
                min(times),
                max(times),
            )


def stopped_record(kind, image, error):
    """Describe a run that stopped the series.

    "not_back" means the restart began and the panel did not answer within
    COME_BACK_SECONDS: a slow join to count. "error" means something else
    went wrong (the restart was refused, the journal was missing), so the
    run says nothing about joining and must not be counted as slow.
    """
    key = "not_back" if isinstance(error, NotBackError) else "error"
    return {
        "time": time.strftime("%Y-%m-%d %H:%M:%S"),
        "kind": kind,
        "image": image.name if image else None,
        key: str(error),
    }


def run_series(args, auth):
    """Run every planned restart and add each record to the output file.

    Returns:
        list of dict: the records of all runs.
    """
    records = []
    runs = plan_runs(args.flashes, args.restarts, args.image)
    with args.out.open("a", encoding="utf-8") as out:
        for number, (kind, image) in enumerate(runs):
            try:
                record = one_run(
                    args.host,
                    auth,
                    kind,
                    image,
                    args.expect_reset and number == 0,
                )
            except RuntimeError as error:
                # Note the run that stopped the series, then stop.
                stopped = stopped_record(kind, image, error)
                out.write(json.dumps(stopped, ensure_ascii=False) + "\n")
                raise
            out.write(json.dumps(record, ensure_ascii=False) + "\n")
            out.flush()  # keep what was measured even if a later run stops
            report(record)
            records.append(record)
            time.sleep(SETTLE_SECONDS)
    return records


def main():
    """Read the options, run the series and print the summary."""
    args = parse_args()
    # The panel uses HTTP digest login, so the password never travels as text.
    auth = HTTPDigestAuth(args.user, args.password) if args.password else None
    if (
        args.flashes
        and not args.yes
        and input("Send updates? [y/N] ").lower() != "y"
    ):
        logger.warning("Cancelled by user")
        return 1
    try:
        records = run_series(args, auth)
    except (
        OSError,
        ValueError,
        RuntimeError,
        requests.RequestException,
    ) as error:
        logger.error("Stopped: {}", error)
        return 1
    summary(records)
    # A slow join is a measurement, not a failure; a failed check is.
    return 1 if any(r["problems"] for r in records) else 0


if __name__ == "__main__":
    sys.exit(main())
