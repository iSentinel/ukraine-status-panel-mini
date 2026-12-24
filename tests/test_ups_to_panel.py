"""Host tests of tools/ups_to_panel.py: a made-up UPS and a made-up panel."""
import json
import subprocess
import sys
import threading
import unittest
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import ups_to_panel as tool

UPSC = """battery.charge: 92
battery.runtime: 6120
driver.name: usbhid-ups
ups.load: 28
ups.status: OL CHRG
"""


class Panel(BaseHTTPRequestHandler):
    """Keeps the last request and answers with the code of the test."""

    code = 200
    seen = None

    def do_POST(self):
        """Take one text for the Home server screen."""
        body = self.rfile.read(int(self.headers["Content-Length"]))
        Panel.seen = (self.path, body)
        self.send_response(Panel.code)
        self.end_headers()
        self.wfile.write(b'{"ok":true}')

    def log_message(self, *args):
        """No lines about requests in the test output."""


def values(**changes):
    """The values of UPSC, with some of them changed."""
    return dict(tool.parse_upsc(UPSC), **changes)


class ScreenTests(unittest.TestCase):
    def shown(self, data):
        """The three values of the screen for the upsc values `data`."""
        return [item["v"] for item in tool.screen(data, "UPS", "en")["items"]]

    def test_usual_values(self):
        data = tool.screen(values(), "UPS", "en")
        self.assertEqual(data["layout"], "battery")
        self.assertEqual(data["status"], "On mains")
        self.assertEqual(self.shown(values()), [92, 28, "1:42"])

    def test_not_reported_is_not_zero(self):
        self.assertEqual(self.shown({}), [None, None, None])
        self.assertEqual(tool.screen({}, "UPS", "en")["status"], "")

    def test_wrong_numbers_are_not_known(self):
        for wrong in ("nan", "inf", "-1", "101", "full", ""):
            self.assertIsNone(self.shown(values(**{"battery.charge": wrong}))[0], wrong)
        self.assertIsNone(self.shown(values(**{"battery.runtime": "inf"}))[2])

    def test_on_battery(self):
        for flags in ("OB", "OB DISCHRG LB"):
            data = tool.screen(values(**{"ups.status": flags}), "UPS", "uk")
            self.assertEqual(data["status"], "Від батареї")

    def test_words_fit_the_panel(self):
        """The limits of src/MiniWidget.h: names 24 bytes, units 12, status 32."""
        for lang, words in tool.WORDS.items():
            for word, limit in zip(words, (24, 24, 24, 32, 32, 12)):
                self.assertLessEqual(len(word.encode()), limit, (lang, word))
            self.assertLess(len(tool.encode(tool.screen(values(), "x" * 32, lang))), 400)

    def test_too_long_text_is_refused(self):
        with self.assertRaises(ValueError):
            tool.encode(tool.screen(values(), "x" * 500, "en"))


class SendTests(unittest.TestCase):
    def setUp(self):
        self.server = HTTPServer(("127.0.0.1", 0), Panel)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.address = f"http://127.0.0.1:{self.server.server_port}/"
        Panel.code, Panel.seen = 200, None

    def tearDown(self):
        self.server.shutdown()
        self.server.server_close()

    def run_tool(self, **upsc):
        """Run the script with a made-up upsc; returns its exit code."""
        with mock.patch.object(tool.subprocess, "run", **upsc):
            return tool.main(["--ups", "ups@localhost", "--panel", self.address])

    def test_values_reach_the_panel(self):
        self.assertEqual(self.run_tool(return_value=mock.Mock(stdout=UPSC)), 0)
        path, body = Panel.seen
        self.assertEqual(path, "/api/widgets")
        self.assertEqual(json.loads(body)["items"][0]["v"], 92)

    def test_refused_by_the_panel(self):
        Panel.code = 409
        self.assertEqual(self.run_tool(return_value=mock.Mock(stdout=UPSC)), 1)

    def test_silent_ups_sends_nothing(self):
        for error in (subprocess.TimeoutExpired("upsc", 10), FileNotFoundError("upsc"),
                      subprocess.CalledProcessError(1, "upsc")):
            self.assertEqual(self.run_tool(side_effect=error), 1)
        self.assertIsNone(Panel.seen)


if __name__ == "__main__":
    unittest.main()
