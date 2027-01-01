#!/usr/bin/env python3
"""Check the turns of the three sports files and the alert checks (#360).

Like test_data_file_requests.py, this test cuts the real functions out of
src/MiniClient.cpp, here the whole service loop, and builds them with a
stand-in for the download (tests/host_sports_schedule/schedule_cases.cpp).
With the calendar, the Formula 1 tables, the football and the fuel prices
all switched on it checks that:

1. a calendar that fails again and again does not hold up the other two
   files, also when these files get only one turn in 14 minutes;
2. an alert check is never later than an optional download may make it,
   and not late at all while memory is too low for optional downloads;
3. a download refused for lack of memory is not repeated at once;
4. without memory for a new table the old one stays;
5. when two alert checks in a row were not sent for lack of memory, the
   panel gives up the content of the files and asks for them again half an
   hour later; one such check alone changes nothing.

The clock and the memory are moved by hand: this is not a measurement on
the panel.

Run: ARDUINOJSON=<folder> python3 tests/test_sports_schedule.py
"""
import os
import sys
from pathlib import Path

from loguru import logger

from test_data_file_requests import SOURCE, TESTS, cut_function, run_cases

HELPERS = (
    "TrustRef dataFileRoots(",
    "__attribute__((noinline)) bool fetchDataFile(",
)
MEMBERS = (
    "Alert MiniClient::alert(",
    "Alert MiniClient::ownAlert(",
    "RegionalDisplay MiniClient::ownDisplay(",
    "uint32_t MiniClient::alertSilentMs(",
    "bool MiniClient::lowPriorityReady(",
    "bool MiniClient::spareResources(",
    "bool MiniClient::fitsBeforeAlert(",
    "TrustRef MiniClient::alertRoots(",
    "void MiniClient::finishAlert(",
    "void MiniClient::noteAlertServer(",
    "void MiniClient::alertServerChanged(",
    "waitingclients::Room MiniClient::alertRoom(",
    "USP_STEP void MiniClient::serviceKyivAlert(",
    "void MiniClient::serviceAlertCheck(",
    "void MiniClient::fuelNewest(",
    "int MiniClient::fuelShownFile(",
    "void MiniClient::setFuel(",
    "int MiniClient::fuelDue(",
    "USP_STEP void MiniClient::serviceFuel(",
    "void MiniClient::dropSports(",
    "void MiniClient::yieldSports(",
    "void MiniClient::forgetSports(",
    "void MiniClient::setSports(",
    "int MiniClient::sportsDue(",
    "bool MiniClient::readSportsFile(",
    "bool MiniClient::sportsAllGood(",
    "USP_STEP void MiniClient::serviceSports(",
    "USP_STEP uint8_t MiniClient::backgroundTurn(",
    "USP_STEP bool MiniClient::serviceLowPriority(",
    "void MiniClient::service(",
)


def write_code(folder):
    """Write the functions under test to schedule_code.inc in `folder`."""
    text = SOURCE.read_text(encoding="utf-8")
    parts = ["#define USP_STEP\nnamespace {\n"]
    parts += [cut_function(text, start) for start in HELPERS]
    parts.append("}\n")
    parts += [cut_function(text, start) for start in MEMBERS]
    (Path(folder) / "schedule_code.inc").write_text("\n".join(parts), encoding="utf-8")


def main():
    """Run the cases; 0 when all of them passed."""
    arduinojson = os.environ.get("ARDUINOJSON")
    if not arduinojson:
        logger.error("set ARDUINOJSON to the folder with ArduinoJson.h")
        return 1
    cases = TESTS / "host_sports_schedule" / "schedule_cases.cpp"
    return 0 if run_cases(arduinojson, cases, write_code) else 1


if __name__ == "__main__":
    sys.exit(main())
