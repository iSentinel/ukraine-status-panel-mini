#!/usr/bin/env python3
"""Which settings page each firmware variant gets, and a check of a built image.

A variant that sets a marked feature flag to 0 in platformio.ini gets a
settings page without that feature's parts (docs/WEB_PAGE_PARTS.md). This
script reads the flags of every variant from platformio.ini the way
PlatformIO does ("extends" and "${env:NAME.build_flags}") and:

- lists the feature flags each variant turns off (--list);
- after a build, checks that the image holds the right page (--check):
  the page file the build used has exactly the expected parts, and its
  compressed bytes are inside firmware.bin. A variant that turns nothing
  off must use src/webui.h and must have no page file of its own.

tools/run_web_tests.py --each-build uses the same list to test the page
of every distinct set of flags. The CI job "Build" runs --check.

Examples:
    python3 tools/page_builds.py --list
    python3 tools/page_builds.py --check usp_mini_nmtv_nopower_touch \\
        --image .pio/build/usp_mini_nmtv_nopower_touch/firmware.bin
    python3 tools/page_builds.py --help

Needs: Python 3.8+, loguru (pip install loguru).
"""

import argparse
import configparser
import gzip
import re
import shlex
import sys
from pathlib import Path

from loguru import logger

import gzip_webui

ROOT = Path(__file__).resolve().parent.parent
INI = ROOT / "platformio.ini"
PAGE = "webui.html"
# "${env:NAME.build_flags}": the flags of another variant.
OTHER_FLAGS = re.compile(r"\$\{env:([\w.-]+)\.build_flags\}")


def read_ini(path=INI):
    """platformio.ini as a ConfigParser, comments left out."""
    ini = configparser.ConfigParser(
        interpolation=None,
        comment_prefixes=(";", "#"),
        inline_comment_prefixes=(";",),
    )
    ini.read(path, encoding="utf-8")
    return ini


def build_flags(ini, variant, depth=0):
    """The build_flags text of a variant, with every "${env:...}" filled in.

    A variant without its own build_flags takes those of the variant it
    extends. Raises ValueError for a loop or another kind of "${...}".
    """
    if depth > 20:
        raise ValueError(f"{variant}: 'extends' or build_flags go round in a loop")
    section = ini[f"env:{variant}"]
    if "build_flags" not in section:
        parent = section.get("extends", "")
        return build_flags(ini, parent[4:], depth + 1) if parent.startswith("env:") else ""
    text = OTHER_FLAGS.sub(
        lambda m: build_flags(ini, m.group(1), depth + 1), section["build_flags"]
    )
    if "${" in text:
        raise ValueError(f"{variant}: build_flags has a '${{...}}' this script cannot read")
    return text


def defines(flags_text):
    """The macros of a build_flags text: ["NAME", "NAME=VALUE", ...]."""
    words = shlex.split(flags_text)
    found = []
    for i, word in enumerate(words):
        if word == "-D" and i + 1 < len(words):
            found.append(words[i + 1])
        elif word.startswith("-D") and len(word) > 2:
            found.append(word[2:])
    return found


def variants_off(ini=None):
    """{variant: set of the marked flags it turns off} for every variant."""
    ini = ini or read_ini()
    marked = gzip_webui.page_flags(PAGE)
    return {
        name[4:]: gzip_webui.flags_off(defines(build_flags(ini, name[4:])), marked)
        for name in ini.sections()
        if name.startswith("env:")
    }


def flag_sets(ini=None):
    """Every distinct set of flags off that a variant has, the empty set
    (the full page) left out, smallest first."""
    found = {frozenset(off) for off in variants_off(ini).values() if off}
    return sorted(found, key=lambda off: (len(off), sorted(off)))


def header_blob(path):
    """The gzip bytes of a generated page header."""
    body = Path(path).read_text(encoding="utf-8").split("PROGMEM = {", 1)[1]
    return bytes(int(b, 16) for b in re.findall(r"0x([0-9a-f]{2})", body))


def check_image(variant, image, build_dir):
    """Problems with the page inside one built image ([] when it is right)."""
    off = variants_off()[variant]
    cut = Path(build_dir) / "webui" / gzip_webui.CUT_HEADER
    if not off and cut.exists():
        return [f"{cut} exists, but {variant} turns no page flag off"]
    header = cut if off else ROOT / "src" / "webui.h"
    if not header.exists():
        return [f"{header} is missing: the build did not make the page"]
    blob = header_blob(header)
    problems = []
    if gzip.decompress(blob) != gzip_webui.source(PAGE, frozenset(off)):
        problems.append(f"{header} is not the page without: {sorted(off) or 'nothing'}")
    if blob not in Path(image).read_bytes():
        problems.append(f"the page of {header} is not inside {image}")
    return problems


def parse_args(argv):
    """Read the command line (see --help)."""
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--list", action="store_true",
                        help="print the flags each variant turns off")
    parser.add_argument("--check", metavar="VARIANT",
                        help="check the page inside the image of VARIANT")
    parser.add_argument("--image", type=Path,
                        help="firmware.bin of VARIANT (default: .pio/build/VARIANT/firmware.bin)")
    return parser.parse_args(argv)


def main(argv=None):
    """Run --list or --check; exit code 1 when a check fails."""
    args = parse_args(sys.argv[1:] if argv is None else argv)
    if args.list:
        for variant, off in variants_off().items():
            print(f"{variant}: {', '.join(sorted(off)) or 'full page'}")
    if args.check:
        build_dir = ROOT / ".pio" / "build" / args.check
        image = args.image or build_dir / "firmware.bin"
        problems = check_image(args.check, image, build_dir)
        for problem in problems:
            logger.error(problem)
        if problems:
            return 1
        off = variants_off()[args.check]
        logger.success("{}: page {} is inside the image", args.check,
                       "without " + ", ".join(sorted(off)) if off else "with every part")
    return 0


if __name__ == "__main__":
    sys.exit(main())
