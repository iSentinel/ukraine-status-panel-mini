"""Cross-check the candidate against archived builds before digest review."""

import argparse
import json
import re
import tempfile
from pathlib import Path

from loguru import logger

from audit_universal_matrix import audit
from image_target import expected
from package_universal_rc import review_catalog
from universal_asset_plan import plan_assets, require
from universal_inventory import factory_count, matrix
from verify_rc_loader import audit_loader


def reconcile(report, review, version):
    """Require an exact bijection between both independent inventories."""
    rows = report["variants"]
    require(
        report["matrix_complete"] and len(rows) == len(matrix()),
        "incomplete build",
    )
    require(review["hardware_verified"] is False, "unexpected hardware claim")
    require(len(review["images"]) == len(rows), "unexpected review length")
    seen = set()
    entries = {}
    for row in review["images"]:
        key = row["variant"]
        require(key in rows and key not in seen, "unknown or repeated variant")
        seen.add(key)
        build = rows[key]
        require(
            row["board"] == build["board"]
            and row["size"] == build["bytes"]
            and row["sha256"] == build["sha256"]
            and row["free_bytes"] == build["free_bytes"]
            and row["image_target"] == expected(key),
            "conflicting data for " + key,
        )
        entries[row["sha256"]] = [version, key]
    require(
        len(entries) == len(rows) and entries == review["entries"],
        "digest set differs",
    )


def check_bundle(root, source, log, version):
    """Use archived binaries directly, avoiding a second source of build
    inputs."""
    require(re.fullmatch(r"\d+\.\d+\.\d+-rc[1-9]\d*", version), "expected RC")
    loader = audit_loader(root / "loader", source, version)
    panels = "\n".join(
        line
        for line in log.splitlines()
        if line != "PASS: loader; archived and generated objects cleaned"
    )
    report = audit(root, source, panels)
    plan = plan_assets(root, report, version.split("-")[0])
    with tempfile.TemporaryDirectory() as work:
        folder = Path(work)
        for variant, row in report["variants"].items():
            require(not (root / variant).is_symlink(), "linked build folder")
            (folder / row["environment"]).symlink_to(
                (root / variant).resolve()
            )
        target = folder / "review.json"
        review_catalog(folder, target, version)
        review = json.loads(target.read_text())
    reconcile(report, review, version)
    return dict(
        candidate=version,
        source=source,
        install_authorized=False,
        release_ready=False,
        loader=loader,
        audit=report,
        asset_plan=plan,
        review=review,
    )


def main():
    """Write a new offline evidence report without changing trusted catalogs.
    """
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--source", required=True)
    parser.add_argument("--log", type=Path, required=True)
    parser.add_argument("--version", required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    try:
        require(
            args.out.name == "rc-evidence.json", "expected rc-evidence.json"
        )
        result = check_bundle(
            args.root, args.source, args.log.read_text(), args.version
        )
        with args.out.open("x") as out:
            json.dump(result, out, indent=2)
            out.write("\n")
    except (OSError, ValueError, KeyError, TypeError) as exc:
        parser.exit(1, f"FAIL: {exc}\n")
    logger.success(
        "PASS {} applications, {} factory images, separate loader "
        "and {} planned assets",
        len(matrix()),
        factory_count(),
        len(result["asset_plan"]["assets"]),
    )


if __name__ == "__main__":
    main()
