#!/usr/bin/env python3
"""Check that the static RAM of an ESP8266 build stays within its budget.

On the ESP8266 every byte of static RAM (global variables and constant
data that is not kept in flash) is taken from the free memory that the
alert check needs for its secure (TLS) connection. In December 2026 the
static RAM of usp_mini_release grew by 1,336 bytes in one day of merges
without anyone noticing, and the alert check started to run short of
memory (issue 115, PR 119). This check makes such growth visible.

The RAM figure is read from the PlatformIO build output, the last line
that looks like
    RAM:   [=====     ]  52.0% (used 42588 bytes from 81920 bytes)
The budget of each build is kept in tools/ram_budget.json. A change that
really needs more RAM raises the number there in the same pull request,
so the growth is seen in review.

Results:
- above the budget: the check fails;
- less than WARN_BYTES below the budget: a warning, the budget is nearly
  used up;
- otherwise: passed.

Examples:
    pio run -e usp_mini_release | tee build.log
    python3 tools/check_ram_budget.py --variant usp_mini_release \\
        --log build.log
    python3 tools/check_ram_budget.py --help

Exit codes: 0 within the budget (also with a warning), 1 above the
budget, 2 the log or the budget file cannot be read, the RAM line is
missing, or the build has no budget.

Needs: Python 3.8+, loguru (pip install loguru).
"""

import argparse
import json
import sys
from pathlib import Path

from loguru import logger

# The RAM line is read by the same code as the base commit comparison
from compare_build_size import SizeMissing, used_bytes

BUDGET_FILE = Path(__file__).resolve().parent / "ram_budget.json"
WARN_BYTES = 64  # closer than this to the budget: a warning


def load_budgets(path):
    """Return the budgets from the JSON file: {build name: bytes}."""
    return json.loads(Path(path).read_text(encoding="utf-8"))["budgets"]


def verdict(used, budget):
    """"fail", "warn" or "ok" for `used` bytes of RAM against `budget`."""
    if used > budget:
        return "fail"
    return "warn" if budget - used < WARN_BYTES else "ok"


def parse_args(argv):
    """Read the command line."""
    parser = argparse.ArgumentParser(
        description=__doc__.split("\n")[0],
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog=f"A warning is given less than {WARN_BYTES} bytes "
               "below the budget.")
    parser.add_argument("--variant", required=True,
                        help="PlatformIO build name, "
                             "for example usp_mini_release")
    parser.add_argument("--log", required=True, type=Path,
                        help="build output of 'pio run'")
    parser.add_argument("--budgets", type=Path, default=BUDGET_FILE,
                        help="budget file (default: tools/ram_budget.json)")
    return parser.parse_args(argv)


def read_inputs(args):
    """Return (used bytes, budget) or None after logging what is wrong."""
    try:
        budgets = load_budgets(args.budgets)
        used = used_bytes(args.log.read_text(errors="replace"), "RAM")
    except (OSError, SizeMissing, ValueError, KeyError) as error:
        # ValueError: the budget file is not valid JSON
        logger.error("{}: cannot check the RAM: {}", args.variant, error)
        return None
    if args.variant not in budgets:
        logger.error("{}: no RAM budget in {}", args.variant, args.budgets)
        return None
    return used, int(budgets[args.variant])


def main(argv=None):
    """Compare the RAM use with the budget; return the exit code."""
    args = parse_args(argv)
    inputs = read_inputs(args)
    if inputs is None:
        print(f"::error title={args.variant}::RAM budget not checked")
        return 2
    used, budget = inputs
    line = f"{args.variant}: static RAM {used} bytes, budget {budget} bytes"
    result = verdict(used, budget)
    # The "::error" and "::warning" lines are shown by GitHub on the run page
    if result == "fail":
        print(f"::error title=RAM budget::{line}, {used - budget} bytes over. "
              "Free the memory or raise the budget in tools/ram_budget.json")
        logger.error("{}: {} bytes over the budget", line, used - budget)
        return 1
    if result == "warn":
        print(f"::warning title=RAM budget::{line}, "
              f"{budget - used} bytes left")
        logger.warning("{}: the budget is nearly used up", line)
    else:
        logger.success("{}, {} bytes left", line, budget - used)
    return 0


if __name__ == "__main__":
    sys.exit(main())
