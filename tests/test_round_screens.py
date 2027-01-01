#!/usr/bin/env python3
"""Screen picture test for the round glass of 360 x 360 points.

The same screen program as in tests/test_screens.py is built for the round
glass (src/MiniRound.h) and draws every case of tests/screen_cases.cpp. The
program itself checks that no text leaves the circle, that a screen drawn
again whole looks the same, and that an alert takes over every screen. The
screens named in ROUND_CASES must also match tests/round_screens/<case>.png.

Examples:
    python3 tests/test_round_screens.py --arduinojson /tmp/aj743
    python3 tests/test_round_screens.py --arduinojson /tmp/aj743 --update

The folder with ArduinoJson.h 7.4.3 can also be given in the ARDUINOJSON
environment variable. Needs: Python 3.8+, g++ with C++17, loguru.
"""

import shutil
import sys
import tempfile
from pathlib import Path

from loguru import logger

import test_screens as screens

SIZE = 360     # points on each side of the round glass
MARGIN = 60    # beside the 240 x 240 screens, TFT_MARGIN of the board
FLAGS = ["-DUSP_ROUND_SCREEN=1", f"-DTFT_MARGIN={MARGIN}"]
REFERENCES = screens.TESTS / "round_screens"
# The cases with a reference picture: one for each state of the round
# screens, and one screen that stays 240 x 240.
ROUND_CASES = [
    "clock-uk",
    "clock-ru-seconds-second-city",
    "clock-en-own-colours",
    "clock-all-clear",
    "clock-no-wifi-no-time",
    "alert-footer-on-clock",
    "round-hands-uk",
    "round-hands-curfew-second-city-ru",
    "round-hands-no-time",
    "alert-kyiv-ballistic-uk",
    "alert-kyiv-missiles-drones-en",
    "alert-kyiv-stale-ru",
    "alert-region-drones-district",
    "alert-region-nearest-target",
    "alert-region-yellow-en",
    "round-alert-region-all-causes",
    "alert-test-uk",
    "region-long-district",
    "alert-frame-on-weather",
    "theme-blue-yellow-weather-uk",
    "alert-region-footer-power",
    "theme-forest-power-uk",
    "clock-curfew",
    "clock-alerts-off",
    "weather-en-now-air",
    "weather-ru-stale",
    "weather2-ru",
    "weather-en-old-air",
    "power-grid-en",
    "power-bands-emergency-uk",
    "power-grid-emergency-until-ru",
    "power-backup-emergency-en",
    "power-backup-large-cells-ru",
    "power-waiting-uk",
    "power-no-data",
    "power-grid-offline-uk",
    "theme-warm-currency-uk",
]


def run(width, height, flags, references, cases):
    """Draw all cases on a glass of `width` x `height` points; compare those of `cases`
    or write them anew. True when everything is right."""
    args = screens.parse_args()
    screens.use_glass(width, height, references)
    folder = Path(tempfile.mkdtemp(prefix="usp-glass-"))
    binary = folder / "screen_cases"
    flags = ["-O1", "-U_FORTIFY_SOURCE", "-DUSP_FRAME_CANVAS=1", *flags]
    ok = screens.build(binary, args.arduinojson.resolve(), flags)
    ok = ok and screens.draw(binary, folder, [])
    names = args.cases or cases
    if ok and args.update:
        screens.update(names, folder, not args.cases)
    elif ok:
        ok = screens.check(names, folder, not args.cases)
    if ok or not screens.drawn_cases(folder):
        shutil.rmtree(folder)   # nothing to look at
    else:
        screens.keep_pictures(folder)
    logger.info("screens of {} x {} points: {}", width, height, "passed" if ok else "failed")
    return ok


def main():
    """Test the round glass."""
    sys.exit(0 if run(SIZE, SIZE, FLAGS, REFERENCES, ROUND_CASES) else 1)


if __name__ == "__main__":
    main()
