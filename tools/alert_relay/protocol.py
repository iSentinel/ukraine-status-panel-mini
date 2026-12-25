"""The messages between the alert relay and a panel.

A panel connects over TCP and sends one request: which place it watches.
The relay then sends 32-byte frames: at once when the alert level of that
place changes, and every few seconds while nothing changes.

Request (8 bytes and the district; numbers are big-endian):
  "USPH", version (1 byte), length of the district key (1 byte),
  region number (2 bytes), district key in UTF-8 (0 to 47 bytes).

Frame (32 bytes):
  "USPA", version (1 byte), level (1 byte), 2 zero bytes,
  time of sending in milliseconds since 1970 (8 bytes),
  signature (16 bytes).

The signature is the first half of HMAC-SHA256 over the request and the
first 16 bytes of the frame. So a frame cannot be forged without the key,
and a frame for one place does not pass as a frame for another one.

src/MiniAlertRelay.h is the same protocol on the panel.
"""
import hashlib
import hmac
import secrets
import string
import struct
from enum import IntEnum

VERSION = 1
REQUEST_HEAD = struct.Struct(">4sBBH")
FRAME_BODY = struct.Struct(">4sBB2xQ")
REQUEST_MARK = b"USPH"
FRAME_MARK = b"USPA"
SIGNATURE_SIZE = 16
MAX_DISTRICT = 47
KEY_SIZE = 32
KEY_LETTERS = string.ascii_letters + string.digits


class Level(IntEnum):
    """What the relay knows about the place of a panel."""

    CLEAR = 0
    YELLOW = 1
    RED = 2
    UNKNOWN = 3   # no service answers: the panel must not rely on the relay


def new_key():
    """Return a new random key, 32 letters and digits."""
    return "".join(secrets.choice(KEY_LETTERS) for _ in range(KEY_SIZE))


def valid_key(key):
    """Return True for a key the panel accepts."""
    return len(key) == KEY_SIZE and all(c in KEY_LETTERS for c in key)


def read_request_head(head):
    """Return (region number, length of the district key) of a request.

    Raises ValueError when these are not the first bytes of a request.
    """
    mark, version, size, region = REQUEST_HEAD.unpack(head)
    if mark != REQUEST_MARK or version != VERSION or size > MAX_DISTRICT:
        raise ValueError("this is not a request of a panel")
    return region, size


def build_request(region, district=""):
    """Return the request a panel sends (for the check command and tests)."""
    name = district.encode("utf-8")
    return REQUEST_HEAD.pack(REQUEST_MARK, VERSION, len(name), region) + name


def sign(key, request, body):
    """Return the signature of the first part of a frame."""
    code = hmac.new(key.encode("ascii"), request + body, hashlib.sha256)
    return code.digest()[:SIGNATURE_SIZE]


def build_frame(key, request, level, time_ms):
    """Return one signed frame."""
    body = FRAME_BODY.pack(FRAME_MARK, VERSION, level, time_ms)
    return body + sign(key, request, body)


def read_frame(key, request, frame):
    """Return (level, time in ms) of a frame; ValueError when it is wrong."""
    body, signature = frame[:FRAME_BODY.size], frame[FRAME_BODY.size:]
    if not hmac.compare_digest(signature, sign(key, request, body)):
        raise ValueError("wrong signature: the keys differ")
    mark, version, level, time_ms = FRAME_BODY.unpack(body)
    if mark != FRAME_MARK or version != VERSION:
        raise ValueError("unknown version of the relay")
    return Level(level), time_ms
