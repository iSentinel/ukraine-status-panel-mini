#!/usr/bin/env python3
"""Check the files of one release folder before they are published.

The release job (.github/workflows/release.yml) runs this on
firmware/<version>/. It stops the release when:

* the version is not three plain numbers, such as 0.4.4 (the same rule as
  the panel, src/MiniUpdateCheck.h);
* SHA256SUMS is malformed, names a file twice, names a missing file, or a
  file's SHA-256 differs;
* the folder has a .bin or .zip file that SHA256SUMS does not name (a file
  left over from an older build would otherwise be published too);
* a panel image does not carry the version in its name;
* a file in the folder is a link (symlink) instead of a real file;
* from 0.5.0 on, the set of files is not exactly the one of a release:
  the six panel images (three for the ESP8266, three for the SDC2), our
  loader (at most 464 KB) and, if present, the official smalltv-mod spare
  loader (checked by its SHA-256). From 0.6.0 on the set also has three
  panel images for each of the C2, NM-TV-154 and Pro boards, and one
  factory file per board (the main build with the boot loader and the
  memory layout, for the first install over a cable). From 0.7.0 on it
  has usp-mini-<version>-elf.zip, the function names of the ESP8266
  builds (tools/crash_where.py needs them);
* firmware/latest.json is for another version (unless --historical is
  given, to publish an older release again), or a file, size or SHA-256 in
  it differs from the folder, or from 0.5.0 on it does not list exactly
  the ESP8266 and SDC2 builds of the release (and never a loader);
* from 0.6.0 on, one of the lists firmware/latest-c2.json,
  latest-nmtv.json or latest-pro.json is missing or fails the same checks
  for the three builds of its board;
* the list of a board that is not tested on hardware (C2, NM-TV-154 and
  Pro, see HELD_BOARDS) is not exactly the list kept for it: the same
  version and the same file content (SHA-256) as when it was held, with
  every file it names still in firmware/<that version>/. A new release
  reaches these boards only through their test list (beta-<board>.json),
  that is, only on panels with "Get test versions" ticked;
* a list is larger than 2048 bytes: a panel does not read more, and the
  panels of 0.5.x read latest.json with the same limit. This is why the
  newer boards have lists of their own;
* from 0.6.1 on, TESTED.json (the record of the test on a real panel,
  written by tools/record_tested.py) is missing or malformed; a record
  names a file that is not a panel image, or has another SHA-256 than in
  SHA256SUMS (the release would publish other bytes than the tested ones);
  a record is a failed test; or a board of REQUIRED_BOARDS has neither a
  passed test nor a stated reason in "not_tested".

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
from datetime import date
from pathlib import Path

from loguru import logger

from build_names import board_builds, listed_builds

VERSION = re.compile(
    r"(0|[1-9][0-9]{0,2})\.(0|[1-9][0-9]{0,2})\.(0|[1-9][0-9]{0,2})"
)
# A version a release tool can build: a release ("0.6.1") or a test
# version of it ("0.6.1-dev2"). Only "-dev" and a number is accepted as
# the test label, so a mistyped label ("-rc1", "-dev", "-dev2-x") stops
# the tool before it writes anything (issue #68).
BUILD_VERSION = re.compile(VERSION.pattern + r"(?:-dev[0-9]+)?")
SUM_LINE = re.compile(r"([0-9a-f]{64})  ([\w.-]+\.(?:bin|zip))")
# The builds in latest.json: build name -> end of its file name.
BUILD_FILES = {**listed_builds("esp8266"), **listed_builds("sdc2")}
# Builds that are no longer made, from the release RETIRED_FROM on: the
# NM-TV-154 has no Shelly build, the program slot had no room left (project
# rule that Shelly is dropped first). Its releases have no file for this
# build and the update list no entry, so a panel running it is offered
# nothing; its owner installs the main build by hand (RELEASE_NOTES.md).
RETIRED_BUILDS = ("nmtv",)
RETIRED_FROM = (0, 6, 1)
# The full set of files is checked from this version on; older releases
# had other sets (no SDC2, no own loader).
INVENTORY_FROM = (0, 5, 0)
# Boards released from 0.6.0 on. Each also gets one factory file (main
# build) for the first install over a cable.
NEW_BOARDS = ("c2", "nmtv", "pro")
NEW_BOARDS_FROM = (0, 6, 0)
# Boards not tested on a real device (see ROADMAP.md, "Devices"): their
# release list (firmware/latest-<board>.json) must stay exactly as it is
# here, the version and the SHA-256 of the whole list file. Later
# releases reach them only through their test lists. Remove a board, in
# its own pull request, once its exact release file has been tested.
HELD_BOARDS = {
    "c2": (
        "0.6.0",
        "11d6385337410579178790a5a51a62637d038a3ef5d0239f43ae1642718d66d8",
    ),
    "nmtv": (
        "0.6.0",
        "ce11c19a956087c73c0484975090381fccbf7f7d00932ffd7c72e334a9f550dc",
    ),
    "pro": (
        "0.6.0",
        "141ef643962c48f1e2bc5682b6498b5055555bfcce72b854e6e3b69dc96b99a3",
    ),
}
# A panel reads at most this many bytes of a list (kBodyMax in
# src/MiniClient.cpp; the released 0.5.x panels have the same limit).
LIST_LIMIT = 2048
# From this version on a release folder must hold TESTED.json, the record
# of the files tested on a real panel (written by tools/record_tested.py).
TESTED_FROM = (0, 6, 1)
TESTED_FILE = "TESTED.json"
# Fields of one test record; "note" may be left out.
TESTED_KEYS = ("file", "build", "sha256", "panel", "date", "result")
TEST_RESULTS = ("PASS", "FAIL")
# Boards whose release list gets the new version (the others are held, see
# HELD_BOARDS): each needs a passed test of one of its builds, or a stated
# reason in "not_tested" of TESTED.json. "esp8266" is the SmallTV Ultra.
REQUIRED_BOARDS = ("esp8266", "sdc2")
# Of these, only the SDC2 may be left out with a reason; the Ultra test
# is always needed, so a release has at least one passed test (owner
# decision of 16.12.2026).
EXCEPTION_BOARDS = ("sdc2",)
# From this version on a release has a file with the function names of its
# ESP8266 builds (firmware.elf of each), for tools/crash_where.py.
ELF_FROM = (0, 7, 0)
LOADER_LIMIT = 496 * 1024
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
                f"SHA256SUMS line {number} is not '<sha256>  <name>' of a "
                ".bin or .zip file"
            )
        digest, name = match.groups()
        if name in sums:
            raise ReleaseError(f"SHA256SUMS names {name} twice")
        sums[name] = digest
    if not sums:
        raise ReleaseError("SHA256SUMS is empty")
    return sums


def plain_version(text):
    """Return the version without a leading "v": "v0.6.1" gives "0.6.1"."""
    return text[1:] if text.startswith("v") else text


def version_tuple(version):
    """Return "0.5.0" as (0, 5, 0), for comparing versions.

    A test version such as "0.6.1-dev1" is compared by its release part
    only: it gives (0, 6, 1). tools/build_release_set.py builds test
    versions too, and they must follow the rules of the release they lead
    to (for example the held lists of 0.6.1). A release folder itself
    still needs a plain version (VERSION).

    Raises:
        ValueError: `version` is neither "X.Y.Z" nor "X.Y.Z-devN".
    """
    match = BUILD_VERSION.fullmatch(version)
    if not match:
        raise ValueError(
            f"not a release or test version (X.Y.Z or X.Y.Z-devN): "
            f"{version!r}"
        )
    # The first three groups are the three numbers of the release part.
    return tuple(int(part) for part in match.groups()[:3])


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
    if version_tuple(version) < RETIRED_FROM:
        return release_lists()
    return {
        name: {b: s for b, s in builds.items() if b not in RETIRED_BUILDS}
        for name, builds in release_lists().items()
    }


def held_lists(version, held=None):
    """Return the lists that the release `version` must not change.

    These are the lists of the boards in `held` (HELD_BOARDS unless
    given) that are kept at an older version. The release of that version
    itself (0.6.0) checks its lists the usual way. Example for 0.6.1:
    latest-c2.json, latest-nmtv.json and latest-pro.json.

    Returns:
        dict: list file name -> (board, (kept version, list SHA-256)).
    """
    held = HELD_BOARDS if held is None else held
    return {
        f"latest-{board}.json": (board, pin)
        for board, pin in held.items()
        if version_tuple(version) > version_tuple(pin[0])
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


def elf_file(version):
    """Return the name of the file with the function names of a release."""
    return f"usp-mini-{version}-elf.zip"


def release_files(version):
    """Return the names of all files a release must have.

    These are the images, the factory files, the loader and, from ELF_FROM
    on, the file with the function names.
    """
    images = {
        f"usp-mini-{version}{suffix}.bin"
        for suffix in builds_for(version).values()
    }
    loader = {f"usp-mini-loader-{version}.bin"}
    names = {elf_file(version)}
    if version_tuple(version) < ELF_FROM:
        names = set()
    return images | factory_files(version) | loader | names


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
    """Compare the .bin and .zip files of the folder with SHA256SUMS."""
    links = [path.name for path in folder.iterdir() if path.is_symlink()]
    if links:
        raise ReleaseError(
            f"links instead of files: {', '.join(sorted(links))}"
        )
    present = {path.name for path in folder.iterdir()
               if path.suffix in (".bin", ".zip")}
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
            rf"usp-mini-{re.escape(version)}(-[a-z0-9]+)*\.(bin|zip)", name
        ):
            raise ReleaseError(f"{name} does not carry the version {version}")
        logger.info("ok: {}", name)


def tested_build(name, version):
    """Return the build of the panel image `name`, such as "sdc2-nopower".

    Only panel images count as tested files: a loader or a factory file is
    refused, because a test of it says nothing about the panel firmware.
    """
    names = {}
    for build, suffix in builds_for(version).items():
        # "esp8266-full" (0.4.2) shares its file with "esp8266": keep the
        # first, current build name
        names.setdefault(f"usp-mini-{version}{suffix}.bin", build)
    if name not in names:
        raise ReleaseError(f"{name} is not a panel image of {version}")
    return names[name]


def check_text_fields(entry, keys, where):
    """Every field of `keys` in `entry` must be text that is not empty."""
    if not isinstance(entry, dict):
        raise ReleaseError(f"{where} is not an object")
    unknown = set(entry) - set(keys) - {"note"}
    if unknown:
        raise ReleaseError(f"{where}: unknown fields {sorted(unknown)}")
    for key in keys:
        value = entry.get(key)
        if not isinstance(value, str) or not value.strip():
            raise ReleaseError(f"{where}: '{key}' is missing or empty")
    if not isinstance(entry.get("note", ""), str):
        raise ReleaseError(f"{where}: 'note' is not text")


def check_tested_entry(entry, number, version):
    """Check the fields of one test record in TESTED.json.

    Args:
        entry: one parsed record, such as {"file": "usp-mini-0.6.1-shelly.bin",
            "build": "esp8266", "sha256": "<64 hex digits>",
            "panel": "SmallTV Ultra", "date": "2026-12-17",
            "result": "PASS", "note": "31 minutes, three networks"}.
        number: its place in the list, from 1, for the error text.
        version: the release, to find the build of the file.
    """
    where = f"{TESTED_FILE} record {number}"
    check_text_fields(entry, TESTED_KEYS, where)
    if not re.fullmatch(r"[0-9a-f]{64}", entry["sha256"]):
        raise ReleaseError(f"{where}: 'sha256' is not 64 hex digits")
    if entry["result"] not in TEST_RESULTS:
        raise ReleaseError(f"{where}: 'result' is not PASS or FAIL")
    if entry["build"] != tested_build(entry["file"], version):
        raise ReleaseError(f"{where}: 'build' does not match the file name")
    try:
        date.fromisoformat(entry["date"])
    except ValueError:
        raise ReleaseError(
            f"{where}: 'date' is not a date such as 2026-12-17"
        ) from None


def check_not_tested_entry(entry, number):
    """One board left without a test needs its name and the reason.

    Example: {"board": "sdc2", "reason": "the test panel is offline"}.
    """
    where = f"{TESTED_FILE} not_tested {number}"
    check_text_fields(entry, ("board", "reason"), where)
    if entry["board"] not in EXCEPTION_BOARDS:
        raise ReleaseError(
            f"{where}: only {', '.join(EXCEPTION_BOARDS)} may be left out"
        )


def read_tested(path, version):
    """Read TESTED.json; return its test records and its untested boards.

    The file is {"tested": [<record>, ...], "not_tested": [<board>, ...]};
    "not_tested" may be left out. check_tested_entry() and
    check_not_tested_entry() describe one entry of each list.
    """
    data = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(data, dict) or set(data) - {"tested", "not_tested"}:
        raise ReleaseError(f"{path.name} has other keys than the two lists")
    tested = data.get("tested")
    not_tested = data.get("not_tested", [])
    if not isinstance(tested, list) or not isinstance(not_tested, list):
        raise ReleaseError(f"{path.name}: 'tested' or 'not_tested' is "
                           "not a list")
    for number, entry in enumerate(tested, 1):
        check_tested_entry(entry, number, version)
    for number, entry in enumerate(not_tested, 1):
        check_not_tested_entry(entry, number)
    boards = [entry["board"] for entry in not_tested]
    if len(boards) != len(set(boards)):
        raise ReleaseError(f"{path.name} leaves out one board twice")
    return tested, not_tested


def check_coverage(tested, not_tested, version):
    """Each board of REQUIRED_BOARDS: a passed test or a stated reason.

    A board can not have both. Every build without a passed test is named
    in the log, so the untested part of the release is visible.
    """
    passed = {entry["build"] for entry in tested if entry["result"] == "PASS"}
    passed_boards = {build.split("-")[0] for build in passed}
    skipped = {entry["board"]: entry["reason"] for entry in not_tested}
    for board in REQUIRED_BOARDS:
        if board in passed_boards and board in skipped:
            raise ReleaseError(f"{board} is both tested and not tested")
        if board not in passed_boards and board not in skipped:
            raise ReleaseError(
                f"no passed test of a {board} build: test one, or write "
                f"the reason in 'not_tested' of {TESTED_FILE}"
            )
        if board in skipped:
            logger.warning("{} NOT tested on hardware: {}",
                           board, skipped[board])
    untested = sorted(set(builds_for(version)) - passed - {"esp8266-full"})
    logger.info("builds without a passed panel test: {}",
                ", ".join(untested) or "none")


def check_tested(folder, version, sums):
    """From 0.6.1 on: the files tested on a panel are the ones released.

    Every record in TESTED.json must name a panel image of SHA256SUMS with
    the same SHA-256; no record may be a failed test; check_coverage()
    must pass.
    """
    if version_tuple(version) < TESTED_FROM:
        logger.info("release {} needs no record of a panel test", version)
        return
    path = folder / TESTED_FILE
    if not path.is_file():
        raise ReleaseError(
            f"missing {path}: test the release on a panel, then record it"
            " with tools/record_tested.py"
        )
    tested, not_tested = read_tested(path, version)
    for entry in tested:
        if sums.get(entry["file"]) != entry["sha256"]:
            raise ReleaseError(
                f"{entry['file']} tested on {entry['panel']} is not the file"
                " in SHA256SUMS: the release would publish other bytes"
            )
        if entry["result"] != "PASS":
            raise ReleaseError(f"{entry['file']} failed its test on "
                               f"{entry['panel']} ({entry['date']})")
        logger.info("tested on a panel: {} ({}, {}, {})", entry["file"],
                    entry["panel"], entry["date"], entry["result"])
    check_coverage(tested, not_tested, version)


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


def check_held_list(root, board, pin):
    """The list of an untested board must be exactly the one kept for it.

    Its SHA-256 must be the kept one (so neither the version nor any file
    entry changed), and the files it names must still be in
    root/<kept version>/: a panel downloads them from there.

    Args:
        root: the folder with the lists and the version folders, for
            example firmware.
        board: the board, for example "c2".
        pin: (kept version, SHA-256 of the list file), see HELD_BOARDS.
    """
    version, digest = pin
    list_path = root / f"latest-{board}.json"
    if sha256_of(list_path) != digest:
        raise ReleaseError(
            f"{list_path.name} changed, but {board} is not tested on "
            f"hardware: it must stay the {version} list (HELD_BOARDS)"
        )
    logger.info(
        "{}: board not tested on hardware, stays at {}",
        list_path.name,
        version,
    )
    check_list(list_path, root / version, version, False, board_builds(board))


def check_held_lists(root, held=None):
    """Check the kept list of every untested board (HELD_BOARDS).

    The host tests run this on firmware/ for every pull request, so a
    list that a panel reads from the main branch cannot change by mistake.
    """
    held = HELD_BOARDS if held is None else held
    for board, pin in held.items():
        check_held_list(root, board, pin)


def check_lists(root, version, historical, held=None):
    """Check every update list of the release `version` in `root`."""
    kept = held_lists(version, held)
    for name, builds in lists_for(version).items():
        if name in kept and not historical:
            check_held_list(root, *kept[name])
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
    version = plain_version(args.version)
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
        check_tested(folder, version, sums)
        check_lists(root, version, args.historical)
    except (ReleaseError, OSError, ValueError) as problem:
        logger.error("{}", problem)
        sys.exit(1)
    logger.success("release folder {} is complete and consistent", folder)


if __name__ == "__main__":
    main()
