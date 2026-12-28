#!/usr/bin/env python3
"""Check which client the Ultra's web page serves, and when (#330).

The test cuts the real rounds of the web page (PortalServer) out of
src/WebPortal.cpp and builds them with made-up connections and a made-up
clock (tests/host_portal_queue/queue_cases.cpp): as in a normal build and
as in a test build with USP_MINI_PORTAL_DIAG=1, which also notes why a
connection was closed. The cases cover a client whose first packets come
late, alone and while other clients arrive without a break.

Run: python3 tests/test_portal_queue.py
"""
import subprocess
import sys
import tempfile
from pathlib import Path

from loguru import logger

from test_data_file_requests import ROOT, TESTS, cut_function

PORTAL = ROOT / "src" / "WebPortal.cpp"
CASES = TESTS / "host_portal_queue" / "queue_cases.cpp"
# Only a test build has these.
DIAG_FUNCTIONS = (
    "static connends::End endOf(",
    "void PortalServer::noteEnd(",
)
FUNCTIONS = (
    "bool PortalServer::takeNextClient(",
    "void PortalServer::dropClient(",
    "void PortalServer::closeAside(",
    "void PortalServer::swapAside(",
    "bool PortalServer::takingLargeBody(",
    "void PortalServer::makeRoom(",
    "bool PortalServer::readRound(",
    "bool PortalServer::closeRound(",
    "void PortalServer::serve(",
)


def write_code(folder):
    """Write the functions under test to portal_code.inc in `folder`."""
    text = PORTAL.read_text(encoding="utf-8")
    parts = ["constexpr size_t kSmallBodyBytes = 1024;", "#if USP_MINI_PORTAL_DIAG"]
    parts += [cut_function(text, start) for start in DIAG_FUNCTIONS]
    parts.append("#endif")
    parts += [cut_function(text, start) for start in FUNCTIONS]
    (Path(folder) / "portal_code.inc").write_text("\n".join(parts), encoding="utf-8")


def run_build(folder, diag):
    """Build and run the cases with USP_MINI_PORTAL_DIAG=`diag`."""
    binary = Path(folder) / f"cases{diag}"
    for command in (["g++", "-std=c++17", "-Wall", "-Wextra", f"-DUSP_MINI_PORTAL_DIAG={diag}",
                     "-I", folder, "-I", str(ROOT / "src"), str(CASES), "-o", str(binary)],
                    [str(binary)]):
        result = subprocess.run(command, capture_output=True, text=True)
        if result.returncode:
            logger.error("{} failed:\n{}", command[0], (result.stdout + result.stderr)[-3000:])
            return False
    logger.info("{}", result.stdout.strip())
    return True


def main():
    """Run both builds; 0 when both passed."""
    with tempfile.TemporaryDirectory() as folder:
        write_code(folder)
        passed = [run_build(folder, diag) for diag in (0, 1)]
    return 0 if all(passed) else 1


if __name__ == "__main__":
    sys.exit(main())
