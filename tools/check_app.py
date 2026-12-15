#!/usr/bin/env python3
"""Match an application against the independently distributed USP Mini digest
list."""

import argparse
import hashlib
import json
import struct
from pathlib import Path
from typing import NamedTuple

from loguru import logger

from image_target import check_target, expected
from verify_usp_mini_image import verify as esp8266

CATALOG = Path(__file__).with_name("known_apps.json")
LAYOUTS = {
    "esp8266": "4m1m",
    "sdc2": "dual-180000",
    "c2": "dual-180000",
    "nmtv": "dual-180000",
    "pro": "dual-220000",
}
WEB_BOARDS = ("esp8266", "sdc2")
VARIANTS = {b + s: b for b in LAYOUTS for s in ("", "-noshelly", "-nopower")}


class App(NamedTuple):
    """An exact byte match does not identify the physical panel."""

    version: str
    variant: str
    board: str
    layout: str
    sha256: str


def requires_descriptor(version):
    """Only known legacy builds predate the fixed ESP32 identity record."""
    return version not in {"0.5.4", "0.6.0-rc1", "0.6.0-rc2", "0.6.0-rc3"}


def identify(data):
    """Use a local reference only. Ignore file names and adjacent manifest
    files."""
    digest = hashlib.sha256(data).hexdigest()
    row = json.loads(CATALOG.read_text(encoding="utf-8")).get(digest)
    if not row:
        raise ValueError(
            "unknown app SHA-256 (modified, unlisted, factory or loader)"
        )
    version, variant = row
    board = VARIANTS[variant]
    if board == "esp8266":
        esp8266(data, digest)
    else:
        from verify_esp32_app import verify as esp32

        esp32(
            data,
            board,
            digest,
            variant=variant if requires_descriptor(version) else None,
        )
    if version not in {"0.5.4", "0.6.0-rc1"}:
        check_target(data, variant)
    return App(version, variant, board, LAYOUTS[board], digest)


def match(app, board, variant=None):
    """Reject even same-chip and same-size board substitutions."""
    if board != app.board:
        raise ValueError(f"board mismatch: expected {board}, got {app.board}")
    if variant is not None and variant != app.variant:
        raise ValueError(
            f"variant mismatch: expected {variant}, got {app.variant}"
        )


def panel_check(app, status, after=False):
    """Restrict the CLI to supported firmware and check what actually booted.
    """
    if not isinstance(status, dict) or status.get("fw") != "USP Mini":
        raise ValueError("missing USP Mini status")
    variant = status.get("variant")
    if variant == "esp8266-full":
        variant = "esp8266"
    if not isinstance(variant, str) or variant not in VARIANTS:
        raise ValueError("unknown panel variant")
    match(app, VARIANTS[variant], variant if after else None)
    if app.board not in WEB_BOARDS:
        raise ValueError("Web OTA disabled for this board")
    if (
        not isinstance(status.get("version"), str)
        or not status["version"].strip()
    ):
        raise ValueError("missing panel version")
    if (
        status["version"]
        in (
            "0.6.0-rc2",
            "0.6.0-rc3",
            "0.6.0-rc4",
            "0.6.0-rc5",
            "0.6.0-rc6",
            "0.6.0-rc7",
            "0.6.0-rc8",
            "0.6.0-rc9",
            "0.6.0-rc10",
        )
        or "imageTarget" in status
    ):
        if status.get("imageTarget") != expected(variant):
            raise ValueError("panel target and variant disagree")
        if app.version == "0.6.0-rc1":
            raise ValueError("unmarked RC1 is not a supported rollback")
    if after and status["version"] != app.version:
        raise ValueError(f"booted {status['version']}, expected {app.version}")


def main():
    """Check a single image without network or device access."""
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("image", type=Path)
    cli.add_argument("--board", required=True, choices=sorted(LAYOUTS))
    cli.add_argument("--variant", choices=sorted(VARIANTS))
    args = cli.parse_args()
    try:
        app = identify(args.image.read_bytes())
        match(app, args.board, args.variant)
    except (OSError, ValueError, struct.error, KeyError) as exc:
        cli.exit(1, f"FAIL: {exc}\n")
    logger.success(
        "PASS: app {} {} layout {} SHA-256 {}",
        app.version,
        app.variant,
        app.layout,
        app.sha256,
    )
    logger.info("File match only. Hardware not checked. No upload performed.")


if __name__ == "__main__":
    main()
