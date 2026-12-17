#!/usr/bin/env python3
"""Checks of the PNG reader of the screen picture test (tests/test_screens.py).

A damaged reference picture must be refused, never read as a good one:
otherwise a broken file in tests/screens/ could let a changed screen pass.
Each case below damages a good picture in one way and expects a refusal;
the first case checks that a good picture comes back unchanged.

Run: python3 tests/test_screen_png.py   (needs loguru: pip install loguru)
"""
import struct
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_screens import (  # noqa: E402  (the path is set just above)
    HEIGHT, PNG_HEADER, PNG_SIGNATURE, WIDTH, png_chunk, read_png, write_png,
)

# A picture whose points all differ from their neighbours.
PICTURE = b"".join(
    bytes((x % 256, y % 256, (x ^ y) % 256))
    for y in range(HEIGHT) for x in range(WIDTH)
)


def png_of(rows):
    """A PNG file with our header and these `rows` (with their row bytes)."""
    return (PNG_SIGNATURE + png_chunk(b"IHDR", PNG_HEADER)
            + png_chunk(b"IDAT", zlib.compress(rows))
            + png_chunk(b"IEND", b""))


class ReadPngTests(unittest.TestCase):
    """read_png() gives back a good picture and refuses damaged ones."""

    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.path = Path(self.folder.name) / "picture.png"
        write_png(self.path, PICTURE)
        self.good = self.path.read_bytes()

    def tearDown(self):
        self.folder.cleanup()

    def refused(self, data):
        """True when read_png() refuses a file holding `data`."""
        self.path.write_bytes(data)
        with self.assertRaises((ValueError, zlib.error)):
            read_png(self.path)

    def test_good_picture_comes_back(self):
        self.assertEqual(read_png(self.path), PICTURE)

    def test_end_part_missing(self):
        self.refused(self.good[:-12])   # IEND left out

    def test_last_check_sum_and_end_missing(self):
        self.refused(self.good[:-16])   # IDAT check sum and IEND left out

    def test_header_check_sum_wrong(self):
        data = bytearray(self.good)
        data[29] ^= 1   # first byte of the IHDR check sum
        self.refused(bytes(data))

    def test_picture_check_sum_wrong(self):
        data = bytearray(self.good)
        data[-13] ^= 1   # last byte of the IDAT check sum
        self.refused(bytes(data))

    def test_data_after_the_end(self):
        self.refused(self.good + b"\0")

    def test_part_longer_than_the_file(self):
        data = bytearray(self.good)
        data[33:37] = struct.pack(">I", 1 << 30)   # length of the IDAT part
        self.refused(bytes(data))

    def test_second_header(self):
        header = png_chunk(b"IHDR", PNG_HEADER)
        at = len(PNG_SIGNATURE) + len(header)
        self.refused(self.good[:at] + header + self.good[at:])

    def test_end_part_with_data(self):
        self.refused(self.good[:-12] + png_chunk(b"IEND", b"\0"))

    def test_more_rows_than_the_picture(self):
        row = b"\0" + bytes(WIDTH * 3)
        self.refused(png_of(row * (HEIGHT + 1)))

    def test_fewer_rows_than_the_picture(self):
        row = b"\0" + bytes(WIDTH * 3)
        self.refused(png_of(row * (HEIGHT - 1)))

    def test_row_with_a_filter(self):
        row = b"\0" + bytes(WIDTH * 3)
        self.refused(png_of(b"\1" + row[1:] + row * (HEIGHT - 1)))


if __name__ == "__main__":
    unittest.main()
