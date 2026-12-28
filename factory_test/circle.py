#!/usr/bin/env python3
"""Test a panel from the factory firmware to USP Mini and back, by itself.

For a SmallTV Ultra with the factory firmware V9.0.50 that has joined the
home Wi-Fi. Nobody types a network name or a password on the way:

    copy      save the whole flash (the test program must be running)
    prepare   make ReaderKey.h from that copy, before the program is built
    forward   factory firmware, loader, USP Mini; it must join the same
              Wi-Fi by itself, also after a restart
    back      USP Mini, test program, factory storage and firmware; the
              chip must hold no network, and the factory firmware must join
              by itself
    circle    forward, then back

The settings of USP Mini on the panel are lost. Read README.md in this
folder first.

Example:
    python3 factory_test/circle.py circle 192.168.1.50 --copy flash.bin \\
        --factory Ultra-V9.0.50.bin --loader loader.bin --reader reader.bin

Exit codes: 0 passed, 1 failed. Needs: Python 3.8+, requests, loguru,
littlefs-python.
"""

import argparse
import hashlib
import sys
import time
from pathlib import Path

import requests
from loguru import logger

import reader

FACTORY_VERSION = "Ultra-V9.0.50"
# The program file of that version: nothing else is ever put back.
FACTORY_MD5 = "a5fe50093ada3c2637225bbf306a62c3"
INSTALL_SECONDS = 600  # the loader joins, downloads and installs
RESTART_SECONDS = 180
PAUSE_SECONDS = 3
# Only our loader holds both: its network name and the list of releases.
LOADER_TEXTS = (b"USP-mini-Loader", b"latest.json")
# The files that each command needs.
FILES = {
    "copy": ("copy",),
    "prepare": ("copy",),
    "forward": ("loader",),
    "back": ("copy", "factory", "reader"),
    "circle": ("copy", "factory", "loader", "reader"),
}


def read_json(host, path):
    """Return the JSON object at this address, or {} without one."""
    try:
        answer = requests.get(f"http://{host}{path}", timeout=8)
        data = answer.json() if answer.ok else {}
    except (requests.RequestException, ValueError):
        return {}
    return data if isinstance(data, dict) else {}


def factory_runs(host):
    """True when the factory firmware answers."""
    return read_json(host, "/v.json").get("v") == FACTORY_VERSION


def reader_runs(host):
    """True when the test program answers."""
    return read_json(host, "/info").get("version") == "factory-reader"


def panel_status(host):
    """Return the status of USP Mini on the home Wi-Fi, or {}."""
    status = read_json(host, "/api/status")
    joined = status.get("mode") == "sta" and status.get("connected")
    return status if status.get("fw") == "USP Mini" and joined else {}


def wait_for(what, check, seconds):
    """Ask until check() is true; return its answer."""
    started = time.monotonic()
    while time.monotonic() - started < seconds:
        answer = check()
        if answer:
            waited = time.monotonic() - started
            logger.success("{} after {:.0f} s", what, waited)
            return answer
        time.sleep(PAUSE_SECONDS)
    raise RuntimeError(f"Not seen within {seconds} s: {what}")


def send_file(host, data, params=None):
    """Send a firmware file to the update page of any of the programs.

    A lost answer is no error: the panel may restart before it answers. The
    caller then waits for the next program, which is the real proof.
    """
    files = {"firmware": ("firmware.bin", data, "application/octet-stream")}
    try:
        answer = requests.post(
            f"http://{host}/update", params=params, files=files, timeout=180
        )
    except requests.RequestException as error:
        logger.warning("No answer to the file: {}",
                       reader.problem_text(error))
        return
    if not answer.ok:
        raise RuntimeError(f"File refused: {answer.status_code} {answer.text}")


def forward(host, files):
    """Install USP Mini over the factory firmware, without any typing."""
    if not factory_runs(host):
        raise RuntimeError(f"{FACTORY_VERSION} does not answer")
    logger.info("Sending the loader to the factory firmware")
    send_file(host, files["loader"])
    status = wait_for("USP Mini joined the Wi-Fi by itself",
                      lambda: panel_status(host), INSTALL_SECONDS)
    logger.info("Version {} {}", status.get("version"), status.get("variant"))
    requests.post(f"http://{host}/api/reboot", timeout=8).raise_for_status()
    wait_for("USP Mini joined again after a restart",
             lambda: panel_status(host).get("miniRestart") == "button",
             RESTART_SECONDS)


def back(host, files):
    """Put the factory storage and firmware back.

    A network left in the chip is a failure of the test, but it is reported
    only at the end: first the panel gets its factory firmware back.
    """
    if not reader_runs(host):  # it runs already after a broken run
        if not panel_status(host):
            raise RuntimeError("USP Mini does not answer")
        logger.info("Sending the test program to USP Mini")
        send_file(host, files["reader"])
        wait_for("The test program runs", lambda: reader_runs(host),
                 RESTART_SECONDS)
    network_left = reader.get_report(host)["chipHasName"]
    reader.restore_store(host, files["copy"])
    logger.info("Sending the factory firmware")
    digest = hashlib.sha256(files["factory"]).hexdigest()
    send_file(host, files["factory"], {"sha256": digest})
    wait_for("The factory firmware joined the Wi-Fi by itself",
             lambda: factory_runs(host), RESTART_SECONDS)
    if network_left:
        raise RuntimeError("USP Mini left a network in the chip")


def check_files(files):
    """Check that every file is what its option says."""
    loader = files.get("loader")
    if loader and not all(text in loader for text in LOADER_TEXTS):
        raise RuntimeError("--loader is not our loader")
    factory = files.get("factory")
    if factory and hashlib.md5(factory).hexdigest() != FACTORY_MD5:
        raise RuntimeError(f"--factory is not {FACTORY_VERSION}")
    if "reader" in files:
        reader.check_program(files["reader"], files["copy"])


def load_files(args):
    """Read and check every file before anything is sent to the panel."""
    files = {}
    for name in FILES[args.command]:
        path = getattr(args, name)
        if name == "copy":
            files[name] = reader.read_copy(path)
            continue
        files[name] = path.expanduser().read_bytes()
        if files[name][:1] != b"\xe9":
            raise RuntimeError(f"{path} is not a firmware file")
    check_files(files)
    return files


def run(args):
    """Run one command."""
    if args.command == "copy":
        reader.copy_flash(args.host, args.copy)
        return
    files = load_files(args)
    if args.command == "prepare":
        reader.write_key_file(files["copy"])
        return
    if args.command in ("forward", "circle"):
        forward(args.host, files)
    if args.command in ("back", "circle"):
        back(args.host, files)


def parse_args(argv=None):
    """Read the command line."""
    parser = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    parser.add_argument("command", choices=FILES)
    parser.add_argument("host", nargs="?", help="address of the panel")
    parser.add_argument("--copy", type=Path, help="copy of the whole flash")
    parser.add_argument("--factory", type=Path,
                        help=f"program file of {FACTORY_VERSION}")
    parser.add_argument("--loader", type=Path, help="our loader")
    parser.add_argument("--reader", type=Path, help="the test program")
    args = parser.parse_args(argv)
    if args.command != "prepare" and not args.host:
        parser.error("the address of the panel is missing")
    for name in FILES[args.command]:
        if not getattr(args, name):
            parser.error(f"--{name} is missing")
    return args


def main(argv=None):
    """Run one command; return the exit code."""
    args = parse_args(argv)
    try:
        run(args)
    except requests.RequestException as error:
        logger.error("FAILED: the panel, {}", reader.problem_text(error))
        return 1
    except (OSError, RuntimeError) as error:
        logger.error("FAILED: {}", error)
        return 1
    logger.success("PASSED: {}", args.command)
    return 0


if __name__ == "__main__":
    sys.exit(main())
