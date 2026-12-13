#!/usr/bin/env python3
"""Classify a local status snapshot without treating missing data as zero
volts."""

import argparse
import json
import math
import sys

MAX_REPLY = 32768
VERSION = "0.6.0-dev13"
STATES = ("off", "unknown", "stale", "reported")


def review(status):
    """Return only the meter state, validated measurement and numeric metadata.
    """
    if not isinstance(status, dict):
        raise ValueError("invalid status document")
    if (
        status.get("fw") != "USP Mini"
        or status.get("version") != VERSION
        or status.get("variant") != "esp8266"
        or status.get("imageTarget") != "@USP1:app:esp8266:4m1m:S!"
    ):
        raise ValueError("wrong firmware identity")
    state = status.get("miniShelly")
    error = status.get("miniShellyError")
    volts = status.get("miniShellyVoltage")
    uptime = status.get("uptime")
    if (
        state not in STATES
        or not isinstance(error, str)
        or type(uptime) is not int
        or uptime < 0
        or type(volts) not in (int, float)
        or not math.isfinite(volts)
        or not 0 <= volts <= 400
    ):
        raise ValueError("invalid meter fields")
    # A recent cached reading can still be marked reported after one error.
    # Do not classify that as a newly successful meter transaction.
    usable = state == "reported" and not error
    return {
        "version": VERSION,
        "uptime": uptime,
        "state": state,
        "error_clear": not error,
        "voltage": volts if usable else None,
        "measurement_available": usable,
        "independent_request_count": None,
        "hardware_qualified": False,
    }


def main():
    """Read bounded JSON from stdin; do not contact or modify the device."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.parse_args()
    try:
        raw = sys.stdin.buffer.read(MAX_REPLY + 1)
        if len(raw) > MAX_REPLY:
            raise ValueError("oversized status")
        print(json.dumps(review(json.loads(raw)), indent=2))
    except (ValueError, TypeError, OSError):
        parser.exit(1, "FAIL: invalid Shelly status evidence\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
