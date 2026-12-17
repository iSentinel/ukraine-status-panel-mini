#!/usr/bin/env python3
"""Check which builds have the Shelly and SvitloBot diagnostics (PR 71).

The owner chose (17.12.2026) to leave the diagnostics out where the flash
slot has no room for them: every NM-TV-154 build, and the full builds of
C2 and SDC2 (their builds without Shelly keep them). A build leaves them
out with -D USP_MINI_HOME_DIAG=0, in "build_flags" or, where a build
without Shelly must not inherit it, in "build_src_flags" (a build replaces
those by setting its own). This test reads platformio.ini the way
PlatformIO does for these two settings and checks the result per build.

Run: python3 tests/test_home_diag_boards.py (no device, no network).
"""
import configparser
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_fuel_boards import read_envs  # noqa: E402  (flags with ${env:...} resolved)

ROOT = Path(__file__).resolve().parents[1]
DIAG_OFF = "-D USP_MINI_HOME_DIAG=0"
# Builds without the diagnostics, by the owner's choice.
EXPECTED_OFF = {
    "usp_mini_nmtv", "usp_mini_nmtv_noshelly", "usp_mini_nmtv_nopower",
    "usp_mini_nmtv_nopower_touch", "usp_mini_c2", "usp_mini_sdc2",
}


def read_src_flags():
    """Return {build name: its build_src_flags}, inherited by "extends"."""
    ini = configparser.ConfigParser(interpolation=None, strict=False)
    ini.read(ROOT / "platformio.ini")
    raw = {s[4:]: ini[s] for s in ini.sections() if s.startswith("env:")}

    def src_flags(name):
        section = raw[name]
        if "build_src_flags" in section:
            return section["build_src_flags"]
        if "extends" in section:
            return src_flags(section["extends"][4:])
        return ""

    return {name: src_flags(name) for name in raw}


def main():
    """Compare every build with EXPECTED_OFF; exit 1 on any difference."""
    envs, src = read_envs(), read_src_flags()
    errors = []
    for name in sorted(envs):
        if name == "usp_mini_loader":
            continue   # the loader has no screens and no status
        off = DIAG_OFF in envs[name] or DIAG_OFF in src[name]
        if off != (name in EXPECTED_OFF):
            errors.append(f"{name}: diagnostics {'off' if off else 'on'}, "
                          f"expected {'off' if name in EXPECTED_OFF else 'on'}")
    missing = EXPECTED_OFF - set(envs)
    errors += [f"{name}: build not found in platformio.ini" for name in sorted(missing)]
    for line in errors:
        print("FAIL:", line)
    print("PASS" if not errors else f"FAILED: {len(errors)}")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
