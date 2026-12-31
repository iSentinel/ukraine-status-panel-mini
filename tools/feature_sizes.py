#!/usr/bin/env python3
"""Measure what each feature costs: one build with it switched off.

First the fullest ready-made build of a board is made, then the same
build without one feature at a time. The table shows how much smaller
the firmware gets. It also shows that the firmware can be built without
each feature at all.

The numbers must not be added up: features share code, and a feature
also takes away the ones that cannot work without it.

Example (about 30 builds, well over an hour):
    python3 tools/feature_sizes.py --board ultra --output sizes.md
    python3 tools/feature_sizes.py --board ultra --only fuel,crypto

Exit code: 1 when a build failed, 0 otherwise.

Needs: Python 3.8+, loguru, platformio, zopfli
(pip install loguru platformio zopfli).
"""

import argparse
import sys
from pathlib import Path

from loguru import logger

from build_custom import ALL_FLAGS, BOARDS, ROOT, base_off, chosen_off, flags_of, make, names_of
from build_commit import build_commit
from feature_list import FEATURES

HEAD = """\
# What each feature costs: {board}

Commit {commit}. With everything: {file} bytes, {free} bytes free,
{ram} bytes of static memory, settings page {page} bytes.

Each row is one build without that feature. Do not add the numbers up:
features share code.

| Left out | Goes with it | Firmware, bytes | Static memory | Settings page |
|---|---|---:|---:|---:|
"""


def row(feature, full, info):
    """The table row of one build; `info` is None when the build failed."""
    if info is None:
        return f"| {feature.title} (`{feature.name}`) | | build failed | | |\n"
    others = [name for name in info["without"]
              if name not in full["without"] and name != feature.name]
    saved = " | ".join(f"{info[key] - full[key]:+}" for key in ("file", "ram", "page"))
    return f"| {feature.title} (`{feature.name}`) | {', '.join(others)} | {saved} |\n"


def measure(board, off):
    """The report of one build, or None when it cannot be built."""
    try:
        return make(board, off)[0]
    except (RuntimeError, ValueError) as error:
        logger.error("Without {}: {}", ", ".join(names_of(off)), error)
        return None


def table(board, flags):
    """Build everything; returns the table and True when all builds worked."""
    base = base_off(board)
    full = make(board, base)[0]
    text = HEAD.format(board=board, commit=build_commit(ROOT), **full)
    worked = True
    for feature in FEATURES:
        if feature.flag not in flags - base:
            continue
        info = measure(board, chosen_off(base, set(), {feature.flag}))
        worked = worked and info is not None
        text += row(feature, full, info)
    return text, worked


def parse_args(argv):
    """Read the command line (see --help)."""
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--board", choices=BOARDS, required=True)
    parser.add_argument("--only", default="", metavar="NAMES",
                        help="measure only these features (names: build_custom.py --list)")
    parser.add_argument("--output", type=Path, help="write the table to this file too")
    return parser.parse_args(argv)


def main(argv=None):
    """Measure the features and print the table."""
    args = parse_args(argv)
    try:
        text, worked = table(args.board, flags_of(args.only) or ALL_FLAGS)
    except (ValueError, RuntimeError) as error:
        logger.error("{}", error)
        return 1
    print(text)
    if args.output:
        args.output.write_text(text, encoding="utf-8")
    return 0 if worked else 1


if __name__ == "__main__":
    sys.exit(main())
