#!/usr/bin/env python3
"""Build every release image of USP Mini and collect them in one folder.

The release set (always built together):
    usp-mini-<version>.bin          main build: no Shelly, with alert target
                                    kinds, weather and the power schedule
    usp-mini-<version>-shelly.bin   everything, with the Shelly voltage screen
    usp-mini-<version>-nopower.bin  alerts and weather, no power schedule
    usp-mini-loader-<version>.bin   our loader for the first install over
                                    the factory firmware (src/loader)
    smalltv-mod-loader-v3.17.0.bin  the older loader of smalltv-mod, kept
                                    as a spare (only with --loader)

With --sdc2 the set also gets the three builds for the SDC2 board
(ESP32-C2), checked with tools/verify_sdc2_image.py:
    usp-mini-<version>-sdc2.bin          main build
    usp-mini-<version>-sdc2-shelly.bin   with the Shelly voltage screen
    usp-mini-<version>-sdc2-nopower.bin  alerts and weather only

Each image is checked with tools/verify_usp_mini_image.py. The folder also
gets a SHA256SUMS file and latest.json: the version and, for each build,
its file name, size and SHA-256. The "Check for updates" button of the
panel's web page reads latest.json from firmware/latest.json in the GitHub
repository. The loaders are never listed in latest.json: the panel must
not offer them as an update. Nothing is uploaded or flashed.

Examples:
    python tools/build_release_set.py
    python tools/build_release_set.py --loader ~/Downloads/loader.bin
    python tools/build_release_set.py --skip-build --out dist
    python tools/build_release_set.py --sdc2
"""

import argparse
import hashlib
import json
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

from loguru import logger

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from verify_usp_mini_image import verify  # noqa: E402
from verify_sdc2_image import verify as verify_sdc2  # noqa: E402

# PlatformIO environment -> (file name suffix in the release ("" = main),
# build name that the panel reports as "variant" in its status).
IMAGES = {
    "usp_mini_release_noshelly": ("", "esp8266-noshelly"),
    "usp_mini_release": ("-shelly", "esp8266"),
    "usp_mini_release_nopower": ("-nopower", "esp8266-nopower"),
}
# The same three builds for the SDC2 board (ESP32-C2), only with --sdc2.
# Their names start with "sdc2", so a panel never takes the other board's file.
SDC2_IMAGES = {
    "usp_mini_sdc2_noshelly": ("-sdc2", "sdc2-noshelly"),
    "usp_mini_sdc2": ("-sdc2-shelly", "sdc2"),
    "usp_mini_sdc2_nopower": ("-sdc2-nopower", "sdc2-nopower"),
}
# Builds that are no longer made -> the build that replaces them. Panels
# running them are offered the replacing file in latest.json.
FORMER_BUILDS = {
    "esp8266-full": "esp8266",  # 0.4.2 full build: now the Shelly build
}
# Our loader: built and checked like the images, but kept out of latest.json.
LOADER_ENV = "usp_mini_loader"
# The factory firmware leaves 540672 bytes for an update file. The loader
# must stay well below that, so that factory versions with a little less
# room still take it: the build stops above this size (464 KB).
LOADER_LIMIT = 464 * 1024
LOADER_NAME = "smalltv-mod-loader-v3.17.0.bin"
# SHA-256 of the loader file from the official smalltv-mod v3.17.0 release.
LOADER_SHA256 = (
    "cf854fd542a2cfb5b6259b353d85355a14fe302608093bb16f82388b1845a923"
)


def parse_args():
    """Read the command line options.

    Returns:
        argparse.Namespace: the options chosen by the user.
    """
    parser = argparse.ArgumentParser(
        description="Build, check and collect all USP Mini release images."
    )
    parser.add_argument(
        "--out",
        type=Path,
        default=ROOT / "dist",
        help="folder for the release files (default: dist)",
    )
    parser.add_argument(
        "--loader",
        type=Path,
        help="smalltv-mod loader file to add as a spare, "
        "after its SHA-256 check",
    )
    parser.add_argument(
        "--skip-build",
        action="store_true",
        help="use the images already in .pio/build",
    )
    parser.add_argument(
        "--sdc2",
        action="store_true",
        help="also build and collect the SDC2 (ESP32-C2) images",
    )
    return parser.parse_args()


def firmware_version():
    """Read FW_VERSION from src/config.h, for example "0.4.0"."""
    text = (ROOT / "src" / "config.h").read_text(encoding="utf-8")
    match = re.search(r'#define\s+FW_VERSION\s+"([^"]+)"', text)
    if not match:
        sys.exit("FW_VERSION not found in src/config.h")
    return match.group(1)


def sha256_of(path):
    """Return the SHA-256 of a file as a hex string."""
    return hashlib.sha256(path.read_bytes()).hexdigest()


def build(env):
    """Build one PlatformIO environment; stop the script if it fails."""
    logger.info("Building {}", env)
    result = subprocess.run(["pio", "run", "-e", env], cwd=ROOT)
    if result.returncode != 0:
        sys.exit(f"build failed: {env}")


def collect_image(env, name, out, check=verify):
    """Check one built image and copy it into the release folder.

    Args:
        env: PlatformIO environment that built the image.
        name: file name in the release, for example "usp-mini-0.4.3.bin".
        out: the release folder.
        check: the image check for the board (ESP8266 or SDC2).

    Returns:
        Path: the copied file.
    """
    image = ROOT / ".pio" / "build" / env / "firmware.bin"
    if not image.is_file():
        sys.exit(f"image not found: {image}")
    try:
        report = check(image.read_bytes(), None)
    except (ValueError, OSError, struct.error) as exc:
        sys.exit(f"image check failed for {env}: {exc}")
    target = out / name
    shutil.copyfile(image, target)
    logger.info(
        "{}: {} bytes, check {}",
        target.name,
        report["bytes"],
        report["status"],
    )
    return target


def collect_loader(version, out):
    """Check our built loader, its size included, and copy it.

    Returns:
        Path: the copied file.
    """
    target = collect_image(LOADER_ENV, f"usp-mini-loader-{version}.bin", out)
    size = target.stat().st_size
    if size > LOADER_LIMIT:
        sys.exit(
            f"{target.name} is {size} bytes, more than the limit of "
            f"{LOADER_LIMIT}: the factory update page may refuse it"
        )
    logger.info(
        "{}: {} bytes, within the limit of {}", target.name, size, LOADER_LIMIT
    )
    return target


def collect_spare_loader(loader, out):
    """Copy the smalltv-mod loader after checking that it is the official file.

    Returns:
        Path: the copied file.
    """
    digest = sha256_of(loader)
    if digest != LOADER_SHA256:
        sys.exit(f"loader SHA-256 {digest} is not the official v3.17.0 file")
    target = out / LOADER_NAME
    shutil.copyfile(loader, target)
    logger.info("{}: official file, SHA-256 checked", LOADER_NAME)
    return target


def write_sums(files, out):
    """Write SHA256SUMS for the release files (sha256sum -c can read it)."""
    lines = [f"{sha256_of(path)}  {path.name}\n" for path in files]
    (out / "SHA256SUMS").write_text("".join(lines), encoding="utf-8")
    logger.info("SHA256SUMS written for {} files", len(files))


def write_latest(version, images, out):
    """Write latest.json for the online update of the web page.

    Args:
        version: firmware version, for example "0.4.1".
        images: build name ("variant") -> copied image file.
        out: the release folder.
    """
    files = {
        variant: {
            "name": path.name,
            "size": path.stat().st_size,
            "sha256": sha256_of(path),
        }
        for variant, path in images.items()
    }
    for former, current in FORMER_BUILDS.items():
        files[former] = files[current]
    text = json.dumps({"version": version, "files": files}, indent=2)
    (out / "latest.json").write_text(text + "\n", encoding="utf-8")
    logger.info("latest.json written for {} builds", len(files))


def collect_set(envs, version, args, check):
    """Build (unless --skip-build), check and copy one board's images.

    Args:
        envs: PlatformIO environment -> (file name suffix, build name).
        version: firmware version, for example "0.5.0".
        args: the command line options.
        check: the image check for this board.

    Returns:
        dict: build name ("variant") -> copied image file.
    """
    images = {}
    for env, (suffix, variant) in envs.items():
        if not args.skip_build:
            build(env)
        images[variant] = collect_image(
            env, f"usp-mini-{version}{suffix}.bin", args.out, check
        )
    return images


def main():
    """Build all images, check them and fill the release folder."""
    args = parse_args()
    version = firmware_version()
    args.out.mkdir(parents=True, exist_ok=True)
    images = collect_set(IMAGES, version, args, verify)
    if args.sdc2:
        images.update(collect_set(SDC2_IMAGES, version, args, verify_sdc2))
    if not args.skip_build:
        build(LOADER_ENV)
    files = list(images.values())
    files.append(collect_loader(version, args.out))
    if args.loader:
        files.append(collect_spare_loader(args.loader, args.out))
    else:
        logger.warning(
            "No --loader given: the spare smalltv-mod loader "
            "is not in the set"
        )
    write_sums(files, args.out)
    write_latest(version, images, args.out)
    logger.success("Release set {} is in {}", version, args.out)


if __name__ == "__main__":
    main()
