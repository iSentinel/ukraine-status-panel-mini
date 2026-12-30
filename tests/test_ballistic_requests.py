#!/usr/bin/env python3
"""Check the requests for the report of alerts.in.ua (#457).

Like test_alert_requests.py, this test cuts the real functions out of
src/MiniClient.cpp and builds them with a stand-in for the download
(tests/host_ballistic_requests/ballistic_cases.cpp). It checks that:

1. the report is asked for only during an alert in Kyiv, only while the
   request fits before the next alert check, and only with enough memory;
2. ballistic missiles over Kyiv are added to the causes of the alert, stay
   until it ends and end with it;
3. a failed request, a cut off report or one with another form changes
   neither the causes nor anything of the alert checks;
4. an unchanged report is asked for by its time ("If-Modified-Since");
5. on the ESP8266 only this request asks for the RSA certificate of the server
   and trusts the root of that certificate;
6. it neither offers nor changes the saved session of another server.

Run: ARDUINOJSON=<folder> python3 tests/test_ballistic_requests.py
"""
import os
import sys
from pathlib import Path

from loguru import logger

from test_data_file_requests import SOURCE, TESTS, cut_function, run_cases

REQUEST_FUNCTIONS = ("bool checkHeaders(", "void setupClient(")
CLIENT_FUNCTIONS = (
    "void MiniClient::setAlertRegion(",
    "void MiniClient::resetAlerts(",
    "uint8_t MiniClient::threats(",
    "bool MiniClient::fitsBeforeAlert(",
    "bool MiniClient::ballisticDue(",
    "USP_STEP void MiniClient::serviceBallistic(",
    "USP_STEP void MiniClient::serviceKyivAlert(",
)


def write_code(folder):
    """Write the functions under test to two files in `folder`."""
    text = SOURCE.read_text(encoding="utf-8")
    for name, functions in (("request_code.inc", REQUEST_FUNCTIONS),
                            ("client_code.inc", CLIENT_FUNCTIONS)):
        code = "\n".join(cut_function(text, start) for start in functions)
        (Path(folder) / name).write_text(code, encoding="utf-8")


def main():
    """Run the cases; 0 when all of them passed."""
    arduinojson = os.environ.get("ARDUINOJSON")
    if not arduinojson:
        logger.error("set ARDUINOJSON to the folder with ArduinoJson.h")
        return 1
    cases = TESTS / "host_ballistic_requests" / "ballistic_cases.cpp"
    return 0 if run_cases(arduinojson, cases, write_code) else 1


if __name__ == "__main__":
    sys.exit(main())
