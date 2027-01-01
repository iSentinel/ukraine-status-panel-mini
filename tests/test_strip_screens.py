#!/usr/bin/env python3
"""Screen picture test for the long glass of 640 x 172 points.

The same screen program as in tests/test_screens.py is built for the 3.49"
board (src/MiniStrip.h) and draws every case of tests/screen_cases.cpp. The
program itself checks that a screen drawn again whole looks the same, and
that an alert takes over every screen. The screens named in STRIP_CASES must
also match tests/strip_screens/<case>.png.

Examples:
    python3 tests/test_strip_screens.py --arduinojson /tmp/aj743
    python3 tests/test_strip_screens.py --arduinojson /tmp/aj743 --update

The folder with ArduinoJson.h 7.4.3 can also be given in the ARDUINOJSON
environment variable. Needs: Python 3.8+, g++ with C++17, loguru.
"""

import sys

import test_screens as screens
from test_round_screens import ROUND_CASES, run

WIDTH, HEIGHT = 640, 172   # GLASS_WIDTH and GLASS_HEIGHT of the board
FLAGS = ["-DUSP_STRIP_SCREEN=1", f"-DGLASS_WIDTH={WIDTH}", f"-DGLASS_HEIGHT={HEIGHT}"]
REFERENCES = screens.TESTS / "strip_screens"
# The same states as on the round glass, without the clock with hands, and
# two more screens made for 240 x 240 points, one with a coloured edge.
STRIP_CASES = [name for name in ROUND_CASES if not name.startswith("round-")] + [
    "map-signs-uk",
    "map-alert-frame-uk",
]


def main():
    """Draw all cases; compare those of STRIP_CASES or write them anew."""
    sys.exit(0 if run(WIDTH, HEIGHT, FLAGS, REFERENCES, STRIP_CASES) else 1)


if __name__ == "__main__":
    main()
