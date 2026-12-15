#!/usr/bin/env python3
"""Validate a local hardware QA receipt against an audited standard image."""

import argparse
import hashlib
import json
import re
from pathlib import Path

from universal_inventory import matrix

BASE_CHECKS = (
    "board_identified",
    "stock_backup_verified",
    "recovery_verified",
    "display",
    "wifi_reconnect",
    "time_sync",
    "settings_persistence",
    "weather",
    "alert_priority",
    "alert_stale",
    "alert_clear",
    "tls_certificate_validation",
    "heap_stack",
    "reboot_recovery",
)


def require(condition, reason):
    """Raise an explicit qualification error."""
    if not condition:
        raise ValueError(reason)


def checks_for(variant):
    """Require feature checks only for features present in the build."""
    row = matrix()[variant]
    checks = list(BASE_CHECKS)
    if row["mode"] != "nopower":
        checks.append("power_schedule")
    if row["mode"] == "shelly":
        checks.append("shelly_voltage")
    return checks


def sha_file(path):
    """Hash evidence without loading it into memory."""
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def evidence_ok(root, item):
    """Require a named local regular file, with exact digest and no traversal.
    """
    name, digest = item.get("file"), item.get("sha256")
    require(
        isinstance(name, str)
        and re.fullmatch(r"[A-Za-z0-9_.-]+", name)
        and name not in (".", ".."),
        "invalid evidence file",
    )
    require(
        isinstance(digest, str) and re.fullmatch(r"[0-9a-f]{64}", digest),
        "invalid evidence digest",
    )
    path = root / name
    require(
        path.is_file() and not path.is_symlink(), "missing evidence: " + name
    )
    require(
        path.stat().st_size > 0 and sha_file(path) == digest,
        "evidence checksum mismatch: " + name,
    )


def matrix_audit(document):
    """Accept legacy matrix audits and reconciled release candidate bundles."""
    if "audit" not in document:
        return document
    from audit_rc_bundle import reconcile

    report = document["audit"]
    require(
        "variants" not in document and document["source"] == report["source"],
        "ambiguous or mismatched audit source",
    )
    require(
        re.fullmatch(r"\d+\.\d+\.\d+-rc[1-9]\d*", document["candidate"]),
        "invalid candidate version",
    )
    require(set(report["variants"]) == set(matrix()), "unexpected board set")
    reconcile(report, document["review"], document["candidate"])
    return report


def draft_receipts(document):
    """Generate pending forms bound to each audited app, never inferred
    results."""
    require("audit" in document, "drafts require a complete RC bundle")
    audit = matrix_audit(document)
    source = audit["source"]
    require(
        re.fullmatch(r"[0-9a-f]{40}|[0-9a-f]{64}", source), "invalid source"
    )
    receipts = {}
    for name, target in matrix().items():
        row = audit["variants"][name]
        require(
            row["source"] == source
            and row["board"] == target["board"]
            and row["mode"] == target["mode"]
            and row["status"] in ("STRUCTURE_PASS", "OFFLINE_PASS")
            and re.fullmatch(r"[0-9a-f]{64}", row["sha256"]),
            "invalid audited app: " + name,
        )
        checks = {
            k: dict(result="PENDING", file=None, sha256=None)
            for k in checks_for(name)
        }
        receipts[name] = dict(
            schema=1,
            variant=name,
            board=row["board"],
            source=source,
            image_sha256=row["sha256"],
            checks=checks,
            soak=dict(
                seconds=None,
                unexpected_reboots=None,
                watchdog_resets=None,
                alert_failures=None,
                file=None,
                sha256=None,
            ),
        )
    return receipts


def validate(audit, receipt, root):
    """Validate local evidence completeness; never grant install authority."""
    audit = matrix_audit(audit)
    variant = receipt.get("variant")
    require(variant in matrix(), "unknown standard variant")
    row = audit.get("variants", {}).get(variant, {})
    require(
        row.get("status") in ("OFFLINE_PASS", "STRUCTURE_PASS"),
        "image has no completed offline audit",
    )
    source = receipt.get("source")
    digest = receipt.get("image_sha256")
    require(
        isinstance(source, str)
        and re.fullmatch(r"[0-9a-f]{40}|[0-9a-f]{64}", source),
        "invalid source ID",
    )
    require(
        isinstance(digest, str) and re.fullmatch(r"[0-9a-f]{64}", digest),
        "invalid image digest",
    )
    require(
        source == audit.get("source") == row.get("source"), "source mismatch"
    )
    require(receipt.get("image_sha256") == row.get("sha256"), "image mismatch")
    require(
        receipt.get("board") == row.get("board") == matrix()[variant]["board"],
        "board mismatch",
    )
    require(
        type(receipt.get("schema")) is int and receipt["schema"] == 1,
        "unsupported receipt schema",
    )
    observations = receipt.get("checks", {})
    require(
        set(observations) == set(checks_for(variant)), "check list mismatch"
    )
    for name, observation in observations.items():
        require(
            observation.get("result") == "PASS", "check not passed: " + name
        )
        evidence_ok(root, observation)
    soak = receipt.get("soak", {})
    for field in (
        "seconds",
        "unexpected_reboots",
        "watchdog_resets",
        "alert_failures",
    ):
        require(
            type(soak.get(field)) is int and soak[field] >= 0,
            "invalid soak metric: " + field,
        )
    require(soak["seconds"] >= 86400, "less than 24h soak")
    require(
        not any(
            soak[k]
            for k in (
                "unexpected_reboots",
                "watchdog_resets",
                "alert_failures",
            )
        ),
        "soak failure",
    )
    evidence_ok(root, soak)
    return {
        "status": "EVIDENCE_COMPLETE",
        "variant": variant,
        "source": receipt["source"],
        "image_sha256": receipt["image_sha256"],
        "checks": len(observations),
        "soak_seconds": soak["seconds"],
        "independent_review_required": True,
        "install_authorized": False,
    }


def main():
    """Report receipt completeness, not hardware truth or approval."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--audit", type=Path, required=True)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--receipt", type=Path)
    mode.add_argument(
        "--drafts", type=Path, help="new directory for pending RC forms"
    )
    parser.add_argument("--evidence", type=Path)
    args = parser.parse_args()
    if bool(args.receipt) != bool(args.evidence):
        parser.error("--evidence is required only with --receipt")
    try:
        audit = json.loads(args.audit.read_text())
        if args.drafts:
            drafts = draft_receipts(audit)
            args.drafts.mkdir(mode=0o700)
            for name, draft in drafts.items():
                with (args.drafts / (name + ".json")).open(
                    "x", encoding="utf-8"
                ) as out:
                    out.write(json.dumps(draft, indent=2) + "\n")
            report = dict(
                status="PENDING", forms=len(drafts), install_authorized=False
            )
        else:
            report = validate(
                audit, json.loads(args.receipt.read_text()), args.evidence
            )
    except (OSError, ValueError, KeyError, TypeError, AttributeError) as exc:
        parser.exit(1, f"FAIL: {exc}\n")
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
