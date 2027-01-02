#!/usr/bin/env python3
"""Make the letters of the 480 x 480 screen (src/MiniOutlineFont.h).

The large screen shows texts in many sizes. So the firmware does not keep
pictures of the letters, as src/MiniSmoothFont.h does, but their outlines:
closed lines of short straight parts. src/MiniOutline.cpp fills them in the
size that is asked for.

Run it again only when the fonts or the characters change:

    python3 tools/make_outline_font.py
    python3 tools/make_outline_font.py --help

Fonts: DejaVu Sans Bold for all texts, and Bebas Neue
(assets/fonts/BebasNeue-Regular.ttf) for the digits of the flip clock. Both
are free to use and to embed.

Needs: Python 3.8+, fonttools, loguru and Pillow
(pip install fonttools loguru pillow).
"""

import argparse
import sys
from pathlib import Path

from fontTools.pens.recordingPen import DecomposingRecordingPen
from fontTools.ttLib import TTFont
from loguru import logger

from make_fonts import DEFAULT_FONT, TEXT

ROOT = Path(__file__).resolve().parent.parent
OUTPUT = ROOT / "src" / "MiniOutlineFont.h"
FLIP_FONT = ROOT / "assets" / "fonts" / "BebasNeue-Regular.ttf"
# A straight part may leave the real curve by this share of the letter size:
# a tenth of a point in the largest text.
TOLERANCE = 1 / 1400
LINE_LENGTH = 100   # length of the lines with numbers in the header

HEADER = """\
// GENERATED FILE -- do not edit by hand. Made by tools/make_outline_font.py.
//
// Outlines of the letters for the 480 x 480 screen (MiniOutline.h).
// Text: DejaVu Sans Bold, free to use and to embed (Bitstream Vera / DejaVu
// licence, https://dejavu-fonts.github.io/License.html).
// Digits of the flip clock: Bebas Neue, Copyright (c) 2010 Dharma Type, SIL
// Open Font License 1.1, assets/fonts/BebasNeue-OFL.txt.
#pragma once
#include "MiniOutline.h"

namespace uspmini {
"""


def parse_args():
    """Read the command line options."""
    parser = argparse.ArgumentParser(
        description="Make src/MiniOutlineFont.h from two TrueType fonts.")
    parser.add_argument("--font", default=DEFAULT_FONT,
                        help="font of the texts (default: %(default)s)")
    parser.add_argument("--flip-font", default=str(FLIP_FONT),
                        help="font of the flip clock (default: %(default)s)")
    parser.add_argument("--output", default=str(OUTPUT),
                        help="header file to write (default: %(default)s)")
    return parser.parse_args()


def curve_points(start, control, end, tolerance):
    """Points of a quadratic curve after `start`, the last one is `end`."""
    # The farthest place of the curve from a straight line is its middle.
    bend = max(abs(start[i] - 2 * control[i] + end[i]) for i in (0, 1)) / 4
    parts = max(1, int((bend / tolerance) ** 0.5 + 0.999))
    points = []
    for step in range(1, parts + 1):
        t = step / parts
        points.append(tuple(
            round((1 - t) ** 2 * start[i] + 2 * t * (1 - t) * control[i] + t * t * end[i])
            for i in (0, 1)))
    return points


def contours(glyphs, name, tolerance):
    """The closed lines of one letter, each a list of points."""
    pen = DecomposingRecordingPen(glyphs)
    glyphs[name].draw(pen)
    lines = []
    for action, places in pen.value:
        if action == "moveTo":
            lines.append([places[0]])
        elif action == "lineTo":
            lines[-1].append(places[0])
        elif action == "qCurveTo":
            line = lines[-1]
            # Two control points in a row have a hidden point between them.
            for i, control in enumerate(places[:-1]):
                last = i == len(places) - 2
                end = places[-1] if last else tuple(
                    (control[k] + places[i + 1][k]) / 2 for k in (0, 1))
                line.extend(curve_points(line[-1], control, end, tolerance))
        elif action != "closePath":
            raise ValueError(f"{name}: {action} is not known")
    return lines


def rows(values):
    """Numbers as lines of C code."""
    lines, line = [], " "
    for value in values:
        if len(line) + len(value) + 2 > LINE_LENGTH:
            lines.append(line)
            line = " "
        line += f" {value},"
    return "\n".join(lines + [line])


def font_code(name, path, chars):
    """The C arrays of one font."""
    font = TTFont(path)
    glyphs, names, em = font.getGlyphSet(), font.getBestCmap(), font["head"].unitsPerEm
    points, ends, letters = [], [], []
    for char in sorted(set(chars)):
        glyph = names[ord(char)]
        first = len(ends)
        for line in contours(glyphs, glyph, em * TOLERANCE):
            points += line
            ends.append(len(points))
        letters.append(f"{{0x{ord(char):04x},{glyphs[glyph].width},{first},{len(ends) - first}}}")
    logger.info("{}: {} letters, {} points, {} bytes", name, len(letters), len(points),
                4 * len(points) + 2 * len(ends) + 8 * len(letters))
    assert len(points) < 65536
    line = font["hhea"]
    return (f"static const int16_t {name}Points[][2] = {{\n"
            f"{rows([f'{{{round(x)},{round(y)}}}' for x, y in points])}\n}};\n"
            f"static const uint16_t {name}Ends[] = {{\n{rows(map(str, ends))}\n}};\n"
            f"static const OutlineLetter {name}Letters[] = {{\n{rows(letters)}\n}};\n"
            f"static const OutlineFont {name} = {{{name}Points, {name}Ends, {name}Letters, "
            f"{len(letters)}, {em}, {line.ascent}, {line.descent}}};\n")


def main():
    """Write the header with both fonts."""
    args = parse_args()
    code = HEADER + "\n".join([
        font_code("kOutlineText", args.font, TEXT + "€"),
        font_code("kOutlineFlip", args.flip_font, "0123456789-"),
    ]) + "}  // namespace uspmini\n"
    Path(args.output).write_text(code, encoding="utf-8")
    logger.success("written {}", args.output)


if __name__ == "__main__":
    sys.exit(main())
