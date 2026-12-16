#!/usr/bin/env python3
"""Record that a release file was tested on a real panel.

Run this after the test, with the very file that was put on the panel
(over the web page, by OTA or over a cable). The script:

* computes the SHA-256 of that file;
* looks for a file with the same SHA-256 in
  firmware/<version>/SHA256SUMS, so a rebuilt file that only has the same
  name is refused: its bytes differ from the tested ones;
* adds a record to firmware/<version>/TESTED.json: the file name, its
  build (taken from the name, such as "sdc2-nopower"), its SHA-256, the
  panel, the date, the result (PASS or FAIL) and an optional note.

Only panel images can be recorded, not a loader or a factory file. A FAIL
record stops the release of these bytes. Each board of REQUIRED_BOARDS in
tools/check_release_dir.py (today the ESP8266 SmallTV Ultra and the SDC2)
needs a PASS record of one of its builds. Only the SDC2 may instead have
a stated reason (EXCEPTION_BOARDS), written by hand into TESTED.json:

    "not_tested": [{"board": "sdc2", "reason": "the test panel is offline"}]

From 0.6.1 on the release job (tools/check_release_dir.py) refuses a
release without this record, or with a record whose SHA-256 is not the
one of the released file. After the release, the job downloads the
published files and compares them with SHA256SUMS
(tools/check_published_release.py), so the published bytes are the tested
bytes. See docs/BUILD.md, "Publishing a release".

Usage:
    python3 tools/record_tested.py 0.6.1 dist/usp-mini-0.6.1-shelly.bin \\
        --panel "SmallTV Ultra (ESP8266, Shelly)" --result PASS \\
        --note "31 minutes each on normal, slow and bad network"
    python3 tools/record_tested.py --help

Needs: Python 3.8+ and loguru (pip install loguru).
"""

import argparse
import json
import sys
from datetime import date
from pathlib import Path

from loguru import logger

sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_release_dir import (  # noqa: E402
    TEST_RESULTS,
    TESTED_FILE,
    ReleaseError,
    check_tested_entry,
    plain_version,
    read_sums,
    read_tested,
    sha256_of,
    tested_build,
)


def parse_args():
    """Read the command line options.

    Returns:
        argparse.Namespace: the options chosen by the user.
    """
    parser = argparse.ArgumentParser(
        description="Record that a release file was tested on a panel."
    )
    parser.add_argument("version", help="release version, for example 0.6.1")
    parser.add_argument(
        "file", type=Path, help="the file that was put on the panel"
    )
    parser.add_argument(
        "--panel",
        required=True,
        help='the tested panel, for example "SmallTV Ultra (ESP8266)"',
    )
    parser.add_argument(
        "--date",
        default=date.today().isoformat(),
        help="day of the test, such as 2026-12-17 (default: today)",
    )
    parser.add_argument(
        "--result", required=True, choices=TEST_RESULTS,
        help="PASS when the panel worked as it should, FAIL otherwise",
    )
    parser.add_argument("--note", help="short result of the test (optional)")
    parser.add_argument(
        "--root", type=Path, default=Path("firmware"),
        help="folder with the version folders (default: firmware)",
    )
    return parser.parse_args()


def released_name(sums, digest):
    """Return the name of the file in SHA256SUMS with SHA-256 `digest`.

    Args:
        sums: file name -> SHA-256, as read from SHA256SUMS.
        digest: the SHA-256 of the tested file.

    Raises:
        ReleaseError: no file of the release has these bytes.
    """
    for name, known in sums.items():
        if known == digest:
            return name
    raise ReleaseError(
        "the tested file is not one of the release files: its SHA-256 is "
        "not in SHA256SUMS (was the release rebuilt after the test?)"
    )


def make_record(args, sums, version):
    """Build the test record for the tested file, checked like the release.

    Returns:
        dict: the new record for TESTED.json.
    """
    digest = sha256_of(args.file)
    name = released_name(sums, digest)
    entry = {
        "file": name,
        "build": tested_build(name, version),
        "sha256": digest,
        "panel": args.panel,
        "date": args.date,
        "result": args.result,
    }
    if args.note:
        entry["note"] = args.note
    # The same check as the release job, so a bad value stops here already
    check_tested_entry(entry, 1, version)
    return entry


def add_record(path, entry, version):
    """Add `entry` to TESTED.json at `path`; create the file if needed.

    The boards listed in "not_tested" stay as they are.
    """
    tested, not_tested = [], []
    if path.is_file():
        tested, not_tested = read_tested(path, version)
    tested.append(entry)
    data = {"tested": tested}
    if not_tested:
        data["not_tested"] = not_tested
    text = json.dumps(data, indent=2, ensure_ascii=False)
    path.write_text(text + "\n", encoding="utf-8")


def main():
    """Record one test; exit with 1 when the file is not a release file."""
    args = parse_args()
    version = plain_version(args.version)
    folder = args.root / version
    try:
        sums = read_sums(folder / "SHA256SUMS")
        entry = make_record(args, sums, version)
        add_record(folder / TESTED_FILE, entry, version)
    except (ReleaseError, OSError, ValueError) as problem:
        logger.error("{}", problem)
        sys.exit(1)
    logger.success(
        "recorded in {}: {} on {} ({}): {}", folder / TESTED_FILE,
        entry["file"], entry["panel"], entry["date"], entry["result"],
    )


if __name__ == "__main__":
    main()
