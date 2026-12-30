#!/usr/bin/env python3
"""Small read-only USP Mini observer for Python 3.9+ on Windows, Linux or macOS.

Run with one or two panel IPv4 addresses, in the desired display order.
One HTTP GET per device per round. No retries, login, redirects or config reads.
Use --page-every 10 to replace every tenth status read with an uncached GET /.
Ping uses the OS utility. A missing utility does not disable HTTP measurements.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime, timezone
import http.client as http
import ipaddress
import json
import math
from pathlib import Path
import platform
import re
import shutil
import socket
import subprocess
import threading
import time


PRIVATE = tuple(ipaddress.ip_network(cidr) for cidr in (
    "192.168.0.0/16", "10.0.0.0/8", "172.16.0.0/12"
))
STATUS = "/api/status"
LIMIT = 256 * 1024
STOP = 25
PING = shutil.which("ping")
METRICS = (
    "uptime", "connected", "rssi", "heap", "maxblk", "contstk",
    "miniAlertChecks", "miniAlertGoodChecks", "miniAlertGoodAgeSec",
    "miniAlertElapsedMs", "miniAlertHandshakeMs", "miniAlertLateMaxMs",
    "miniAlertLateNowMs", "wifiKeepAliveSkips"
)

# Existing /api/status fields only. A missing field is different from zero.
ALERT_NUMBERS = ("lowHeap", "lowBlk", "miniAlertStatus", "miniAlertTls", "miniAlertRx",
                 "miniAlertBodyResult", "miniAlertBodyBytes")
LOOP_NUMBERS = ("loopPasses", "loopWebTaken", "loopWebAnswered", "loopNetMaxMs",
                "loopWebMaxMs", "loopScreensMaxMs", "loopDownloadsMaxMs",
                "loopAida64MaxMs", "loopMqttMaxMs", "loopSlowDownload", "connEndCount")
END_FIELDS = ("why", "link", "code", "agoMs", "openMs", "awayMs", "download",
              "bytes", "heap", "block")


# The losses of the home Wi-Fi that an ESP32 board keeps, and their numbers.
DROPS_KEPT = 4
DROP_FIELDS = ("at", "ms", "addressMs", "reason", "lastReason", "fails", "joins", "moves")


def parse_args():
    """Accept individual home LAN addresses only."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ip", nargs="+", type=ipaddress.IPv4Address,
                        help="One or two panel LAN IPv4 addresses, separated by a space")
    parser.add_argument("--minutes", type=int, default=60,
                        help="Observation window in minutes, 0 for one sample")
    parser.add_argument("--interval", type=int, default=30,
                        help="Seconds to wait after each completed round (minimum 30)")
    parser.add_argument("--page-every", type=int, default=0, metavar="N",
                        help="GET / instead of status every N rounds (0 off, N >= 2)")
    parser.add_argument("--out", type=Path, help="New JSONL file (never overwritten)")
    opts = parser.parse_args()
    if len(opts.ip) > 2 or len(set(opts.ip)) != len(opts.ip):
        parser.error("Use one or two distinct panel IP addresses.")
    for ip in opts.ip:
        if not any(ip in network for network in PRIVATE):
            parser.error("Use a private IPv4 address of your own panel.")
    if not 0 <= opts.minutes <= 4320 or opts.interval < 30:
        parser.error("Use 0 to 4320 minutes and a pause of at least 30 seconds.")
    if opts.page_every < 0 or opts.page_every == 1:
        parser.error("--page-every takes 0 or an integer of at least 2.")
    return opts


def ping_once(host, size):
    """Measure one ICMP echo of the selected payload size. Never save OS output."""
    system = platform.system()
    if not PING or system not in ("Windows", "Linux", "Darwin"):
        return "unavailable"
    if system == "Windows":
        flags = ["-4", "-n", "1", "-w", "1500", "-l", str(size)]
    else:
        flags = ["-n", "-c", "1", "-s", str(size)]
    try:
        result = subprocess.run([PING, *flags, host], capture_output=True, timeout=2.5)
    except subprocess.TimeoutExpired:
        return "no_reply"
    except OSError:
        return "unavailable"
    if result.returncode == 0 and re.search(rb"ttl\s*=", result.stdout, re.I):
        return "reply"
    if result.returncode > 1 or result.stderr:
        return "error"
    return "no_reply"


def whole_numbers(values, names):
    """Return the entries of `values` in `names` that are whole numbers."""
    return {name: values[name] for name in names if type(values.get(name)) is int}


def wifi_drops(raw):
    """Return the numbers of miniWifiDrops, or None when the panel sent none.

    The panel leaves the field out before the first loss, and an older
    version never sends it.
    """
    drops = raw.get("miniWifiDrops")
    if not isinstance(drops, dict):
        return None
    last = drops.get("last")
    last = last[-DROPS_KEPT:] if isinstance(last, list) else []
    return {**whole_numbers(drops, ("count", "longestMs")),
            "last": [whole_numbers(drop, DROP_FIELDS) for drop in last if isinstance(drop, dict)]}


def link_diagnostics(raw):
    """Keep bounded numeric evidence of pressure on the loop and the TLS gate."""
    fields = whole_numbers(raw, ALERT_NUMBERS + LOOP_NUMBERS)
    gate = raw.get("tlsGate")
    if isinstance(gate, dict):
        fields["tlsGate"] = whole_numbers(gate, ("free", "block", "skipped"))
    skip = raw.get("miniAlertSkip")
    if isinstance(skip, dict):
        record = whole_numbers(skip, ("at", "free", "block", "goodAfterMs"))
        if skip.get("stage") in ("pre-trust", "post-trust"):
            record["stage"] = skip["stage"]
        fields["miniAlertSkip"] = record
    ends = raw.get("connEnds")
    if isinstance(ends, list):
        # Diagnostic Ultra sends newest first. Discard ports and unknown fields.
        fields["connEnds"] = [whole_numbers(end, END_FIELDS) for end in ends[:4]
                              if isinstance(end, dict)]
    return fields


def selected_metrics(data):
    """Keep only approved fields. Exclude credentials, IPs, SSIDs and raw event text."""
    raw = json.loads(data)
    if not isinstance(raw, dict) or "uptime" not in raw or "version" not in raw:
        raise ValueError("Unexpected status")
    fields = {k: raw[k] for k in METRICS if type(raw.get(k)) in (int, bool)}
    for key in ("version", "variant", "build"):
        value = raw.get(key)
        if isinstance(value, str) and re.fullmatch(r"[a-zA-Z0-9._+/-]{1,80}", value):
            fields[key] = value
    fields.update(link_diagnostics(raw))
    link = raw.get("miniLink")
    if isinstance(link, dict):
        for key in ("times", "degraded", "joins", "joinsRefused", "longestMs"):
            if type(link.get(key)) is int:
                fields["miniLink." + key] = link[key]
        last = link.get("last")
        if isinstance(last, dict):
            fields["miniLink.last"] = whole_numbers(last, ("at", "ms", "checks", "internet", "home"))
        if link.get("state") in ("healthy", "suspect", "degraded"):
            fields["miniLink.state"] = link["state"]
    drops = wifi_drops(raw)
    if drops is not None:
        fields["miniWifiDrops"] = drops
    return fields


def elapsed(start):
    """Return elapsed milliseconds using a monotonic clock."""
    return round(1000 * (time.monotonic() - start), 1)


def stop_socket(sock):
    """Bound a slow, continuously trickling response too."""
    try:
        sock.shutdown(socket.SHUT_RDWR)
    except OSError:
        pass


def read_reply(conn, row, start):
    """Measure time to the first byte separately from headers and full transfer."""
    row["stage"] = "first_byte"
    if not conn.sock.recv(1, socket.MSG_PEEK):
        raise ConnectionError("EOF")
    row["first_ms"] = elapsed(start)
    row["stage"] = "headers"
    with conn.getresponse() as response:
        row.update(code=response.status, headers_ms=elapsed(start), stage="body")
        expected = response.length
        body = response.read(LIMIT + 1)
        row["bytes"] = len(body)
        if len(body) > LIMIT or (expected is not None and expected != len(body)):
            return "INCOMPLETE"
        if response.status == 401:
            return "AUTH"
        if response.status != 200:
            return "HTTP_ERROR"
        row["stage"] = "payload"
        if row["path"] == STATUS:
            row.update(selected_metrics(body))
        elif not body or "text/html" not in response.getheader("Content-Type", "").lower():
            return "BAD_PAGE"
    row["stage"] = "done"
    return "OK"


def get_once(host, path):
    """Use a single direct IPv4 socket. Do not follow redirects or retry."""
    row = {"path": path, "stage": "connect"}
    conn = http.HTTPConnection(host, 80, timeout=4)
    start = time.monotonic()
    timer = None
    try:
        conn.connect()
        row["tcp_ms"] = elapsed(start)
        conn.sock.settimeout(STOP)
        timer = threading.Timer(max(0.01, STOP - row["tcp_ms"] / 1000),
                                stop_socket, (conn.sock,))
        timer.daemon = True
        timer.start()
        row["stage"] = "request"
        conn.request("GET", path, headers={"Connection": "close",
                                           "Accept-Encoding": "gzip" if path == "/" else "identity"})
        row["result"] = read_reply(conn, row, start)
    except (OSError, http.HTTPException, ValueError, RecursionError) as exc:
        row["result"] = type(exc).__name__
    finally:
        if timer:
            timer.cancel()
        conn.close()
    row["total_ms"] = elapsed(start)
    if row["total_ms"] >= STOP * 1000 and row["stage"] != "done":
        row["result"] = "DEADLINE"
    return row


def sample(target, path):
    """Align both ping sizes and the HTTP transaction for each labeled device."""
    label, host = target
    row = {"utc": datetime.now(timezone.utc).isoformat(timespec="milliseconds"),
           "panel": label}
    with ThreadPoolExecutor(max_workers=2) as pool:
        probes = {n: pool.submit(ping_once, host, n) for n in (32, 1400)}
        row.update(get_once(host, path))
        row.update({f"ping{n}": job.result() for n, job in probes.items()})
    row["over8s"] = row["total_ms"] >= 8000
    return row


def rounds(opts, output):
    """Leave a full quiet interval after completion, even after a timeout."""
    targets = [(f"P{i}", str(ip)) for i, ip in enumerate(opts.ip, start=1)]
    end = time.monotonic() + opts.minutes * 60
    number = 0
    with ThreadPoolExecutor(max_workers=len(targets)) as pool:
        while number == 0 or time.monotonic() < end:
            number += 1
            page = opts.page_every and number % opts.page_every == 0
            path = "/" if page else STATUS
            for row in pool.map(sample, targets, [path] * len(targets)):
                print(json.dumps(row), file=output, flush=True)
                values = [row.get(k, "-") for k in (
                    "utc", "panel", "path", "ping32", "ping1400", "code",
                    "tcp_ms", "first_ms", "total_ms", "result", "stage")]
                print(*values, flush=True)
                yield row
            if end - time.monotonic() <= opts.interval:
                break
            time.sleep(opts.interval)


def main():
    """A PASS covers only the HTTP samples observed, never Wi-Fi acceptance."""
    opts = parse_args()
    filename = opts.out or Path(datetime.now().strftime("usp-link-%Y%m%d-%H%M%S.jsonl"))
    print(f"Output {filename} | P1/P2 follow command-line order | ms from request start")
    print("UTC panel path ping32 ping1400 HTTP TCP first total result stage")
    count = failed = auth = slow = 0
    try:
        with filename.open("x", encoding="utf-8") as output:
            for row in rounds(opts, output):
                count += 1
                failed += row["result"] not in ("OK", "AUTH")
                auth += row["result"] == "AUTH"
                slow += row["over8s"]
    except KeyboardInterrupt:
        print("Stopped. Completed samples are saved.")
        return 130
    except OSError as exc:
        print("Output error", exc)
        return 2
    result = "FAIL" if failed else "INCOMPLETE" if auth else "PASS"
    print(f"HTTP {result} | samples {count} | errors {failed} | 401 {auth} | >=8s {slow}")
    return 1 if failed else 2 if auth else 0


if __name__ == "__main__":
    raise SystemExit(main())
