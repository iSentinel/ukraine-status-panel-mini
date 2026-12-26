#!/usr/bin/env python3
"""Check that a device-check build of the Formula 1 screen cannot become
a release file (tools/build_release_set.py, docs/SPORTS.md).

A device check may build the firmware with a test calendar address
(-D USP_SPORTS_URL=...) and a shorter wait (-D USP_SPORTS_POLL_MIN=...).
The release script must stop:
1. when PLATFORMIO_BUILD_FLAGS or PLATFORMIO_BUILD_SRC_FLAGS adds one of
   them to every build;
2. when an image holds the mark of such a build (USP-SPORTS-CUSTOM-BUILD),
   also one that only shortened the wait and kept the real address;
3. when an image of a build with the screen lacks the exact published
   address, also an address that only ends the same way.
Images of builds without the screen and of the loader are not asked for
the address.

Run: python3 tests/test_release_test_settings.py (no device, no network).
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import build_release_set as release  # noqa: E402
import page_builds  # noqa: E402

REAL = b"..." + release.real_sports_url() + b"..."
TEST = b"...https://raw.githubusercontent.com/x/y/0123abcd/tests/device/f.json\0..."
# A wait-only device build: the real address, and the mark.
POLL_ONLY = REAL + b',"miniSportsCustom":"USP-SPORTS-CUSTOM-BUILD"'
# Another address that ends like the real one.
SAME_END = b"...https://example.org/a/sports-data/sports.json\0..."


def stops(call, *args):
    """True when call(*args) stops the script (sys.exit)."""
    try:
        call(*args)
    except SystemExit:
        return True
    return False


def main():
    """Return 0 when every case passes."""
    ini = page_builds.read_ini()
    cases = {
        "no extra flags": not stops(release.refuse_test_settings, {}),
        "other extra flags": not stops(
            release.refuse_test_settings, {"PLATFORMIO_BUILD_FLAGS": "-D X=1"}),
        "test address in the environment": stops(
            release.refuse_test_settings,
            {"PLATFORMIO_BUILD_FLAGS": '-D USP_SPORTS_URL=\\"https://a/b\\"'}),
        "short wait in the environment": stops(
            release.refuse_test_settings,
            {"PLATFORMIO_BUILD_SRC_FLAGS": "-D USP_SPORTS_POLL_MIN=10"}),
        "release image with the real address": not stops(
            release.check_sports_url, "usp_mini_release", REAL, ini),
        "release image with a test address": stops(
            release.check_sports_url, "usp_mini_release", TEST, ini),
        "release image built with only a shorter wait": stops(
            release.check_sports_url, "usp_mini_release", POLL_ONLY, ini),
        "release image with another address of the same ending": stops(
            release.check_sports_url, "usp_mini_release", SAME_END, ini),
        "main C2 image with the mark": stops(
            release.check_sports_url, "usp_mini_c2_noshelly", POLL_ONLY, ini),
        "main C2 image with a test address": stops(
            release.check_sports_url, "usp_mini_c2_noshelly", TEST, ini),
        "loader image": not stops(
            release.check_sports_url, release.LOADER_ENV, TEST, ini),
    }
    for name, ok in cases.items():
        print("PASS" if ok else "FAIL", name)
    failed = [name for name, ok in cases.items() if not ok]
    print("all passed" if not failed else f"{len(failed)} FAILED")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
