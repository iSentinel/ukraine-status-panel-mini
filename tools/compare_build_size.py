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

With --new-dir and --base-dir (the two project folders, after the build)
it also shows where the change is (PR #117):
- the size of the update file (.pio/build/<variant>/firmware.bin);
- the size of the compressed settings page inside it (the page of the
  variant, docs/WEB_PAGE_PARTS.md; "not in the image" for the loader);
- every section of firmware.elf that takes room on the device and
  changed in size;
- the TOP_SYMBOLS symbols whose size changed the most.
A missing or broken file is an error there too.

Usage:
    python3 tools/compare_build_size.py --variant usp_mini_release \\
        --base-commit <sha> --new build.log --base base.log
    python3 tools/compare_build_size.py --variant usp_mini_release \\
        --base-commit <sha> --new build.log --base base.log \\
        --new-dir . --base-dir ../base
    python3 tools/compare_build_size.py --help

Exit codes: 0 compared, 1 a size line is missing, 2 wrong arguments.
"""
import argparse
import re
import sys
from pathlib import Path

from loguru import logger

from elf_sizes import ElfError, read_elf
from page_builds import header_blob

# RAM growth above this many bytes gets a warning
RAM_WARNING_BYTES = 256
# How many symbols with the largest size change are listed
TOP_SYMBOLS = 10
# Name of the settings page of a variant that cuts parts of it, in its
# build folder (tools/gzip_webui.py, CUT_HEADER), and of the full page
CUT_PAGE = Path("webui") / "webui_cut.h"
FULL_PAGE = Path("src") / "webui.h"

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


def build_sizes(root, variant):
    """The sizes of one build in the project folder `root`.

    Returns a dict: "bin" (bytes of firmware.bin), "page" (bytes of the
    compressed settings page inside it, or None when the image holds no
    settings page, as the loader), "sections" and "symbols" (bytes by
    name, from firmware.elf, see elf_sizes.read_elf()).
    Raises OSError or ElfError for a missing or broken file.
    """
    build = Path(root) / ".pio" / "build" / variant
    image = (build / "firmware.bin").read_bytes()
    sections, symbols = read_elf(build / "firmware.elf")
    cut = build / CUT_PAGE
    header = cut if cut.exists() else Path(root) / FULL_PAGE
    page = header_blob(header) if header.exists() else b""
    return {"bin": len(image),
            "page": len(page) if page and page in image else None,
            "sections": sections, "symbols": symbols}


def changes(new, base):
    """Names whose size differs, as {name: (new bytes, change)}.

    A name found on one side only counts as 0 bytes on the other.
    """
    found = {}
    for name in set(new) | set(base):
        change = new.get(name, 0) - base.get(name, 0)
        if change:
            found[name] = (new.get(name, 0), change)
    return found


def signed(number):
    """A size change as text with its sign, for example "+12" or "-8"."""
    return f"{number:+d}"


def detail_lines(new, base):
    """The lines of the detailed report for two build_sizes() results."""
    lines = [f"Update file: {new['bin']} bytes "
             f"({signed(new['bin'] - base['bin'])})"]
    if new["page"] is None or base["page"] is None:
        lines.append("Settings page: not in the image")
    else:
        lines.append(f"Settings page (compressed): {new['page']} bytes "
                     f"({signed(new['page'] - base['page'])})")
    sections = changes(new["sections"], base["sections"])
    lines.append("Sections that changed:" + ("" if sections else " none"))
    for name, (size, change) in sorted(sections.items()):
        lines.append(f"  {name}: {size} bytes ({signed(change)})")
    symbols = sorted(changes(new["symbols"], base["symbols"]).items(),
                     key=lambda item: (-abs(item[1][1]), item[0]))
    lines.append(f"Largest symbol changes (top {TOP_SYMBOLS}):"
                 + ("" if symbols else " none"))
    for name, (size, change) in symbols[:TOP_SYMBOLS]:
        lines.append(f"  {name}: {size} bytes ({signed(change)})")
    return lines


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
    parser.add_argument("--new-dir", type=Path,
                        help="project folder of the change, after the build "
                        "(with --base-dir: show file, page, section and "
                        "symbol sizes)")
    parser.add_argument("--base-dir", type=Path,
                        help="project folder of the base commit, after the "
                        "build")
    args = parser.parse_args(argv)
    if (args.new_dir is None) != (args.base_dir is None):
        parser.error("--new-dir and --base-dir go together")
    return args


def main(argv=None):
    """Print the difference; return the exit code."""
    args = parse_args(argv)
    logger.remove()
    logger.add(sys.stderr, format="{level}: {message}")
    try:
        ram, flash = compare(args.new.read_text(errors="replace"),
                             args.base.read_text(errors="replace"))
        details = detail_lines(build_sizes(args.new_dir, args.variant),
                               build_sizes(args.base_dir, args.variant)) \
            if args.new_dir else []
    except (OSError, SizeMissing, ElfError) as error:
        logger.error(f"{args.variant}: cannot compare: {error}")
        print(f"::error title={args.variant}::Memory use not compared: {error}")
        return 1
    print(f"Against the base commit {args.base_commit}: "
          f"RAM {ram} bytes, flash {flash} bytes")
    for line in details:
        print(line)
    if ram > RAM_WARNING_BYTES:
        print(f"::warning title={args.variant}::RAM use grew by {ram} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
