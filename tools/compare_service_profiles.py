#!/usr/bin/env python3
"""Compare two bounded service logs without inferring independent TLS attempts.
"""

import argparse
import json
from pathlib import Path

from observe_services import SERVICES, summarize
from observe_power import require

BASELINE = "0.6.0-rc7"
CANDIDATE = "0.6.0-rc10"
MAX_LOG = 128 * 1024
MAX_SAMPLES = 31


def read_log(path):
    """Bound offline input to the supported 30-minute observation window."""
    with path.open("rb") as stream:
        raw = stream.read(MAX_LOG + 1)
    require(len(raw) <= MAX_LOG, "observation log too large")
    lines = raw.splitlines()
    require(0 < len(lines) <= MAX_SAMPLES, "unexpected observation count")
    return [json.loads(line) for line in lines]


def profile_comparison(before, after):
    """Keep observed allocation deltas distinct from available heap margins."""
    full = before["trust_profiles"].get("full")
    compact = after["trust_profiles"].get("ye1-x2")
    if full is None or compact is None:
        return None
    return {
        "baseline_full": full,
        "candidate_compact": compact,
        "observed_heap_delta_reduction_range": [
            full["min_heap_delta"] - compact["max_heap_delta"],
            full["max_heap_delta"] - compact["min_heap_delta"],
        ],
        "minimum_post_margin_change": compact["min_post_margin"]
        - full["min_post_margin"],
    }


def coverage(report, rows, duration):
    """Describe completeness; this does not establish independent successes."""
    return (
        report["duration_sec"] >= duration
        and len(rows) >= duration // 60 + 1
        and not report["gaps"]
        and not report["uptime_discontinuities"]
        and not report["safe_mode_samples"]
    )


def compare(baseline, candidate, variant, duration=1200):
    """Require exact firmware identity and return diagnostic evidence only."""
    require(variant.startswith("esp8266"), "compact trust is ESP8266-only")
    require(
        type(duration) is int
        and 1200 <= duration <= 1800
        and duration % 60 == 0,
        "invalid comparison duration",
    )
    require(
        all(0 < len(rows) <= MAX_SAMPLES for rows in (baseline, candidate)),
        "unexpected observation count",
    )
    before = summarize(baseline, variant, BASELINE)
    after = summarize(candidate, variant, CANDIDATE)
    profiles = profile_comparison(before, after)
    complete = coverage(before, baseline, duration) and coverage(
        after, candidate, duration
    )
    return {
        "status": (
            "COMPARISON_AVAILABLE" if complete and profiles else "INCOMPLETE"
        ),
        "variant": variant,
        "baseline": before,
        "candidate": after,
        "profile_comparison": profiles,
        "service_observation_counts": {
            name: {
                "baseline": before["services"][name]["http_observations"],
                "candidate": after["services"][name]["http_observations"],
            }
            for name in SERVICES
        },
        "independent_request_count": None,
        "hardware_qualified": False,
        "install_authorized": False,
    }


def main():
    """Analyze only local files; no requests to a panel."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", type=Path, required=True)
    parser.add_argument("--candidate", type=Path, required=True)
    parser.add_argument(
        "--variant", choices=("esp8266", "esp8266-noshelly"), required=True
    )
    parser.add_argument("--duration", type=int, default=1200)
    args = parser.parse_args()
    try:
        result = compare(
            read_log(args.baseline),
            read_log(args.candidate),
            args.variant,
            args.duration,
        )
        print(json.dumps(result, indent=2))
    except (ValueError, OSError, TypeError, KeyError, AttributeError) as exc:
        parser.exit(1, f"FAIL: {exc}\n")
    return 0 if result["status"] == "COMPARISON_AVAILABLE" else 2


if __name__ == "__main__":
    raise SystemExit(main())
