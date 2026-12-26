#!/usr/bin/env python3
"""Try tools/check_release_dir.py on broken copies of the newest release.

The newest release is the version in firmware/latest.json (0.5.0 or later).
Each case copies that release folder and latest.json into a temporary
folder, breaks one thing and expects the check to fail; the untouched copy
must pass. Run from the repository folder:

    python3 tests/test_check_release_dir.py

Needs: Python 3.8+ and loguru (pip install loguru). Exits with 1 when a
case gives the wrong answer.
"""
import hashlib
import json
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from check_release_dir import (  # noqa: E402
    NEW_BOARDS,
    ReleaseError,
    board_builds,
    check_held_lists,
    check_lists,
    held_lists,
    lists_for,
    logger,
    release_files,
    sha256_of,
    version_tuple,
)

# A made-up release with the boards added in 0.6.0 (C2, NM-TV-154, Pro).
NEW_VERSION = "0.6.0"
# The release that firmware/latest.json offers; its folder is the one copied.
VERSION = json.loads((ROOT / "firmware" / "latest.json").read_text())["version"]


def make_copy(work):
    """Copy the update lists and every folder they name into `work`.

    The lists are latest.json and, from 0.6.0 on, one per newer board
    (latest-c2.json and so on). The list of a held board names an older
    release, so that folder is needed too. Returns the copied folder of
    the release.
    """
    for update_list in (ROOT / "firmware").glob("latest*.json"):
        shutil.copy(update_list, work / update_list.name)
        named = json.loads(update_list.read_text())["version"]
        if not (work / named).exists():
            shutil.copytree(ROOT / "firmware" / named, work / named)
    return work / VERSION


def make_new_release(work, version=NEW_VERSION, lists=None):
    """Write a complete made-up release into `work`; return its folder.

    The files hold only their own name: this check looks at names, sizes
    and SHA-256 values, not at what is inside (tools/verify_release_images.py
    does that).

    Args:
        work: the folder that stands for firmware/.
        version: the made-up version, 0.6.0 unless given.
        lists: names of the update lists to write for this version
            (default: every list of a release).
    """
    folder = work / version
    folder.mkdir()
    sums = ""
    for name in sorted(release_files(version)):
        (folder / name).write_text(name)
        sums += f"{hashlib.sha256(name.encode()).hexdigest()}  {name}\n"
    (folder / "SHA256SUMS").write_text(sums)
    (folder / "RELEASE.md").write_text("test release\n")
    for list_name, builds in lists_for(version).items():
        if lists is None or list_name in lists:
            write_list(work / list_name, version, builds)
    return folder


def write_list(path, version, builds):
    """Write one update list of the made-up `version` for `builds`."""
    files = {}
    for build, suffix in builds.items():
        name = f"usp-mini-{version}{suffix}.bin"
        files[build] = {"name": name, "size": len(name),
                        "sha256": hashlib.sha256(name.encode()).hexdigest()}
    path.write_text(json.dumps({"version": version, "files": files}, indent=2))


def edit_list(work, name, change):
    """Apply `change` to the parsed list `name` (such as latest-c2.json)."""
    path = work / name
    data = json.loads(path.read_text())
    change(data)
    path.write_text(json.dumps(data))


def new_board_cases():
    """Name, what to break in the made-up 0.6.0 release, must it pass."""
    return [
        ("0.6.0: untouched", lambda w, f: None, True),
        ("0.6.0: C2 factory file missing",
         lambda w, f: drop_file(f, "usp-mini-0.6.0-c2-factory.bin"), False),
        ("0.6.0: Pro image missing",
         lambda w, f: drop_file(f, "usp-mini-0.6.0-pro-nopower.bin"), False),
        ("0.6.0: NM-TV list without one build",
         lambda w, f: edit_list(w, "latest-nmtv.json",
                                lambda d: d["files"].pop("nmtv")), False),
        ("0.6.0: Pro list missing",
         lambda w, f: (w / "latest-pro.json").unlink(), False),
        ("0.6.0: C2 list for another version",
         lambda w, f: edit_list(w, "latest-c2.json",
                                lambda d: d.__setitem__("version", "0.5.4")), False),
        ("0.6.0: C2 build put into latest.json",
         lambda w, f: edit_latest(w, lambda d: d["files"].update(
             json.loads((w / "latest-c2.json").read_text())["files"])), False),
        ("0.6.0: list too large for a panel",
         lambda w, f: (w / "latest.json").write_text(
             (w / "latest.json").read_text() + " " * 2048), False),
    ]


logger.remove()   # the cases run in this process need no log lines

# Made-up releases after 0.6.0. The boards not tested on hardware (C2,
# NM-TV-154, Pro) keep their 0.6.0 lists; only latest.json moves on.
HELD_VERSION = "0.6.1"
LATER_VERSION = "0.6.2"


def make_held_release(work):
    """Write made-up 0.6.0 and 0.6.1 releases; the new boards stay at 0.6.0.

    Returns:
        tuple: the folder of 0.6.0, which the held lists still name, and
        the pins of the held lists (as HELD_BOARDS, for these files).
    """
    older = make_new_release(work)
    pins = {board: ("0.6.0", sha256_of(work / f"latest-{board}.json"))
            for board in NEW_BOARDS}
    make_new_release(work, HELD_VERSION, lists={"latest.json"})
    return older, pins


def held_board_cases():
    """Name, what to break in the made-up 0.6.1 release, must it pass."""
    return [
        ("0.6.1: untested boards stay at 0.6.0", lambda w, f: None, True),
        ("0.6.1: C2 list offers the new release",
         lambda w, f: write_list(w / "latest-c2.json", HELD_VERSION,
                                 board_builds("c2")), False),
        ("0.6.1: Pro list offers a newer version",
         lambda w, f: edit_list(
             w, "latest-pro.json",
             lambda d: d.__setitem__("version", "0.6.2")), False),
        ("0.6.1: NM-TV list without a version",
         lambda w, f: edit_list(w, "latest-nmtv.json",
                                lambda d: d.pop("version")), False),
        ("0.6.1: file of a held list deleted",
         lambda w, f: drop_file(f, "usp-mini-0.6.0-c2-shelly.bin"), False),
        ("0.6.1: held list without one build",
         lambda w, f: edit_list(w, "latest-c2.json",
                                lambda d: d["files"].pop("c2")), False),
    ]


def held_passes(work, version, pins):
    """Check only the update lists of `version`; True when they pass."""
    try:
        check_lists(work, version, False, pins)
    except (ReleaseError, OSError, ValueError):
        return False
    return True


def later_release_cases():
    """Releasing 0.6.2: a held list moved on to 0.6.1 is refused too."""
    def advance(work):
        make_new_release(work, LATER_VERSION, lists={"latest.json"})
        write_list(work / "latest-c2.json", HELD_VERSION, board_builds("c2"))
    return [
        ("0.6.2: untested boards still at 0.6.0",
         lambda w: make_new_release(w, LATER_VERSION, lists={"latest.json"}),
         True),
        ("0.6.2: C2 list moved on to 0.6.1", advance, False),
    ]


def run_held_cases():
    """Run the cases of held lists in this process; return the failures."""
    failed = 0
    for name, breaker, want in held_board_cases():
        with tempfile.TemporaryDirectory() as temp:
            work = Path(temp)
            older, pins = make_held_release(work)
            breaker(work, older)
            got = held_passes(work, HELD_VERSION, pins)
        failed += report(name, got, want)
    for name, breaker, want in later_release_cases():
        with tempfile.TemporaryDirectory() as temp:
            work = Path(temp)
            _, pins = make_held_release(work)
            breaker(work)
            got = held_passes(work, LATER_VERSION, pins)
        failed += report(name, got, want)
    return failed


def held_lists_pass(root):
    """True when the held lists in `root` are the kept ones (HELD_BOARDS)."""
    try:
        check_held_lists(root)
    except (ReleaseError, OSError, ValueError):
        return False
    return True


def run_repository_cases():
    """The held lists in firmware/ are the kept ones: run on every PR.

    A copy with one changed list must be refused, so the check really
    looks at the committed files that panels read from the main branch.
    """
    failed = report("repository: held lists unchanged",
                    held_lists_pass(ROOT / "firmware"), True)
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        shutil.copytree(ROOT / "firmware" / "0.6.0", work / "0.6.0")
        for board in NEW_BOARDS:
            shutil.copy(ROOT / "firmware" / f"latest-{board}.json", work)
        edit_list(work, "latest-pro.json",
                  lambda d: d.__setitem__("version", "0.6.1"))
        failed += report("repository copy: changed Pro list",
                         held_lists_pass(work), False)
    return failed


def report(name, got, want):
    """Print one case; return 1 when it gave the wrong answer."""
    print(f"{name:40} {'PASS' if got == want else 'FAIL'}")
    return int(got != want)


def passes(work, *extra, version=None):
    """Run the check on `work`; True when it accepts the folder."""
    command = [sys.executable, str(ROOT / "tools" / "check_release_dir.py"),
               version or VERSION, "--root", str(work), *extra]
    return subprocess.run(command, capture_output=True).returncode == 0


def drop_file(folder, name):
    """Remove a file and its line in SHA256SUMS."""
    (folder / name).unlink()
    sums = folder / "SHA256SUMS"
    lines = [l for l in sums.read_text().splitlines() if not l.endswith("  " + name)]
    sums.write_text("\n".join(lines) + "\n")


def edit_latest(work, change):
    """Apply `change` to the parsed latest.json and write it back."""
    path = work / "latest.json"
    data = json.loads(path.read_text())
    change(data)
    path.write_text(json.dumps(data))


def cases():
    """Name, what to break, whether the check must still pass."""
    return [
        ("untouched copy", lambda w, f: None, True),
        ("SDC2 image missing", lambda w, f: drop_file(f, f"usp-mini-{VERSION}-sdc2.bin"), False),
        ("our loader missing", lambda w, f: drop_file(f, f"usp-mini-loader-{VERSION}.bin"), False),
        ("spare loader may be left out",
         lambda w, f: drop_file(f, "smalltv-mod-loader-v3.17.0.bin"), True),
        ("latest.json without one build",
         lambda w, f: edit_latest(w, lambda d: d["files"].pop("sdc2-nopower")), False),
        ("latest.json lists a loader",
         lambda w, f: edit_latest(w, lambda d: d["files"].__setitem__(
             "loader", dict(d["files"]["esp8266"]))), False),
        ("latest.json swaps two builds",
         lambda w, f: edit_latest(w, lambda d: d["files"].update(
             {"esp8266": d["files"]["esp8266-nopower"]})), False),
        ("latest.json for another version",
         lambda w, f: edit_latest(w, lambda d: d.__setitem__("version", "0.4.5")), False),
        ("file replaced by a link", lambda w, f: link_instead(f), False),
    ]


def link_instead(folder):
    """Replace a panel image by a link to a copy of itself."""
    image = folder / f"usp-mini-{VERSION}.bin"
    keep = folder.parent / "elsewhere.bin"
    shutil.move(image, keep)
    image.symlink_to(keep)


def rejected(version):
    """True when version_tuple refuses `version` with ValueError."""
    try:
        version_tuple(version)
    except ValueError:
        return True
    return False


def test_version_cases():
    """A test version ("0.6.1-dev1") compares by its release part (#54).

    tools/build_release_set.py stopped with ValueError on such a version
    after writing only part of the update lists. Only "-devN" is accepted
    as the test label (#68): any other text after the release part is
    refused.
    """
    checks = [
        ("test version as numbers", version_tuple("0.6.1-dev1"), (0, 6, 1)),
        ("plain version as numbers", version_tuple("0.6.0"), (0, 6, 0)),
        ("test version holds the boards",
         sorted(held_lists("0.6.1-dev2")) == sorted(held_lists("0.6.1")),
         True),
    ]
    for label in ("-rc1", "-dev", "-dev2-pr19", "-DEV2", "-dev2 ", "dev2"):
        checks.append((f"label {label!r} refused",
                       rejected("0.6.1" + label), True))
    failed = 0
    for name, got, want in checks:
        failed += got != want
        print(f"{name:40} {'PASS' if got == want else 'FAIL'}")
    return failed


def main():
    """Run every case; exit with 1 when one gives the wrong answer."""
    failed = 0
    for name, breaker, want in cases():
        with tempfile.TemporaryDirectory() as temp:
            work = Path(temp)
            breaker(work, make_copy(work))
            got = passes(work)
        failed += got != want
        print(f"{name:40} {'PASS' if got == want else 'FAIL'}")
    for name, breaker, want in new_board_cases():
        with tempfile.TemporaryDirectory() as temp:
            work = Path(temp)
            breaker(work, make_new_release(work))
            got = passes(work, version=NEW_VERSION)
        failed += got != want
        print(f"{name:40} {'PASS' if got == want else 'FAIL'}")
    failed += run_held_cases()
    failed += run_repository_cases()
    failed += test_version_cases()
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        make_copy(work)
        edit_latest(work, lambda d: d.__setitem__("version", "0.4.5"))
        ok = passes(work, "--historical")
    failed += not ok
    print(f"{'older release with --historical':40} {'PASS' if ok else 'FAIL'}")
    print(f"{failed} FAILED" if failed else "all passed")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
