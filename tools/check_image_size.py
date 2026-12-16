#!/usr/bin/env python3
"""Check that a built firmware file leaves enough room in its flash slot.

The panel keeps its program in a slot of fixed size: 1,044,464 bytes on
the ESP8266, 1,572,864 bytes on SDC2, C2 and NM-TV-154, 2,228,224 bytes on
the Pro. A program must leave at least 8 KB of the slot free (the same
rule as tools/verify_esp32_app.py uses for release files), and with less
than 32 KB free the next feature may no longer fit, so a warning is given
early.

--min-free sets another limit than 8 KB: a whole number from 1 to 32768.
The CI uses 4 KB for the two experimental touch builds
(usp_mini_pro_noshelly_touch and usp_mini_nmtv_noshelly_touch): they are
built only to check that the code compiles and are never published, so
they need no room for a later update.

The size of the slot is taken from the build output of PlatformIO, the
last line that looks like
    Flash: [==========]  98.7% (used 1553056 bytes from 1572864 bytes)
so the script needs no list of boards. The size of the program is the
size of the built firmware.bin.

Examples:
    pio run -e usp_mini_nmtv | tee build.log
    python3 tools/check_image_size.py --log build.log \\
        --image .pio/build/usp_mini_nmtv/firmware.bin
    python3 tools/check_image_size.py --log build.log \\
        --image .pio/build/usp_mini_nmtv_noshelly_touch/firmware.bin --min-free 4096
    python3 tools/check_image_size.py --help

Exit code: 0 when the file fits (also with a warning), 1 when less than
8 KB (or --min-free) of the slot stays free, 2 when the log or the file
cannot be read.

Needs: Python 3.8+, loguru (pip install loguru).
"""

import argparse
import re
import sys
from pathlib import Path

from loguru import logger

MIN_FREE_BYTES = 8 * 1024    # less than this: the build fails
WARN_FREE_BYTES = 32 * 1024  # less than this: a warning
FLASH_LINE = re.compile(r"^Flash:.*used \d+ bytes from (\d+) bytes", re.MULTILINE)


def slot_size(log_text):
    """The size of the program slot from a PlatformIO build log, or None.

    ESP32 builds print a line for the boot loader first, so the last
    matching line is the one of the program.
    """
    sizes = FLASH_LINE.findall(log_text)
    return int(sizes[-1]) if sizes else None


def verdict(image_bytes, slot_bytes, min_free=MIN_FREE_BYTES):
    """"fail", "warn" or "ok" for a program of `image_bytes` in its slot.

    The program fails when less than `min_free` bytes of the slot stay free.
    """
    free = slot_bytes - image_bytes
    if free < min_free:
        return "fail"
    return "warn" if free < WARN_FREE_BYTES else "ok"


def reserve_bytes(raw):
    """The --min-free value: a whole number from 1 to WARN_FREE_BYTES.

    Anything else (a negative number, 0, more than the warning limit, not
    a number) stops the script with a usage error.
    """
    try:
        value = int(raw)
    except ValueError:
        value = 0
    if not 1 <= value <= WARN_FREE_BYTES:
        raise argparse.ArgumentTypeError(
            f"must be a whole number from 1 to {WARN_FREE_BYTES}, not {raw!r}")
    return value


def parse_args():
    """Read the command line."""
    parser = argparse.ArgumentParser(
        description=__doc__.split("\n")[0],
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="The limits: fail below {} bytes free, warn below {} bytes free.".format(
            MIN_FREE_BYTES, WARN_FREE_BYTES))
    parser.add_argument("--log", required=True, help="build output of 'pio run'")
    parser.add_argument("--image", required=True, help="the built firmware.bin")
    parser.add_argument(
        "--min-free", type=reserve_bytes, default=MIN_FREE_BYTES,
        help="bytes that must stay free (default: %(default)s)")
    return parser.parse_args()


def main():
    """Compare the file with its slot; returns the exit code."""
    args = parse_args()
    try:
        slot = slot_size(Path(args.log).read_text(encoding="utf-8", errors="replace"))
        size = Path(args.image).stat().st_size
    except OSError as error:
        logger.error("cannot read: {}", error)
        return 2
    if slot is None:
        logger.error("{}: no 'Flash: ... from N bytes' line in the build output", args.log)
        return 2
    free = slot - size
    line = f"{args.image}: {size} of {slot} bytes, {free} bytes free"
    result = verdict(size, slot, args.min_free)
    if result == "fail":
        # The "::error" and "::warning" lines are shown by GitHub on the run page
        print(f"::error title=Firmware size::{line}, {args.min_free} needed")
        logger.error("{}, at least {} must stay free", line, args.min_free)
        return 1
    if result == "warn":
        print(f"::warning title=Firmware size::{line}, less than {WARN_FREE_BYTES}")
        logger.warning("{}: little room is left for new features", line)
    else:
        logger.success(line)
    return 0


if __name__ == "__main__":
    sys.exit(main())
