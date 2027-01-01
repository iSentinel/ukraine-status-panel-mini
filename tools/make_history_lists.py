#!/usr/bin/env python3
"""Write or check the lists of earlier releases that a panel can go back to.

The settings page shows them after a tick at "Show earlier versions"
(docs/EARLIER_VERSIONS.md). Each board has a list of its own,
firmware/history-<board>.json, with the newest release first:

    {"versions": [{"version": "0.6.2",
                   "files": {"sdc2": {"name": ..., "size": ...,
                                      "sha256": ...}, ...}}]}

A list names the current release of the board (from firmware/latest.json)
and the earlier releases chosen for it in EARLIER below. The current
release is there for a panel with a newer test version.

A release is not added by itself, because an earlier version may have an
error that is worse than the reason to go back. Before a release is added
to EARLIER, check that it keeps the settings of the current firmware. Its
files must stay in firmware/<version>/. The tool checks that every file:

* is named in SHA256SUMS of its folder with the right SHA-256;
* is a whole firmware image of this board and build;
* fits into the program slot of the board.

Nothing is uploaded: commit the lists to the main branch.

Examples:
    python tools/make_history_lists.py           # write the lists
    python tools/make_history_lists.py --check   # fail when one is out of date

Needs: Python 3.8+ and loguru (pip install loguru).
"""

import argparse
import json
import struct
import sys
from pathlib import Path

from loguru import logger

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from build_names import SLOT_BYTES, board_builds  # noqa: E402
from check_release_dir import (  # noqa: E402
    NEW_BOARDS,
    VERSION,
    ReleaseError,
    builds_for,
    read_sums,
    sha256_of,
    version_tuple,
)
from image_target import check_target  # noqa: E402
from verify_release_images import check_build  # noqa: E402

# Board -> earlier releases its owners may go back to. A board that is not
# here gets no list: going back was not tried on it.
# 0.6.1 and older are left out on purpose: they refuse the longer answer of
# SvitloPulse, and 0.6.1 lost alert checks on some panels.
EARLIER = {
    "esp8266": ("0.6.2",),
    "sdc2": ("0.6.2",),
}
# An ESP32 panel keeps this much of its program slot free (beginImage() in
# src/WebPortal.cpp). The slot size of the ESP8266 already allows for it.
ESP32_RESERVE = 8192
# The settings page reads no longer list (HISTORY_MAX in src/webui.html).
HISTORY_LIMIT = 16384


def current_release(root, board):
    """Return the version that the release list of `board` offers now."""
    name = f"latest-{board}.json" if board in NEW_BOARDS else "latest.json"
    version = json.loads((root / name).read_text(encoding="utf-8"))["version"]
    if not VERSION.fullmatch(version):
        raise ReleaseError(f"{name}: not a release version: {version!r}")
    return version


def file_entry(folder, name, build, sums):
    """Check one firmware file and return its entry for the list.

    Args:
        folder: the release folder, for example firmware/0.6.2.
        name: the file name in this folder.
        build: the build it must be, for example "sdc2-nopower".
        sums: file name -> SHA-256, from SHA256SUMS of the folder.

    Returns:
        dict: name, size and SHA-256, as in the release lists.
    """
    path = folder / name
    raw = path.read_bytes()
    digest = sha256_of(path)
    if sums.get(name) != digest:
        raise ReleaseError(f"{name}: SHA-256 differs from SHA256SUMS")
    board = build.split("-")[0]
    room = SLOT_BYTES[board] - (0 if board == "esp8266" else ESP32_RESERVE)
    if len(raw) > room:
        raise ReleaseError(f"{name} has {len(raw)} bytes, more than {room}")
    try:
        check_build(raw, build)
        check_target(raw, build)
    except (ValueError, struct.error) as problem:
        raise ReleaseError(f"{name}: {problem}") from problem
    return {"name": name, "size": len(raw), "sha256": digest}


def release_entry(root, version, board):
    """Return one release of a list: its version and the files of `board`."""
    folder = root / version
    sums = read_sums(folder / "SHA256SUMS")
    made = builds_for(version)   # without builds that are no longer made
    files = {
        build: file_entry(folder, f"usp-mini-{version}{ending}.bin", build, sums)
        for build, ending in board_builds(board).items()
        if build in made
    }
    return {"version": version, "files": files}


def list_text(root, board):
    """Return the text of the list of one board, the newest release first."""
    versions = {current_release(root, board), *EARLIER[board]}
    newest_first = sorted(versions, key=version_tuple, reverse=True)
    releases = [release_entry(root, version, board) for version in newest_first]
    text = json.dumps({"versions": releases}, indent=2) + "\n"
    if len(text) > HISTORY_LIMIT:
        raise ReleaseError(
            f"the list of {board} is longer than {HISTORY_LIMIT} bytes"
        )
    return text


def outputs(root):
    """Return the lists as they must be: path -> text."""
    return {
        root / f"history-{board}.json": list_text(root, board)
        for board in EARLIER
    }


def out_of_date(root):
    """Return the lists that are missing, hold another text or are not ours."""
    wanted = outputs(root)
    old = [
        path
        for path, text in wanted.items()
        if not path.is_file() or path.read_text(encoding="utf-8") != text
    ]
    return old + sorted(set(root.glob("history-*.json")) - set(wanted))


def write_lists(root):
    """Write every list and return their paths."""
    lists = outputs(root)
    for path, text in lists.items():
        path.write_text(text, encoding="utf-8")
        logger.info("{} written", path.name)
    return list(lists)


def main():
    """Write the lists, or with --check only compare them."""
    parser = argparse.ArgumentParser(
        description="Write or check the lists of earlier releases "
        "(history-<board>.json).",
        epilog="See the top of this file for examples.",
    )
    parser.add_argument(
        "--root",
        type=Path,
        default=ROOT / "firmware",
        help="folder with the lists and the version folders "
        "(default: firmware)",
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="write nothing; exit with 1 when a list is out of date",
    )
    args = parser.parse_args()
    try:
        if args.check:
            old = out_of_date(args.root)
            for path in old:
                logger.error(
                    "{} is out of date: run tools/make_history_lists.py",
                    path.name,
                )
            return 1 if old else 0
        logger.success("{} lists written", len(write_lists(args.root)))
    except (ReleaseError, OSError, ValueError, KeyError) as problem:
        logger.error("{}", problem)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
