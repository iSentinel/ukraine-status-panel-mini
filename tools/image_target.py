"""Decode the compiled USP Mini v1 target in the application data region."""

import struct

LAYOUTS = {
    "esp8266": "4m1m",
    "sdc2": "dual180",
    "c2": "dual180",
    "nmtv": "dual180",
    "pro": "dual220",
    "radar360": "dual500",
    "amoled216": "dual500",
    "muma154": "dual500",
    "strip349": "dual500",
    "strip349v1": "dual500",
}
FEATURES = {"": "S", "-noshelly": "N", "-nopower": "P"}


def expected(variant):
    """The identifier is independent of firmware release numbering."""
    board = variant.split("-")[0]
    return (
        f"@USP1:app:{board}:{LAYOUTS[board]}:{FEATURES[variant[len(board):]]}!"
    )


def check_target(data, variant):
    """Call after the core image verifier. Reject missing and ambiguous
    targets."""
    board = variant.split("-")[0]
    if board == "esp8266":
        region = memoryview(data)[4096:]
    else:
        end = 32 + struct.unpack_from("<I", data, 28)[0]
        region = memoryview(data)[288:end]
    raw = bytes(region)
    tag = expected(variant)
    if raw.count(b"@USP") != 1 or tag.encode("ascii") + b"\0" not in raw:
        raise ValueError(f"wrong or missing target, expected {tag}")
    return tag
