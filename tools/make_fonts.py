#!/usr/bin/env python3
"""Make the smooth screen fonts (src/MiniSmoothFont.h) from a TrueType font.

The panel draws its large clock digits and some text with smooth
(anti-aliased) letters. They are stored in the firmware as small pictures,
one per character, with 16 levels of brightness per point (4 bits). Each
bitmap uses either packed nibbles or lossless run-length encoding. This
script draws those pictures from a font file and writes them as C arrays.

Run it again only when the font sizes or the character set change:

    python tools/make_fonts.py \\
        --font /usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf

The default font is DejaVu Sans Bold (free licence, see the note written
into the header). The script needs the "Pillow" and "loguru" packages:
pip install Pillow loguru
"""

import argparse
import sys
from pathlib import Path

from loguru import logger
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
OUTPUT = ROOT / "src" / "MiniSmoothFont.h"
DEFAULT_FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"

# The renderer keeps one screen row of a character in a small buffer of this
# many points, so no character may be wider (src/MiniSmoothText.cpp).
MAX_ADVANCE = 48
# Top bit of the existing glyph offset selects RLE; no extra glyph metadata.
RLE_FLAG = 1 << 31

DIGITS = "0123456789:-+ "
# The 38 px digits also show large values of the home server screen, such
# as "21.5" (src/MiniMode.cpp, widgetBigFont()), so they have a point too.
BIG_DIGITS = DIGITS + "."
# The largest clock needs no "+" or space (they would be too wide).
CLOCK_DIGITS = "0123456789:-"
# Latin, Ukrainian and Russian letters, digits and common signs.
TEXT = (
    "".join(chr(c) for c in range(0x20, 0x7F))
    + "".join(chr(c) for c in range(0x410, 0x450))
    + "ЁёЄєІіЇїҐґ·°’"
)

# (C name, size in pixels, characters). Sizes match the mock-up.
FONTS = [
    (
        "kSmoothHuge",
        68,
        CLOCK_DIGITS,
    ),  # main clock HH:MM without a second clock
    ("kSmoothClock", 56, DIGITS),  # main clock HH:MM
    ("kSmoothBig", 38, BIG_DIGITS),  # HH:MM:SS clock, power countdown, values
    ("kSmoothMid", 24, DIGITS),  # seconds, second clock time
    ("kSmoothCity", 24, TEXT),  # city name without a second clock
    ("kSmoothText", 17, TEXT),  # date, titles
    ("kSmoothSmall", 13, TEXT),  # city names, small labels
]


def parse_args():
    """Read the command line options."""
    parser = argparse.ArgumentParser(
        description="Make src/MiniSmoothFont.h (smooth screen fonts) "
        "from a TrueType font."
    )
    parser.add_argument(
        "--font",
        default=DEFAULT_FONT,
        help="TrueType font file (default: %(default)s)",
    )
    parser.add_argument(
        "--output",
        default=str(OUTPUT),
        help="header file to write (default: %(default)s)",
    )
    return parser.parse_args()


def glyph_picture(font, char):
    """Draw one character.

    Returns (width, height, x offset, y offset, advance, levels): the
    smallest box around the ink, where it sits relative to the top-left
    corner of the character cell, how far the next character starts, and
    the brightness (0..15) of each point of the box, row by row.
    """
    advance = round(font.getlength(char))
    left, top, right, bottom = font.getbbox(char, anchor="la")
    width, height = max(0, right - left), max(0, bottom - top)
    if width == 0 or height == 0:
        return 0, 0, 0, 0, advance, []
    image = Image.new("L", (width, height), 0)
    ImageDraw.Draw(image).text(
        (-left, -top), char, font=font, fill=255, anchor="la"
    )
    levels = [(value * 15 + 127) // 255 for value in image.tobytes()]
    return width, height, left, top, advance, levels


def trim_ink(width, height, dx, dy, levels):
    """Trim zero-coverage borders after quantization, keeping cell coordinates."""
    if not levels:
        return 0, 0, 0, 0, []
    mask = Image.frombytes("L", (width, height), bytes(levels))
    bounds = mask.getbbox()
    if bounds is None:
        return 0, 0, 0, 0, []
    left, top, right, bottom = bounds
    return (right - left, bottom - top, dx + left, dy + top,
            list(mask.crop(bounds).tobytes()))


def pack_levels(levels):
    """Pack brightness levels two per byte (first point in the high half)."""
    if len(levels) % 2:
        levels = levels + [0]
    return [(levels[i] << 4) | levels[i + 1] for i in range(0, len(levels), 2)]


def rle_levels(levels):
    """One byte per 1..16 identical pixels: level high, length-1 low."""
    data = []
    i = 0
    while i < len(levels):
        run = 1
        while (run < 16 and i + run < len(levels)
               and levels[i + run] == levels[i]):
            run += 1
        data.append((levels[i] << 4) | (run - 1))
        i += run
    return data


def encode_glyph(levels, offset):
    """Use RLE only where smaller than packed nibbles; preserve every pixel."""
    if not 0 <= offset < RLE_FLAG:
        raise ValueError("font bitmap offset exceeds 31 bits")
    raw = pack_levels(levels)
    runs = rle_levels(levels)
    if len(runs) < len(raw):
        return f"0x{offset | RLE_FLAG:08x}u", runs
    return str(offset), raw


def build_font(path, name, size, chars):
    """Return the C text of one font and its size in bytes."""
    font = ImageFont.truetype(path, size)
    ascent, descent = font.getmetrics()
    rows, data, offsets = [], [], {}
    ink_top, ink_bottom = ascent + descent, 0
    for char in sorted(set(chars)):
        width, height, dx, dy, advance, levels = glyph_picture(font, char)
        # Preserve the original redraw band, including cleared background.
        if height:
            ink_top, ink_bottom = min(ink_top, dy), max(
                ink_bottom, dy + height
            )
        if advance > MAX_ADVANCE:
            raise ValueError(
                f"{name}: '{char}' is {advance} points wide, "
                f"more than {MAX_ADVANCE}"
            )
        width, height, dx, dy, levels = trim_ink(width, height, dx, dy, levels)
        # The decoder uses the dimensions of each glyph. Identical rasters
        # can share an offset even when their advances and bearings differ.
        key = bytes(levels)
        if key not in offsets:
            offset, encoded = encode_glyph(levels, len(data))
            offsets[key] = offset
            data.extend(encoded)
        offset = offsets[key]
        rows.append(
            f"  {{0x{ord(char):04x}, {width}, {height}, {dx}, {dy}, "
            f"{advance}, {offset}}},"
        )
    lines = [
        f"// {name}: {size} px, {len(rows)} characters",
        f"static const SmoothGlyph {name}Glyphs[] PROGMEM = {{",
        *rows,
        "};",
        f"static const uint8_t {name}Bits[] PROGMEM = {{",
    ]
    lines += [
        "  " + ", ".join(f"0x{b:02x}" for b in data[i : i + 16]) + ","
        for i in range(0, len(data), 16)
    ]
    lines += [
        "};",
        f"static const SmoothFont {name} = "
        f"{{{name}Glyphs, {len(rows)}, {name}Bits, "
        f"{ascent + descent}, {ink_top}, {ink_bottom}}};",
        "",
    ]
    return "\n".join(lines), len(data) + 12 * len(rows)


HEADER = """\
// GENERATED FILE -- do not edit by hand. Made by tools/make_fonts.py.
//
// Smooth screen fonts: one small picture per character, 16 brightness
// levels per point, packed nibbles or runs. Offset bit 31 marks RLE.
// RLE byte: level in high nibble, run length minus one in low nibble.
// Drawn by MiniSmoothText.cpp and MiniGlyphPixels.h.
// Letter shapes: {font_name}. DejaVu fonts are free to use and to embed
// (Bitstream Vera / DejaVu licence, https://dejavu-fonts.github.io/License.html).
#pragma once
#include <stdint.h>
#ifdef ARDUINO
#include <Arduino.h>
#else
#define PROGMEM
#endif

// One character: its Unicode number, the box around its ink (width,
// height, offset from the top-left corner of the character cell), how far
// the next character starts, and where its points start in the bits table
// (offset bit 31 selects RLE; remaining bits are the byte offset).
struct SmoothGlyph {{
  uint16_t cp;
  uint8_t w, h;
  int8_t dx, dy;
  uint8_t advance;
  uint32_t offset;
}};

// A font: its characters (sorted by Unicode number), their points, the
// height of one line of text, and the rows of a line that any character
// touches (inkTop up to, not including, inkBottom). Only those rows are
// drawn, so text does not paint over things just above or below it.
struct SmoothFont {{
  const SmoothGlyph* glyphs;
  uint16_t count;
  const uint8_t* bits;
  uint8_t lineHeight, inkTop, inkBottom;
}};

"""


def main():
    """Write the header with every font from FONTS."""
    args = parse_args()
    if not Path(args.font).is_file():
        logger.error("Font file not found: {}", args.font)
        sys.exit(1)
    parts = [HEADER.format(font_name=Path(args.font).stem)]
    total = 0
    for name, size, chars in FONTS:
        text, size_bytes = build_font(args.font, name, size, chars)
        parts.append(text)
        total += size_bytes
        logger.info("{}: {} px, about {} bytes", name, size, size_bytes)
    Path(args.output).write_text(
        "\n".join(parts), encoding="utf-8", newline="\n"
    )
    logger.info(
        "Wrote {} (about {} KB of firmware)",
        args.output,
        round(total / 1024, 1),
    )


if __name__ == "__main__":
    main()
