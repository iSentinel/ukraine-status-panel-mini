#!/usr/bin/env python3
"""Development inventory only; never creates a production update manifest."""

import argparse
import hashlib
import json
import re
from pathlib import Path

from loguru import logger

from check_release_dir import RETIRED_BUILDS
from verify_esp32_app import verify
from verify_usp_mini_image import verify as verify_esp8266

BOARDS = {
    "esp8266": ("usp_mini_release", 1044464),
    "sdc2": ("usp_mini_sdc2", 1572864),
    "c2": ("usp_mini_c2", 1572864),
    "nmtv": ("usp_mini_nmtv", 1572864),
    "pro": ("usp_mini_pro", 2228224),
}
MODES = (("noshelly", "_noshelly"), ("shelly", ""), ("nopower", "_nopower"))


def matrix():
    """Enumerate the standard variants that are still built.

    Every board has three variants (see MODES), except the builds that are
    no longer made (RETIRED_BUILDS in tools/check_release_dir.py): the SDC2
    and C2 Shelly builds. Touch test builds are never listed.
    """
    result = {}
    for board, (base, slot) in BOARDS.items():
        for mode, suffix in MODES:
            variant = board + ("" if mode == "shelly" else "-" + mode)
            if variant in RETIRED_BUILDS:
                continue
            result[variant] = {
                "board": board,
                "mode": mode,
                "environment": base + suffix,
                "slot_bytes": slot,
                "status": "NOT_BUILT",
                "install_authorized": False,
            }
    return result


def factory_count():
    """Count the factory images: one per variant of an ESP32 board.

    The ESP8266 builds have no factory image.
    """
    return sum(row["board"] != "esp8266" for row in matrix().values())


def read_artifact(folder, expected_source, variant, row):
    """Require explicit receipts, actual bytes and exact ESP32 identity."""
    if (folder / "SOURCE.txt").read_text().strip() != expected_source:
        raise ValueError("source commit mismatch")
    if (folder / "ENV.txt").read_text().strip() != row["environment"]:
        raise ValueError("standard environment receipt mismatch")
    raw = (folder / "firmware.bin").read_bytes()
    if row["board"] == "esp8266":
        report = verify_esp8266(raw)
        if len(raw) > row["slot_bytes"] - 8192:
            raise ValueError("legacy app exceeds reserved slot budget")
        fields = ("sha256", "bytes", "crc")
        status = "STRUCTURE_PASS"
        identity = None
    else:
        report = verify(raw, row["board"], variant=variant)
        fields = (
            "sha256",
            "bytes",
            "slot_bytes",
            "identity",
            "board_identity_verified",
        )
        status = "OFFLINE_PASS"
        identity = report["identity"]
    receipt = json.loads((folder / "VERIFY.json").read_text())
    if any(receipt.get(k) != report[k] for k in fields):
        raise ValueError("verification receipt mismatch")
    return {
        **row,
        "status": status,
        "source": expected_source,
        "bytes": len(raw),
        "free_bytes": row["slot_bytes"] - len(raw),
        "sha256": hashlib.sha256(raw).hexdigest(),
        "identity": identity,
    }


def inventory(source, artifacts):
    """Refuse duplicate, unknown, mismatched or experimental environments."""
    if not re.fullmatch(r"[0-9a-f]{40}|[0-9a-f]{64}", source):
        raise ValueError("source must be a full Git commit ID")
    rows = matrix()
    seen = set()
    for variant, folder in artifacts:
        if variant not in rows or variant in seen:
            raise ValueError("unknown or duplicate variant: " + variant)
        seen.add(variant)
        rows[variant] = read_artifact(folder, source, variant, rows[variant])
    return {
        "schema": 1,
        "purpose": "development-qualification",
        "source": source,
        "release_ready": False,
        "install_authorized": False,
        "variants": rows,
    }


def main():
    """Write a development report; refuse production manifest names."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", required=True)
    parser.add_argument(
        "--artifact",
        nargs=2,
        action="append",
        default=[],
        metavar=("VARIANT", "DIRECTORY"),
    )
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    try:
        if args.out.name != "universal-qualification.json":
            raise ValueError("output must be universal-qualification.json")
        report = inventory(
            args.source, [(v, Path(p)) for v, p in args.artifact]
        )
        # Never overwrite an existing report silently.
        with args.out.open("x", encoding="utf-8") as out:
            json.dump(report, out, indent=2)
            out.write("\n")
    except (OSError, ValueError, KeyError) as exc:
        parser.exit(1, f"FAIL: {exc}\n")
    logger.success(
        "PASS: inventory of {} variants, development only",
        len(report["variants"]),
    )


if __name__ == "__main__":
    main()
