#!/usr/bin/env python3
"""Check how a small HTTPS answer gets into its buffer (#482).

Kyiv alerts, weather, air quality and the firmware list are kept in a buffer
before they are read. The test cuts that code out of src/MiniClient.cpp,
unchanged, and builds it with a stand-in for the connection
(tests/host_body_buffer/). It checks that the text is right however the
bytes come, that the connection is asked for blocks and not for each byte,
and that an incomplete, silent or too long answer is refused in time.

Run: python3 tests/test_body_buffer.py (no device, no network).
"""
import subprocess
import sys
import tempfile
from pathlib import Path

from loguru import logger

from test_data_file_requests import ROOT, SOURCE, TESTS, cut_function
from test_esp32_client import cut_class

FOLDER = TESTS / "host_body_buffer"


def write_code(folder):
    """Write the code under test to buffer_code.inc in `folder`."""
    text = SOURCE.read_text(encoding="utf-8")
    parts = ["using Blocks=BlockReader<DeadlineClient>;",
             cut_function(text, "std::unique_ptr<Blocks> newBlocks("),
             cut_class(text, "class BodySink {"),
             cut_class(text, "class BufferSink final : public BodySink {")]
    (Path(folder) / "buffer_code.inc").write_text(
        "\n".join(parts), encoding="utf-8")


def main():
    """Build and run the cases; 0 when all of them passed."""
    with tempfile.TemporaryDirectory() as folder:
        write_code(folder)
        binary = Path(folder) / "cases"
        built = subprocess.run(
            ["g++", "-std=c++17", "-Wall", "-Wextra", "-I", folder,
             "-I", str(ROOT / "src"),
             str(FOLDER / "buffer_cases.cpp"), "-o", str(binary)],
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
