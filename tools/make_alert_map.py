#!/usr/bin/env python3
"""Make the region shapes of the alert map screen (src/MiniAlertMapShapes.h).

The panel draws the map of Ukraine from a small table kept in the firmware.
This script makes that table from one picture, assets/alert_map/regions.png,
where every region has a colour of its own.

Run it again only when the picture or the size of the map changes:

    python3 tools/make_alert_map.py
    python3 tools/make_alert_map.py --width 232 --out src/MiniAlertMapShapes.h
    python3 tools/make_alert_map.py --width 452 --out src/MiniSquareMapShapes.h
    python3 tools/make_alert_map.py --help

The second table is for the 480 x 480 screen (src/MiniSquareMap.cpp).

The picture (docs/ALERT_MAP.md tells where the shapes come from) has a
palette. The number of a colour in the palette is the number of the area:
0 is everything outside Ukraine, 1 to 25 are the regions in the order of
their numbers in src/MiniRegionalEvidence.h (Crimea and Sevastopol are one
area), 26 is the city of Kyiv.

Needs: Python 3.8+, Pillow and loguru (pip install Pillow loguru).
"""

import argparse
import sys
from pathlib import Path

from loguru import logger
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
PICTURE = ROOT / "assets" / "alert_map" / "regions.png"
HEADER = ROOT / "src" / "MiniAlertMapShapes.h"

AREAS = 26          # areas of the map, numbered from 1
SAMPLES = 8         # each point is chosen by SAMPLES x SAMPLES places in it
SHORT_RUN = 8       # shorter runs take one byte, longer ones take two
LONGEST_RUN = 255   # what one byte can hold
LINE_LENGTH = 100   # length of the lines with numbers in the header

TEMPLATE = """\
#pragma once
// The region shapes of the alert map screen. Made by tools/make_alert_map.py:
// do not edit by hand.
//
// Shapes: COD-AB Ukraine v05 (ADM1), SSPE Kartographia and OCHA Ukraine,
// https://data.humdata.org/dataset/cod-ab-ukr, licence CC BY 3.0 IGO.
// Changed: drawn as points and made smaller; Sevastopol is one area with
// Crimea (docs/ALERT_MAP.md).
#include <stdint.h>
#include "MiniFlashText.h"   // USP_FLASH

namespace uspmini {{
constexpr int kMapWidth = {width};
constexpr int kMapHeight = {height};
// The map row by row, from left to right. One run is some points of the same
// area: the byte (area << 3 | length), or, for {short} points and more, the
// byte (area << 3) and then the length. Area 0 is outside Ukraine.
constexpr uint8_t kMapRuns[] USP_FLASH = {{
{runs}
}};
}}  // namespace uspmini
"""


def sample_places(size, target):
    """Which source points each of the `target` points is chosen from.

    `size` source points are spread over `target` points, with SAMPLES
    places in each of them.
    """
    count = target * SAMPLES
    places = [(2 * i + 1) * size // (2 * count) for i in range(count)]
    return [places[i:i + SAMPLES] for i in range(0, count, SAMPLES)]


def area_of(counts):
    """The area of one point from `counts`, the samples of each area.

    The point is outside when more than half of it is; otherwise it
    belongs to the region with the most samples.
    """
    if 2 * counts[0] > SAMPLES * SAMPLES:
        return 0
    return max(range(1, AREAS + 1), key=lambda area: counts[area])


def shrink(picture, width):
    """The rows of the map, `width` points wide, as lists of area numbers."""
    height = round(picture.height * width / picture.width)
    source = picture.tobytes()   # one byte per point: the number of the area
    columns = sample_places(picture.width, width)
    rows = []
    for lines in sample_places(picture.height, height):
        row = []
        for places in columns:
            counts = [0] * (AREAS + 1)
            for y in lines:
                for x in places:
                    counts[source[y * picture.width + x]] += 1
            row.append(area_of(counts))
        rows.append(row)
    return rows


def pack(row):
    """The bytes of one row of the map (the format is in TEMPLATE)."""
    packed, start = [], 0
    for x in range(1, len(row) + 1):
        if x < len(row) and row[x] == row[start] and x - start < LONGEST_RUN:
            continue
        length = x - start
        if length < SHORT_RUN:
            packed.append(row[start] << 3 | length)
        else:
            packed += [row[start] << 3, length]
        start = x
    return packed


def number_lines(numbers):
    """The numbers as text lines of at most LINE_LENGTH characters."""
    lines, line = [], " "
    for number in numbers:
        item = f" {number},"
        if len(line) + len(item) > LINE_LENGTH:
            lines.append(line)
            line = " "
        line += item
    return "\n".join(lines + [line])


def parse_args():
    """The options of the command line."""
    parser = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--picture", type=Path, default=PICTURE,
                        help="picture of the regions (default: %(default)s)")
    parser.add_argument("--width", type=int, default=232, metavar="POINTS",
                        help="width of the map, 100 to 480 (default: 232)")
    parser.add_argument("--out", type=Path, default=HEADER,
                        help="header to write (default: %(default)s)")
    args = parser.parse_args()
    if not 100 <= args.width <= 480:
        parser.error("--width must be from 100 to 480")
    return args


def main():
    """Read the picture and write the header. Returns the exit code."""
    args = parse_args()
    with Image.open(args.picture) as picture:
        if picture.mode != "P" or picture.getextrema() != (0, AREAS):
            logger.error("{} is not a picture of {} areas with a palette",
                         args.picture, AREAS)
            return 1
        rows = shrink(picture, args.width)
    runs = [number for row in rows for number in pack(row)]
    text = TEMPLATE.format(width=args.width, height=len(rows),
                           short=SHORT_RUN, runs=number_lines(runs))
    args.out.write_text(text, encoding="utf-8")
    points = [sum(row.count(area) for row in rows)
              for area in range(1, AREAS + 1)]
    logger.info("{}: {} x {} points, {} bytes, smallest area {} points",
                args.out, args.width, len(rows), len(runs), min(points))
    return 0


if __name__ == "__main__":
    sys.exit(main())
