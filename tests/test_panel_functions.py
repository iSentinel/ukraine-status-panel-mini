#!/usr/bin/env python3
"""Check the table of the optional functions (src/MiniFunctions.h, #568).

The real table, the real requests and the real status of the fuel prices
are built on the computer, with stand-ins for the download and for the
drawing (tests/host_functions/function_cases.cpp). It checks that:

1. a page finds its own row of the table and no other one;
2. a function whose screen is switched off asks for nothing, and one that
   is switched on asks once and then waits;
3. GET /api/status keeps the names, the order and the values that programs
   already read;
4. MiniClient.cpp looks at the table only in the turns of the free time
   between two alert checks, so a function cannot delay an alert check.

Run: ARDUINOJSON=<folder> python3 tests/test_panel_functions.py
"""
import os
import sys

from loguru import logger

from test_data_file_requests import SOURCE, TESTS, cut_function, run_cases

CASES = TESTS / "host_functions" / "function_cases.cpp"
# The only parts of MiniClient.cpp that may call a function: both run after
# the check that the next alert check is far enough away.
FREE_TIME = (
    "USP_STEP uint8_t MiniClient::backgroundTurn(",
    "USP_STEP bool MiniClient::serviceLowPriority(",
)


def no_code(_folder):
    """Write nothing: the cases include whole source files."""


def only_in_free_time():
    """True when the table is used only in the parts of FREE_TIME."""
    text = SOURCE.read_text(encoding="utf-8")
    inside = sum(cut_function(text, start).count("kPanelFunctions[")
                 for start in FREE_TIME)
    if inside and inside == text.count("kPanelFunctions["):
        return True
    logger.error("{} uses the table outside the free time", SOURCE.name)
    return False


def main():
    """Run all checks; 0 when every one passed."""
    arduinojson = os.environ.get("ARDUINOJSON")
    if not arduinojson:
        logger.error("set ARDUINOJSON to the folder with ArduinoJson.h")
        return 1
    passed = [only_in_free_time(), run_cases(arduinojson, CASES, no_code)]
    return 0 if all(passed) else 1


if __name__ == "__main__":
    sys.exit(main())
