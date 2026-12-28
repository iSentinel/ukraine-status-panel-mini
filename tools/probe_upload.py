#!/usr/bin/env python3
"""Send many cut firmware uploads to a panel and count the broken ones.

Now and then an Ultra closes a firmware upload near its start and gives no
answer (issue #330). This script repeats the start of an upload many times
to find out how often that happens and why.

Nothing is installed. Only the first part of the firmware file is sent, and
the panel refuses a file that is not complete (answer 422). It keeps
running its firmware and does not restart. The script checks both at the end.

For every try the script notes:
    status      422 is the expected answer, 0 means "no answer"
    end         how the connection ended: FIN (closed), RST (reset),
                timeout
    port        the port of this computer; the panel notes the same number
    sent        bytes this computer took for sending, which is more than
                the panel has received
    seconds     how long the try took
    panel       what the panel says about this connection. Only a test build
                with USP_MINI_PORTAL_DIAG=1 has this (docs/LOCAL_API.md)

With --readers other programs are imitated that read /api/status all the
time, each once in --reader-seconds. With --hold the script connects and
sends its first byte only after so many seconds, as when the first packets
get lost on the way.

Use it only on your own panel. Every try writes to the part of the flash
memory that is kept for updates, so do not run it for days.

A panel with a web password: give the login name with --user. The password
is read from the environment variable USP_PANEL_PASSWORD, or asked for.

Examples:
    python3 tools/probe_upload.py --host 192.0.2.10 --image firmware.bin
    python3 tools/probe_upload.py --host 192.0.2.10 --image firmware.bin \\
        --tries 100 --readers 2 --log tries.jsonl

Exit codes: 0 every try got its answer, 1 the panel could not be reached or
the file is too short, 2 a try was broken off or the panel restarted.

Needs: Python 3.8+ and loguru (pip install loguru).
"""

import argparse
import json
import socket
import sys
import threading
import time
from collections import Counter
from pathlib import Path

from loguru import logger

from probe_body_limits import (PASSWORD_VARIABLE, Panel, make_panel, read_status,
                               receive_reply, status_of)

EXPECTED_STATUS = 422      # the panel's answer to a file that is not complete
UPLOAD_TIMEOUT = 60        # seconds to wait while sending or for the answer
READER_TIMEOUT = 1.5       # seconds an imitated reader waits for its answer
BOUNDARY = "usp-upload-probe"
# What is read from the status next to every try.
STATUS_FIELDS = ("uptime", "heap", "maxblk", "rssi", "miniAlertLateMaxMs",
                 "connEndCount", "connEnds")
# The numbers of src/ConnectionEnds.h in words.
REASONS = {1: "nothing sent in time", 2: "made way for another client",
           3: "client gone before the request was complete",
           4: "form ended before the file", 5: "gone in the middle of the file",
           6: "refused with an answer", 7: "request could not be read"}


def upload_request(panel, piece):
    """The bytes of an upload request with `piece` as the firmware file."""
    body = (f"--{BOUNDARY}\r\n"
            'Content-Disposition: form-data; name="firmware"; filename="firmware.bin"\r\n'
            "Content-Type: application/octet-stream\r\n\r\n").encode()
    body += piece + f"\r\n--{BOUNDARY}--\r\n".encode()
    lines = ["POST /update HTTP/1.1", f"Host: {panel.host}", "Connection: close",
             f"Content-Length: {len(body)}",
             f"Content-Type: multipart/form-data; boundary={BOUNDARY}"]
    if panel.login:
        lines.append(panel.login)
    return ("\r\n".join(lines) + "\r\n\r\n").encode() + body


def send_all(conn, data):
    """Sends `data`; returns how many bytes were taken before an error."""
    sent = 0
    try:
        while sent < len(data):
            sent += conn.send(data[sent:sent + 4096])
    except OSError as error:
        logger.debug(f"sending stopped after {sent} bytes: {error}")
    return sent


def try_upload(panel, data, hold=0.0):
    """Sends one upload, `hold` seconds after connecting; returns what
    happened as a dictionary."""
    result = {"at": time.strftime("%Y-%m-%dT%H:%M:%S%z"), "status": 0,
              "end": "not connected", "port": 0, "sent": 0}
    start = time.monotonic()
    try:
        with socket.create_connection((panel.host, panel.port),
                                      timeout=UPLOAD_TIMEOUT) as conn:
            result["port"] = conn.getsockname()[1]
            time.sleep(hold)
            result["sent"] = send_all(conn, data)
            answer, result["end"] = receive_reply(conn)
            result["status"] = status_of(answer)
    except OSError as error:
        result["error"] = str(error)
    result["seconds"] = round(time.monotonic() - start, 2)
    return result


def status_or_none(panel):
    """The STATUS_FIELDS of the panel, None when it does not answer."""
    try:
        return read_status(panel, STATUS_FIELDS)
    except (OSError, ValueError) as error:
        logger.warning(f"status not read: {error}")
        return None


def panel_note(status, port):
    """What the panel noted about the connection from `port`, or None."""
    for note in (status or {}).get("connEnds") or []:
        if note.get("port") == port:
            return note
    return None


def reason_of(result):
    """The reason of a broken try in words."""
    note = result.get("panel")
    if not note:
        return "the panel has no note about it"
    return REASONS.get(note.get("why"), f"reason {note.get('why')}")


def keep_reading(panel, seconds, stop):
    """An imitated reader: asks for the status until `stop` is set."""
    request = (f"GET /api/status HTTP/1.1\r\nHost: {panel.host}\r\n"
               "Connection: close\r\n")
    request += f"{panel.login}\r\n\r\n" if panel.login else "\r\n"
    while not stop.wait(seconds):
        try:
            with socket.create_connection((panel.host, panel.port),
                                          timeout=READER_TIMEOUT) as conn:
                conn.sendall(request.encode())
                receive_reply(conn)
        except OSError:
            pass                   # a real reader gives up and asks again too


def run_tries(panel, data, args):
    """Sends the uploads one after the other; returns their results."""
    results = []
    for number in range(1, args.tries + 1):
        before = status_or_none(panel)
        result = try_upload(panel, data, args.hold)
        after = status_or_none(panel)
        result.update(number=number, before=before, after=after,
                      panel=panel_note(after, result["port"]))
        results.append(result)
        good = result["status"] == EXPECTED_STATUS
        text = (f"try {number}: status {result['status']}, {result['end']}, "
                f"port {result['port']}, {result['sent']} bytes, {result['seconds']} s")
        if good:
            logger.info(text)
        else:
            logger.error(f"{text}: {reason_of(result)} {result['panel'] or ''}")
        if args.log:
            with args.log.open("a", encoding="utf-8") as file:
                file.write(json.dumps(result) + "\n")
        time.sleep(args.pause)
    return results


def report(results, first, last):
    """Logs the sums; returns True when every try got its answer and the
    panel still runs the same build without a restart."""
    broken = [r for r in results if r["status"] != EXPECTED_STATUS]
    logger.info(f"{len(results)} tries, {len(broken)} without the expected answer")
    for reason, count in Counter(reason_of(r) for r in broken).most_common():
        logger.info(f"  {count} x {reason}")
    same = first["build"] == last["build"] and last["uptime"] >= first["uptime"]
    if same:
        logger.info(f"the panel still runs build {last['build']} and did not restart")
    else:
        logger.error(f"the panel restarted or changed: before {first}, after {last}")
    return same and not broken


def parse_args():
    """Reads the command line."""
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--host", required=True,
                        help="the panel: its address or network name")
    parser.add_argument("--port", type=int, default=80,
                        help="the port of the web page (default 80)")
    parser.add_argument("--image", required=True, type=Path,
                        help="a firmware file for this panel; only its start is sent")
    parser.add_argument("--kilobytes", type=int, default=64,
                        help="how much of the file to send (default 64)")
    parser.add_argument("--tries", type=int, default=30,
                        help="how many uploads to send (default 30)")
    parser.add_argument("--pause", type=float, default=1.0,
                        help="seconds between two tries (default 1)")
    parser.add_argument("--hold", type=float, default=0.0,
                        help="seconds between connecting and the first byte (default 0)")
    parser.add_argument("--readers", type=int, default=0,
                        help="how many status readers to imitate (default 0)")
    parser.add_argument("--reader-seconds", type=float, default=2.0,
                        help="seconds between two reads of a reader (default 2)")
    parser.add_argument("--user",
                        help="login name of a panel with a web password; the "
                             f"password comes from {PASSWORD_VARIABLE} or is asked for")
    parser.add_argument("--log", type=Path,
                        help="add every try as one JSON line to this file")
    return parser.parse_args()


def first_part(path, size):
    """The first `size` bytes of the file; ValueError when that is all of it."""
    data = path.read_bytes()
    if not 0 < size < len(data):
        raise ValueError(f"{path} has {len(data)} bytes; the part to send "
                         f"({size}) must be shorter, so that it cannot be installed")
    return data[:size]


def main():
    """Runs the tries on one panel."""
    args = parse_args()
    panel: Panel = make_panel(args)
    try:
        data = upload_request(panel, first_part(args.image, args.kilobytes * 1024))
        first = read_status(panel, ("build", "uptime"))
    except (OSError, ValueError) as error:
        logger.error(f"cannot start: {error}")
        return 1
    stop = threading.Event()
    for _ in range(args.readers):
        threading.Thread(target=keep_reading, args=(panel, args.reader_seconds, stop),
                         daemon=True).start()
    try:
        results = run_tries(panel, data, args)
    finally:
        stop.set()
    try:
        last = read_status(panel, ("build", "uptime"))
    except (OSError, ValueError) as error:
        logger.error(f"the panel does not answer after the tries: {error}")
        return 2
    return 0 if report(results, first, last) else 2


if __name__ == "__main__":
    sys.exit(main())
