#!/usr/bin/env python3
"""Check who gets the settings copy with passwords (issue 383).

src/WebPortal.cpp needs the chip's web server and does not build on a
computer. This test cuts handleExport() out of that file, unchanged, and
builds it with the real settings code and a stand-in for the server
(tests/host_export/export_cases.cpp). It checks that:

1. without a page password "/api/export?secrets=1" is refused with 403;
2. the usual copy is always given and never has a password in it;
3. with a page password the full copy is the settings file as it is;
4. full copies saved earlier are still restored;
5. without a login neither copy is given;
6. the browser is told not to keep either copy.

Run: ARDUINOJSON=<folder> python3 tests/test_settings_export.py
"""
import os
import sys
from pathlib import Path

from loguru import logger

from test_data_file_requests import ROOT, TESTS, cut_function, run_cases

PORTAL = ROOT / "src" / "WebPortal.cpp"


def write_code(folder):
    """Write handleExport() to export_code.inc in `folder`."""
    text = PORTAL.read_text(encoding="utf-8")
    (Path(folder) / "export_code.inc").write_text(
        cut_function(text, "static void handleExport("), encoding="utf-8")


def main():
    """Run the cases; 0 when all of them passed."""
    arduinojson = os.environ.get("ARDUINOJSON")
    if not arduinojson:
        logger.error("set ARDUINOJSON to the folder with ArduinoJson.h")
        return 1
    cases = TESTS / "host_export" / "export_cases.cpp"
    return 0 if run_cases(arduinojson, cases, write_code) else 1


if __name__ == "__main__":
    sys.exit(main())
