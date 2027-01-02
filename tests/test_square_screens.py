#!/usr/bin/env python3
"""Screen picture test for the square glass of 480 x 480 points.

The same screen program as in tests/test_screens.py is built for the AMOLED
board (src/MiniSquare.h) and draws every case of tests/screen_cases.cpp. The
program itself checks that a screen drawn again whole looks the same, that
an alert takes over every screen, and that the curtain, the list of screens
and the battery window work (tests/square_checks.h). The screens named in
SQUARE_CASES must also match tests/square_screens/<case>.png.

Examples:
    python3 tests/test_square_screens.py --arduinojson /tmp/aj743
    python3 tests/test_square_screens.py --arduinojson /tmp/aj743 --update

The folder with ArduinoJson.h 7.4.3 can also be given in the ARDUINOJSON
environment variable. Needs: Python 3.8+, g++ with C++17, loguru.
"""

import sys

import test_screens as screens
from test_round_screens import ROUND_CASES, run

SIZE = 480      # points on each side of the glass
MARGIN = 120    # TFT_MARGIN of the board
FLAGS = ["-DUSP_SQUARE_SCREEN=1", f"-DTFT_MARGIN={MARGIN}"]
REFERENCES = screens.TESTS / "square_screens"
# The same states as on the round glass, without the clock with hands, and
# the ones only this glass has.
SQUARE_CASES = [name for name in ROUND_CASES if not name.startswith("round-")] + [
    "map-signs-uk",
    "map-alert-frame-uk",
    "square-flip-uk",
    "square-flip-seconds",
    "square-flip-no-time",
    "square-night-uk",
    "square-alert-long-uk",
    "square-alert-long-en",
    "square-battery-low-ru",
    "flip-turning",
    "window-curtain-half-uk",
    "window-curtain-uk",
    "window-curtain-on-en",
    "window-screens-ru",
    "window-screens-all-ru",
    "window-screens-all-second-ru",
    "window-battery-uk",
    "window-alert-long-uk",
    "window-quiet-uk",
    "window-night-moved-uk",
    "window-doses-uk",
    "window-doses-ticked-uk",
    "window-doses-later-ru",
    "window-doses-last-ru",
    "window-doses-failed-en",
]


def main():
    """Draw all cases; compare those of SQUARE_CASES or write them anew."""
    sys.exit(0 if run(SIZE, SIZE, FLAGS, REFERENCES, SQUARE_CASES) else 1)


if __name__ == "__main__":
    main()
