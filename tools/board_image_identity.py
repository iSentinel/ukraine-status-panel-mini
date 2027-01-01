#!/usr/bin/env python3
"""Parse V1 custom app identity at a fixed offset in a validated ESP32 app."""

import struct

MAGIC = b"USPMETA1"
OFFSET = 32 + 256
SIZE = 64
LAYOUTS = {
    "sdc2": (0x400000, 0x180000),
    "c2": (0x400000, 0x180000),
    "nmtv": (0x400000, 0x180000),
    "pro": (0x800000, 0x220000),
}


def require(ok, message):
    """Raise a validation error."""
    if not ok:
        raise ValueError(message)


def text_field(raw):
    """Accept only canonical null-terminated, zero-padded ASCII fields."""
    head, sep, tail = raw.partition(b"\0")
    require(
        bool(head and sep) and not any(tail), "invalid identity text padding"
    )
    try:
        return head.decode("ascii")
    except UnicodeDecodeError as exc:
        raise ValueError("non-ASCII identity field") from exc


def parse_identity(
    raw, expected_board, expected_variant=None, allow_experimental=False
):
    """Verify board, role and layout; call only after image integrity checks.
    """
    require(expected_board in LAYOUTS, "unknown expected board")
    require(len(raw) >= OFFSET + SIZE, "identity truncated")
    segment_size = struct.unpack_from("<I", raw, 28)[0]
    require(segment_size >= 256 + SIZE, "identity outside first segment")
    fields = struct.unpack_from("<8sBBHII12s24s8s", raw, OFFSET)
    magic, schema, role, reserved, flash, slot, board, variant, tail = fields
    require(
        magic == MAGIC and schema == 1 and role == 1,
        "identity magic/schema/role",
    )
    require(reserved == 0 and not any(tail), "identity reserved bytes")
    board, variant = text_field(board), text_field(variant)
    require(board == expected_board, "wrong physical board profile")
    require((flash, slot) == LAYOUTS[board], "wrong board flash layout")
    standard = variant in (board, board + "-noshelly", board + "-nopower")
    # A set of features somebody chose (build_custom.py): only when asked for
    own = variant == expected_variant == board + "-custom"
    experimental = (
        board in ("pro", "nmtv") and variant == board + "-noshelly-touch"
    ) or (board == "nmtv" and variant == "nmtv-nopower-touch")
    require(
        standard
        or own
        or (
            allow_experimental and experimental and expected_variant == variant
        ),
        "unknown or experimental board variant",
    )
    require(
        expected_variant is None or variant == expected_variant,
        "wrong variant",
    )
    return {
        "schema": schema,
        "role": "ota-app",
        "board": board,
        "variant": variant,
        "flash_bytes": flash,
        "slot_bytes": slot,
    }
