#!/usr/bin/env python3
"""Collect bounded service observations without changing panel settings."""
import argparse
import json
import re
import time
from collections import Counter
from pathlib import Path

import observe_power_rc7 as power

SERVICES = {
    "crypto": ("miniCryptoHttp", "miniCryptoMs", "miniCryptoHandshakeMs",
               "miniCryptoBytes", "miniCryptoAgeSec", "miniCryptoError"),
    "currency": ("miniCurrencyHttp", "miniCurrencyMs", "miniCurrencyHandshakeMs",
                 "miniCurrencyBytes", "miniCurrencyAgeSec", "miniCurrencyError"),
    "alert": ("miniAlertStatus", "miniAlertElapsedMs", "miniAlertHandshakeMs",
              "miniAlertBodyBytes", None, None),
    "weather": ("miniWeatherStatus", "miniWeatherElapsedMs", "miniWeatherHandshakeMs",
                "miniWeatherBodyBytes", None, None),
}


def service_snapshot(status, fields):
    """Keep counters and error presence, never raw response or error text."""
    http, elapsed, handshake, size, age, error = fields
    result = dict(http=status.get(http), elapsed_ms=status.get(elapsed),
                  handshake_ms=status.get(handshake), bytes=status.get(size),
                  age_sec=status.get(age) if age else None,
                  error_clear=None)
    if error:
        power.require(isinstance(status.get(error), str), "missing service error")
        result["error_clear"] = status[error] == ""
    validate_service(result, fields)
    return result


def validate_service(row, fields):
    """Reject malformed counters and unknown log keys."""
    keys = {"http", "elapsed_ms", "handshake_ms", "bytes", "age_sec", "error_clear"}
    power.require(isinstance(row, dict) and set(row) == keys, "invalid service row")
    power.require(type(row["http"]) is int and -65535 <= row["http"] <= 65535,
                  "invalid HTTP counter")
    for key in ("elapsed_ms", "handshake_ms", "bytes"):
        power.require(type(row[key]) is int and 0 <= row[key] <= 0xffffffff,
                      "invalid service counter")
    power.require(row["handshake_ms"] <= row["elapsed_ms"], "invalid timing")
    age = row["age_sec"]
    power.require((type(age) is int and 0 <= age <= 0xffffffff)
                  if fields[4] else age is None, "invalid age")
    power.require(type(row["error_clear"]) is bool if fields[5]
                  else row["error_clear"] is None, "invalid error flag")


def snapshot(status, variant, elapsed, version):
    """Build a sanitized record using one status request for all services."""
    result = power.snapshot(status, variant, elapsed, version)
    result["services"] = {k: service_snapshot(status, fields)
                          for k, fields in SERVICES.items()}
    power.require(result["services"]["crypto"]["bytes"] <= 2048,
                  "crypto body exceeds cap")
    return result


def summarize(rows, variant, version):
    """Count sampled states, not requests or independently verified alerts."""
    observations = []
    for row in rows:
        services = row.get("services")
        power.require(isinstance(services, dict) and set(services) == set(SERVICES),
                      "invalid service set")
        for name, fields in SERVICES.items():
            validate_service(services[name], fields)
        power.require(services["crypto"]["bytes"] <= 2048, "crypto body exceeds cap")
        observations.append({k: v for k, v in row.items() if k != "services"})
    result = power.summarize(observations, variant, version)
    result["services"] = {}
    for name in SERVICES:
        samples = [r["services"][name] for r in rows]
        good = [r for r in samples if r["http"] == 200 and r["error_clear"] is not False]
        result["services"][name] = {
            "http_observations": dict(Counter(str(r["http"]) for r in samples)),
            "http200_without_known_error_samples": len(good),
            "max_elapsed_ms": max(r["elapsed_ms"] for r in samples),
            "max_handshake_ms": max(r["handshake_ms"] for r in samples),
            "max_body_bytes": max(r["bytes"] for r in samples),
        }
    return result


def collect(args):
    """Read once per minute; retain partial evidence and stop on any failed read."""
    import requests
    power.require(re.fullmatch(r"[a-zA-Z0-9.-]+(?::[0-9]{1,5})?", args.host),
                  "invalid LAN host")
    rows = []
    with args.output.open("x", encoding="utf-8") as log, requests.Session() as client:
        client.trust_env = False
        start = time.monotonic()
        for offset in range(0, args.duration + 1, power.INTERVAL):
            time.sleep(max(0, start + offset - time.monotonic()))
            try:
                status = power.read_status(client, args.host)
            except requests.RequestException as exc:
                raise ValueError("status read failed") from exc
            row = snapshot(status, args.variant, int(time.monotonic()-start), args.version)
            log.write(json.dumps(row, sort_keys=True) + "\n")
            log.flush()
            rows.append(row)
    return rows


def main():
    """Review existing JSONL or collect a short diagnostic session."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--variant", choices=power.VARIANTS, required=True)
    parser.add_argument("--version", choices=power.VERSIONS, required=True)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--host")
    mode.add_argument("--review", type=Path)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--duration", type=int, default=1200)
    args = parser.parse_args()
    if (bool(args.host) != bool(args.output) or not 60 <= args.duration <= 1800
            or args.duration % 60):
        parser.error("live mode needs --output and duration 60–1800 in 60s steps")
    try:
        rows = (collect(args) if args.host else
                [json.loads(line) for line in args.review.read_text().splitlines()])
        print(json.dumps(summarize(rows, args.variant, args.version), indent=2))
    except (ValueError, OSError, TypeError, KeyError, AttributeError) as exc:
        parser.exit(1, f"FAIL: {exc}\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
