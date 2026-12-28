"""Talk to a panel that runs the test program "factory_reader".

The program (ReaderMain.cpp in this folder) gives the flash of the panel as
raw bytes and writes the storage of the factory firmware back. The commands
are in circle.py; README.md in this folder explains the test.
"""

import hashlib
import json
import os
import re
import secrets
from pathlib import Path

import requests
from loguru import logger

FLASH_SIZE = 0x400000
PART_SIZE = 0x10000
SECTOR_SIZE = 0x1000
# The storage of the factory firmware, as in ReaderMain.cpp.
STORE = slice(0x100000, 0x3FB000)
TRIES = 5
KEY_FILE = Path(__file__).with_name("ReaderKey.h")
# The factory firmware keeps the Wi-Fi in /config.json as
# {"a":"<name>","p":"<password>"}.
WIFI_RE = re.compile(rb'\{"a":("(?:[^"\\]|\\.)*"),"p":("(?:[^"\\]|\\.)*")\}')


def read_copy(path):
    """Return a copy of the whole flash, made by copy_flash()."""
    data = Path(path).expanduser().read_bytes()
    if len(data) != FLASH_SIZE:
        raise RuntimeError(f"{path} is not a copy of the whole flash")
    return data


def write_private(path, data):
    """Write a new file that only its owner can read."""
    flags = os.O_WRONLY | os.O_CREAT | os.O_EXCL
    with os.fdopen(os.open(path, flags, 0o600), "wb") as out:
        out.write(data)


def write_key_file(copy):
    """Make ReaderKey.h: a new key, and the Wi-Fi found in the copy.

    The panel needs the Wi-Fi inside the program on the way back: USP Mini
    has overwritten the factory storage and cleared the chip by then.
    """
    found = {match.groups() for match in WIFI_RE.finditer(copy[STORE])}
    if len(found) != 1:
        raise RuntimeError(f"{len(found)} Wi-Fi networks in the copy, not 1")
    name, password = (json.loads(text) for text in found.pop())
    if not name or not (name + password).isprintable():
        raise RuntimeError("The Wi-Fi in the copy cannot be used")
    lines = ["// Made by circle.py. Holds a password: never publish it."]
    values = {
        "KEY": secrets.token_hex(16), "NAME": name, "PASSWORD": password,
    }
    for title, value in values.items():
        # The quotes and the \ of a text are written alike in JSON and C++.
        text = json.dumps(value, ensure_ascii=False)
        lines.append(f"#define READER_{title} {text}")
    KEY_FILE.unlink(missing_ok=True)
    write_private(KEY_FILE, ("\n".join(lines) + "\n").encode())


def read_key():
    """Return the key that was built into the program."""
    text = KEY_FILE.read_text(encoding="utf-8")
    return re.search(r'READER_KEY "([^"]+)"', text)[1]


def get_report(host):
    """Return what the panel found; it holds no name and no password."""
    answer = requests.get(
        f"http://{host}/reader", params={"key": read_key()}, timeout=120
    )
    answer.raise_for_status()
    return answer.json()


def read_part(host, start):
    """Return one part of the flash; a broken answer is asked for again."""
    size = min(PART_SIZE, FLASH_SIZE - start)
    params = {"key": read_key(), "at": start, "len": size}
    for attempt in range(1, TRIES + 1):
        try:
            answer = requests.get(
                f"http://{host}/flash", params=params, timeout=30
            )
            answer.raise_for_status()
            if len(answer.content) == size:
                return answer.content
            problem = "short answer"
        except requests.RequestException as error:
            problem = type(error).__name__
        logger.warning("Part {:#x}, try {}: {}", start, attempt, problem)
    raise RuntimeError(f"Part {start:#x} cannot be read")


def copy_flash(host, target):
    """Save the whole flash. Every part is read twice and compared."""
    parts = []
    for start in range(0, FLASH_SIZE, PART_SIZE):
        first, second = read_part(host, start), read_part(host, start)
        if first != second:
            raise RuntimeError(f"Part {start:#x} differs between two readings")
        parts.append(first)
    data = b"".join(parts)
    check_store(host, data)
    write_private(Path(target).expanduser(), data)
    digest = hashlib.sha256(data).hexdigest()
    logger.info("Saved the flash, SHA-256 {}", digest)


def check_store(host, copy):
    """Compare the storage of the panel with a copy, by SHA-256."""
    wanted = hashlib.sha256(copy[STORE]).hexdigest()
    if get_report(host)["shaNow"] != wanted:
        raise RuntimeError("The storage of the panel differs from the copy")


def write_sector(host, start, data):
    """Write one sector of the storage; the panel reads it back itself."""
    params = {"key": read_key(), "at": start}
    headers = {"Content-Type": "text/plain"}
    for attempt in range(1, TRIES + 1):
        try:
            answer = requests.post(
                f"http://{host}/store", params=params, data=data.hex(),
                headers=headers, timeout=30,
            )
            if answer.ok and answer.text == "ok":
                return
            problem = answer.text
        except requests.RequestException as error:
            problem = type(error).__name__
        logger.warning("Sector {:#x}, try {}: {}", start, attempt, problem)
    raise RuntimeError(f"Sector {start:#x} cannot be written")


def restore_store(host, copy):
    """Make the storage of the panel the same as in the copy."""
    written = 0
    for part in range(STORE.start, STORE.stop, PART_SIZE):
        now = read_part(host, part)
        stop = min(part + PART_SIZE, STORE.stop)
        for start in range(part, stop, SECTOR_SIZE):
            wanted = copy[start:start + SECTOR_SIZE]
            if now[start - part:start - part + SECTOR_SIZE] != wanted:
                write_sector(host, start, wanted)
                written += 1
    check_store(host, copy)
    logger.info("Storage restored, {} sectors written", written)
