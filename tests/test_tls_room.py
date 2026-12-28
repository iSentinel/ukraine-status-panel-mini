#!/usr/bin/env python3
"""Check how much free memory a secure connection asks for (#307).

This test cuts the real admitTls() out of src/MiniClient.cpp and builds it
with a stand-in for the memory of the ESP8266
(tests/host_tls_room/room_cases.cpp). It checks that:

1. an alert check with the short certificate list starts with the 28,720 B
   that were free when the Ultra skipped one under load;
2. every other request asks for as much as before;
3. after the certificates are loaded the alert check itself needs 512 B
   less than all others, the target list and the alert map with the same
   certificates included; the checks lost on 27 December would have started.

Run: ARDUINOJSON=<folder> python3 tests/test_tls_room.py
"""
import os
import sys
from pathlib import Path

from loguru import logger

from test_data_file_requests import SOURCE, TESTS, cut_function, run_cases


def write_code(folder):
    """Write admitTls() to room_code.inc in `folder`."""
    text = SOURCE.read_text(encoding="utf-8")
    (Path(folder) / "room_code.inc").write_text(
        cut_function(text, "bool admitTls("), encoding="utf-8")


def main():
    """Run the cases; 0 when all of them passed."""
    arduinojson = os.environ.get("ARDUINOJSON")
    if not arduinojson:
        logger.error("set ARDUINOJSON to the folder with ArduinoJson.h")
        return 1
    cases = TESTS / "host_tls_room" / "room_cases.cpp"
    return 0 if run_cases(arduinojson, cases, write_code) else 1


if __name__ == "__main__":
    sys.exit(main())
