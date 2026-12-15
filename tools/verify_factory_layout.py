#!/usr/bin/env python3
"""Check the pinned ESP32 factory layout, not a physical flash operation."""

import hashlib
import struct

from board_image_identity import LAYOUTS
from verify_esp32_app import verify
from verify_sdc2_image import check_segments

# Local Arduino ESP32 3.3.13 SDK reference, not a signature.
BOOT_APP0_SHA256 = (
    "f94c5d786a7a8fab06ac5d10e33bf37711a6697636dc037559ea19cc410a17f0"
)


def require(ok, message):
    """Reject a layout mismatch."""
    if not ok:
        raise ValueError(message)


def partition_table(board):
    """Construct the exact partition entries expected by this project."""
    flash, slot = LAYOUTS[board]
    fs = 0x10000 + 2 * slot
    rows = (
        (1, 2, 0x9000, 0x5000, b"nvs"),
        (1, 0, 0xE000, 0x2000, b"otadata"),
        (0, 16, 0x10000, slot, b"app0"),
        (0, 17, 0x10000 + slot, slot, b"app1"),
        (1, 130, fs, flash - fs, b"spiffs"),
    )
    return b"".join(struct.pack("<HBBII16sI", 0x50AA, *row, 0) for row in rows)


def check_table(raw, board):
    """Validate entries, MD5 integrity marker and erased padding."""
    entries = partition_table(board)
    marker = b"\xeb\xeb" + b"\xff" * 14
    expected = entries + marker + hashlib.md5(entries).digest()
    require(len(raw) == 0xC00, "unexpected partition binary size")
    require(
        raw[: len(expected)] == expected, "partition geometry or MD5 mismatch"
    )
    require(
        all(b == 0xFF for b in raw[len(expected) :]),
        "partition padding mismatch",
    )


def boot_offset(board):
    """Return where the boot loader starts in flash: 0 on the ESP32-C2
    boards (c2, sdc2), 0x1000 on the ESP32 boards (nmtv, pro)."""
    return 0 if board in ("c2", "sdc2") else 0x1000


def check_factory(factory, boot, table, app, board, variant):
    """Check embedded app, exact bootloader, chip, flash size and layout."""
    report = verify(app, board, variant=variant)
    flash, slot = LAYOUTS[board]
    boot_at = boot_offset(board)
    chip = 12 if boot_at == 0 else 0
    require(24 <= len(boot) <= 0x8000 - boot_at, "bootloader size mismatch")
    require(
        boot[0] == 0xE9 and struct.unpack_from("<H", boot, 12)[0] == chip,
        "bootloader header/chip mismatch",
    )
    require(
        boot[3] >> 4 == (3 if flash == 0x800000 else 2),
        "bootloader configured flash capacity mismatch",
    )
    require(
        1 <= boot[1] <= 16 and boot[23] == 1,
        "bootloader segment count or hash flag",
    )
    end = check_segments(boot, boot[1])
    require(
        end + 32 == len(boot)
        and hashlib.sha256(boot[:end]).digest() == boot[end:],
        "bootloader appended SHA mismatch",
    )
    check_table(table, board)
    require(len(factory) == 0x10000 + len(app), "factory length mismatch")
    require(
        factory[boot_at : boot_at + len(boot)] == boot,
        "embedded bootloader mismatch",
    )
    require(
        factory[0x8000 : 0x8000 + len(table)] == table,
        "embedded partitions mismatch",
    )
    require(factory[0x10000:] == app, "embedded application mismatch")
    metadata_hash = hashlib.sha256(factory[0xE000:0x10000]).hexdigest()
    require(metadata_hash == BOOT_APP0_SHA256, "boot_app0 reference mismatch")
    gaps = (
        factory[:boot_at],
        factory[boot_at + len(boot) : 0x8000],
        factory[0x8000 + len(table) : 0xE000],
    )
    require(
        all(not gap or set(gap) == {255} for gap in gaps),
        "unexpected non-erased factory gap",
    )
    return {
        "status": "PASS",
        "factory_bytes": len(factory),
        "bootloader_offset": boot_at,
        "partition_md5_verified": True,
        "app_sha256": report["sha256"],
        "boot_app0_sha256": metadata_hash,
        "bootloader_sha256": hashlib.sha256(boot).hexdigest(),
        "erased_gaps_verified": True,
        "install_authorized": False,
    }


def check_directory(folder, board, variant):
    """Read archived factory components."""
    paths = (
        "firmware.factory.bin",
        "bootloader.bin",
        "partitions.bin",
        "firmware.bin",
    )
    return check_factory(
        *((folder / name).read_bytes() for name in paths), board, variant
    )


def check_factory_file(factory, board, variant):
    """Check one factory file on its own, as it is shipped in a release.

    The file is cut into its three parts (boot loader, memory layout table
    and program) and each part is checked with check_factory().

    Args:
        factory: the whole factory file (bytes).
        board: board profile, for example "c2".
        variant: the build it must carry, for example "c2-noshelly".

    Returns:
        dict: the report of check_factory().
    """
    boot_at = boot_offset(board)
    region = factory[boot_at:0x8000]
    require(
        len(region) >= 24 and 1 <= region[1] <= 16,
        "no boot loader at its address",
    )
    # The boot loader ends with its checksum and a 32-byte SHA-256.
    boot = region[: check_segments(region, region[1]) + 32]
    table = factory[0x8000:0x8C00]
    app = factory[0x10000:]
    return check_factory(factory, boot, table, app, board, variant)
