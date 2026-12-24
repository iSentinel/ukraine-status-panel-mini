#!/usr/bin/env python3
"""Checks of tools/probe_body_limits.py (no panel needed).

A small stand-in panel answers on a local port. It follows the receive
limits of the real one (413 / 400 / 501 before the body is read), or, with
`gate=False`, reads every body like the panel did before the limits. The
probe must pass the first and fail the second.

This tests the probe only. It is no evidence of how a real panel behaves:
that comes from running the probe on a panel.
"""
import socket
import sys
import threading
import time
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import probe_body_limits as probe  # noqa: E402

probe.logger.remove()   # the checks need no log lines

LIMITS = {"/api/screen": 128, "/api/notify": 512, "/api/config": 8192}
STATUS = (b'{"version":"0.6.1-dev3","build":"be96e66","variant":"esp8266",'
          b'"heap":30000,"maxblk":20000,"lowHeap":9000,"contstk":1200}')
# The login of the stand-in panel when it has a web password.
LOGIN = probe.basic_login("admin", "secret")
CONFIG = b'{"hostname":"usp-ultra-a1b2c3","wifi":[]}'


def read_head(conn):
    """The request line and headers, as a list of lines."""
    data = b""
    while b"\r\n\r\n" not in data:
        part = conn.recv(1024)
        if not part:
            break
        data += part
    return data.split(b"\r\n\r\n", 1)[0].decode().split("\r\n")


def verdict(lines, gate, login=None):
    """The status code the stand-in panel answers with.

    As on the panel: a POST passes the receive limit of its address first
    (when `gate`), then the login (when the panel has one, 401 without
    it), then reaches its page. A GET has no body to check.
    /api/screen with page=time works; every other body is refused by its
    page (400).
    """
    method, path = lines[0].split()[:2]
    if gate:
        refused = line_verdict(lines)
        if refused:
            return refused
    headers = dict(line.split(": ", 1) for line in lines[1:])
    # The firmware upload is a multipart form, which the limits do not check.
    if method == "POST" and gate and path != "/update":
        refused = body_verdict(headers, path)
        if refused:
            return refused
    if login and f"Authorization: {headers.get('Authorization')}" != login:
        return 401
    if method == "GET":
        return 200
    return 200 if path == "/api/screen" and headers.get("Content-Length") == "9" else 400


def line_verdict(lines):
    """The refusal of the line and header rules (issue #95), or 0.

    The stand-in cannot see a pause, so the slow case is known by its
    marker header, as the panel would refuse it.
    """
    if any(len(line) > 1024 for line in lines) or len(lines) - 1 > 64:
        return 431
    if sum(len(line) + 2 for line in lines) > 4096:
        return 431
    if "X-Probe-Slow: 1" in lines or "X-Probe-Slow-Body: 1" in lines:
        return 408
    lengths = [line for line in lines if line.lower().startswith("content-length:")]
    if len(lengths) > 1 or any(not v.split(":", 1)[1].strip().lstrip("-").isdigit()
                               for v in lengths):
        return 400
    if lines[0].startswith("GET"):
        # A GET takes no body: none may be announced.
        if any(line.lower().startswith("transfer-encoding:") for line in lines):
            return 501
        return 413 if any(int(v.split(":", 1)[1]) > 0 for v in lengths) else 0
    if any(line.lower().startswith("content-type: multipart/") for line in lines) \
            and not lines[0].startswith("POST /update "):
        return 415
    return 0


def body_verdict(headers, path):
    """The refusal of the receive limits for a POST, or 0 when it passes."""
    if "Transfer-Encoding" in headers:
        return 501
    length = int(headers.get("Content-Length", "0"))
    if length < 0:
        return 400
    if length > LIMITS.get(path, 0):
        return 413
    return 0


ANSWERS = {"/api/notify": b'{"error":"text: 1 to 96 bytes, no line breaks"}',
           "/api/screen": b'{"error":"unknown page"}',
           "/api/config": b'{"ok":false,"error":"bad json (InvalidInput)"}'}


def serve(server, gate, status=STATUS, login=None):
    """Answers requests until the socket is closed."""
    while True:
        try:
            conn, _ = server.accept()
        except OSError:
            return
        with conn:
            lines = read_head(conn)
            code = verdict(lines, gate, login)
            path = lines[0].split()[1]
            body = ANSWERS.get(path, b'{"ok":false}')
            if code == 200:
                body = {"/api/screen": b'{"ok":true}', "/api/config": CONFIG}.get(path, status)
            if code in (413, 501) or (code == 400 and "-1" in str(lines)):
                body = b'{"ok":false,"error":"request body refused"}'
            conn.sendall(b"HTTP/1.1 %d X\r\nContent-Length: %d\r\n\r\n%s"
                         % (code, len(body), body))


class ProbeTest(unittest.TestCase):
    """The probe against the stand-in panel, with and without the limits."""

    def run_probe(self, gate, status=STATUS, login=None, extra=(), env=None):
        """Runs the probe; returns its exit code.

        `login` gives the stand-in panel a web password; `extra` adds
        command line options; `env` sets environment variables.
        """
        server = socket.socket()
        server.bind(("127.0.0.1", 0))
        server.listen(8)
        thread = threading.Thread(target=serve, args=(server, gate, status, login),
                                  daemon=True)
        thread.start()
        argv = ["probe", "--host", "127.0.0.1",
                "--port", str(server.getsockname()[1]), *extra]
        try:
            with patch.object(sys, "argv", argv), patch.object(probe.time, "sleep"), \
                    patch.dict(probe.os.environ, env or {}):
                return probe.main()
        finally:
            server.close()

    def test_panel_with_limits_passes(self):
        self.assertEqual(self.run_probe(gate=True), 0)

    def test_panel_without_limits_fails(self):
        self.assertEqual(self.run_probe(gate=False), 2)

    def test_panel_with_password(self):
        """With --user the probe logs in everywhere and checks the 401."""
        env = {probe.PASSWORD_VARIABLE: "secret"}
        self.assertEqual(self.run_probe(gate=True, login=LOGIN,
                                        extra=("--user", "admin"), env=env), 0)

    def test_wrong_password_fails(self):
        """A wrong password cannot read the status: exit 1."""
        env = {probe.PASSWORD_VARIABLE: "wrong"}
        self.assertEqual(self.run_probe(gate=True, login=LOGIN,
                                        extra=("--user", "admin"), env=env), 1)

    def test_upload_without_login_must_be_refused(self):
        """A panel that takes a firmware upload without the login fails."""
        env = {probe.PASSWORD_VARIABLE: "secret"}
        taken = (200, "HTTP/1.1 200 X\r\n\r\nOK", 0.1)
        with patch.object(probe, "upload_without_login", lambda _panel: taken):
            self.assertEqual(self.run_probe(gate=True, login=LOGIN,
                                            extra=("--user", "admin"), env=env), 2)

    def test_upload_is_small(self):
        """The upload check sends about 1 KB, never a real image."""
        sent = []
        with patch.object(probe, "request", lambda *a, **k: sent.append(a) or (401, "", 0)):
            probe.upload_without_login(probe.Panel("127.0.0.1"))
        body = sent[0][4]
        self.assertLess(len(body), 2048)
        self.assertNotEqual(body[:1], b"\xe9")      # not the start of an image

    def test_get_must_not_announce_a_body(self):
        """The stand-in panel answers a GET as the panel does (issue #95)."""
        def get(*headers):
            return verdict(["GET /api/status HTTP/1.1", *headers], gate=True)
        self.assertEqual(get(), 200)
        self.assertEqual(get("Content-Length: 0"), 200)
        self.assertEqual(get("Content-Length: 5"), 413)
        self.assertEqual(get("Content-Length: 5abc"), 400)
        self.assertEqual(get("Content-Length: 0", "Content-Length: 0"), 400)
        self.assertEqual(get("Transfer-Encoding: chunked"), 501)

    def test_header_cases_follow_the_variant(self):
        """ESP8266 panels get every check; ESP32 panels only the two that
        their web server has (line length and slow headers)."""
        panel = probe.Panel("127.0.0.1")
        names = [name for name, _send, _ok in probe.header_cases(panel, "esp8266")]
        self.assertEqual(len(names), 17)
        self.assertIn("body of 8 bytes, one a second", names)
        self.assertIn("GET with Content-Length 5", names)
        self.assertIn("65 bytes announced to /api/reboot, none sent", names)
        for variant in ("c2", "sdc2-noshelly", "pro", None):
            short = [name for name, _send, _ok in probe.header_cases(panel, variant)]
            self.assertEqual(short, ["header line of 2000 bytes",
                                     "headers paused for 2.5 s"])

    def test_esp32_panel_passes_without_esp8266_rules(self):
        """An ESP32 stand-in panel that only has the core's line rules
        passes: the ESP8266-only header checks are not sent to it."""
        status = STATUS.replace(b'"esp8266"', b'"c2"')
        with patch.object(probe, "esp8266_only_cases",
                          side_effect=AssertionError("sent to an ESP32 panel")):
            self.assertEqual(self.run_probe(gate=True, status=status), 0)

    def test_slow_body_stops_at_the_answer(self):
        """The slow body sends a byte at a time and stops sending once the
        panel answers, so the answer is not lost to a reset."""
        server = socket.socket()
        server.bind(("127.0.0.1", 0))
        server.listen(1)
        got = []

        def panel_side():
            conn, _ = server.accept()
            with conn:
                read_head(conn)
                got.append(conn.recv(1) + conn.recv(1) + conn.recv(1))
                conn.sendall(b"HTTP/1.1 408 X\r\nContent-Length: 0\r\n\r\n")
                time.sleep(0.3)        # the probe must not send while waiting
                conn.setblocking(False)
                try:
                    got.append(conn.recv(100))
                except BlockingIOError:
                    got.append(b"")

        thread = threading.Thread(target=panel_side, daemon=True)
        thread.start()
        with patch.object(probe, "BODY_STEP", 0.2):
            status, _text, _seconds = probe.slow_body(
                probe.Panel("127.0.0.1", server.getsockname()[1]))
        thread.join(2)
        server.close()
        self.assertEqual(status, 408)
        self.assertEqual(got, [b"xxx", b""])

    def test_password_panel_without_login_fails(self):
        """Without --user a panel with a password stops the run (exit 1)."""
        self.assertEqual(self.run_probe(gate=True, login=LOGIN), 1)

    def test_repeat_and_alert_tracking(self):
        """--repeat and --track-alerts run against the stand-in panel."""
        self.assertEqual(self.run_probe(gate=True, extra=("--repeat", "3",
                                                          "--track-alerts")), 0)
        self.assertEqual(self.run_probe(gate=False, extra=("--repeat", "2")), 2)

    def test_expected_build(self):
        """--expect-build passes the right commit and stops at another."""
        self.assertEqual(self.run_probe(gate=True, extra=("--expect-build", "be96")), 0)
        self.assertEqual(self.run_probe(gate=True, extra=("--expect-build", "abc1")), 1)

    def test_limit_before_login(self):
        """As on the panel, an oversize body is refused before the login."""
        over = ["POST /api/screen HTTP/1.1", "Content-Length: 129"]
        self.assertEqual(verdict(over, gate=True, login=LOGIN), 413)
        self.assertEqual(verdict(["GET /api/config HTTP/1.1"], True, LOGIN), 401)

    def test_missing_memory_numbers_fail(self):
        """A status without the memory numbers stops the run (exit 1)."""
        self.assertEqual(self.run_probe(gate=True, status=b'{"heap":30000}'), 1)

    def test_samples_must_be_whole_numbers(self):
        good = {"heap": 1, "maxblk": 1, "lowHeap": 1, "contstk": 1,
                "miniAlertLateMaxMs": None}
        for name, bad in (("heap", None), ("maxblk", "1"), ("contstk", True),
                          ("lowHeap", 1.5)):
            sample = dict(good, **{name: bad})
            with patch.object(probe, "read_status", return_value=sample), \
                    patch.object(probe.time, "sleep"):
                with self.assertRaises(ValueError):
                    probe.read_samples(("x", 80), 3)

    def test_summary_and_median_compare(self):
        def sample(heap, maxblk, late=None):
            return {"heap": heap, "maxblk": maxblk, "lowHeap": heap - 100,
                    "contstk": 900 + heap % 7, "miniAlertLateMaxMs": late}
        before = probe.summary([sample(30000, 12000), sample(31000, 31000, 5),
                                sample(30500, 20000, 9)])
        self.assertEqual(before["heap"], (30000, 30500, 31000))
        self.assertEqual(before["maxblk"], (12000, 20000, 31000))
        self.assertEqual(before["lowHeap"], 29900)
        self.assertEqual(before["miniAlertLateMaxMs"], 9)
        same = probe.summary([sample(30400, 19500)] * 3)
        lower = probe.summary([sample(25000, 19500)] * 3)
        self.assertTrue(probe.memory_back(before, same, 1024))
        self.assertFalse(probe.memory_back(before, lower, 1024))

    def test_screen_limit_and_valid_request(self):
        """Over the limit: 413 before the page; a valid request reaches it."""
        over = ["POST /api/screen HTTP/1.1", "Content-Length: 129"]
        valid = ["POST /api/screen HTTP/1.1", "Content-Length: 9"]
        self.assertEqual(verdict(over, gate=True), 413)
        self.assertEqual(verdict(valid, gate=True), 200)
        self.assertEqual(verdict(over, gate=False), 400)

    def test_settings_answer(self):
        head = "HTTP/1.1 200 OK\r\n\r\n"
        self.assertTrue(probe.settings_answer(head + CONFIG.decode()))
        self.assertFalse(probe.settings_answer(head + '{"hostname":1}'))
        self.assertFalse(probe.settings_answer(head + "not json"))
        self.assertFalse(probe.settings_answer(head + '["hostname", "wifi"]'))
        self.assertFalse(probe.settings_answer(head + '"text"'))

    def test_no_panel(self):
        argv = ["probe", "--host", "127.0.0.1", "--port", "9"]
        with patch.object(sys, "argv", argv):
            self.assertEqual(probe.main(), 1)

    def test_settings_page_answers(self):
        """The 8 KB settings case of the Ultra rerun (PR 93): a lost body
        ("EmptyInput") fails; parsed, or refused for memory, passes."""
        self.assertFalse(probe.page_answer("/api/config", 400, "bad json (EmptyInput)"))
        self.assertTrue(probe.page_answer("/api/config", 400, "bad json (InvalidInput)"))
        self.assertTrue(probe.page_answer("/api/config", 503, "request body refused"))
        self.assertTrue(probe.page_answer("/api/config", 503, "not enough memory"))
        self.assertFalse(probe.page_answer("/api/config", 0, ""))

    def test_answer_helpers(self):
        self.assertEqual(probe.status_of(b"HTTP/1.1 413 X\r\n\r\n"), 413)
        self.assertEqual(probe.status_of(b""), 0)
        self.assertEqual(probe.unchunk(b"3\r\nabc\r\n2\r\nde\r\n0\r\n\r\n"), b"abcde")
        for length in (1, 511, 512, 513, 8193):
            self.assertEqual(len(probe.sized("/api/notify", length)), length)
            self.assertEqual(len(probe.sized("/api/config", length)), length)


class DiagnosticTest(unittest.TestCase):
    def test_only_known_refusal_labels_are_logged(self):
        head = "HTTP/1.1 503 X\r\nX-Private: secret\r\n\r\n"
        for reason in ("not enough memory", "request body refused", "secret"):
            text = head + '{"error":"' + reason + '"}'
            expected = reason if reason != "secret" else "unknown"
            self.assertEqual(probe.refusal_detail(503, text), ", reason=" + expected)
            self.assertEqual(probe.refusal_detail(413, text), "")
        self.assertEqual(probe.refusal_detail(503, head + "secret"), ", reason=unknown")

    def test_receive_end(self):
        for last, end in ((b"", "FIN"), (ConnectionResetError(), "RST"),
                          (socket.timeout(), "timeout"), (OSError(5, "x"), "errno=5")):
            with patch("socket.socket") as conn:
                conn.recv.side_effect = [b"partial", last]
                self.assertEqual(probe.receive_reply(conn), (b"partial", end))

    def test_incomplete_status_reports_wire_length_without_body(self):
        head = "HTTP/1.1 200 OK\r\n"
        for tail in ("X-Private: secret", "\r\n{", "Content-Length: 7\r\n\r\n{}",
                     "Transfer-Encoding: chunked\r\n\r\n2\r\n{}\r\n",
                     "Transfer-Encoding: chunked\r\n\r\n2\r\n{}\r\n0\r\n"):
            text = head + tail
            with patch.object(probe, "request_with_end", return_value=(200, text, 3, "RST")):
                with self.assertRaises(ValueError) as raised:
                    probe.read_status(None)
                self.assertIn(f"{len(text)} wire bytes, RST", str(raised.exception))
                self.assertNotIn("secret", str(raised.exception))

    def test_complete_status_after_reset_is_still_usable(self):
        text = 'HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\n{"heap":7}'
        with patch.object(probe, "request_with_end", return_value=(200, text, 1, "RST")), \
                patch.object(probe.logger, "warning") as warning:
            self.assertEqual(probe.read_status(None, ("heap",)), {"heap": 7})
            self.assertIn("RST", warning.call_args[0][0])


class ChunkedStatusTest(unittest.TestCase):
    """/api/status sent in pieces, with a piece border inside a UTF-8 letter
    (Ultra run of PR 93: 12 of 30 reads failed with int('', 16))."""

    def test_split_letter(self):
        body = '{"heap":30000,"maxblk":20000,"name":"Київ"}'.encode()
        cut = body.index("ї".encode()) + 1        # inside the two bytes of "ї"
        pieces = b"".join(b"%x\r\n%s\r\n" % (len(p), p) for p in (body[:cut], body[cut:]))
        answer = (b"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n"
                  + pieces + b"0\r\n\r\n")
        server = socket.socket()
        server.bind(("127.0.0.1", 0))
        server.listen(1)

        def answer_once():
            conn, _ = server.accept()
            with conn:
                read_head(conn)
                conn.sendall(answer)

        threading.Thread(target=answer_once, daemon=True).start()
        try:
            panel = probe.Panel("127.0.0.1", server.getsockname()[1])
            self.assertEqual(probe.read_status(panel, ("heap", "name")),
                             {"heap": 30000, "name": "Київ"})
        finally:
            server.close()


if __name__ == "__main__":
    unittest.main()
