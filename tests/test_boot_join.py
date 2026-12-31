#!/usr/bin/env python3
"""Check which saved Wi-Fi networks the panel tries at the start (#476).

The test cuts the start of the network out of src/Net.cpp, unchanged, and
builds it with a stand-in for the radio (tests/host_boot_join/). It checks
the order of the networks, the time each of them gets and the time until
the setup hotspot opens: when the search for networks worked, when it found
nothing and when it failed.

Run: ARDUINOJSON=<folder> python3 tests/test_boot_join.py
"""
import os
import sys
from pathlib import Path

from loguru import logger

from test_data_file_requests import ROOT, TESTS, cut_function, run_cases

NET = ROOT / "src" / "Net.cpp"
FUNCTIONS = ("static void logScan(", "static uint8_t scanOrder(",
             "static bool tryJoin(", "void netBegin(")


def write_code(folder):
    """Write the functions under test to boot_code.inc in `folder`."""
    text = NET.read_text(encoding="utf-8")
    code = "\n".join(cut_function(text, start) for start in FUNCTIONS)
    (Path(folder) / "boot_code.inc").write_text(code, encoding="utf-8")


def main():
    """Run the cases; 0 when all of them passed."""
    arduinojson = os.environ.get("ARDUINOJSON")
    if not arduinojson:
        logger.error("set ARDUINOJSON to the folder with ArduinoJson.h")
        return 1
    cases = TESTS / "host_boot_join" / "boot_cases.cpp"
    return 0 if run_cases(arduinojson, cases, write_code) else 1


if __name__ == "__main__":
    sys.exit(main())
