#!/usr/bin/env python3
"""Check the files of one release folder before they are published.

The release job (.github/workflows/release.yml) runs this on
firmware/<version>/. It stops the release when:

* the version is not three plain numbers, such as 0.4.4 (the same rule as
  the panel, src/MiniUpdateCheck.h);
* SHA256SUMS is malformed, names a file twice, names a missing file, or a
  file's SHA-256 differs;
* the folder has a .bin file that SHA256SUMS does not name (a file left
  over from an older build would otherwise be published too);
* a panel image does not carry the version in its name;
* a file in the folder is a link (symlink) instead of a real file;
* from 0.5.0 on, the set of files is not exactly the one of a release:
  the six panel images (three for the ESP8266, three for the SDC2), our
  loader (at most 464 KB) and, if present, the official smalltv-mod spare
  loader (checked by its SHA-256). From 0.6.0 on the set also has three
  panel images for each of the C2, NM-TV-154 and Pro boards, and one
  factory file per board (the main build with the boot loader and the
  memory layout, for the first install over a cable);
* firmware/latest.json is for another version (unless --historical is
  given, to publish an older release again), or a file, size or SHA-256 in
  it differs from the folder, or from 0.5.0 on it does not list exactly
  the ESP8266 and SDC2 builds of the release (and never a loader);
* from 0.6.0 on, one of the lists firmware/latest-c2.json,
  latest-nmtv.json or latest-pro.json is missing or fails the same checks
  for the three builds of its board;
* from 0.6.1 on, the list of a board that is not tested on hardware
  (C2, NM-TV-154 and Pro until they are added to TESTED_BOARDS) offers
  the new release. Such a list stays at an older release, and its files
  must still be in firmware/<that version>/. The new release reaches
  these boards only through their test list (beta-<board>.json), that
  is, only on panels with "Get test versions" ticked;
* a list is larger than 2048 bytes: a panel does not read more, and the
  panels of 0.5.x read latest.json with the same limit. This is why the
  newer boards have lists of their own.

Usage:
    python3 tools/check_release_dir.py 0.5.0
    python3 tools/check_release_dir.py 0.5.0 --root firmware
    python3 tools/check_release_dir.py 0.4.5 --historical

Needs: Python 3.8+ and loguru (pip install loguru).
"""

import argparse
import hashlib
import json
import re
import sys
from pathlib import Path

from loguru import logger

VERSION = re.compile(
    r"(0|[1-9][0-9]{0,2})\.(0|[1-9][0-9]{0,2})\.(0|[1-9][0-9]{0,2})"
)
SUM_LINE = re.compile(r"([0-9a-f]{64})  ([\w.-]+\.bin)")


def board_builds(board):
    """Return the three builds of one ESP32 board, as in BUILD_FILES.

    For example board "c2" gives c2-noshelly -> "-c2", c2 -> "-c2-shelly"
    and c2-nopower -> "-c2-nopower".
    """
    return {
        f"{board}-noshelly": f"-{board}",
        board: f"-{board}-shelly",
        f"{board}-nopower": f"-{board}-nopower",
    }


# Build name in latest.json -> end of its file name after "usp-mini-<version>".
# The panel (src/MiniUpdateCheck.h) and the web page use the same table.
BUILD_FILES = {
    "esp8266-noshelly": "",
    "esp8266": "-shelly",
    "esp8266-nopower": "-nopower",
    "esp8266-full": "-shelly",  # the 0.4.2 full build now gets -shelly
    **board_builds("sdc2"),
}
# The full set of files is checked from this version on; older releases
# had other sets (no SDC2, no own loader).
INVENTORY_FROM = (0, 5, 0)
# Boards released from 0.6.0 on. Each also gets one factory file (main
# build) for the first install over a cable.
NEW_BOARDS = ("c2", "nmtv", "pro")
NEW_BOARDS_FROM = (0, 6, 0)
# Boards of NEW_BOARDS whose exact release file was tested on a real
# device (see ROADMAP.md, "Devices"). Only these get a new release through
# their release list (latest-<board>.json). Add a board here, in its own
# pull request, once its test is done.
TESTED_BOARDS = ()
# The first release that holds back the lists of untested boards. 0.6.0
# was the first release of these boards, so their lists name it.
HELD_FROM = (0, 6, 1)
# A panel reads at most this many bytes of a list (kBodyMax in
# src/MiniClient.cpp; the released 0.5.x panels have the same limit).
LIST_LIMIT = 2048
LOADER_LIMIT = 464 * 1024
SPARE_LOADER = "smalltv-mod-loader-v3.17.0.bin"
SPARE_LOADER_SHA256 = (
    "cf854fd542a2cfb5b6259b353d85355a14fe302608093bb16f82388b1845a923"
)


class ReleaseError(Exception):
    """A problem that must stop the release."""


def sha256_of(path):
    """Return the SHA-256 of a file as lowercase hex."""
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for block in iter(lambda: handle.read(65536), b""):
            digest.update(block)
    return digest.hexdigest()


def read_sums(path):
    """Read SHA256SUMS into {file name: SHA-256}; refuse bad or repeated lines.
    """
    sums = {}
    for number, line in enumerate(
        path.read_text(encoding="utf-8").splitlines(), 1
    ):
        match = SUM_LINE.fullmatch(line)
        if not match:
            raise ReleaseError(
                f"SHA256SUMS line {number} is not '<sha256>  <name>.bin'"
            )
        digest, name = match.groups()
        if name in sums:
            raise ReleaseError(f"SHA256SUMS names {name} twice")
        sums[name] = digest
    if not sums:
        raise ReleaseError("SHA256SUMS is empty")
    return sums


def version_tuple(version):
    """Return "0.5.0" as (0, 5, 0), for comparing versions."""
    return tuple(int(part) for part in version.split("."))


def release_lists():
    """Return list file name -> its builds, for every list of a release.

    latest.json is for the ESP8266 and SDC2 panels. Each board added in
    0.6.0 has a list of its own (latest-c2.json and so on), so that no
    list grows over LIST_LIMIT.
    """
    lists = {"latest.json": BUILD_FILES}
    for board in NEW_BOARDS:
        lists[f"latest-{board}.json"] = board_builds(board)
    return lists


def lists_for(version):
    """Return the lists of one release: only latest.json before 0.6.0."""
    if version_tuple(version) < NEW_BOARDS_FROM:
        return {"latest.json": BUILD_FILES}
    return release_lists()


def held_lists(version):
    """Return the lists that this release must not change.

    These are the lists of the boards of NEW_BOARDS that are not in
    TESTED_BOARDS, from HELD_FROM on. Example for 0.6.1 with no tested
    board: latest-c2.json, latest-nmtv.json and latest-pro.json.

    Returns:
        dict: list file name -> its builds.
    """
    if version_tuple(version) < HELD_FROM:
        return {}
    return {
        f"latest-{board}.json": board_builds(board)
        for board in NEW_BOARDS
        if board not in TESTED_BOARDS
    }


def builds_for(version):
    """Return build name -> file name end for every build of a release."""
    return {
        build: suffix
        for builds in lists_for(version).values()
        for build, suffix in builds.items()
    }


def factory_files(version):
    """Return the factory file names a release must have (none before 0.6.0).

    Example: usp-mini-0.6.0-c2-factory.bin.
    """
    if version_tuple(version) < NEW_BOARDS_FROM:
        return set()
    return {f"usp-mini-{version}-{board}-factory.bin" for board in NEW_BOARDS}


def release_files(version):
    """Return the images, factory files and loader a release must have."""
    images = {
        f"usp-mini-{version}{suffix}.bin"
        for suffix in builds_for(version).values()
    }
    loader = {f"usp-mini-loader-{version}.bin"}
    return images | factory_files(version) | loader


def check_inventory(folder, version, sums):
    """From 0.5.0 on: exactly the release files, the loaders checked."""
    if version_tuple(version) < INVENTORY_FROM:
        logger.info(
            "release {} is older than the full file list: set not checked",
            version,
        )
        return
    required = release_files(version)
    missing = required - set(sums)
    unknown = set(sums) - required - {SPARE_LOADER}
    if missing:
        raise ReleaseError(
            f"release files missing: {', '.join(sorted(missing))}"
        )
    if unknown:
        raise ReleaseError(
            "files that are not part of a release: "
            + ", ".join(sorted(unknown))
        )
    loader = folder / f"usp-mini-loader-{version}.bin"
    if loader.stat().st_size > LOADER_LIMIT:
        raise ReleaseError(
            f"{loader.name} is larger than {LOADER_LIMIT} bytes"
        )
    if SPARE_LOADER in sums and sums[SPARE_LOADER] != SPARE_LOADER_SHA256:
        raise ReleaseError(
            f"{SPARE_LOADER} is not the official smalltv-mod v3.17.0 file"
        )
    logger.info("file set ok: {} files", len(sums))


def check_files(folder, version, sums):
    """Compare the .bin files of the folder with SHA256SUMS."""
    links = [path.name for path in folder.iterdir() if path.is_symlink()]
    if links:
        raise ReleaseError(
            f"links instead of files: {', '.join(sorted(links))}"
        )
    present = {path.name for path in folder.glob("*.bin")}
    extra = present - set(sums)
    missing = set(sums) - present
    if extra:
        raise ReleaseError(f"not in SHA256SUMS: {', '.join(sorted(extra))}")
    if missing:
        raise ReleaseError(f"missing files: {', '.join(sorted(missing))}")
    for name, digest in sorted(sums.items()):
        if sha256_of(folder / name) != digest:
            raise ReleaseError(f"SHA-256 of {name} differs from SHA256SUMS")
        # Panel images are named usp-mini-<version>[-build...].bin, where the
        # build part can have several pieces, such as "-sdc2-shelly"; the
        # loaders (usp-mini-loader-*, smalltv-mod-loader-*) are not panel
        # images.
        is_panel = name.startswith("usp-mini-") and not name.startswith(
            "usp-mini-loader-"
        )
        if is_panel and not re.fullmatch(
            rf"usp-mini-{re.escape(version)}(-[a-z0-9]+)*\.bin", name
        ):
            raise ReleaseError(f"{name} does not carry the version {version}")
        logger.info("ok: {}", name)


def check_list_builds(files, version, name, builds):
    """From 0.5.0 on: the list `name` has exactly `builds`, with their names.
    """
    if version_tuple(version) < INVENTORY_FROM:
        return
    if set(files) != set(builds):
        raise ReleaseError(
            f"{name} does not list exactly the builds "
            f"{', '.join(sorted(builds))}"
        )
    for build, suffix in builds.items():
        if files[build].get("name") != f"usp-mini-{version}{suffix}.bin":
            raise ReleaseError(f"{name} {build}: not the file of this build")


def check_list_entry(name, build, entry, folder):
    """One file entry of a list must match the file in the release folder."""
    path = folder / str(entry.get("name", ""))
    if not path.is_file():
        raise ReleaseError(f"{name} {build}: no file {path.name}")
    size = entry.get("size")
    if type(size) is not int or size != path.stat().st_size:
        raise ReleaseError(f"{name} {build}: size differs from {path.name}")
    if entry.get("sha256") != sha256_of(path):
        raise ReleaseError(
            f"{name} {build}: SHA-256 differs from {path.name}"
        )
    logger.info("{} ok: {} -> {}", name, build, path.name)


def check_list(list_path, folder, version, historical, builds):
    """One list (such as latest.json) must describe this version and folder.

    With `historical` (publishing an older release again) a list for
    another version is accepted and not compared.

    Args:
        list_path: the list file, for example firmware/latest.json.
        folder: the release folder, for example firmware/0.6.0.
        version: the version to release.
        historical: True when an older release is published again.
        builds: build name -> file name end that this list must have.
    """
    name = list_path.name
    latest = json.loads(list_path.read_text(encoding="utf-8"))
    if latest.get("version") != version:
        if not historical:
            raise ReleaseError(
                f"{name} is for {latest.get('version')}, not {version}"
            )
        logger.info(
            "{} is for {}, not {}: not compared",
            name,
            latest.get("version"),
            version,
        )
        return
    if list_path.stat().st_size > LIST_LIMIT:
        raise ReleaseError(
            f"{name} is larger than {LIST_LIMIT} bytes: panels cannot read it"
        )
    files = latest.get("files")
    if not isinstance(files, dict) or not files:
        raise ReleaseError(f"{name} has no files")
    check_list_builds(files, version, name, builds)
    for build, entry in files.items():
        check_list_entry(name, build, entry, folder)


def check_held_list(list_path, root, version, builds):
    """The list of an untested board must still offer an older release.

    The list keeps its older version, and the files it names must still
    be in root/<that version>/ (a panel downloads them from there).

    Args:
        list_path: the list file, for example firmware/latest-c2.json.
        root: the folder with the version folders, for example firmware.
        version: the version to release.
        builds: build name -> file name end that this list must have.
    """
    name = list_path.name
    held = json.loads(list_path.read_text(encoding="utf-8"))
    held_version = held.get("version")
    if not isinstance(held_version, str) or not VERSION.fullmatch(
        held_version
    ):
        raise ReleaseError(f"{name} has no release version")
    if version_tuple(held_version) >= version_tuple(version):
        raise ReleaseError(
            f"{name} offers {held_version}, but this board is not tested "
            f"on hardware: keep its older list (TESTED_BOARDS)"
        )
    logger.info(
        "{}: board not tested on hardware, stays at {}", name, held_version
    )
    check_list(list_path, root / held_version, held_version, False, builds)


def check_lists(root, version, historical):
    """Check every update list of the release `version` in `root`."""
    held = held_lists(version)
    for name, builds in lists_for(version).items():
        if name in held and not historical:
            check_held_list(root / name, root, version, builds)
        else:
            check_list(root / name, root / version, version, historical,
                       builds)


def main():
    """Run every check; exit with 1 on the first problem."""
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument(
        "version", help="version to release, for example 0.4.4"
    )
    parser.add_argument(
        "--root", default="firmware", help="folder with the version folders"
    )
    parser.add_argument(
        "--historical",
        action="store_true",
        help="an older release: latest.json may be for a newer version",
    )
    args = parser.parse_args()
    version = (
        args.version[1:] if args.version.startswith("v") else args.version
    )
    root = Path(args.root)
    folder = root / version
    try:
        if not VERSION.fullmatch(version):
            raise ReleaseError(
                f"not a version of three plain numbers: {version}"
            )
        if not (folder / "RELEASE.md").is_file():
            raise ReleaseError(f"missing {folder}/RELEASE.md")
        sums = read_sums(folder / "SHA256SUMS")
        check_files(folder, version, sums)
        check_inventory(folder, version, sums)
        check_lists(root, version, args.historical)
    except (ReleaseError, OSError, ValueError) as problem:
        logger.error("{}", problem)
        sys.exit(1)
    logger.success("release folder {} is complete and consistent", folder)


if __name__ == "__main__":
    main()
