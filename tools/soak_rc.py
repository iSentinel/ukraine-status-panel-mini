#!/usr/bin/env python3
"""Sample an RC3 panel over HTTP GET, or review its sanitized JSONL offline."""
import argparse
import getpass
import json
import re
import time
from datetime import datetime, timezone
from pathlib import Path

from check_app import VARIANTS
from image_target import expected

VERSION = "0.6.0-rc4"
METRICS = ("uptime", "heap", "maxblk", "contstk", "miniCryptoHttp",
           "miniCryptoAgeSec", "miniCryptoMs", "miniCurrencyAgeSec",
           "miniCryptoHandshakeMs", "miniCryptoBytes")
INTERVAL = 300
DAY = 86400


def snapshot(status, variant, elapsed):
    """Allowlist numeric fields. Never log SSIDs, addresses or raw replies."""
    if not isinstance(status, dict) or status.get("fw") != "USP Mini":
        raise ValueError("unexpected status")
    if (status.get("version") != VERSION or status.get("variant") != variant
            or status.get("imageTarget") != expected(variant)):
        raise ValueError("panel identity changed")
    values = {key: status.get(key) for key in METRICS}
    if any(type(n) is not int for n in values.values()):
        raise ValueError("missing or malformed counters")
    if any(values[k] < 0 for k in METRICS if k != "miniCryptoHttp"):
        raise ValueError("invalid counter")
    prices = (status.get("miniCryptoError") == "" and values["miniCryptoHttp"] == 200
              and 0 < values["miniCryptoAgeSec"] < 900)
    values.update(elapsed=elapsed, version=VERSION, variant=variant,
                  utc=datetime.now(timezone.utc).isoformat(), fresh=prices)
    return values


def timings(samples, field):
    """Nearest-rank percentiles over distinct observed successful requests."""
    if not samples:
        return None
    values = sorted(s[field] for s in samples)
    return {f"p{p}": values[(len(values) * p - 1) // 100] for p in (50, 95)}


def summarize(rows, variant):
    """Distinguish test duration from panel uptime and detect sampling gaps."""
    if not rows:
        raise ValueError("no observations")
    for sample in rows:
        if (not isinstance(sample, dict) or sample.get("variant") != variant
                or sample.get("version") != VERSION
                or any(type(sample.get(k)) is not int for k in (*METRICS, "elapsed"))
                or type(sample.get("fresh")) is not bool
                or any(sample[k] < 0 for k in (*METRICS, "elapsed") if k != "miniCryptoHttp")
                or sample["miniCryptoHandshakeMs"] > sample["miniCryptoMs"]
                or sample["miniCryptoBytes"] > 2048):
            raise ValueError("invalid or mixed observation log")
    gaps = jumps = 0
    requests = []
    previous_update = None
    last = None
    for sample in rows:
        if last:
            dt = sample["elapsed"] - last["elapsed"]
            du = sample["uptime"] - last["uptime"]
            gaps += int(not 0 < dt <= INTERVAL + 30)
            jumps += int(du <= 0 or abs(dt - du) > 30)
        if (sample["fresh"] and sample["miniCryptoHttp"] == 200
                and 0 < sample["miniCryptoAgeSec"] < 900
                and sample["miniCryptoBytes"] > 0):
            update = sample["uptime"] - sample["miniCryptoAgeSec"]
            if previous_update is None or update > previous_update + 2:
                requests.append(sample)
                previous_update = update
        last = sample
    span = rows[-1]["elapsed"] - rows[0]["elapsed"]
    passed = span >= DAY and not gaps and not jumps and len(requests) >= 2
    return dict(status="PASS" if passed else "INCOMPLETE", samples=len(rows),
                duration_sec=span, gaps=gaps, uptime_discontinuities=jumps,
                observed_refreshes=len(requests),
                ticker_ms=timings(requests, "miniCryptoMs"),
                handshake_ms=timings(requests, "miniCryptoHandshakeMs"),
                body_bytes=timings(requests, "miniCryptoBytes"),
                min_heap=min(r["heap"] for r in rows), min_block=min(r["maxblk"] for r in rows),
                min_stack=min(r["contstk"] for r in rows))


def collect(args):
    """Make one bounded read per interval. No redirects, retries or writes."""
    import requests
    from requests.auth import HTTPDigestAuth

    if not re.fullmatch(r"[a-zA-Z0-9.-]+(?::[0-9]{1,5})?", args.host):
        raise ValueError("expected a host name or IPv4 address and optional port")
    auth = HTTPDigestAuth(args.user, getpass.getpass()) if args.user else None
    rows = []
    with args.output.open("x", encoding="utf-8") as log, requests.Session() as client:
        client.trust_env = False
        start = time.monotonic()
        while True:
            try:
                with client.get(f"http://{args.host}/api/status", auth=auth, timeout=8,
                                allow_redirects=False, stream=True) as reply:
                    if reply.status_code != 200:
                        raise ValueError(f"status HTTP {reply.status_code}")
                    raw = bytearray()
                    for chunk in reply.iter_content(4096):
                        raw.extend(chunk)
                        if len(raw) > 32768:
                            raise ValueError("oversized reply")
            except requests.RequestException as error:
                raise ValueError("status read failed") from error
            elapsed = int(time.monotonic() - start)
            sample = snapshot(json.loads(raw), args.variant, elapsed)
            log.write(json.dumps(sample) + "\n")
            log.flush()
            rows.append(sample)
            if elapsed - rows[0]["elapsed"] >= DAY:
                return rows
            time.sleep(INTERVAL)


def main():
    """Report evidence only. Physical checks and release decisions stay separate."""
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--variant", required=True, choices=sorted(VARIANTS))
    mode = cli.add_mutually_exclusive_group(required=True)
    mode.add_argument("--host", help="trusted LAN panel name or address")
    mode.add_argument("--review", type=Path, help="read existing JSONL without network")
    cli.add_argument("--output", type=Path, help="new JSONL path for live mode")
    cli.add_argument("--user", help="HTTP Digest user, prompt for the password")
    args = cli.parse_args()
    if (args.host is not None) != bool(args.output) or (args.review and args.user):
        cli.error("use --output with --host only and omit credentials for review")
    try:
        if args.review:
            rows = [json.loads(s) for s in args.review.read_text(encoding="utf-8").splitlines()]
        else:
            rows = collect(args)
        result = summarize(rows, args.variant)
    except (OSError, ImportError, ValueError) as exc:
        cli.exit(1, f"FAIL: {exc}\n")
    print(json.dumps(result, indent=2))
    return 0 if result["status"] == "PASS" else 1


if __name__ == "__main__":
    raise SystemExit(main())
