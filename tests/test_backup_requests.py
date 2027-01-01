#!/usr/bin/env python3
"""Check that the parts of a backup schedule file belong together (PR 346).

The backup source of the outage schedule is read in up to three requests.
Like test_data_file_requests.py, this test cuts the real functions out of
src/MiniClient.cpp and builds them with a stand-in for the server
(tests/host_backup_requests/backup_cases.cpp). It checks that:

1. a 206 answer with another part of the file is refused;
2. the emergency mark, today and tomorrow always come from one version of
   the file, also when the file changes before any of the requests;
3. after such a change the parts are read again from the first one, once,
   and then the main source has its turn;
4. an answer without a version mark is refused;
5. a refused answer leaves the schedule on the screen as it was;
6. a good answer of the main source without a plan for today is no failure:
   the backup source gives the plan, and the next such answer keeps it;
7. "the operator has not published today's plan" is a good answer too.

Run: ARDUINOJSON=<folder> python3 tests/test_backup_requests.py
"""
import os
import sys
from pathlib import Path

from loguru import logger

from test_data_file_requests import SOURCE, TESTS, cut_function, run_cases

# Functions and one struct, in the order of the source file. The functions
# before the struct stand in the unnamed namespace there.
HELPERS = (
    "const char* partError(",
    "bool checkHeaders(",
    "TrustRef dataFileRoots(",
)
STRUCT = "struct PowerBackup {"
FUNCTIONS = (
    "bool MiniClient::acceptPower(",
    "USP_STEP static bool fetchBackupPart(",
    "USP_STEP static bool fetchBackupNote(",
    "USP_STEP static bool fetchBackupPlan(",
    "void MiniClient::serviceBackup(",
)


def write_code(folder):
    """Write the code under test to two files in `folder`.

    backup_types.inc has the helpers and the struct, backup_code.inc the
    requests, which need a PowerRuntime from the test in between.
    """
    text = SOURCE.read_text(encoding="utf-8")
    helpers = [cut_function(text, start) for start in HELPERS]
    struct = cut_function(text, STRUCT, end="\n};\n")
    requests = [cut_function(text, start) for start in FUNCTIONS]
    folder = Path(folder)
    (folder / "backup_types.inc").write_text(
        "\n".join([*helpers, "}  // namespace\n", struct]), encoding="utf-8")
    (folder / "backup_code.inc").write_text(
        "\n".join(["#define USP_STEP\n", *requests]), encoding="utf-8")


def main():
    """Run the cases; 0 when all of them passed."""
    arduinojson = os.environ.get("ARDUINOJSON")
    if not arduinojson:
        logger.error("set ARDUINOJSON to the folder with ArduinoJson.h")
        return 1
    cases = TESTS / "host_backup_requests" / "backup_cases.cpp"
    return 0 if run_cases(arduinojson, cases, write_code) else 1


if __name__ == "__main__":
    sys.exit(main())
