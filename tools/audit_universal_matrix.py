#!/usr/bin/env python3
"""Independently audit completed standard matrix artifacts; no device access.
"""

import argparse
import hashlib
import json
import os
import re
import subprocess
from pathlib import Path

from loguru import logger

from universal_inventory import inventory, matrix
from verify_factory_layout import check_directory

BASE_FILES = {
    "firmware.bin",
    "firmware.elf",
    "firmware.map",
    "BUILD.log",
    "VERIFY.json",
    "ELF.txt",
    "SOURCE.txt",
    "ENV.txt",
}
ESP32_FILES = {"firmware.factory.bin", "bootloader.bin", "partitions.bin"}
COMPLETE = re.compile(
    r"^PASS: ([a-z0-9-]+); archived and generated objects cleaned$"
)


def completed(log):
    """Read only completed build receipts, not partially written files."""
    result = set()
    for line in log.splitlines():
        match = COMPLETE.fullmatch(line)
        if match:
            result.add(match[1])
    if not result <= matrix().keys():
        raise ValueError("unknown completed variant")
    return result


def sha_file(path):
    """Hash large ELF files with bounded memory."""
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def check_sums(folder, board):
    """Require the exact expected file list and recompute every hash."""
    expected = (
        (BASE_FILES - {"firmware.map"}) | {"ELF_SECTIONS.txt"}
        if board == "esp8266"
        else BASE_FILES | ESP32_FILES
    )
    seen = set()
    for line in (folder / "SHA256SUMS").read_text().splitlines():
        match = re.fullmatch(r"([0-9a-f]{64})  ([A-Za-z0-9_.-]+)", line)
        if not match:
            raise ValueError("malformed checksum line")
        digest, name = match.groups()
        if name not in expected or name in seen:
            raise ValueError("unexpected or duplicate checksum entry")
        path = folder / name
        if not path.is_file() or path.is_symlink() or sha_file(path) != digest:
            raise ValueError("checksum failed: " + name)
        seen.add(name)
    if seen != expected:
        raise ValueError("incomplete checksum coverage")


def memory_usage(log):
    """Capture static RAM and linker flash counts, not runtime heap."""
    result = {}
    for name in ("RAM", "Flash"):
        matches = re.findall(
            rf"^{name}:.*\(used (\d+) bytes from (\d+) bytes\)", log, re.M
        )
        if not matches:
            raise ValueError("missing resource receipt: " + name)
        used, capacity = map(int, matches[-1])
        if not 0 < used <= capacity:
            raise ValueError("invalid resource count: " + name)
        result[name.lower()] = {"used_bytes": used, "capacity_bytes": capacity}
    return result


def audit_elf(path, board):
    """Inspect real ELF, not its archived text receipt."""
    result = subprocess.run(
        ["readelf", "-h", "-A", "-Ws", str(path)],
        check=True,
        text=True,
        capture_output=True,
    ).stdout
    machine = re.search(r"^\s*Machine:\s*(.+)$", result, re.M)
    expected = "RISC-V" if board in ("c2", "sdc2") else "Xtensa"
    if not machine or expected not in machine[1]:
        raise ValueError("ELF machine mismatch")
    if expected == "RISC-V":
        arch = re.search(r'Tag_RISCV_arch:\s*"([^"]+)"', result)
        if not arch or not arch[1].startswith("rv32i"):
            raise ValueError("missing RV32 architecture receipt")
        if re.search(r"(?:^|_)a[0-9]", arch[1]):
            raise ValueError("unsupported RISC-V A extension")
    # Standard builds must not include the opt-in touch handler.
    if re.search(r"\b(?:__)?touchRead\b|TouchPolicy", result):
        raise ValueError("experimental Touch code in standard ELF")
    return machine[1].strip()


def audit(root, source, log):
    """Check each committed receipt; return explicit incomplete status."""
    done = completed(log)
    rows = matrix()
    artifacts = []
    details = {}
    for variant in sorted(done):
        folder = root / variant
        board = rows[variant]["board"]
        check_sums(folder, board)
        usage = memory_usage((folder / "BUILD.log").read_text())
        details[variant] = {
            "memory": usage,
            "machine": audit_elf(folder / "firmware.elf", board),
        }
        if board == "esp8266":
            report = subprocess.run(
                ["readelf", "-SWs", "firmware.elf"],
                cwd=folder,
                check=True,
                capture_output=True,
                env={**os.environ, "LC_ALL": "C"},
            ).stdout
            if report != (folder / "ELF_SECTIONS.txt").read_bytes():
                raise ValueError("ELF section/symbol receipt mismatch")
            details[variant]["linker_map_available"] = False

        if board != "esp8266":
            details[variant]["factory"] = check_directory(
                folder, board, variant
            )
        artifacts.append((variant, folder))
    report = inventory(source, artifacts)
    for variant, extra in details.items():
        row = report["variants"][variant]
        row.update(extra)
        row["reserve_warning"] = row["free_bytes"] < 128 * 1024
    report["completed_count"] = len(done)
    report["matrix_complete"] = len(done) == len(matrix())
    return report


def main():
    """Print or save an independent immutable audit snapshot."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--source", required=True)
    parser.add_argument("--log", type=Path, required=True)
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    try:
        report = audit(args.root, args.source, args.log.read_text())
        text = json.dumps(report, indent=2) + "\n"
        if args.out:
            with args.out.open("x", encoding="utf-8") as out:
                out.write(text)
        else:
            print(text, end="")
    except (
        OSError,
        ValueError,
        KeyError,
        subprocess.CalledProcessError,
    ) as exc:
        parser.exit(1, f"FAIL: {exc}\n")
    logger.success(
        "PASS: {}/{} completed receipts audited",
        report["completed_count"],
        len(report["variants"]),
    )


if __name__ == "__main__":
    main()
