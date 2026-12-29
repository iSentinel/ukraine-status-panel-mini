#!/usr/bin/env python3
"""Compare lossless glyph codes on the committed font, without regenerating it.

Use the existing packer (requires Pillow and loguru). Each symbol is a brightness value
in its high nibble and a repeat count minus one in its low nibble. Only black
and solid ink have runs. A table per pool gives 14 common symbols one
nibble each. The two remaining prefixes plus a nibble cover the other 32 symbols.
"""
import argparse
from collections import Counter
from pathlib import Path
import re

from make_fonts import pack_images, pack_levels

HEADER = Path(__file__).resolve().parents[1] / "src" / "MiniSmoothFont.h"


def pools(source):
    """Read the actual byte arrays and group glyphs by shared bitmap pool."""
    arrays = dict(re.findall(r"(kSmooth\w+)\[\] PROGMEM = \{(.*?)\};", source, re.S))
    fonts = re.findall(r"SmoothFont kSmooth\w+ = \{(\w+), \w+, (\w+), (\d+),", source)
    groups = {}
    for font, name, count in fonts:
        rows = re.findall(r"\{([^}]+)\}", arrays[font])
        if len(rows) != int(count):
            raise ValueError("Unexpected glyph count")
        groups.setdefault(name, []).extend(tuple(map(int, r.split(","))) for r in rows)
    if not groups or set(groups) != {s for s in arrays if s.startswith("kSmoothBits")}:
        raise ValueError("Unsupported font data")
    for name, rows in groups.items():
        yield name, bytes.fromhex(arrays[name].replace("0x", "").replace(",", " ")), rows


def nibbles(data):
    """Read high nibble first, as in SmoothReader."""
    for value in data:
        yield value >> 4
        yield value & 15


def read(bits, row, table=None):
    """Recover the complete token stream for exactly one glyph."""
    width, height, _, _, _, offset = row
    stream = nibbles(memoryview(bits)[offset:])
    left = width * height
    tokens = []
    while left:
        code = next(stream)
        if table is None:
            repeat = next(stream) if code in (0, 15) else 0
            token = code * 16 + repeat
        else:
            rank = code if code < 14 else 14 + (code - 14) * 16 + next(stream)
            token = table[rank]
        tokens.append(token)
        left -= 1 + (token & 15)
        if left < 0:
            raise ValueError("Glyph overrun")
    return bytes(tokens)


def encode(tokens, ranks):
    """Encode independent, byte-aligned glyphs."""
    data = []
    for token in tokens:
        rank = ranks[token]
        if rank < 14:
            data.append(rank)
        else:
            data.extend((14 + (rank - 14) // 16, (rank - 14) % 16))
    if len(data) % 2:
        data.append(0)
    return bytes(a * 16 + b for a, b in zip(data[::2], data[1::2]))


def original(tokens):
    """Recreate image bytes with the project generator to check the baseline."""
    levels = [t >> 4 for t in tokens for _ in range(1 + (t & 15))]
    return bytes(pack_levels(levels))


def measure():
    """Repack all shared pools, checking original bytes and candidate runs."""
    groups = list(pools(HEADER.read_text(encoding="utf-8")))
    before = after = glyphs = 0
    for name, bits, rows in groups:
        runs = [read(bits, row) for row in rows]
        if pack_images(original(r) for r in runs) != bits:
            raise ValueError("Baseline mismatch in " + name)
        counts = Counter(t for r in set(runs) for t in r)
        table = sorted(counts, key=lambda t: (-counts[t], t))
        ranks = {value: i for i, value in enumerate(table)}
        images = [encode(tokens, ranks) for tokens in runs]
        pool = pack_images(images)
        for row, tokens, image in zip(rows, runs, images):
            if read(pool, (*row[:-1], pool.index(image)), table) != tokens:
                raise ValueError("Run mismatch in " + name)
        print(f"{name} {len(bits)} -> {len(pool)} B plus table")
        before += len(bits)
        after += len(pool)
        glyphs += len(rows)
    tables = 46 * len(groups)  # Fixed stride, including unused entries.
    print(f"PASS {glyphs} glyphs, {before} -> {after} B + {tables} B tables")
    print(f"Payload saving {before - after - tables} B before code and alignment")


if __name__ == "__main__":
    argparse.ArgumentParser(description=__doc__).parse_args()
    measure()
