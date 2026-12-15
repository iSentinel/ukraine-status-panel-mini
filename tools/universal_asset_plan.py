#!/usr/bin/env python3
"""Plan standard release assets from an audited matrix, without publishing."""

import argparse
import json
from pathlib import Path

from loguru import logger

from audit_universal_matrix import audit, sha_file
from board_manifest_model import filename
from universal_candidate_catalog import build_catalog, require
from universal_inventory import matrix


def asset(root, variant, member, name, role, size, digest=None):
    """Bind one proposed asset to its actual archived bytes."""
    path = root / variant / member
    require(
        path.is_file() and not path.is_symlink(), "missing or linked asset"
    )
    require(path.stat().st_size == size, "asset size mismatch")
    actual = sha_file(path)
    require(digest is None or actual == digest, "asset digest mismatch")
    return {
        "variant": variant,
        "member": member,
        "planned_name": name,
        "role": role,
        "bytes": size,
        "sha256": actual,
        "install_authorized": False,
    }


def plan_assets(root, report, version):
    """Choose 15 apps and four Main factories; never include Touch or loaders.
    """
    build_catalog(report, version)
    assets = []
    for variant, profile in matrix().items():
        row = report["variants"][variant]
        board, mode = profile["board"], profile["mode"]
        name = filename(version, board, mode)
        role = "legacy-app" if board == "esp8266" else "ota-app"
        assets.append(
            asset(
                root,
                variant,
                "firmware.bin",
                name,
                role,
                row["bytes"],
                row["sha256"],
            )
        )
        if board == "esp8266" or mode != "noshelly":
            continue
        factory = row.get("factory", {})
        require(
            factory.get("status") == "PASS"
            and factory.get("app_sha256") == row["sha256"]
            and factory.get("install_authorized") is False,
            "missing factory audit",
        )
        require(
            factory["factory_bytes"] == 0x10000 + row["bytes"],
            "factory size mismatch",
        )
        assets.append(
            asset(
                root,
                variant,
                "firmware.factory.bin",
                name[:-4] + "-factory.bin",
                "serial-factory",
                factory["factory_bytes"],
            )
        )
    require(
        len(assets) == 19 and len({a["planned_name"] for a in assets}) == 19,
        "asset set mismatch",
    )
    return {
        "schema": 1,
        "purpose": "development-asset-plan",
        "source": report["source"],
        "reference_version": version,
        "install_authorized": False,
        "release_ready": False,
        "loader_qualification": "PENDING",
        "assets": assets,
    }


def write_plan(root, source, log, version, out):
    """Audit actual source artifacts before writing an exclusive local report.
    """
    require(
        out.name == "universal-development-assets.json", "invalid output name"
    )
    plan = plan_assets(root, audit(root, source, log), version)
    with out.open("x", encoding="utf-8") as handle:
        json.dump(plan, handle, indent=2)
        handle.write("\n")
    return plan


def main():
    """Generate metadata only; neither copy binaries nor grant authorization.
    """
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--source", required=True)
    parser.add_argument("--log", type=Path, required=True)
    parser.add_argument("--reference-version", required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    try:
        result = write_plan(
            args.root,
            args.source,
            args.log.read_text(),
            args.reference_version,
            args.out,
        )
    except (OSError, KeyError, TypeError, ValueError) as exc:
        parser.exit(1, f"FAIL: {exc}\n")
    logger.success(
        "PASS: {} planned assets; development only", len(result["assets"])
    )


if __name__ == "__main__":
    main()
