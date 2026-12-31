#!/usr/bin/env python3
"""Every page and API address of the panel asks for the web password first.

WebPortal.cpp keeps its addresses in the table kRoutes. The C++ of the web
server cannot run on a computer, so this test reads the source instead:
for every row of the table, the first line of its handler must be
`if (!requireAuth()) return;`. A new address (for example /api/widgets)
that forgets the check fails here.

Run: python3 tests/test_portal_auth.py
"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PORTAL = ROOT / "src" / "WebPortal.cpp"
AUTH_LINE = "if (!requireAuth()) return;"


def routes(source):
    """(address, method, handler, largest body) of every row of kRoutes.

    The largest body is the text of the fourth field: a number or the name
    of a constant (receive limits, PR 93)."""
    start = source.index("static const PortalRoute kRoutes[] PROGMEM")
    table = source[start:source.index("};", start)]
    return re.findall(r'\{"([^"]+)",\s*HTTP_(\w+),\s*(\w+),\s*([\w:]+)\}', table)


def first_line(source, handler):
    """The first line inside `static void handler() {`, without spaces."""
    match = re.search(r"static void " + handler + r"\(\)\s*\{\s*\n([^\n]*)", source)
    return match.group(1).strip() if match else None


class PortalAuthTests(unittest.TestCase):
    def test_every_route_asks_for_the_password(self):
        source = PORTAL.read_text(encoding="utf-8")
        rows = routes(source)
        self.assertGreater(len(rows), 10)
        for path, method, handler, _ in rows:
            with self.subTest(path=path, method=method):
                self.assertEqual(first_line(source, handler), AUTH_LINE)

    def test_widgets_routes_are_in_the_table(self):
        rows = routes(PORTAL.read_text(encoding="utf-8"))
        # The POST body is refused before it is read when it is longer than
        # the limit put() itself checks; the GET takes no body at all.
        self.assertIn(("/api/widgets", "POST", "handleWidgetsPost",
                       "uspmini::kWidgetMaxBytes"), rows)
        self.assertIn(("/api/widgets", "GET", "handleWidgetsGet", "0"), rows)

    def test_events_route_is_in_the_table(self):
        self.assertIn(("/api/events", "POST", "handleEventsPost",
                       "uspmini::kEventListBytes"), routes(PORTAL.read_text(encoding="utf-8")))

    def test_medicine_routes_are_in_the_table(self):
        rows = routes(PORTAL.read_text(encoding="utf-8"))
        self.assertIn(("/api/meds", "GET", "handleMedsGet", "0"), rows)
        self.assertIn(("/api/meds", "POST", "handleMedsPost", "kMaxScreenBytes"), rows)

    def test_every_post_has_a_body_limit(self):
        """A POST row with the limit 0 would refuse every body, a GET row
        with a limit would let a body in where none is read."""
        for path, method, _, limit in routes(PORTAL.read_text(encoding="utf-8")):
            with self.subTest(path=path, method=method):
                self.assertEqual(limit == "0", method == "GET")


if __name__ == "__main__":
    unittest.main()
