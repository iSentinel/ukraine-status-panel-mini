#!/usr/bin/env python3
"""Check and summarize schedule (power) readings of a panel.

Used by tools/panel_soak.py (--kind power), which reads the panel.
"""

from collections import Counter

from review_power_admission import VERSION, require, review

COUNTERS = (
    "uptime",
    "heap",
    "maxblk",
    "lowHeap",
    "lowBlk",
    "miniStackNow",
    "miniPowerBodyBytes",
    "miniPowerHandshakeMs",
    "miniPowerElapsedMs",
    "miniPowerState",
)
SIGNED = ("miniPowerHttp", "miniPowerTls")
INTERVAL = 60
MAX_DURATION = 1800


def snapshot(status, variant, elapsed, version=VERSION):
    """Keep only known counters and classify the attempt; never store raw
    replies."""
    report = review(status, variant, version)
    require(
        type(elapsed) is int and 0 <= elapsed <= MAX_DURATION + 15,
        "invalid elapsed time",
    )
    require(
        all(
            type(status.get(k)) is int and 0 <= status[k] <= 0xFFFFFFFF
            for k in COUNTERS
        ),
        "invalid numeric status",
    )
    require(
        all(
            type(status.get(k)) is int and -65535 <= status[k] <= 65535
            for k in SIGNED
        ),
        "invalid transport status",
    )
    require(status["miniPowerState"] in (0, 1, 2), "invalid schedule state")
    require(
        status["miniPowerHandshakeMs"] <= status["miniPowerElapsedMs"],
        "invalid request duration",
    )
    require(type(status.get("miniSafeMode")) is bool, "missing safe mode")
    require(
        isinstance(status.get("miniPowerError"), str), "missing error state"
    )
    result = {k: status[k] for k in (*COUNTERS, *SIGNED, "miniSafeMode")}
    result.update(
        elapsed=elapsed,
        version=version,
        variant=variant,
        error_clear=status["miniPowerError"] == "",
        admission=report["receipt"],
    )
    return result


def recheck(row, variant, version=VERSION):
    """Reconstruct allowlisted status and validate stored evidence again."""
    from image_target import expected

    require(
        isinstance(row, dict) and type(row.get("error_clear")) is bool,
        "invalid observation",
    )
    require(
        row.get("version") == version and row.get("variant") == variant,
        "mixed firmware log",
    )
    status = dict(
        row,
        fw="USP Mini",
        imageTarget=expected(variant),
        miniPowerEnabled=True,
        miniPowerAllocated=True,
        miniPowerTlsAdmission=row.get("admission"),
        miniPowerError="" if row["error_clear"] else "redacted",
    )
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
    usable = sum(
        r["miniPowerState"] == 1
        and r["error_clear"]
        and r["miniPowerHttp"] == 200
        and not r["miniSafeMode"]
        for r in rows
    )
    result = dict(
        status="OBSERVATIONS_ONLY",
        version=version,
        variant=variant,
        samples=len(rows),
        duration_sec=rows[-1]["elapsed"] - rows[0]["elapsed"],
        admission_observations=dict(
            Counter(r["classification"] for r in reports)
        ),
        reported_samples=reported,
        reported_http200_samples=usable,
        min_heap=min(r["heap"] for r in rows),
        firmware_low_heap=min(r["lowHeap"] for r in rows),
        gaps=gaps,
        uptime_discontinuities=jumps,
        safe_mode_samples=sum(r["miniSafeMode"] for r in rows),
        attempt_count=None,
        hardware_qualified=False,
        install_authorized=False,
    )
    result["trust_profiles"] = trust_profiles(reports)
    return result


def trust_profiles(reports):
    """Aggregate observed post-trust resource margins without counting
    attempts."""
    profiles = {}
    for report in reports:
        row = report["receipt"]
        if not row["postNeed"] or not row["roots"]:
            continue
        profile = row.get("profile", "full")
        delta = row["preFree"] - row["postFree"]
        margin = row["postFree"] - row["postNeed"]
        stats = profiles.setdefault(
            profile,
            dict(
                samples=0,
                min_heap_delta=delta,
                max_heap_delta=delta,
                min_post_margin=margin,
                max_post_margin=margin,
            ),
        )
        stats["samples"] += 1
        for key, value in (("heap_delta", delta), ("post_margin", margin)):
            stats["min_" + key] = min(stats["min_" + key], value)
            stats["max_" + key] = max(stats["max_" + key], value)
    return profiles
