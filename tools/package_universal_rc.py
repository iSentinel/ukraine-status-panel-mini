#!/usr/bin/env python3
"""Validate and package the five-board candidate matrix outside
firmware/latest.json."""

import argparse
import csv
import hashlib
import json
import re
import struct
import subprocess
import tempfile
import zipfile
from pathlib import Path

from loguru import logger

from check_app import CATALOG, requires_descriptor
from verify_rc_loader import inspect_loader
from verify_factory_layout import check_directory
from image_target import check_target
from verify_esp32_app import verify as verify_esp32
from verify_usp_mini_image import verify as verify_8266
from universal_inventory import matrix, require_current_rc

ROOT = Path(__file__).resolve().parents[1]
BOARDS = ("esp8266", "sdc2", "c2", "pro", "nmtv")
FEATURES = {"noshelly": "_noshelly", "shelly": "", "nopower": "_nopower"}


def variant_name(board, feature):
    """Name one build, for example ("c2", "noshelly") -> "c2-noshelly".

    The Shelly build carries the plain board name, such as "c2".
    """
    return board + FEATURES[feature].replace("_", "-")


def standard_targets():
    """List the (board, feature) pairs that are still built, in order.

    The list of standard variants comes from tools/universal_inventory.py,
    so builds that are no longer made (the NM-TV-154 Shelly
    build) are left out here too.
    """
    built = matrix()
    return [
        (board, feature)
        for board in BOARDS
        for feature in FEATURES
        if variant_name(board, feature) in built
    ]


def require(ok, reason):
    """Fail with context even under python -O."""
    if not ok:
        raise ValueError(reason)


def expected_layout(board):
    """Read the exact partition offsets from the project."""
    name = "usp_pro_8mb_ota.csv" if board == "pro" else "usp_sdc2_4mb_ota.csv"
    with (ROOT / "partitions" / name).open() as src:
        return {
            row[0].strip(): (int(row[3], 16), int(row[4], 16))
            for row in csv.reader(src)
            if row and not row[0].startswith("#")
        }


def check_factory(folder, board, app):
    """Compare merged images with the partition table, bootloader and app."""
    factory = (folder / "firmware.factory.bin").read_bytes()
    boot = (folder / "bootloader.bin").read_bytes()
    table = (folder / "partitions.bin").read_bytes()
    layout = {}
    for offset in range(0, len(table), 32):
        if table[offset : offset + 2] != b"\xaa\x50":
            break
        start, length, label = struct.unpack_from("<II16s", table, offset + 4)
        layout[label.rstrip(b"\0").decode("ascii")] = (start, length)
    require(layout == expected_layout(board), "unexpected partition table")
    require(
        factory[0x8000 : 0x8000 + len(table)] == table, "partition mismatch"
    )
    start = 0 if board in ("c2", "sdc2") else 0x1000
    require(
        boot and factory[start : start + len(boot)] == boot,
        "bootloader mismatch",
    )
    require(factory[layout["app0"][0] :] == app, "app mismatch")
    return factory


def check_elf(folder, board, app):
    """Check the ISA actually linked into this target."""
    elf = folder / "firmware.elf"
    linked = elf.read_bytes()
    require(
        linked[:6] == b"\x7fELF\x01\x01", "expected 32-bit little-endian ELF"
    )
    if board != "esp8266":
        require(
            app[176:208] == hashlib.sha256(linked).digest(),
            "ELF and app differ",
        )
    machine = int.from_bytes(linked[18:20], "little")
    riscv = board in ("c2", "sdc2")
    require(machine == (243 if riscv else 94), "ELF architecture mismatch")
    if riscv:
        attrs = subprocess.check_output(["readelf", "-A", elf], text=True)
        isa = re.search(r'Tag_RISCV_arch:\s*"([^"]+)"', attrs)
        require(
            isa and isa[1].startswith("rv32i") and "_a" not in isa[1],
            "C2 requires RV32 without the atomic extension",
        )


def add_bytes(archive, sums, name, data):
    """Keep one checksum list for all app and factory files."""
    archive.writestr(name, data)
    sums[name] = hashlib.sha256(data).hexdigest()


def add_target(archive, sums, images, board, feature, version):
    """Verify one build. A matching literal is only a packaging sanity check.
    """
    prefix = "release" if board == "esp8266" else board
    folder = images / ("usp_mini_" + prefix + FEATURES[feature])
    app = (folder / "firmware.bin").read_bytes()
    check_elf(folder, board, app)
    variant = variant_name(board, feature)
    known = json.loads(CATALOG.read_text(encoding="utf-8"))
    if version in {v for v, _ in known.values()}:
        binding = known.get(hashlib.sha256(app).hexdigest())
        require(
            binding == [version, variant],
            "frozen version: wrong binary or variant",
        )
    require(variant.encode() + b"\0" in app, f"missing build label {variant}")
    require(version.encode() in app, "version mismatch")
    require(b"api.kraken.com" in app, "ticker missing")
    if board == "esp8266":
        verify_8266(app, None)
        free = 1044464 - len(app)
    else:
        free = verify_esp32(
            app,
            board,
            variant=variant if requires_descriptor(version) else None,
        )["free_bytes"]
        factory = check_factory(folder, board, app)
        if requires_descriptor(version):
            check_directory(folder, board, variant)
        add_bytes(
            archive, sums, f"factory/{board}/{feature}.factory.bin", factory
        )
    tag = "" if version == "0.6.0-rc1" else check_target(app, variant)
    require(free >= 8192, f"low slot margin: {free}")
    name = f"app/{board}/usp-mini-{version}-{board}-{feature}.bin"
    add_bytes(archive, sums, name, app)
    logger.success("PASS {:20} {:8} B  free {:7} B", variant, len(app), free)
    return dict(
        variant=variant,
        board=board,
        path=name,
        size=len(app),
        free_bytes=free,
        sha256=sums[name],
        image_target=tag,
    )


def add_checks(archive, rows, version):
    """Ship offline verification alongside the original applications."""
    page = (ROOT / "tools/check_app.html").read_text(encoding="utf-8")
    require(page.count("__APPS__") == 1, "invalid check page template")
    page = page.replace("__VERSION__", version)
    archive.writestr("CHECK.html", page.replace("__APPS__", json.dumps(rows)))
    for name in (
        "check_app.py",
        "build_names.py",
        "known_apps.json",
        "image_target.py",
        "verify_esp32_app.py",
        "board_image_identity.py",
        "verify_sdc2_image.py",
        "verify_usp_mini_image.py",
        "ota_upload.py",
        "panel_soak.py",
        "observe_power.py",
        "observe_services.py",
        "service_soak.py",
        "review_power_admission.py",
    ):
        archive.write(ROOT / "tools" / name, "tools/" + name)
    archive.write(ROOT / "docs/history/RC2.md", "RC2.md")
    archive.write(ROOT / "docs/history/RC3.md", "RC3.md")
    archive.write(ROOT / "docs/history/RC4.md", "RC4.md")
    archive.write(ROOT / "docs/HOST_VERIFICATION.md", "CHECK.md")


def review_catalog(images, target, version):
    """Write candidate metadata separately, never bless it for the OTA client.
    """
    require_current_rc(version)
    with tempfile.TemporaryFile() as temp:
        with zipfile.ZipFile(temp, "w") as archive:
            sums = {}
            rows = [
                add_target(archive, sums, images, b, f, version)
                for b, f in standard_targets()
            ]
    entries = {r["sha256"]: [version, r["variant"]] for r in rows}
    require(
        len(entries) == len(matrix()),
        "duplicate apps or incomplete matrix",
    )
    require(target.suffix == ".json", "review output must be a new JSON file")
    require(
        target.resolve() != CATALOG.resolve(),
        "cannot replace the installed catalog",
    )
    with target.open("x", encoding="utf-8") as report:
        json.dump(
            {"hardware_verified": False, "images": rows, "entries": entries},
            report,
            indent=2,
        )
        report.write("\n")
    logger.success(
        "PASS: {} application hashes for review in {}", len(entries), target
    )


def package(images, target, version):
    """Publish a local archive only after every configuration passes."""
    require_current_rc(version)
    sums = {}
    with tempfile.TemporaryDirectory(dir=target.parent) as temp:
        output = Path(temp) / "candidate.zip"
        with zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED) as archive:
            rows = [
                add_target(archive, sums, images, board, feature, version)
                for board, feature in standard_targets()
            ]
            require(
                len({r["sha256"] for r in rows}) == len(rows), "duplicate apps"
            )
            loader = (images / "usp_mini_loader" / "firmware.bin").read_bytes()
            loader_report = inspect_loader(loader, version)
            add_bytes(
                archive, sums, f"loader/usp-mini-loader-{version}.bin", loader
            )
            manifest = dict(
                version=version,
                hardware_verified=False,
                images=rows,
                loader=loader_report,
            )
            archive.writestr(
                "matrix.json", json.dumps(manifest, indent=2) + "\n"
            )
            archive.writestr(
                "SHA256SUMS", "".join(f"{v}  {k}\n" for k, v in sums.items())
            )
            catalog = json.loads(CATALOG.read_text(encoding="utf-8"))
            require(
                all(
                    catalog.get(row["sha256"]) == [version, row["variant"]]
                    for row in rows
                ),
                "unreviewed app in candidate catalog",
            )
            add_checks(archive, rows, version)
            archive.write(ROOT / "docs" / "history" / "RATES_RC.md", "README.md")
        with zipfile.ZipFile(output) as archive:
            require(archive.testzip() is None, "archive CRC failed")
        output.replace(target)
    logger.success(
        "PASS {} apps, {} binaries, {}", len(rows), len(sums), target
    )


def main():
    """Exit nonzero on an incomplete or inconsistent candidate."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "images", type=Path, help="directory of collected PlatformIO outputs"
    )
    parser.add_argument(
        "output", type=Path, help="candidate ZIP or review JSON path"
    )
    parser.add_argument(
        "--review",
        action="store_true",
        help="only validate applications and write a new digest review file",
    )
    args = parser.parse_args()
    try:
        config = (ROOT / "src/config.h").read_text()
        parts = [
            re.search(rf'#define {key}\s+"([^"]+)"', config)
            for key in ("FW_VERSION", "FW_VERSION_SUFFIX")
        ]
        require(all(parts), "missing candidate version")
        version = "".join(match[1] for match in parts)
        require(
            re.fullmatch(r"\d+\.\d+\.\d+-rc\d+", version),
            "expected an RC version",
        )
        if args.review:
            review_catalog(args.images, args.output, version)
        else:
            package(args.images, args.output, version)
    except (
        ValueError,
        OSError,
        struct.error,
        subprocess.CalledProcessError,
    ) as exc:
        parser.exit(1, f"FAIL: {exc}\n")


if __name__ == "__main__":
    main()
