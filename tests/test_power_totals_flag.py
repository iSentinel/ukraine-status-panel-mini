#!/usr/bin/env python3
"""Check which builds have today's power totals (USP_MINI_POWER_TOTALS).

The totals on the "Plan vs actual" Power screen do not fit into NM-TV-154,
so every build of this board sets -D USP_MINI_POWER_TOTALS=0 and no other
build does (C2 and SDC2 got them back after their Shelly builds were removed). A build without them must not send "miniPowerTotals" in /api/status,
and the web page shows the totals hint only when the panel sends it.

Run: python3 tests/test_power_totals_flag.py
"""

import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import page_builds  # noqa: E402  (tools/page_builds.py)

FLAG = "USP_MINI_POWER_TOTALS"
# Boards without the totals: the start of their env names.
BOARDS_OFF = ("usp_mini_nmtv",)


class PowerTotalsFlagTests(unittest.TestCase):
    """The flag is off on NM-TV only, and the page follows the panel."""

    def test_only_listed_boards_leave_totals_out(self):
        # The flags the compiler really gets, "extends" and unflags included.
        off = page_builds.variants_off()
        self.assertIn("usp_mini_nmtv_noshelly", off)
        for name, flags in off.items():
            with self.subTest(env=name):
                # A build without the outage schedule has no totals either:
                # its page leaves the hint out too (needs in
                # tools/feature_list.py).
                expected = name.startswith(BOARDS_OFF) or \
                    "USP_MINI_POWER" in flags
                self.assertEqual(FLAG in flags, expected)

    def test_status_sends_field_only_with_totals(self):
        portal = (ROOT / "src" / "WebPortal.cpp").read_text(encoding="utf-8")
        self.assertRegex(
            portal,
            r'if \(USP_MINI_POWER_TOTALS\) member\(out, PSTR\(",\\"miniPowerTotals\\":"\)',
        )

    def test_page_hides_hint_without_field(self):
        page = (ROOT / "src" / "webui.html").read_text(encoding="utf-8")
        self.assertIn("powerTotals=s.miniPowerTotals===true;", page)
        self.assertIn("$('planTodayHint').hidden=!powerTotals||", page)
        self.assertIn('id="planTodayHint" hidden', page)

    def test_cut_page_has_no_hint(self):
        # The page of a build without the totals leaves out the hint and
        # the one line of script that uses it (docs/WEB_PAGE_PARTS.md).
        import gzip_webui  # tools/gzip_webui.py

        self.assertIn(FLAG, gzip_webui.page_flags(page_builds.PAGE))
        full = (ROOT / "src" / "webui.html").read_bytes()
        cut = gzip_webui.without_parts(page_builds.PAGE, full, {FLAG})
        self.assertNotIn(b"planTodayHint", cut)
        self.assertIn(b"planFactHint", cut)

    def test_default_is_on(self):
        header = (ROOT / "src" / "MiniPowerDayStats.h").read_text(encoding="utf-8")
        self.assertIn(
            "#ifndef USP_MINI_POWER_TOTALS\n#define USP_MINI_POWER_TOTALS 1\n#endif",
            header,
        )


if __name__ == "__main__":
    unittest.main()
