#!/usr/bin/env python3
"""Check which builds have the receive limits of the web page.

The receive limits (src/PortalBodyLimit.h, PR 93) cost about 1 KB of the
program slot. The full SDC2 and C2 builds have no room for that, so they
are built with -D USP_MINI_BODY_LIMIT=0 (owner's choice of 17.12.2026).
This test reads platformio.ini and checks that exactly these two builds
have the flag and every other build, their variants without Shelly too,
keeps the limits.

Run: python3 tests/test_body_limit_boards.py (no device, no network).
"""
import sys

from test_fuel_boards import read_envs

LIMITS_OFF = "-D USP_MINI_BODY_LIMIT=0"
# The builds without the receive limits.
BUILDS_WITHOUT = {"usp_mini_sdc2", "usp_mini_c2"}


def check_flag(envs):
    """The flag is on the listed builds and nowhere else."""
    errors = [f"{name}: not found in platformio.ini"
              for name in sorted(BUILDS_WITHOUT - set(envs))]
    for name, flags in envs.items():
        off = LIMITS_OFF in flags
        if name in BUILDS_WITHOUT and not off:
            errors.append(f"{name}: built with the receive limits, no room for them")
        if name not in BUILDS_WITHOUT and off:
            errors.append(f"{name}: lost the receive limits")
    return errors


def main():
    """Run the check; print each problem; exit 1 on any."""
    errors = check_flag(read_envs())
    for error in errors:
        print("FAILED:", error)
    print(f"Builds without the receive limits: {', '.join(sorted(BUILDS_WITHOUT))}")
    print("FAILED" if errors else "all passed")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
