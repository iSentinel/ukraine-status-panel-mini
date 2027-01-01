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

The same three builds for each ESP32 board: SDC2, C2, NM-TV-154 and Pro
(<board> is sdc2, c2, nmtv or pro):
    usp-mini-<version>-<board>.bin          main build
    usp-mini-<version>-<board>-shelly.bin   with the Shelly voltage screen
    usp-mini-<version>-<board>-nopower.bin  alerts and weather only

Since 0.6.1 the NM-TV-154 has no -shelly file: this build is no
longer made (RETIRED_BUILDS in tools/check_release_dir.py).

And one factory file for each of C2, NM-TV-154 and Pro: the main build
together with the boot loader and the memory layout, for the first install
over a cable (INSTALL_ESP32_EN.md):
    usp-mini-<version>-<board>-factory.bin

And usp-mini-<version>-elf.zip: firmware.elf of each ESP8266 build, with
the names of its functions. A panel does not need it; tools/crash_where.py
tells with it where a panel crashed. The other boards keep no addresses of
a crash, so their much larger files are left out.

Each image is checked with the check of its board, the same one the
release job runs (tools/verify_release_images.py). The folder also gets
a SHA256SUMS file and the update lists: the version and, for each build,
its file name, size and SHA-256. latest.json lists the ESP8266 and SDC2
builds; latest-c2.json, latest-nmtv.json and latest-pro.json list the
builds of the newer boards (a panel reads at most 2048 bytes of a list,
so one list for all boards would be too large). The panel and the "Check
for updates" button of its web page read the list of their board from the
firmware/ folder of the GitHub repository. The loaders and the factory
files are never in a list: the panel must not offer them as an update.
The lists of boards not tested on hardware are written too, but they are
not copied to firmware/: there such a board keeps its older list, and the
new release reaches it only through its test list (docs/BUILD.md,
"Publishing a release"). Nothing is uploaded or flashed.

Every panel image gets the smaller settings page (docs/BUILD.md, "Smaller
settings page"). This needs Node.js and, once, "npm ci" in the project folder.

Examples:
    python tools/build_release_set.py
    python tools/build_release_set.py --loader ~/Downloads/loader.bin
    python tools/build_release_set.py --skip-build --out dist
"""

import argparse
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import zipfile
from pathlib import Path

from loguru import logger

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import elf_sizes  # noqa: E402
import page_builds  # noqa: E402
import webui_minify  # noqa: E402
from build_names import FORMER_BUILDS, board_builds  # noqa: E402
from check_release_dir import (  # noqa: E402
    BUILD_VERSION,
    LIST_LIMIT,
    NEW_BOARDS,
    RETIRED_BUILDS,
    elf_file,
    held_lists,
    lists_for,
)
from verify_factory_layout import check_directory  # noqa: E402
from verify_release_images import check_build  # noqa: E402
from verify_usp_mini_image import verify  # noqa: E402

# PlatformIO environment -> (file name suffix in the release ("" = main),
# build name that the panel reports as "variant" in its status).
IMAGES = {
    "usp_mini_release_noshelly": ("", "esp8266-noshelly"),
    "usp_mini_release": ("-shelly", "esp8266"),
    "usp_mini_release_nopower": ("-nopower", "esp8266-nopower"),
}
# ESP32 boards. Each has the same three builds; their names start with the
# board name, so a panel never takes another board's file.
ESP32_BOARDS = ("sdc2",) + NEW_BOARDS
# Our loader: built and checked like the images, but kept out of latest.json.
LOADER_ENV = "usp_mini_loader"
# The factory firmware leaves 540672 bytes for an update file. The loader
# must stay well below that, so that factory versions with a little less
# room still take it: the build stops above this size (496 KB).
LOADER_LIMIT = 496 * 1024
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
    return parser.parse_args()


# The value of a #define in src/config.h: one complete string literal and,
# at most, a // comment after it. Anything else ("-dev2" "-x", a macro
# name) cannot be read for sure, so the script stops (issue #68).
DEFINE_VALUE = re.compile(r'[ \t]+"([^"\\]*)"[ \t]*(?://.*)?')


def read_define(text, name):
    """Return the string of `#define <name> "..."` in `text`, or None.

    Block comments are left out first and a line starting with // is not
    a #define, so a commented-out definition is ignored. The script stops
    when the name is defined more than once or its value is not exactly
    one string literal: the version must never be guessed.

    Args:
        text: the text of src/config.h.
        name: the name of the definition, for example "FW_VERSION".
    """
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    found = re.findall(
        rf"^[ \t]*#[ \t]*define[ \t]+{name}\b(.*)$", text, re.M
    )
    if not found:
        return None
    if len(found) > 1:
        sys.exit(f"{name} is defined {len(found)} times in src/config.h")
    value = DEFINE_VALUE.fullmatch(found[0].rstrip())
    if not value:
        sys.exit(
            f"{name} in src/config.h is not one plain string such as "
            f'"0.6.1" or "-dev2": {found[0].strip()!r}'
        )
    return value.group(1)


def firmware_version():
    """Read the version the panels will report, from src/config.h.

    It is FW_VERSION followed by FW_VERSION_SUFFIX, for example "0.6.0" or
    "0.6.0-dev14". File names and latest.json use the same text, so a
    panel never sees a list version that differs from its own. The script
    stops unless both are plain strings (read_define) and the version is
    "X.Y.Z" or "X.Y.Z-devN" (BUILD_VERSION).
    """
    text = (ROOT / "src" / "config.h").read_text(encoding="utf-8")
    release = read_define(text, "FW_VERSION")
    if release is None:
        sys.exit("FW_VERSION not found in src/config.h")
    suffix = read_define(text, "FW_VERSION_SUFFIX") or ""
    version = release + suffix
    if not BUILD_VERSION.fullmatch(version):
        # Stop before anything is built or written (issue #68).
        sys.exit(
            f"src/config.h gives version {version!r}: expected X.Y.Z or "
            "X.Y.Z-devN, such as 0.6.1 or 0.6.1-dev2"
        )
    if suffix:
        # The release job takes only three plain numbers, such as 0.6.0.
        logger.warning(
            "FW_VERSION_SUFFIX is {!r}: a test set, not a release", suffix
        )
    return version


# Settings for a device check of the Formula 1 screen only (docs/SPORTS.md):
# a test calendar address and a shorter wait. A release image never has them.
TEST_ONLY_FLAGS = ("USP_SPORTS_URL", "USP_SPORTS_BASE", "USP_SPORTS_POLL_MIN")
# Text that only a build with its own calendar address or wait has
# (USP_SPORTS_CUSTOM in src/MiniSports.h, written by src/WebPortal.cpp).
CUSTOM_MARK = b"USP-SPORTS-CUSTOM-BUILD"


def real_sports_url():
    """The published calendar address, read from src/MiniSports.h, as it
    sits in an image: the text and its closing zero byte."""
    header = (ROOT / "src" / "MiniSports.h").read_text(encoding="utf-8")
    found = re.search(r'#define USP_SPORTS_URL "([^"]+)"', header)
    if not found:
        sys.exit("src/MiniSports.h: the calendar address was not found")
    return found.group(1).encode() + b"\0"


# Extra flags PlatformIO takes from the environment for every build.
FLAG_VARIABLES = ("PLATFORMIO_BUILD_FLAGS", "PLATFORMIO_BUILD_SRC_FLAGS")


def refuse_test_settings(environ):
    """Stop when the environment adds a device-check flag to every build.

    Args:
        environ: the environment variables, for example os.environ.
    """
    for name in FLAG_VARIABLES:
        found = [flag for flag in TEST_ONLY_FLAGS if flag in environ.get(name, "")]
        if found:
            sys.exit(f"{name} sets {', '.join(found)}: a device-check "
                     "setting must not go into a release")


# The version of the images comes only from src/config.h (issue #105). A
# build flag that sets one of these would change the version inside the
# image, while the file names and latest*.json keep the one of config.h:
# the panel would then report a version that differs from its update list.
VERSION_FLAGS = ("FW_VERSION", "FW_VERSION_SUFFIX")


def version_flags(macros):
    """The names of VERSION_FLAGS among `macros` ("NAME" or "NAME=VALUE")."""
    return sorted({m.partition("=")[0] for m in macros} & set(VERSION_FLAGS))


def refuse_version_flags(environ, envs, ini):
    """Stop when a build flag would set the firmware version.

    Checked are the flags PlatformIO takes from the environment for every
    build (FLAG_VARIABLES) and the flags of each release environment in
    platformio.ini (build_flags and build_src_flags, "extends" included).

    Args:
        environ: the environment variables, for example os.environ.
        envs: the PlatformIO environments of the release set.
        ini: platformio.ini as page_builds.read_ini() reads it.
    """
    for name in FLAG_VARIABLES:
        try:
            found = version_flags(page_builds.defines(environ.get(name, "")))
        except ValueError as exc:   # for example an unclosed quote
            sys.exit(f"{name} cannot be read: {exc}")
        if found:
            sys.exit(f"{name} sets {', '.join(found)}: the version must "
                     "come only from src/config.h")
    for env in envs:
        found = version_flags(page_builds.effective_defines(ini, env))
        if found:
            sys.exit(f"platformio.ini, env:{env} sets {', '.join(found)}: "
                     "the version must come only from src/config.h")


def release_envs():
    """Every PlatformIO environment the release set builds, loader too."""
    envs = list(IMAGES)
    for board in ESP32_BOARDS:
        envs += list(board_images(board))
    return envs + [LOADER_ENV]


def has_sports(env, ini):
    """True when the PlatformIO environment builds the Formula 1 screen."""
    if env == LOADER_ENV:
        return False
    return "USP_MINI_SPORTS=0" not in page_builds.effective_defines(ini, env)


def check_sports_url(env, data, ini):
    """Stop when an image was built with device-check calendar settings.

    Such an image (its own USP_SPORTS_URL or USP_SPORTS_POLL_MIN) left in
    .pio/build must not be taken into a release by --skip-build. It holds
    CUSTOM_MARK; an image with the screen must also hold the exact
    published address.
    """
    if CUSTOM_MARK in data:
        sys.exit(f"{env}: the image was built with device-check calendar "
                 "settings; build it again")
    if has_sports(env, ini) and real_sports_url() not in data:
        sys.exit(f"{env}: the image has not the published calendar "
                 "address; build it again")


def sha256_of(path):
    """Return the SHA-256 of a file as a hex string."""
    return hashlib.sha256(path.read_bytes()).hexdigest()


def build(env):
    """Build one PlatformIO environment; stop the script if it fails."""
    logger.info("Building {}", env)
    result = subprocess.run(["pio", "run", "-e", env], cwd=ROOT,
                            env=dict(os.environ, USP_WEBUI_MINIFY="1"))
    if result.returncode != 0:
        sys.exit(f"build failed: {env}")


def check_minify_tools():
    """Stop before the first build when terser or clean-css-cli is missing."""
    try:
        for name in webui_minify.PACKAGES:
            webui_minify.tool_path(name)
    except RuntimeError as exc:
        sys.exit(str(exc))


def check_page(env):
    """Stop when a built image does not hold its smaller settings page.

    An image left in .pio/build by an ordinary build must not be taken
    into a release by --skip-build.
    """
    folder = ROOT / ".pio" / "build" / env
    problems = page_builds.check_image(env, folder / "firmware.bin", folder,
                                       minify=True)
    if problems:
        sys.exit(f"{env}: " + "; ".join(problems))


def board_images(board):
    """Return the builds of one ESP32 board, in the form of IMAGES.

    The PlatformIO environment is "usp_mini_" and the build name with "_"
    for "-", for example c2-nopower -> usp_mini_c2_nopower. Builds that are
    no longer made (RETIRED_BUILDS) are left out.
    """
    return {
        "usp_mini_" + build.replace("-", "_"): (suffix, build)
        for build, suffix in board_builds(board).items()
        if build not in RETIRED_BUILDS
    }


def collect_image(env, name, out, check=verify):
    """Check one built image and copy it into the release folder.

    Args:
        env: PlatformIO environment that built the image.
        name: file name in the release, for example "usp-mini-0.4.3.bin".
        out: the release folder.
        check: function(file bytes) that checks the image for its board.

    Returns:
        Path: the copied file.
    """
    image = ROOT / ".pio" / "build" / env / "firmware.bin"
    if not image.is_file():
        sys.exit(f"image not found: {image}")
    data = image.read_bytes()
    check_sports_url(env, data, page_builds.read_ini())
    try:
        report = check(data)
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


def collect_factory(board, version, out):
    """Check the factory file of a board's main build and copy it.

    The factory file is made by the build next to firmware.bin. It is
    checked together with the boot loader and the memory layout table of
    the same build (tools/verify_factory_layout.py).

    Returns:
        Path: the copied file, for example usp-mini-0.6.0-c2-factory.bin.
    """
    folder = ROOT / ".pio" / "build" / f"usp_mini_{board}_noshelly"
    try:
        check_directory(folder, board, f"{board}-noshelly")
    except (ValueError, OSError, struct.error) as exc:
        sys.exit(f"factory check failed for {board}: {exc}")
    target = out / f"usp-mini-{version}-{board}-factory.bin"
    shutil.copyfile(folder / "firmware.factory.bin", target)
    logger.info("{}: {} bytes, check PASS", target.name, target.stat().st_size)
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


def check_elf(env, folder):
    """Stop unless firmware.elf and firmware.bin in `folder` are one build.

    The function names of another build would point to the wrong places.
    Each part of the program must be in the image byte for byte. Only
    .irom0.text is not compared: the build writes the size and the checksum
    of the image into it afterwards.
    """
    image = (folder / "firmware.bin").read_bytes()
    data = (folder / "firmware.elf").read_bytes()
    parts = [
        part for part in elf_sizes.section_headers(data)
        if part["type"] == elf_sizes.SHT_PROGBITS
        and part["flags"] & elf_sizes.SHF_ALLOC
        and part["name"] != ".irom0.text"
    ]
    if not parts or any(
        elf_sizes.section_bytes(data, part["offset"], part["size"])
        not in image for part in parts
    ):
        sys.exit(f"{env}: firmware.elf and firmware.bin are not one build")


def collect_elf(version, out):
    """Pack firmware.elf of the ESP8266 builds, each named after its build.

    Each file must belong to the image next to it (check_elf).

    Returns:
        Path: the new file, for example usp-mini-0.7.0-elf.zip.
    """
    target = out / elf_file(version)
    with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED) as pack:
        for env, (_, variant) in IMAGES.items():
            folder = ROOT / ".pio" / "build" / env
            check_elf(env, folder)
            pack.write(folder / "firmware.elf", f"{variant}.elf")
    logger.info("{}: {} bytes", target.name, target.stat().st_size)
    return target


def write_sums(files, out):
    """Write SHA256SUMS for the release files (sha256sum -c can read it)."""
    lines = [f"{sha256_of(path)}  {path.name}\n" for path in files]
    (out / "SHA256SUMS").write_text("".join(lines), encoding="utf-8")
    logger.info("SHA256SUMS written for {} files", len(files))


def write_lists(version, images, out):
    """Write the update lists that the panels and the web page read.

    latest.json is for the ESP8266 and SDC2 builds; each newer board gets
    a list of its own, such as latest-c2.json (check_release_dir.py,
    lists_for). A panel reads at most LIST_LIMIT bytes of a list.

    Args:
        version: firmware version, for example "0.4.1".
        images: build name ("variant") -> copied image file.
        out: the release folder.
    """
    for name, builds in lists_for(version).items():
        files = {}
        for variant in builds:
            # A former build name is offered the file that replaced it.
            path = images[FORMER_BUILDS.get(variant, variant)]
            files[variant] = {
                "name": path.name,
                "size": path.stat().st_size,
                "sha256": sha256_of(path),
            }
        text = json.dumps({"version": version, "files": files}, indent=2)
        if len(text) + 1 > LIST_LIMIT:
            sys.exit(f"{name} is larger than {LIST_LIMIT} bytes")
        (out / name).write_text(text + "\n", encoding="utf-8")
        logger.info("{} written for {} builds", name, len(files))
        if name in held_lists(version):
            # The board is not tested on hardware: this list is only the
            # source of its test list (tools/make_beta_lists.py).
            logger.warning(
                "{}: board not tested on hardware, do not copy this list "
                "to firmware/",
                name,
            )


def collect_set(envs, version, args):
    """Build (unless --skip-build), check and copy one board's images.

    Args:
        envs: PlatformIO environment -> (file name suffix, build name).
        version: firmware version, for example "0.5.0".
        args: the command line options.

    Returns:
        dict: build name ("variant") -> copied image file.
    """
    images = {}
    for env, (suffix, variant) in envs.items():
        if not args.skip_build:
            build(env)
        check_page(env)
        images[variant] = collect_image(
            env,
            f"usp-mini-{version}{suffix}.bin",
            args.out,
            lambda raw, build_name=variant: check_build(raw, build_name),
        )
    return images


def main():
    """Build all images, check them and fill the release folder."""
    args = parse_args()
    refuse_test_settings(os.environ)
    refuse_version_flags(os.environ, release_envs(), page_builds.read_ini())
    version = firmware_version()
    check_minify_tools()
    args.out.mkdir(parents=True, exist_ok=True)
    images = collect_set(IMAGES, version, args)
    for board in ESP32_BOARDS:
        images.update(collect_set(board_images(board), version, args))
    if not args.skip_build:
        build(LOADER_ENV)
    files = list(images.values())
    files += [
        collect_factory(board, version, args.out) for board in NEW_BOARDS
    ]
    files.append(collect_loader(version, args.out))
    files.append(collect_elf(version, args.out))
    if args.loader:
        files.append(collect_spare_loader(args.loader, args.out))
    else:
        logger.warning(
            "No --loader given: the spare smalltv-mod loader "
            "is not in the set"
        )
    write_sums(files, args.out)
    write_lists(version, images, args.out)
    logger.success("Release set {} is in {}", version, args.out)


if __name__ == "__main__":
    main()
