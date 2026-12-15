#!/usr/bin/env python3
"""Classify one RC or development power TLS receipt from a read-only status
snapshot."""

import argparse
import json
import sys
from pathlib import Path

from image_target import expected, LAYOUTS

VERSION = "0.6.0-rc7"
VERSIONS = (
    VERSION,
    "0.6.0-rc8",
    "0.6.0-rc9",
    "0.6.0-rc10",
    "0.6.0-dev11",
    "0.6.0-dev12",
    "0.6.0-dev13",
    "0.6.0-dev14",
    "0.6.0-dev14-pr19",
    "0.6.0-dev14-pr19b",
    "0.6.0-dev14-pr19c",
    "0.6.0-dev14-pr19d",
    "0.6.0-dev14-pr19e",
    "0.6.0",
)
FIELDS = (
    "preFree",
    "preBlock",
    "preNeed",
    "blockNeed",
    "postFree",
    "postBlock",
    "postNeed",
    "roots",
)
VARIANTS = sorted(
    board + suffix for board in LAYOUTS for suffix in ("", "-noshelly")
)


def require(condition, message):
    """Fail closed on incomplete, malformed or inconsistent evidence."""
    if not condition:
        raise ValueError(message)


def deficits(free, block, need, minimum):
    """Return exact shortfalls, not a proposed unsafe threshold reduction."""
    return {
        "heap_bytes": max(0, need - free),
        "block_bytes": max(0, minimum - block),
    }


def validate_thresholds(row, legacy):
    """Match the exact RC7 admission policy and supported power RX sizes."""
    cost = 15700 if legacy else 48500
    largest = 6400 if legacy else 17000
    rx = row["preNeed"] - cost - 5120 - 4096
    require(rx in (4096, 8192, 16384), "unexpected receive budget")
    require(row["blockNeed"] == max(largest, rx + 1024), "wrong block gate")
    post = row["postNeed"]
    if post:
        require(
            legacy and post == rx + 2048 + cost + 5120, "wrong post-trust gate"
        )
    return rx


def classify(row, legacy, expected_roots=4):
    """Classify the recorded stage; admission is not TLS or HTTP success."""
    stage = row["stage"]
    if stage == "not-attempted":
        require(not any(row[k] for k in FIELDS), "nonempty initial receipt")
        return "NOT_ATTEMPTED", None, None, None
    rx = validate_thresholds(row, legacy)
    pre = deficits(
        row["preFree"], row["preBlock"], row["preNeed"], row["blockNeed"]
    )
    post = None
    if stage == "pre-trust":
        require(
            any(pre.values()) and not any(row[k] for k in FIELDS[4:]),
            "inconsistent pre-trust failure",
        )
        return "PRE_TRUST_RESOURCE", rx, pre, post
    require(not any(pre.values()), "passed pre-trust gate with deficit")
    if legacy:
        require(row["postNeed"] > 0, "missing post-trust receipt")
        post = deficits(
            row["postFree"],
            row["postBlock"],
            row["postNeed"],
            row["blockNeed"],
        )
    else:
        require(
            stage == "admitted" and not any(row[k] for k in FIELDS[4:]),
            "ESP32 must not have a BearSSL post-trust receipt",
        )
    if stage == "trust-empty":
        require(legacy and row["roots"] == 0, "invalid empty trust receipt")
        return "TRUST_EMPTY", rx, pre, post
    require(
        not legacy or row["roots"] == expected_roots,
        "unexpected trust anchor count",
    )
    if stage == "post-trust":
        require(
            legacy and any(post.values()), "inconsistent post-trust failure"
        )
        return "POST_TRUST_RESOURCE", rx, pre, post
    require(
        stage == "admitted" and not any((post or {}).values()),
        "inconsistent admitted receipt",
    )
    return "ADMITTED", rx, pre, post


def review(status, variant, version=VERSION):
    """Allowlist identity, counters and gate data, with no private settings."""
    require(
        version in VERSIONS
        and variant in VARIANTS
        and isinstance(status, dict),
        "invalid target",
    )
    require(
        status.get("fw") == "USP Mini"
        and status.get("version") == version
        and status.get("variant") == variant
        and status.get("imageTarget") == expected(variant),
        "wrong firmware",
    )
    require(
        status.get("miniPowerEnabled") is True
        and status.get("miniPowerAllocated") is True,
        "power not configured",
    )
    row = status.get("miniPowerTlsAdmission")
    require(isinstance(row, dict), "missing admission receipt")
    require(
        row.get("stage")
        in (
            "not-attempted",
            "pre-trust",
            "trust-empty",
            "post-trust",
            "admitted",
        ),
        "unknown stage",
    )
    require(
        all(
            type(row.get(k)) is int and 0 <= row[k] <= 0xFFFFFFFF
            for k in FIELDS
        ),
        "invalid admission counters",
    )
    require(row["roots"] <= 4, "unexpected root count")
    legacy = variant.startswith("esp8266")
    profile = row.get("profile") if version != VERSION else "full"
    require(
        profile in ("full", "ye1-x2") and (legacy or profile == "full"),
        "invalid trust profile",
    )
    row = {k: row[k] for k in ("stage", *FIELDS)}
    if version != VERSION:
        row["profile"] = profile
    result, rx, pre, post = classify(
        row, legacy, 2 if profile == "ye1-x2" else 4
    )
    require(
        row["preBlock"] <= row["preFree"]
        and row["postBlock"] <= row["postFree"],
        "impossible block size",
    )
    return {
        "version": version,
        "variant": variant,
        "classification": result,
        "rx_bytes": rx,
        "receipt": row,
        "pre_deficit": pre,
        "post_deficit": post,
        "install_authorized": False,
        "hardware_qualified": False,
        "attempt_count": None,
    }


def main():
    """Read one saved status or stdin; output only sanitized diagnostics."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--variant", required=True, choices=VARIANTS)
    parser.add_argument(
        "--status", type=Path, help="JSON snapshot; default stdin"
    )
    parser.add_argument("--version", choices=VERSIONS, default=VERSION)
    args = parser.parse_args()
    try:
        raw = (
            args.status.read_bytes()
            if args.status
            else sys.stdin.buffer.read(32769)
        )
        require(len(raw) <= 32768, "oversized status")
        result = review(json.loads(raw), args.variant, args.version)
    except (OSError, ValueError, TypeError) as exc:
        parser.exit(1, f"FAIL: {exc}\n")
    print(json.dumps(result, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
