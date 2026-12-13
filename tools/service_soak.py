#!/usr/bin/env python3
"""Record and review a 24-hour read-only service soak."""
import argparse
import json
import re
import time
from collections import Counter
from pathlib import Path

import observe_power_rc7 as power
from review_power_admission import FIELDS, classify
from observe_services import SERVICES, snapshot, summarize as short_summary

VERSION = "0.6.0-rc10"
WEATHER_VERSION = "0.6.0-dev13"
SOAK_VERSIONS = (VERSION, "0.6.0-dev11", "0.6.0-dev12", WEATHER_VERSION)
DAY = 86400
INTERVAL = 300
MAX_ROWS = DAY // INTERVAL + 1
MAX_LOG = 2 * 1024 * 1024
WIFI_RESERVE = 5120
# Firmware freshness comes from MiniCryptoRates.h and MiniCurrency.h.
# Allow one observation interval plus clock jitter after an hourly bank poll.
RATE_LIMITS = {"crypto": (900, 900), "currency": (10800, 3600 + INTERVAL + 30)}


FLAGS = ("connected", "synced", "miniDisplayReady", "miniWeatherFresh")
HEALTH_FLAGS = (*FLAGS, "alert_error_clear", "weather_error_clear")


def validate_health(data):
    """Validate the small set of counters and flags, including on offline review."""
    power.require(isinstance(data, dict) and set(data) == {*HEALTH_FLAGS, "contstk", "skipped"},
                  "invalid health fields")
    power.require(all(type(data[k]) is bool for k in HEALTH_FLAGS), "invalid health flag")
    power.require(all(type(data[k]) is int and 0 <= data[k] <= 0xffffffff
                      for k in ("contstk", "skipped")), "invalid resource counter")


def health_snapshot(status):
    """Keep error presence only. Alert transport health says nothing about alert state."""
    data = {k: status.get(k) for k in FLAGS}
    for name, field in (("weather_error_clear", "miniWeatherError"), ("alert_error_clear", "miniAlertError")):
        power.require(isinstance(status.get(field), str), "missing error indicator")
        data[name] = not status[field]
    data.update(contstk=status.get("contstk"), skipped=status.get("tlsGate", {}).get("skipped"))
    validate_health(data)
    return data


def health_summary(rows):
    """Keep earlier logs reviewable without manufacturing missing telemetry."""
    if "health" not in rows[0]:
        return None
    samples = [row["health"] for row in rows]
    skips = [h["skipped"] for h in samples]
    ordered = all(a <= b for a, b in zip(skips, skips[1:]))
    return dict(min_cont_stack=min(h["contstk"] for h in samples),
                tls_skips_delta=skips[-1]-skips[0] if ordered else None,
                failures={k: sum(not h[k] for h in samples) for k in HEALTH_FLAGS})


def check_weather(row, service):
    """Verify one ESP8266 weather receipt against the recorded HTTP counters."""
    power.require(isinstance(row, dict) and set(row) == {"profile", "stage", *FIELDS},
                  "invalid weather fields")
    power.require(row["profile"] in ("x1", "full"), "invalid weather profile")
    power.require(all(type(row[k]) is int and 0 <= row[k] <= 0xffffffff for k in FIELDS),
                  "invalid weather counters")
    power.require(row["preBlock"] <= row["preFree"] and row["postBlock"] <= row["postFree"],
                  "invalid weather block")
    result, _, pre, post = classify(row, True, 1 if row["profile"] == "x1" else 4)
    if result != "ADMITTED":
        power.require(not any(service[k] for k in ("http", "handshake_ms", "bytes")),
                      "transport data without admission")
    return result, pre, post


def weather_summary(rows):
    """Count sampled states only. Never assign global TLS skips to a service."""
    if "weather_gate" not in rows[0]:
        return None
    stages, profiles, deltas = Counter(), Counter(), {}
    peak = dict(heap_bytes=0, block_bytes=0)
    for row in rows:
        gate = row["weather_gate"]
        result, pre, post = check_weather(gate, row["status"]["services"]["weather"])
        stages[result] += 1
        profile = gate["profile"]
        profiles[profile] += 1
        for deficit in (pre, post):
            for key, value in (deficit or {}).items():
                peak[key] = max(peak[key], value)
        if gate["roots"]:
            deltas.setdefault(profile, []).append(gate["preFree"] - gate["postFree"])
    return dict(stages=dict(stages), profiles=dict(profiles), max_shortfall=peak,
                free_drop_bytes={k: dict(min=min(v), max=max(v)) for k, v in deltas.items()})


def capture(status, variant, elapsed, version=VERSION):
    """Use the existing strict snapshot schema with a separate long-run clock."""
    power.require(type(elapsed) is int and 0 <= elapsed <= DAY + 30,
                  "invalid elapsed")
    power.require(version in SOAK_VERSIONS, "unsupported soak version")
    row = {"elapsed": elapsed, "status": snapshot(status, variant, 0, version),
           "health": health_snapshot(status)}
    if version == WEATHER_VERSION:
        gate = status.get("miniWeatherTlsAdmission")
        check_weather(gate, row["status"]["services"]["weather"])
        row["weather_gate"] = gate.copy()
    return row


def check_rows(rows, variant, version=VERSION):
    """Validate each stored receipt; reject mixed identity and invalid times."""
    power.require(0 < len(rows) <= MAX_ROWS, "invalid sample count")
    power.require(version in SOAK_VERSIONS, "unsupported soak version")
    fields = {"elapsed", "status"}
    if version == WEATHER_VERSION:
        fields.update(("health", "weather_gate"))
    if isinstance(rows[0], dict) and "health" in rows[0]:
        fields.add("health")
    for row in rows:
        power.require(isinstance(row, dict) and set(row) == fields,
                      "invalid sample")
        if "health" in fields:
            validate_health(row["health"])
        elapsed = row["elapsed"]
        power.require(type(elapsed) is int and 0 <= elapsed <= DAY + 30,
                      "invalid elapsed")
        power.require(row["status"].get("elapsed") == 0, "invalid inner clock")
        short_summary([row["status"]], variant, version)
    return [r["status"] for r in rows]


def percentiles(values):
    """Nearest-rank timing statistics for distinct observed updates."""
    if not values:
        return None
    values = sorted(values)
    return {f"p{q}": values[(len(values) * q - 1) // 100] for q in (50, 95)}


def refresh_metrics(rows, key):
    """Estimate distinct responses from uptime minus age, ignoring cached repeats."""
    fresh_limit, gap_limit = RATE_LIMITS[key]
    points, durations, handshakes = [], [], []
    previous = None
    invalid = 0
    for row in rows:
        status = row["status"]
        metric = status["services"][key]
        age = metric["age_sec"]
        if (metric["http"] != 200 or not metric["error_clear"] or not metric["bytes"]
                or age >= fresh_limit or age > status["uptime"]):
            invalid += 1
            continue
        update = status["uptime"] - age
        if previous is None or update > previous + 2:
            points.append(row["elapsed"])
            durations.append(metric["elapsed_ms"])
            handshakes.append(metric["handshake_ms"])
            previous = update
    bounds = [rows[0]["elapsed"], *points, rows[-1]["elapsed"]]
    return {"observed_refreshes": len(points), "invalid_samples": invalid,
            "fresh_limit_sec": fresh_limit, "gap_limit_sec": gap_limit,
            "elapsed_ms": percentiles(durations), "handshake_ms": percentiles(handshakes),
            "longest_observed_refresh_gap_sec": max(b-a for a, b in zip(bounds, bounds[1:]))}


def rates_ok(metrics):
    """Require timely updates and no invalid receipts for either enabled service."""
    return all(v["observed_refreshes"] >= 2 and not v["invalid_samples"]
               and v["longest_observed_refresh_gap_sec"] <= v["gap_limit_sec"]
               for v in metrics.values())


def summarize(rows, variant, version=VERSION):
    """Return observed coverage and resource gates, never physical qualification."""
    statuses = check_rows(rows, variant, version)
    weather = weather_summary(rows)
    gaps = jumps = 0
    for a, b in zip(rows, rows[1:]):
        dt = b["elapsed"] - a["elapsed"]
        du = b["status"]["uptime"] - a["status"]["uptime"]
        power.require(dt > 0, "unordered samples")
        gaps += int(not 270 <= dt <= 330)
        jumps += int(du <= 0 or abs(dt-du) > 30)
    results = {name: dict(Counter(str(s["services"][name]["http"]) for s in statuses))
               for name in SERVICES}
    good_power = sum(s["miniPowerState"] == 1 and s["miniPowerHttp"] == 200
                     and s["error_clear"] for s in statuses)
    low = min(s["lowHeap"] for s in statuses)
    safe = sum(s["miniSafeMode"] for s in statuses)
    span = rows[-1]["elapsed"] - rows[0]["elapsed"]
    refresh = {key: refresh_metrics(rows, key) for key in ("crypto", "currency")}
    health = health_summary(rows)
    passed = (span >= DAY and len(rows) == MAX_ROWS and not gaps and not jumps
              and not safe and low >= WIFI_RESERVE and good_power == len(rows)
              and all(v == {"200": len(rows)} for v in results.values())
              and rates_ok(refresh) and health is not None
              and not any(health["failures"].values()))
    return dict(status="OBSERVED_GATES_PASS" if passed else "INCOMPLETE",
                version=version, variant=variant, samples=len(rows), duration_sec=span,
                gaps=gaps, uptime_discontinuities=jumps, safe_mode_samples=safe,
                firmware_low_heap=low, wifi_margin_bytes=low-WIFI_RESERVE,
                firmware_low_block=min(s["lowBlk"] for s in statuses),
                min_stack=min(s["miniStackNow"] for s in statuses),
                power_reported_http200_samples=good_power, service_http_samples=results,
                refresh=refresh, health=health, weather_admission=weather,
                unique_power_attempts=None,
                hardware_qualified=False, install_authorized=False)


def collect(args):
    """Stop on first read or identity failure; retain the append-only log."""
    import requests
    power.require(re.fullmatch(r"[a-zA-Z0-9.-]+(?::[0-9]{1,5})?", args.host),
                  "invalid LAN host")
    rows = []
    with args.output.open("x", encoding="utf-8") as log, requests.Session() as client:
        client.trust_env = False
        start = time.monotonic()
        for offset in range(0, DAY + 1, INTERVAL):
            time.sleep(max(0, start + offset - time.monotonic()))
            try:
                status = power.read_status(client, args.host)
            except requests.RequestException as exc:
                raise ValueError("status read failed") from exc
            if not offset:
                start = time.monotonic()
            row = capture(status, args.variant, int(time.monotonic()-start),
                          getattr(args, "version", VERSION))
            log.write(json.dumps(row, sort_keys=True) + "\n")
            log.flush()
            rows.append(row)
    return rows


def read_log(path):
    """Keep input bounded even for an untrusted local review file."""
    with path.open("rb") as stream:
        raw = stream.read(MAX_LOG + 1)
    power.require(len(raw) <= MAX_LOG, "log too large")
    return [json.loads(line) for line in raw.splitlines()]


def main():
    """Run one explicit diagnostic soak or review the existing local log."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--variant", choices=("esp8266", "esp8266-noshelly"), required=True)
    parser.add_argument("--version", choices=SOAK_VERSIONS, default=VERSION)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--host")
    mode.add_argument("--review", type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    if bool(args.host) != bool(args.output):
        parser.error("use --output with --host only")
    try:
        rows = collect(args) if args.host else read_log(args.review)
        report = summarize(rows, args.variant, args.version)
        print(json.dumps(report, indent=2))
    except (OSError, ValueError, TypeError, KeyError, AttributeError) as exc:
        parser.exit(1, f"FAIL: {exc}\n")
    return 0 if report["status"] == "OBSERVED_GATES_PASS" else 2


if __name__ == "__main__":
    raise SystemExit(main())
