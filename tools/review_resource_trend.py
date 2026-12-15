#!/usr/bin/env python3
"""Review resource trends in an existing dev13 soak log, without device access.
"""

import argparse
import json
from pathlib import Path

from service_soak import read_log, summarize, WIFI_RESERVE, WEATHER_VERSION


def low_events(rows, field):
    """List only newly observed lows, with their sample time."""
    events = []
    for row in rows:
        status = row["status"]
        value = (
            row["health"]["contstk"] if field == "contstk" else status[field]
        )
        if not events or value < events[-1]["bytes"]:
            events.append({"elapsed_sec": row["elapsed"], "bytes": value})
    return events


def gate_range(rows, field):
    """Return signed margins, excluding absent post-trust receipts."""
    values = []
    for row in rows:
        gate = (
            row["weather_gate"]
            if field == "weather"
            else row["status"]["admission"]
        )
        if gate["postNeed"] and gate["roots"]:
            values.append(gate["postFree"] - gate["postNeed"])
    return {"min": min(values), "max": max(values)} if values else None


def review(rows):
    """Keep resource observations distinct from hardware qualification."""
    base = summarize(rows, "esp8266", WEATHER_VERSION)
    events = {
        key: low_events(rows, key) for key in ("lowHeap", "lowBlk", "contstk")
    }
    samples = [row["status"] for row in rows]
    anomalies = {
        key: sum(b[key] > a[key] for a, b in zip(samples, samples[1:]))
        for key in ("lowHeap", "lowBlk")
    }
    return {
        "version": WEATHER_VERSION,
        "samples": base["samples"],
        "duration_sec": base["duration_sec"],
        "sampled_heap_min": min(s["heap"] for s in samples),
        "sampled_block_min": min(s["maxblk"] for s in samples),
        "new_lows": events,
        "low_water_increases": anomalies,
        "wifi_margin_bytes": base["firmware_low_heap"] - WIFI_RESERVE,
        "tls_skips_delta": base["health"]["tls_skips_delta"],
        "post_trust_margin_bytes": {
            k: gate_range(rows, k) for k in ("power", "weather")
        },
        "gaps": base["gaps"],
        "uptime_discontinuities": base["uptime_discontinuities"],
        "hardware_qualified": False,
    }


def main():
    """Print an offline diagnostic report, not a release verdict."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--review", required=True, type=Path)
    args = parser.parse_args()
    try:
        result = review(read_log(args.review))
    except (OSError, ValueError, TypeError, KeyError, AttributeError) as exc:
        parser.exit(1, f"FAIL: {exc}\n")
    print(json.dumps(result, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
