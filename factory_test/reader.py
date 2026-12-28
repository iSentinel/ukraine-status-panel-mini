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
from littlefs import LittleFS, LittleFSError, UserContext
from loguru import logger

FLASH_SIZE = 0x400000
PART_SIZE = 0x10000
SECTOR_SIZE = 0x1000
# The storage of the factory firmware, as in ReaderMain.cpp.
STORE = slice(0x100000, 0x3FB000)
TRIES = 5
KEY_FILE = Path(__file__).with_name("ReaderKey.h")
# The files in that storage: a LittleFS with blocks of 8192 bytes. The last
# sector of the storage does not belong to it.
FILES = slice(STORE.start, 0x3FA000)
BLOCK_SIZE = 0x2000
# The room for the Wi-Fi in ReaderMain.cpp, without the end mark.
NAME_BYTES, PASSWORD_BYTES = 32, 64


def problem_text(error):
    """Name a failed request in the log.

    The text of the error itself is never shown: it holds the address, and
    the key is a part of that.
    """
    if error.response is None:
        return type(error).__name__
    return f"HTTP {error.response.status_code}"


def digest_path(path):
    """The file next to a copy that holds its SHA-256."""
    return path.with_name(path.name + ".sha256")


def read_copy(path):
    """Return a copy of the whole flash that is still as it was saved."""
    path = Path(path).expanduser()
    data = path.read_bytes()
    if len(data) != FLASH_SIZE:
        raise RuntimeError(f"{path} is not a copy of the whole flash")
    saved = digest_path(path).read_text(encoding="utf-8").split()
    if saved[:1] != [hashlib.sha256(data).hexdigest()]:
        raise RuntimeError(f"{path} has changed since it was saved")
    return data


def write_private(path, data):
    """Write a new file that only its owner can read."""
    flags = os.O_WRONLY | os.O_CREAT | os.O_EXCL
    with os.fdopen(os.open(path, flags, 0o600), "wb") as out:
        out.write(data)


def read_config(copy):
    """Return /config.json of the factory firmware from a copy of the flash.

    The file is opened as the panel does it. A search in the raw bytes would
    also find older networks: changed files stay in the flash for a while.
    """
    files = bytearray(copy[FILES])
    storage = LittleFS(
        UserContext(buffer=files), mount=False, read_size=64, prog_size=64,
        cache_size=64, block_size=BLOCK_SIZE,
        block_count=len(files) // BLOCK_SIZE,
    )
    try:
        storage.mount()
        with storage.open("/config.json", "rb") as file:
            return json.loads(file.read())
    except (LittleFSError, OSError, ValueError):
        # The cause is left out: it could show a part of the file.
        raise RuntimeError("No readable /config.json in the copy") from None


def fits(value, size):
    """Tell whether this is a plain text of at most so many bytes."""
    return (isinstance(value, str) and value.isprintable()
            and len(value.encode()) <= size)


def find_wifi(copy):
    """Return name and password of the Wi-Fi in a copy of the flash."""
    config = read_config(copy)
    fields = config if isinstance(config, dict) else {}
    name, password = fields.get("a"), fields.get("p")
    # An open network has an empty password, but it must be in the file.
    if not name or not (fits(name, NAME_BYTES)
                        and fits(password, PASSWORD_BYTES)):
        raise RuntimeError("The Wi-Fi in the copy cannot be used")
    return name, password


def write_key_file(copy):
    """Make ReaderKey.h: a new key, and the Wi-Fi found in the copy.

    The panel needs the Wi-Fi inside the program on the way back: USP Mini
    has overwritten the factory storage and cleared the chip by then.
    """
    name, password = find_wifi(copy)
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
    found = re.search(r'READER_KEY "([^"]+)"', text)
    if not found:
        raise RuntimeError(f"No key in {KEY_FILE.name}")
    return found[1]


def check_program(image, copy):
    """Check that this is the test program, built for this copy and key."""
    texts = ("factory-reader", read_key(), *find_wifi(copy))
    if not all(text.encode() in image for text in texts):
        raise RuntimeError(
            "--reader is not the test program built with this ReaderKey.h "
            "and this copy"
        )


def get_report(host):
    """Return what the panel found; it holds no name and no password."""
    params = {"key": read_key()}
    try:
        answer = requests.get(
            f"http://{host}/reader", params=params, timeout=120
        )
        answer.raise_for_status()
        return answer.json()
    except requests.RequestException as error:
        raise RuntimeError(
            f"No report from the test program: {problem_text(error)}"
        ) from None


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
            problem = problem_text(error)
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
    target = Path(target).expanduser()
    write_private(target, data)
    digest = hashlib.sha256(data).hexdigest()
    digest_path(target).write_text(f"{digest}  {target.name}\n")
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
            problem = problem_text(error)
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
