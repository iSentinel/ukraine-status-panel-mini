#!/usr/bin/env python3
"""Check which builds have today's power totals (USP_MINI_POWER_TOTALS).

The totals on the "Plan vs actual" Power screen do not fit into NM-TV-154,
SmallTV C2 and SDC2, so every build of these boards sets
-D USP_MINI_POWER_TOTALS=0 and no other build does. A build without them must not send "miniPowerTotals" in /api/status,
and the web page shows the totals hint only when the panel sends it.

Run: python3 tests/test_power_totals_flag.py
"""

import configparser
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FLAG_OFF = "-D USP_MINI_POWER_TOTALS=0"
# Boards without the totals: the start of their env names.
BOARDS_OFF = ("usp_mini_nmtv", "usp_mini_c2", "usp_mini_sdc2")


def read_envs():
    """Return {env name: section} for every [env:...] in platformio.ini."""
    parser = configparser.ConfigParser(interpolation=None)
    parser.read(ROOT / "platformio.ini", encoding="utf-8")
    return {
        name[len("env:"):]: parser[name]
        for name in parser.sections()
        if name.startswith("env:")
    }


def build_flags(envs, name):
    """Build flags of one env, with "extends" and ${env:x.build_flags} resolved."""
    section = envs[name]
    if "build_flags" not in section:
        # No flags of its own: the env takes them from the one it extends.
        parent = section.get("extends", "")
        return build_flags(envs, parent[len("env:"):]) if parent else ""
    text = section["build_flags"]
    pattern = re.compile(r"\$\{env:([\w]+)\.build_flags\}")
    return pattern.sub(lambda m: build_flags(envs, m.group(1)), text)


class PowerTotalsFlagTests(unittest.TestCase):
    """The flag is off on NM-TV, C2 and SDC2, and the page follows the panel."""

    def test_only_listed_boards_leave_totals_out(self):
        envs = read_envs()
        self.assertIn("usp_mini_nmtv", envs)
        for name in envs:
            with self.subTest(env=name):
                off = FLAG_OFF in build_flags(envs, name)
                self.assertEqual(off, name.startswith(BOARDS_OFF))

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

    def test_default_is_on(self):
        header = (ROOT / "src" / "MiniPowerDayStats.h").read_text(encoding="utf-8")
        self.assertIn(
            "#ifndef USP_MINI_POWER_TOTALS\n#define USP_MINI_POWER_TOTALS 1\n#endif",
            header,
        )


if __name__ == "__main__":
    unittest.main()
