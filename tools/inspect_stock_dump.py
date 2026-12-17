#!/usr/bin/env python3
"""Check two backup copies of a factory ESP32 flash, without the device.

This is the offline part of the hardware intake for a new board, for
example the SmallTV Pro GM32-N16 (see
docs/proposals/HARDWARE_PRO_N16_QUALIFICATION.md, step HW-PRO-N16-02).
The two copies are made on the device with esptool:

    python -m esptool --port COM3 flash-id
    python -m esptool --port COM3 read-flash 0 ALL stock-a.bin
    python -m esptool --port COM3 read-flash 0 ALL stock-b.bin

The script then checks, on the computer only:

  * both copies have the same length and the same SHA-256 checksum;
  * the length is a normal flash size (1, 2, 4, 8, 16 or 32 MiB) and, when
    --flash-size is given, equals the size that esptool flash-id reported;
  * the two names are not the same file (two names for one file are not
    two independent reads);
  * the boot loader header at 0x1000 (chip type, the flash size written in
    the header). A header size smaller than the copy only means the factory
    firmware does not use the whole chip; a larger one means the read may
    be incomplete. Neither proves that the board can be restored or
    flashed;
  * the partition table at 0x8000 (its MD5 check sum when present, and that
    every partition has a size, is aligned, lies inside the copy and does
    not overlap another one).

Scope: only the classic ESP32 (ESP32-D0WD and similar), whose boot loader
starts at 0x1000 and whose partition table starts at 0x8000. Any other chip,
or an unknown flash size in the header, is reported as not supported.

It prints a short report and can save it as JSON (--json). The JSON file
must not exist yet: the script never overwrites a file, so it cannot destroy
a backup copy by mistake. The report holds
only checksums, sizes and partition names, never the content of the copy:
a factory copy may hold Wi-Fi passwords, so keep the .bin files private.

The script never talks to the device and never writes to flash.

Examples:
    python3 tools/inspect_stock_dump.py stock-a.bin stock-b.bin
    python3 tools/inspect_stock_dump.py stock-a.bin stock-b.bin \\
        --flash-size 16MB --json intake-report.json
    python3 tools/inspect_stock_dump.py --help

Exit code: 0 when every check passed, 1 when a check failed, 2 when a file
cannot be read or the report cannot be saved.

Needs: Python 3.8+, loguru (pip install loguru).
"""

import argparse
import hashlib
import json
import os
import struct
import sys
from pathlib import Path

from loguru import logger

MIB = 1024 * 1024
BOOT_OFFSET = 0x1000        # where the ESP32 boot loader starts
TABLE_OFFSET = 0x8000       # where the partition table starts
TABLE_SIZE = 0xC00          # the most bytes a partition table may use
ENTRY_SIZE = 32             # one partition entry
ENTRY_MAGIC = 0x50AA        # first two bytes of every partition entry
DATA_ALIGN = 0x1000         # data partitions start on a 4 KB boundary
APP_ALIGN = 0x10000         # program partitions start on a 64 KB boundary
CLASSIC_ESP32 = 0           # chip number of the classic ESP32
MAX_COPY_SIZE = 32 * MIB    # largest flash copy the script will read
MD5_MAGIC = 0xEBEB          # first two bytes of the MD5 check line
IMAGE_MAGIC = 0xE9          # first byte of every ESP32 program image

# The high half of byte 3 in the boot loader header: the flash size the
# boot loader was built for (it may be smaller than the real chip).
HEADER_FLASH_SIZES = {0: 1, 1: 2, 2: 4, 3: 8, 4: 16, 5: 32, 6: 64, 7: 128}

# Partition types and the names of their common sub types.
TYPE_NAMES = {0: "app", 1: "data"}
APP_SUBTYPES = {0: "factory", 16: "ota_0", 17: "ota_1", 18: "ota_2"}
DATA_SUBTYPES = {0: "ota", 1: "phy", 2: "nvs", 3: "coredump",
                 4: "nvs_keys", 5: "efuse", 129: "fat", 130: "spiffs",
                 131: "littlefs"}


class CheckFailed(Exception):
    """A check found a problem; the message says which one."""


def require(ok, message):
    """Stop with a clear message when a check does not hold."""
    if not ok:
        raise CheckFailed(message)


def parse_size(text):
    """Turn a size such as "16MB" or "4" (MiB) into a number of bytes."""
    digits = text.upper().replace("MIB", "").replace("MB", "").strip()
    if not digits.isdigit():
        raise argparse.ArgumentTypeError(f"not a flash size: {text}")
    return int(digits) * MIB


def compare_copies(first, second, flash_size):
    """Check that both copies are equal and have a sensible length.

    flash_size is the size reported by esptool flash-id, in bytes, or None
    when it is not known. Returns the part of the report about the copies.
    """
    require(len(first) == len(second),
            f"the copies differ in length: {len(first)} and {len(second)}")
    digest = hashlib.sha256(first).hexdigest()
    require(digest == hashlib.sha256(second).hexdigest(),
            "the copies have different SHA-256: read the flash again")
    size_mib = len(first) / MIB
    require(len(first) % MIB == 0 and size_mib in (1, 2, 4, 8, 16, 32),
            f"unusual copy length {len(first)} bytes: was the read complete?")
    if flash_size is not None:
        require(len(first) == flash_size,
                f"copy is {size_mib:g} MiB, flash-id said "
                f"{flash_size // MIB} MiB")
    require(len(set(first)) > 1, "the copy holds only one byte value")
    return {"bytes": len(first), "mib": int(size_mib), "sha256": digest}


def read_boot_header(dump):
    """Read the chip type and the flash size from the boot loader header."""
    header = dump[BOOT_OFFSET:BOOT_OFFSET + 24]
    require(len(header) == 24 and header[0] == IMAGE_MAGIC,
            "no boot loader at 0x1000 (first byte is not 0xE9)")
    chip = struct.unpack_from("<H", header, 12)[0]
    # Other chips keep the boot loader and the table elsewhere.
    require(chip == CLASSIC_ESP32,
            f"chip number {chip} is not a classic ESP32: not supported")
    header_mib = HEADER_FLASH_SIZES.get(header[3] >> 4)
    require(header_mib is not None,
            "unknown flash size in the boot loader header: not supported")
    return {"chip_id": chip, "chip": "ESP32", "header_flash_mib": header_mib}


def subtype_name(kind, subtype):
    """Give a readable name for a partition sub type, or its number."""
    names = APP_SUBTYPES if kind == 0 else DATA_SUBTYPES
    return names.get(subtype, str(subtype))


def parse_entry(raw):
    """Turn one 32-byte partition entry into a dictionary."""
    _, kind, subtype, offset, size, label, flags = struct.unpack(
        "<HBBII16sI", raw)
    return {
        "name": label.split(b"\0")[0].decode("ascii", "replace"),
        "type": TYPE_NAMES.get(kind, str(kind)),
        "subtype": subtype_name(kind, subtype),
        "offset": offset,
        "size": size,
        "encrypted": bool(flags & 1),
    }


def read_partitions(dump):
    """Read the partition table at 0x8000 and check its MD5 line.

    Returns the list of partitions and True when the table had an MD5 line
    (older tables end without one; then nothing proves the table is whole).
    """
    table = dump[TABLE_OFFSET:TABLE_OFFSET + TABLE_SIZE]
    entries = []
    has_md5 = False
    for start in range(0, len(table), ENTRY_SIZE):
        raw = table[start:start + ENTRY_SIZE]
        magic = struct.unpack_from("<H", raw)[0]
        if magic == ENTRY_MAGIC:
            entries.append(parse_entry(raw))
            continue
        if magic == MD5_MAGIC:
            body = table[:start]
            require(raw[16:] == hashlib.md5(body).digest(),
                    "partition table MD5 does not match")
            has_md5 = True
            break
        # 0xFFFF marks the end of a table without an MD5 line.
        require(magic == 0xFFFF, f"broken partition entry at +{start:#x}")
        break
    require(entries, "no partition table at 0x8000")
    return entries, has_md5


def check_partition_bounds(entries, dump_size):
    """Check that partitions have a size, are aligned, fit in the copy
    and do not overlap."""
    ordered = sorted(entries, key=lambda item: item["offset"])
    end = TABLE_OFFSET + TABLE_SIZE
    for entry in ordered:
        align = APP_ALIGN if entry["type"] == "app" else DATA_ALIGN
        require(entry["size"] > 0, f"partition {entry['name']} is empty")
        require(entry["offset"] % align == 0,
                f"partition {entry['name']} at {entry['offset']:#x} is not "
                f"aligned to {align:#x}")
        require(entry["offset"] >= end,
                f"partition {entry['name']} overlaps the one before it")
        end = entry["offset"] + entry["size"]
        require(end <= dump_size,
                f"partition {entry['name']} ends past the copy "
                f"({end:#x} > {dump_size:#x})")


def inspect(first, second, flash_size=None):
    """Run every check on two copies and return the report.

    Raises CheckFailed with a readable message on the first problem.
    """
    report = {"copy": compare_copies(first, second, flash_size)}
    report["boot_loader"] = read_boot_header(first)
    partitions, has_md5 = read_partitions(first)
    check_partition_bounds(partitions, len(first))
    report["partitions"] = partitions
    report["partition_md5"] = has_md5
    report["apps"] = sum(1 for p in partitions if p["type"] == "app")
    report["encrypted_partitions"] = any(p["encrypted"] for p in partitions)
    report["status"] = "PASS"
    return report


def log_report(report):
    """Print the report in a form that is easy to read."""
    copy = report["copy"]
    boot = report["boot_loader"]
    logger.info("copy: {} MiB, SHA-256 {}", copy["mib"], copy["sha256"])
    logger.info("chip: {} (id {}), boot loader built for {} MiB",
                boot["chip"], boot["chip_id"], boot["header_flash_mib"])
    if boot["header_flash_mib"] < copy["mib"]:
        logger.warning("the boot loader was built for less flash than the "
                       "copy holds: the factory firmware does not use the "
                       "whole chip")
    elif boot["header_flash_mib"] > copy["mib"]:
        logger.warning("the boot loader was built for MORE flash than the "
                       "copy holds: the read may be incomplete or the chip "
                       "smaller than the firmware expects")
    for part in report["partitions"]:
        logger.info("  {:<16} {:<5} {:<9} at {:#09x}, {:>8} bytes",
                    part["name"], part["type"], part["subtype"],
                    part["offset"], part["size"])
    if not report["partition_md5"]:
        logger.warning("the partition table has no MD5 line: "
                       "its integrity is not proven")
    if report["encrypted_partitions"]:
        logger.warning("some partitions are encrypted: stop, do not flash")


def read_file(path):
    """Read a whole copy; exit with code 2 when it cannot be read.

    A file larger than MAX_COPY_SIZE is refused before reading, so a wrong
    file name cannot fill the memory of the computer.
    """
    try:
        size = Path(path).stat().st_size
        if size > MAX_COPY_SIZE:
            logger.error("{} is {} bytes, more than any flash copy ({}): "
                         "wrong file?", path, size, MAX_COPY_SIZE)
            sys.exit(2)
        return Path(path).read_bytes()
    except OSError as error:
        logger.error("cannot read {}: {}", path, error)
        sys.exit(2)


def check_not_same_file(first, second):
    """Refuse two names for one file: that is not two separate reads."""
    try:
        same = os.path.samefile(first, second)
    except OSError as error:
        logger.error("cannot compare the files: {}", error)
        sys.exit(2)
    if same:
        logger.error("both names point to the same file: "
                     "give two separate copies")
        sys.exit(1)


def save_report(report, path):
    """Save the report to a new file; never overwrite an existing one.

    Mode "x" fails when the path exists, also through a link, so a backup
    copy given by mistake as --json stays untouched.
    """
    try:
        with open(path, "x", encoding="utf-8") as out:
            out.write(json.dumps(report, indent=2) + "\n")
    except OSError as error:
        logger.error("report not saved, {} must be a new file: {}",
                     path, error)
        sys.exit(2)
    logger.info("report saved to {}", path)


def main():
    """Read the arguments, run the checks and print the report."""
    parser = argparse.ArgumentParser(
        description=__doc__.split("\n")[0],
        epilog="See the top of this file for the full description.")
    parser.add_argument("first", help="first copy (esptool read-flash)")
    parser.add_argument("second", help="second copy of the same flash")
    parser.add_argument("--flash-size", type=parse_size,
                        help="size reported by esptool flash-id, e.g. 16MB")
    parser.add_argument("--json", type=Path,
                        help="save the report to this new file")
    args = parser.parse_args()
    check_not_same_file(args.first, args.second)
    first, second = read_file(args.first), read_file(args.second)
    try:
        report = inspect(first, second, args.flash_size)
    except CheckFailed as error:
        logger.error("check failed: {}", error)
        sys.exit(1)
    log_report(report)
    if args.json:
        save_report(report, args.json)
    logger.success("all checks passed; this does not allow flashing yet")


if __name__ == "__main__":
    main()
