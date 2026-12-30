#!/usr/bin/env python3
"""Make the occupied territory of the alert map (src/MiniOccupiedArea.h).

The alert map can mark the territory of Ukraine that Russia has occupied.
The panel does not download it: this script puts it into a small table of
the firmware. It works in two steps:

1. With --map it reads the picture of VIINA (Figures/Maps/map_ctr_latest.png
   of https://github.com/zhukovyuri/VIINA) and keeps the occupied part in
   assets/alert_map/occupied.png.
2. It makes the table from assets/alert_map/occupied.png.

Run it with a new picture before a release, because the front line moves:

    python3 tools/make_occupied_area.py --map map_ctr_latest.png --date 2026-12-28

Without --map it only makes the table again:

    python3 tools/make_occupied_area.py
    python3 tools/make_occupied_area.py --help

Look at the new occupied.png before you commit it, and change the date in
the hint of the settings page (src/webui.html) too.

Needs: Python 3.8+, Pillow and loguru (pip install Pillow loguru).
"""

import argparse
import datetime
import sys
from pathlib import Path

from loguru import logger
from PIL import Image, PngImagePlugin

from make_alert_map import PICTURE, ROOT, number_lines

ASSET = ROOT / "assets" / "alert_map" / "occupied.png"
HEADER = ROOT / "src" / "MiniOccupiedArea.h"

CELL = 2                       # one cell is CELL x CELL points of regions.png
MAP_SIZE = (2100, 1297)        # size of the picture of VIINA
MAP_LAND = (144, 45, 1956, 1252)   # where Ukraine is in it
FREE_COLOR, OCCUPIED_COLOR = (30, 144, 255), (255, 69, 0)
CONTESTED_COLOR = (160, 32, 240)   # both sides fight for it: not occupied
COLOR_ERROR = 60               # a colour may differ from these by so much
MIN_MATCH = 0.9                # part of the land that must have a colour
UNKNOWN, FREE, OCCUPIED = 0, 1, 2

TEMPLATE = """\
#pragma once
// The occupied territory for the alert map screen. Made by
// tools/make_occupied_area.py: do not edit by hand.
//
// Contains information from VIINA (Yuri Zhukov and Natalie Ayers, 2023,
// https://github.com/zhukovyuri/VIINA), which is made available here under
// the Open Database License (ODbL) 1.0. Changed: made smaller, the lines of
// the regions filled in (docs/ALERT_MAP.md). This table is under the ODbL too.
#include <stdint.h>
#include "MiniFlashText.h"   // USP_FLASH

namespace uspmini {{
// The day of the data.
#define USP_MINI_OCCUPIED_DATE "{date}"
// Size of the picture of the regions, and of one cell of this table in it.
constexpr int kPictureWidth = {width}, kPictureHeight = {height}, kOccupiedCell = {cell};
// The table begins at this column of cells; everything before it is free.
constexpr int kOccupiedLeft = {left};
constexpr int kOccupiedRows = {rows};
constexpr int kMaxOccupiedChanges = {changes};
// Row by row: how many times the row changes between free and occupied, then
// the column of every change, counted from kOccupiedLeft. A row begins free.
constexpr uint8_t kOccupiedRuns[] USP_FLASH = {{
{runs}
}};
}}  // namespace uspmini
"""


def kind_of(color):
    """What a colour of the picture of VIINA means."""
    for known, kind in ((FREE_COLOR, FREE), (CONTESTED_COLOR, FREE),
                        (OCCUPIED_COLOR, OCCUPIED)):
        if sum(abs(a - b) for a, b in zip(color, known)) < COLOR_ERROR:
            return kind
    return UNKNOWN    # a white line, text or the background


def read_cell(source, regions, column, row):
    """The kind of one cell: the one that most of its points have."""
    if not any(regions.getpixel((x, y))
               for x in range(column * CELL, min((column + 1) * CELL, regions.width))
               for y in range(row * CELL, min((row + 1) * CELL, regions.height))):
        return UNKNOWN    # outside Ukraine: the legend of the picture
    left, top, right, bottom = MAP_LAND
    wide = (right - left) * CELL / regions.width
    high = (bottom - top) * CELL / regions.height
    kinds = [kind_of(source.getpixel((min(x, right - 1), min(y, bottom - 1))))
             for x in range(int(left + column * wide), int(left + (column + 1) * wide))
             for y in range(int(top + row * high), int(top + (row + 1) * high))]
    free, occupied = kinds.count(FREE), kinds.count(OCCUPIED)
    if not free and not occupied:
        return UNKNOWN
    return OCCUPIED if occupied > free else FREE


def fill_unknown(cells):
    """Give every unknown cell the kind of the known cells beside it.

    This closes the lines between the regions. It also goes on outside
    Ukraine, where the panel draws nothing: so the table has fewer changes.
    """
    height, width = len(cells), len(cells[0])
    while any(UNKNOWN in row for row in cells):
        before = [row[:] for row in cells]
        for y in range(height):
            for x in range(width):
                if before[y][x] != UNKNOWN:
                    continue
                near = [before[b][a] for a, b in ((x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1))
                        if 0 <= a < width and 0 <= b < height]
                free, occupied = near.count(FREE), near.count(OCCUPIED)
                if free or occupied:
                    cells[y][x] = OCCUPIED if occupied > free else FREE


def read_map(path, regions):
    """The cells of the picture of VIINA, or None when it does not fit."""
    with Image.open(path) as picture:
        source = picture.convert("RGB")
    if source.size != MAP_SIZE:
        logger.error("{} has {} points, expected {}", path, source.size, MAP_SIZE)
        return None
    columns, rows = -(-regions.width // CELL), -(-regions.height // CELL)
    cells = [[read_cell(source, regions, x, y) for x in range(columns)]
             for y in range(rows)]
    known = sum(kind != UNKNOWN for row in cells for kind in row)
    land = sum(regions.getpixel((x * CELL, y * CELL)) != 0
               for y in range(rows) for x in range(columns))
    if known < land * MIN_MATCH:
        logger.error("{}: only {} of {} cells have a known colour", path, known, land)
        return None
    fill_unknown(cells)
    return cells


def save_asset(cells, date):
    """Keep the cells as a picture with two colours and the day of the data."""
    picture = Image.new("1", (len(cells[0]), len(cells)))
    picture.putdata([255 if kind == OCCUPIED else 0 for row in cells for kind in row])
    note = PngImagePlugin.PngInfo()
    note.add_text("Date", date)
    note.add_text("Source", "VIINA, https://github.com/zhukovyuri/VIINA, ODbL 1.0")
    picture.save(ASSET, pnginfo=note, optimize=True)


def changes_of(row):
    """The columns where a row changes between free and occupied."""
    return [x for x, value in enumerate(row)
            if value != (row[x - 1] if x else False)]


def make_header(regions):
    """The text of the header, made from the kept picture."""
    with Image.open(ASSET) as picture:
        date = picture.text["Date"]
        rows = [[picture.getpixel((x, y)) != 0 for x in range(picture.width)]
                for y in range(picture.height)]
    changes = [changes_of(row) for row in rows]
    left = max(0, len(rows[0]) - 256)   # a column takes one byte
    if any(row and row[0] < left for row in changes):
        raise ValueError("the occupied part is too wide for the table")
    runs = [number for row in changes for number in [len(row)] + [x - left for x in row]]
    logger.info("{} rows, {} bytes, data of {}", len(rows), len(runs), date)
    return TEMPLATE.format(date=date, width=regions.width, height=regions.height, cell=CELL,
                           left=left, rows=len(rows), changes=max(map(len, changes)),
                           runs=number_lines(runs))


def parse_args():
    """The options of the command line."""
    parser = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--map", type=Path, metavar="PNG",
                        help="new picture of VIINA (map_ctr_latest.png)")
    parser.add_argument("--date", type=datetime.date.fromisoformat,
                        help="day written on that picture, YYYY-MM-DD")
    parser.add_argument("--out", type=Path, default=HEADER,
                        help="header to write (default: %(default)s)")
    args = parser.parse_args()
    if bool(args.map) != bool(args.date):
        parser.error("--map and --date belong together")
    return args


def main():
    """Read the pictures and write the header. Returns the exit code."""
    args = parse_args()
    with Image.open(PICTURE) as picture:
        regions = picture.copy()
    if args.map:
        cells = read_map(args.map, regions)
        if cells is None:
            return 1
        save_asset(cells, args.date.isoformat())
    args.out.write_text(make_header(regions), encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
