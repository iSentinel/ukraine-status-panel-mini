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
* firmware/latest.json describes this version but a file, size or SHA-256
  in it differs from the folder.

Usage:
    python3 tools/check_release_dir.py 0.4.4
    python3 tools/check_release_dir.py 0.4.4 --root firmware

Needs: Python 3.8+ and loguru (pip install loguru).
"""
import argparse
import hashlib
import json
import re
import sys
from pathlib import Path

from loguru import logger

VERSION = re.compile(r"(0|[1-9][0-9]{0,2})\.(0|[1-9][0-9]{0,2})\.(0|[1-9][0-9]{0,2})")
SUM_LINE = re.compile(r"([0-9a-f]{64})  ([\w.-]+\.bin)")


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
    """Read SHA256SUMS into {file name: SHA-256}; refuse bad or repeated lines."""
    sums = {}
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        match = SUM_LINE.fullmatch(line)
        if not match:
            raise ReleaseError(f"SHA256SUMS line {number} is not '<sha256>  <name>.bin'")
        digest, name = match.groups()
        if name in sums:
            raise ReleaseError(f"SHA256SUMS names {name} twice")
        sums[name] = digest
    if not sums:
        raise ReleaseError("SHA256SUMS is empty")
    return sums


def check_files(folder, version, sums):
    """Compare the .bin files of the folder with SHA256SUMS."""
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
        # loaders (usp-mini-loader-*, smalltv-mod-loader-*) are not panel images.
        is_panel = name.startswith("usp-mini-") and not name.startswith("usp-mini-loader-")
        if is_panel and not re.fullmatch(rf"usp-mini-{re.escape(version)}(-[a-z0-9]+)*\.bin", name):
            raise ReleaseError(f"{name} does not carry the version {version}")
        logger.info("ok: {}", name)


def check_latest(latest_path, folder, version):
    """When latest.json describes this version, its entries must match the folder."""
    latest = json.loads(latest_path.read_text(encoding="utf-8"))
    if latest.get("version") != version:
        logger.info("latest.json is for {}, not {}: not compared",
                    latest.get("version"), version)
        return
    for build, entry in latest.get("files", {}).items():
        path = folder / str(entry.get("name", ""))
        if not path.is_file():
            raise ReleaseError(f"latest.json {build}: no file {path.name}")
        size = entry.get("size")
        if type(size) is not int or size != path.stat().st_size:
            raise ReleaseError(f"latest.json {build}: size differs from {path.name}")
        if entry.get("sha256") != sha256_of(path):
            raise ReleaseError(f"latest.json {build}: SHA-256 differs from {path.name}")
        logger.info("latest.json ok: {} -> {}", build, path.name)


def main():
    """Run every check; exit with 1 on the first problem."""
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("version", help="version to release, for example 0.4.4")
    parser.add_argument("--root", default="firmware", help="folder with the version folders")
    args = parser.parse_args()
    version = args.version[1:] if args.version.startswith("v") else args.version
    root = Path(args.root)
    folder = root / version
    try:
        if not VERSION.fullmatch(version):
            raise ReleaseError(f"not a version of three plain numbers: {version}")
        if not (folder / "RELEASE.md").is_file():
            raise ReleaseError(f"missing {folder}/RELEASE.md")
        sums = read_sums(folder / "SHA256SUMS")
        check_files(folder, version, sums)
        check_latest(root / "latest.json", folder, version)
    except (ReleaseError, OSError, ValueError) as problem:
        logger.error("{}", problem)
        sys.exit(1)
    logger.success("release folder {} is complete and consistent", folder)


if __name__ == "__main__":
    main()
