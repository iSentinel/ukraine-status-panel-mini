#!/usr/bin/env python3
"""Checks the parts of the settings page that a build can leave out.

tools/gzip_webui.py cuts the lines between "@if FLAG" and "@endif" out of
the page of a build that sets FLAG to 0 (docs/WEB_PAGE_PARTS.md). These
tests check, without a browser and without a firmware build:
- which lines stay and which go, in the three comment styles;
- that a wrong marking (a part inside a part, a missing @endif) stops;
- how the flags of a build are read (only an explicit 0 turns a part off);
- that the real page has the parts named in the documentation, that the
  full page equals src/webui.h, and that a cut page is smaller;
- the page a build makes (made again after an edit, an old one removed);
- reading the flags of each variant from platformio.ini, and the check
  of the page inside a built image (tools/page_builds.py).
Run: python3 tests/test_page_parts.py
"""
import gzip
import shutil
import sys
import tempfile
import unittest
from unittest.mock import patch
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import gzip_webui as generator  # noqa: E402
import page_builds  # noqa: E402

# A made-up platformio.ini in the form the real one uses.
INI = """
[board_flags]
build_flags =
    ; a comment line
    -D USP_MINI_TARGETS=1
[env:full]
build_flags =
    ${board_flags.build_flags}
[env:noa]
extends = env:full
build_flags =
    ${env:full.build_flags}
    -D USP_MINI_A=0 ; inline comment
[env:noa_touch]
extends = env:noa
build_flags =
    ${env:noa.build_flags}
    -DUSP_MINI_B=0
[env:noa_copy]
extends = env:noa
[nopower_unflags]
build_unflags =
    -D USP_MINI_A
[env:a_back]
extends = env:noa_touch
build_unflags =
    ${nopower_unflags.build_unflags}
[env:a_back_child]
extends = env:a_back
build_flags =
    ${env:a_back.build_flags}
    -D USP_MINI_C=0
[env:src_flags]
extends = env:noa_touch
build_src_flags = -D USP_MINI_C=0
[env:exact_unflag]
extends = env:noa_touch
build_unflags = -DUSP_MINI_A=0
[env:src_off]
extends = env:full
build_src_flags =
    -iquote src
    -D USP_MINI_C=0
[env:src_back]
extends = env:src_off
build_src_flags =
    -iquote src
"""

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
        """Only a flag set to 0 by the build is off; a flag set twice to
        the same value is fine, to two values it stops."""
        flags = {"USP_MINI_A", "USP_MINI_B", "USP_MINI_C", "USP_MINI_D"}
        defines = [
            ("USP_MINI_A", "0"),
            ["USP_MINI_B", 0],
            "USP_MINI_C=0",
            ("USP_MINI_D", "1"),
            "USP_MINI_D=1",
            "USP_BOARD_C2",
        ]
        self.assertEqual(
            generator.flags_off(defines, flags),
            {"USP_MINI_A", "USP_MINI_B", "USP_MINI_C"},
        )
        self.assertEqual(generator.flags_off(["USP_MINI_A"], flags), set())
        with self.assertRaises(ValueError):
            generator.flags_off([("USP_MINI_A", "0"), ("USP_MINI_A", 1)], flags)
        # A macro that is not a page flag may be set twice.
        self.assertEqual(generator.flags_off(["X=1", "X=2"], flags), set())


class RealPage(unittest.TestCase):
    FLAGS = {"USP_MINI_AIDA64", "USP_MINI_ALERT_MAP", "USP_MINI_FUEL", "USP_MINI_FUEL_AVERAGE", "USP_MINI_HISTORY",
             "USP_MINI_HOME_DIAG", "USP_MINI_MQTT", "USP_MINI_MQTT_WIDGETS", "USP_MINI_SHELLY", "USP_MINI_WIDGETS", "USP_MINI_WORLD_CLOCK",
             "USP_MINI_POWER_TOTALS", "USP_MINI_POWER_STATS", "USP_MINI_POWER"}
    # Parts a page has only when the build sets their flag to 1.
    ONLY_WHEN_SET = {"USP_MINI_AIDA64", "USP_MINI_ALERT_MAP"}
    # Parts a page without the outage schedule leaves out too.
    POWER_PARTS = {"USP_MINI_POWER", "USP_MINI_SHELLY", "USP_MINI_POWER_TOTALS",
                   "USP_MINI_HOME_DIAG", "USP_MINI_POWER_STATS"}

    def test_power_takes_its_parts_along(self):
        """USP_MINI_POWER 0 alone also turns off the parts that need it,
        so no piece of the Power tab is left without its section."""
        self.assertEqual(generator.with_needed({"USP_MINI_POWER"}), self.POWER_PARTS)
        self.assertEqual(generator.with_needed({"USP_MINI_SHELLY"}), {"USP_MINI_SHELLY"})
        # The statistics need both the Power tab and the event history.
        self.assertEqual(generator.with_needed({"USP_MINI_HISTORY"}),
                         {"USP_MINI_HISTORY", "USP_MINI_POWER_STATS"})
        self.assertEqual(generator.flags_off(
            ["USP_MINI_POWER=0", "USP_MINI_AIDA64=1", "USP_MINI_ALERT_MAP=1"], self.FLAGS),
                         self.POWER_PARTS)
        page = generator.source("webui.html", {"USP_MINI_POWER"})
        self.assertEqual(page, generator.source("webui.html", self.POWER_PARTS))
        for gone in (b'id="powerSettings"', b'id="svitlobotSettings"', b'id="navPower"',
                     b'id="miniShellyCard"', b'id="planTodayHint"', b"powerLoadOperators",
                     b"function svitlobotSettings"):
            self.assertNotIn(gone, page)
        # The screen order rows stay on every page.
        for kept in (b'id="scrPowerBox"', b'id="scrSvitlobotBox"'):
            self.assertIn(kept, page)

    def test_marked_flags(self):
        """The parts documented in docs/WEB_PAGE_PARTS.md are marked."""
        self.assertEqual(generator.page_flags("webui.html"), self.FLAGS)
        doc = (ROOT / "docs/WEB_PAGE_PARTS.md").read_text(encoding="utf-8")
        for flag in self.FLAGS:
            self.assertIn(f"`{flag}`", doc)

    def test_cut_page_header(self):
        """Each flag off makes a smaller header with the same array name;
        the page with every part is the one in src/webui.h."""
        full = len(generator.compress(generator.source("webui.html")))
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


class BuildPage(unittest.TestCase):
    """The page a firmware build makes (gzip_webui.build_page())."""

    def setUp(self):
        self.original = generator.ROOT
        self.tmp = tempfile.TemporaryDirectory()
        generator.ROOT = Path(self.tmp.name)
        shutil.copytree(ROOT / "src", generator.ROOT / "src")
        self.out = generator.ROOT / "build" / generator.CUT_HEADER

    def tearDown(self):
        generator.ROOT = self.original
        self.tmp.cleanup()

    def page(self):
        """The page inside the header the build made."""
        return gzip.decompress(page_builds.header_blob(self.out))

    def test_made_again_and_removed(self):
        """An edit of the page or of an included file shows in the next
        build; a build with nothing off removes the old file."""
        folder = self.out.parent
        off = generator.build_page([("USP_MINI_FUEL", "0")], folder)
        self.assertEqual(off, {"USP_MINI_FUEL"} | RealPage.ONLY_WHEN_SET)
        self.assertNotIn(b"aidaCard", self.page())
        self.assertNotIn(b"cod-ab-ukr", self.page())
        self.assertEqual(self.page(), generator.source("webui.html", off))
        for name in ("webui.html", "web/sha256.js"):
            path = generator.ROOT / "src" / name
            path.write_bytes(path.read_bytes() + b"\n<!-- edited -->")
            generator.build_page(["USP_MINI_FUEL=0"], folder)
            self.assertEqual(self.page(), generator.source("webui.html", off))
        self.assertEqual(generator.build_page(
            ["USP_MINI_FUEL=1", "USP_MINI_AIDA64=1", "USP_MINI_ALERT_MAP=1"], folder), set())
        self.assertFalse(self.out.exists())


class Variants(unittest.TestCase):
    """Flags of each variant (tools/page_builds.py)."""

    def test_made_up_ini(self):
        """extends, ${env:...}, ${section...}, -D NAME and -DNAME, comments,
        build_unflags, build_src_flags."""
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "platformio.ini"
            path.write_text(INI, encoding="utf-8")
            ini = page_builds.read_ini(path)
        self.assertEqual(
            page_builds.defines(page_builds.build_flags(ini, "noa_touch")),
            ["USP_MINI_TARGETS=1", "USP_MINI_A=0", "USP_MINI_B=0"],
        )
        self.assertEqual(page_builds.build_flags(ini, "noa_copy"),
                         page_builds.build_flags(ini, "noa"))
        # build_src_flags come after build_flags.
        self.assertEqual(page_builds.effective_defines(ini, "src_flags"),
                         ["USP_MINI_TARGETS=1", "USP_MINI_A=0", "USP_MINI_B=0",
                          "USP_MINI_C=0"])
        # Taking a macro away with build_unflags, with or without a value,
        # own or inherited, did not work in real builds (CI of PR 71 and
        # PR 74), so the script refuses it instead of guessing.
        for variant in ("a_back", "a_back_child", "exact_unflag"):
            with self.subTest(variant=variant), self.assertRaises(ValueError):
                page_builds.effective_defines(ini, variant)
        # build_src_flags (PR 71): a flag of the panel sources counts, and
        # a variant that sets its own build_src_flags leaves it behind.
        self.assertEqual(page_builds.effective_defines(ini, "src_off"),
                         ["USP_MINI_TARGETS=1", "USP_MINI_C=0"])
        self.assertEqual(page_builds.effective_defines(ini, "src_back"),
                         ["USP_MINI_TARGETS=1"])

    def test_real_variants(self):
        """Every variant of platformio.ini is read; the sets to test hold
        the Shelly-less builds and the NM-TV touch build."""
        off = page_builds.variants_off()
        # The AIDA64 tab is in every Ultra panel build, in every SDC2
        # build (PR 300) and in no other build (the loader has no settings
        # page). The build for test runs gets the page with every part, as
        # the main Ultra build does.
        self.assertEqual(off.pop("usp_mini_ultra_soak"), set())
        for name, flags in off.items():
            self.assertEqual("USP_MINI_AIDA64" not in flags,
                             "_release" in name or "_sdc2" in name, name)
            # The alert map is only in the Ultra panel builds.
            self.assertEqual("USP_MINI_ALERT_MAP" not in flags,
                             "_release" in name, name)
        off = {k: v - RealPage.ONLY_WHEN_SET for k, v in off.items()}
        self.assertEqual(off["usp_mini_release"], set())
        self.assertEqual(off["usp_mini_nmtv_noshelly"],
                         {"USP_MINI_FUEL", "USP_MINI_FUEL_AVERAGE", "USP_MINI_HOME_DIAG",
                          "USP_MINI_MQTT", "USP_MINI_MQTT_WIDGETS", "USP_MINI_POWER_TOTALS",
                          "USP_MINI_SHELLY", "USP_MINI_WIDGETS"})
        # MQTT is off only next to the outage schedule: the NoPower builds
        # of the small boards do not set the flag.
        for board in ("c2", "nmtv"):
            self.assertIn("USP_MINI_MQTT", off[f"usp_mini_{board}_noshelly"])
            self.assertNotIn("USP_MINI_MQTT", off[f"usp_mini_{board}_nopower"])
        for name in off:
            if ("_release" in name or "_pro" in name or "_sdc2" in name
                    or name.endswith("_loader")):
                self.assertNotIn("USP_MINI_MQTT", off[name], name)
        # SDC2 has every part except Shelly and, in the main build, the
        # Formula 1 screen, which has no part of the page (PR 300).
        self.assertEqual(off["usp_mini_sdc2_noshelly"], {"USP_MINI_SHELLY"})
        self.assertEqual(off["usp_mini_sdc2_nopower"], RealPage.POWER_PARTS)
        # The C2 builds have no home server screen; the touch build keeps
        # it (PR 77).
        self.assertEqual(off["usp_mini_c2_noshelly"],
                         {"USP_MINI_MQTT", "USP_MINI_MQTT_WIDGETS", "USP_MINI_SHELLY",
                          "USP_MINI_WIDGETS"})
        # Home server values over MQTT on Ultra, Pro and SDC2 (issue 108,
        # PR 300), not on C2.
        self.assertEqual(off["usp_mini_c2_nopower"],
                         RealPage.POWER_PARTS | {"USP_MINI_MQTT_WIDGETS", "USP_MINI_WIDGETS"})
        for name in off:
            if "_release" in name or "_pro" in name or "_sdc2" in name:
                self.assertNotIn("USP_MINI_MQTT_WIDGETS", off[name], name)
        for board in ("release", "sdc2", "c2", "nmtv", "pro"):
            self.assertLessEqual(RealPage.POWER_PARTS, off[f"usp_mini_{board}_nopower"])
            self.assertNotIn("USP_MINI_POWER", off[f"usp_mini_{board}_noshelly"])
        self.assertEqual(off["usp_mini_release_nopower"], RealPage.POWER_PARTS)
        self.assertEqual(off["usp_mini_nmtv_nopower_touch"],
                         RealPage.FLAGS - RealPage.ONLY_WHEN_SET - {"USP_MINI_WIDGETS", "USP_MINI_HISTORY"})
        self.assertIn(frozenset({"USP_MINI_SHELLY"}), page_builds.flag_sets())
        self.assertIn(frozenset({"USP_MINI_SHELLY"} | RealPage.ONLY_WHEN_SET), page_builds.flag_sets())
        self.assertNotIn(frozenset(), page_builds.flag_sets())

    def test_check_image(self):
        """The right page inside the image passes; a missing page, another
        page or an old page file of a full build is found."""
        with tempfile.TemporaryDirectory() as tmp:
            build = Path(tmp)
            image = build / "firmware.bin"
            variant = "usp_mini_nmtv_nopower_touch"
            off = page_builds.variants_off()[variant]
            generator.build_page([(f, "0") for f in off], build / "webui")
            blob = page_builds.header_blob(build / "webui" / generator.CUT_HEADER)
            image.write_bytes(b"code" + blob + b"more")
            self.assertEqual(page_builds.check_image(variant, image, build), [])
            image.write_bytes(b"code")
            self.assertEqual(len(page_builds.check_image(variant, image, build)), 1)
            with patch.object(page_builds, "variants_off", return_value={"usp_mini_release": set()}):
                full = page_builds.header_blob(ROOT / "src/webui.h")
                image.write_bytes(full)
                self.assertEqual(len(page_builds.check_image("usp_mini_release", image, build)), 1)
                # The same build folder built again as a full build (cut -> full):
                # the build removes the old page file, and the check passes.
                generator.build_page(["USP_MINI_AIDA64=1", "USP_MINI_ALERT_MAP=1"],
                                     build / "webui")
                self.assertFalse((build / "webui" / generator.CUT_HEADER).exists())
                self.assertEqual(page_builds.check_image("usp_mini_release", image, build), [])


if __name__ == "__main__":
    unittest.main(verbosity=2)
