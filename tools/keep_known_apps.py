#!/usr/bin/env python3
"""Keep the checksums of a published version in tools/known_apps.json.

Run it before the folder of an old version is deleted from firmware/, so
that tools/check_app.py and tools/ota_upload.py still accept its files:

    python tools/keep_known_apps.py 0.6.1
"""

import argparse
import json

from loguru import logger

from check_app import CATALOG, published_apps


def catalog_text(rows):
    """Return the list as text: sorted, one file on each line."""
    lines = [
        f"  {json.dumps(digest)}: {json.dumps(list(row))}"
        for digest, row in sorted(rows.items())
    ]
    return "{\n" + ",\n".join(lines) + "\n}\n"


def main():
    """Add the files of one version. The other lines stay as they are."""
    cli = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    cli.add_argument("version", help="name of a folder in firmware/")
    version = cli.parse_args().version
    kept = {k: v for k, v in published_apps().items() if v[0] == version}
    if not kept:
        cli.error(f"firmware/{version}/SHA256SUMS lists no updates")
    rows = {**json.loads(CATALOG.read_text(encoding="utf-8")), **kept}
    CATALOG.write_text(catalog_text(rows), encoding="utf-8")
    logger.success(
        "{} files of {} are in {}", len(kept), version, CATALOG.name
    )


if __name__ == "__main__":
    main()
