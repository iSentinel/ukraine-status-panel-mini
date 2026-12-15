#!/usr/bin/env python3
"""Put together the web page that installs USP Mini from a browser.

The page (flasher/index.html) installs the firmware on a clock over a USB
cable with ESP Web Tools. This script makes the folder that is published
as the web site:

* index.html, copied from flasher/;
* the factory file of each board (C2, NM-TV-154, Pro), copied from the
  release folder firmware/<version>/ after its SHA-256 is checked against
  SHA256SUMS;
* manifest-<board>.json for each board: it tells the install button which
  file to write and for which chip.

The version is the one in firmware/latest.json unless --version is given.
The job .github/workflows/pages.yml runs this and publishes the folder.

Examples:
    python3 tools/make_flasher_site.py --out /tmp/site
    python3 tools/make_flasher_site.py --out /tmp/site --version 0.6.0
    python3 tools/make_flasher_site.py --help

Needs: Python 3.8+ and loguru (pip install loguru).
"""

import argparse
import hashlib
import json
import shutil
import sys
from pathlib import Path

from loguru import logger

ROOT = Path(__file__).resolve().parent.parent

# Board name in the file -> (name shown to the user, chip name that
# ESP Web Tools checks before it writes anything).
BOARDS = {
    "c2": ("USP Mini for SmallTV ESP32-C2", "ESP32-C2"),
    "nmtv": ("USP Mini for NM-TV-154", "ESP32"),
    "pro": ("USP Mini for SmallTV Pro", "ESP32"),
}


def listed_sums(folder):
    """Read SHA256SUMS of a release folder into {file name: sha256}."""
    sums = {}
    for line in (folder / "SHA256SUMS").read_text().splitlines():
        digest, name = line.split()
        sums[name.lstrip("*")] = digest
    return sums


def checked_factory(folder, version, board, sums):
    """Return the factory file of a board after checking its SHA-256.

    Raises:
        ValueError: the file is missing, not listed, or its sum differs.
    """
    path = folder / f"usp-mini-{version}-{board}-factory.bin"
    if not path.is_file():
        raise ValueError(f"{path.name} is not in {folder}")
    digest = hashlib.sha256(path.read_bytes()).hexdigest()
    if sums.get(path.name) != digest:
        raise ValueError(f"{path.name} does not match SHA256SUMS")
    return path


def manifest(version, board, file_name):
    """Build the ESP Web Tools manifest of one board.

    The factory file holds the boot loader, the memory layout and the
    firmware, so it is written from address 0 as one piece.
    """
    title, chip = BOARDS[board]
    return {
        "name": title,
        "version": version,
        "new_install_prompt_erase": True,
        "builds": [
            {"chipFamily": chip, "parts": [{"path": file_name, "offset": 0}]}
        ],
    }


def make_site(firmware, version, out):
    """Write the page, the factory files and the manifests into `out`."""
    folder = firmware / version
    sums = listed_sums(folder)
    out.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(ROOT / "flasher" / "index.html", out / "index.html")
    for board in BOARDS:
        source = checked_factory(folder, version, board, sums)
        shutil.copyfile(source, out / source.name)
        text = json.dumps(manifest(version, board, source.name), indent=2)
        (out / f"manifest-{board}.json").write_text(text + "\n")
        logger.info("{}: {} ({} bytes)", board, source.name, source.stat().st_size)


def parse_args():
    """Read the command line."""
    parser = argparse.ArgumentParser(
        description="Make the folder of the browser install page.",
        epilog="Example: python3 tools/make_flasher_site.py --out /tmp/site",
    )
    parser.add_argument("--out", type=Path, required=True,
                        help="folder to write the site into")
    parser.add_argument("--version",
                        help="release to publish (default: firmware/latest.json)")
    parser.add_argument("--firmware", type=Path, default=ROOT / "firmware",
                        help="folder with the release folders (firmware/)")
    return parser.parse_args()


def main():
    """Make the site; exit with 1 and a plain message when a file is wrong."""
    args = parse_args()
    version = args.version
    if not version:
        latest = json.loads((args.firmware / "latest.json").read_text())
        version = latest["version"]
    try:
        make_site(args.firmware, version, args.out)
    except (ValueError, OSError) as exc:
        logger.error("site not made for {}: {}", version, exc)
        return 1
    logger.success("site for {} is in {}", version, args.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
