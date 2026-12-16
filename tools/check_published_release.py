#!/usr/bin/env python3
"""Compare the downloaded files of a GitHub release with the release folder.

The release job (.github/workflows/release.yml) first makes the release as
a draft, downloads its files back from GitHub and runs this check. Only
when it passes is the draft published. Anyone can run it later on the
files of a published release in the same way.

The check passes only when the downloaded folder holds exactly the files
of firmware/<version>/SHA256SUMS plus SHA256SUMS itself, SHA256SUMS is the
same file as in the repository, and every file has the SHA-256 written
there. The files recorded as tested on a panel (TESTED.json, see
tools/record_tested.py) are named in the log: their published bytes are
then the tested bytes.

Usage:
    gh release download v0.6.1 --repo iSentinel/ukraine-status-panel-mini \\
        --dir /tmp/published
    python3 tools/check_published_release.py 0.6.1 /tmp/published

Exit code 0 when everything matches, 1 on the first difference.
Needs: Python 3.8+ and loguru (pip install loguru).
"""

import argparse
import sys
from pathlib import Path

from loguru import logger

sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_release_dir import (  # noqa: E402
    TESTED_FILE,
    ReleaseError,
    plain_version,
    read_sums,
    read_tested,
    sha256_of,
)


def parse_args():
    """Read the command line options.

    Returns:
        argparse.Namespace: the options chosen by the user.
    """
    parser = argparse.ArgumentParser(
        description="Compare downloaded release files with the release folder."
    )
    parser.add_argument("version", help="release version, for example 0.6.1")
    parser.add_argument(
        "published", type=Path, help="folder with the downloaded files"
    )
    parser.add_argument(
        "--root", type=Path, default=Path("firmware"),
        help="folder with the version folders (default: firmware)",
    )
    return parser.parse_args()


def check_published(folder, published):
    """Compare the downloaded folder `published` with the release `folder`.

    Raises:
        ReleaseError: a file is missing, extra or has other bytes.
    """
    sums = read_sums(folder / "SHA256SUMS")
    expected = set(sums) | {"SHA256SUMS"}
    present = {path.name for path in published.iterdir()}
    if expected - present:
        missing = ", ".join(sorted(expected - present))
        raise ReleaseError(f"not published: {missing}")
    if present - expected:
        extra = ", ".join(sorted(present - expected))
        raise ReleaseError(f"published but not in SHA256SUMS: {extra}")
    sums_file = (published / "SHA256SUMS").read_bytes()
    if sums_file != (folder / "SHA256SUMS").read_bytes():
        raise ReleaseError("the published SHA256SUMS differs from the folder")
    for name, digest in sorted(sums.items()):
        if sha256_of(published / name) != digest:
            raise ReleaseError(f"published {name} has another SHA-256")
        logger.info("same bytes: {}", name)


def log_tested(folder):
    """Name the files tested on a panel, now known to be published as is."""
    path = folder / TESTED_FILE
    if not path.is_file():
        return
    for entry in read_tested(path):
        logger.info("tested on {} and published unchanged: {}",
                    entry["panel"], entry["file"])


def main():
    """Run the comparison; exit with 1 on the first difference."""
    args = parse_args()
    version = plain_version(args.version)
    folder = args.root / version
    try:
        check_published(folder, args.published)
        log_tested(folder)
    except (ReleaseError, OSError, ValueError) as problem:
        logger.error("{}", problem)
        sys.exit(1)
    logger.success("published files of {} are the files of {}",
                   version, folder)


if __name__ == "__main__":
    main()
