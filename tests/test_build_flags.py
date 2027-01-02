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
from page_builds import build_flags, effective_defines, read_ini  # noqa: E402  (the shared resolver)

# Feature flags ("-D USP_MINI_...=0") of every build. Board and other
# flags are not listed here.
EXPECTED = {
    "usp_mini_release": set(),
    "usp_mini_release_noshelly": {"SHELLY"},
    "usp_mini_release_nopower": {"SHELLY", "POWER"},
    "usp_mini_sdc2": set(),
    "usp_mini_sdc2_noshelly": {"SHELLY"},
    "usp_mini_sdc2_nopower": {"SHELLY", "POWER"},
    "usp_mini_c2": set(),
    "usp_mini_c2_noshelly": {"SHELLY"},
    "usp_mini_c2_nopower": {"SHELLY", "POWER"},
    "usp_mini_nmtv_noshelly": {"SHELLY"},
    "usp_mini_nmtv_nopower": {"SHELLY", "POWER"},
    "usp_mini_nmtv_nopower_touch": {"SHELLY", "POWER"},
    "usp_mini_pro": set(),
    "usp_mini_pro_noshelly": {"SHELLY"},
    "usp_mini_pro_nopower": {"SHELLY", "POWER"},
    "usp_mini_pro_noshelly_touch": {"SHELLY"},
    # The round Radar 360: only compiled, not a release (docs/RADAR360.md).
    "usp_mini_radar360": set(),
    # The square AMOLED board: only compiled (docs/AMOLED216.md).
    "usp_mini_amoled216": set(),
    # MUMA and the two versions of the long 3.49" board: only compiled
    # (docs/MUMA154.md, docs/STRIP349.md).
    "usp_mini_muma154": set(),
    "usp_mini_strip349": set(),
    "usp_mini_strip349v1": set(),
    # Test runs on the Ultra: the Ultra build with every feature and the
    # memory counters. Not a release.
    "usp_mini_ultra_soak": set(),
    # The diagnostic firmware (docs/DIAG_FIRMWARE.md): the full Ultra build
    # that also sends reports. Not a release either.
    "usp_mini_ultra_diag": set(),
}
# monobank on the ESP8266 (docs/ULTRA_MONOBANK_IRAM.md): the flag of the
# panel and the three flags of the core that give it a second memory area.
# They only work together. No build has them: they take half of the
# instruction cache (issue 431).
MONO_IRAM = {"USP_MINI_MONO_IRAM=1",
             "PIO_FRAMEWORK_ARDUINO_MMU_CACHE16_IRAM48_SECHEAP_SHARED",
             "UMM_STATS_FULL", "UMM_INFO"}
# The ESP8266 panel builds.
ULTRA_BUILDS = {"usp_mini_release", "usp_mini_release_noshelly",
                "usp_mini_release_nopower", "usp_mini_ultra_soak",
                "usp_mini_ultra_diag"}
# Without these two linker flags src/KeepAliveGuard.cpp does nothing, and the
# Wi-Fi library can stop an Ultra panel again (issue 333).
KEEP_ALIVE_WRAPS = ("-Wl,--wrap=ieee80211_getmgtframe", "-Wl,--wrap=ppTxPkt")
# The same for src/TxOrderGuard.cpp. It needs all of them: without one it
# would lose the end of a message.
TX_ORDER_WRAPS = tuple(f"-Wl,--wrap=lmacProcess{name}" for name in (
    "RtsStart", "TXStartData", "TxSuccess", "TxRtsError", "CtsTimeout",
    "TxError", "AckTimeout"))
# Without this one the Wi-Fi library gets no turn while the panel calculates
# the keys of a secure connection (src/TlsPause.cpp, issue 431).
TLS_PAUSE_WRAPS = ("-Wl,--wrap=br_ccopy",)
# Without this one the servers send packets that a wireless keyboard nearby
# can break at 1 Mbit/s (src/ShortPackets.cpp, issue 431).
SHORT_PACKET_WRAPS = ("-Wl,--wrap=tcp_eff_send_mss_netif",)
# Only one connection to the web page waits in memory (issue 307).
WAITING_LIMIT = "MAX_PENDING_CLIENTS_PER_PORT"
# The board flag every build of a board must keep.
BOARDS = {"sdc2": "SDC2", "c2": "C2", "nmtv": "NMTV", "pro": "PRO",
          "radar360": "RADAR360", "amoled216": "AMOLED216",
          "muma154": "MUMA154", "strip349": "STRIP349", "strip349v1": "STRIP349"}
# The boards with the same features as the Ultra (owner's decision of
# 24.12.2026, NM-TV-154 of 26.12.2026; NM-TV-154 has no Shelly build).
EQUAL_BOARDS = ("sdc2", "c2", "nmtv", "pro")
# Features that a build has only when it sets their flag to 1: on in every
# build but the loader.
SET_FLAGS = ("USP_MINI_AIDA64", "USP_MINI_ALERT_MAP", "USP_MINI_ALERT_RELAY")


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

    def test_every_build_keeps_the_whole_instruction_cache(self):
        for env in self.envs:
            with self.subTest(env=env):
                found = [d for d in defines_of(self.ini, env)
                         if d in MONO_IRAM or "MMU_CACHE16" in d]
                self.assertEqual(found, [])

    def test_wifi_guards_are_linked(self):
        for env in ULTRA_BUILDS:
            flags = build_flags(self.ini, env).split()
            for wrap in (KEEP_ALIVE_WRAPS + TX_ORDER_WRAPS + TLS_PAUSE_WRAPS
                         + SHORT_PACKET_WRAPS):
                with self.subTest(env=env, wrap=wrap):
                    self.assertEqual(flags.count(wrap), 1)

    def test_waiting_connections_are_limited(self):
        for env in (*EXPECTED, "usp_mini_loader"):
            expected = [WAITING_LIMIT + "=1"] if env in ULTRA_BUILDS else []
            with self.subTest(env=env):
                found = [d for d in defines_of(self.ini, env)
                         if d.startswith(WAITING_LIMIT)]
                self.assertEqual(found, expected)

    def test_same_features_as_the_ultra(self):
        # Every feature flag, on or off, is the same as in the Ultra build
        # of the same kind: full, without Shelly, without the schedule.
        def feature_flags(env):
            """The feature flags of a build with their values."""
            return {d for d in defines_of(self.ini, env)
                    if d.startswith("USP_MINI_")}
        for board in EQUAL_BOARDS:
            for kind in ("", "_noshelly", "_nopower"):
                if board == "nmtv" and not kind:
                    continue   # no Shelly build for NM-TV-154 (PR 109)
                with self.subTest(board=board, kind=kind):
                    self.assertEqual(feature_flags(f"usp_mini_{board}{kind}"),
                                     feature_flags(f"usp_mini_release{kind}"))

    def test_flags_that_must_be_set(self):
        # The loader has no such screens: it may not name the flags at all,
        # with any value.
        for env in self.envs:
            without = env.endswith("_loader")
            for flag in SET_FLAGS:
                with self.subTest(env=env, flag=flag):
                    found = [d for d in defines_of(self.ini, env)
                             if d.partition("=")[0] == flag]
                    self.assertEqual(found, [] if without else [flag + "=1"])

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
