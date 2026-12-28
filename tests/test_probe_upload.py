#!/usr/bin/env python3
"""Checks of tools/probe_upload.py (no panel needed).

A small stand-in panel answers on a local port. It refuses a cut firmware
file with 422 as the real one does, or closes chosen uploads without an
answer. This tests the script only; how a real panel behaves is found out
by running the script on a panel.
"""
import contextlib
import io
import json
import socket
import struct
import sys
import tempfile
import threading
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import probe_upload as probe  # noqa: E402

probe.logger.remove()   # the checks need no log lines


class StandIn:
    """A panel that closes the uploads with the numbers in `broken`."""

    def __init__(self, broken=(), restarts=False):
        self.broken = set(broken)
        self.restarts = restarts
        self.uploads = []        # the bodies that arrived whole
        self.count = 0
        self.ends = []
        self.server = socket.create_server(("127.0.0.1", 0))
        self.port = self.server.getsockname()[1]
        threading.Thread(target=self.serve, daemon=True).start()

    def serve(self):
        """Answers one connection after the other, as the Ultra does."""
        while True:
            try:
                conn, peer = self.server.accept()
            except OSError:
                return
            with conn:
                self.answer(conn, peer[1])

    def answer(self, conn, port):
        """Answers one request, or resets its connection."""
        file = conn.makefile("rb")
        method = file.readline().split()[0]
        length = 0
        while True:
            line = file.readline().strip().lower()
            if not line:
                break
            if line.startswith(b"content-length:"):
                length = int(line.split(b":")[1])
        if method == b"GET":
            self.reply(conn, 200, json.dumps(self.status()).encode())
            return
        self.count += 1
        if self.count in self.broken:
            self.ends.insert(0, {"port": port, "why": 5, "bytes": 1024})
            # Closing with this option resets the connection.
            conn.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
            file.close()
            return
        self.uploads.append(file.read(length))
        self.reply(conn, 422, b"Update rejected.")

    def status(self):
        """The status; the uptime falls when the panel "restarts"."""
        uptime = 5 if self.restarts and self.count else 100 + self.count
        return {"build": "abc1234", "uptime": uptime, "heap": 30000,
                "connEnds": self.ends[:4]}

    @staticmethod
    def reply(conn, code, body):
        """Sends one answer."""
        conn.sendall(b"HTTP/1.1 %d X\r\nContent-Length: %d\r\n\r\n%s"
                     % (code, len(body), body))


def reading(at, uptime):
    """A status read at second `at` of a panel that is up for `uptime` s."""
    return {"build": "abc1234", "uptime": uptime, "askedAt": at, "answeredAt": at + 0.1}


class ProbeUploadTest(unittest.TestCase):
    """The script against the stand-in panel."""

    def run_probe(self, panel, *extra, size=100 * 1024):
        """Runs the script; returns its exit code and the logged tries."""
        with tempfile.TemporaryDirectory() as folder:
            image = Path(folder) / "firmware.bin"
            image.write_bytes(bytes(range(256)) * (size // 256))
            log = Path(folder) / "tries.jsonl"
            argv = ["probe", "--host", "127.0.0.1", "--port", str(panel.port),
                    "--image", str(image), "--log", str(log), "--pause", "0",
                    "--tries", "4", *extra]
            try:
                with patch.object(sys, "argv", argv):
                    code = probe.main()
            finally:
                panel.server.close()
            lines = log.read_text().splitlines() if log.exists() else []
            return code, [json.loads(line) for line in lines]

    def test_every_try_is_answered(self):
        panel = StandIn()
        code, tries = self.run_probe(panel)
        self.assertEqual(code, 0)
        self.assertEqual([t["status"] for t in tries], [422] * 4)

    def test_only_the_start_of_the_file_is_sent(self):
        panel = StandIn()
        self.run_probe(panel, "--kilobytes", "10")
        for body in panel.uploads:
            file = body.split(b"\r\n\r\n", 1)[1].rsplit(b"\r\n--", 1)[0]
            self.assertEqual(file, bytes(range(256)) * 40)

    def test_a_whole_file_is_never_sent(self):
        """A part as long as the file could be installed: exit 1."""
        for kilobytes in ("8", "9", "0"):
            panel = StandIn()
            code, _ = self.run_probe(panel, "--kilobytes", kilobytes, size=8 * 1024)
            self.assertEqual((code, panel.count), (1, 0))

    def test_broken_try_is_matched_with_the_note(self):
        code, tries = self.run_probe(StandIn(broken=(2,)))
        self.assertEqual(code, 2)
        self.assertEqual([t["status"] for t in tries], [422, 0, 422, 422])
        self.assertEqual(tries[1]["panel"]["port"], tries[1]["port"])
        self.assertEqual(probe.reason_of(tries[1]), "gone in the middle of the file")
        self.assertIsNone(tries[2]["panel"])

    def test_hold_waits_before_the_first_byte(self):
        code, tries = self.run_probe(StandIn(), "--hold", "0.2")
        self.assertEqual(code, 0)
        self.assertTrue(all(t["seconds"] >= 0.2 for t in tries))

    def test_restart_fails(self):
        code, _ = self.run_probe(StandIn(restarts=True))
        self.assertEqual(code, 2)

    def test_readers_do_not_disturb_the_result(self):
        code, _ = self.run_probe(StandIn(), "--readers", "2", "--reader-seconds", "0.01")
        self.assertEqual(code, 0)

    def test_no_tries_are_no_result(self):
        """Zero or fewer tries are refused before anything is sent."""
        for tries in ("0", "-3"):
            panel = StandIn()
            with self.assertRaises(SystemExit) as stopped, \
                    contextlib.redirect_stderr(io.StringIO()):
                self.run_probe(panel, "--tries", tries)
            self.assertNotEqual(stopped.exception.code, 0)
            self.assertEqual(panel.count, 0)
        steady = reading(100, 50)
        self.assertFalse(probe.report([], steady, steady))

    def test_restart_is_found_after_the_uptime_caught_up(self):
        """The last uptime is above the first one, yet the panel restarted."""
        first, last = reading(100, 50), reading(400, 200)
        self.assertIn("restarted", probe.restart_check([first, last]))
        # The same with only the readings of a try showing it.
        good = {"status": 422, "before": reading(110, 60), "after": reading(170, 5)}
        self.assertFalse(probe.report([good], first, reading(400, 235)))

    def test_steady_panel_did_not_restart(self):
        """Slow answers and a missed reading do not look like a restart."""
        slow = dict(reading(120, 78), answeredAt=130)
        self.assertIsNone(probe.restart_check([reading(100, 50), slow, reading(400, 350)]))
        good = {"status": 422, "before": None, "after": slow}
        self.assertTrue(probe.report([good], reading(100, 50), reading(400, 350)))

    def test_missing_evidence_is_not_a_pass(self):
        """Without a build or an uptime nothing is proven."""
        for name in ("build", "uptime"):
            blind = dict(reading(200, 150), **{name: None})
            self.assertIn("not known", probe.restart_check([reading(100, 50), blind]))

    def test_another_build_is_found(self):
        other = dict(reading(200, 150), build="def5678")
        self.assertIn("build changed", probe.restart_check([reading(100, 50), other]))

    def test_reasons_match_the_firmware(self):
        """Every number of src/ConnectionEnds.h has its words here."""
        text = (ROOT / "src/ConnectionEnds.h").read_text(encoding="utf-8")
        body = text.split("enum class Why", 1)[1].split("};", 1)[0]
        numbers = {int(part.split(",")[0]) for part in body.split(" = ")[1:]}
        self.assertEqual(numbers - {0}, set(probe.REASONS))


if __name__ == "__main__":
    unittest.main()
