#!/usr/bin/env python3
"""Check which builds have the Formula 1 screen (docs/SPORTS.md).

The owner chose to leave the screen out where the 1.5 MB slot kept less
than 8 KB free with it: the full NM-TV-154 build usp_mini_nmtv
(17.12.2026) and the main SDC2 and C2 builds usp_mini_sdc2_noshelly and
usp_mini_c2_noshelly (18.12.2026). The other NM-TV-154 builds, the SDC2
and C2 _nopower builds, the Pro and the ESP8266 builds keep it. This test
reads platformio.ini (with the reader of tests/test_fuel_boards.py) and
checks exactly that, and that no
build sets the device-check settings USP_SPORTS_URL or
USP_SPORTS_POLL_MIN (only a hand-made test image may set them).

Run: python3 tests/test_sports_boards.py (no device, no network).
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_fuel_boards import read_envs  # noqa: E402

SPORTS_OFF = "USP_MINI_SPORTS=0"   # read_envs() gives "NAME=VALUE" macros
# The only builds without the screen.
WITHOUT = {"usp_mini_nmtv", "usp_mini_sdc2_noshelly", "usp_mini_c2_noshelly"}
# Settings for a check on a device only: a published build keeps the
# real calendar address and the six-hour wait of src/MiniSports.h.
TEST_ONLY = ("USP_SPORTS_URL", "USP_SPORTS_POLL_MIN")


def main():
    """Return 0 when the flag is on exactly the builds of WITHOUT."""
    envs = read_envs()
    off = {name for name, flags in envs.items() if SPORTS_OFF in flags}
    print("builds without the Formula 1 screen:", ", ".join(sorted(off)))
    errors = [f"{name}: missing from platformio.ini" for name in WITHOUT - set(envs)]
    errors += [f"{name}: should keep the screen" for name in off - WITHOUT]
    errors += [f"{name}: should not have the screen" for name in WITHOUT - off]
    ini_text = (Path(__file__).resolve().parents[1] / "platformio.ini").read_text()
    errors += [f"platformio.ini sets {word}" for word in TEST_ONLY if word in ini_text]
    errors += [f"{name}: sets {word}" for name, flags in envs.items()
               for word in TEST_ONLY
               if any(flag.split("=")[0] == word for flag in flags)]
    for error in errors:
        print("FAILED:", error)
    print("all passed" if not errors else "FAILED")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
