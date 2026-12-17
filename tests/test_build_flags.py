#!/usr/bin/env python3
"""Which features each build of platformio.ini leaves out.

The builds share their flags: a build can take the flags of another one
(`extends`, `${env:...build_flags}`) or of a shared section
(`${usp_mini_nmtv_flags.build_flags}`). A change there can make a build
silently get back a feature it must leave out, or lose one it must keep.
This test works out the final flags of every build, the way PlatformIO
does for these forms (build_unflags of a build, also an inherited one,
removes flags), and compares the feature flags with the table
EXPECTED below. A new build or a new feature flag adds to that table.

Run: python3 tests/test_build_flags.py
"""
import configparser
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
INI = ROOT / "platformio.ini"

# Feature flags ("-D USP_MINI_...=0") of every build. Board and other
# flags are not listed here.
EXPECTED = {
    "usp_mini_release": set(),
    "usp_mini_release_noshelly": {"SHELLY"},
    "usp_mini_release_nopower": {"SHELLY", "POWER"},
    "usp_mini_sdc2": {"WIDGETS"},
    "usp_mini_sdc2_noshelly": {"SHELLY"},
    "usp_mini_sdc2_nopower": {"SHELLY", "POWER"},
    "usp_mini_c2": {"WIDGETS"},
    "usp_mini_c2_noshelly": {"SHELLY"},
    "usp_mini_c2_nopower": {"SHELLY", "POWER"},
    "usp_mini_nmtv": {"WIDGETS", "FUEL"},
    "usp_mini_nmtv_noshelly": {"SHELLY", "FUEL"},
    "usp_mini_nmtv_nopower": {"SHELLY", "POWER", "FUEL"},
    "usp_mini_nmtv_nopower_touch": {"SHELLY", "POWER", "WORLD_CLOCK", "FUEL"},
    "usp_mini_pro": set(),
    "usp_mini_pro_noshelly": {"SHELLY"},
    "usp_mini_pro_nopower": {"SHELLY", "POWER"},
    "usp_mini_pro_noshelly_touch": {"SHELLY"},
}
# The board flag every build of a board must keep.
BOARDS = {"sdc2": "SDC2", "c2": "C2", "nmtv": "NMTV", "pro": "PRO"}


def read_ini(text=None):
    """platformio.ini (or `text`) without interpolation (PlatformIO does its own)."""
    parser = configparser.ConfigParser(interpolation=None, inline_comment_prefixes=None)
    parser.optionxform = str
    if text is None:
        parser.read(INI, encoding="utf-8")
    else:
        parser.read_string(text)
    return parser


def option(parser, section, key):
    """`key` of `section`, following `extends`; None when none has it."""
    while section:
        if parser.has_option(section, key):
            return parser.get(section, key)
        extends = parser.get(section, "extends", fallback="").strip()
        section = extends or None
    return None


def listed(parser, section, key):
    """Lines of `key` (build_flags or build_unflags) of `section`: every
    ${a.key} replaced by those lines of `a`, comments dropped."""
    text = option(parser, section, key) or ""
    lines = []
    for line in text.splitlines():
        line = line.strip()
        if not line or line.startswith(";"):
            continue
        ref = re.fullmatch(r"\$\{([^}.]+(?::[^}.]+)?)\." + key + r"\}", line)
        lines += listed(parser, ref.group(1), key) if ref else [line]
    return lines


def define_name(flag):
    """"USP_MINI_A" for "-D USP_MINI_A=0" or "-D USP_MINI_A"; None if not -D."""
    match = re.fullmatch(r"-D\s*(\w+)(=.*)?", flag)
    return match.group(1) if match else None


def removed_by(unflag, flag):
    """True when `unflag` takes `flag` away: the same text, or "-D NAME"
    without a value, which takes away NAME with any value."""
    if unflag == flag:
        return True
    return "=" not in unflag and define_name(unflag) is not None and \
        define_name(unflag) == define_name(flag)


def flags(parser, section):
    """Final flags of `section`: its build_flags without its build_unflags
    (both followed through `extends`, as PlatformIO does)."""
    removed = listed(parser, section, "build_unflags")
    return [f for f in listed(parser, section, "build_flags")
            if not any(removed_by(u, f) for u in removed)]


def features_off(lines):
    """Names of the features a build leaves out: -D USP_MINI_<NAME>=0."""
    return {m.group(1) for line in lines
            for m in [re.fullmatch(r"-D\s*USP_MINI_(\w+)=0", line)] if m}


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
                self.assertEqual(features_off(flags(self.ini, "env:" + env)), expected)

    def test_board_flags_are_kept(self):
        for env in EXPECTED:
            board = env.split("_")[2]
            if board in BOARDS:
                with self.subTest(env=env):
                    self.assertIn("-D USP_BOARD_" + BOARDS[board], flags(self.ini, "env:" + env))

    def test_no_flag_twice(self):
        for env in EXPECTED:
            names = [re.sub(r"=.*", "", f) for f in flags(self.ini, "env:" + env) if f.startswith("-D")]
            with self.subTest(env=env):
                self.assertEqual(len(names), len(set(names)))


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
[env:twice]
build_flags =
	-D USP_MINI_A=0
	-D USP_MINI_A=1
"""


class ResolverTests(unittest.TestCase):
    def setUp(self):
        self.ini = read_ini(SAMPLE)

    def test_shared_section_and_comments(self):
        self.assertEqual(flags(self.ini, "env:full"),
                         ["-D USP_BOARD_X", "-D USP_MINI_A=0", "-D USP_MINI_B=0"])

    def test_unflags_are_inherited(self):
        self.assertEqual(features_off(flags(self.ini, "env:child")), {"A"})
        self.assertEqual(features_off(flags(self.ini, "env:grandchild")), {"A", "C"})

    def test_unflag_by_name_takes_any_value(self):
        # As a NoPower build that switches MQTT back on with
        # "build_unflags = -D USP_MINI_MQTT" against "-D USP_MINI_MQTT=0".
        self.assertEqual(features_off(flags(self.ini, "env:byname")), {"A"})
        self.assertEqual(features_off(flags(self.ini, "env:byname_child")), {"A"})
        self.assertFalse(removed_by("-D USP_MINI_B=1", "-D USP_MINI_B=0"))

    def test_contradictory_definitions_are_seen(self):
        names = [re.sub(r"=.*", "", f) for f in flags(self.ini, "env:twice")]
        self.assertNotEqual(len(names), len(set(names)))


if __name__ == "__main__":
    unittest.main()
