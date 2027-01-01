#!/usr/bin/env python3
"""Check that every ESP32 build has the strict request limits (issue #95).

The ESP32 web server (arduino-esp32 3.3.13) bounds the request line, the
headers and multipart fields itself; platformio.ini makes those bounds as
strict as the ESP8266 rules in src/RequestRules.h (section
[esp32_request_limits]). This test reads platformio.ini and checks that
each ESP32 build (USP_BOARD_SDC2, _C2, _NMTV or _PRO) has every limit with
its value, and that no ESP8266 build has them (they would do nothing
there).

Run: python3 tests/test_esp32_request_limits.py (no device, no network).
"""
import sys

from test_fuel_boards import read_envs

ESP32_BOARDS = ("USP_BOARD_SDC2", "USP_BOARD_C2", "USP_BOARD_NMTV", "USP_BOARD_PRO",
                "USP_BOARD_RADAR360", "USP_BOARD_AMOLED216",
                "USP_BOARD_MUMA154", "USP_BOARD_STRIP349")
LIMITS = {
    "WEBSERVER_MAX_LINE_LEN=1024",     # as reqrules::kMaxLine
    "WEBSERVER_MAX_LINE_WAIT=2000",
    "WEBSERVER_MAX_HEADER_WAIT=2000",  # as reqrules::kHeaderMs
    "WEBSERVER_MAX_POST_ARG_LEN=1024",
    "WEBSERVER_MAX_POST_ARGS=8",
}


def is_esp32(flags):
    """True for a build of one of the ESP32 boards."""
    return any(board in flags or board + "=1" in flags for board in ESP32_BOARDS)


def check_limits(envs):
    """Return a problem for each build whose request limits are wrong."""
    errors = []
    for name, flags in sorted(envs.items()):
        if is_esp32(flags):
            errors += [f"{name}: missing -D {limit}" for limit in sorted(LIMITS - flags)]
        elif LIMITS & flags:
            errors.append(f"{name}: ESP8266 build with ESP32 request limits")
    if not any(is_esp32(flags) for flags in envs.values()):
        errors.append("no ESP32 build found in platformio.ini")
    return errors


def main():
    """Run the check; print each problem; exit 1 on any."""
    errors = check_limits(read_envs())
    for error in errors:
        print("FAILED:", error)
    print("FAILED" if errors else "all passed: every ESP32 build has the request limits")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
