#!/usr/bin/env python3
"""Compare the downloaded files of a GitHub release with the release folder.

The release job (.github/workflows/release.yml) first makes the release as
a draft, downloads its files back from GitHub and runs this check. Only
when it passes is the draft published. Anyone can run it later on the
files of a published release in the same way.

The check passes only when the downloaded folder holds exactly the files
of firmware/<version>/SHA256SUMS plus SHA256SUMS itself (and TESTED.json,
when the folder has it), SHA256SUMS and TESTED.json are the same files as
in the repository, and every file has the SHA-256 written there. Then the
record of the panel test is checked again (check_tested() of
tools/check_release_dir.py), and the log names two groups apart: all
published files (same bytes as the folder) and the smaller group of files
tested on a panel.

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
    check_tested,
    plain_version,
    read_sums,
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

    Returns:
        dict: file name -> SHA-256, as read from SHA256SUMS.

    Raises:
        ReleaseError: a file is missing, extra or has other bytes.
    """
    sums = read_sums(folder / "SHA256SUMS")
    texts = ["SHA256SUMS"]
    if (folder / TESTED_FILE).is_file():
        texts.append(TESTED_FILE)
    expected = set(sums) | set(texts)
    present = {path.name for path in published.iterdir()}
    if expected - present:
        missing = ", ".join(sorted(expected - present))
        raise ReleaseError(f"not published: {missing}")
    if present - expected:
        extra = ", ".join(sorted(present - expected))
        raise ReleaseError(f"published but not in SHA256SUMS: {extra}")
    for name in texts:
        if (published / name).read_bytes() != (folder / name).read_bytes():
            raise ReleaseError(f"the published {name} differs from the folder")
    for name, digest in sorted(sums.items()):
        if sha256_of(published / name) != digest:
            raise ReleaseError(f"published {name} has another SHA-256")
        logger.info("published with the same bytes: {}", name)
    return sums


def main():
    """Run the comparison; exit with 1 on the first difference."""
    args = parse_args()
    version = plain_version(args.version)
    folder = args.root / version
    try:
        sums = check_published(folder, args.published)
        # The panel test record again: names the tested subset, and refuses
        # a record whose SHA-256 is not the released one
        check_tested(folder, version, sums)
    except (ReleaseError, OSError, ValueError) as problem:
        logger.error("{}", problem)
        sys.exit(1)
    logger.success("published files of {} are the files of {}",
                   version, folder)


if __name__ == "__main__":
    main()
