#!/usr/bin/env python3
"""Upload a firmware image to a Ukraine Status Panel Mini over Wi-Fi.

The script talks to the panel's own web page, the same way as the
"System -> Firmware update" button in the browser. It does three things:

1. Verifies an exact known application (a published file, or a test build
   allowed with --sha256), reads the panel status and checks
   that the firmware fits and that there is enough free memory to start
   the update.
2. Sends the firmware file (only after you confirm, or with --yes).
3. Waits for the panel to restart and prints the new version.

Example:
    python tools/ota_upload.py --host 192.168.1.50 \\
        --image firmware/0.6.2/usp-mini-0.6.2.bin

A build made on this computer:
    python tools/ota_upload.py --host 192.168.1.50 \\
        --image .pio/build/usp_mini_release/firmware.bin --sha256 <SHA-256>

Run with --help to see every option. The script needs the "requests"
and "loguru" packages:  pip install requests loguru
"""

import argparse
import struct
import sys
import time
from pathlib import Path

from check_app import identify, panel_check

import requests
from loguru import logger
from requests.auth import HTTPDigestAuth

# The panel keeps one flash sector (4096 bytes) in reserve during an update.
SECTOR_SIZE = 4096
# Below these numbers the panel itself refuses to start an update.
MIN_FREE_HEAP = 16000
MIN_FREE_BLOCK = 8192
# How long to wait for the panel to come back after the restart (seconds).
REBOOT_WAIT_SECONDS = 120
# Requests uses the connect timeout for socket writes as well. A small
# connect/read tuple can truncate a slow multipart upload on ESP8266.
UPLOAD_TIMEOUT_SECONDS = 180


def parse_args():
    """Read the command line options.

    Returns:
        argparse.Namespace: the options chosen by the user.
    """
    parser = argparse.ArgumentParser(
        description="Upload a firmware image to the panel over Wi-Fi."
    )
    parser.add_argument(
        "--host", required=True, help="panel address, for example 192.168.1.50"
    )
    parser.add_argument(
        "--image", required=True, type=Path, help="path to firmware.bin"
    )
    parser.add_argument(
        "--sha256",
        type=str.lower,
        help="accept a test build with exactly this SHA-256",
    )
    parser.add_argument(
        "--user", default="admin", help="web login name, if a password is set"
    )
    parser.add_argument(
        "--password",
        default="",
        help="web password; leave empty if none is set",
    )
    parser.add_argument(
        "--yes",
        action="store_true",
        help="do not ask for confirmation before upload",
    )
    parser.add_argument(
        "--check-only",
        action="store_true",
        help="only run the checks, do not upload",
    )
    return parser.parse_args()


def read_status(host, auth):
    """Fetch the panel status as a dictionary.

    Args:
        host: panel address.
        auth: login for the web page, or None.

    Returns:
        dict: the parsed /api/status answer.
    """
    answer = requests.get(
        f"http://{host}/api/status",
        auth=auth,
        timeout=8,
        allow_redirects=False,
    )
    if answer.status_code != 200:
        raise RuntimeError(f"status HTTP {answer.status_code}")
    answer.raise_for_status()
    return answer.json()


def check_image(path, allowed):
    """Verify exactly the bytes that will be sent.

    Args:
        path: the firmware file.
        allowed: SHA-256 of an accepted test build, or None.
    """
    data = path.read_bytes()
    app = identify(data, allowed)
    logger.info("App {} {} SHA256 {}", app.version, app.variant, app.sha256)
    return data, app


def check_panel(status, image_size):
    """Check free space and memory on the panel before the upload.

    Args:
        status: the /api/status answer.
        image_size: size of the new firmware in bytes.
    """
    logger.info(
        "Panel runs {} (uptime {} s)",
        status.get("version"),
        status.get("uptime"),
    )
    free_space = int(status.get("freeSketchBytes", 0))
    usable = (free_space - SECTOR_SIZE) // SECTOR_SIZE * SECTOR_SIZE
    if image_size > usable:
        raise RuntimeError(f"image does not fit: {image_size} > {usable} B")
    heap = int(status.get("heap", 0))
    block = int(status.get("maxblk", 0))
    if heap < MIN_FREE_HEAP or block < MIN_FREE_BLOCK:
        raise RuntimeError(
            f"not enough free memory: heap {heap}, "
            f"block {block}; reboot the panel and retry"
        )
    logger.info(
        "Checks passed: space {} B, heap {} B, block {} B", usable, heap, block
    )


def upload(host, auth, path, data):
    """Send the firmware to the panel.

    Args:
        host: panel address.
        auth: login for the web page, or None.
        path: firmware file path (used for the file name only).
        data: firmware content.
    """
    logger.info("Uploading... do not unplug the panel")
    files = {"firmware": (path.name, data, "application/octet-stream")}
    started = time.monotonic()
    try:
        answer = requests.post(
            f"http://{host}/update",
            files=files,
            auth=auth,
            timeout=UPLOAD_TIMEOUT_SECONDS,
            allow_redirects=False,
        )
    except requests.RequestException as exc:
        elapsed = time.monotonic() - started
        raise RuntimeError(
            f"Upload result unknown after {elapsed:.2f}s "
            f"({type(exc).__name__}). "
            "Check the running version before considering another upload."
        ) from exc
    logger.info("Upload response after {:.2f}s", time.monotonic() - started)
    logger.info(
        "Panel answered HTTP {}: {}", answer.status_code, answer.text.strip()
    )
    if answer.status_code != 200 or answer.text.strip() != "OK":
        raise RuntimeError("the panel refused the update")


def wait_for_panel(host, auth):
    """Wait until the panel answers again after its restart.

    Args:
        host: panel address.
        auth: login for the web page, or None.

    Returns:
        dict: the first status received after the restart.
    """
    time.sleep(10)
    deadline = time.monotonic() + REBOOT_WAIT_SECONDS
    while time.monotonic() < deadline:
        try:
            return read_status(host, auth)
        except requests.RequestException:
            time.sleep(5)
    raise RuntimeError("the panel did not come back; check the screen")


def main():
    """Run the checks, the upload and the final status check."""
    args = parse_args()
    # The panel uses HTTP digest login, so the password never travels as text.
    auth = HTTPDigestAuth(args.user, args.password) if args.password else None
    try:
        data, app = check_image(args.image, args.sha256)
        before = read_status(args.host, auth)
        panel_check(app, before)
        check_panel(before, len(data))
        if args.check_only:
            return 0
        if not args.yes and input("Upload now? [y/N] ").lower() != "y":
            logger.warning("Cancelled by user")
            return 1
        current = read_status(args.host, auth)
        panel_check(app, current)
        check_panel(current, len(data))
        if any(
            current.get(k) != before.get(k) for k in ("variant", "version")
        ):
            raise RuntimeError("panel changed during confirmation")
        upload(args.host, auth, args.image, data)
        status = wait_for_panel(args.host, auth)
        panel_check(app, status, after=True)
        logger.success("Panel reports {} {}", status["version"], app.variant)
        return 0
    except (
        OSError,
        ValueError,
        RuntimeError,
        TypeError,
        KeyError,
        struct.error,
        requests.RequestException,
    ) as error:
        logger.error("Stopped: {}", error)
        return 1


if __name__ == "__main__":
    sys.exit(main())
