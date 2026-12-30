#!/usr/bin/env python3
"""Check the time limits of a download on the ESP32 boards (#341).

src/MiniClient.cpp needs the chip's network library and does not build on
a computer. Like test_data_file_requests.py, this test cuts the real code
out of that file, unchanged: the lookup of a server's address and the two
clients of the ESP32, with TLS and without it. It builds them with a stand-in for the network
library (tests/host_esp32_client/). It checks that:

1. address, connection and TLS handshake share one time limit;
2. a late answer to an old lookup does not serve the next request;
3. a request without any time left does not start, nor does a handshake
   when the connection took all of it;
4. a header line that stops half-way, or comes too slowly, ends with the
   limit for the answer, and so does a request the server does not take;
5. the SvitloBot request, which has no TLS, uses the client whose time limit
   includes the lookup, so it cannot make an alert check late (#489).

Run: python3 tests/test_esp32_client.py (no device, no network).
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

from loguru import logger

from test_data_file_requests import ROOT, SOURCE, TESTS, cut_function

FOLDER = TESTS / "host_esp32_client"
# The first words of each part to cut out, and the line that ends it.
STATE = "struct DeadlineState {"
READER = "template <class Base>\nclass TimedClient : public Base {"
CLIENT = "class DeadlineClient final : public TimedClient<NetworkClientSecure> {"
PLAIN = "class PlainDeadlineClient final : public TimedClient<NetworkClient> {"
SVITLOBOT = "inline __attribute__((always_inline)) bool fetchSvitlobot("
# The time limits of the SvitloBot request.
SVITLOBOT_LIMITS = re.compile(
    r"^constexpr uint\d+_t kSvitlobot(?:TimeoutMs|WorstMs)=\d+;$", re.MULTILINE)
LOOKUP = "NameLookup<ip_addr_t> serverLookup;\n"
FUNCTIONS = (
    "void onAddress(",
    "esp_err_t askAddress(",
    "bool findAddress(",
)


def cut_class(text, start):
    """Return the one struct or class of `text` that begins with `start`."""
    if text.count("\n" + start) != 1:
        raise ValueError(f"not found once in {SOURCE.name}: {start}")
    begin = text.index("\n" + start) + 1
    return text[begin:text.index("\n};\n", begin) + 4]


def write_code(folder):
    """Write the code under test to client_code.inc in `folder`."""
    text = SOURCE.read_text(encoding="utf-8")
    parts = [cut_class(text, STATE), LOOKUP]
    parts += [cut_function(text, start) for start in FUNCTIONS]
    parts += SVITLOBOT_LIMITS.findall(text)
    parts += [cut_class(text, start) for start in (READER, CLIENT, PLAIN)]
    (Path(folder) / "client_code.inc").write_text(
        "\n".join(parts), encoding="utf-8")


def svitlobot_is_limited():
    """True when the SvitloBot request uses the client with a time limit."""
    code = cut_function(SOURCE.read_text(encoding="utf-8"), SVITLOBOT)
    return "PlainDeadlineClient client(" in code


def main():
    """Build and run the cases; 0 when all of them passed."""
    if not svitlobot_is_limited():
        logger.error("the SvitloBot request looks the address up without a limit")
        return 1
    with tempfile.TemporaryDirectory() as folder:
        write_code(folder)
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
