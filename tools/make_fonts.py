#!/usr/bin/env python3
"""Make the smooth screen fonts (src/MiniSmoothFont.h) from a TrueType font.

The panel draws its large clock digits and some text with smooth
(anti-aliased) letters. They are stored in the firmware as small pictures,
one per character, with 16 levels of brightness per point (4 bits). This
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


def pack_levels(levels):
    """Encode 0 and 15 with a run length minus one, other levels literally."""
    tokens = []
    i = 0
    while i < len(levels):
        value = levels[i]
        tokens.append(value)
        i += 1
        if value in (0, 15):
            start = i
            while i < min(start + 15, len(levels)) and levels[i] == value:
                i += 1
            tokens.append(i - start)
    levels = tokens
    if len(levels) % 2:
        levels = levels + [0]
    return [(levels[i] << 4) | levels[i + 1] for i in range(0, len(levels), 2)]


def trim_glyph(width, height, dx, dy, levels):
    """Remove zero borders after quantization, preserving placement and advance."""
    if not levels:
        return width, height, dx, dy, levels
    image = Image.frombytes("L", (width, height), bytes(levels))
    bounds = image.getbbox()
    if not bounds:
        return 0, 0, 0, 0, []
    left, top, right, bottom = bounds
    # The packed horizontal bearing is signed and four bits wide.
    left = min(left, 7 - dx)
    cropped = image.crop((left, top, right, bottom))
    return cropped.width, cropped.height, dx + left, dy + top, cropped.tobytes()


def pack_images(images):
    """Share contained images and join matching suffixes and prefixes."""
    chunks = sorted(set(images), key=lambda data: (-len(data), data))
    pool = []
    for data in chunks:
        if data and not any(data in other for other in pool):
            pool.append(data)
    # Only equal bytes may overlap. Leave each glyph byte-aligned.
    for length in range(max(map(len, pool), default=0) - 1, 0, -1):
        starts = {}
        for i, data in enumerate(pool):
            if len(data) > length:
                starts.setdefault(data[:length], []).append(i)
        for i, data in enumerate(pool):
            while len(data) > length:
                matches = starts.get(data[-length:], ())
                j = next((k for k in matches if k != i and pool[k]), None)
                if j is None:
                    break
                data += pool[j][length:]
                pool[i], pool[j] = data, b""
    return b"".join(pool)


def build_font(path, name, size, chars, bits_name, codes):
    """Collect glyph metrics and images before assigning shared offsets."""
    font = ImageFont.truetype(path, size)
    ascent, descent = font.getmetrics()
    rows = []
    ink_top, ink_bottom = ascent + descent, 0
    ordered = "".join(sorted(set(chars)))
    clock_start = ordered.find("0123456789:")
    if clock_start >= 31:
        clock_start = -1  # Fall back to binary search.
    dense = ordered == "".join(sorted(set(TEXT)))
    for char in ordered:
        width, height, dx, dy, advance, levels = glyph_picture(font, char)
        if height:
            ink_top, ink_bottom = min(ink_top, dy), max(
                ink_bottom, dy + height
            )
        if advance > MAX_ADVANCE:
            raise ValueError(
                f"{name}: '{char}' is {advance} points wide, "
                f"more than {MAX_ADVANCE}"
            )
        # Keep the original line bounds for background clearing.
        width, height, dx, dy, levels = trim_glyph(width, height, dx, dy, levels)
        if not (0 <= width < 64 and 0 <= height < 64 and -8 <= dx < 8
                and -128 <= dy < 128):
            raise ValueError(f"{name}: '{char}' exceeds the packed glyph bounds")
        packed = bytes(pack_levels(levels))
        rows.append((width, height, dx, dy, advance, packed))
    if not (0 < len(rows) <= 255 and 0 <= ink_top <= 15
            and 0 <= ink_bottom <= ascent + descent <= 127):
        raise ValueError(f"{name}: font descriptor exceeds packed bounds")
    descriptor = (
        f"static const SmoothFont {name} = "
        f"{{{name}Glyphs, {codes}, {bits_name}, {len(rows)}, "
        f"{ascent + descent}, {ink_top}, {ink_bottom}, "
        f"{clock_start + 1}, {int(dense)}}};"
    )
    return rows, descriptor


def build_size(path, size, fonts, codes):
    """Emit each image as a contiguous slice of the shared byte pool."""
    bits_name = f"kSmoothBits{size}"
    groups = []
    for name, chars in fonts:
        rows, descriptor = build_font(path, name, size, chars, bits_name, codes[chars])
        groups.append((name, rows, descriptor))
    data = pack_images(row[-1] for _, rows, _ in groups for row in rows)
    if len(data) > 65535:
        raise ValueError(f"{size} px: compressed offsets exceed 16 bits")
    tables = []
    metrics = 0
    for name, rows, descriptor in groups:
        tables.append(f"// {name}: {size} px, {len(rows)} characters")
        tables.append(f"static const SmoothGlyph {name}Glyphs[] PROGMEM = {{")
        for w, h, dx, dy, advance, packed in rows:
            offset = data.index(packed)
            tables.append(f"  {{{w}, {h}, {dx}, {dy}, {advance}, {offset}}},")
        tables.extend(["};", descriptor, ""])
        metrics += 6 * len(rows)
    lines = [f"static const uint8_t {bits_name}[] PROGMEM = {{"]
    for i in range(0, len(data), 16):
        lines.append("  " + ", ".join(f"0x{b:02x}" for b in data[i : i + 16]) + ",")
    lines.extend(["};", "", *tables])
    return "\n".join(lines), len(data) + metrics


HEADER = """\
// GENERATED FILE -- do not edit by hand. Made by tools/make_fonts.py.
//
// Smooth screen fonts: one small picture per character, 16 brightness
// levels per point, with runs of 0 and 15. Drawn by MiniSmoothText.cpp.
// Letter shapes: {font_name}. DejaVu fonts are free to use and to embed
// (Bitstream Vera / DejaVu licence, https://dejavu-fonts.github.io/License.html).
#pragma once
#include <stdint.h>
#ifdef ARDUINO
#include <Arduino.h>
#else
#define PROGMEM
#endif

// One character: the box around its ink (width,
// height, offset from the top-left corner of the character cell), how far
// the next character starts, and where its points start in the bits table.
struct SmoothGlyph {{
  uint16_t w : 6;
  uint16_t h : 6;
  int16_t dx : 4;
  int8_t dy;
  uint8_t advance;
  uint16_t offset;
}};
static_assert(sizeof(SmoothGlyph) == 6, "Unexpected glyph layout");

// A font: its characters (sorted by Unicode number), their points, the
// height of one line of text, and the rows of a line that any character
// touches (inkTop up to, not including, inkBottom). Only those rows are
// drawn, so text does not paint over things just above or below it.
struct SmoothFont {{
  const SmoothGlyph* glyphs;
  const uint16_t* codes;
  const uint8_t* bits;
  // Keep all metadata in one word alongside the three pointers.
  uint32_t count : 8;
  uint32_t lineHeight : 7;
  uint32_t inkTop : 4;
  uint32_t inkBottom : 7;
  uint32_t clockStartPlusOne : 5;  // One-based index of "0123456789:", or zero.
  uint32_t denseText : 1;  // Shares the generated ASCII and Cyrillic ranges.
}};

"""


def main():
    """Write the header with every font from FONTS."""
    args = parse_args()
    if not Path(args.font).is_file():
        logger.error("Font file not found: {}", args.font)
        sys.exit(1)
    parts = [HEADER.format(font_name=Path(args.font).stem)]
    ordered = "".join(sorted(set(TEXT)))
    ascii_chars = "".join(map(chr, range(32, 127)))
    cyrillic = "".join(map(chr, range(0x410, 0x450)))
    if not ordered.startswith(ascii_chars) or cyrillic not in ordered:
        raise ValueError("TEXT must contain both direct lookup ranges")
    parts.append(f"constexpr int kSmoothCyrillicStart = {ordered.index(cyrillic)};")
    total = 0
    by_size, codes = {}, {}
    for name, _, chars in FONTS:
        if chars in codes:
            continue
        codes[chars] = name + "Codes"
        values = [f"0x{ord(c):04x}" for c in sorted(set(chars))]
        parts.append(f"static const uint16_t {codes[chars]}[] PROGMEM = {{")
        for i in range(0, len(values), 12):
            parts.append("  " + ", ".join(values[i : i + 12]) + ",")
        parts.append("};\n")
        total += 2 * len(values)
    for name, size, chars in FONTS:
        by_size.setdefault(size, []).append((name, chars))
    for size, fonts in by_size.items():
        text, size_bytes = build_size(args.font, size, fonts, codes)
        parts.append(text)
        total += size_bytes
        logger.info("{} px fonts: about {} bytes", size, size_bytes)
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
