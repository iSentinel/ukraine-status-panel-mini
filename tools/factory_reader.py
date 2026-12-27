"""Copy the flash of a panel that runs the test program "factory_reader".

Test tool for issue 430 (see src/reader/ReaderMain.cpp). Examples:

    python tools/factory_reader.py 192.168.131.93 report
    python tools/factory_reader.py 192.168.131.93 copy ~/ultra-green-factory/flash.bin
    python tools/factory_reader.py 192.168.131.93 restore ~/ultra-green-factory/flash.bin
    python tools/factory_reader.py 192.168.131.93 install factory.bin

"copy" reads every part twice and compares, then compares the storage with
the SHA-256 that the panel computes itself. The copy holds the Wi-Fi
password: the file gets the mode 600 and must never be published. "restore"
writes the storage of such a copy back, only the sectors that differ.
"""

import argparse
import hashlib
import json
import os
import re
from pathlib import Path

import requests
from loguru import logger

FLASH_SIZE = 0x400000
PART_SIZE = 0x10000
SECTOR_SIZE = 0x1000
STORE = slice(0x100000, 0x3FB000)
TRIES = 5
KEY_FILE = Path(__file__).parents[1] / "src/reader/ReaderKey.h"


def read_key():
    """Return the key that was built into the program."""
    return re.search(r'READER_KEY "([^"]+)"', KEY_FILE.read_text())[1]


def get_report(host):
    """Return what the panel found; it holds no name and no password."""
    answer = requests.get(f"http://{host}/reader", params={"key": read_key()}, timeout=120)
    answer.raise_for_status()
    return answer.json()


def read_part(host, start):
    """Return one part of the flash; a broken answer is asked for again."""
    params = {"key": read_key(), "at": start, "len": PART_SIZE}
    for attempt in range(1, TRIES + 1):
        try:
            answer = requests.get(f"http://{host}/flash", params=params, timeout=30)
            answer.raise_for_status()
            if len(answer.content) == PART_SIZE:
                return answer.content
        except requests.RequestException as error:
            logger.warning("Part {:#x}, try {}: {}", start, attempt, type(error).__name__)
    raise SystemExit(f"Part {start:#x} cannot be read")


def copy_flash(host, target):
    """Save the whole flash to a file that only the owner can read."""
    parts = []
    for start in range(0, FLASH_SIZE, PART_SIZE):
        first, second = read_part(host, start), read_part(host, start)
        if first != second:
            raise SystemExit(f"Part {start:#x} differs between two readings")
        parts.append(first)
        if start % 0x80000 == 0:
            logger.info("{} of {} KB", start // 1024, FLASH_SIZE // 1024)
    data = b"".join(parts)
    if hashlib.sha256(data[STORE]).hexdigest() != get_report(host)["shaNow"]:
        raise SystemExit("The storage in the copy differs from the panel")
    with os.fdopen(os.open(target, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "wb") as out:
        out.write(data)
    logger.info("Saved {} bytes, SHA-256 {}", len(data), hashlib.sha256(data).hexdigest())


def write_sector(host, start, data):
    """Write one sector of the storage; the panel reads it back itself."""
    params = {"key": read_key(), "at": start}
    headers = {"Content-Type": "text/plain"}
    for attempt in range(1, TRIES + 1):
        try:
            answer = requests.post(
                f"http://{host}/store", params=params, data=data.hex(), headers=headers, timeout=30
            )
            if answer.ok and answer.text == "ok":
                return
            logger.warning("Sector {:#x}, try {}: {}", start, attempt, answer.text)
        except requests.RequestException as error:
            logger.warning("Sector {:#x}, try {}: {}", start, attempt, type(error).__name__)
    raise SystemExit(f"Sector {start:#x} cannot be written")


def restore_store(host, source):
    """Make the storage of the panel the same as in the copy."""
    copy = Path(source).expanduser().read_bytes()
    if len(copy) != FLASH_SIZE:
        raise SystemExit("This is not a copy of the whole flash")
    written = 0
    for part in range(STORE.start, STORE.stop, PART_SIZE):
        now = read_part(host, part)
        for start in range(part, min(part + PART_SIZE, STORE.stop), SECTOR_SIZE):
            wanted = copy[start:start + SECTOR_SIZE]
            if now[start - part:start - part + SECTOR_SIZE] != wanted:
                write_sector(host, start, wanted)
                written += 1
    if hashlib.sha256(copy[STORE]).hexdigest() != get_report(host)["shaNow"]:
        raise SystemExit("The storage still differs from the copy")
    logger.info("Wrote {} sectors, the storage is the same as in the copy", written)


def install(host, source):
    """Send a firmware file; the panel checks it before it installs it."""
    data = Path(source).read_bytes()
    answer = requests.post(
        f"http://{host}/update",
        params={"sha256": hashlib.sha256(data).hexdigest()},
        files={"firmware": ("firmware.bin", data)},
        timeout=120,
    )
    logger.info("The panel answered {} {}", answer.status_code, answer.text)


def main():
    """Read the command line and run one action."""
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("host", help="address of the panel")
    parser.add_argument("action", choices=("report", "copy", "restore", "install"))
    parser.add_argument("file", nargs="?", help="file to save (copy) or to send")
    args = parser.parse_args()
    if args.action != "report" and not args.file:
        parser.error("this action needs a file")
    if args.action == "report":
        print(json.dumps(get_report(args.host), indent=2))
    elif args.action == "copy":
        copy_flash(args.host, Path(args.file).expanduser())
    elif args.action == "restore":
        restore_store(args.host, args.file)
    else:
        install(args.host, args.file)


if __name__ == "__main__":
    main()
