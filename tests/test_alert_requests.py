#!/usr/bin/env python3
"""Check the requests to the alert servers (#307, #341).

Like test_data_file_requests.py, this test cuts the real functions out of
src/MiniClient.cpp and builds them with a stand-in for the download
(tests/host_alert_requests/alert_cases.cpp). It checks for the check of
Kyiv, the check of a region and the target list that:

1. they start with the short list (GTS WE1 and GTS Root R4; for Kyiv
   Digital GTS Root R1 together with the wish for its RSA certificate);
2. after a chain that the short list cannot check, the next request to the
   same server loads the full list and keeps it while it works, also when
   memory refuses a request in between;
3. the two servers do not change each other's choice, also after a change
   of the region;
4. the target list recovers by itself;
5. a request of the alert map that fails leaves the last good map and the
   owner's alert as they were (#341);
6. energy saving does not change the pause before the next request;
7. a region is asked from siren.pp.ua, and from NEPTUN after a failed
   check; the answer "not changed" keeps what the list before it said.
   Kyiv is asked from Kyiv Digital, and from siren.pp.ua after a failed
   check, which ends an alert only after a minute without one;
8. each check asks the web page for as much memory as it needs (#307);
9. the panel joins the network again when alert checks stay without
   an answer (#436);
10. the kinds of threats on the map come with the target list of the own
    alert, or with a request of their own that changes nothing about the
    own alert; a failed one keeps the last good kinds (#409);
11. the owner's own alert server (docs/ALERT_RELAY.md), whether it answers,
    stays silent or cannot be reached, changes neither these checks and
    their times nor the count of unanswered ones
    (tests/host_alert_requests/relay_cases.h).

Run: ARDUINOJSON=<folder> python3 tests/test_alert_requests.py
"""
import os
import sys
from pathlib import Path

from loguru import logger

from test_data_file_requests import ROOT, SOURCE, TESTS, cut_function, run_cases

FUNCTIONS = (
    "void MiniClient::setAlertRegion(",
    "void MiniClient::setAlertDistrict(",
    "void MiniClient::resetAlerts(",
    "uint8_t MiniClient::unplacedThreats(",
    "TrustRef MiniClient::alertRoots(",
    "void MiniClient::forgetTargets(",
    "void MiniClient::serviceTargets(",
    "void MiniClient::noteUnplaced(",
    "void MiniClient::finishAlert(",
    "void MiniClient::noteAlertServer(",
    "void MiniClient::alertServerChanged(",
    "void MiniClient::acceptKyivBackup(",
    "void MiniClient::acceptRegional(",
    "bool fetchRegional(",
    "void writeDayAgo(",
    "USP_STEP void MiniClient::serviceRegionalAlert(",
    "USP_STEP void MiniClient::serviceKyivAlert(",
    "waitingclients::Room MiniClient::alertRoom(",
    "void MiniClient::serviceAlertCheck(",
    "void MiniClient::setAlertMap(",
    "void MiniClient::noteAlertMap(",
    "bool MiniClient::alertMapDue(",
    "bool MiniClient::fitsBeforeAlert(",
    "USP_STEP void MiniClient::serviceAlertMap(",
    "bool MiniClient::targetsRecent(",
    "uint8_t MiniClient::threats(",
    "bool MiniClient::regionalReported(",
    "bool MiniClient::ownTargets(",
    "bool MiniClient::targetsDue(",
    "bool MiniClient::mapKindsDue(",
    "void MiniClient::setMapKinds(",
    "USP_STEP void MiniClient::serviceMapKinds(",
    "void MiniClient::finishMapKinds(",
    "RegionalDisplay MiniClient::ownDisplay(",
    "RegionalDisplay MiniClient::regionalDisplay(",
    "Alert MiniClient::alert(",
    "Alert MiniClient::ownAlert(",
    "bool MiniClient::lanStepFits(",
)
# The connection to the owner's own alert server: everything between its
# list of headers and the end of its namespace.
RELAY_SOURCE = ROOT / "src" / "MiniAlertRelay.cpp"
RELAY_START = "namespace uspmini {\n"
RELAY_END = "}  // namespace uspmini\n"


def write_code(folder):
    """Write the code under test to alert_code.inc and relay_code.inc.

    ARDUINO_ARCH_ESP8266 is set for them only: the choice of certificates
    exists on that chip, and the headers are built for the computer.
    """
    text = SOURCE.read_text(encoding="utf-8")
    code = [cut_function(text, start) for start in FUNCTIONS]
    head = "#define ARDUINO_ARCH_ESP8266 1\n#define USP_STEP\n"
    (Path(folder) / "alert_code.inc").write_text(
        "\n".join([head, *code, "#undef ARDUINO_ARCH_ESP8266\n"]),
        encoding="utf-8")
    relay = RELAY_SOURCE.read_text(encoding="utf-8")
    begin = relay.index(RELAY_START) + len(RELAY_START)
    (Path(folder) / "relay_code.inc").write_text(
        relay[begin:relay.index(RELAY_END)], encoding="utf-8")


def main():
    """Run the cases; 0 when all of them passed."""
    arduinojson = os.environ.get("ARDUINOJSON")
    if not arduinojson:
        logger.error("set ARDUINOJSON to the folder with ArduinoJson.h")
        return 1
    cases = TESTS / "host_alert_requests" / "alert_cases.cpp"
    return 0 if run_cases(arduinojson, cases, write_code) else 1


if __name__ == "__main__":
    sys.exit(main())
