#!/usr/bin/env python3
"""Check the time limit of an HTTPS answer on the Ultra (#488).

Like test_esp32_client.py, this test cuts the real TLS client of the
ESP8266 out of src/MiniClient.cpp, unchanged, and builds it with a stand-in
for the core (tests/host_esp8266_client/). It checks that:

1. a header line that stops half-way, or comes too slowly, ends with the
   limit for the answer;
2. a line that is complete in the last moment is still read;
3. the next request of the same client waits for its answer again;
4. the client without TLS, for the Hub at home, ends in time too.

Run: python3 tests/test_esp8266_client.py (no device, no network).
"""
import subprocess
import sys
import tempfile
from pathlib import Path

from loguru import logger

from test_data_file_requests import ROOT, SOURCE, TESTS
from test_esp32_client import READER, STATE, cut_class

FOLDER = TESTS / "host_esp8266_client"
CLIENT = "class DeadlineClient final : public BearSSL::WiFiClientSecure {"
PLAIN = "class PlainDeadlineClient final : public TimedClient<WiFiClient> {"


def main():
    """Build and run the cases; 0 when all of them passed."""
    text = SOURCE.read_text(encoding="utf-8")
    with tempfile.TemporaryDirectory() as folder:
        (Path(folder) / "client_code.inc").write_text(
            "".join(cut_class(text, start)
                    for start in (STATE, READER, CLIENT, PLAIN)), encoding="utf-8")
        binary = Path(folder) / "cases"
        built = subprocess.run(
            ["g++", "-std=c++17", "-Wall", "-Wextra", "-I", folder,
             "-I", str(ROOT / "src"), "-I", str(FOLDER),
             str(FOLDER / "client_cases.cpp"), "-o", str(binary)],
            capture_output=True, text=True)
        if built.returncode:
            logger.error("the cases do not build:\n{}", built.stderr[-3000:])
            return 1
        result = subprocess.run([str(binary)], capture_output=True, text=True)
    output = (result.stdout + result.stderr).strip()
    if result.returncode:
        logger.error("a case failed:\n{}", output)
        return 1
    logger.info("{}", output)
    return 0


if __name__ == "__main__":
    sys.exit(main())
