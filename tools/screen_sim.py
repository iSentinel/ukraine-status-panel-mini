#!/usr/bin/env python3
"""The panel's screen on a computer: the real screen code, kept running.

The screen program of the picture test (tests/screen_cases.cpp) is built
for this computer and started in its live mode. It draws with the screen
code of the firmware, so the pictures are those of the picture test; the
time, the alerts and the data of the services are made up. This file
starts the program and passes commands to it. The commands are listed at
the top of tests/host_screen/live_panel.cpp.

To see the screen in a browser next to the settings page, use
    python3 tools/mock_panel.py --screen

Run by itself, this script carries out commands and saves the screen:
    python3 tools/screen_sim.py --out alert.png "scene clock-uk" "alert active 4" "run 1000"
    python3 tools/screen_sim.py --scenes
    python3 tools/screen_sim.py --help

Needs: Python 3.8+, g++ with C++17, loguru (pip install loguru) and
ArduinoJson.h 7.4.3 (docs/SCREEN_SIMULATOR.md).
"""

import argparse
import json
import os
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

from loguru import logger

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tests"))
import test_screens  # noqa: E402  (its folder is added just above)


class CommandError(ValueError):
    """The simulator refused a command; the text says why."""


def find_arduinojson(folder=None):
    """The folder with ArduinoJson.h, or None when it is not found.

    Looked for in this order: `folder`, the ARDUINOJSON environment
    variable, the libraries of an earlier PlatformIO build.
    """
    given = folder or os.environ.get("ARDUINOJSON")
    if given:
        places = [Path(given)]
    else:
        places = sorted(ROOT.glob(".pio/libdeps/*/ArduinoJson/src"))
    for place in places:
        if (place / "ArduinoJson.h").is_file():
            return place.resolve()
    return None


class ScreenSim:
    """One running panel. Its methods may be called from several threads.

    Use it in a "with" block, so the program is stopped at the end.
    """

    def __init__(self, arduinojson):
        """Build the screen program and start it; RuntimeError if not built."""
        self._lock = threading.Lock()
        self._folder = tempfile.TemporaryDirectory(prefix="usp-sim-")
        binary = Path(self._folder.name) / "screen_cases"
        logger.info("building the screen program, about ten seconds")
        if not test_screens.build(binary, arduinojson):
            self._folder.cleanup()
            raise RuntimeError("the screen program does not build")
        self._program = subprocess.Popen(
            [str(binary), "--live"],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
        )

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()

    def close(self):
        """Stop the program and delete it."""
        self._program.kill()
        self._program.communicate()
        self._folder.cleanup()

    def _send(self, line):
        """Pass one line to the program."""
        self._program.stdin.write(line.encode() + b"\n")
        self._program.stdin.flush()

    def command(self, line):
        """Carry out one command; the JSON of its answer, None without one.

        A refused command raises CommandError.
        """
        if "\n" in line or "\0" in line:
            raise CommandError("a command is one line")
        with self._lock:
            self._send(line)
            answer = self._program.stdout.readline().decode().rstrip("\n")
        word, _, rest = answer.partition(" ")
        if word != "ok":
            raise CommandError(rest or "the screen program stopped")
        return json.loads(rest) if rest else None

    def png(self):
        """The screen as it is now, as the bytes of a PNG file."""
        with self._lock:
            self._send("picture")
            data = self._program.stdout.read(test_screens.PPM_SIZE)
        return test_screens.png_file(test_screens.ppm_rgb(data))


def start(folder=None):
    """A started ScreenSim, or None when it cannot start (the log says why)."""
    arduinojson = find_arduinojson(folder)
    if arduinojson is None:
        logger.error(
            "ArduinoJson.h is not found: give its folder with --arduinojson "
            "(docs/SCREEN_SIMULATOR.md says where to get it)"
        )
        return None
    try:
        return ScreenSim(arduinojson)
    except RuntimeError as error:
        logger.error("{}", error)
        return None


def parse_args():
    """The command line options (see --help)."""
    parser = argparse.ArgumentParser(
        description=__doc__.split("\n")[0],
        epilog="Commands: see the top of tests/host_screen/live_panel.cpp.",
    )
    parser.add_argument("--arduinojson", help="folder with ArduinoJson.h 7.4.3")
    parser.add_argument("--out", type=Path, default=Path("screen.png"),
                        help="the picture to write (screen.png)")
    parser.add_argument("--scenes", action="store_true",
                        help="list the scenes and stop")
    parser.add_argument("commands", nargs="*", help="commands, in order")
    return parser.parse_args()


def main():
    """Carry out the commands of the command line and save the screen."""
    args = parse_args()
    sim = start(args.arduinojson)
    if sim is None:
        sys.exit(1)
    with sim:
        if args.scenes:
            print("\n".join(sim.command("scenes")))
            return
        for line in args.commands:
            try:
                sim.command(line)
            except CommandError as error:
                logger.error("{}: {}", line, error)
                sys.exit(1)
        args.out.write_bytes(sim.png())
        logger.success("the screen is in {}", args.out)


if __name__ == "__main__":
    main()
