#!/usr/bin/env python3
"""Which features each build of platformio.ini leaves out.

The builds share their flags: a build can take the flags of another one
(`extends`, `${env:...build_flags}`) or of a shared section.
A change there can make a build
silently get back a feature it must leave out, or lose one it must keep.
This test takes the final macros of every build from the shared resolver
of tools/page_builds.py (the one the settings page uses; it refuses any
build_unflags that takes a macro away) and compares the feature flags
with the table EXPECTED below. A new build or a new feature flag adds to that table.

Run: python3 tests/test_build_flags.py
"""
import re
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from page_builds import effective_defines, read_ini  # noqa: E402  (the shared resolver)

# Feature flags ("-D USP_MINI_...=0") of every build. Board and other
# flags are not listed here.
EXPECTED = {
    "usp_mini_release": set(),
    "usp_mini_release_noshelly": {"SHELLY"},
    "usp_mini_release_nopower": {"SHELLY", "POWER"},
    # SDC2 has MQTT and the home server screen back (PR 300); its main
    # build leaves out only Shelly and the Formula 1 screen.
    "usp_mini_sdc2_noshelly": {"SHELLY", "SPORTS"},
    "usp_mini_sdc2_nopower": {"SHELLY", "POWER"},
    "usp_mini_c2_noshelly": {"SHELLY", "MQTT_WIDGETS", "SPORTS", "WIDGETS", "MQTT"},
    "usp_mini_c2_nopower": {"SHELLY", "MQTT_WIDGETS", "POWER", "WIDGETS"},
    "usp_mini_nmtv_noshelly": {"SHELLY", "MQTT_WIDGETS", "MQTT", "FUEL", "FUEL_AVERAGE",
                               "HOME_DIAG", "WIDGETS", "POWER_TOTALS"},
    "usp_mini_nmtv_nopower": {"SHELLY", "MQTT_WIDGETS", "POWER", "FUEL", "FUEL_AVERAGE",
                              "HOME_DIAG", "DIAG_SCREEN", "POWER_TOTALS"},
    "usp_mini_nmtv_nopower_touch": {"SHELLY", "MQTT_WIDGETS", "POWER", "WORLD_CLOCK", "MQTT",
                                    "FUEL", "FUEL_AVERAGE", "HOME_DIAG", "DIAG_SCREEN",
                                    "POWER_TOTALS"},
    "usp_mini_pro": set(),
    "usp_mini_pro_noshelly": {"SHELLY"},
    "usp_mini_pro_nopower": {"SHELLY", "POWER"},
    "usp_mini_pro_noshelly_touch": {"SHELLY"},
    # Test runs on the Ultra: the Ultra build with every feature and the
    # memory counters. Not a release.
    "usp_mini_ultra_soak": set(),
}
# monobank on the ESP8266 (docs/ULTRA_MONOBANK_IRAM.md): the flag of the
# panel and the three flags of the core that give it a second memory area.
# They only work together, so a build has all four or none.
MONO_IRAM = {"USP_MINI_MONO_IRAM=1",
             "PIO_FRAMEWORK_ARDUINO_MMU_CACHE16_IRAM48_SECHEAP_SHARED",
             "UMM_STATS_FULL", "UMM_INFO"}
# The ESP8266 panel builds: all of them ask monobank.
MONO_IRAM_BUILDS = {"usp_mini_release", "usp_mini_release_noshelly",
                    "usp_mini_release_nopower", "usp_mini_ultra_soak"}
# The board flag every build of a board must keep.
BOARDS = {"sdc2": "SDC2", "c2": "C2", "nmtv": "NMTV", "pro": "PRO"}
# The builds with the AIDA64 screen: every Ultra panel build and every
# SDC2 build (PR 300).
AIDA64_BUILDS = MONO_IRAM_BUILDS | {"usp_mini_sdc2_noshelly", "usp_mini_sdc2_nopower"}


def defines_of(ini, env):
    """Final macros of a build ("NAME" or "NAME=VALUE"), from the shared
    resolver of tools/page_builds.py (build_flags minus build_unflags)."""
    return effective_defines(ini, env)


def features_off(macros):
    """Names of the features a build leaves out: USP_MINI_<NAME>=0."""
    return {m.group(1) for d in macros for m in [re.fullmatch(r"USP_MINI_(\w+)=0", d)] if m}


def names(macros):
    """The macro names, without values."""
    return [d.partition("=")[0] for d in macros]


class BuildFlagTests(unittest.TestCase):
    def setUp(self):
        self.ini = read_ini()
        self.envs = [s[4:] for s in self.ini.sections() if s.startswith("env:")]

    def test_every_build_is_in_the_table(self):
        builds = set(self.envs) - {"usp_mini_loader"}
        self.assertEqual(builds, set(EXPECTED))

    def test_features_left_out(self):
        for env, expected in EXPECTED.items():
            with self.subTest(env=env):
                self.assertEqual(features_off(defines_of(self.ini, env)), expected)

    def test_board_flags_are_kept(self):
        for env in EXPECTED:
            board = env.split("_")[2]
            if board in BOARDS:
                with self.subTest(env=env):
                    self.assertIn("USP_BOARD_" + BOARDS[board], defines_of(self.ini, env))

    def test_monobank_flags_only_in_the_esp8266_panel_builds(self):
        # The loader asks no bank and the ESP32 boards need no second area.
        for env in self.envs:
            wanted = MONO_IRAM if env in MONO_IRAM_BUILDS else set()
            with self.subTest(env=env):
                found = set(defines_of(self.ini, env)) & MONO_IRAM
                self.assertEqual(found, wanted)

    def test_aida64_only_in_the_esp8266_and_sdc2_panel_builds(self):
        # The Ultra panel builds and the SDC2 builds. The loader shows no
        # PC screen, and the other boards do not have the screen yet: none
        # of them may name the flag at all, with any value.
        for env in self.envs:
            wanted = ["USP_MINI_AIDA64=1"] if env in AIDA64_BUILDS else []
            with self.subTest(env=env):
                found = [d for d in defines_of(self.ini, env)
                         if d.partition("=")[0] == "USP_MINI_AIDA64"]
                self.assertEqual(found, wanted)

    def test_alert_map_only_in_the_ultra_panel_builds(self):
        # The other boards get the map only after it has proved itself on
        # the Ultra: until then none of them may name the flag at all.
        for env in self.envs:
            wanted = ["USP_MINI_ALERT_MAP=1"] if env in MONO_IRAM_BUILDS else []
            with self.subTest(env=env):
                found = [d for d in defines_of(self.ini, env)
                         if d.partition("=")[0] == "USP_MINI_ALERT_MAP"]
                self.assertEqual(found, wanted)

    def test_no_flag_twice(self):
        for env in EXPECTED:
            found = names(defines_of(self.ini, env))
            with self.subTest(env=env):
                self.assertEqual(len(found), len(set(found)))


# A made-up file for the rules of the resolver itself.
SAMPLE = """
[shared]
build_flags =
	-D USP_BOARD_X
	; a comment
	-D USP_MINI_A=0
[env:full]
build_flags =
	${shared.build_flags}
	-D USP_MINI_B=0
[env:child]
extends = env:full
build_unflags = -D USP_MINI_B=0
[env:grandchild]
extends = env:child
build_flags =
	${env:full.build_flags}
	-D USP_MINI_C=0
[env:byname]
extends = env:full
build_unflags = -D USP_MINI_B
[env:byname_child]
extends = env:byname
build_flags =
	${env:full.build_flags}
[env:exact_other]
extends = env:full
build_unflags = -D USP_MINI_B=1
[env:twice]
build_flags =
	-D USP_MINI_A=0
	-D USP_MINI_A=1
"""


class ResolverTests(unittest.TestCase):
    """The rules of the shared resolver, on the made-up file SAMPLE."""

    def setUp(self):
        with tempfile.NamedTemporaryFile("w", suffix=".ini", delete=False) as f:
            f.write(SAMPLE)
        self.ini = read_ini(f.name)
        Path(f.name).unlink()

    def test_shared_section_and_comments(self):
        self.assertEqual(defines_of(self.ini, "full"), ["USP_BOARD_X", "USP_MINI_A=0", "USP_MINI_B=0"])

    def test_unflags_are_refused(self):
        # The shared resolver (PR 90) refuses every build_unflags that takes
        # a macro away, by name or with a value, also when it is inherited:
        # a shared flags section must be used instead.
        for env in ("child", "grandchild", "byname", "byname_child", "exact_other"):
            with self.subTest(env=env), self.assertRaises(ValueError):
                defines_of(self.ini, env)

    def test_contradictory_definitions_are_seen(self):
        found = names(defines_of(self.ini, "twice"))
        self.assertNotEqual(len(found), len(set(found)))


if __name__ == "__main__":
    unittest.main()
