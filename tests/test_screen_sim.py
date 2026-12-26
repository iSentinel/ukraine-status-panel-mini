#!/usr/bin/env python3
"""Checks the screen simulator (tools/screen_sim.py, tools/mock_panel.py).

The simulator runs the screen program of the picture test as one panel
that keeps working. These tests check that:
- every scene starts with the reference picture of its case;
- time, an alert, settings, messages and the date change the screen as on
  the panel, and the same commands give the same picture;
- a wrong command is refused and the panel goes on;
- the web server passes the requests of the settings page to the screen,
  and has no simulator without --screen.

Run: python3 tests/test_screen_sim.py --help
Needs: g++, loguru and ArduinoJson.h 7.4.3, its folder in the ARDUINOJSON
environment variable (tools/run_host_tests.py gives it that way).
"""
import json
import socket
import sys
import threading
import unittest
import urllib.error
import urllib.request
from http.server import ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlencode

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import mock_panel  # noqa: E402
import screen_sim  # noqa: E402
import test_screens  # noqa: E402  (its folder is added by screen_sim)

NEW_YEAR = 1798754400   # 1 January 2027, 00:00 in Kyiv


def setUpModule():
    """Build and start the one simulator that all tests use."""
    global sim
    sim = screen_sim.start()
    if sim is None:
        raise RuntimeError("the simulator does not start")


def tearDownModule():
    """Stop the simulator."""
    sim.close()


def reference(name):
    """The reference picture of case `name`, as PNG bytes."""
    name = test_screens.SAME_AS.get(name, name)
    path = test_screens.REFERENCES / f"{name}.png"
    return test_screens.png_file(test_screens.read_png(path))


def run(*lines):
    """Carry out commands and return the picture after them."""
    for line in lines:
        sim.command(line)
    return sim.png()


def shown_page():
    """The name of the screen shown now."""
    return sim.command("state")["page"]


class SceneTest(unittest.TestCase):
    """The panel itself, without the web server."""

    def test_every_scene_starts_as_its_reference(self):
        scenes = sim.command("scenes")
        self.assertGreater(len(scenes), 100)
        for name in scenes:
            with self.subTest(name):
                self.assertEqual(run(f"scene {name}"), reference(name))

    def test_time_moves_only_when_told(self):
        before = run("scene clock-uk")
        self.assertEqual(sim.png(), before)
        self.assertNotEqual(run("run 1000"), before)

    def test_same_commands_give_the_same_picture(self):
        steps = ("scene power-list-ru", "run 45000", "alert active 1",
                 "run 1500", "alert clear", "run 60000", "run 60000")
        self.assertEqual(run(*steps), run(*steps))

    def test_alert_takes_the_screen_and_leaves_it(self):
        run("scene weather-uk-forecast", "alert active 4", "run 100")
        self.assertEqual(shown_page(), "alert")
        run("alert clear", "run 100")
        self.assertEqual(shown_page(), "weather")

    def test_yellow_level_is_only_for_regions(self):
        run("scene alert-region-yellow-en", "alert clear", "run 100")
        self.assertEqual(shown_page(), "time")
        run("alert warning", "run 100")
        self.assertEqual(shown_page(), "alert")
        self.assertEqual(sim.command("state")["alert"], "warning")
        run("scene clock-uk", "alert warning", "run 100")
        self.assertEqual(shown_page(), "time")

    def test_settings_change_the_screen(self):
        before = run("scene clock-uk")
        after = run('settings {"clock": {"lang": "en"}}', "run 100")
        self.assertNotEqual(after, before)
        self.assertEqual(sim.command("config")["clock"]["lang"], "en")

    def test_services_answer_again_after_a_change_of_the_date(self):
        run("scene weather-uk-forecast")
        start = sim.command("state")["time"]
        self.assertNotEqual(run(f"time {start + 86400}", "run 100"),
                            reference("weather-uk-forecast"))
        self.assertEqual(run(f"time {start}", "run 100"),
                         reference("weather-uk-forecast"))

    def test_plan_of_the_new_day_comes_after_midnight(self):
        midnight = NEW_YEAR + 2 * 86400
        over_midnight = run("scene power-bands-uk", f"time {midnight - 30}",
                            "run 60000")
        set_after = run("scene power-bands-uk", f"time {midnight + 30}",
                        "run 100")
        self.assertEqual(over_midnight, set_after)

    def test_old_data_and_no_wifi_change_the_screen(self):
        fresh = run("scene power-bands-uk")
        old = run("data old", "run 100")
        self.assertNotEqual(old, fresh)
        self.assertNotEqual(run("data fresh", "wifi off", "run 100"), fresh)
        self.assertEqual(run("wifi on", "run 100"), fresh)

    def test_wrong_commands_are_refused(self):
        before = run("scene clock-uk")
        for line in ("", "jump", "scene none", "run 0", "run 60001", "run 1x",
                     "alert red", "alert active 64", "wifi", "data new",
                     "time 5", "page alert", "test 2", "notice 10 ",
                     "notice 10 " + "x" * 97, "settings [1]", "settings {",
                     "widgets {}", "state\nstate"):
            with self.subTest(line):
                self.assertRaises(screen_sim.CommandError, sim.command, line)
        self.assertEqual(sim.png(), before)

    def test_unknown_scene_changes_nothing(self):
        start = ("scene weather-uk-forecast", "alert active 4", "run 1500")
        expected = run(*start, "run 1000")
        before = run(*start)
        state, config = sim.command("state"), sim.command("config")
        self.assertRaises(screen_sim.CommandError, sim.command, "scene none")
        self.assertEqual(sim.command("state"), state)
        self.assertEqual(sim.command("config"), config)
        self.assertEqual(sim.png(), before)
        self.assertEqual(run("run 1000"), expected)   # and it goes on as before


class ServerTest(unittest.TestCase):
    """The simulator behind the web server of tools/mock_panel.py."""

    def setUp(self):
        mock_panel.Panel.sim = sim
        self.server = ThreadingHTTPServer(("127.0.0.1", 0), mock_panel.Panel)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.address = f"http://127.0.0.1:{self.server.server_port}"
        sim.command("scene clock-uk")

    def tearDown(self):
        self.server.shutdown()
        self.server.server_close()
        mock_panel.Panel.sim = None

    def ask(self, path, data=None):
        """The answer of one request: its bytes, or the HTTP error code."""
        body = data.encode() if data is not None else None
        try:
            with urllib.request.urlopen(self.address + path, body) as answer:
                return answer.read()
        except urllib.error.HTTPError as error:
            with error:
                return error.code

    def test_pages_and_picture(self):
        self.assertIn(b"/sim/command", self.ask("/sim"))
        self.assertEqual(self.ask("/sim/screen.png"), reference("clock-uk"))

    def test_saved_settings_reach_the_screen(self):
        self.ask("/api/config", json.dumps({"clock": {"miniScreens": 2}}, indent=1))
        self.ask("/sim/command", "run 100")
        self.assertEqual(shown_page(), "weather")
        config = json.loads(self.ask("/api/config"))
        self.assertEqual(config["clock"]["miniScreens"], 2)
        self.assertEqual(self.ask("/api/config", "{"), 400)

    def test_too_long_requests_are_refused(self):
        limit = mock_panel.MAX_BODY_BYTES
        before = sim.png()
        for path in ("/sim/command", "/api/config", "/api/notify"):
            with self.subTest(path):
                self.assertEqual(self.ask(path, "x" * (limit + 1)), 413)
        # Of the longest one allowed the simulator itself says what is wrong.
        self.assertEqual(self.ask("/sim/command", "x" * limit), 400)
        self.assertEqual(sim.png(), before)

    def test_length_is_checked_before_reading(self):
        for length in ("-1", "none", "99999999999"):
            with self.subTest(length):
                self.assertIn(b" 413 ", self.ask_with_length(length))

    def ask_with_length(self, length):
        """The status line of a command that claims to be `length` long."""
        address = ("127.0.0.1", self.server.server_port)
        with socket.create_connection(address, timeout=5) as connection:
            connection.sendall(b"POST /sim/command HTTP/1.0\r\nContent-Length: "
                               + length.encode() + b"\r\n\r\nstate")
            connection.shutdown(socket.SHUT_WR)
            return connection.makefile("rb").readline()

    def test_test_alert_and_message(self):
        before = sim.png()
        self.ask("/api/screen", "test=alert&sec=10")
        self.ask("/sim/command", "run 100")
        self.assertEqual(shown_page(), "alert")
        self.ask("/sim/command", "run 11000")
        self.assertEqual(shown_page(), "time")
        self.ask("/api/notify", urlencode({"text": "Прання завершено"}))
        self.ask("/sim/command", "run 100")
        self.assertNotEqual(sim.png(), before)
        self.assertEqual(self.ask("/api/screen", "page=none"), 400)

    def test_status_follows_the_screen(self):
        self.ask("/sim/command", "alert active")
        status = json.loads(self.ask("/api/status"))
        self.assertEqual(status["miniAlert"], "active")
        self.assertEqual(status["time"], "14:26:01")

    def test_no_simulator_without_the_option(self):
        mock_panel.Panel.sim = None
        self.assertEqual(self.ask("/sim"), 404)
        self.assertEqual(self.ask("/sim/command", "state"), 404)
        self.assertIn(b"miniScreens", self.ask("/api/config"))


if __name__ == "__main__":
    unittest.main()
