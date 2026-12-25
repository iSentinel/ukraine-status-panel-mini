#!/usr/bin/env python3
"""Checks of tools/panels.py with made-up panels on this computer.

Each made-up panel is a small web server that answers like the firmware
does (/api/status and /api/export, with a Digest login when it has a
password). No real panel is needed or asked.
"""
import contextlib
import copy
import hashlib
import io
import json
import os
import re
import sys
import threading
import unittest
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import panel_settings  # noqa: E402
import panels  # noqa: E402
from loguru import logger  # noqa: E402
from mock_panel import DEFAULT_CONFIG, make_status  # noqa: E402


def md5(text):
    """MD5 as the Digest login writes it."""
    return hashlib.md5(text.encode()).hexdigest()


class FakePanel(BaseHTTPRequestHandler):
    """Answers for the made-up panel kept in `self.server`."""

    def log_message(self, fmt, *args):
        """Keep the test output clean."""

    def logged_in(self):
        """True without a password or with a right Digest login."""
        password = self.server.password
        if not password:
            return True
        sent = dict(re.findall(r'(\w+)="?([^",]+)"?',
                               self.headers.get("Authorization", "")))
        if "response" not in sent:
            return False
        secret = md5(f"admin:panel:{password}")
        request = md5(f"GET:{self.path}")
        middle = ":".join(sent[k] for k in ("nonce", "nc", "cnonce", "qop"))
        return sent["response"] == md5(f"{secret}:{middle}:{request}")

    def do_GET(self):
        """Note the request and answer it."""
        self.server.asked.append(self.path)
        code, body = self.server.code, b""
        if not self.logged_in():
            code = 401
        elif self.path in self.server.answers:
            body = self.server.answers[self.path]
        self.send_response(code)
        if code == 401:
            self.send_header("WWW-Authenticate",
                             'Digest realm="panel", qop="auth", nonce="n1"')
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


class PanelsTest(unittest.TestCase):
    """The commands, run against made-up panels."""

    def setUp(self):
        """A folder for the file, no password, warnings kept as text."""
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.file = Path(folder.name) / "panels.json"
        self.log = io.StringIO()
        handler = logger.add(self.log, format="{message}")
        self.addCleanup(logger.remove, handler)
        clean = patch.dict(os.environ)
        clean.start()
        self.addCleanup(clean.stop)
        os.environ.pop(panels.PASSWORD_VARIABLE, None)

    def panel(self, status=None, config=None, password="", code=200):
        """Start a made-up panel; returns its server."""
        server = ThreadingHTTPServer(("127.0.0.1", 0), FakePanel)
        full = dict(make_status(0, False), uptime=3900, version="0.6.1",
                    build="a" * 40, hostname="usp-ultra-000001", miniUpdate="",
                    miniUpdateError="")
        full.update(status or {})
        server.answers = {
            "/api/status": json.dumps(full).encode(),
            "/api/export": json.dumps(config or DEFAULT_CONFIG).encode(),
        }
        server.password, server.code, server.asked = password, code, []
        threading.Thread(target=server.serve_forever, args=(0.01,),
                         daemon=True).start()
        self.addCleanup(server.server_close)
        self.addCleanup(server.shutdown)
        return server

    def write(self, **servers):
        """Write the file with the panels, by name."""
        rows = [{"name": name, "host": f"127.0.0.1:{one.server_port}"}
                for name, one in servers.items()]
        self.file.write_text(json.dumps({"panels": rows}))

    def run_tool(self, *command):
        """Run the script; returns (exit code, printed text)."""
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            code = panels.main(["--file", str(self.file), *command])
        return code, out.getvalue()

    def test_list(self):
        """Versions, models and a newer version are shown for each panel."""
        kitchen = self.panel()
        office = self.panel({"variant": "pro-touch", "version": "0.6.0",
                             "hostname": "usp-pro-000002",
                             "miniUpdate": "0.6.1"})
        self.write(Kitchen=kitchen, Office=office)
        code, text = self.run_tool("list")
        lines = text.splitlines()
        self.assertEqual((code, len(lines)), (0, 3))
        self.assertRegex(lines[1], r"^Kitchen .* esp8266 +0\.6\.1 +a{12} "
                                   r".*1 h 05 min +no$")
        self.assertRegex(lines[2], r"^Office .* pro-touch +0\.6\.0 .*0\.6\.1$")
        self.assertIn("different firmware versions", self.log.getvalue())
        self.assertNotIn("network name", self.log.getvalue())
        # One read-only request for each panel, nothing else.
        self.assertEqual(kitchen.asked, ["/api/status"])

    def test_same_network_name(self):
        """Two panels with one network name are reported."""
        self.write(A=self.panel(), B=self.panel())
        self.run_tool("list")
        self.assertIn("'usp-ultra-000001' is used more than once",
                      self.log.getvalue())
        self.assertNotIn("different firmware", self.log.getvalue())

    def test_silent_panel(self):
        """A panel that is off does not hide the others."""
        off = self.panel()
        self.write(Off=off, On=self.panel())
        off.shutdown()
        off.server_close()
        code, text = self.run_tool("list")
        self.assertEqual(code, 2)
        self.assertRegex(text, r"Off .* no answer\n")
        self.assertRegex(text, r"On .* esp8266 ")
        self.assertEqual(self.run_tool("compare")[0], 2)

    def test_wrong_answers(self):
        """Another device, broken JSON, a refusal and a huge answer."""
        other, broken, huge = self.panel(), self.panel(), self.panel()
        other.answers["/api/status"] = b'{"fw":"other"}'
        broken.answers["/api/status"] = b"<html>"
        huge.answers["/api/status"] = b" " * (panels.MAX_REPLY + 1)
        self.write(Other=other, Broken=broken, Huge=huge,
                   Refused=self.panel(code=403), Moved=self.panel(code=302))
        code, text = self.run_tool("list")
        self.assertEqual((code, text.count("no answer")), (2, 5))
        for reason in ("Other: this is not a panel", "Broken: the answer",
                       "Huge: reply exceeds size", "Refused: the panel ref",
                       "Moved: the panel answered HTTP 302"):
            self.assertIn(reason, self.log.getvalue())

    def test_malformed_status(self):
        """A wrong type in one status does not hide the other panels."""
        for change in ({"uptime": "invalid"}, {"uptime": None},
                       {"uptime": -1}, {"uptime": 1.5}, {"version": ["x"]},
                       {"version": None}, {"build": {}}, {"hostname": 5},
                       {"variant": 1}, {"miniUpdate": []},
                       {"miniUpdateError": {}}):
            with self.subTest(change):
                self.write(Bad=self.panel(change), Good=self.panel())
                code, text = self.run_tool("list")
                self.assertEqual(code, 2)
                self.assertRegex(text, r"Bad .* no answer\n")
                self.assertRegex(text, r"Good .* esp8266 +0\.6\.1 ")
                key = next(iter(change))
                self.assertIn(f'Bad: wrong value of "{key}"',
                              self.log.getvalue())

    def test_malformed_settings(self):
        """A wrong settings copy does not stop the comparison of others."""
        for change in ({"mqtt": "x"}, {"mqtt": None}, {"mqtt": [1]},
                       {"mqtt": {"enabled": True, "topic": ["a"]}},
                       {"mqtt": {"enabled": True, "topic": "a", "host": {}}},
                       {"mqtt": {"port": "1883"}}, {"clock": [1]}):
            with self.subTest(change):
                bad = self.panel(config={**DEFAULT_CONFIG, **change})
                self.write(Bad=bad, A=self.panel(), B=self.panel())
                self.assertEqual(self.run_tool("compare"), (
                    2, "Compared: A, B. Different settings: 0\n"))

    def test_too_deep(self):
        """Settings nested without end are refused as unreadable."""
        bad = self.panel()
        bad.answers["/api/export"] = (b'{"clock":' + b'{"a":' * 5000 + b"1"
                                      + b"}" * 5001)
        self.write(Bad=bad, A=self.panel(), B=self.panel())
        self.assertEqual(self.run_tool("compare")[0], 2)
        self.assertIn("Bad: the answer cannot be read", self.log.getvalue())

    def test_odd_values(self):
        """Odd values and control characters are shown, never a crash."""
        config = copy.deepcopy(DEFAULT_CONFIG)
        config["clock"]["miniScreenOrder"] = [[1], "x"]
        config["clock"]["lang"] = "\ud800\x1b[2J\u202e"
        config["new\x1bkey"] = 1
        self.write(A=self.panel(config=config), B=self.panel())
        code, text = self.run_tool("compare")
        self.assertEqual(code, 0)
        self.assertIn('[[1], "x"]', text)
        text.encode()  # fails for a letter that cannot be printed
        self.assertNotRegex(text, "[\x1b\u202e]")

    def test_compare(self):
        """Only settings that differ are shown, with plain names."""
        second = copy.deepcopy(DEFAULT_CONFIG)
        second["brightness"] = 80
        second["clock"].update(miniScreens=3, lang="ru")
        del second["clock"]["miniFuel"]
        one, two = self.panel(), self.panel(config=second)
        self.write(Kitchen=one, Office=two, Third=self.panel())
        code, text = self.run_tool("compare", "kitchen", "Office")
        self.assertEqual(code, 0)
        self.assertIn("Different settings: 4", text)
        self.assertIn("Screens switched on (clock.miniScreens)\n"
                      "  Kitchen  time, weather, power, voltage\n"
                      "  Office   time, weather\n", text)
        self.assertIn(f"Office   {panel_settings.MISSING}", text)
        common, own = text.split("== Settings of the device itself")
        self.assertIn("Brightness, %", own)
        self.assertNotIn("Brightness, %", common)
        self.assertNotIn("Third", text)
        # The ordinary copy without passwords, asked for once.
        self.assertEqual(one.asked, ["/api/export"])

    def test_compare_equal(self):
        """Equal panels have nothing to show."""
        self.write(A=self.panel(), B=self.panel())
        code, text = self.run_tool("compare")
        self.assertEqual((code, text),
                         (0, "Compared: A, B. Different settings: 0\n"))

    def test_shared_topic(self):
        """One MQTT topic typed on two panels is reported."""
        config = copy.deepcopy(DEFAULT_CONFIG)
        config["mqtt"] = {"enabled": True, "host": "h", "topic": "home/cube"}
        self.write(A=self.panel(config=config), B=self.panel(config=config))
        self.run_tool("compare")
        self.assertIn("'home/cube' is used by more", self.log.getvalue())
        for change in ({"topic": ""}, {"enabled": False}, {"host": "other"},
                       {"port": 1884}):
            other = {"mqtt": {**config["mqtt"], **change}}
            self.assertEqual(panel_settings.shared_topics([config, other]), [])

    def test_password(self):
        """The password comes from the environment or from the keyboard."""
        self.write(Locked=self.panel(password="right"))
        with patch.object(sys, "stdin", io.StringIO()):
            self.assertEqual(self.run_tool("list")[0], 2)
        self.assertIn("password is missing or wrong", self.log.getvalue())
        os.environ[panels.PASSWORD_VARIABLE] = "right"
        self.assertEqual(self.run_tool("list")[0], 0)
        os.environ[panels.PASSWORD_VARIABLE] = "wrong"
        with patch.object(sys, "stdin") as keyboard, \
                patch("getpass.getpass", return_value="right") as ask:
            keyboard.isatty.return_value = True
            self.assertEqual(self.run_tool("list")[0], 0)
        ask.assert_called_once()

    def test_bad_file(self):
        """A wrong file is explained and no panel is asked."""
        good = {"name": "A", "host": "192.0.2.1"}
        for rows, reason in (
            ([], "must be a list"),
            ([{"name": "A"}], "must be texts"),
            ([dict(good, host="http://192.0.2.1/")], "only an address"),
            ([dict(good, password="x")], "unknown"),
            ([good, dict(good, name="a")], "same name"),
            ([good] * (panels.MAX_PANELS + 1), "more than"),
        ):
            self.file.write_text(json.dumps({"panels": rows}))
            self.assertEqual(self.run_tool("list")[0], 1)
            self.assertIn(reason, self.log.getvalue())
        self.file.write_text(json.dumps({"panels": [good]}))
        self.assertEqual(self.run_tool("compare", "B")[0], 1)
        self.assertEqual(self.run_tool("compare")[0], 1)
        self.file.unlink()
        self.assertEqual(self.run_tool("list")[0], 1)


class NamesTest(unittest.TestCase):
    """The names in panel_settings.py fit the firmware."""

    def test_settings_exist(self):
        """Every named setting is still written by the firmware."""
        source = "".join((ROOT / "src" / name).read_text(encoding="utf-8")
                         for name in ("Settings.cpp", "MiniMqttSettings.h"))
        for key in panel_settings.NAMES:
            for part in key.split("."):
                self.assertIn(f'"{part}"', source, key)

    def test_screens(self):
        """Screen numbers and names are those of the firmware."""
        source = (ROOT / "src/MiniRotation.h").read_text(encoding="utf-8")
        listing = source[source.index("enum class Page"):]
        listing = listing[:listing.index("};")]
        numbers = dict(re.findall(r"(\w+)=(\d+)", listing))
        self.assertIn("kAlertPageMask=128;", source)
        numbers["Alert"] = 7  # its own bit (128), not its number
        del numbers["Timer"]  # it runs on its own, no setting names it
        names = dict(re.findall(r'case Page::(\w+):return "(\w+)"', source))
        names["Time"] = "time"  # the default of pageName()
        self.assertEqual(panel_settings.SCREENS,
                         {int(n): names[page] for page, n in numbers.items()})


if __name__ == "__main__":
    unittest.main()
