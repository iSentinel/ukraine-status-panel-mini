#!/usr/bin/env python3
"""Check the list of optional features (tools/feature_list.py).

The list must match the firmware, so this test fails when:
1. src/ has a USP_MINI_... flag that is in neither FEATURES nor
   OTHER_FLAGS, or the list names a flag that src/ does not have;
2. a flag is listed twice, a feature needs one that is not listed, or
   features need each other in a circle;
3. a part of the settings page is marked with a flag that is not a
   feature.
It also checks which features go when another one is left out, directly
or through a third one, and that their parts of the page go too.

Run: python3 tests/test_feature_list.py (no device, no network, no
build).
"""
import re
import sys
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import feature_list  # noqa: E402
from feature_list import (  # noqa: E402
    FEATURES, OTHER_FLAGS, Feature, with_dependents)
from gzip_webui import flags_off, page_flags  # noqa: E402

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


def in_a_circle(features):
    """Flags of the features that need each other in a circle.

    Takes away, again and again, the features that need nothing that is
    left; what cannot be taken away is in a circle or needs one.
    """
    left = {feature.flag: set(feature.needs) for feature in features}
    while True:
        free = {flag for flag, needs in left.items()
                if not needs.intersection(left)}
        if not free:
            return set(left)
        for flag in free:
            del left[flag]


# A made-up list: C needs B, and B needs A.
CHAIN = (Feature("A", "a"), Feature("B", "b", ("A",)),
         Feature("C", "c", ("B",)), Feature("D", "d"))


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

    def test_no_circle_of_needs(self):
        self.assertEqual(in_a_circle(FEATURES), set())
        # The check itself: a chain is fine, a circle and a feature that
        # needs itself are found.
        self.assertEqual(in_a_circle(CHAIN), set())
        circle = (Feature("A", "a", ("C",)),) + CHAIN[1:]
        self.assertEqual(in_a_circle(circle), {"A", "B", "C"})
        self.assertEqual(in_a_circle((Feature("A", "a", ("A",)),)), {"A"})

    def test_page_parts_are_features(self):
        self.assertLessEqual(page_flags("webui.html"), set(FLAGS))

    def test_dependent_features_go_too(self):
        self.assertEqual(with_dependents(set()), set())
        self.assertEqual(with_dependents({"USP_MINI_SPORTS"}),
                         {"USP_MINI_SPORTS", "USP_MINI_EVENTS", "USP_MINI_MEDS"})
        self.assertEqual(with_dependents({"USP_MINI_FUEL"}),
                         {"USP_MINI_FUEL", "USP_MINI_FUEL_AVERAGE"})
        # Either of the two features it needs is enough to lose it.
        for flag in ("USP_MINI_MQTT", "USP_MINI_WIDGETS"):
            with self.subTest(flag=flag):
                self.assertEqual(with_dependents({flag}),
                                 {flag, "USP_MINI_MQTT_WIDGETS"})

    def test_dependents_through_a_third_feature(self):
        with mock.patch.object(feature_list, "FEATURES", CHAIN):
            self.assertEqual(with_dependents({"A"}), {"A", "B", "C"})
            self.assertEqual(with_dependents({"B"}), {"B", "C"})
            self.assertEqual(with_dependents({"D"}), {"D"})

    def test_page_part_goes_with_a_feature_without_a_part(self):
        # Only C has a part of the page. A at 0 must still take it away,
        # also when the build sets C to 1.
        with mock.patch.object(feature_list, "FEATURES", CHAIN):
            self.assertEqual(flags_off(["A=0"], {"C"}), {"C"})
            self.assertEqual(flags_off(["A=0", "C=1"], {"C"}), {"C"})
            self.assertEqual(flags_off(["D=0"], {"C"}), set())


if __name__ == "__main__":
    unittest.main()
