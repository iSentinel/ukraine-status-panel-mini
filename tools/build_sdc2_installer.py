#!/usr/bin/env python3
"""Build the USP Mini installer for SDC2 clocks on their factory firmware.

The installer (folder installer_sdc2/) is a small program that the clock's
factory update page accepts. On the clock it downloads one exact USP Mini
release, checks it and installs it, so the middle step with CAW Clock is
not needed.

TEST BUILD: the installer has not been tried on a real clock yet. Do not
give it to users before a tester with a saved copy of the flash confirms
that it works (see installer_sdc2/README.md).

The installer is tied to one firmware file: the version and the SHA-256 of
that file are built into it. This script takes them from the release
folder and does the rest:

1. checks the USP Mini file for the SDC2 board;
2. builds installer_sdc2/ with PlatformIO for that version and SHA-256;
3. checks that the result is a valid ESP32-C2 program and fits the
   factory update page (768 KB);
4. writes dist/SDC2-USP-Mini-Installer-<version>.bin. The factory page
   only takes a file whose name starts with "SDC2".

Examples:
    python3 tools/build_sdc2_installer.py
    python3 tools/build_sdc2_installer.py --version 0.5.4
    python3 tools/build_sdc2_installer.py --help

Needs: Python 3.8+, PlatformIO Core 6.2 or newer (the "pio" command) and
loguru (pip install platformio loguru). The first build downloads ESP-IDF
and takes several minutes.
"""

import argparse
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

from loguru import logger

from verify_sdc2_image import verify

ROOT = Path(__file__).resolve().parent.parent
PROJECT = ROOT / "installer_sdc2"
# The build named in installer_sdc2/platformio.ini.
BUILD_NAME = "sdc2_installer"
# One program slot of the factory layout
# (installer_sdc2/partitions-factory.csv).
FACTORY_SLOT = 0xC0000


def parse_args():
    """Read the command line options.

    Returns:
        argparse.Namespace: the options chosen by the user.
    """
    parser = argparse.ArgumentParser(
        description=__doc__.split("\n")[0],
        epilog=__doc__.split("\n\n", 1)[1],
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    parser.add_argument(
        "--version",
        help="USP Mini release to install (default: the one in "
        "firmware/latest.json)",
    )
    parser.add_argument(
        "--firmware",
        type=Path,
        help="the USP Mini file the installer will download (default: "
        "firmware/<version>/usp-mini-<version>-sdc2.bin)",
    )
    parser.add_argument(
        "--url",
        help="test builds only: download the firmware from this address "
        "instead of the release folder on GitHub",
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=ROOT / "dist",
        help="folder for the result (default: dist/)",
    )
    parser.add_argument(
        "--pio", default="pio", help="PlatformIO command (default: pio)"
    )
    return parser.parse_args()


def newest_version():
    """Return the version named in firmware/latest.json."""
    listing = json.loads((ROOT / "firmware" / "latest.json").read_text())
    return listing["version"]


def check_firmware(path):
    """Check the USP Mini file that the installer will download.

    Args:
        path: the firmware file for the SDC2 board.

    Returns:
        str: SHA-256 of the file, as 64 hex characters.
    """
    report = verify(path.read_bytes())
    logger.info(
        "Firmware {}: {} bytes, SHA-256 {}",
        path.name,
        report["bytes"],
        report["sha256"],
    )
    return report["sha256"]


def build(version, sha256, url, pio):
    """Build the installer for one firmware file.

    The old build folder is removed first: the version and the SHA-256
    are read only when a build starts from nothing.

    Args:
        version: the USP Mini version the installer downloads.
        sha256: SHA-256 the downloaded file must have.
        url: another download address for test builds, or None.
        pio: the PlatformIO command.

    Returns:
        Path: the built program file.
    """
    build_dir = PROJECT / ".pio" / "build" / BUILD_NAME
    shutil.rmtree(build_dir, ignore_errors=True)
    settings = dict(
        os.environ, USP_INSTALLER_VERSION=version, USP_INSTALLER_SHA256=sha256
    )
    if url:
        settings["USP_INSTALLER_URL"] = url
    logger.info("Building the installer for USP Mini {}...", version)
    subprocess.run(
        [pio, "run", "-d", str(PROJECT), "-e", BUILD_NAME],
        env=settings,
        check=True,
    )
    return build_dir / "firmware.bin"


def check_installer(path):
    """Check the built installer: a valid program that fits the factory page.

    Args:
        path: the built installer file.

    Returns:
        dict: the report of the check (size, SHA-256 and so on).
    """
    data = path.read_bytes()
    report = verify(data)
    if len(data) > FACTORY_SLOT:
        raise ValueError(
            f"the installer is {len(data)} bytes, the factory update page "
            f"takes at most {FACTORY_SLOT}"
        )
    logger.info(
        "Installer: {} bytes of {} allowed ({} free)",
        len(data),
        FACTORY_SLOT,
        FACTORY_SLOT - len(data),
    )
    return report


def main():
    """Check the firmware, build the installer and save it under its name."""
    args = parse_args()
    version = args.version or newest_version()
    firmware = args.firmware or (
        ROOT / "firmware" / version / f"usp-mini-{version}-sdc2.bin"
    )
    try:
        sha256 = check_firmware(firmware)
        built = build(version, sha256, args.url, args.pio)
        report = check_installer(built)
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        logger.error("Installer not built: {}", exc)
        sys.exit(1)
    args.output.mkdir(parents=True, exist_ok=True)
    result = args.output / f"SDC2-USP-Mini-Installer-{version}.bin"
    shutil.copyfile(built, result)
    logger.success("{} (SHA-256 {})", result, report["sha256"])
    logger.warning(
        "Test build: not tried on a real clock yet, "
        "see installer_sdc2/README.md"
    )


if __name__ == "__main__":
    main()
