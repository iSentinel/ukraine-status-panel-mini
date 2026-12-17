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
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import probe_body_limits as probe  # noqa: E402

probe.logger.remove()   # the checks need no log lines

LIMITS = {"/api/screen": 128, "/api/notify": 512, "/api/config": 8192}
STATUS = b'{"heap":30000,"maxblk":20000,"lowHeap":9000,"contstk":1200}'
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


def verdict(lines, gate):
    """The status code the stand-in panel answers with.

    As on the panel: a GET has no body to check; a POST passes the
    receive limit of its address first (when `gate`), then reaches its
    page. /api/screen with page=time works; every other body is refused by
    its page (400).
    """
    method, path = lines[0].split()[:2]
    if method == "GET":
        return 200
    headers = dict(line.split(": ", 1) for line in lines[1:])
    if gate:
        if "Transfer-Encoding" in headers:
            return 501
        length = int(headers.get("Content-Length", "0"))
        if length < 0:
            return 400
        if length > LIMITS.get(path, 0):
            return 413
    return 200 if path == "/api/screen" and headers.get("Content-Length") == "9" else 400


ANSWERS = {"/api/notify": b'{"error":"text: 1 to 96 bytes, no line breaks"}',
           "/api/screen": b'{"error":"unknown page"}',
           "/api/config": b'{"ok":false,"error":"bad json (InvalidInput)"}'}


def serve(server, gate, status=STATUS):
    """Answers requests until the socket is closed."""
    while True:
        try:
            conn, _ = server.accept()
        except OSError:
            return
        with conn:
            lines = read_head(conn)
            code = verdict(lines, gate)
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

    def run_probe(self, gate, status=STATUS):
        """Runs the probe; returns its exit code."""
        server = socket.socket()
        server.bind(("127.0.0.1", 0))
        server.listen(8)
        thread = threading.Thread(target=serve, args=(server, gate, status),
                                  daemon=True)
        thread.start()
        argv = ["probe", "--host", "127.0.0.1", "--port", str(server.getsockname()[1])]
        try:
            with patch.object(sys, "argv", argv), patch.object(probe.time, "sleep"):
                return probe.main()
        finally:
            server.close()

    def test_panel_with_limits_passes(self):
        self.assertEqual(self.run_probe(gate=True), 0)

    def test_panel_without_limits_fails(self):
        self.assertEqual(self.run_probe(gate=False), 2)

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

    def test_answer_helpers(self):
        self.assertEqual(probe.status_of(b"HTTP/1.1 413 X\r\n\r\n"), 413)
        self.assertEqual(probe.status_of(b""), 0)
        self.assertEqual(probe.unchunk(b"3\r\nabc\r\n2\r\nde\r\n0\r\n\r\n"), b"abcde")
        for length in (1, 511, 512, 513, 8193):
            self.assertEqual(len(probe.sized("/api/notify", length)), length)
            self.assertEqual(len(probe.sized("/api/config", length)), length)


if __name__ == "__main__":
    unittest.main()
