#!/usr/bin/env python3
"""Check that every build has the receive limits of the web page.

The receive limits (src/PortalBodyLimit.h, PR 93) cost about 1 KB of the
program slot. The full SDC2 and C2 builds had no room for them. By the
owner's rule of 17.12.2026 (Shelly goes first when room is short) these
two builds are made without Shelly instead, so that they keep the limits.
This test reads platformio.ini and checks that:

1. no build turns the limits off (-D USP_MINI_BODY_LIMIT=0);
2. the full SDC2 and C2 builds are built without Shelly.

Run: python3 tests/test_body_limit_boards.py (no device, no network).
"""
import sys

from test_fuel_boards import read_envs

LIMITS_OFF = "-D USP_MINI_BODY_LIMIT=0"
SHELLY_OFF = "-D USP_MINI_SHELLY=0"
# The builds that lost Shelly to keep the limits.
BUILDS_WITHOUT_SHELLY = {"usp_mini_sdc2", "usp_mini_c2"}


def check(envs):
    """Steps 1 and 2; returns the list of problems."""
    errors = [f"{name}: not found in platformio.ini"
              for name in sorted(BUILDS_WITHOUT_SHELLY - set(envs))]
    for name, flags in envs.items():
        if LIMITS_OFF in flags:
            errors.append(f"{name}: built without the receive limits")
        if name in BUILDS_WITHOUT_SHELLY and SHELLY_OFF not in flags:
            errors.append(f"{name}: built with Shelly, no room for the limits")
    return errors


def main():
    """Run the checks; print each problem; exit 1 on any."""
    errors = check(read_envs())
    for error in errors:
        print("FAILED:", error)
    print("FAILED" if errors else "all passed")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
