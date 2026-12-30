#!/usr/bin/env python3
"""Check how failures of a small HTTPS answer are counted (#518, #539).

The test cuts fetch(), fetchBody() and the reader of small answers out of
src/MiniClient.cpp, unchanged, and builds them with a stand-in for the
connection and the real ArduinoJson (tests/host_fetch/small_cases.cpp).
It checks that:

1. a good answer counts nothing;
2. a cut answer, a broken JSON text and an error of the server are each
   counted once, at their own step;
3. missing memory of the panel is not counted as a bad answer, nothing is
   read then, and all memory is given back.

Run: ARDUINOJSON=<folder> python3 tests/test_fetch_small.py
"""
import os
import sys
from pathlib import Path

from loguru import logger

from test_data_file_requests import SOURCE, TESTS, cut_function, run_cases
from test_esp32_client import cut_class

FUNCTIONS = ("void noteLink(", "bool readBody(", "bool readAnswer(",
             "bool fetchBody(", "bool fetch(")


def write_code(folder):
    """Write the code under test to small_reader.inc and small_fetch.inc."""
    text = SOURCE.read_text(encoding="utf-8")
    reader = ["using Blocks=BlockReader<DeadlineClient>;",
              cut_function(text, "std::unique_ptr<Blocks> newBlocks("),
              cut_class(text, "class BodySink {"),
              cut_class(text, "class BufferSink final : public BodySink {")]
    fetch = [cut_function(text, start) for start in FUNCTIONS]
    for name, parts in (("reader", reader), ("fetch", fetch)):
        (Path(folder) / f"small_{name}.inc").write_text(
            "\n".join(parts), encoding="utf-8")


def main():
    """Run the cases; 0 when all of them passed."""
    arduinojson = os.environ.get("ARDUINOJSON")
    if not arduinojson:
        logger.error("set ARDUINOJSON to the folder with ArduinoJson.h")
        return 1
    cases = TESTS / "host_fetch" / "small_cases.cpp"
    return 0 if run_cases(arduinojson, cases, write_code) else 1


if __name__ == "__main__":
    sys.exit(main())
