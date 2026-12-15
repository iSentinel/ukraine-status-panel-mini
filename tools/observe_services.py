#!/usr/bin/env python3
"""Check and summarize the data-source readings of a panel.

Used by tools/panel_soak.py (--kind services), which reads the panel.
"""

from collections import Counter

import observe_power as power

SERVICES = {
    "crypto": (
        "miniCryptoHttp",
        "miniCryptoMs",
        "miniCryptoHandshakeMs",
        "miniCryptoBytes",
        "miniCryptoAgeSec",
        "miniCryptoError",
    ),
    "currency": (
        "miniCurrencyHttp",
        "miniCurrencyMs",
        "miniCurrencyHandshakeMs",
        "miniCurrencyBytes",
        "miniCurrencyAgeSec",
        "miniCurrencyError",
    ),
    "alert": (
        "miniAlertStatus",
        "miniAlertElapsedMs",
        "miniAlertHandshakeMs",
        "miniAlertBodyBytes",
        None,
        None,
    ),
    "weather": (
        "miniWeatherStatus",
        "miniWeatherElapsedMs",
        "miniWeatherHandshakeMs",
        "miniWeatherBodyBytes",
        None,
        None,
    ),
}


def service_snapshot(status, fields):
    """Keep counters and error presence, never raw response or error text."""
    http, elapsed, handshake, size, age, error = fields
    result = dict(
        http=status.get(http),
        elapsed_ms=status.get(elapsed),
        handshake_ms=status.get(handshake),
        bytes=status.get(size),
        age_sec=status.get(age) if age else None,
        error_clear=None,
    )
    if error:
        power.require(
            isinstance(status.get(error), str), "missing service error"
        )
        result["error_clear"] = status[error] == ""
    validate_service(result, fields)
    return result


def validate_service(row, fields):
    """Reject malformed counters and unknown log keys."""
    keys = {
        "http",
        "elapsed_ms",
        "handshake_ms",
        "bytes",
        "age_sec",
        "error_clear",
    }
    power.require(
        isinstance(row, dict) and set(row) == keys, "invalid service row"
    )
    power.require(
        type(row["http"]) is int and -65535 <= row["http"] <= 65535,
        "invalid HTTP counter",
    )
    for key in ("elapsed_ms", "handshake_ms", "bytes"):
        power.require(
            type(row[key]) is int and 0 <= row[key] <= 0xFFFFFFFF,
            "invalid service counter",
        )
    power.require(row["handshake_ms"] <= row["elapsed_ms"], "invalid timing")
    age = row["age_sec"]
    power.require(
        (
            (type(age) is int and 0 <= age <= 0xFFFFFFFF)
            if fields[4]
            else age is None
        ),
        "invalid age",
    )
    power.require(
        (
            type(row["error_clear"]) is bool
            if fields[5]
            else row["error_clear"] is None
        ),
        "invalid error flag",
    )


def snapshot(status, variant, elapsed, version):
    """Build a sanitized record using one status request for all services."""
    result = power.snapshot(status, variant, elapsed, version)
    result["services"] = {
        k: service_snapshot(status, fields) for k, fields in SERVICES.items()
    }
    power.require(
        result["services"]["crypto"]["bytes"] <= 2048,
        "crypto body exceeds cap",
    )
    return result


def summarize(rows, variant, version):
    """Count sampled states, not requests or independently verified alerts."""
    observations = []
    for row in rows:
        services = row.get("services")
        power.require(
            isinstance(services, dict) and set(services) == set(SERVICES),
            "invalid service set",
        )
        for name, fields in SERVICES.items():
            validate_service(services[name], fields)
        power.require(
            services["crypto"]["bytes"] <= 2048, "crypto body exceeds cap"
        )
        observations.append({k: v for k, v in row.items() if k != "services"})
    result = power.summarize(observations, variant, version)
    result["services"] = {}
    for name in SERVICES:
        samples = [r["services"][name] for r in rows]
        good = [
            r
            for r in samples
            if r["http"] == 200 and r["error_clear"] is not False
        ]
        result["services"][name] = {
            "http_observations": dict(
                Counter(str(r["http"]) for r in samples)
            ),
            "http200_without_known_error_samples": len(good),
            "max_elapsed_ms": max(r["elapsed_ms"] for r in samples),
            "max_handshake_ms": max(r["handshake_ms"] for r in samples),
            "max_body_bytes": max(r["bytes"] for r in samples),
        }
    return result
