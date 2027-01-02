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

from build_names import board_builds
from image_target import check_target, expected
from verify_usp_mini_image import verify as esp8266

CATALOG = Path(__file__).with_name("known_apps.json")
# The published files: one folder for each version, with SHA256SUMS in it.
FIRMWARE = Path(__file__).resolve().parent.parent / "firmware"
# Stands for the version of a build that is allowed by its SHA-256 only: the
# file does not say which version it is.
TEST_BUILD = "test build"
LAYOUTS = {
    "esp8266": "4m1m",
    "sdc2": "dual-180000",
    "c2": "dual-180000",
    "nmtv": "dual-180000",
    "pro": "dual-220000",
}
WEB_BOARDS = ("esp8266", "sdc2")
VARIANTS = {b + s: b for b in LAYOUTS for s in ("", "-noshelly", "-nopower")}
# A set of features somebody chose (build_custom.py). Such a build is never
# published: a file is accepted by its SHA-256 only.
OWN_BUILDS = {b + "-custom": b for b in LAYOUTS}


class App(NamedTuple):
    """An exact byte match does not identify the physical panel."""

    version: str
    variant: str
    board: str
    layout: str
    sha256: str
    target: str = ""  # what the panel reports as imageTarget with this file


def requires_descriptor(version):
    """Only known legacy builds predate the fixed ESP32 identity record."""
    return version not in {"0.5.4", "0.6.0-rc1", "0.6.0-rc2", "0.6.0-rc3"}


def published_apps():
    """Return SHA-256 -> (version, variant) of the files in firmware/.

    Loaders and factory images are left out: they are not updates.
    """
    apps = {}
    for sums in FIRMWARE.glob("*/SHA256SUMS"):
        version = sums.parent.name
        names = {
            f"usp-mini-{version}{ending}.bin": variant
            for board in LAYOUTS
            for variant, ending in board_builds(board).items()
        }
        for line in sums.read_text(encoding="utf-8").splitlines():
            digest, name = line.split()
            if name in names:
                apps[digest] = (version, names[name])
    return apps


def known_apps():
    """Return SHA-256 -> (version, variant) of all files that are accepted."""
    return {
        **json.loads(CATALOG.read_text(encoding="utf-8")),
        **published_apps(),
    }


def tagged_variant(data):
    """Return the variant that a build carries inside. A loader has none."""
    for variant in VARIANTS:
        if expected(variant).encode("ascii") + b"\0" in data:
            return variant
    raise ValueError("this file does not say for which panel it is")


def own_name(data, variant):
    """Return the name a test build gives itself on the panel: the one of
    its usual `variant`, or "<board>-custom"."""
    name = VARIANTS[variant] + "-custom"
    return name if name.encode("ascii") + b"\0" in data else variant


def targets(variant):
    """The targets a panel with this build may report. An own build has the
    one of the usual build with the same outage schedule and Shelly."""
    if variant in VARIANTS:
        return {expected(variant)}
    board = OWN_BUILDS[variant]
    return {expected(name) for name in VARIANTS if VARIANTS[name] == board}


def identify(data, allowed=None):
    """Find out what a file is by its content. Its name does not matter.

    Args:
        data: content of the file.
        allowed: SHA-256 of one test build that is accepted as well.
    """
    digest = hashlib.sha256(data).hexdigest()
    row = known_apps().get(digest)
    if not row and digest == allowed:
        row = (TEST_BUILD, tagged_variant(data))
    if not row:
        raise ValueError(
            "unknown app SHA-256 (modified, unlisted, factory or loader)"
        )
    version, target = row
    board = VARIANTS[target]
    variant = own_name(data, target) if version == TEST_BUILD else target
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
        check_target(data, target)
    return App(version, variant, board, LAYOUTS[board], digest, expected(target))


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
    boards = {**VARIANTS, **OWN_BUILDS}
    if not isinstance(variant, str) or variant not in boards:
        raise ValueError("unknown panel variant")
    match(app, boards[variant], variant if after else None)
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
        or variant in OWN_BUILDS
    ):
        # All own builds of a board have one name: only the target shows that
        # another one started
        new_own = after and variant in OWN_BUILDS
        allowed = {app.target} if new_own else targets(variant)
        if status.get("imageTarget") not in allowed:
            raise ValueError("panel target and variant disagree")
        if app.version == "0.6.0-rc1":
            raise ValueError("unmarked RC1 is not a supported rollback")
    if after and app.version not in (TEST_BUILD, status["version"]):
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
