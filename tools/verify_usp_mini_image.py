#!/usr/bin/env python3
"""Validate Arduino ESP8266 combined eboot/application BIN without writing
flash."""

import argparse
import hashlib
import json
import struct
from pathlib import Path

SECTOR = 4096
APP_OFFSET = SECTOR
CRC_OFFSET = APP_OFFSET + 16
FLASH_LIMIT = 1044464


def crc_table():
    """Build the non-reflected CRC-32 table used by Arduino eboot."""
    table = []
    for byte in range(256):
        value = byte << 24
        for _ in range(8):
            high = value & 0x80000000
            value = (value << 1) & 0xFFFFFFFF
            if high:
                value ^= 0x04C11DB7
        table.append(value)
    return table


def eboot_crc(data):
    """CRC starts at all ones and has no final XOR."""
    table = crc_table()
    value = 0xFFFFFFFF
    for byte in data:
        value = ((value << 8) & 0xFFFFFFFF) ^ table[(value >> 24) ^ byte]
    return value


def require(condition, reason):
    """Fail closed on any malformed or unexpected image."""
    if not condition:
        raise ValueError(reason)


def image_segments(data, offset, limit, expected_count):
    """Check the ESP8266 header, segment bounds, and normalized XOR."""
    require(offset + 8 <= limit, "truncated header")
    magic, count, mode, size_freq, entry = struct.unpack_from(
        "<BBBBI", data, offset
    )
    require(
        magic == 0xE9 and count == expected_count, "unexpected image header"
    )
    require(mode == 2 and size_freq == 0x40, "expected DIO/4MB/40MHz")
    require(0x40100000 <= entry < 0x40110000, "unexpected entry point")
    cursor, checksum = offset + 8, 0xEF
    for _ in range(count):
        require(cursor + 8 <= limit, "truncated segment header")
        address, length = struct.unpack_from("<II", data, cursor)
        cursor += 8
        require(
            length > 0 and length <= limit - cursor, "invalid segment length"
        )
        require(0x3FFE0000 <= address < 0x40300000, "unexpected load address")
        for byte in memoryview(data)[cursor : cursor + length]:
            checksum ^= byte
        cursor += length
    end = cursor | 15
    require(end < limit, "truncated checksum")
    require(checksum == data[end], "segment XOR mismatch")
    return {
        "offset": offset,
        "segments": count,
        "entry": hex(entry),
        "checksum": hex(checksum),
        "end": end + 1,
    }


def verify(raw, expected_sha=None):
    """Check both images and the Arduino CRC inserted after segment XOR."""
    require(
        APP_OFFSET + 24 <= len(raw) <= FLASH_LIMIT, "image size out of range"
    )
    digest = hashlib.sha256(raw).hexdigest()
    require(expected_sha is None or expected_sha == digest, "SHA256 mismatch")
    size, expected_crc = struct.unpack_from("<II", raw, CRC_OFFSET)
    require(size == len(raw), "embedded size mismatch")
    normalized = bytearray(raw)
    normalized[CRC_OFFSET : CRC_OFFSET + 8] = bytes(8)
    require(eboot_crc(normalized) == expected_crc, "eboot CRC mismatch")
    boot = image_segments(normalized, 0, APP_OFFSET, 2)
    app = image_segments(normalized, APP_OFFSET, len(raw), 5)
    require(app["end"] == len(raw), "unexpected trailing application data")
    return {
        "status": "PASS",
        "sha256": digest,
        "bytes": len(raw),
        "flash_bytes": 4194304,
        "flash_mode": "DIO",
        "flash_mhz": 40,
        "crc": f"{expected_crc:08x}",
        "boot": boot,
        "application": app,
    }


def main():
    """Command-line verifier with nonzero exit on failure."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("--sha256")
    args = parser.parse_args()
    try:
        result = verify(args.image.read_bytes(), args.sha256)
    except (OSError, ValueError, struct.error) as exc:
        parser.exit(1, f"FAIL: {exc}\n")
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
