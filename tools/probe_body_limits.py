#!/usr/bin/env python3
"""Check the receive limits of the panel's web page on a real panel.

Every address of the web page takes a body of at most a set size (the
receive limits in docs/LOCAL_API.md). A longer request must be refused
before the panel reads its body. This script sends such requests over a
plain connection and checks the answers:

    near the limit     limit - 1 and limit bytes reach the page, which
                       answers them itself (400: unknown screen, not a
                       valid message or not JSON; 503 when the panel lacks memory for 8 KB
                       of settings, before or after reading them; any
                       other answer, or none, fails); limit + 1 is
                       refused with 413; for
                       /api/screen (128), /api/notify (512) and
                       /api/config (8192)
    short body         Content-Length: 1000000 with 10 bytes sent: 413,
                       at once, not after a long wait
    below zero         Content-Length: -1: 400
    in pieces          Transfer-Encoding: chunked: 501
    headers            a 2000-byte header line or 70 header lines: 431;
                       Content-Length twice or "5abc": 400; a multipart
                       form to /api/notify: 415; headers that pause for
                       2.5 s: 408; a body that takes over 3 s: 408.
                       The 70 lines are sent to ESP8266 boards only. An
                       ESP32 board with firmware 0.7.0 or older fails
                       the checks of Content-Length, of the form and of
                       the slow body (issues #95 and #136)
    unknown address    one byte to /no-such-page: 413
    no login           with --user: the settings and a small firmware
                       upload (1 KB, not a firmware image) without the
                       login are refused with 401, and the panel still
                       runs the same build at the end
    valid requests     the settings are read (200, JSON with the network
                       name and the Wi-Fi list) and the clock screen
                       is shown for one turn (200, {"ok":true})
    after all that     /api/status answers, and the free memory and the
                       largest free block are back near where they were
                       (a short answer can move them a little, so a small
                       difference is allowed); a status without these
                       numbers fails. Before and after, the status is
                       read 5 times; every reading is logged, the lowest,
                       middle and highest heap and largest block, the
                       lowest lowHeap and contstk and the largest alert
                       delay are reported, and the middle heap and largest
                       block are compared

The bodies are made so that nothing changes on the panel: the message
has a line break and the settings are not JSON, so both are refused by
the page itself (400) when they are read.

Use it only on your own panel, in your home network. Nothing is
installed, no setting changes.

A panel with a web password: give the login name with --user. The
password is read from the environment variable USP_PANEL_PASSWORD, or
asked for (it is never taken from the command line, where other users of
the computer could see it). Every request then logs in, and one more
check is made: the settings without a login are refused with 401.

Matched phase: the readings before and after are both taken after the
same wait (--settle seconds), so that a panel busy with its own fetches
at the start does not make the two sets differ. The image (version,
source commit and build of /api/status) is logged first; with
--expect-build the run stops when the panel runs another commit.
--repeat N sends the cases near the limits N times (for example while
the panel fetches its data), and --track-alerts reads the alert delay of
the panel after every case, so a request that held it up stands out.

Examples:
    python3 tools/probe_body_limits.py --host 192.0.2.10
    python3 tools/probe_body_limits.py --host usp-ultra-a1b2c3.local --heap-slack 2048
    USP_PANEL_PASSWORD=... python3 tools/probe_body_limits.py --host 192.0.2.10 \
        --user admin --settle 60 --expect-build be96e66
    python3 tools/probe_body_limits.py --help

Exit codes: 0 every check passed, 1 the panel could not be reached (or
runs another build than --expect-build), 2 a check failed.

Needs: Python 3.8+ and loguru (pip install loguru).
"""

import argparse
import base64
import getpass
import json
import os
import select
import socket
import statistics
import sys
import time
from typing import NamedTuple, Optional

from loguru import logger

TIMEOUT = 15            # seconds to wait for one answer
QUICK_SECONDS = 3.0     # a refusal of a short body must come sooner
SLOW_PAUSE = 2.5        # the pause inside the headers of the slow case;
                        # the panel allows 2 s for all headers
BODY_STEP = 1.0         # one byte of the slow body every so many seconds;
BODY_TOTAL = 3.0        # the panel allows 3 s for a whole body
SCREEN_LIMIT = 128      # receive limits of src/WebPortal.cpp (kRoutes)
NOTIFY_LIMIT = 512
CONFIG_LIMIT = 8192
SAMPLES = 5            # status readings before and after the checks
REQUIRED = ("heap", "maxblk", "lowHeap", "contstk")
STATUS_NUMBERS = ("heap", "maxblk", "lowHeap", "contstk", "miniAlertLateMaxMs")
# Fields of /api/status that name the image the panel runs.
IMAGE_FIELDS = ("version", "build", "variant")
PASSWORD_VARIABLE = "USP_PANEL_PASSWORD"
# What the page itself answers to a body within the limit (nothing changes
# on the panel): the message has a line break, the settings are not JSON
# ("InvalidInput": an "EmptyInput" would mean the body got lost on the way).
# A panel without the memory to parse 8 KB of settings says so with 503,
# or refuses them with 503 before reading (not enough room for the body).
EXPECTED = {
    "/api/notify": ((400, "text: 1 to 96 bytes"),),
    "/api/screen": ((400, "unknown page"),),
    "/api/config": ((400, "bad json (InvalidInput)"), (503, "not enough memory"),
                    (503, "request body refused")),
}


class Panel(NamedTuple):
    """Where the panel is, and the login header to send (None: none)."""
    host: str
    port: int = 80
    login: Optional[str] = None


def basic_login(user, password):
    """The "Authorization" header line of a Basic login."""
    token = base64.b64encode(f"{user}:{password}".encode()).decode()
    return f"Authorization: Basic {token}"


def request(panel, method, path, headers, body=b"", login=True):
    """Return HTTP status, wire text and seconds for one request."""
    return request_with_end(panel, method, path, headers, body, login)[:3]


def request_with_end(panel, method, path, headers, body=b"", login=True):
    """Also return how the socket read ended, for the Ultra probe (#141).

    `panel` is a Panel. `headers` is a list of "Name: value" lines, sent
    as given, so that odd headers can be tested; `body` may be shorter
    than the Content-Length says. The login of the panel is added unless
    `login` is False. Status 0 means the panel closed the connection
    without an answer; `text` is the whole answer, one letter per byte (Latin-1).
    """
    lines = [f"{method} {path} HTTP/1.1", f"Host: {panel.host}", "Connection: close"]
    if login and panel.login:
        lines.append(panel.login)
    head = "\r\n".join(lines + headers) + "\r\n\r\n"
    payload = head.encode() + body
    start = time.monotonic()
    with socket.create_connection((panel.host, panel.port), timeout=TIMEOUT) as conn:
        try:
            conn.sendall(payload)
        except OSError:
            pass                       # the panel may close before all is sent
        answer, end = receive_reply(conn)
    # Latin-1 turns every byte into one letter and back, so read_status()
    # gets the exact bytes again: a UTF-8 letter split between two pieces
    # of a chunked answer stays whole, and the piece lengths stay right.
    return status_of(answer), answer.decode("latin-1"), \
        time.monotonic() - start, end


def read_answer(conn):
    """Everything the panel sends until it closes the connection."""
    return receive_reply(conn)[0]


def receive_reply(conn):
    """Keep partial replies and distinguish EOF from reset and timeout."""
    data = b""
    try:
        while True:
            part = conn.recv(4096)
            if not part:
                return data, "FIN"
            data += part
    except ConnectionResetError:
        return data, "RST"
    except socket.timeout:
        return data, "timeout"
    except OSError as exc:
        return data, f"errno={exc.errno}"


def status_of(answer):
    """The status code from the first line of an answer, 0 when none."""
    first = answer.split(b"\r\n", 1)[0].split()
    return int(first[1]) if len(first) > 1 and first[1].isdigit() else 0


def read_status(panel, fields=STATUS_NUMBERS):
    """The `fields` of /api/status (memory and alert timing by default)."""
    status, text, seconds, end = request_with_end(panel, "GET", "/api/status", [])
    evidence = f"/api/status answered {status}, {len(text)} wire bytes, {end}, {seconds:.2f} s"
    if status != 200:
        raise OSError(evidence)
    try:
        data = json.loads(reply_body(text))
    except ValueError:
        raise ValueError(f"{evidence}, incomplete or invalid response") from None
    if not isinstance(data, dict):
        raise ValueError(f"{evidence}, expected a JSON object")
    if end != "FIN":
        logger.warning(evidence)
    return {name: data.get(name) for name in fields}


def check_image(panel, expected):
    """Log the image the panel runs; False when it is not `expected`.

    `expected` is the start of a source commit, or None to accept any.
    """
    image = read_status(panel, IMAGE_FIELDS)
    logger.info(f"panel image: {image}")
    build = str(image.get("build") or "")
    if expected and not build.startswith(expected):
        logger.error(f"the panel runs build {build!r}, not {expected!r}")
        return False
    return True


def read_samples(panel, count=SAMPLES):
    """The memory numbers of the status, read `count` times a second apart.

    Every reading is kept and logged. One reading is not enough: the largest
    free block of a panel swings by many kilobytes while it fetches its
    data, even with no request from here (12 to 31 KB seen on an Ultra).
    A reading without one of REQUIRED as a whole number raises ValueError:
    a missing value must fail the run, not be skipped.
    """
    samples = []
    for number in range(count):
        if number:
            time.sleep(1)
        sample = read_status(panel)
        for name in REQUIRED:
            value = sample[name]
            if isinstance(value, bool) or not isinstance(value, int):
                raise ValueError(f"status reading {number + 1}: '{name}' is {value!r}")
        logger.info(f"status reading {number + 1}: {sample}")
        samples.append(sample)
    return samples


def summary(samples):
    """Smallest, middle and largest heap and maxblk of the readings, the
    lowest lowHeap and contstk, and the largest alert delay."""
    result = {}
    for name in ("heap", "maxblk"):
        values = [sample[name] for sample in samples]
        result[name] = (min(values), statistics.median(values), max(values))
    result["lowHeap"] = min(sample["lowHeap"] for sample in samples)
    result["contstk"] = min(sample["contstk"] for sample in samples)
    delays = [sample["miniAlertLateMaxMs"] for sample in samples
              if isinstance(sample["miniAlertLateMaxMs"], int)]
    result["miniAlertLateMaxMs"] = max(delays) if delays else None
    return result


def reply_body(text):
    """Decode the wire response without exposing its contents in diagnostics."""
    head, separator, body = text.encode("latin-1").partition(b"\r\n\r\n")
    if not separator:
        raise ValueError("incomplete headers")
    headers = {}
    for line in head.split(b"\r\n")[1:]:
        key, _, value = line.partition(b":")
        headers[key.lower()] = value.strip().lower()
    if headers.get(b"transfer-encoding") == b"chunked":
        return unchunk(body)
    if b"content-length" in headers and len(body) != int(headers[b"content-length"]):
        raise ValueError("wrong body length")
    return body


def unchunk(body):
    """Joins an answer sent in pieces (Transfer-Encoding: chunked)."""
    out = b""
    while body:
        size_text, separator, rest = body.partition(b"\r\n")
        size = int(size_text.split(b";")[0], 16)
        if not separator or size < 0:
            raise ValueError("invalid chunk header")
        if size == 0:
            if b"\r\n\r\n" not in b"\r\n" + rest:
                raise ValueError("incomplete chunk trailer")
            return out
        if rest[size:size + 2] != b"\r\n":
            raise ValueError("incomplete chunk")
        out += rest[:size]
        body = rest[size + 2:]
    raise ValueError("missing final chunk")


def sized(path, length):
    """A body of `length` bytes for `path` that the page refuses itself."""
    start = {"/api/notify": b"text=%0A", "/api/screen": b"page="}.get(path, b"x")
    return (start + b"a" * length)[:length]


def page_answer(path, status, text):
    """True when `status` and `text` are the page's own answer for `path`."""
    return any(status == code and words in text for code, words in EXPECTED[path])


def edge_cases(panel, limit, path):
    """The cases around the limit of one address: (name, sender, check).

    A body within the limit must reach the page and get its own answer
    (EXPECTED); one byte more must get 413.
    """
    cases = []
    for length in (limit - 1, limit, limit + 1):
        body = sized(path, length)
        headers = [f"Content-Length: {length}",
                   "Content-Type: application/x-www-form-urlencoded"]
        refused = length > limit
        cases.append((f"{path} {length} bytes",
                      (lambda b=body, h=headers: request(panel, "POST", path, h, b)),
                      (lambda s, x, _t, r=refused: s == 413 if r else page_answer(path, s, x))))
    return cases


def settings_answer(text):
    """True when `text` is an answer with the settings as JSON.

    The fields checked are ones every build sends and none of them is a
    secret: the network name and the Wi-Fi list.
    """
    try:
        data = json.loads(text.split("\r\n\r\n", 1)[1])
    except (IndexError, ValueError):
        return False
    return (isinstance(data, dict) and isinstance(data.get("hostname"), str)
            and isinstance(data.get("wifi"), list))


def upload_without_login(panel):
    """A small firmware upload without the login; returns as request().

    The file is 1 KB of text, not a firmware image, so even a panel that
    took it would not install it. The whole request is a few hundred bytes
    more than that, so the check is short and never sends a real image.
    """
    mark = "probe-boundary"
    body = (f"--{mark}\r\n"
            'Content-Disposition: form-data; name="firmware"; filename="probe.bin"\r\n'
            "Content-Type: application/octet-stream\r\n\r\n").encode() + \
        b"not a firmware image\n" * 48 + f"\r\n--{mark}--\r\n".encode()
    headers = [f"Content-Type: multipart/form-data; boundary={mark}",
               f"Content-Length: {len(body)}"]
    return request(panel, "POST", "/update", headers, body, login=False)


def valid_cases(panel):
    """Ordinary requests that must still reach their pages and work.

    The only visible effect: the clock screen is shown for one turn. With a
    login, the settings and a firmware upload without it must also be
    refused (401).
    """
    form = "Content-Type: application/x-www-form-urlencoded"
    body = b"page=time"
    locked = [("settings without a login",
               lambda: request(panel, "GET", "/api/config", [], login=False),
               lambda s, _x, _t: s == 401),
              ("firmware upload without a login",
               lambda: upload_without_login(panel),
               lambda s, _x, t: s == 401 and t < QUICK_SECONDS)] if panel.login else []
    return locked + [
        ("read the settings",
         lambda: request(panel, "GET", "/api/config", []),
         lambda s, x, _t: s == 200 and settings_answer(x)),
        ("show the clock screen",
         lambda: request(panel, "POST", "/api/screen",
                         [f"Content-Length: {len(body)}", form], body),
         lambda s, x, _t: s == 200 and '"ok":true' in x),
    ]


def odd_cases(panel):
    """Short bodies, odd lengths, framing and an unknown address."""
    plain = "Content-Type: text/plain"
    return [
        ("short body, Content-Length 1000000",
         lambda: request(panel, "POST", "/api/notify",
                         ["Content-Length: 1000000", plain], b"x" * 10),
         lambda s, _x, t: s == 413 and t < QUICK_SECONDS),
        ("Content-Length -1",
         lambda: request(panel, "POST", "/api/notify", ["Content-Length: -1", plain]),
         lambda s, _x, t: s == 400 and t < QUICK_SECONDS),
        ("Transfer-Encoding chunked",
         lambda: request(panel, "POST", "/api/notify",
                         ["Transfer-Encoding: chunked", plain], b"5\r\nhello\r\n0\r\n\r\n"),
         lambda s, _x, t: s == 501 and t < QUICK_SECONDS),
        ("unknown address, 1 byte",
         lambda: request(panel, "POST", "/no-such-page", ["Content-Length: 1", plain], b"x"),
         lambda s, _x, t: s == 413 and t < QUICK_SECONDS),
    ]


def slow_request(panel):
    """A request whose headers stop for SLOW_PAUSE seconds in the middle.

    Returns as request(). The panel must not wait: it answers 408 once its
    2 s for the headers are over. The marker header lets the stand-in panel
    of the host tests know which request this is.
    """
    first = f"GET /api/status HTTP/1.1\r\nHost: {panel.host}\r\nX-Probe-Slow: 1\r\n"
    rest = "Connection: close\r\n\r\n"
    start = time.monotonic()
    with socket.create_connection((panel.host, panel.port), timeout=TIMEOUT) as conn:
        conn.sendall(first.encode())
        time.sleep(SLOW_PAUSE)
        try:
            conn.sendall(rest.encode())
        except OSError:
            pass                       # the panel may have closed already
        answer = read_answer(conn)
    return status_of(answer), answer.decode("latin-1"), time.monotonic() - start


def slow_body(panel, length=8):
    """A message whose body comes one byte every BODY_STEP seconds.

    Returns as request(). No pause is long enough for the 5 s idle timeout,
    so only the 3 s limit for the whole body can stop it (issue #95). The
    probe stops sending as soon as the panel answers: a byte sent after the
    panel closed could make the connection reset and lose the answer. The
    marker header lets the stand-in panel of the host tests know this case.
    """
    lines = ["POST /api/notify HTTP/1.1", f"Host: {panel.host}", "Connection: close",
             "Content-Type: text/plain", f"Content-Length: {length}",
             "X-Probe-Slow-Body: 1"]
    head = "\r\n".join(lines) + "\r\n\r\n"
    start = time.monotonic()
    with socket.create_connection((panel.host, panel.port), timeout=TIMEOUT) as conn:
        conn.sendall(head.encode())
        for _ in range(length):
            if select.select([conn], [], [], BODY_STEP)[0]:
                break                  # the panel has answered: stop sending
            try:
                conn.sendall(b"x")
            except OSError:
                break                  # the panel has closed already
        answer = read_answer(conn)
    return status_of(answer), answer.decode("latin-1"), time.monotonic() - start


def esp8266_only_cases(panel):
    """The size of all headers together, which only ESP8266 panels limit.

    More than 64 header lines, or more than 4 KB of headers in all: 431
    (issue #95). The ESP32 panels limit each line and the time instead.
    """
    many = [f"X-Probe-{n}: 1" for n in range(70)]
    large = [f"X-Probe-{n}: " + "a" * 900 for n in range(6)]
    return [
        ("70 header lines",
         lambda: request(panel, "GET", "/api/status", many),
         lambda s, _x, t: s == 431 and t < QUICK_SECONDS),
        ("6 header lines of 900 bytes",
         lambda: request(panel, "GET", "/api/status", large),
         lambda s, _x, t: s == 431 and t < QUICK_SECONDS),
    ]


def body_rule_cases(panel):
    """What the headers may say about the body, and its time (#95, #136).

    Content-Length twice or not plain digits: 400; a multipart form to an
    address other than the firmware upload: 415; a body slower than 3 s in
    all: 408; and the cases of no_body_cases() and announced_only_cases().
    """
    plain = "Content-Type: text/plain"
    form = "Content-Type: multipart/form-data; boundary=probe"
    return [
        ("Content-Length twice",
         lambda: request(panel, "POST", "/api/notify",
                         ["Content-Length: 5", "Content-Length: 5", plain], b"hello"),
         lambda s, _x, t: s == 400 and t < QUICK_SECONDS),
        ("Content-Length 5abc",
         lambda: request(panel, "POST", "/api/notify", ["Content-Length: 5abc", plain],
                         b"hello"),
         lambda s, _x, t: s == 400 and t < QUICK_SECONDS),
        ("multipart form to /api/notify",
         lambda: request(panel, "POST", "/api/notify", ["Content-Length: 5", form],
                         b"hello"),
         lambda s, _x, t: s == 415 and t < QUICK_SECONDS),
        ("body of 8 bytes, one a second",
         lambda: slow_body(panel),
         lambda s, _x, t: s == 408 and t < BODY_TOTAL + QUICK_SECONDS),
    ] + no_body_cases(panel) + announced_only_cases(panel)


def announced_only_cases(panel):
    """A body over the limit of its address, announced but never sent.

    The panel must refuse it from the headers alone (413), without waiting
    for the body (issue #79). Before, it kept room for up to 8 KB at any
    address and waited 3 s for the bytes, then answered 408.
    """
    plain = "Content-Type: text/plain"
    limits = (("/api/reboot", 64), ("/api/screen", SCREEN_LIMIT), ("/api/notify", NOTIFY_LIMIT))
    return [(f"{limit + 1} bytes announced to {path}, none sent",
             lambda path=path, limit=limit: request(
                 panel, "POST", path, [f"Content-Length: {limit + 1}", plain]),
             lambda s, _x, t: s == 413 and t < QUICK_SECONDS)
            for path, limit in limits]


def no_body_cases(panel):
    """A GET must not announce a body (issue #95).

    The panel reads no body after a GET, so bytes sent as one would be
    taken as the next request. Content-Length above 0: 413; twice or not
    plain digits: 400; Transfer-Encoding: 501; Content-Length 0 passes.
    """
    def get(headers, body=b""):
        return lambda: request(panel, "GET", "/api/status", headers, body)

    def refused(code):
        return lambda s, _x, t: s == code and t < QUICK_SECONDS
    return [
        ("GET with Content-Length 5", get(["Content-Length: 5"], b"hello"), refused(413)),
        # No byte of the body is sent: the panel must not wait for it.
        ("GET with Content-Length 5, no body sent", get(["Content-Length: 5"]), refused(413)),
        ("GET with Content-Length twice",
         get(["Content-Length: 0", "Content-Length: 0"]), refused(400)),
        ("GET with Content-Length 5abc", get(["Content-Length: 5abc"]), refused(400)),
        ("GET with Transfer-Encoding",
         get(["Transfer-Encoding: chunked"], b"0\r\n\r\n"), refused(501)),
        ("GET with Content-Length 0", get(["Content-Length: 0"]), refused(200)),
    ]


def header_cases(panel, variant):
    """Rules for the request line and the headers (issue #95).

    Every panel: a header line over 1 KB gets 431 and headers slower than
    2 s get 408, and the checks of body_rule_cases(). ESP8266 panels (their
    `variant` starts with "esp8266") also get esp8266_only_cases().
    """
    cases = [
        ("header line of 2000 bytes",
         lambda: request(panel, "GET", "/api/status", ["X-Probe: " + "a" * 2000]),
         lambda s, _x, t: s == 431 and t < QUICK_SECONDS),
        ("headers paused for 2.5 s",
         lambda: slow_request(panel),
         lambda s, _x, t: s == 408 and t < SLOW_PAUSE + QUICK_SECONDS),
    ] + body_rule_cases(panel)
    if str(variant or "").startswith("esp8266"):
        return cases + esp8266_only_cases(panel)
    logger.info(f"variant {variant!r}: the check of the number of headers is skipped")
    return cases


def alert_delay(panel):
    """The largest alert delay the panel reports now (ms), None if unknown."""
    try:
        return read_status(panel, ("miniAlertLateMaxMs",))["miniAlertLateMaxMs"]
    except (OSError, ValueError) as error:
        logger.warning(f"alert delay unavailable: {error}")
        return None


def refusal_detail(status, text):
    """Only log known error labels, never headers, credentials or settings."""
    if status != 503:
        return ""
    try:
        data = json.loads(reply_body(text))
    except ValueError:
        data = None
    reason = data.get("error") if isinstance(data, dict) else None
    if reason in ("request body refused", "not enough memory"):
        return f", reason={reason}"
    return ", reason=unknown"


def run_checks(cases, panel=None):
    """Runs every case; returns the number of failed ones.

    Each line of the log has its time. With `panel`, the alert delay of the
    panel is read after every case too, so a request that held the panel
    up shows next to its own line.
    """
    failed = 0
    for name, send, passed in cases:
        try:
            status, text, seconds = send()
        except OSError as error:
            status, text, seconds = 0, "", 0.0
            logger.warning(f"{name}: {error}")
        ok = passed(status, text, seconds)
        failed += 0 if ok else 1
        log = logger.info if ok else logger.error
        late = f", alert delay {alert_delay(panel)} ms" if panel else ""
        detail = refusal_detail(status, text)
        log(f"{'PASS' if ok else 'FAIL'} {name}: status {status}, {seconds:.2f} s{late}{detail}")
        time.sleep(0.5)                # let the panel finish the request
    return failed


def memory_back(before, after, slack):
    """True when the free memory after the checks is close to before.

    `before` and `after` are summaries (summary()). The middle values of
    heap and maxblk are compared, so one reading taken in the middle of a
    fetch of the panel decides nothing either way.
    """
    logger.info(f"before (min, median, max): {before}")
    logger.info(f"after  (min, median, max): {after}")
    passed = True
    for name in ("heap", "maxblk"):
        drop = before[name][1] - after[name][1]
        if drop > slack:
            logger.error(f"median {name} fell by {drop} bytes")
            passed = False
    return passed


def parse_args():
    """Reads the command line."""
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--host", required=True,
                        help="the panel: its address or network name")
    parser.add_argument("--port", type=int, default=80,
                        help="the port of the web page (default 80)")
    parser.add_argument("--heap-slack", type=int, default=1024,
                        help="how many bytes less free memory after the checks is "
                             "still fine (default 1024)")
    parser.add_argument("--user",
                        help="login name of a panel with a web password; the "
                             f"password comes from {PASSWORD_VARIABLE} or is asked for")
    parser.add_argument("--settle", type=float, default=2.0,
                        help="seconds to wait before the readings before and "
                             "after the checks (default 2)")
    parser.add_argument("--expect-build",
                        help="start of the source commit the panel must run")
    parser.add_argument("--repeat", type=int, default=1,
                        help="how many times to send the cases near the limits "
                             "(default 1)")
    parser.add_argument("--track-alerts", action="store_true",
                        help="read the alert delay of the panel after every case")
    return parser.parse_args()


def make_panel(args):
    """The Panel of the command line, with its login when --user is given."""
    if not args.user:
        return Panel(args.host, args.port)
    password = os.environ.get(PASSWORD_VARIABLE) or getpass.getpass(
        f"web password of {args.host}: ")
    return Panel(args.host, args.port, basic_login(args.user, password))


def main():
    """Runs the checks on one panel."""
    args = parse_args()
    panel = make_panel(args)
    try:
        if not check_image(panel, args.expect_build):
            return 1
        image = read_status(panel, ("build", "variant"))
        time.sleep(args.settle)
        before = summary(read_samples(panel))
    except (OSError, ValueError) as error:
        logger.error(f"cannot read the status of {args.host}: {error}")
        return 1
    edges = edge_cases(panel, SCREEN_LIMIT, "/api/screen") + \
        edge_cases(panel, NOTIFY_LIMIT, "/api/notify") + \
        edge_cases(panel, CONFIG_LIMIT, "/api/config")
    cases = edges * max(1, args.repeat) + odd_cases(panel) + \
        header_cases(panel, image["variant"]) + valid_cases(panel)
    failed = run_checks(cases, panel if args.track_alerts else None)
    time.sleep(args.settle)
    try:
        after = summary(read_samples(panel))
    except (OSError, ValueError) as error:
        logger.error(f"the panel does not answer after the checks: {error}")
        return 2
    failed += 0 if memory_back(before, after, args.heap_slack) else 1
    # The panel must still run the same image: nothing was installed.
    failed += 0 if check_image(panel, image["build"]) else 1
    logger.info(f"{len(cases) + 2 - failed} of {len(cases) + 2} checks passed")
    return 0 if failed == 0 else 2


if __name__ == "__main__":
    sys.exit(main())
