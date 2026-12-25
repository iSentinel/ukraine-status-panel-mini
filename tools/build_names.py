#!/usr/bin/env python3
"""The one list of firmware builds: names, file names and slot sizes.

A panel reports its build name ("variant" in /api/status), for example
"c2-nopower". The update lists use the same name, and the release file of
the build is "usp-mini-<version><ending>.bin", for example
"usp-mini-0.6.2-c2-nopower.bin". The largest file a panel takes depends
on its board only: it is the size of its program slot.

The release tools import this list. The panel and its settings page
cannot, so this script writes the same list for them:

    src/UpdateBuilds.h        for the panel (MiniUpdateCheck.h)
    src/web/update_builds.js  for the settings page (webui.html)

After a change here run this script and then tools/gzip_webui.py.
tests/test_build_names.py fails until that is done.

A build that is not offered as an update (a touch test build, a build
somebody made for one panel) is not in the list: such a panel is offered
nothing.

Examples:
    python3 tools/build_names.py           # write the two files
    python3 tools/build_names.py --check   # fail when one is out of date

Needs: Python 3.8+, loguru (pip install loguru).
"""

import argparse
import json
import sys
from pathlib import Path

from loguru import logger

SRC = Path(__file__).resolve().parent.parent / "src"

# Board -> bytes of its program slot. A new board is added here.
SLOT_BYTES = {
    "esp8266": 1044464,  # 4 MB flash, 1 MB of it for storage
    "sdc2": 1572864,     # 4 MB flash, two slots of 1.5 MB
    "c2": 1572864,
    "nmtv": 1572864,
    "pro": 2228224,      # 8 MB flash, two slots of 2.125 MB
}
# The three builds of a board: end of the build name -> end of the file name.
KINDS = {
    "-noshelly": "",         # the main build
    "": "-shelly",           # with the Shelly voltage screen
    "-nopower": "-nopower",  # alerts and weather, no power schedule
}
# Builds that are no longer made -> the build that replaces them. Panels
# running them are offered the file of the replacing build.
FORMER_BUILDS = {
    "esp8266-full": "esp8266",  # 0.4.2 full build: now the Shelly build
}

CPP_TEXT = """\
#pragma once
// Every build that can be offered as an update.
// Made by tools/build_names.py. Do not edit by hand: change the list
// there and run the tool again (a host test checks this).
#include <stdint.h>

namespace uspmini {{
// One build: its name in the update list (FW_VARIANT), the end of its file
// name after "usp-mini-<version>", and the largest file its board takes.
struct UpdateBuild {{
  const char* variant;
  const char* suffix;
  uint32_t maxSize;
}};

inline constexpr UpdateBuild kUpdateBuilds[] = {{
{esp8266}
#ifndef ARDUINO_ARCH_ESP8266
    // Left out of the ESP8266 builds: there this table takes scarce
    // memory (a few hundred bytes for these rows), and a panel only ever
    // looks up its own build name.
{others}
#endif
}};
}}  // namespace uspmini
"""
JS_TEXT = """\
// Made by tools/build_names.py. Do not edit by hand: change the list
// there and run the tool again.
// The end of each build's file name after "usp-mini-<version>".
var BUILD_FILES={files};
// The largest firmware file each board takes.
var FW_MAX_BY_BOARD={sizes};
"""


def board_builds(board):
    """Return the three builds of a board: build name -> file name ending.

    For example "c2" gives c2-noshelly -> "-c2", c2 -> "-c2-shelly" and
    c2-nopower -> "-c2-nopower". The files of the first board, "esp8266",
    do not name it: esp8266-noshelly -> "".
    """
    start = "" if board == "esp8266" else f"-{board}"
    return {board + kind: start + ending for kind, ending in KINDS.items()}


def listed_builds(board):
    """Return board_builds() and the former builds of the same board."""
    builds = board_builds(board)
    former = {
        name: builds[now] for name, now in FORMER_BUILDS.items() if now in builds
    }
    return {**builds, **former}


def cpp_rows(board):
    """Return the rows of one board in the C++ table."""
    return "\n".join(
        f'    {{"{build}", "{ending}", {SLOT_BYTES[board]}}},'
        for build, ending in listed_builds(board).items()
    )


def cpp_text():
    """Return the text of src/UpdateBuilds.h."""
    others = [cpp_rows(board) for board in SLOT_BYTES if board != "esp8266"]
    return CPP_TEXT.format(esp8266=cpp_rows("esp8266"), others="\n".join(others))


def js_text():
    """Return the text of src/web/update_builds.js."""
    files = {}
    for board in SLOT_BYTES:
        files.update(listed_builds(board))
    compact = {"separators": (",", ":")}
    return JS_TEXT.format(
        files=json.dumps(files, **compact), sizes=json.dumps(SLOT_BYTES, **compact)
    )


def outputs():
    """Return the files this script writes: path -> text."""
    return {
        SRC / "UpdateBuilds.h": cpp_text(),
        SRC / "web" / "update_builds.js": js_text(),
    }


def out_of_date():
    """Return the written files that are missing or hold another text."""
    return [
        path
        for path, text in outputs().items()
        if not path.is_file() or path.read_text(encoding="utf-8") != text
    ]


def main():
    """Write the two files, or with --check only compare them."""
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument(
        "--check",
        action="store_true",
        help="write nothing; exit with 1 when a file is out of date",
    )
    args = parser.parse_args()
    old = out_of_date()
    if args.check:
        for path in old:
            logger.error("{} is out of date: run tools/build_names.py", path)
        return 1 if old else 0
    for path in old:
        # Not write_text(): its "newline" needs Python 3.10.
        with path.open("w", encoding="utf-8", newline="\n") as file:
            file.write(outputs()[path])
        logger.success("{} written; now run tools/gzip_webui.py", path)
    if not old:
        logger.info("nothing to do: both files are up to date")
    return 0


if __name__ == "__main__":
    sys.exit(main())
