#!/usr/bin/env python3
"""Check that no 16-bit value is read straight from flash memory.

On ESP8266 only whole 32-bit words can be read from flash memory. The
Arduino core's pgm_read_word() does that safely, but Arduino_GFX.h
(the screen library) replaces it on ESP8266 with a plain 16-bit read, and
such a read stops the panel with exception 3 (LoadStoreError). That
happened on main after PR 85: every ESP8266 build restarted into safe
mode about 20 seconds after start, as soon as the clock screen drew its
weather picture with pgm_read_word().

So the firmware sources must not use pgm_read_word() at all: a 16-bit
value kept in flash memory is copied out with memcpy_P() (see
clockIconRow() in src/MiniClockWeather.h). This test reads every source
file in src/ and fails when pgm_read_word is used in code (comments may
name it).

Run: python3 tests/test_flash_reads.py (no device, no network).
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BANNED = re.compile(r"\bpgm_read_word(_near|_far)?\b")


def code_part(line):
    """Return the line without its "//" comment."""
    return line.split("//", 1)[0]


def banned_reads(path):
    """Return "file:line" for every pgm_read_word in the code of `path`."""
    found = []
    lines = path.read_text(errors="replace").splitlines()
    for number, line in enumerate(lines, 1):
        if BANNED.search(code_part(line)):
            found.append(f"{path.relative_to(ROOT)}:{number}")
    return found


def main():
    """Check every C++ file in src/; print each problem; exit 1 on any."""
    files = sorted(p for p in (ROOT / "src").rglob("*")
                   if p.suffix in (".cpp", ".h", ".c", ".ino"))
    found = [place for path in files for place in banned_reads(path)]
    for place in found:
        print(f"FAILED: {place}: pgm_read_word reads 16 bits straight from "
              "flash memory on ESP8266; use memcpy_P")
    print(f"{len(files)} files checked")
    print("FAILED" if found else "all passed")
    return 1 if found or not files else 0


if __name__ == "__main__":
    sys.exit(main())
