#!/usr/bin/env python3
"""Look after several panels at once: one list, versions, settings.

The script reads the panels named in a small file on your computer. It
only reads: it never changes a setting, never restarts a panel and never
installs anything. Nothing leaves your home network.

    list      every panel with its firmware, version, network name and
              whether a newer version is known
    compare   the settings that are not the same on the panels

The file with the panels (panels.json in the current folder, or --file):

    {"panels": [
        {"name": "Kitchen", "host": "192.168.1.50"},
        {"name": "Office", "host": "usp-pro-a1b2c3.local", "user": "admin"}
    ]}

"name" is any name you like, "host" is the address of the panel, "user"
is the login name of its web page ("admin" when left out). Do not write
passwords into the file. When a panel has a web password, the script
takes it from the environment variable USP_PANEL_PASSWORD or asks for it.

Examples:
    python3 tools/panels.py list
    python3 tools/panels.py compare
    python3 tools/panels.py compare Kitchen Office
    python3 tools/panels.py --file home.json list

Exit codes: 0 every panel answered, 1 the file or a panel name is wrong,
2 at least one panel was not read (or the command was mistyped).

Needs: Python 3.8+, loguru and requests (pip install loguru requests).
More: docs/SEVERAL_PANELS.md.
"""

import argparse
import getpass
import json
import os
import re
import sys
import time
from pathlib import Path
from typing import NamedTuple

import requests
from loguru import logger
from requests.auth import HTTPDigestAuth

import panel_settings as settings
from panel_soak import (
    HOST_RE,
    MAX_REPLY,
    REPLY_SECONDS,
    STATUS_TIMEOUT,
    read_limited,
    require,
)

MAX_PANELS = 32  # more than a home has; keeps one run short
PASSWORD_VARIABLE = "USP_PANEL_PASSWORD"
COLUMNS = ("Name", "Address", "Firmware", "Version", "Commit",
           "Network name", "Running", "Newer version")
# Fields of /api/status that the list shows as text.
STATUS_TEXTS = ("variant", "version", "build", "hostname", "miniUpdate",
                "miniUpdateError")


class Panel(NamedTuple):
    """One panel from the file."""

    name: str
    host: str
    user: str = "admin"


class LoginNeeded(ValueError):
    """The panel wants a password, or the given one is wrong."""


def load_panels(path):
    """Read and check the file with the panels.

    Raises ValueError with a plain explanation when something is wrong.
    """
    data = json.loads(path.read_text(encoding="utf-8-sig"))
    rows = data.get("panels") if isinstance(data, dict) else None
    require(isinstance(rows, list) and rows, '"panels" must be a list')
    require(len(rows) <= MAX_PANELS, f"more than {MAX_PANELS} panels")
    panels = []
    for number, row in enumerate(rows, 1):
        require(isinstance(row, dict), f"panel {number}: not an object")
        extra = set(row) - set(Panel._fields)
        require(not extra, f"panel {number}: unknown {sorted(extra)}")
        panel = Panel(row.get("name"), row.get("host"),
                      row.get("user", "admin"))
        require(all(isinstance(text, str) and text for text in panel),
                f'panel {number}: "name" and "host" must be texts')
        require(re.fullmatch(HOST_RE, panel.host),
                f'panel {number}: "host" is only an address, without http://')
        panels.append(panel)
    names = {panel.name.casefold() for panel in panels}
    require(len(names) == len(panels), "two panels have the same name")
    return panels


def choose(panels, names):
    """The panels with these names; all of them when no name is given."""
    by_name = {panel.name.casefold(): panel for panel in panels}
    for name in names:
        require(name.casefold() in by_name, f"no panel named {name!r}")
    wanted = dict.fromkeys(name.casefold() for name in names)
    return [by_name[name] for name in wanted] or panels


def read_once(panel, path, password):
    """One GET request to the panel; returns its JSON answer."""
    with requests.Session() as client:
        client.trust_env = False  # never go through a proxy
        if password:
            client.auth = HTTPDigestAuth(panel.user, password)
        with client.get(f"http://{panel.host}{path}", timeout=STATUS_TIMEOUT,
                        allow_redirects=False, stream=True) as reply:
            if reply.status_code == 401:
                raise LoginNeeded("the web password is missing or wrong")
            require(reply.status_code != 403,
                    "the panel refused the request; if its network name has "
                    "changed, write its IP address into the file")
            require(reply.status_code == 200,
                    f"the panel answered HTTP {reply.status_code}")
            raw = read_limited(reply, time.monotonic(), REPLY_SECONDS,
                               MAX_REPLY)
    data = json.loads(raw)
    require(isinstance(data, dict), "the answer is not from a panel")
    return data


def read_json(panel, path):
    """Read one address of the panel; ask for the password when needed.

    The password is asked for once, and only when a person is at the
    keyboard. It is not kept.
    """
    password = os.environ.get(PASSWORD_VARIABLE, "")
    try:
        return read_once(panel, path, password)
    except LoginNeeded:
        if not sys.stdin.isatty():
            raise
    asked = getpass.getpass(f"Web password of {panel.name}: ")
    return read_once(panel, path, asked)


def check_status(status):
    """Make sure that the fields shown in the list have the right types.

    Raises ValueError for another device or a damaged answer. A field
    that is missing (older firmware) is fine.
    """
    require("miniAlert" in status, "this is not a panel with USP Mini")
    for key in STATUS_TEXTS:
        require(isinstance(status.get(key, ""), str),
                f'wrong value of "{key}" in the status')
    uptime = status.get("uptime", 0)
    require(type(uptime) is int and uptime >= 0,
            'wrong value of "uptime" in the status')


def read_all(panels, path, check):
    """Read `path` from every panel, one after another.

    `check` raises ValueError for an answer that cannot be used. Returns
    a list of (panel, answer); the answer is None for a panel that could
    not be read or gave a wrong answer, and the reason is logged. So one
    bad panel never hides the others.
    """
    answers = []
    for panel in panels:
        answer = None
        try:
            data = read_json(panel, path)
            check(data)
            answer = data
        except requests.RequestException as error:
            logger.warning("{}: no answer from {} ({})", panel.name,
                           panel.host, type(error).__name__)
        except (json.JSONDecodeError, RecursionError):
            logger.warning("{}: the answer cannot be read", panel.name)
        except ValueError as error:
            logger.warning("{}: {}", panel.name, error)
        answers.append((panel, answer))
    return answers


def running_text(seconds):
    """Time since the start of the panel: "3 d 4 h" or "4 h 05 min"."""
    minutes = seconds // 60
    days, hours = minutes // 1440, minutes // 60 % 24
    if days:
        return f"{days} d {hours} h"
    return f"{hours} h {minutes % 60:02} min"


def newer_text(status):
    """What the panel itself knows about a newer firmware."""
    if status.get("miniUpdate"):
        return status["miniUpdate"]
    return "not known" if status.get("miniUpdateError") else "no"


def printable(text):
    """Text of a panel without control characters, safe for a terminal."""
    return "".join(letter for letter in text if letter.isprintable())


def list_row(panel, status):
    """One row of the list, a text for each of COLUMNS."""
    if status is None:
        return [panel.name, panel.host, "no answer"] + [""] * 5
    cells = [panel.name, panel.host, status.get("variant", ""),
             status.get("version", ""), status.get("build", "")[:12],
             status.get("hostname", ""),
             running_text(status.get("uptime", 0)), newer_text(status)]
    return [printable(cell) for cell in cells]


def print_table(rows):
    """Print rows of texts in even columns."""
    widths = [max(map(len, column)) for column in zip(*rows)]
    for row in rows:
        cells = (cell.ljust(width) for cell, width in zip(row, widths))
        print("  ".join(cells).rstrip())


def same_names(answers):
    """Network names that more than one of the panels uses."""
    names = [status["hostname"].lower() for _, status in answers
             if status and status.get("hostname")]
    return sorted({name for name in names if names.count(name) > 1})


def show_list(panels):
    """Print the list of panels; returns the exit code."""
    answers = read_all(panels, "/api/status", check_status)
    print_table([COLUMNS] + [list_row(*one) for one in answers])
    alive = [status for _, status in answers if status]
    versions = {(status.get("version"), status.get("build"))
                for status in alive}
    if len(versions) > 1:
        logger.warning("the panels run different firmware versions")
    for name in same_names(answers):
        logger.warning("network name {!r} is used more than once: two panels "
                       "with one name, or one panel written twice", name)
    return 0 if len(alive) == len(panels) else 2


def print_settings(title, rows, names):
    """Print settings with their value on every panel."""
    if not rows:
        return
    width = max(map(len, names))
    print(f"\n== {title} ==")
    for key, values in rows.items():
        print(f"\n{printable(settings.setting_name(key))}")
        for name, value in zip(names, values):
            text = printable(settings.value_text(key, value))
            print(f"  {name.ljust(width)}  {text}")


def show_differences(panels):
    """Print the settings that differ; returns the exit code."""
    answers = read_all(panels, "/api/export", settings.check)
    read = [(panel.name, copy) for panel, copy in answers if copy]
    if len(read) < 2:
        logger.error("nothing to compare: fewer than two panels answered")
        return 2
    names, copies = zip(*read)
    rows = settings.differences(copies)
    own = {key: row for key, row in rows.items()
           if settings.belongs_to_device(key)}
    common = {key: row for key, row in rows.items() if key not in own}
    print(f"Compared: {', '.join(names)}. Different settings: {len(rows)}")
    print_settings("Different settings", common, names)
    print_settings("Settings of the device itself, often different on purpose",
                   own, names)
    for topic in settings.shared_topics(copies):
        logger.warning("MQTT topic {!r} is used by more than one panel: they "
                       "overwrite each other in the smart home", topic)
    return 0 if len(read) == len(panels) else 2


def parse_args(argv=None):
    """Read the command line."""
    parser = argparse.ArgumentParser(
        description=__doc__.split("\n", maxsplit=1)[0],
        epilog=__doc__.split("\n\n", 1)[1],
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    parser.add_argument("--file", type=Path, default=Path("panels.json"),
                        help="the file with the panels (panels.json)")
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("list", help="show every panel and its version")
    compare = commands.add_parser(
        "compare", help="show the settings that are not the same")
    compare.add_argument("names", nargs="*", metavar="NAME",
                         help="panels to compare (all of them)")
    return parser.parse_args(argv)


def main(argv=None):
    """Run one command and return the exit code."""
    args = parse_args(argv)
    try:
        panels = load_panels(args.file)
        if args.command == "list":
            return show_list(panels)
        panels = choose(panels, args.names)
        require(len(panels) > 1, "name at least two panels to compare")
        return show_differences(panels)
    except (OSError, ValueError) as error:
        logger.error("{}: {}", args.file, error)
        return 1


if __name__ == "__main__":
    sys.exit(main())
