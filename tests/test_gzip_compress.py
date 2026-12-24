#!/usr/bin/env python3
"""Checks how tools/gzip_webui.py compresses the web pages.

The pages are compressed with Zopfli when the "zopfli" package is
installed, otherwise with zlib (issue #86). These tests check, without a
firmware build:
- that both ways give gzip bytes that unpack to the page exactly;
- that the bytes are the same on every run (the headers stay unchanged);
- that the fallback without Zopfli is the zlib result of before;
- that Zopfli is not larger than zlib on the real settings page;
- that the committed headers are no larger than zlib would make them.
The Zopfli tests are skipped when the package is missing.
Run: python3 tests/test_gzip_compress.py
"""
import gzip
import sys
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import gzip_webui as generator  # noqa: E402
import page_builds  # noqa: E402

HAVE_ZOPFLI = generator.zopfli_gzip is not None


def zlib_bytes(raw):
    """The gzip bytes the script made before Zopfli (zlib, level 9)."""
    return gzip.compress(raw, compresslevel=9, mtime=0)


class Compress(unittest.TestCase):
    """compress() with and without Zopfli."""

    @classmethod
    def setUpClass(cls):
        # The real settings page, as the panel serves it
        cls.page = generator.source("webui.html")

    def test_fallback_is_zlib(self):
        """Without Zopfli the bytes are exactly the zlib bytes of before."""
        with mock.patch.object(generator, "zopfli_gzip", None):
            self.assertEqual(generator.compress(self.page), zlib_bytes(self.page))

    def test_round_trip_and_same_bytes(self):
        """The bytes unpack to the page and do not change between runs."""
        first = generator.compress(self.page)
        self.assertEqual(gzip.decompress(first), self.page)
        self.assertEqual(generator.compress(self.page), first)
        # Gzip header: magic bytes, deflate, and time 0 (bytes 4 to 7)
        self.assertEqual(first[:3], b"\x1f\x8b\x08")
        self.assertEqual(first[4:8], b"\x00\x00\x00\x00")

    def test_small_and_empty_pages(self):
        """Tiny inputs work too (no special case for short data)."""
        for raw in (b"", b"a", b"<p>" * 100):
            with self.subTest(size=len(raw)):
                self.assertEqual(gzip.decompress(generator.compress(raw)), raw)

    @unittest.skipUnless(HAVE_ZOPFLI, "zopfli is not installed")
    def test_zopfli_is_smaller(self):
        """On the settings page Zopfli saves at least 2 KB against zlib."""
        saved = len(zlib_bytes(self.page)) - len(generator.compress(self.page))
        self.assertGreaterEqual(saved, 2048)

    @unittest.skipUnless(HAVE_ZOPFLI, "zopfli is not installed")
    def test_committed_headers_use_zopfli(self):
        """src/webui.h and the loader page hold the smaller bytes: a header
        regenerated without Zopfli by mistake fails here."""
        for src, out, _, _ in generator.FILES:
            with self.subTest(header=out):
                blob = page_builds.header_blob(ROOT / "src" / out)
                raw = generator.source(src)
                self.assertEqual(gzip.decompress(blob), raw)
                self.assertLess(len(blob), len(zlib_bytes(raw)))


if __name__ == "__main__":
    unittest.main()
