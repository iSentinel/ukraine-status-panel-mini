#!/usr/bin/env python3
"""Show the panel's settings page on a computer, without a panel.

The script starts a small web server that sends the real page
(src/webui.html) and answers the page's requests with made-up data. Use it
to try a change of the page in a browser before the firmware is built.
Nothing is sent to a real panel.

Settings that the page saves are kept in memory until the script stops.
"Show now", the test alert and /api/notify only write a line to the log.

With --screen the panel's screen is there too, at /sim: the real screen
code of the firmware, built for this computer (tools/screen_sim.py). Then
saved settings, "Show now", the test alert and messages change that
screen (docs/SCREEN_SIMULATOR.md).

With --link the panel answers badly on purpose: late, in half or not at
all (tools/link_faults.py). The page is told nothing about it. The fault
can be changed while the page is open:

    curl -d "cut 3" http://localhost:8080/mock/link     one answer in 3
    curl -d good http://localhost:8080/mock/link        all is well again

Examples:
    python3 tools/mock_panel.py
    python3 tools/mock_panel.py --screen
    python3 tools/mock_panel.py --port 8090 --alert
    python3 tools/mock_panel.py --link silent
    python3 tools/mock_panel.py --help

Then open http://localhost:8080/ in a browser.

Needs: Python 3.8+, loguru (pip install loguru); with --screen also g++ and
ArduinoJson.h 7.4.3.
"""

import argparse
import calendar
import copy
import json
import struct
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

from loguru import logger

import screen_sim
from gzip_webui import source
from link_faults import MODES, LinkFaults

PAGE = "webui.html"
SIM_PAGE = Path(__file__).with_name("screen_sim.html")
SHAPES = Path(__file__).parents[1] / "src" / "MiniAlertMapShapes.h"
OK = {"ok": True}

# Settings as a new panel sends them (GET /api/config), shortened to what
# the page reads.
DEFAULT_CONFIG = {
    "hostname": "usp-mini",
    "wifi": [{"ssid": "HomeWiFi", "passSet": True}],
    "staSsid": "HomeWiFi",
    "staPassSet": True,
    "apSsid": "USP-mini-Setup",
    "apPassSet": True,
    "mode": "mini",
    "brightness": 50,
    "autoBrightness": False,
    "backlightInverted": True,
    "rotation": 0,
    "clock": {
        "tz": "Europe/Kyiv",
        "tzPosix": "EET-2EEST,M3.5.0/3,M10.5.0/4",
        "lang": "uk",
        "weatherCity": 0,
        "miniScreens": 27,
        "miniScreenOrder": [0, 11, 1, 10, 3, 5, 6, 7, 4, 8, 9],
        "miniRotateSec": 15,
        "miniAlertPriority": True,
        "miniAlertInRotation": False,
        "miniAlerts": True,
        "miniAlertRegion": 31,
        "miniDistrict": {"key": "", "name": ""},
        "miniMap": {"views": 1, "kinds": False, "region": 0, "occupied": False},
        "miniTimeFormat": 2,
        "miniDateFormat": 2,
        "miniAlertDuration": True,
        "miniAlertFrame": False,
        "miniDotsOff": 0,
        "miniBackground": "",
        "miniCurrency": {"source": 0, "list": 3, "crypto": 0},
        "miniFuel": 15,
        "miniForecastDays": 3,
        "miniAirOn": True,
        "miniWeatherLines": 15,
        "miniWeatherMotion": False,
        "miniBetaUpdates": False,
        "miniHistory": True,
        "miniMeds": "1111111 2026-01-01 00:00 ---------- 08:00,20:00 Vitamin D|1 tablet",
        "miniMedsPrivate": False,
        "miniPowerLayout": 0,
        "miniPower": {"operator": "dtek-kem", "group": "1.1"},
        "miniShelly": {"host": "", "type": 0, "phase": 0},
        "miniSvitlobot": {
            "mode": 0,
            "keySet": False,
            "offSec": 120,
            "host": "",
        },
        "clock2": {"tz": "", "tzPosix": "", "label": ""},
        "worldClocks": [],
        "nightEnabled": False,
        "miniCurfewOn": False,
        "miniCurfewStart": "00:00",
        "miniCurfewEnd": "05:00",
        "nightStart": "23:00",
        "nightEnd": "07:00",
        "nightLevel": 5,
        "lat": 50.45,
        "lon": 30.52,
        "sunEnabled": False,
    },
    "display": {},
    "auth": {"passSet": False},
    "mqtt": {"enabled": False, "host": "", "port": 1883, "topic": "", "passSet": False},
    "aida64": {"enabled": False, "host": "", "port": 8080},
    "hub": "",
    "alertRelay": {"enabled": False, "host": "", "port": 8642, "keySet": False},
}


def make_view(minute):
    """Answer of GET /api/view: made-up levels, schedule and weather."""
    return {
        "minute": minute,
        "map": "00100000020000300000600000",
        "mapFresh": True,
        "mapAgeSec": 40,
        "group": "3.1",
        "today": [[0, 480, 1], [480, 720, 2], [720, 1200, 1], [1200, 1440, 2]],
        "tomorrow": [[0, 120, 3], [120, 1440, 1]],
        "fact": "3" * 96 + "2" * 42 + "3" * 20 + "1" * 2,
        "factByPing": False,
        "weather": {
            "place": "Kyiv",
            "fresh": True,
            "temp": -2,
            "feels": -7,
            "humidity": 84,
            "wind": 5,
            "code": 73,
            "days": [["01.01", 0, -6], ["02.01", 3, -1], ["03.01", 2, 0]],
        },
    }


def map_shapes():
    """Answer of GET /api/map: the table of the firmware, as bytes."""
    table = SHAPES.read_text(encoding="utf-8").split("USP_FLASH = {")[1]
    numbers = table.split("};")[0].split(",")
    return bytes(int(number) for number in numbers if number.strip())


def make_status(started, alert, svitlobot_mode=0, fuel_on=False):
    """Answer of GET /api/status: a healthy panel, with an alert if asked.

    `svitlobot_mode` is the "Power report" setting (0: switched off);
    `fuel_on` says that the fuel screen is in the rotation.
    """
    return {
        "fw": "USP Mini",
        "version": "0.6.0-mock",
        "variant": "esp8266",
        "mode": "sta",
        "connected": True,
        "miniWorldClock": True,
        "miniWidgets": True,
        "ip": "192.168.1.57",
        "ssid": "HomeWiFi",
        "rssi": -58,
        "synced": True,
        "time": time.strftime("%H:%M:%S"),
        "uptime": int(time.time() - started),
        "reset": "Software/System restart",
        "miniRestart": "update",
        # The fuel prices do not answer, so they are asked less often.
        "miniFails": {"weather": 1, "fuel": 4},
        "miniPauses": {"fuel": 60},
        "heap": 31000,
        "maxblk": 28000,
        "lowHeap": 6584,
        "lowBlk": 3504,
        "miniSafeMode": False,
        "miniDisplayReady": True,
        "miniAlert": "active" if alert else "clear",
        "miniAlertRegion": 31,
        "miniAlertSource": "Kyiv Digital",
        "miniAlertError": "",
        "miniAlertObservedSec": 754 if alert else 0,
        "miniAlertsToday": 2,
        "miniAlertsTodaySec": 5640,
        "miniAirError": "",
        "miniAirHttp": 200,
        "miniAirIndex": 32,
        "miniAirPm25": 10.9,
        "miniAirAgeSec": 600,
        "miniPowerEnabled": True,
        "miniPowerState": 1,
        "miniPowerEmergency": False,
        "miniPowerError": "",
        "miniPowerWaiting": False,
        "miniPowerBackup": False,
        "miniPowerBackupError": "",
        **svitlobot_status(svitlobot_mode),
        **fuel_status(fuel_on),
    }


def fuel_status(enabled):
    """The fuel prices part of the status, as the firmware sends it.

    With the fuel screen off the firmware says "disabled" and sends no
    prices; otherwise the mock says a file made two hours ago was read.
    """
    if not enabled:
        return {"miniFuelError": "disabled", "miniFuelHttp": 0}
    return {
        "miniFuelError": "",
        "miniFuelHttp": 200,
        "miniFuelTime": int(time.time()) - 7200,
        "miniFuelChains": 5,
    }


def svitlobot_status(mode):
    """The SvitloBot part of the status, as the firmware sends it.

    With the reports switched off (mode 0) the firmware says "off" and
    "disabled"; otherwise the mock says that the last ping was accepted.
    """
    if not mode:
        return {
            "miniSvitlobot": "off",
            "miniMainsMinutes": 0,
            "miniMainsExact": False,
            "miniSvitlobotLast": "",
            "miniSvitlobotHttp": 0,
            "miniSvitlobotError": "disabled",
        }
    return {
        "miniSvitlobot": "power on",
        "miniMainsMinutes": 192,
        "miniMainsExact": True,
        "miniSvitlobotLast": "ping",
        "miniSvitlobotHttp": 200,
        "miniSvitlobotError": "",
    }


def history_record(at, kind, state, detail=0):
    """One record of the event history, 8 bytes (src/MiniEventLog.h)."""
    record = struct.pack("<IBBB", at, kind, state, detail)
    crc = 0xFF
    for byte in record:
        crc ^= byte
        for _ in range(8):
            crc = (crc << 1 ^ 0x07 if crc & 0x80 else crc << 1) & 0xFF
    return record + bytes([crc])


def history_sample(now):
    """A made-up history: two days with power cuts, alerts and lost Wi-Fi."""
    start, change, check, wifi_lost, wifi_back = 1, 2, 3, 5, 6
    calm, dark, alert = 0x15, 0x16, 0x19   # Shelly: on, off, on with an alert
    begin = int(now) - 48 * 3600
    # 17: the power came on (16 and the number in src/RestartWhy.h).
    records = [history_record(begin, start, 0, 17)]
    for hour in range(48):
        state = {4: alert, 9: dark, 10: dark, 11: dark, 18: alert}.get(hour % 24, calm)
        kind = check if state == calm else change
        at = begin + 60 + hour * 3600
        records.append(history_record(at, kind, state))
        if hour % 24 == 20:   # reason 200: the router is not heard any more
            records.append(history_record(at + 600, wifi_lost, state, 200))
            records.append(history_record(at + 684, wifi_back, state))
    return b"".join(records)


def dose_lines(now):
    """The doses of today as GET /api/meds sends them (docs/MEDICINES.md)."""
    today = calendar.timegm(time.localtime(now)[:3] + (0, 0, 0)) // 60
    return [f"{state} {today + hour * 60} Vitamin D|1 tablet\n"
            for state, hour in (("T", 8), ("D", 20))]


def merge(target, update):
    """Copy the keys of `update` into `target`, going into nested objects."""
    for key, value in update.items():
        if isinstance(value, dict) and isinstance(target.get(key), dict):
            merge(target[key], value)
        else:
            target[key] = value


def screen_status(state):
    """The status parts that follow the screen simulator.

    `state` is its answer to the command "state". The page also learns from
    the status which optional screens this build has.
    """
    alert = {"old": "stale-active", "warning": "clear"}
    return {
        "time": state["clock"],
        "miniAlert": alert.get(state["alert"], state["alert"]),
        "miniShelly": "reported",
        "miniDiagScreen": True,
        "miniSportsError": "",
        "miniMapError": "",
        "miniFuelAverage": True,
    }


def screen_command(form):
    """The simulator command of a POST /api/screen request."""
    fields = {key: values[0] for key, values in parse_qs(form).items()}
    if fields.get("test") == "alert":
        return f"test {fields.get('sec', 10)}"
    return f"page {fields.get('page', '')}"


def notify_command(form):
    """The simulator command of a POST /api/notify request."""
    fields = {key: values[0] for key, values in parse_qs(form).items()}
    return f"notice {fields.get('sec', 10)} {fields.get('text', '')}"


# Requests that change the simulated screen, and the command each one gives.
SIM_REQUESTS = {
    "/api/screen": screen_command,
    "/api/notify": notify_command,
    "/api/widgets": lambda text: "widgets " + " ".join(text.splitlines()),
}

# The panel takes no settings text longer than this (kMaxSettingsBytes);
# the mock takes no longer request of any kind.
MAX_BODY_BYTES = 8192
# Of a longer request this much is read and dropped, so that a client that
# is still sending gets to read the refusal.
MAX_DROPPED_BYTES = 65536


class Panel(BaseHTTPRequestHandler):
    """One made-up panel: the page and its /api/ answers."""

    config = copy.deepcopy(DEFAULT_CONFIG)
    started = time.time()
    alert = False
    history = history_sample(time.time())
    faults = LinkFaults()   # which answers of /api/ are spoiled
    sim = None   # the running screen (screen_sim.ScreenSim) with --screen

    def log_message(self, fmt, *args):
        """Send the server's own request lines to loguru."""
        logger.debug(fmt % args)

    def reply(self, body, kind="application/json", code=200):
        """Send one answer; a dict or list is sent as JSON.

        An answer of /api/ may be spoiled on purpose (--link).
        """
        fault = Panel.faults.next() if self.path.startswith("/api/") else "good"
        if fault in ("silent", "close"):
            return   # the server closes the connection
        if fault == "error":
            body, kind, code = {"ok": False, "error": "busy"}, "application/json", 503
        if not isinstance(body, bytes):
            body = json.dumps(body).encode()
        self.send_response(code)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body[:len(body) // 2] if fault == "cut" else body)

    def body(self):
        """The request body as text; None when it is refused by its length."""
        length = self.headers.get("Content-Length") or "0"
        if not length.isdecimal():
            return None
        size = int(length)
        if size > MAX_BODY_BYTES:
            self.rfile.read(min(size, MAX_DROPPED_BYTES))
            return None
        return self.rfile.read(size).decode("utf-8", "replace")

    def do_GET(self):
        """The page, the settings, the status and the Wi-Fi list."""
        address = urlparse(self.path)
        path = address.path
        if path == "/":
            # Read on every request: a saved edit shows after a reload.
            self.reply(source(PAGE), "text/html; charset=utf-8")
        elif path == "/sim" and Panel.sim:
            self.reply(SIM_PAGE.read_bytes(), "text/html; charset=utf-8")
        elif path == "/sim/screen.png" and Panel.sim:
            self.reply(Panel.sim.png(), "image/png")
        elif path in ("/api/config", "/api/export"):
            self.reply(Panel.sim.command("config") if Panel.sim else Panel.config)
        elif path == "/api/status":
            self.reply(self.status())
        elif path == "/api/view":
            now = time.localtime()
            self.reply(make_view(now.tm_hour * 60 + now.tm_min))
        elif path == "/api/map":
            self.reply(map_shapes(), "application/octet-stream")
        elif path == "/api/history":
            query = parse_qs(address.query)
            at = int(query["from"][0]) * 8
            data = Panel.history if query["file"] == ["new"] else b""
            self.reply(data[at:at + 2048], "application/octet-stream")
        elif path == "/api/meds":
            query = parse_qs(address.query)
            # No answer is kept: the files of the history are empty.
            lines = [] if "file" in query else dose_lines(time.time())
            text = "".join(lines[int(query.get("from", ["0"])[0]):])
            self.reply(text.encode(), "text/plain; charset=utf-8")
        elif path == "/api/scan":
            # A list, as the panel sends it.
            self.reply([{"ssid": "HomeWiFi", "rssi": -58, "enc": True}])
        else:
            self.reply({"error": "not found"}, code=404)

    def status(self):
        """The answer of GET /api/status for the settings of now."""
        config = Panel.sim.command("config") if Panel.sim else Panel.config
        clock = config["clock"]
        mode = clock["miniSvitlobot"].get("mode")
        fuel_on = bool(clock.get("miniScreens", 0) & 512)
        status = make_status(Panel.started, Panel.alert, mode, fuel_on)
        if Panel.sim:
            status.update(screen_status(Panel.sim.command("state")))
            status["miniAlertRegion"] = clock["miniAlertRegion"]
        return status

    def simulate(self, line):
        """Pass a command to the screen simulator and send its answer."""
        try:
            answer = Panel.sim.command(line)
        except screen_sim.CommandError as error:
            self.reply({"error": str(error)}, code=400)
            return
        self.reply(OK if answer is None else answer)

    def do_POST(self):
        """Save settings in memory; log the other requests."""
        path = urlparse(self.path).path
        text = self.body()
        if text is None:
            self.reply({"ok": False, "error": "request too large"}, code=413)
        elif path == "/sim/command" and Panel.sim:
            self.simulate(text)
        elif path == "/mock/link":
            self.set_link(text)
        elif path in ("/api/config", "/api/import"):
            self.save(text)
        elif Panel.sim and path in SIM_REQUESTS:
            self.simulate(SIM_REQUESTS[path](text))
        elif path in ("/api/screen", "/api/notify"):
            logger.info("{}: {}", path, parse_qs(text))
            self.reply(OK)
        elif path == "/api/history/clear":
            Panel.history = b""
            self.reply(OK)
        elif path in (
            "/api/reboot",
            "/api/factory",
            "/api/crash/clear",
            "/api/news/seen",
            "/api/meds",
        ):
            logger.info("{} (nothing happens in the mock)", path)
            self.reply(OK)
        else:
            self.reply({"error": "not found"}, code=404)

    def set_link(self, text):
        """Change the fault of the connection (POST /mock/link)."""
        try:
            Panel.faults.set(text)
        except ValueError as error:
            self.reply({"error": str(error)}, code=400)
            return
        logger.info("connection: {}", text.strip())
        self.reply(OK)

    def save(self, text):
        """Merge saved settings into the settings kept in memory."""
        try:
            update = json.loads(text)
        except ValueError:
            self.reply({"error": "bad JSON"}, code=400)
            return
        if Panel.sim:
            # Written again on one line, as the simulator reads it.
            self.simulate("settings " + json.dumps(update))
            return
        merge(Panel.config, update)
        logger.info("settings saved: {}", ", ".join(sorted(update)))
        self.reply(OK)


def parse_args():
    """The command line options (see --help)."""
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument(
        "--port", type=int, default=8080, help="port to listen on (8080; 0: any free one)"
    )
    parser.add_argument(
        "--host",
        default="127.0.0.1",
        help="address to listen on (127.0.0.1: this computer only)",
    )
    parser.add_argument(
        "--alert", action="store_true", help="the status says an alert is on"
    )
    parser.add_argument(
        "--link",
        default="good",
        metavar="FAULT",
        help='spoil the answers of /api/: "' + '", "'.join(MODES[1:])
             + '"; "cut 3" spoils one answer in 3',
    )
    parser.add_argument(
        "--screen",
        action="store_true",
        help="also draw the panel's screen, at /sim",
    )
    parser.add_argument(
        "--arduinojson",
        help="with --screen: folder with ArduinoJson.h 7.4.3 (default: the "
             "ARDUINOJSON variable or an earlier PlatformIO build)",
    )
    return parser.parse_args()


def main():
    """Read the options and serve until Ctrl+C."""
    args = parse_args()
    Panel.alert = args.alert
    try:
        Panel.faults.set(args.link)
    except ValueError as error:
        raise SystemExit(f"--link: {error}") from None
    if args.screen:
        Panel.sim = screen_sim.start(args.arduinojson)
        if Panel.sim is None:
            raise SystemExit(1)
    server = ThreadingHTTPServer((args.host, args.port), Panel)
    page = "sim" if args.screen else ""
    # With --port 0 the computer picks a free port
    logger.info("open http://{}:{}/{} (Ctrl+C stops)", args.host, server.server_port, page)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        logger.info("stopped")
    finally:
        if Panel.sim:
            Panel.sim.close()


if __name__ == "__main__":
    main()
