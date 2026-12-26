#!/usr/bin/env python3
"""Check the tables of docs/FIRMWARE_MATRIX.md (tools/firmware_matrix.py).

The page must always describe the current firmware, so CI (the host
tests) fails when:
1. the tables in the page differ from what the script makes now, for
   example after a change of the version, of an update list or of the
   build flags of a release build;
2. the script would accept a page without its marker lines.
It also checks how features are worked out: a flag set to 0 turns its
feature off, a part that needs the outage schedule goes with it, and
MQTT input requires both MQTT and Widgets. Every release build has
monobank; an ESP8266 build without its flag would not.

Run: python3 tests/test_firmware_matrix.py (no device, no network, no
build). Needs: loguru (pip install loguru).
"""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import firmware_matrix as matrix  # noqa: E402

matrix.logger.remove()   # the checks need no log lines


class FirmwareMatrixTests(unittest.TestCase):
    """tools/firmware_matrix.py and the page it keeps."""

    def test_page_is_current(self):
        self.assertEqual(matrix.main(["--check"]), 0,
                         "run python3 tools/firmware_matrix.py")

    def test_markers_are_needed(self):
        with self.assertRaises(ValueError):
            matrix.updated_page("no tables here")
        one = matrix.marker("lists") + "\n" + matrix.marker("lists", True)
        with self.assertRaises(ValueError):
            matrix.updated_page(one)   # the builds table is missing

    def test_features_of_flags(self):
        all_on = set(matrix.FEATURES.values())
        # The AIDA64 screen and the alert map are off unless a build asks
        # for them.
        all_on -= {"USP_MINI_AIDA64", "USP_MINI_ALERT_MAP", "USP_MINI_ALERT_RELAY"}
        self.assertEqual(matrix.features_on([]), all_on)
        self.assertEqual(matrix.features_on(["USP_MINI_AIDA64=1"]),
                         all_on | {"USP_MINI_AIDA64"})
        self.assertEqual(matrix.features_on(["USP_MINI_ALERT_MAP=1"]),
                         all_on | {"USP_MINI_ALERT_MAP"})
        self.assertNotIn("USP_MINI_FUEL",
                         matrix.features_on(["USP_MINI_FUEL=0"]))
        # Without the outage schedule its parts are off too.
        self.assertEqual(matrix.features_on(["USP_MINI_POWER=0"]),
                         all_on - matrix.with_dependents({"USP_MINI_POWER"}))

    def test_mqtt_input_requires_both_features(self):
        for flag in ("USP_MINI_MQTT", "USP_MINI_WIDGETS", "USP_MINI_MQTT_WIDGETS"):
            with self.subTest(flag=flag):
                on = matrix.features_on([flag + "=0"])
                self.assertNotIn("USP_MINI_MQTT_WIDGETS", on)
                for other in ("USP_MINI_MQTT", "USP_MINI_WIDGETS"):
                    self.assertEqual(other in on, other != flag)

    def test_rows_of_the_real_builds(self):
        rows = matrix.build_rows(matrix.page_builds.read_ini())
        self.assertEqual(len(rows), len(matrix.release_builds()))
        header = next(line for line in matrix.builds_text().splitlines()
                      if line.startswith("| Status variant"))
        columns = [cell.strip() for cell in header.strip("|").split("|")]
        for row in rows:
            with self.subTest(variant=row[0]):
                self.assertEqual(len(row), len(columns))
                cells = dict(zip(columns, row))
                self.assertEqual(cells["monobank"], "Yes")
                variant = row[0].strip("`")
                # Every board but NM-TV-154 has the features of the Ultra.
                listens = not variant.startswith("nmtv")
                for name in ("AIDA64", "Alert map", "Own alert server"):
                    self.assertEqual(cells[name], "Yes" if listens else "—")
                widgets = listens or variant == "nmtv-nopower"
                publishes = listens or variant.endswith("-nopower")
                self.assertEqual(cells["Widgets"], "Yes" if widgets else "—")
                self.assertEqual(cells["MQTT in"], "Yes" if listens else "—")
                self.assertEqual(cells["MQTT out"], "Yes" if publishes else "—")

    def test_monobank_needs_its_flag_on_esp8266(self):
        flag = [matrix.MONOBANK_FLAG]
        self.assertTrue(matrix.has_monobank("esp8266-noshelly", flag))
        self.assertFalse(matrix.has_monobank("esp8266-noshelly", []))
        self.assertFalse(matrix.has_monobank(
            "esp8266", ["USP_MINI_MONO_IRAM=0"]))
        self.assertTrue(matrix.has_monobank("pro", []))
        self.assertTrue(matrix.has_monobank("sdc2-nopower", []))

    def test_version_is_shown(self):
        self.assertIn(f"`{matrix.source_version()}`", matrix.builds_text())


if __name__ == "__main__":
    unittest.main()
