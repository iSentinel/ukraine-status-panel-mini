#!/usr/bin/env python3
"""Send the state of a UPS to the panel's "Home server" screen.

Reads the UPS once with the program "upsc" of NUT (Network UPS Tools) and
sends the charge, the load and the time left to the panel, which draws
them as a battery (layout "battery", docs/LOCAL_API.md). Run it every
minute, for example with cron:

    * * * * * python3 /opt/ups_to_panel.py --ups ups@localhost --panel http://192.168.1.50

First switch the screen on: Screens -> Screen rotation -> Home server.

A value the UPS does not report is shown as a dash, never as zero. When
the UPS does not answer, nothing is sent: the panel marks the last values
as old and later takes the screen out of the rotation by itself.

If the panel has a web password, put it into the environment variable
PANEL_PASSWORD (the user name is "admin").

Examples:
    python3 tools/ups_to_panel.py --ups ups@localhost --panel http://192.168.1.50
    python3 tools/ups_to_panel.py --ups ups@localhost --show --lang en

Needs: Python 3.8+, NUT (the "upsc" program), loguru (pip install loguru).
"""

import argparse
import json
import os
import subprocess
import sys
import urllib.error
import urllib.request

from loguru import logger

TIMEOUT = 10        # seconds to wait for the UPS and for the panel
TTL = 180           # seconds the panel takes the values as fresh
KEEP = 600          # seconds it then still shows them, marked as old
MAX_BYTES = 512     # the panel refuses a longer text
LOW_CHARGE = 30     # percent: below it the charge is yellow
HIGH_LOAD = 80      # percent: above it the load is yellow

# Words on the screen: charge, load, time left, on mains, on battery, hours.
WORDS = {
    "uk": ("Заряд", "Навантаження", "Залишилось", "Від мережі", "Від батареї", "год"),
    "ru": ("Заряд", "Нагрузка", "Осталось", "От сети", "От батареи", "ч"),
    "en": ("Charge", "Load", "Time left", "On mains", "On battery", "h"),
}


def parse_upsc(text):
    """Turn the lines "name: value" of upsc into a dictionary."""
    pairs = (line.split(":", 1) for line in text.splitlines() if ":" in line)
    return {name.strip(): value.strip() for name, value in pairs}


def number(values, name, low=0.0, high=float("inf")):
    """The number `name`, or None when it is missing or out of range."""
    try:
        value = float(values[name])
    except (KeyError, ValueError):
        return None
    return value if low <= value <= high else None   # also refuses NaN


def time_left(seconds):
    """Seconds as hours and minutes ("1:42"), or None when not known."""
    if seconds is None or seconds == float("inf"):
        return None
    minutes = int(seconds) // 60
    return f"{minutes // 60}:{minutes % 60:02d}"


def status_text(values, words):
    """On mains or on battery, by the NUT status words OL and OB."""
    flags = values.get("ups.status", "").split()
    if "OB" in flags:
        return words[4]
    return words[3] if "OL" in flags else ""


def screen(values, title, lang):
    """The JSON object for /api/widgets made from the values of upsc."""
    words = WORDS[lang]
    return {
        "title": title, "ttl": TTL, "keep": KEEP, "layout": "battery",
        "status": status_text(values, words),
        "items": [
            {"name": words[0], "v": number(values, "battery.charge", 0, 100),
             "u": "%", "d": 0, "lo": LOW_CHARGE},
            {"name": words[1], "v": number(values, "ups.load", 0, 999),
             "u": "%", "d": 0, "hi": HIGH_LOAD},
            {"name": words[2], "v": time_left(number(values, "battery.runtime")),
             "u": words[5]},
        ],
    }


def encode(data):
    """Compact UTF-8 JSON that fits the panel's limit."""
    body = json.dumps(data, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    if len(body) > MAX_BYTES:
        raise ValueError(f"the text is {len(body)} bytes, the panel takes {MAX_BYTES}")
    return body


def read_ups(name):
    """Ask upsc for all values of the UPS `name`."""
    answer = subprocess.run(["upsc", name], capture_output=True, text=True,
                            timeout=TIMEOUT, check=True)
    return parse_upsc(answer.stdout)


def send(panel, body, password=""):
    """Post the text to the panel; raises an exception when it is refused."""
    url = panel.rstrip("/") + "/api/widgets"
    # The panel is in the home network: never go through a proxy.
    handlers = [urllib.request.ProxyHandler({})]
    if password:
        keys = urllib.request.HTTPPasswordMgrWithDefaultRealm()
        keys.add_password(None, url, "admin", password)
        handlers.append(urllib.request.HTTPDigestAuthHandler(keys))
    request = urllib.request.Request(url, data=body,
                                     headers={"Content-Type": "application/json"})
    with urllib.request.build_opener(*handlers).open(request, timeout=TIMEOUT):
        pass


def arguments(argv):
    """Read the command line."""
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--ups", required=True, help="name for upsc, such as ups@localhost")
    where = parser.add_mutually_exclusive_group(required=True)
    where.add_argument("--panel", help="address of the panel, such as http://192.168.1.50")
    where.add_argument("--show", action="store_true", help="print the text, send nothing")
    parser.add_argument("--title", default="UPS", help="title of the screen (default: UPS)")
    parser.add_argument("--lang", choices=sorted(WORDS), default="uk",
                        help="language of the words on the screen (default: uk)")
    return parser.parse_args(argv)


def main(argv=None):
    """Read the UPS once and send or print its state; 0 when all went well."""
    options = arguments(argv)
    try:
        body = encode(screen(read_ups(options.ups), options.title, options.lang))
        if options.show:
            print(body.decode("utf-8"))
            return 0
        send(options.panel, body, os.environ.get("PANEL_PASSWORD", ""))
    except urllib.error.HTTPError as error:
        logger.error("The panel refused the values: {} {}", error.code,
                     error.read(200).decode("utf-8", "replace"))
        return 1
    except (OSError, subprocess.SubprocessError, ValueError) as error:
        logger.error("The values were not sent: {}", error)
        return 1
    logger.info("The state of {} is on the panel", options.ups)
    return 0


if __name__ == "__main__":
    sys.exit(main())
