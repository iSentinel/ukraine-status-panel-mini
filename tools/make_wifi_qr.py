#!/usr/bin/env python3
"""Print the QR code for joining an open Wi-Fi network as C code.

The panel shows a QR code on its screen so that a phone camera can join
the panel's own open network (the setup network of the firmware and the
network of the loader). The panel has no QR generator of its own: the code
is made once with this script and pasted into src/MiniSetup.h as a table of
29 numbers, one number per row of the code, the leftmost dot in bit 28.

The text inside the code is the standard Wi-Fi form
"WIFI:T:nopass;S:<network name>;;" that phone cameras understand. The code
is version 3 (29 x 29 dots) with medium error correction, so the network
name may be up to about 25 characters long.

With --check the script also reads the drawn code back with OpenCV (a
separate QR reader) and stops with an error if the text differs.

Needs:   pip install qrcode loguru   (and opencv-python-headless for --check)

Examples:
    python tools/make_wifi_qr.py USP-mini-Loader
    python tools/make_wifi_qr.py USP-mini-Setup --check
"""

import argparse
import sys

import qrcode
from loguru import logger

SIZE = 29  # dots per side of a version 3 code
SCALE = 4  # pixels per dot in the --check picture, as on the panel
QUIET = 4  # empty dots around the code, as the panel draws it


def parse_args():
    """Read the command line options.

    Returns:
        argparse.Namespace: the network name and the --check flag.
    """
    parser = argparse.ArgumentParser(
        description="Print the Wi-Fi QR code of an open network as C rows."
    )
    parser.add_argument("ssid", help="name of the open Wi-Fi network")
    parser.add_argument(
        "--check",
        action="store_true",
        help="read the code back with OpenCV to be sure",
    )
    return parser.parse_args()


def make_matrix(text):
    """Make the QR dots for the text.

    Returns:
        list[list[bool]]: SIZE rows of SIZE dots, True for a black dot.
    """
    code = qrcode.QRCode(
        version=3, border=0, error_correction=qrcode.constants.ERROR_CORRECT_M
    )
    code.add_data(text)
    code.make(fit=False)  # stop with an error if the text is too long
    matrix = code.get_matrix()
    if len(matrix) != SIZE:
        sys.exit(f"unexpected QR size {len(matrix)}")
    return matrix


def rows_as_numbers(matrix):
    """Pack each row into one number, the leftmost dot in the highest bit."""
    numbers = []
    for row in matrix:
        value = 0
        for dot in row:
            value = (value << 1) | int(dot)
        numbers.append(value)
    return numbers


def read_back(matrix):
    """Draw the code as a picture and decode it with OpenCV.

    Returns:
        str: the text that OpenCV found ("" when nothing was found).
    """
    import cv2  # only needed for --check
    import numpy as np

    side = (SIZE + 2 * QUIET) * SCALE
    picture = np.full((side, side), 255, dtype=np.uint8)
    for y, row in enumerate(matrix):
        for x, dot in enumerate(row):
            if dot:
                top, left = (y + QUIET) * SCALE, (x + QUIET) * SCALE
                picture[top : top + SCALE, left : left + SCALE] = 0
    text, _, _ = cv2.QRCodeDetector().detectAndDecode(picture)
    return text


def print_c_rows(text, numbers):
    """Print the rows in the layout used by src/MiniSetup.h."""
    print(f"// QR version 3, ECC M, byte payload {text}")
    print("// Made with tools/make_wifi_qr.py.")
    for start in range(0, SIZE, 5):
        part = numbers[start : start + 5]
        print(
            ",".join(f"0x{n:08x}u" for n in part)
            + ("," if start + 5 < SIZE else "")
        )


def main():
    """Make the code, check it if asked, and print it."""
    args = parse_args()
    text = f"WIFI:T:nopass;S:{args.ssid};;"
    matrix = make_matrix(text)
    if args.check:
        found = read_back(matrix)
        if found != text:
            sys.exit(f"OpenCV read {found!r}, expected {text!r}")
        logger.success("OpenCV reads the code back as {}", text)
    print_c_rows(text, rows_as_numbers(matrix))


if __name__ == "__main__":
    main()
