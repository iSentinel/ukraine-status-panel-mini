#!/usr/bin/env python3
"""Offline per-board manifest size model. Never publishes an update."""

import argparse
import json
import re

from loguru import logger

from universal_inventory import BOARDS, matrix

LIMIT = 1536
VERSION = re.compile(r"(0|[1-9][0-9]{0,2})(\.(0|[1-9][0-9]{0,2})){2}")


def filename(version, board, mode):
    """Keep existing release names; extend the same pattern to new boards."""
    suffix = "" if board == "esp8266" else "-" + board
    suffix += {"noshelly": "", "shelly": "-shelly", "nopower": "-nopower"}[
        mode
    ]
    return f"usp-mini-{version}{suffix}.bin"


def make_model(version, board):
    """Build a synthetic, explicitly non-installable manifest for one board."""
    if not VERSION.fullmatch(version) or board not in BOARDS:
        raise ValueError("invalid version or board")
    files = {}
    for variant, row in matrix().items():
        if row["board"] != board:
            continue
        files[variant] = {
            "name": filename(version, board, row["mode"]),
            "size": row["slot_bytes"] - 8192,
            "sha256": "0" * 64,
        }
    if board == "esp8266":
        files["esp8266-full"] = dict(files["esp8266"])
    return {
        "schema": 2,
        "purpose": "offline-size-model",
        "install_authorized": False,
        "board": board,
        "version": version,
        "files": files,
    }


def model_bytes(version, board):
    """Serialize a compact model with a fixed body budget."""
    raw = json.dumps(
        make_model(version, board), separators=(",", ":")
    ).encode()
    if len(raw) > LIMIT:
        raise ValueError("board model exceeds body budget")
    return raw


def main():
    """Report sizes only; no file output or network operations."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", default="999.999.999")
    args = parser.parse_args()
    try:
        for board in BOARDS:
            raw = model_bytes(args.version, board)
            logger.success("PASS {}: {} bytes / {}", board, len(raw), LIMIT)
    except ValueError as exc:
        parser.exit(1, f"FAIL: {exc}\n")


if __name__ == "__main__":
    main()
