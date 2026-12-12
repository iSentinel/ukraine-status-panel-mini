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
import json
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
# The release that firmware/latest.json offers; its folder is the one copied.
VERSION = json.loads((ROOT / "firmware" / "latest.json").read_text())["version"]


def make_copy(work):
    """Copy the release folder and latest.json into `work`; return the folder."""
    folder = work / VERSION
    shutil.copytree(ROOT / "firmware" / VERSION, folder)
    shutil.copy(ROOT / "firmware" / "latest.json", work / "latest.json")
    return folder


def passes(work, *extra):
    """Run the check on `work`; True when it accepts the folder."""
    command = [sys.executable, str(ROOT / "tools" / "check_release_dir.py"),
               VERSION, "--root", str(work), *extra]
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
