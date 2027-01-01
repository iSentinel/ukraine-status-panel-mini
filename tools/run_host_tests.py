#!/usr/bin/env python3
"""Build and run every host test in tests/ on a computer.

Each tests/test_*.cpp is built with g++ and run; tests/test_*.py are run
with Python. A test that fails to build or run fails the whole run, and so
does an empty run. test_image_check.cpp is given the ESP8266 images and
the loader of the release folder (--images). test_update_check.cpp needs
the one-file ArduinoJson.h 7.4.3 (--arduinojson, the folder holding it);
the Python tests get that folder in the ARDUINOJSON environment variable
(test_screens.py builds the screen code, which needs it).

The release job (.github/workflows/release.yml) runs this before it
publishes anything.

Examples:
    python3 tools/run_host_tests.py --arduinojson /tmp/aj743 --images firmware/0.5.4
    python3 tools/run_host_tests.py --help

Needs: Python 3.8+, g++ with C++17, and the packages of
tests/requirements.txt (pip install -r tests/requirements.txt).
"""

import argparse
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

from loguru import logger

ROOT = Path(__file__).resolve().parent.parent
TESTS = ROOT / "tests"


def image_files(folder):
    """Select only the legacy panel images and our loader by exact filename."""
    if folder is None:
        return []
    version = r"(?:0|[1-9][0-9]{0,2})(?:\.(?:0|[1-9][0-9]{0,2})){2}"
    panel = re.compile(rf"usp-mini-{version}(?:-shelly|-nopower)?\.bin")
    loader = re.compile(rf"usp-mini-loader-{version}\.bin")
    return sorted(
        str(p)
        for p in Path(folder).glob("usp-mini-*.bin")
        if p.is_file()
        and not p.is_symlink()
        and (panel.fullmatch(p.name) or loader.fullmatch(p.name))
    )


# Tests that write /api/status parts (StatusJson.h), that build
# SunTimes.cpp or read text kept in flash (DigestAuth.h, the power totals
# labels) need the stand-ins for the Arduino headers in tests/host_include.
HOST_INCLUDE_TESTS = (
    "test_scan_response",
    "test_tls_pause",
    "test_network_search",
    "test_status_lows",
    "test_view_json",
    "test_alert_success",
    "test_alert_skip",
    "test_link_watch",
    "test_wifi_drops",
    "test_source_fails",
    "test_fail_steps",
    "test_place_sun",
    "test_brightness",
    "test_power_day_stats",
    "test_digest_auth",
    "test_fuel_status",
    "test_flash_text",
    "test_answer_limit",
    "test_alert_relay",
    "test_answer_limit_esp32",
    "test_angle_reduce",
    "test_map_views",
    "test_occupied",
)

# Tests that build the real settings code (Settings.cpp) or use String
# need fuller stand-ins: the chip and a file system kept in memory
# (tests/host_settings).
HOST_SETTINGS_TESTS = (
    "test_aida64_display",
    "test_screen_order",
    "test_own_screen",
    "test_loader_upload",
    "test_settings",
    "test_settings_reduced",
    "test_settings_average_off",
    "test_settings_diag_off",
    "test_settings_no_mqtt",
    "test_settings_aida64",
    "test_settings_alert_relay",
    "test_event_log",
    "test_meds",
    "test_news",
    "test_power_day_file",
    "test_mode_no_widgets",
    "test_history_service",
    "test_diag_service",
)

# Tests of code that uses the network library (lwIP) itself need the
# stand-in for its list of connections (tests/host_lwip).
HOST_LWIP_TESTS = ("test_closed_connections_lwip", "test_time_wait_guard")

# Tests of code that uses the PSA hash functions of the ESP32 libraries
# need the stand-in for them (tests/host_psa).
HOST_PSA_TESTS = ("test_sha256_esp32",)

# Tests of code that depends on how the compiler places calls: built with
# optimisation, like the firmware.
OPTIMISED_TESTS = ("test_keep_alive_guard",)

# One settings file handed between builds: written by the full settings
# test, saved again by the one without optional screens, checked by the
# full one (fileStep in tests/test_settings.cpp). So an update to a build
# without a screen and back keeps the owner's choice of screens.
SETTINGS_CHAIN = (
    ("test_settings", "write"),
    ("test_settings_reduced", "resave"),
    ("test_settings", "check"),
)


def run_cpp(source, out_dir, arduinojson, images):
    """Build one C++ test and run it; True when both worked."""
    binary = Path(out_dir) / source.stem
    command = [
        "g++",
        "-std=c++17",
        "-Wall",
        "-Wextra",
        "-I",
        str(ROOT / "src"),
    ]
    if source.stem in HOST_INCLUDE_TESTS:
        command += ["-I", str(TESTS / "host_include")]
    if source.stem in HOST_SETTINGS_TESTS:
        command += ["-I", str(TESTS / "host_settings")]
    if source.stem in HOST_LWIP_TESTS:
        command += ["-I", str(TESTS / "host_lwip")]
    if source.stem in HOST_PSA_TESTS:
        command += ["-I", str(TESTS / "host_psa")]
    if source.stem in OPTIMISED_TESTS:
        command.append("-O2")
    if arduinojson:
        command += ["-I", str(arduinojson)]
    built = subprocess.run(
        command + [str(source), "-o", str(binary)],
        capture_output=True,
        text=True,
    )
    if built.returncode:
        logger.error(
            "{} does not build:\n{}", source.name, built.stderr[-2000:]
        )
        return False
    args = images if source.stem == "test_image_check" else []
    if source.stem == "test_image_check" and not images:
        logger.error("test_image_check needs --images")
        return False
    result = subprocess.run(
        [str(binary), *args], cwd=ROOT, capture_output=True, text=True
    )
    if result.returncode:
        logger.error("{} failed:\n{}", source.name, result.stdout[-3000:])
        return False
    logger.info("{}: passed", source.name)
    return True


def run_settings_chain(out_dir):
    """Hand one settings file between the two settings test builds.

    Runs after run_cpp() built them into `out_dir`. True when every
    step passed.
    """
    path = Path(out_dir) / "settings_chain.json"
    for test, step in SETTINGS_CHAIN:
        binary = Path(out_dir) / test
        if not binary.is_file():
            logger.error("settings file chain: {} was not built", test)
            return False
        result = subprocess.run(
            [str(binary), step, str(path)], capture_output=True, text=True
        )
        if result.returncode:
            logger.error(
                "settings file chain, {} {}:\n{}", test, step, result.stdout[-2000:]
            )
            return False
    logger.info("settings file chain (full -> reduced -> full): passed")
    return True


def run_python(script, arduinojson):
    """Run one Python test; True when it passed.

    The test gets the folder with ArduinoJson.h in the ARDUINOJSON
    environment variable, as a full path: it runs in the project folder.
    """
    env = dict(os.environ, ARDUINOJSON=str(Path(arduinojson).resolve()))
    result = subprocess.run(
        [sys.executable, str(script)],
        cwd=ROOT,
        capture_output=True,
        text=True,
        env=env,
    )
    if result.returncode:
        logger.error(
            "{} failed:\n{}{}",
            script.name,
            result.stdout[-3000:],
            result.stderr[-1000:],
        )
        return False
    logger.info("{}: passed", script.name)
    return True


def main():
    """Run all host tests; exit with 1 when any fails or none ran."""
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument(
        "--arduinojson",
        type=Path,
        required=True,
        help="folder with ArduinoJson.h 7.4.3",
    )
    parser.add_argument(
        "--images", type=Path, help="release folder for test_image_check"
    )
    args = parser.parse_args()
    cpp = sorted(TESTS.glob("test_*.cpp"))
    py = sorted(TESTS.glob("test_*.py"))
    if not cpp and not py:
        logger.error("no tests found in {}", TESTS)
        sys.exit(1)
    images = image_files(args.images)
    with tempfile.TemporaryDirectory() as out_dir:
        results = [run_cpp(s, out_dir, args.arduinojson, images) for s in cpp]
        results.append(run_settings_chain(out_dir))
    results += [run_python(s, args.arduinojson) for s in py]
    failed = results.count(False)
    if failed:
        logger.error("{} of {} tests failed", failed, len(results))
        sys.exit(1)
    logger.success("all {} tests passed", len(results))


if __name__ == "__main__":
    main()
