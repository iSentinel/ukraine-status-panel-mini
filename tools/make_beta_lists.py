#!/usr/bin/env python3
"""Write or check the test lists for panels that take test versions.

A panel with the setting "Get test versions" reads the list of its board,
firmware/beta-<board>.json, instead of firmware/latest.json. A test list
has the same shape: the version and, for each build of that board, its
file name, size and SHA-256. The panel reads at most 2048 bytes, which is
why every board has a small list of its own.

A test list names the newest build for testers:

* a test version such as 0.6.1-dev3, whose files are in
  firmware/0.6.1-dev3/, or
* the latest release, when no newer test build exists.

This tool cuts the list of a whole set (latest.json, as written by
tools/build_release_set.py) into the lists of the boards. Nothing is
uploaded: commit the lists and the files they name to the main branch.

Examples:
    After a release, every test list names the release:
        python tools/make_beta_lists.py firmware/latest.json
    A test build for the SDC2 only (files are in firmware/0.6.1-dev3/):
        python tools/make_beta_lists.py dist/latest.json --board sdc2
    Check the lists in firmware/ against the files they name:
        python tools/make_beta_lists.py --check

Needs: Python 3.8+ and loguru (pip install loguru).
"""

import argparse
import json
import re
import sys
from pathlib import Path

from loguru import logger

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from check_release_dir import VERSION, ReleaseError, sha256_of  # noqa: E402

# A release ("0.6.1") or a test version ("0.6.1-dev3"): the label after "-"
# starts with a small letter or a digit and has only such letters, digits,
# "." and "-". The panel uses the same rule (src/MiniUpdateCheck.h).
LIST_VERSION = re.compile(VERSION.pattern + r"(-[a-z0-9][a-z0-9.-]*)?")
VERSION_LIMIT = 20  # characters; the panel keeps no longer version
BODY_LIMIT = 2048  # bytes; the panel reads no longer list (MiniClient.cpp)


def parse_args():
    """Read the command line options.

    Returns:
        argparse.Namespace: the options chosen by the user.
    """
    parser = argparse.ArgumentParser(
        description="Write or check the test lists (beta-<board>.json).",
        epilog="See the top of this file for examples.",
    )
    parser.add_argument(
        "source",
        nargs="?",
        type=Path,
        help="list of a whole set to cut up, for example dist/latest.json",
    )
    parser.add_argument(
        "--board",
        action="append",
        help="write only this board's list (may be given more than once); "
        "default: every board of the source list",
    )
    parser.add_argument(
        "--out",
        type=Path,
        default=ROOT / "firmware",
        help="folder with the test lists and the version folders "
        "(default: firmware)",
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="write nothing; check the lists in --out and their files",
    )
    return parser.parse_args()


def board_of(build):
    """Return the board of a build name: "sdc2" for "sdc2-noshelly"."""
    return build.split("-")[0]


def check_version(version):
    """Stop with ReleaseError unless `version` can stand in a test list."""
    if not isinstance(version, str) or not LIST_VERSION.fullmatch(version):
        raise ReleaseError(f"not a release or test version: {version!r}")
    if len(version) > VERSION_LIMIT:
        raise ReleaseError(
            f"version {version} is longer than {VERSION_LIMIT} characters"
        )


def split_by_board(listing):
    """Cut the list of a whole set into one list for each board.

    Args:
        listing: dict read from latest.json: {"version": ..., "files": ...}.

    Returns:
        dict: board name -> list with only the builds of that board.
    """
    check_version(listing.get("version"))
    files = listing.get("files")
    if not isinstance(files, dict) or not files:
        raise ReleaseError("the source list has no files")
    boards = {}
    for build, entry in files.items():
        board = boards.setdefault(
            board_of(build), {"version": listing["version"], "files": {}}
        )
        board["files"][build] = entry
    return boards


def list_text(listing):
    """Return a test list as the text of its file; refuse a long one."""
    text = json.dumps(listing, indent=2) + "\n"
    if len(text.encode("utf-8")) > BODY_LIMIT:
        raise ReleaseError(
            f"a test list is longer than {BODY_LIMIT} bytes: "
            "the panel could not read it"
        )
    return text


def write_lists(source, chosen, out):
    """Write beta-<board>.json for the chosen boards of the source list.

    Args:
        source: path of the list of a whole set (latest.json).
        chosen: board names to write, or None for every board in the list.
        out: folder that gets the test lists.

    Returns:
        list: the written files.
    """
    boards = split_by_board(json.loads(source.read_text(encoding="utf-8")))
    unknown = set(chosen or ()) - set(boards)
    if unknown:
        raise ReleaseError(
            f"no builds in {source} for: {', '.join(sorted(unknown))}"
        )
    written = []
    for board in sorted(chosen or boards):
        target = out / f"beta-{board}.json"
        target.write_text(list_text(boards[board]), encoding="utf-8")
        logger.info(
            "{}: version {}, {} builds",
            target.name,
            boards[board]["version"],
            len(boards[board]["files"]),
        )
        written.append(target)
    return written


def check_entry(root, board, version, build, entry):
    """Check one build of a test list against the file it names."""
    if board_of(build) != board:
        raise ReleaseError(f"beta-{board}.json lists another board: {build}")
    path = root / version / str(entry.get("name", ""))
    if not path.is_file():
        raise ReleaseError(f"beta-{board}.json {build}: no file {path}")
    if entry.get("size") != path.stat().st_size:
        raise ReleaseError(
            f"beta-{board}.json {build}: size differs from {path.name}"
        )
    if entry.get("sha256") != sha256_of(path):
        raise ReleaseError(
            f"beta-{board}.json {build}: SHA-256 differs from {path.name}"
        )


def check_lists(root):
    """Check every test list in `root` and the files the lists name.

    A list must be short enough for the panel, name a release or a test
    version, have builds of its own board only, and each build's file must
    be in <root>/<version>/ with the listed size and SHA-256.

    Returns:
        int: the number of checked lists.
    """
    lists = sorted(root.glob("beta-*.json"))
    for path in lists:
        board = path.stem[len("beta-"):]
        text = path.read_text(encoding="utf-8")
        listing = json.loads(text)
        if list_text(listing) != text:
            raise ReleaseError(
                f"{path.name} is not as this tool writes it: make it again"
            )
        boards = split_by_board(listing)
        if set(boards) != {board}:
            raise ReleaseError(f"{path.name} lists builds of another board")
        for build, entry in listing["files"].items():
            check_entry(root, board, listing["version"], build, entry)
        logger.info("ok: {} (version {})", path.name, listing["version"])
    return len(lists)


def main():
    """Write the test lists, or check them with --check."""
    args = parse_args()
    try:
        if args.check:
            count = check_lists(args.out)
            logger.success("{} test lists are consistent", count)
        elif args.source:
            written = write_lists(args.source, args.board, args.out)
            logger.success("{} test lists written", len(written))
        else:
            sys.exit("give the list to cut up, or --check (see --help)")
    except (ReleaseError, OSError, ValueError) as problem:
        logger.error("{}", problem)
        sys.exit(1)


if __name__ == "__main__":
    main()
