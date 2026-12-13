#!/usr/bin/env python3
"""Check a known ESP32 application against the requested board offline."""
import argparse
import hashlib
import json
import struct
from pathlib import Path

from verify_sdc2_image import check_segments, require

BOARDS = {
    "sdc2": (12, 0x180000),
    "c2": (12, 0x180000),
    "nmtv": (0, 0x180000),
    "pro": (0, 0x220000),
}
APP_DESC_MAGIC = 0xABCD5432
MIN_RESERVE = 8192


def verify(raw, board, expected_sha=None):
    """Require an app descriptor, correct chip, checksum, SHA and slot reserve."""
    require(board in BOARDS, "unknown board profile")
    chip, slot = BOARDS[board]
    require(256 <= len(raw) <= slot - MIN_RESERVE, "app size outside budget")
    require(raw[0] == 0xE9 and 1 <= raw[1] <= 16, "invalid image header")
    require(struct.unpack_from("<H", raw, 12)[0] == chip, "wrong chip")
    require(raw[23] == 1, "app must carry an appended image SHA-256")
    require(struct.unpack_from("<I", raw, 28)[0] >= 256, "short app descriptor segment")
    require(struct.unpack_from("<I", raw, 32)[0] == APP_DESC_MAGIC, "not an ESP-IDF app")
    end = check_segments(raw, raw[1])
    require(end + 32 == len(raw), "trailing bytes or missing SHA; factory image refused")
    require(hashlib.sha256(raw[:end]).digest() == raw[end:], "inner SHA mismatch")
    digest = hashlib.sha256(raw).hexdigest()
    require(expected_sha is None or expected_sha.lower() == digest, "file SHA mismatch")
    return {"status": "PASS", "requested_board": board, "chip_id": chip,
            "bytes": len(raw), "slot_bytes": slot, "free_bytes": slot - len(raw),
            "sha256": digest, "board_identity_verified": False,
            "install_authorized": False}


def main():
    """Check an image without writing Flash."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--board", choices=BOARDS, required=True)
    parser.add_argument("--sha256")
    parser.add_argument("--structure-only", action="store_true",
                        help="diagnostics only, never verifies target board")
    parser.add_argument("image", type=Path)
    args = parser.parse_args()
    try:
        raw = args.image.read_bytes()
        report = verify(raw, args.board, args.sha256)
        if args.structure_only:
            report["status"] = "STRUCTURE_ONLY"
        else:
            from check_app import identify, match
            app = identify(raw)
            match(app, args.board)
            report.update(image_board_matched=True, variant=app.variant,
                          version=app.version, layout=app.layout)
    except (OSError, ValueError, struct.error) as exc:
        parser.exit(1, f"FAIL: {exc}\n")
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
