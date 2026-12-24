#!/usr/bin/env python3
"""Show the panel's settings page on a computer, without a panel.

The script starts a small web server that sends the real page
(src/webui.html) and answers the page's requests with made-up data. Use it
to try a change of the page in a browser before the firmware is built.
Nothing is sent to a real panel.

Settings that the page saves are kept in memory until the script stops.
"Show now", the test alert and /api/notify only write a line to the log.

Examples:
    python3 tools/mock_panel.py
    python3 tools/mock_panel.py --port 8090 --alert
    python3 tools/mock_panel.py --help

Then open http://localhost:8080/ in a browser.

Needs: Python 3.8+, loguru (pip install loguru).
"""

import argparse
import copy
import json
import struct
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

from loguru import logger

from gzip_webui import source

PAGE = "webui.html"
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
        "miniTimeFormat": 2,
        "miniDateFormat": 2,
        "miniAlertDuration": True,
        "miniAlertFrame": False,
        "miniBackground": "",
        "miniCurrency": {"source": 0, "list": 3, "crypto": 0},
        "miniFuel": 15,
        "miniForecastDays": 3,
        "miniAirOn": True,
        "miniWeatherLines": 15,
        "miniBetaUpdates": False,
        "miniHistory": True,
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
}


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
        "miniPowerStats": True,
        "miniPowerState": 1,
        "miniPowerEmergency": False,
        "miniPowerError": "",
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
    """A made-up history: two days with power cuts and alerts."""
    start, change, check = 1, 2, 3
    calm, dark, alert = 0x15, 0x16, 0x19   # Shelly: on, off, on with an alert
    begin = int(now) - 48 * 3600
    records = [history_record(begin, start, 0, 1)]
    for hour in range(48):
        state = {4: alert, 9: dark, 10: dark, 11: dark, 18: alert}.get(hour % 24, calm)
        kind = check if state == calm else change
        records.append(history_record(begin + 60 + hour * 3600, kind, state))
    return b"".join(records)


def merge(target, update):
    """Copy the keys of `update` into `target`, going into nested objects."""
    for key, value in update.items():
        if isinstance(value, dict) and isinstance(target.get(key), dict):
            merge(target[key], value)
        else:
            target[key] = value


# The panel takes no settings text longer than this (kMaxSettingsBytes).
MAX_SETTINGS_BYTES = 8192


class Panel(BaseHTTPRequestHandler):
    """One made-up panel: the page and its /api/ answers."""

    config = copy.deepcopy(DEFAULT_CONFIG)
    started = time.time()
    alert = False
    history = history_sample(time.time())

    def log_message(self, fmt, *args):
        """Send the server's own request lines to loguru."""
        logger.debug(fmt % args)

    def reply(self, body, kind="application/json", code=200):
        """Send one answer; a dict or list is sent as JSON."""
        if not isinstance(body, bytes):
            body = json.dumps(body).encode()
        self.send_response(code)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def body(self):
        """The request body as text."""
        size = int(self.headers.get("Content-Length") or 0)
        return self.rfile.read(size).decode("utf-8", "replace")

    def do_GET(self):
        """The page, the settings, the status and the Wi-Fi list."""
        address = urlparse(self.path)
        path = address.path
        if path == "/":
            # Read on every request: a saved edit shows after a reload.
            self.reply(source(PAGE), "text/html; charset=utf-8")
        elif path in ("/api/config", "/api/export"):
            self.reply(Panel.config)
        elif path == "/api/status":
            clock = Panel.config["clock"]
            mode = clock["miniSvitlobot"].get("mode")
            fuel_on = bool(clock.get("miniScreens", 0) & 512)
            self.reply(make_status(Panel.started, Panel.alert, mode, fuel_on))
        elif path == "/api/history":
            query = parse_qs(address.query)
            at = int(query["from"][0]) * 8
            data = Panel.history if query["file"] == ["new"] else b""
            self.reply(data[at:at + 2048], "application/octet-stream")
        elif path == "/api/scan":
            # A list, as the panel sends it.
            self.reply([{"ssid": "HomeWiFi", "rssi": -58, "enc": True}])
        else:
            self.reply({"error": "not found"}, code=404)

    def do_POST(self):
        """Save settings in memory; log the other requests."""
        path = urlparse(self.path).path
        text = self.body()
        if path in ("/api/config", "/api/import"):
            if len(text.encode()) > MAX_SETTINGS_BYTES:
                self.reply({"ok": False, "error": "settings too large"}, code=413)
                return
            self.save(text)
        elif path in ("/api/screen", "/api/notify"):
            logger.info("{}: {}", path, parse_qs(text))
            self.reply(OK)
        elif path == "/api/history/clear":
            Panel.history = b""
            self.reply(OK)
        elif path in ("/api/reboot", "/api/factory", "/api/crash/clear"):
            logger.info("{} (nothing happens in the mock)", path)
            self.reply(OK)
        else:
            self.reply({"error": "not found"}, code=404)

    def save(self, text):
        """Merge saved settings into the settings kept in memory."""
        try:
            update = json.loads(text)
        except ValueError:
            self.reply({"error": "bad JSON"}, code=400)
            return
        merge(Panel.config, update)
        logger.info("settings saved: {}", ", ".join(sorted(update)))
        self.reply(OK)


def main():
    """Read the options and serve until Ctrl+C."""
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument(
        "--port", type=int, default=8080, help="port to listen on (8080)"
    )
    parser.add_argument(
        "--host",
        default="127.0.0.1",
        help="address to listen on (127.0.0.1: this computer only)",
    )
    parser.add_argument(
        "--alert", action="store_true", help="the status says an alert is on"
    )
    args = parser.parse_args()
    Panel.alert = args.alert
    server = ThreadingHTTPServer((args.host, args.port), Panel)
    logger.info("open http://{}:{}/ (Ctrl+C stops)", args.host, args.port)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        logger.info("stopped")


if __name__ == "__main__":
    main()
