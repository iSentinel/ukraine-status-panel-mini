#!/usr/bin/env python3
"""Check crypto selection compatibility before downgrading RC9 to RC7/RC8."""

import argparse
import json
import sys

from loguru import logger

DEFAULT = 7
CATALOG_MASK = (1 << 24) - 1
MAX_INPUT = 32768


def compatibility(config):
    """Return only non-sensitive compatibility metadata and an advisory mask.
    """
    if not isinstance(config, dict) or not isinstance(
        config.get("clock"), dict
    ):
        raise ValueError("missing clock object")
    rates = config["clock"].get("miniCurrency")
    if not isinstance(rates, dict):
        raise ValueError("missing rates object")
    source, fiat = rates.get("source"), rates.get("list")
    if type(source) is not int or not 0 <= source <= 2:
        raise ValueError("invalid currency source")
    if type(fiat) is not int or not 1 <= fiat <= 7:
        raise ValueError("invalid fiat selection")
    mask = rates.get("crypto", DEFAULT)
    if (
        type(mask) is not int
        or not 1 <= mask <= CATALOG_MASK
        or mask.bit_count() > 3
    ):
        raise ValueError("invalid crypto selection")
    compatible = mask <= DEFAULT
    return {
        "compatible": compatible,
        "selected_count": mask.bit_count(),
        "legacy_mask": (mask & DEFAULT) or DEFAULT,
        "configuration_changed": False,
        "install_authorized": False,
    }


def main():
    """Accept an exported settings document on stdin without retaining it."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.parse_args()
    try:
        raw = sys.stdin.buffer.read(MAX_INPUT + 1)
        if len(raw) > MAX_INPUT:
            raise ValueError("settings exceed input limit")
        result = compatibility(json.loads(raw))
        print(json.dumps(result, indent=2))
        return 0 if result["compatible"] else 2
    except (ValueError, TypeError, OSError):
        logger.error("FAIL: invalid settings document")
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
