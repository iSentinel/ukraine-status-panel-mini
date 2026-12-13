#!/usr/bin/env python3
"""Capture bounded read-only RC7–RC10 power diagnostics, or review a JSONL log."""
import argparse
import json
import re
import time
from collections import Counter
from pathlib import Path

from review_power_admission import VARIANTS, VERSION, VERSIONS, require, review

COUNTERS = ("uptime", "heap", "maxblk", "lowHeap", "lowBlk", "miniStackNow",
            "miniPowerBodyBytes", "miniPowerHandshakeMs", "miniPowerElapsedMs",
            "miniPowerState")
SIGNED = ("miniPowerHttp", "miniPowerTls")
INTERVAL = 60
MAX_DURATION = 1800
MAX_REPLY = 32768


def snapshot(status, variant, elapsed, version=VERSION):
    """Keep only known counters and classify the attempt; never store raw replies."""
    report = review(status, variant, version)
    require(type(elapsed) is int and 0 <= elapsed <= MAX_DURATION + 15,
            "invalid elapsed time")
    require(all(type(status.get(k)) is int and 0 <= status[k] <= 0xffffffff
                for k in COUNTERS), "invalid numeric status")
    require(all(type(status.get(k)) is int and -65535 <= status[k] <= 65535
                for k in SIGNED), "invalid transport status")
    require(status["miniPowerState"] in (0, 1, 2), "invalid schedule state")
    require(status["miniPowerHandshakeMs"] <= status["miniPowerElapsedMs"],
            "invalid request duration")
    require(type(status.get("miniSafeMode")) is bool, "missing safe mode")
    require(isinstance(status.get("miniPowerError"), str), "missing error state")
    result = {k: status[k] for k in (*COUNTERS, *SIGNED, "miniSafeMode")}
    result.update(elapsed=elapsed, version=version, variant=variant,
                  error_clear=status["miniPowerError"] == "",
                  admission=report["receipt"])
    return result


def recheck(row, variant, version=VERSION):
    """Reconstruct allowlisted status and validate stored evidence again."""
    from image_target import expected
    require(isinstance(row, dict) and type(row.get("error_clear")) is bool,
            "invalid observation")
    require(row.get("version") == version and row.get("variant") == variant,
            "mixed firmware log")
    status = dict(row, fw="USP Mini", imageTarget=expected(variant),
                  miniPowerEnabled=True, miniPowerAllocated=True,
                  miniPowerTlsAdmission=row.get("admission"),
                  miniPowerError="" if row["error_clear"] else "redacted")
    clean = snapshot(status, variant, row.get("elapsed"), version)
    require(clean == row, "unexpected or altered observation fields")
    return review(status, variant, version)


def summarize(rows, variant, version=VERSION):
    """Count observations, never claim unique TLS attempts or hardware PASS."""
    require(bool(rows), "no observations")
    reports = [recheck(row, variant, version) for row in rows]
    gaps = jumps = 0
    for a, b in zip(rows, rows[1:]):
        dt, du = b["elapsed"] - a["elapsed"], b["uptime"] - a["uptime"]
        require(dt > 0, "unordered elapsed time")
        gaps += int(not 45 <= dt <= 75)
        jumps += int(du <= 0 or abs(dt - du) > 15)
    reported = sum(r["miniPowerState"] == 1 for r in rows)
    usable = sum(r["miniPowerState"] == 1 and r["error_clear"]
                 and r["miniPowerHttp"] == 200 and not r["miniSafeMode"]
                 for r in rows)
    result = dict(status="OBSERVATIONS_ONLY", version=version, variant=variant,
                samples=len(rows), duration_sec=rows[-1]["elapsed"]-rows[0]["elapsed"],
                admission_observations=dict(Counter(r["classification"] for r in reports)),
                reported_samples=reported, reported_http200_samples=usable,
                min_heap=min(r["heap"] for r in rows),
                firmware_low_heap=min(r["lowHeap"] for r in rows),
                gaps=gaps, uptime_discontinuities=jumps,
                safe_mode_samples=sum(r["miniSafeMode"] for r in rows),
                attempt_count=None, hardware_qualified=False,
                install_authorized=False)
    result["trust_profiles"] = trust_profiles(reports)
    return result


def trust_profiles(reports):
    """Aggregate observed post-trust resource margins without counting attempts."""
    profiles = {}
    for report in reports:
        row = report["receipt"]
        if not row["postNeed"] or not row["roots"]:
            continue
        profile = row.get("profile", "full")
        delta = row["preFree"] - row["postFree"]
        margin = row["postFree"] - row["postNeed"]
        stats = profiles.setdefault(profile, dict(
            samples=0, min_heap_delta=delta, max_heap_delta=delta,
            min_post_margin=margin, max_post_margin=margin))
        stats["samples"] += 1
        for key, value in (("heap_delta", delta), ("post_margin", margin)):
            stats["min_"+key] = min(stats["min_"+key], value)
            stats["max_"+key] = max(stats["max_"+key], value)
    return profiles


def read_status(client, host):
    """Bound response size and duration; do not follow redirects or retry."""
    with client.get(f"http://{host}/api/status", timeout=(4, 4),
                    allow_redirects=False, stream=True) as reply:
        require(reply.status_code == 200, "status request failed")
        raw = bytearray()
        started = time.monotonic()
        for chunk in reply.iter_content(4096):
            raw.extend(chunk)
            require(len(raw) <= MAX_REPLY and time.monotonic()-started <= 8,
                    "status reply exceeds budget")
    return json.loads(raw)


def collect(args):
    """Stop on the first failed or mismatched read, retaining prior evidence."""
    import requests
    require(re.fullmatch(r"[a-zA-Z0-9.-]+(?::[0-9]{1,5})?", args.host),
            "expected trusted LAN host")
    rows = []
    with args.output.open("x", encoding="utf-8") as log, requests.Session() as client:
        client.trust_env = False
        start = time.monotonic()
        for offset in range(0, args.duration+1, INTERVAL):
            time.sleep(max(0, start+offset-time.monotonic()))
            try:
                row = snapshot(read_status(client, args.host), args.variant,
                               int(time.monotonic()-start), args.version)
            except requests.RequestException as exc:
                raise ValueError("status read failed") from exc
            log.write(json.dumps(row, sort_keys=True)+"\n")
            log.flush()
            rows.append(row)
    return rows


def main():
    """Review local evidence or explicitly collect a short read-only session."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--variant", choices=VARIANTS, required=True)
    parser.add_argument("--version", choices=VERSIONS, default=VERSION)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--host")
    mode.add_argument("--review", type=Path)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--duration", type=int, default=600)
    args = parser.parse_args()
    if (bool(args.host) != bool(args.output) or not 60 <= args.duration <= MAX_DURATION
            or args.duration % INTERVAL):
        parser.error("use --output with --host; duration 60–1800 in 60-second steps")
    try:
        rows = (collect(args) if args.host else
                [json.loads(line) for line in args.review.read_text().splitlines()])
        print(json.dumps(summarize(rows, args.variant, args.version), indent=2))
    except (OSError, ImportError, ValueError, TypeError, KeyError) as exc:
        parser.exit(1, f"FAIL: {exc}"+"\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
