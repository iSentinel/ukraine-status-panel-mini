#!/usr/bin/env python3
"""Check the list of optional features (tools/feature_list.py).

The list must match the firmware, so this test fails when:
1. src/ has a USP_MINI_... flag that is in neither FEATURES nor
   OTHER_FLAGS, or the list names a flag that src/ does not have;
2. a flag is listed twice, or a feature needs one that is not listed;
3. a part of the settings page is marked with a flag that is not a
   feature.
It also checks which features go when another one is left out.

Run: python3 tests/test_feature_list.py (no device, no network, no
build).
"""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from feature_list import FEATURES, OTHER_FLAGS, with_dependents  # noqa: E402
from gzip_webui import page_flags  # noqa: E402

FLAGS = [feature.flag for feature in FEATURES]
# A flag has its default in a source file: "#ifndef USP_MINI_FUEL".
DEFAULT = re.compile(r"^#ifndef (USP_MINI_\w+)", re.MULTILINE)


def source_flags():
    """Every USP_MINI_... flag that has a default in src/."""
    found = set()
    for path in (ROOT / "src").rglob("*"):
        if path.suffix in (".h", ".cpp"):
            found.update(DEFAULT.findall(path.read_text(encoding="utf-8")))
    return found


class FeatureListTests(unittest.TestCase):
    """tools/feature_list.py against src/ and the settings page."""

    def test_list_matches_the_source(self):
        self.assertEqual(source_flags(), set(FLAGS) | set(OTHER_FLAGS))

    def test_each_flag_is_listed_once(self):
        listed = FLAGS + list(OTHER_FLAGS)
        self.assertEqual(len(listed), len(set(listed)))

    def test_needed_features_are_listed(self):
        for feature in FEATURES:
            with self.subTest(flag=feature.flag):
                self.assertLessEqual(set(feature.needs), set(FLAGS))
                self.assertNotIn(feature.flag, feature.needs)

    def test_page_parts_are_features(self):
        self.assertLessEqual(page_flags("webui.html"), set(FLAGS))

    def test_dependent_features_go_too(self):
        self.assertEqual(with_dependents(set()), set())
        self.assertEqual(with_dependents({"USP_MINI_SPORTS"}),
                         {"USP_MINI_SPORTS"})
        self.assertEqual(with_dependents({"USP_MINI_FUEL"}),
                         {"USP_MINI_FUEL", "USP_MINI_FUEL_AVERAGE"})
        # Either of the two features it needs is enough to lose it.
        for flag in ("USP_MINI_MQTT", "USP_MINI_WIDGETS"):
            with self.subTest(flag=flag):
                self.assertEqual(with_dependents({flag}),
                                 {flag, "USP_MINI_MQTT_WIDGETS"})


if __name__ == "__main__":
    unittest.main()
