#!/usr/bin/env python3
"""Compare the memory use of one firmware variant with its base commit.

CI builds every variant twice on a pull request: from the change and from
the commit the change goes into (the base). This program reads the two
build outputs of PlatformIO and prints the difference, for example:

    Against the base commit 3268559...: RAM 0 bytes, flash 632 bytes

Rules (review A06):
- The RAM and Flash numbers are taken from the last "RAM:" and "Flash:"
  lines of each output (ESP32 builds print the boot loader first).
- A missing or broken size line is an error, never a zero: the program
  then exits with code 1 and CI fails.
- A RAM growth of more than 256 bytes prints a GitHub warning. It is a
  warning, not a failure: a new feature may need the memory.

Usage:
    python3 tools/compare_build_size.py --variant usp_mini_release \\
        --base-commit <sha> --new build.log --base base.log

Exit codes: 0 compared, 1 a size line is missing, 2 wrong arguments.
"""
import argparse
import re
import sys
from pathlib import Path

from loguru import logger

# RAM growth above this many bytes gets a warning
RAM_WARNING_BYTES = 256

# "RAM:   [==        ]  16.4% (used 53811 bytes from 327680 bytes)"
USED = re.compile(r"\(used (\d+) bytes from \d+ bytes\)")


class SizeMissing(ValueError):
    """A build output has no valid RAM or Flash line."""


def used_bytes(log_text, kind):
    """Return the bytes used of `kind` ("RAM" or "Flash") in a build output.

    The last line that starts with "RAM:" or "Flash:" counts (ESP32 builds
    print the boot loader's line first). Raises SizeMissing when there is
    no such line or the last one is broken: an earlier valid line never
    stands in for it, and a missing number is never read as zero.
    """
    lines = [line for line in log_text.splitlines()
             if line.startswith(kind + ":")]
    if not lines:
        raise SizeMissing(f"no {kind} size line")
    match = USED.search(lines[-1])
    if not match:
        raise SizeMissing(f"broken {kind} size line: {lines[-1]!r}")
    return int(match.group(1))


def compare(new_text, base_text):
    """Return (RAM growth, flash growth) in bytes; negative means smaller."""
    ram = used_bytes(new_text, "RAM") - used_bytes(base_text, "RAM")
    flash = used_bytes(new_text, "Flash") - used_bytes(base_text, "Flash")
    return ram, flash


def parse_args(argv):
    """Read the command line."""
    parser = argparse.ArgumentParser(
        description="Compare the memory use of a variant with its base commit.")
    parser.add_argument("--variant", required=True, help="PlatformIO variant")
    parser.add_argument("--base-commit", required=True,
                        help="commit id the change goes into")
    parser.add_argument("--new", required=True, type=Path,
                        help="build output of the change")
    parser.add_argument("--base", required=True, type=Path,
                        help="build output of the base commit")
    return parser.parse_args(argv)


def main(argv=None):
    """Print the difference; return the exit code."""
    args = parse_args(argv)
    logger.remove()
    logger.add(sys.stderr, format="{level}: {message}")
    try:
        ram, flash = compare(args.new.read_text(errors="replace"),
                             args.base.read_text(errors="replace"))
    except (OSError, SizeMissing) as error:
        logger.error(f"{args.variant}: cannot compare: {error}")
        print(f"::error title={args.variant}::Memory use not compared: {error}")
        return 1
    print(f"Against the base commit {args.base_commit}: "
          f"RAM {ram} bytes, flash {flash} bytes")
    if ram > RAM_WARNING_BYTES:
        print(f"::warning title={args.variant}::RAM use grew by {ram} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
