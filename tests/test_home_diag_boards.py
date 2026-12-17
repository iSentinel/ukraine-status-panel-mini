#!/usr/bin/env python3
"""Check which builds have the Shelly and SvitloBot diagnostics (PR 71).

The owner chose (17.12.2026) to leave the diagnostics out where the flash
slot has no room for them: every NM-TV-154 build, and every C2 and SDC2
build. The full builds of C2 and SDC2 are no longer made (Shelly was
dropped there, see RETIRED_BUILDS in tools/check_release_dir.py); in
their builds without Shelly the owner chose the home server screen over
the diagnostics (17.12.2026, PR 77). A build leaves them out with
-D USP_MINI_HOME_DIAG=0.

The flags of each build are read with tools/page_builds.py, the same
reader that picks the settings page of a build (build_flags, extends,
build_unflags and build_src_flags), so the page and this list agree.

Run: python3 tests/test_home_diag_boards.py (no device, no network).
Needs: loguru (pip install loguru).
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import page_builds  # noqa: E402

DIAG_OFF = "USP_MINI_HOME_DIAG=0"
# Builds without the diagnostics, by the owner's choice.
EXPECTED_OFF = {
    "usp_mini_nmtv", "usp_mini_nmtv_noshelly", "usp_mini_nmtv_nopower",
    "usp_mini_nmtv_nopower_touch",
    "usp_mini_c2_noshelly", "usp_mini_c2_nopower",
    "usp_mini_sdc2_noshelly", "usp_mini_sdc2_nopower",
}


def main():
    """Compare every build with EXPECTED_OFF; exit 1 on any difference."""
    ini = page_builds.read_ini()
    names = [s[4:] for s in ini.sections() if s.startswith("env:")]
    errors = []
    for name in sorted(names):
        if name == "usp_mini_loader":
            continue   # the loader has no screens and no status
        off = DIAG_OFF in page_builds.effective_defines(ini, name)
        if off != (name in EXPECTED_OFF):
            want = "off" if name in EXPECTED_OFF else "on"
            errors.append(f"{name}: diagnostics {'off' if off else 'on'}, expected {want}")
    errors += [f"{name}: build not found in platformio.ini"
               for name in sorted(EXPECTED_OFF - set(names))]
    for line in errors:
        print("FAIL:", line)
    print("PASS" if not errors else f"FAILED: {len(errors)}")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
