#!/usr/bin/env python3
"""Check when the panel connects to AIDA64 on the PC (#483).

The test builds the real src/MiniAida64.cpp, unchanged, with stand-ins for
the rest of the panel (tests/host_aida64_service/). It checks that a short
loss of Wi-Fi or memory does not shorten the wait after a failed try, that
new settings and a connection with readings start without a wait, and that
the early return after an alert check is used up only by a real connection.

Run: python3 tests/test_aida64_service.py (no device, no network).
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from loguru import logger

TESTS = Path(__file__).resolve().parent
SOURCES = TESTS.parent / "src"
FOLDER = TESTS / "host_aida64_service"


def build(folder):
    """Build the cases in `folder`; return the finished g++ process."""
    # Copied next to each other, so that their includes find the stand-ins.
    for name in ("MiniAida64.cpp", "MiniAida64.h"):
        shutil.copy(SOURCES / name, folder)
    return subprocess.run(
        ["g++", "-std=c++17", "-Wall", "-Wextra", "-DUSP_MINI_AIDA64=1",
         "-I", folder, "-I", str(FOLDER), "-I", str(SOURCES),
         str(FOLDER / "service_cases.cpp"),
         str(Path(folder) / "MiniAida64.cpp"),
         "-o", str(Path(folder) / "cases")],
        capture_output=True, text=True)


def main():
    """Build and run the cases; 0 when all of them passed."""
    with tempfile.TemporaryDirectory() as folder:
        built = build(folder)
        if built.returncode:
            logger.error("the cases do not build:\n{}", built.stderr[-3000:])
            return 1
        result = subprocess.run([str(Path(folder) / "cases")],
                                capture_output=True, text=True)
    output = (result.stdout + result.stderr).strip()
    if result.returncode:
        logger.error("a case failed:\n{}", output)
        return 1
    logger.info("{}", output)
    return 0


if __name__ == "__main__":
    sys.exit(main())
