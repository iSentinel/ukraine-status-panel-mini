#!/usr/bin/env python3
"""Check which builds show the weather on the clock screen (docs/BUILD.md).

The weather picture and temperature in the date line of the clock screen
(src/MiniClockWeather.h, PR 85) cost about 1.1 KB of the program slot.
The full SDC2 and C2 builds had no room for that and were built with
-D USP_MINI_CLOCK_WEATHER=0. Since the owner's rule of 17.12.2026 (Shelly
goes first when room is short) they are built without Shelly instead and
keep the weather. This test reads platformio.ini and checks that:

1. exactly the builds of BUILDS_WITHOUT (none now) have the flag;
2. every other build, their variants without Shelly too, keeps the
   feature;
3. every build still names its board, so moving the shared flags of a
   board to their own section lost nothing.

Run: python3 tests/test_clock_weather_boards.py (no device, no network).
"""
import sys

from test_fuel_boards import read_envs

WEATHER_OFF = "-D USP_MINI_CLOCK_WEATHER=0"
# The builds without the weather on the clock screen.
BUILDS_WITHOUT = set()
# The board flag that every SDC2 and C2 build must still have.
BOARD_FLAGS = {"usp_mini_sdc2": "-D USP_BOARD_SDC2", "usp_mini_c2": "-D USP_BOARD_C2"}


def check_flag(envs):
    """Steps 1 and 2: the flag is on the listed builds and nowhere else."""
    errors = []
    for name in sorted(BUILDS_WITHOUT - set(envs)):
        errors.append(f"{name}: not found in platformio.ini")
    for name, flags in envs.items():
        off = WEATHER_OFF in flags
        if name in BUILDS_WITHOUT and not off:
            errors.append(f"{name}: built with the clock weather, no room for it")
        if name not in BUILDS_WITHOUT and off:
            errors.append(f"{name}: lost the clock weather")
        if "${" in flags:
            errors.append(f"{name}: a flags reference was not resolved")
    return errors


def check_boards(envs):
    """Step 3: each SDC2 and C2 build, reduced ones too, names its board."""
    errors = []
    for name, flags in envs.items():
        for prefix, board in BOARD_FLAGS.items():
            if name.startswith(prefix) and board not in flags:
                errors.append(f"{name}: the flag {board} is missing")
    return errors


def main():
    """Run the checks; print each problem; exit 1 on any."""
    envs = read_envs()
    errors = check_flag(envs) + check_boards(envs)
    for error in errors:
        print("FAILED:", error)
    print(f"Builds without the clock weather: {', '.join(sorted(BUILDS_WITHOUT)) or 'none'}")
    print("FAILED" if errors else "all passed")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
