#!/usr/bin/env python3
"""Check what fetchBody() does with the answer of a server (#436, #439).

Like test_alert_requests.py, this test cuts the real functions out of
src/MiniClient.cpp and builds them with a stand-in for the connection
(tests/host_fetch/fetch_cases.cpp). It checks for 200, for 304 ("not
changed", new or too old), for no answer and for a body that breaks off
that:

1. exactly one GET is sent;
2. a 304 reads no body and is refused when the list is too old;
3. the record of the connection gets one note;
4. a failed request is counted once, at the step where it ended (#518);
5. the USP Hub at home is asked first, never for alerts, and the source
   itself when the Hub has no answer or does not say how old it is
   (docs/HUB.md).

And that the diagnostic firmware sends nothing (sendDiag()) when there is no
memory for the list of ciphers. The status 0 then keeps the report for the
next try (test_diag_service.cpp).

Run: ARDUINOJSON=<folder> python3 tests/test_fetch_body.py
"""
import os
import sys
from pathlib import Path

from loguru import logger

from test_data_file_requests import SOURCE, TESTS, cut_function, run_cases

FUNCTIONS = ("void noteLink(", "bool readAnswer(", "String hubUrl(",
             "bool fetchFromHub(", "bool fetchBody(",
             "int postDiag(", "__attribute__((noinline)) void sendDiag(")
# The check of the "Age" header, which each core keeps in its own way
AGE_CHECKS = {"age_esp8266.inc": "  bool ageOk(uint32_t limit) const {",
              "age_esp32.inc": "  bool ageOk(uint32_t limit) {"}


def write_code(folder):
    """Write the functions under test to *.inc files in `folder`."""
    text = SOURCE.read_text(encoding="utf-8")
    code = "\n".join(cut_function(text, start) for start in FUNCTIONS)
    (Path(folder) / "fetch_code.inc").write_text(code, encoding="utf-8")
    for name, start in AGE_CHECKS.items():
        check = cut_function(text, start, end="\n  }\n")
        (Path(folder) / name).write_text(check, encoding="utf-8")


def main():
    """Run the cases; 0 when all of them passed."""
    arduinojson = os.environ.get("ARDUINOJSON")
    if not arduinojson:
        logger.error("set ARDUINOJSON to the folder with ArduinoJson.h")
        return 1
    cases = TESTS / "host_fetch" / "fetch_cases.cpp"
    return 0 if run_cases(arduinojson, cases, write_code) else 1


if __name__ == "__main__":
    sys.exit(main())
