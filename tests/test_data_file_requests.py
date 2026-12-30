#!/usr/bin/env python3
"""Check which certificates the fuel and sports requests load (#321).

src/MiniClient.cpp needs the chip's network libraries and does not build
on a computer. This test cuts the three functions it checks out of that
file, unchanged, and builds them with a stand-in for the download
(tests/host_data_files/data_file_cases.cpp). It checks that:

1. each fuel file and each sports file ask with ISRG Root X1 only;
2. after a chain that X1 cannot check, only the next request of the same
   source loads the full list, also when memory refuses that request;
3. the sources do not change each other's choice;
4. no source file switches the certificate check off;
5. the two fuel files share one growing pause (src/MiniSourceFails.h), and
   so do the three sports files.

Run: ARDUINOJSON=<folder> python3 tests/test_data_file_requests.py
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

from loguru import logger

ROOT = Path(__file__).resolve().parents[1]
TESTS = ROOT / "tests"
SOURCE = ROOT / "src" / "MiniClient.cpp"
CASES = TESTS / "host_data_files" / "data_file_cases.cpp"

# The first words of each function to cut out. It ends at the first line
# that is only a closing brace.
FUNCTIONS = (
    "const char* dataFileRoots(",
    "__attribute__((noinline)) bool fetchDataFile(",
    "void MiniClient::fuelNewest(",
    "int MiniClient::fuelShownFile(",
    "USP_STEP void MiniClient::serviceFuel(",
    "bool MiniClient::readSportsFile(",
    "bool MiniClient::sportsAllGood(",
    "USP_STEP void MiniClient::serviceSports(",
)
# Folders of header files; the stand-ins of the chip come first.
INCLUDES = (
    TESTS / "host_screen",
    TESTS / "host_settings",
    TESTS / "host_include",
    ROOT / "src",
)


def cut_function(text, start, end="\n}\n"):
    """Return the one function of `text` that begins with `start`.

    `end` is its last line; for a struct give "\\n};\\n".
    """
    if text.count("\n" + start) != 1:
        raise ValueError(f"not found once in {SOURCE.name}: {start}")
    begin = text.index("\n" + start) + 1
    return text[begin:text.index(end, begin) + len(end)]


def write_code(folder):
    """Write the functions under test to data_file_code.inc in `folder`.

    ARDUINO_ARCH_ESP8266 is set for them only: the choice of certificates
    exists on that chip, and the headers are built for the computer.
    """
    text = SOURCE.read_text(encoding="utf-8")
    parts = ["#define ARDUINO_ARCH_ESP8266 1\n#define USP_STEP\n"]
    # useShortDeadline() stands between other helpers; only its call is
    # needed here, the time limits have their own tests.
    parts.append("void useShortDeadline(FetchRequest&) {}\n")
    code = [cut_function(text, start) for start in FUNCTIONS]
    # The members of MiniClient belong outside the unnamed namespace.
    parts += [*code[:2], "}  // namespace\n", *code[2:], "namespace {\n"]
    parts.append("#undef ARDUINO_ARCH_ESP8266\n")
    (Path(folder) / "data_file_code.inc").write_text(
        "\n".join(parts), encoding="utf-8")


def run_cases(arduinojson, cases=CASES, write=write_code):
    """Build and run the cases; True when all of them passed.

    `write` puts the functions under test into the build folder. The test
    of the alert requests (test_alert_requests.py) gives its own two.
    """
    with tempfile.TemporaryDirectory() as folder:
        write(folder)
        binary = Path(folder) / "cases"
        command = ["g++", "-std=c++17", "-DUSP_MINI_SPORTS=1", "-I", folder]
        for path in (*INCLUDES, arduinojson):
            command += ["-I", str(path)]
        built = subprocess.run(
            command + [str(cases), "-o", str(binary)],
            capture_output=True, text=True)
        if built.returncode:
            logger.error("the cases do not build:\n{}", built.stderr[-3000:])
            return False
        result = subprocess.run([str(binary)], capture_output=True, text=True)
        output = (result.stdout + result.stderr).strip()
        if result.returncode:
            logger.error("a case failed:\n{}", output)
            return False
        logger.info("{}", output)
        return True


def certificates_always_checked():
    """True when no source file switches the certificate check off."""
    bad = [path.name for path in sorted((ROOT / "src").rglob("*"))
           if path.suffix in (".cpp", ".h")
           and "setInsecure" in path.read_text(encoding="utf-8")]
    if bad:
        logger.error("certificate check switched off in: {}", ", ".join(bad))
    return not bad


def main():
    """Run all checks; 0 when every one passed."""
    arduinojson = os.environ.get("ARDUINOJSON")
    if not arduinojson:
        logger.error("set ARDUINOJSON to the folder with ArduinoJson.h")
        return 1
    passed = [certificates_always_checked(), run_cases(arduinojson)]
    return 0 if all(passed) else 1


if __name__ == "__main__":
    sys.exit(main())
