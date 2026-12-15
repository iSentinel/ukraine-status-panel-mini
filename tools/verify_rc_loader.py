"""Validate a separately archived development loader without flashing it."""

import argparse
import json
import re
from pathlib import Path

from audit_universal_matrix import check_sums
from verify_usp_mini_image import require, verify

LIMIT = 464 * 1024


def inspect_loader(raw, version):
    """Require the ESP8266 role marker and base version used by LoaderMain."""
    require(
        re.fullmatch(r"\d+\.\d+\.\d+(?:-rc\d+)?", version), "invalid version"
    )
    require(len(raw) <= LIMIT, "oversized loader")
    info = verify(raw, None)
    marker = b"USP-mini loader " + version.split("-")[0].encode() + b"\0"
    require(
        raw.count(marker) == 1 and b"@USP1:app:" not in raw,
        "wrong loader role or version",
    )
    return dict(
        role="esp8266-loader",
        sha256=info["sha256"],
        bytes=len(raw),
        margin_bytes=LIMIT - len(raw),
        install_authorized=False,
        hardware_verified=False,
        status="OFFLINE_PASS",
    )


def audit_loader(folder, source, version):
    """Check the complete build receipt and provenance before planning an
    asset."""
    require(not folder.is_symlink(), "linked loader folder")
    require(not (folder / "SHA256SUMS").is_symlink(), "linked checksum list")
    check_sums(folder, "esp8266")
    require(
        re.fullmatch(r"[a-f0-9]{40}|[a-f0-9]{64}", source), "invalid source"
    )
    require(
        (folder / "SOURCE.txt").read_text().strip() == source, "mixed source"
    )
    require(
        (folder / "ENV.txt").read_text().strip() == "usp_mini_loader",
        "wrong loader environment",
    )
    report = inspect_loader((folder / "firmware.bin").read_bytes(), version)
    receipt = json.loads((folder / "VERIFY.json").read_text())
    require(
        receipt["status"] == "PASS"
        and receipt["sha256"] == report["sha256"]
        and receipt["bytes"] == report["bytes"],
        "wrong loader receipt",
    )
    return dict(report, source=source, base_version=version.split("-")[0])


def main():
    """Print a local loader verification report."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--source", required=True)
    parser.add_argument("--version", required=True)
    args = parser.parse_args()
    try:
        print(
            json.dumps(
                audit_loader(args.folder, args.source, args.version), indent=2
            )
        )
    except (ValueError, OSError, TypeError, KeyError) as exc:
        parser.exit(1, f"FAIL: {exc}\n")


if __name__ == "__main__":
    main()
