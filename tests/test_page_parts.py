#!/usr/bin/env python3
"""Checks the parts of the settings page that a build can leave out.

tools/gzip_webui.py cuts the lines between "@if FLAG" and "@endif" out of
the page of a build that sets FLAG to 0 (docs/WEB_PAGE_PARTS.md). These
tests check, without a browser and without a firmware build:
- which lines stay and which go, in the three comment styles;
- that a wrong marking (a part inside a part, a missing @endif) stops;
- how the flags of a build are read (only an explicit 0 turns a part off);
- that the real page has the parts named in the documentation, that the
  full page equals src/webui.h, and that a cut page is smaller.
Run: python3 tests/test_page_parts.py
"""
import gzip
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import gzip_webui as generator  # noqa: E402

# A made-up page with one part in each comment style.
PAGE = (
    b"<style>\n/*@if USP_MINI_A*/\n.a{}\n/*@endif*/\n.b{}\n</style>\n"
    b"  <!--@if USP_MINI_A-->\n<div>A</div>\n  <!--@endif-->\n"
    b"<script>\n//@if USP_MINI_B\nvar b=1;\n//@endif\nvar c=1;\n</script>"
)


class CutParts(unittest.TestCase):
    def test_nothing_off_keeps_every_part(self):
        """Without flags off only the marker lines go."""
        self.assertEqual(
            generator.without_parts("page", PAGE, set()),
            b"<style>\n.a{}\n.b{}\n</style>\n<div>A</div>\n"
            b"<script>\nvar b=1;\nvar c=1;\n</script>",
        )

    def test_flag_off_cuts_its_parts_only(self):
        """USP_MINI_A off: its style and HTML go, the script of B stays."""
        self.assertEqual(
            generator.without_parts("page", PAGE, {"USP_MINI_A"}),
            b"<style>\n.b{}\n</style>\n<script>\nvar b=1;\nvar c=1;\n</script>",
        )

    def test_wrong_marking_stops(self):
        """A part inside a part, a lone @endif or a missing @endif."""
        cases = [
            b"//@if USP_MINI_A\n//@if USP_MINI_B\n//@endif\n//@endif\n",
            b"x\n//@endif\n",
            b"//@if USP_MINI_A\nx\n",
        ]
        for page in cases:
            with self.subTest(page=page), self.assertRaises(ValueError):
                generator.without_parts("page", page, set())

    def test_flags_of_a_build(self):
        """Only a flag set to 0 by the build is off; the last value counts."""
        flags = {"USP_MINI_A", "USP_MINI_B", "USP_MINI_C", "USP_MINI_D"}
        defines = [
            ("USP_MINI_A", "0"),
            ["USP_MINI_B", 0],
            "USP_MINI_C=0",
            ("USP_MINI_D", "0"),
            ("USP_MINI_D", "1"),
            "USP_BOARD_C2",
        ]
        self.assertEqual(
            generator.flags_off(defines, flags),
            {"USP_MINI_A", "USP_MINI_B", "USP_MINI_C"},
        )
        self.assertEqual(generator.flags_off(["USP_MINI_A"], flags), set())


class RealPage(unittest.TestCase):
    FLAGS = {"USP_MINI_FUEL", "USP_MINI_SHELLY", "USP_MINI_WORLD_CLOCK"}

    def test_marked_flags(self):
        """The parts documented in docs/WEB_PAGE_PARTS.md are marked."""
        self.assertEqual(generator.page_flags("webui.html"), self.FLAGS)
        doc = (ROOT / "docs/WEB_PAGE_PARTS.md").read_text(encoding="utf-8")
        for flag in self.FLAGS:
            self.assertIn(f"`{flag}`", doc)

    def test_cut_page_header(self):
        """Each flag off makes a smaller header with the same array name;
        the page with every part is the one in src/webui.h."""
        full = len(gzip.compress(generator.source("webui.html"), 9, mtime=0))
        with tempfile.TemporaryDirectory() as tmp:
            for flag in sorted(self.FLAGS):
                with self.subTest(flag=flag):
                    out = Path(tmp) / flag / "webui_cut.h"
                    size = generator.page_header(out, {flag})
                    self.assertLess(size, full)
                    text = out.read_text(encoding="utf-8")
                    self.assertIn("WEBUI_HTML_GZ[] PROGMEM", text)
                    self.assertIn(f"without the parts of: {flag}", text)
        self.assertEqual(generator.check(), 0)


if __name__ == "__main__":
    unittest.main(verbosity=2)
