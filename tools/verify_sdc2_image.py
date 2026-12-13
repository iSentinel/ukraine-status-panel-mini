#!/usr/bin/env python3
"""Check a USP Mini firmware file for the SDC2 board (ESP32-C2) offline.

The file must be the plain update file (firmware.bin), the one that is
installed through the web page or through CAW Clock's "Install a file".
The merged firmware.factory.bin (boot loader + partition table + program)
is refused: it is for a serial cable only.

What is checked, without writing anything anywhere:

* the ESP32 image header: start byte 0xE9, chip type ESP32-C2 (12);
* every program segment lies inside the file;
* the one-byte segment checksum;
* the SHA-256 that the build tool appends to the image;
* the size fits one program slot of the SDC2 layout (1.5 MiB);
* optionally, the SHA-256 of the whole file (--sha256, for example the
  value from SHA256SUMS of a release).

Usage:
    python tools/verify_sdc2_image.py .pio/build/usp_mini_sdc2/firmware.bin
    python tools/verify_sdc2_image.py usp-mini-0.5.0-sdc2.bin --sha256 <hex>

Exit code 0 and a JSON report when the file is good, 1 with the reason
when it is not.
"""

import argparse
import hashlib
import json
import struct
from pathlib import Path

MAGIC = 0xE9  # first byte of every ESP32 image
CHIP_ESP32C2 = 12  # chip id of the ESP32-C2 in the image header
HEADER_SIZE = 24  # common header (8 bytes) + extended header (16 bytes)
SLOT_SIZE = 0x180000  # one program slot in partitions/usp_sdc2_4mb_ota.csv
MAX_SEGMENTS = 16  # the ESP-IDF boot loader takes at most 16
CHECKSUM_SEED = 0xEF  # start value of the segment checksum


def require(condition, reason):
    """Stop with `reason` when `condition` is false (fail closed)."""
    if not condition:
        raise ValueError(reason)


def read_header(data):
    """Read the image header and check the start byte and the chip type.

    Returns:
        tuple: (number of segments, entry address, hash appended flag).
    """
    require(len(data) >= HEADER_SIZE, "file too short for an image header")
    magic, count, _mode, _size_freq, entry = struct.unpack_from(
        "<BBBBI", data, 0
    )
    require(magic == MAGIC, "not an ESP32 image (first byte is not 0xE9)")
    require(1 <= count <= MAX_SEGMENTS, "unexpected number of segments")
    chip_id = struct.unpack_from("<H", data, 12)[0]
    require(
        chip_id == CHIP_ESP32C2,
        f"image is for chip id {chip_id}, not the ESP32-C2",
    )
    hash_appended = data[23]
    return count, entry, hash_appended


def check_segments(data, count):
    """Walk the segments, add up their checksum and find the image end.

    Returns:
        int: offset just after the checksum byte (before the SHA-256).
    """
    cursor, checksum = HEADER_SIZE, CHECKSUM_SEED
    for index in range(count):
        require(cursor + 8 <= len(data), f"segment {index}: header cut off")
        _address, length = struct.unpack_from("<II", data, cursor)
        cursor += 8
        require(
            0 < length <= len(data) - cursor,
            f"segment {index}: length out of range",
        )
        for byte in data[cursor : cursor + length]:
            checksum ^= byte
        cursor += length
    # The checksum byte sits at the last byte of the next 16-byte boundary.
    end = cursor | 15
    require(end < len(data), "checksum byte cut off")
    require(data[end] == checksum, "segment checksum mismatch")
    return end + 1


def verify(raw, expected_sha=None):
    """Check one SDC2 update file. Raises ValueError on the first problem.

    Returns:
        dict: a short report (size, segments, entry address, SHA-256).
    """
    require(
        len(raw) <= SLOT_SIZE,
        f"{len(raw)} bytes do not fit the {SLOT_SIZE}-byte slot",
    )
    digest = hashlib.sha256(raw).hexdigest()
    require(
        expected_sha is None or expected_sha.lower() == digest,
        "file SHA-256 mismatch",
    )
    count, entry, hash_appended = read_header(raw)
    end = check_segments(raw, count)
    if hash_appended:
        require(
            end + 32 == len(raw),
            "data after the image (a merged .factory.bin? use firmware.bin)",
        )
        inner = hashlib.sha256(raw[:end]).digest()
        require(inner == raw[end:], "appended image SHA-256 mismatch")
    else:
        require(
            end == len(raw),
            "data after the image (a merged .factory.bin? use firmware.bin)",
        )
    return {
        "status": "PASS",
        "chip": "esp32c2",
        "bytes": len(raw),
        "slot_bytes": SLOT_SIZE,
        "segments": count,
        "entry": hex(entry),
        "image_hash_checked": bool(hash_appended),
        "sha256": digest,
    }


def main():
    """Command line: check one file, print the report or the reason."""
    parser = argparse.ArgumentParser(
        description="Check a USP Mini SDC2 (ESP32-C2) update file offline."
    )
    parser.add_argument("image", type=Path, help="firmware file to check")
    parser.add_argument("--sha256", help="expected SHA-256 of the whole file")
    args = parser.parse_args()
    try:
        result = verify(args.image.read_bytes(), args.sha256)
    except (OSError, ValueError, struct.error) as exc:
        parser.exit(1, f"FAIL: {exc}\n")
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
