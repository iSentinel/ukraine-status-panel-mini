#!/usr/bin/env python3
"""Keep the tables of docs/FIRMWARE_MATRIX.md up to date.

Two tables in that page are made by this script, never by hand, so they
always describe the current firmware:

1. "Published update lists": every list in firmware/ (latest*.json and
   beta-*.json), the version it offers and how many panel files it names.
2. "Builds of the current source": the version in src/config.h and every
   update file that tools/build_release_set.py makes, with the features
   that its build flags in platformio.ini turn on or off.

A feature is on when its flag is not set to 0 by the build and its
default in the source headers is 1 ("#ifndef FLAG / #define FLAG 1").
The AIDA64 screen and the alert map have the default 0, so they are on
only where a build sets their flag to 1.
A feature that needs another one (tools/feature_list.py) is off whenever
that one is off, for example the Shelly meter without the outage schedule.
Every build has monobank. An ESP8266 build asks the bank itself only with
the flag USP_MINI_MONO_IRAM=1 (docs/ULTRA_MONOBANK_IRAM.md); without it
the rates come from the project's file (docs/MONOBANK_RATES_FILE.md), and
the table says "File".

Each table sits between its own marker lines in the page (marker()).

Examples:
    python3 tools/firmware_matrix.py            # write the tables
    python3 tools/firmware_matrix.py --check    # CI: are they current?
    python3 tools/firmware_matrix.py --help

Exit codes: 0 written or current, 1 the page is out of date or has no
markers.

Needs: Python 3.8+, loguru (pip install loguru).
"""
import argparse
import json
import re
import sys
from pathlib import Path

from loguru import logger

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import page_builds  # noqa: E402
from build_release_set import (  # noqa: E402
    ESP32_BOARDS, IMAGES, board_images, read_define)
from feature_list import with_dependents  # noqa: E402

PAGE = ROOT / "docs" / "FIRMWARE_MATRIX.md"
# Column title -> the build flag of the feature.
FEATURES = {
    "Power + bot": "USP_MINI_POWER",
    "Shelly": "USP_MINI_SHELLY",
    "Totals": "USP_MINI_POWER_TOTALS",
    "Home diagnostics": "USP_MINI_HOME_DIAG",
    "Fuel": "USP_MINI_FUEL",
    "MQTT out": "USP_MINI_MQTT",
    "Widgets": "USP_MINI_WIDGETS",
    "MQTT in": "USP_MINI_MQTT_WIDGETS",
    "F1": "USP_MINI_SPORTS",
    "AIDA64": "USP_MINI_AIDA64",
    "Alert map": "USP_MINI_ALERT_MAP",
    "Own alert server": "USP_MINI_ALERT_RELAY",
}
# The board whose panels ask monobank itself only when the build has
# MONOBANK_FLAG; otherwise they read the project's file with its rates
# (monoFromFile() in src/MiniCurrency.h).
MONOBANK_FLAG_BOARD = "esp8266"
MONOBANK_FLAG = "USP_MINI_MONO_IRAM=1"


def source_version():
    """The version in src/config.h: FW_VERSION and FW_VERSION_SUFFIX."""
    text = (ROOT / "src" / "config.h").read_text(encoding="utf-8")
    return (read_define(text, "FW_VERSION") or "?") + \
        (read_define(text, "FW_VERSION_SUFFIX") or "")


def header_default(flag):
    """The default of `flag` in src/*.h (its "#ifndef" block), or 1."""
    pattern = re.compile(
        rf"#ifndef {flag}\s*\n\s*#define {flag} (\d+)", re.MULTILINE)
    for header in sorted((ROOT / "src").glob("*.h")):
        found = pattern.search(header.read_text(encoding="utf-8"))
        if found:
            return int(found.group(1))
    return 1


def features_on(defines):
    """The flags of FEATURES that a build with `defines` has on."""
    values = dict(d.partition("=")[::2] for d in defines)
    on = {flag for flag in FEATURES.values()
          if values.get(flag, str(header_default(flag))) != "0"}
    # A feature that needs one that is off is off too.
    return on - with_dependents(set(FEATURES.values()) - on)


def release_builds():
    """PlatformIO environment -> (file name suffix, status variant)."""
    builds = dict(IMAGES)
    for board in ESP32_BOARDS:
        builds.update(board_images(board))
    return builds


def monobank_cell(variant, defines):
    """The monobank cell of the build of status `variant`: "Yes" when it
    asks the bank itself, "File" when it reads the project's file."""
    direct = (not variant.startswith(MONOBANK_FLAG_BOARD)
              or MONOBANK_FLAG in defines)
    return "Yes" if direct else "File"


def mark(present):
    """A table cell: "Yes" or a dash."""
    return "Yes" if present else "—"


def build_rows(ini):
    """One table row (a list of cells) per update file of the source."""
    rows = []
    for env, (suffix, variant) in release_builds().items():
        defines = page_builds.effective_defines(ini, env)
        on = features_on(defines)
        cells = [f"`{variant}`", f"`usp-mini-<v>{suffix}.bin`"]
        cells += [mark(flag in on) for flag in FEATURES.values()]
        cells.insert(2 + list(FEATURES).index("MQTT out"),
                     monobank_cell(variant, defines))
        rows.append(cells)
    return rows


def list_rows(folder):
    """One row per published update list: file, version, panel files.

    The lists of earlier versions (history-*.json) offer no update.
    """
    rows = []
    for path in sorted({*folder.glob("latest*.json"), *folder.glob("beta-*.json")}):
        data = json.loads(path.read_text(encoding="utf-8"))
        files = data.get("files", {})
        names = {entry.get("name") for entry in files.values()}
        link = f"[{path.name}](../firmware/{path.name})"
        rows.append([link, f"`{data.get('version', '?')}`",
                     str(len(names))])
    return rows


def table(header, rows):
    """A Markdown table from a list of titles and rows of cells."""
    lines = ["| " + " | ".join(header) + " |",
             "|" + "|".join("---" for _ in header) + "|"]
    lines += ["| " + " | ".join(row) + " |" for row in rows]
    return "\n".join(lines)


def lists_text():
    """The table of the published update lists."""
    return table(["List", "Version", "Panel files"],
                 list_rows(ROOT / "firmware"))


def builds_text():
    """The version of the source and the table of its builds."""
    columns = list(FEATURES)
    columns.insert(columns.index("MQTT out"), "monobank")
    return "\n".join([
        f"Version in the source: `{source_version()}`.", "",
        table(["Status variant", "Update file"] + columns,
              build_rows(page_builds.read_ini()))])


# Name of each table in its marker lines -> the function that makes it.
TABLES = {"lists": lists_text, "builds": builds_text}


def marker(name, end=False):
    """The marker line before (or after, `end`) the table `name`."""
    if end:
        return f"<!-- END {name}: tools/firmware_matrix.py -->"
    return f"<!-- BEGIN {name}: made by tools/firmware_matrix.py, " \
        "do not edit -->"


def updated_page(text):
    """The page text with fresh tables; ValueError for missing markers."""
    for name, make in TABLES.items():
        start, end = text.find(marker(name)), text.find(marker(name, True))
        if start < 0 or end < start:
            raise ValueError(f"{PAGE.name} has no markers of table {name}")
        text = text[:start + len(marker(name))] + "\n" + make() + "\n" + \
            text[end:]
    return text


def parse_args(argv=None):
    """Read the command line (see --help)."""
    parser = argparse.ArgumentParser(
        description=__doc__.split("\n")[0],
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="Example: python3 tools/firmware_matrix.py --check")
    parser.add_argument("--check", action="store_true",
                        help="only check that the tables are current "
                        "(exit code 1 when not); writes nothing")
    return parser.parse_args(argv)


def main(argv=None):
    """Write or check the tables; return the exit code."""
    args = parse_args(argv)
    text = PAGE.read_text(encoding="utf-8")
    try:
        fresh = updated_page(text)
    except ValueError as error:
        logger.error(str(error))
        return 1
    if args.check:
        if fresh != text:
            logger.error("{} is out of date: run python3 "
                         "tools/firmware_matrix.py", PAGE.name)
            return 1
        logger.info("{}: the tables are current", PAGE.name)
        return 0
    PAGE.write_text(fresh, encoding="utf-8")
    logger.info("{}: tables written", PAGE.name)
    return 0


if __name__ == "__main__":
    sys.exit(main())
