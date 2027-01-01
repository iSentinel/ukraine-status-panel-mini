#!/usr/bin/env python3
"""Build the panel firmware with the features you choose.

You name the board and the features to leave out or to add. The script
starts from the fullest ready-made build of that board, takes away also
what cannot work without the features you left out, builds the firmware
with PlatformIO and checks that it fits into the panel. Alerts, Wi-Fi,
clock, weather, settings and updates are in every build.

The result is a folder with three files:
    firmware.bin          the file to upload on the page of the panel
    firmware.bin.sha256   its checksum
    build.json            the board, the features and the sizes

Such a panel calls itself "<board>-custom". It gets no update by itself:
build a newer file the same way, or pick a ready-made build on its page.
Only the ready-made builds are tested on real panels. The first
installation of a new panel is done with a ready-made build too.

Examples:
    python3 tools/build_custom.py --list
    python3 tools/build_custom.py --board ultra --without fuel,crypto
    python3 tools/build_custom.py --board nmtv --with voltage --without mqtt
    python3 tools/build_custom.py --board sdc2 --without power --show

Needs: Python 3.8+, loguru, platformio and, for the smallest settings
page, zopfli (pip install loguru platformio zopfli).
"""

import argparse
import hashlib
import json
import os
import shlex
import shutil
import subprocess
import sys
from pathlib import Path

from loguru import logger

from check_app import identify
from check_image_size import MIN_FREE_BYTES, slot_size
from compare_build_size import used_bytes
from feature_list import FEATURES, with_dependents
from gzip_webui import CUT_HEADER
from page_builds import build_flags, defines, header_blob, read_ini

ROOT = Path(__file__).resolve().parent.parent
# Board -> its ready-made build with the most features (platformio.ini).
BOARDS = {
    "ultra": "usp_mini_release",
    "sdc2": "usp_mini_sdc2",
    "c2": "usp_mini_c2",
    "nmtv": "usp_mini_nmtv_noshelly",
    "pro": "usp_mini_pro",
}
ENV = "usp_mini_custom"
BUILD_DIR = ROOT / ".pio" / "build_custom" / ENV
PROJECT = """\
; Made by tools/build_custom.py. Do not edit: it is written on every run.
[platformio]
; A folder of its own: PlatformIO empties it when the project file changes.
build_dir = .pio/build_custom

[env:{env}]
extends = env:{base}
build_flags =
{flags}
"""
FLAG_OF = {feature.name.lower(): feature.flag for feature in FEATURES}
ALL_FLAGS = set(FLAG_OF.values())


def flags_of(names):
    """The flags of a text such as "fuel, crypto"; ValueError for a wrong name."""
    words = [word.strip() for word in names.split(",") if word.strip()]
    unknown = [word for word in words if word.lower() not in FLAG_OF]
    if unknown:
        raise ValueError(f"no such feature: {', '.join(unknown)} (see --list)")
    return {FLAG_OF[word.lower()] for word in words}


def names_of(flags):
    """The names of `flags`, in the order of the feature list."""
    return [feature.name for feature in FEATURES if feature.flag in flags]


def base_off(board):
    """The features that the ready-made build of `board` leaves out."""
    macros = defines(build_flags(read_ini(), BOARDS[board]))
    off = {name[:-2] for name in macros if name.endswith("=0")}
    return with_dependents(off & ALL_FLAGS)


def chosen_off(base, add, leave_out):
    """The features to leave out of the build.

    `base` is what the ready-made build leaves out, `add` and `leave_out`
    are the owner's choice. ValueError when a feature of `add` needs one
    that is left out.
    """
    off = (base - add) | leave_out
    missing = add & with_dependents(off)
    if missing:
        needs = {need for feature in FEATURES if feature.flag in missing
                 for need in feature.needs}
        raise ValueError(f"{', '.join(names_of(missing))} cannot work without "
                         f"{', '.join(names_of(needs & with_dependents(off)))}")
    return with_dependents(off)


def custom_flags(flags_text, off):
    """The build flags of the ready-made build with the chosen features.

    A flag must not stand there twice with different values, so the old
    values of the features are taken out first.
    """
    words, kept = shlex.split(flags_text), []
    while words:
        word = words.pop(0)
        value = words.pop(0) if word == "-D" else word[2:]
        flag, _, number = value.partition("=")
        if word.startswith("-D") and flag in ALL_FLAGS and \
                (number == "0" or flag in off):
            continue
        kept.append(f"-D {value}" if word == "-D" else word)
    kept += [f"-D {flag}=0" for flag in sorted(off)]
    return kept + ["-D USP_CUSTOM_BUILD"]


def write_project(board, off, folder):
    """Write the file that adds this build to platformio.ini; returns its path."""
    flags = custom_flags(build_flags(read_ini(), BOARDS[board]), off)
    path = folder / "custom.ini"
    folder.mkdir(parents=True, exist_ok=True)
    path.write_text(PROJECT.format(env=ENV, base=BOARDS[board],
                                   flags="\n".join(f"\t{flag}" for flag in flags)),
                    encoding="utf-8")
    return path


def run_build(project):
    """Build with PlatformIO, show its output and return it as text.

    platformio.ini finds `project` through a variable of the environment.
    The ESP32 builds start PlatformIO a second time by themselves, without
    our command line, and that second run has to find the file as well.
    """
    command = [sys.executable, "-m", "platformio", "run", "-e", ENV]
    lines = []
    with subprocess.Popen(command, cwd=ROOT, stdout=subprocess.PIPE,
                          env={**os.environ, "USP_CUSTOM_INI": str(project)},
                          stderr=subprocess.STDOUT, text=True) as build:
        for line in build.stdout:
            print(line, end="", flush=True)
            lines.append(line)
    if build.returncode:
        raise RuntimeError("the build failed: see the messages above")
    return "".join(lines)


def page_bytes():
    """The size of the packed settings page of the last build."""
    cut = BUILD_DIR / "webui" / CUT_HEADER
    return len(header_blob(cut if cut.exists() else ROOT / "src" / "webui.h"))


def report(board, off, image, log):
    """What build.json says about a finished build."""
    size, slot = len(image), slot_size(log)
    if slot is None:
        raise RuntimeError("the build log does not name the sizes")
    return {
        "board": board,
        "features": names_of(ALL_FLAGS - off),
        "without": names_of(off),
        "file": size,
        "free": slot - size,
        "ram": used_bytes(log, "RAM"),
        "page": page_bytes(),
        "sha256": hashlib.sha256(image).hexdigest(),
    }


def save(info, image, folder):
    """Write the three files of the result into an empty folder."""
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    (folder / "firmware.bin").write_bytes(image)
    (folder / "firmware.bin.sha256").write_text(
        f"{info['sha256']}  firmware.bin\n", encoding="utf-8")
    (folder / "build.json").write_text(json.dumps(info, indent=2) + "\n",
                                       encoding="utf-8")


def make(board, off):
    """Build the firmware without `off`; returns its report and the file."""
    log = run_build(write_project(board, off, ROOT / ".pio" / "custom"))
    image = (BUILD_DIR / "firmware.bin").read_bytes()
    info = report(board, off, image, log)
    check_image(image, info)
    return info, image


def check_image(image, info):
    """Raise ValueError for a file that a panel of this board would refuse."""
    name = identify(image, info["sha256"]).variant
    # In the firmware the Ultra has the name of its chip
    board = "esp8266" if info["board"] == "ultra" else info["board"]
    if name != f"{board}-custom":
        raise ValueError(f"the file calls itself {name}")


def build(board, off):
    """Build, check the room and save the files; returns the exit code."""
    info, image = make(board, off)
    if info["free"] < MIN_FREE_BYTES:
        logger.error("Too large by {} bytes: leave out one more feature",
                     MIN_FREE_BYTES - info["free"])
        return 1
    folder = ROOT / "dist" / f"{board}-custom"
    save(info, image, folder)
    logger.success("{} bytes, {} bytes free: {}", info["file"], info["free"], folder)
    return 0


def print_features():
    """Print the features, their names and what they need."""
    for feature in FEATURES:
        needs = ", ".join(names_of(set(feature.needs)))
        print(f"{feature.name:15} {feature.title}" + (f" (needs {needs})" if needs else ""))


def parse_args(argv):
    """Read the command line (see --help)."""
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--list", action="store_true", help="print the features")
    parser.add_argument("--board", choices=BOARDS, help="the panel the firmware is for")
    parser.add_argument("--without", default="", metavar="NAMES",
                        help="features to leave out, with commas between them")
    parser.add_argument("--with", default="", metavar="NAMES", dest="add",
                        help="features the ready-made build of the board does not have")
    parser.add_argument("--show", action="store_true",
                        help="only print the set of features, do not build")
    args = parser.parse_args(argv)
    if not args.list and not args.board:
        parser.error("--board or --list is needed")
    return args


def main(argv=None):
    """Choose the features and build; exit code 1 when that is not possible."""
    args = parse_args(argv)
    if args.list:
        print_features()
        return 0
    try:
        off = chosen_off(base_off(args.board), flags_of(args.add), flags_of(args.without))
        logger.info("In the build: {}", ", ".join(names_of(ALL_FLAGS - off)))
        logger.info("Left out: {}", ", ".join(names_of(off)) or "nothing")
        return 0 if args.show else build(args.board, off)
    except (ValueError, RuntimeError) as error:
        logger.error("{}", error)
        return 1


if __name__ == "__main__":
    sys.exit(main())
