#!/usr/bin/env python3
"""Create an offline catalog of audited development apps; never publish."""

import argparse
import json
from pathlib import Path

from loguru import logger

from audit_universal_matrix import audit
from board_manifest_model import LIMIT, VERSION, filename
from universal_inventory import BOARDS, matrix


def require(ok, message):
    """Reject incomplete or inconsistent development evidence."""
    if not ok:
        raise ValueError(message)


def build_catalog(report, version):
    """Describe real audited bytes, with explicit non-release semantics."""
    require(VERSION.fullmatch(version), "invalid reference version")
    require(
        report["matrix_complete"]
        and report["completed_count"] == len(matrix()),
        "complete standard matrix required",
    )
    require(
        report["install_authorized"] is False
        and report["release_ready"] is False,
        "unexpected authorization state",
    )
    require(set(report["variants"]) == set(matrix()), "variant set mismatch")
    boards = {
        board: {
            "board": board,
            "reference_version": version,
            "purpose": "development-catalog",
            "install_authorized": False,
            "files": {},
        }
        for board in BOARDS
    }
    for variant, expected in matrix().items():
        row = report["variants"][variant]
        board, mode = expected["board"], expected["mode"]
        require(row["source"] == report["source"], "mixed source")
        require(
            row["status"]
            == ("STRUCTURE_PASS" if board == "esp8266" else "OFFLINE_PASS"),
            "unqualified image",
        )
        require(
            row["board"] == board
            and row["mode"] == mode
            and row["environment"] == expected["environment"],
            "profile mismatch",
        )
        require(
            0 < row["bytes"] <= expected["slot_bytes"] - 8192,
            "image size outside budget",
        )
        boards[board]["files"][variant] = {
            "planned_name": filename(version, board, mode),
            "bytes": row["bytes"],
            "sha256": row["sha256"],
            "status": row["status"],
        }
    boards["esp8266"]["files"]["esp8266-full"] = dict(
        boards["esp8266"]["files"]["esp8266"]
    )
    return {
        "schema": 1,
        "purpose": "development-catalog",
        "source": report["source"],
        "reference_version": version,
        "release_ready": False,
        "install_authorized": False,
        "boards": boards,
    }


def write_catalog(root, source, log, version, out):
    """Re-audit actual files before creating an immutable catalog."""
    require(
        out.name == "universal-development-catalog.json",
        "invalid output filename",
    )
    catalog = build_catalog(audit(root, source, log), version)
    for board, doc in catalog["boards"].items():
        size = len(json.dumps(doc, separators=(",", ":")).encode())
        require(size <= LIMIT, f"{board} exceeds metadata budget")
        doc["model_body_bytes"] = size
    with out.open("x", encoding="utf-8") as handle:
        json.dump(catalog, handle, indent=2)
        handle.write("\n")
    return catalog


def main():
    """Create a local evidence report, not a firmware update manifest."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--source", required=True)
    parser.add_argument("--log", type=Path, required=True)
    parser.add_argument("--reference-version", required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    try:
        result = write_catalog(
            args.root,
            args.source,
            args.log.read_text(),
            args.reference_version,
            args.out,
        )
    except (OSError, ValueError, KeyError, TypeError) as exc:
        parser.exit(1, f"FAIL: {exc}\n")
    for board, row in result["boards"].items():
        logger.success(
            "PASS: {}: {} entries; {} bytes",
            board,
            len(row["files"]),
            row["model_body_bytes"],
        )
    logger.success(
        "PASS: offline catalog; not a release or installation " "authorization"
    )


if __name__ == "__main__":
    main()
