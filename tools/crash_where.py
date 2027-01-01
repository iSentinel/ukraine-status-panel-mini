#!/usr/bin/env python3
"""Tell in which function of the firmware a panel crashed.

After a crash the panel keeps a few addresses of its program and shows them
in /api/status, in "lastCrash". An address alone says nothing. This tool
turns each one into the name of a function and the distance from its start:

    epc    0x401048fa  lmacProcessTxSuccess +0x62

The names are in firmware.elf, a file that every build makes. From 0.7.0 on
the file is kept for the ESP8266 builds of each version, in
firmware/<version>/usp-mini-<version>-elf.zip and in the release on GitHub.
When there is none, the tool builds the commit of the panel again in a
temporary folder and compares the result with the published files. A build
that comes out different from the published one is refused, because its
addresses would give wrong names.

IMPORTANT: a crash does not say which build it comes from, only its version
without the test label, for example 0.7.0 for 0.7.0-dev2 as well. When the
panel was updated after the crash, the names are WRONG, and the tool cannot
see it. So the answer starts with NOT VERIFIED until you give the build that
really crashed with --crash-build: its commit and its name ("variant" of
/api/status at that time, for example esp8266-noshelly). Both are needed: one
commit gives several builds, and their functions are at different addresses.

What the tool needs:
  * a status saved to a file, the whole answer of /api/status. It is read
    only on this computer. It has the name of your Wi-Fi network in it, so
    do not publish it;
  * git, with the commit in this repository, and PlatformIO ("pio") to
    build. The first build of a board downloads its tools and takes minutes.

Good to know:
  * only the ESP8266 panels (SmallTV Ultra) keep addresses of a crash. For
    another board give the addresses of its serial log with --address. The
    tool was tried only on ESP8266 builds: whether a build of another board
    comes out the same as the published file, its own check will tell;
  * an address of a trace is the place the program would have returned to,
    so the call itself stands just before it;
  * the trace is collected from the memory of the program. Old addresses can
    be among the real ones.

Examples:
    python3 tools/crash_where.py status.json
    python3 tools/crash_where.py status.json --crash-build FULL_COMMIT esp8266
    python3 tools/crash_where.py status.json --built folder_of_the_build
    python3 tools/crash_where.py status.json --built usp-mini-0.7.0-elf.zip
    python3 tools/crash_where.py status.json --address 0x40231234 0x401048fa

Exit code 0 when the names were found, 1 when they cannot be told.
Needs: Python 3.9+ and loguru (pip install loguru).
"""

import argparse
import bisect
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path
from typing import NamedTuple

from loguru import logger

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import elf_sizes  # noqa: E402
from build_release_set import ESP32_BOARDS, IMAGES, board_images  # noqa: E402
from build_release_set import sha256_of  # noqa: E402
from check_app import FIRMWARE, known_apps  # noqa: E402
from check_release_dir import elf_file  # noqa: E402
from image_target import expected  # noqa: E402

COMMIT = re.compile(r"[0-9a-f]{40}|[0-9a-f]{64}")
# Kinds of symbols in an ELF file that can name a place in a program: no
# kind (functions written in assembler) and a function.
CODE_KINDS = (0, 2)
SHF_EXECINSTR = 4      # section flag: holds program code
SHN_ABS = 0xFFF1       # the symbol is a fixed address: a function of the chip
CODE_START = 0x40000000   # no code of the ESP8266 and ESP32 lies lower
# Some functions do not say their size. They are small: an address farther
# from the start than this is not theirs.
MAX_UNSIZED = 0x1000
# These addresses of a crash are places to return to after a call.
RETURNS = ("failAddr", "trace")


class CrashError(ValueError):
    """The place of the crash cannot be told."""


class Symbol(NamedTuple):
    """One named place of a program."""

    start: int
    size: int   # 0 when the file does not say it
    name: str


class Build(NamedTuple):
    """What tells one build from all others."""

    commit: str
    variant: str   # the name of the build, for example "esp8266-noshelly"


def parse_args():
    """Read the command line options.

    Returns:
        argparse.Namespace: the options chosen by the user.
    """
    parser = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    parser.add_argument(
        "status", type=Path, help="saved answer of /api/status"
    )
    parser.add_argument(
        "--built", type=Path,
        help="folder with firmware.bin and firmware.elf of the same build, "
        "or the kept -elf.zip file; nothing is built then",
    )
    parser.add_argument(
        "--crash-build", nargs=2, metavar=("COMMIT", "VARIANT"),
        help="the build that ran when the panel crashed: its full commit and "
        "its name, for example esp8266-noshelly",
    )
    parser.add_argument(
        "--address", nargs="+", metavar="0x...",
        type=lambda text: int(text, 16),
        help="name these addresses instead of the ones in the status",
    )
    return parser.parse_args()


def environment_of(variant):
    """The PlatformIO environment that makes the build `variant`."""
    builds = dict(IMAGES)
    for board in ESP32_BOARDS:
        builds.update(board_images(board))
    for env, (_, name) in builds.items():
        if name == variant:
            return env
    raise CrashError(f"no published build has the name {variant!r}")


def crash_addresses(status, crash_build):
    """The addresses of the last crash: a list of (what it is, address).

    Without `crash_build`, the build given by the user, the crash must at
    least be from the version that the panel runs now.
    """
    crash = status.get("lastCrash")
    if not crash:
        raise CrashError("the status has no crash in it")
    base = status["version"].partition("-")[0]
    if not crash_build and crash.get("fw") != base:
        raise CrashError(
            f"the crash is from version {crash.get('fw')}, but the panel runs "
            f"{base} now: give the build that crashed with --crash-build"
        )
    found = [("epc", crash.get("epc")), ("failAddr", crash.get("failAddr"))]
    found += [("trace", address) for address in crash.get("trace", [])]
    found = [(what, int(address, 16)) for what, address in found if address]
    if not found:
        raise CrashError("the crash has no address (a stop of the whole chip)")
    return found


def run(command, folder, **options):
    """Run a command in `folder`; stop with its name when it fails."""
    done = subprocess.run(command, cwd=folder, check=False, **options)
    if done.returncode:
        raise CrashError(f"failed: {' '.join(map(str, command))}")


def build_again(commit, env, folder):
    """Build `env` of `commit` in the empty folder `folder`.

    Returns:
        Path: the folder with firmware.bin and firmware.elf.
    """
    source = folder / "source"
    run(["git", "worktree", "add", "--quiet", "--detach", source, commit],
        ROOT)
    # Nothing set for another build may change this one.
    clean = {k: v for k, v in os.environ.items()
             if not k.startswith("PLATFORMIO_BUILD_")}
    logger.info("Building {} of {}", env, commit[:12])
    run(["pio", "run", "-e", env], source, env=clean, stdout=sys.stderr)
    return source / ".pio" / "build" / env


def read_kept(path, variant):
    """The firmware.elf of the build `variant` from a kept -elf.zip file."""
    with zipfile.ZipFile(path) as pack:
        name = f"{variant}.elf"
        if name not in pack.namelist():
            raise CrashError(f"{path} has no build {variant!r}")
        if pack.getinfo(name).file_size > elf_sizes.MAX_ELF_BYTES:
            raise CrashError(f"{name} in {path} is too large")
        logger.info("The names are from {}", path)
        return pack.read(name)


def read_built(folder, status, build):
    """The firmware.elf of a build folder, after the check of its image."""
    check_same(folder / "firmware.bin", status, build)
    return (folder / "firmware.elf").read_bytes()


def check_identity(data, build):
    """Refuse a firmware.elf that is not exactly the build `build`.

    The firmware carries its commit and a mark of its board and features.
    """
    if build.commit.encode() not in data:
        raise CrashError(f"the build is not made from {build.commit}")
    if expected(build.variant).encode() not in data:
        raise CrashError(f"the build is not {build.variant}")


def check_same(image, status, build):
    """Refuse an image that differs from the published one of `build`."""
    digest = sha256_of(image)
    name = [status["version"], build.variant]
    apps = {sha: list(app) for sha, app in known_apps().items()}
    if digest in apps:
        if apps[digest][1] != build.variant:
            raise CrashError(f"the build is the published "
                             f"{' '.join(apps[digest])}, not {build.variant}")
        logger.success("The build is the published {} {}", *apps[digest])
    elif build.commit == status["build"] and name in apps.values():
        raise CrashError(
            f"this build of {' '.join(name)} differs from the published file: "
            "its names would be wrong"
        )
    else:
        logger.warning(
            "This is not a published build. Compare the file yourself, "
            "SHA-256 {}", digest
        )


def read_symbols(data):
    """The functions of an ELF file, sorted by their addresses."""
    sections = elf_sizes.section_headers(data)
    code = {i for i, s in enumerate(sections) if s["flags"] & SHF_EXECINSTR}
    found = set()
    for table in sections:
        if table["type"] != elf_sizes.SHT_SYMTAB:
            continue
        strings = sections[table["link"]]
        names, rows = (
            elf_sizes.section_bytes(data, part["offset"], part["size"])
            for part in (strings, table)
        )
        for row in elf_sizes.SYMBOL.iter_unpack(rows):
            name, start, size, info, _, index = row
            if index not in code and index != SHN_ABS:
                continue
            text = elf_sizes.text_at(names, name)
            # Names that start with "." or "$" are marks inside a function.
            if start >= CODE_START and info & 15 in CODE_KINDS \
                    and text and text[0] not in ".$":
                found.add(Symbol(start, size, text))
    if not found:
        raise CrashError("firmware.elf has no function names")
    return sorted(found)


def place_of(symbols, address, returns=False):
    """Name the function at `address` and the distance from its start.

    With `returns` the address is the one after a call. A call can be the
    last thing of a function, so the byte before the address is looked up.
    """
    looked = address - 1 if returns else address
    # Of several names of one place the one with a known size comes last.
    at = bisect.bisect_right(symbols, looked, key=lambda s: s.start) - 1
    if at < 0:
        return "unknown"
    symbol = symbols[at]
    if looked >= symbol.start + (symbol.size or MAX_UNSIZED):
        return f"unknown, after {symbol.name}"
    return f"{symbol.name} +0x{address - symbol.start:x}"


def readable(text):
    """Turn the C++ names of the compiler into the ones in the source."""
    tool = shutil.which("c++filt")
    if not tool:
        logger.info("c++filt (binutils) is not installed: C++ names stay as "
                    "the compiler writes them")
        return text
    return subprocess.run([tool], input=text, capture_output=True, text=True,
                          check=True).stdout


def heading(build, verified):
    """The first lines of the answer: which build the names are from."""
    if verified:
        return (f"Build {build.variant} {build.commit},\n"
                "given with --crash-build\n")
    return (
        f"NOT VERIFIED: names of the build {build.variant} {build.commit}\n"
        "The panel runs this build now. The crash does not say its own build: "
        "if the\npanel was updated after the crash, these names are wrong. "
        "See --crash-build.\n"
    )


def report(data, addresses):
    """One line for each address, with the names of the ELF file `data`."""
    symbols = read_symbols(data)
    lines = [f"{what:<9}0x{address:08x}  "
             f"{place_of(symbols, address, what in RETURNS)}\n"
             for what, address in addresses]
    return readable("".join(lines))


def read_status(path):
    """Read a saved status; refuse one that does not name its build."""
    status = json.loads(path.read_text(encoding="utf-8"))
    missing = {"version", "variant", "build"} - set(status)
    if missing:
        raise CrashError(f"the status has no {', '.join(sorted(missing))}: "
                         "save the whole answer of /api/status")
    return status


def find_elf(args, status, build):
    """The firmware.elf of `build`: given, kept, or made again."""
    env = environment_of(build.variant)
    version = status["version"]
    built = args.built or FIRMWARE / version / elf_file(version)
    if built.is_dir():
        return read_built(built, status, build)
    if args.built or built.is_file() and build.commit == status["build"]:
        return read_kept(built, build.variant)
    with tempfile.TemporaryDirectory(prefix="usp-crash-") as folder:
        try:
            built = build_again(build.commit, env, Path(folder))
            return read_built(built, status, build)
        finally:
            subprocess.run(["git", "worktree", "remove", "--force",
                            Path(folder) / "source"], cwd=ROOT, check=False)


def find(args):
    """Find the names for the options `args`; return the text to print."""
    status = read_status(args.status)
    build = Build(*args.crash_build or (status["build"], status["variant"]))
    if not COMMIT.fullmatch(build.commit):
        raise CrashError(f"the build {build.commit!r} is not exactly one full "
                         "commit and cannot be made again")
    addresses = [("address", a) for a in args.address or []] \
        or crash_addresses(status, args.crash_build)
    data = find_elf(args, status, build)
    check_identity(data, build)
    return heading(build, bool(args.crash_build)) + report(data, addresses)


def main():
    """Print the names; exit with 1 when they cannot be told."""
    try:
        print(find(parse_args()), end="")
    except (CrashError, elf_sizes.ElfError, OSError, ValueError,
            struct.error, zipfile.BadZipFile) as problem:
        logger.error("{}", problem)
        sys.exit(1)


if __name__ == "__main__":
    main()
