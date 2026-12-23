"""Rank GCC stack frames from a clean PlatformIO src build directory.

These are per-function estimates, including code the linker may discard.
They cannot bound a call chain, library stack use or the on-device low mark.
"""

import argparse
import json
import sys
from pathlib import Path

REQUIRED = {"MiniClient", "MiniMode", "WebPortal"}
KINDS = {"static", "dynamic,bounded", "dynamic"}


def read_unit(path):
    """Read GCC location, function, bytes and qualifier without splitting C++ names."""
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        if not line.strip():
            continue
        try:
            symbol, count, kind = line.rsplit("\t", 2)
            if not symbol or not count.isdecimal() or kind not in KINDS:
                raise ValueError
        except ValueError as error:
            raise ValueError(f"Invalid stack record in {path}:{number}") from error
        yield dict(symbol=symbol, bytes=int(count), kind=kind)


def collect(folder):
    """Keep all translation units and require evidence for the main hot paths."""
    frames = []
    missing = REQUIRED.copy()
    for path in sorted(folder.rglob("*.su")):
        unit = path.relative_to(folder).as_posix()
        for frame in read_unit(path):
            frames.append(dict(unit=unit, **frame))
            missing.discard(path.stem.removesuffix(".cpp"))
    if missing:
        raise ValueError("Missing stack records for " + ", ".join(sorted(missing)))
    return sorted(frames, key=lambda row: (-row["bytes"], row["unit"], row["symbol"]))


def summary(frames):
    """Show unknown upper bounds separately from the largest bounded frames."""
    unknown = [row for row in frames if row["kind"] == "dynamic"]
    bounded = [row for row in frames if row["kind"] != "dynamic"]
    print(f"Stack frames: {len(frames)} records, {len(unknown)} without an upper bound")
    print("Individual frames only. Check contstk on the device for release qualification.")
    for row in unknown[:10] + bounded[:15]:
        print(f'{row["bytes"]:6} B {row["kind"]:15} {row["unit"]} {row["symbol"]}')


def main():
    """Save complete machine-readable evidence and print a short CI summary."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--src", required=True, type=Path, help="build src directory")
    parser.add_argument("--variant", required=True)
    parser.add_argument("--commit", required=True, help="tested commit")
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    try:
        frames = collect(args.src)
        report = dict(schema=1, variant=args.variant, commit=args.commit, frames=frames)
        args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    except (ValueError, OSError) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        return 1
    summary(frames)
    return 0


if __name__ == "__main__":
    sys.exit(main())
