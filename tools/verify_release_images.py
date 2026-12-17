#!/usr/bin/env python3
"""Check every firmware file of one release folder with the check of its board.

The release job (.github/workflows/release.yml) runs this on
firmware/<version>/ after tools/check_release_dir.py. Each usp-mini-*.bin
file is checked by its name:

* ESP8266 builds and our loader: tools/verify_usp_mini_image.py;
* SDC2 builds (-sdc2...): tools/verify_sdc2_image.py;
* C2, NM-TV-154 and Pro builds (-c2..., -nmtv..., -pro...):
  tools/verify_esp32_app.py, which also reads the board and build name
  written inside the file and requires them to match the file name. The
  file of a build that is no longer made (RETIRED_BUILDS in
  tools/check_release_dir.py, such as -c2-shelly from 0.6.1 on) may hold
  the build that replaces it;
* factory files (-c2-factory, -nmtv-factory, -pro-factory):
  tools/verify_factory_layout.py, which checks the boot loader, the memory
  layout and the main build inside.

A file name that is not in the release tables (only in old releases, such
as usp-mini-0.4.2-full.bin) gets the ESP8266 check, as before 0.6.0.

Usage:
    python3 tools/verify_release_images.py 0.6.0
    python3 tools/verify_release_images.py 0.6.0 --root firmware

Exit code 0 when every file passes, 1 on the first file that does not.
Needs: Python 3.8+ and loguru (pip install loguru).
"""

import argparse
import struct
import sys
from pathlib import Path

from loguru import logger

sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_release_dir import (  # noqa: E402
    NEW_BOARDS,
    RETIRED_BUILDS,
    builds_for,
)
from verify_esp32_app import verify as verify_esp32  # noqa: E402
from verify_factory_layout import check_factory_file  # noqa: E402
from verify_sdc2_image import verify as verify_sdc2  # noqa: E402
from verify_usp_mini_image import verify as verify_esp8266  # noqa: E402


def check_build(raw, build):
    """Check one panel image of the build `build`, such as "c2-nopower".

    The board is the part of the build name before the first "-".
    """
    board = build.split("-")[0]
    if board == "esp8266":
        return verify_esp8266(raw)
    if board == "sdc2":
        return verify_sdc2(raw)
    if build in RETIRED_BUILDS:
        # Older releases hold the build itself; newer ones a copy of the
        # build that replaces it. Either name inside the file is right.
        try:
            return verify_esp32(raw, board, require_identity=True,
                                variant=build)
        except ValueError:
            build = RETIRED_BUILDS[build]
    return verify_esp32(raw, board, require_identity=True, variant=build)


def checks_by_name(version):
    """Return file name -> function(raw) that checks that file.

    Covers the panel images and the factory files of the release.
    """
    checks = {}
    for build, suffix in builds_for(version).items():
        name = f"usp-mini-{version}{suffix}.bin"
        # Bind `build` now; a former build name points to the same file.
        checks.setdefault(name, lambda raw, b=build: check_build(raw, b))
    for board in NEW_BOARDS:
        name = f"usp-mini-{version}-{board}-factory.bin"
        checks[name] = lambda raw, b=board: check_factory_file(
            raw, b, f"{b}-noshelly"
        )
    return checks


def main():
    """Check each usp-mini-*.bin file of the folder; exit 1 on a failure."""
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("version", help="release version, for example 0.6.0")
    parser.add_argument(
        "--root", default="firmware", help="folder with the version folders"
    )
    args = parser.parse_args()
    version = (
        args.version[1:] if args.version.startswith("v") else args.version
    )
    folder = Path(args.root) / version
    checks = checks_by_name(version)
    files = sorted(folder.glob("usp-mini-*.bin"))
    if not files:
        logger.error("no usp-mini-*.bin files in {}", folder)
        sys.exit(1)
    for path in files:
        # Unknown names (old releases, our loader): the ESP8266 check.
        check = checks.get(path.name, verify_esp8266)
        try:
            check(path.read_bytes())
        except (ValueError, OSError, struct.error) as problem:
            logger.error("{}: {}", path.name, problem)
            sys.exit(1)
        logger.info("image check passed: {}", path.name)
    logger.success("all {} files of {} passed", len(files), folder)


if __name__ == "__main__":
    main()
