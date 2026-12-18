#!/usr/bin/env python3
"""Check that every build has the receive limits of the web page.

The receive limits (src/PortalBodyLimit.h, PR 93) cost about 1 KB of the
program slot. Only the full SDC2 and C2 builds had no room for them; those
builds are no longer made (PR 97, Shelly dropped first), so no build may
set -D USP_MINI_BODY_LIMIT=0 now. This test reads platformio.ini and
checks that.

Run: python3 tests/test_body_limit_boards.py (no device, no network).
"""
import sys

from test_fuel_boards import read_envs

LIMITS_OFF = "-D USP_MINI_BODY_LIMIT=0"


def check_flag(envs):
    """Return a problem for each build that leaves the limits out."""
    return [f"{name}: lost the receive limits"
            for name, flags in sorted(envs.items()) if LIMITS_OFF in flags]


def main():
    """Run the check; print each problem; exit 1 on any."""
    errors = check_flag(read_envs())
    for error in errors:
        print("FAILED:", error)
    print("FAILED" if errors else "all passed: every build has the limits")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
