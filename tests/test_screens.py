#!/usr/bin/env python3
"""Screen picture test: every panel screen against its reference picture.

The real screen code of the firmware (src/MiniMode.cpp, src/Gfx.cpp and
the fonts) is built for this computer together with a stand-in panel and
stand-in services (tests/host_screen/) and the cases of
tests/screen_cases.cpp: the clock, weather, power, voltage, rates, fuel,
world clock and alert screens in different languages and settings, and
the start-up, setup and fault screens. Each case is drawn into a picture
of 240 x 240 points that must match tests/screens/<case>.png point by
point.

When a case fails, its pictures are kept in a folder that the log names:
<case>.png as drawn now and <case>.diff.png, the reference with the
different points in magenta. When a screen was changed on purpose, run
with --update, look at the new pictures in tests/screens/ and commit them
together with the change.

Examples:
    python3 tests/test_screens.py --arduinojson /tmp/aj743
    python3 tests/test_screens.py --arduinojson /tmp/aj743 clock-uk setup-qr
    python3 tests/test_screens.py --arduinojson /tmp/aj743 --update

The folder with ArduinoJson.h 7.4.3 can also be given in the ARDUINOJSON
environment variable (tools/run_host_tests.py gives it that way).

Needs: Python 3.8+, g++ with C++17, loguru (pip install loguru).
"""

import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

from loguru import logger

ROOT = Path(__file__).resolve().parent.parent
TESTS = ROOT / "tests"
REFERENCES = TESTS / "screens"   # the reference pictures: <case>.png
WIDTH = HEIGHT = 240             # the panel's size, see use_glass()
# Cases that must look exactly like another case, so they have no picture
# of their own: a message on the screen must give way to an alert at once,
# leaving no trace (issue 108, phase 3).
SAME_AS = {
    "notice-then-test-alert": "alert-test-uk",
    "notice-then-alert": "alert-kyiv-ballistic-uk",
    # A GPU temperature without a GPU load does not change the PC screen.
    "aida64-gpu-temp-only": "aida64-live",
    # The priority PC screen: the PC screen with fresh readings, also when
    # another screen is asked for; the clock without them; the alert first.
    "aida64-priority": "aida64-live",
    "aida64-priority-asked": "aida64-live",
    "aida64-priority-stale": "clock-uk",
    "aida64-priority-alert": "alert-kyiv-ballistic-uk",
    "aida64-priority-test-alert": "alert-test-uk",
    # A reminder waits until the alert is over.
    "events-reminder-alert": "alert-kyiv-ballistic-uk",
    "meds-reminder-alert": "alert-kyiv-ballistic-uk",
    "own-alert": "alert-kyiv-ballistic-uk",
    # Under an alert every colour theme gives way to the usual one.
    "theme-alert": "alert-kyiv-ballistic-uk",
    "theme-test-alert": "alert-test-uk",
    # The timer gives way to every alert and leaves nothing behind.
    "timer-alert": "alert-kyiv-ballistic-uk",
    "timer-then-alert": "alert-kyiv-ballistic-uk",
    "timer-test-alert": "alert-test-uk",
    "timer-over": "clock-uk",
    # A timer started again looks like one started for the first time.
    "timer-restart": "timer-uk",
    # Energy saving: the same clock at night, the usual one without a reason
    # to save, and alerts that look as always.
    "saving-night-clock": "saving-battery-clock-uk",
    "saving-battery-charged": "clock-uk",
    "saving-not-asked": "clock-uk",
    "saving-alert": "alert-kyiv-ballistic-uk",
    "saving-alert-footer": "alert-footer-on-clock",
    "saving-test-alert": "alert-test-uk",
    # A region that is free looks the same with the occupied territory on.
    "oblast-occupied-none-uk": "oblast-districts-uk",
    # The New Year look leaves no trace with the test alert or an unknown time.
    "new-year-test-alert": "alert-test-uk",
    "new-year-no-time": "clock-no-wifi-no-time",
}

# The cases, the stand-ins and the firmware code they draw with.
SOURCES = [
    TESTS / "screen_cases.cpp",
    TESTS / "host_screen" / "fake_world.cpp",
    TESTS / "host_screen" / "fake_client.cpp",
    TESTS / "host_screen" / "fake_input.cpp",
    TESTS / "host_screen" / "live_panel.cpp",
    ROOT / "src" / "MiniMode.cpp",
    ROOT / "src" / "MiniFunctions.cpp",
    ROOT / "src" / "MiniFuelFunction.cpp",
    ROOT / "src" / "MiniAlertMapDraw.cpp",
    ROOT / "src" / "MiniOblastDraw.cpp",
    ROOT / "src" / "MiniOccupied.cpp",
    ROOT / "src" / "MiniFont.cpp",
    ROOT / "src" / "MiniSmoothText.cpp",
    ROOT / "src" / "FrameCanvas.cpp",
    ROOT / "src" / "MiniLargeParts.cpp",
    ROOT / "src" / "MiniRound.cpp",
    ROOT / "src" / "MiniGlass.cpp",
    ROOT / "src" / "MiniStrip.cpp",
    ROOT / "src" / "MiniOutline.cpp",
    ROOT / "src" / "MiniCurtain.cpp", ROOT / "src" / "MiniSquare.cpp",
    ROOT / "src" / "MiniSquareDoses.cpp",
    ROOT / "src" / "MiniSquareParts.cpp",
    ROOT / "src" / "MiniSquareMap.cpp",
    ROOT / "src" / "MiniFlipFace.cpp",
    ROOT / "src" / "Gfx.cpp",
    ROOT / "src" / "SunTimes.cpp",
    ROOT / "src" / "Settings.cpp",
]

# Folders of header files, searched in this order: the stand-in panel
# comes first, then the stand-ins of the chip and its libraries.
INCLUDES = [
    TESTS / "host_screen",
    TESTS / "host_settings",
    TESTS / "host_include",
    ROOT / "src",
]

PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"


def file_headers(width, height):
    """The headers of the picture files of `width` x `height` points.

    Returns (PNG header: 8 bits a colour, RGB; PPM header; PPM file size).
    """
    ppm = b"P6\n%d %d\n255\n" % (width, height)
    png = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    return png, ppm, len(ppm) + width * height * 3


PNG_HEADER, PPM_HEADER, PPM_SIZE = file_headers(WIDTH, HEIGHT)


def use_glass(width, height, references):
    """Work with a panel of `width` x `height` points and its own references.

    tests/test_round_screens.py calls it before anything else.
    """
    global WIDTH, HEIGHT, REFERENCES, PNG_HEADER, PPM_HEADER, PPM_SIZE
    WIDTH, HEIGHT = width, height
    REFERENCES = references
    PNG_HEADER, PPM_HEADER, PPM_SIZE = file_headers(width, height)


def build(binary, arduinojson, flags=()):
    """Build the screen program into `binary`; True when it built.

    `flags` are more options for the compiler.

    The compiler's messages are shown only when the build fails: the
    firmware code gives a few harmless warnings on a computer.
    """
    # As in every release build: the kinds of targets of a region are read.
    command = ["g++", "-std=c++17", "-Wall", "-Wextra", "-DUSP_MINI_TARGETS=1",
               "-DUSP_MINI_AIDA64=1", "-DUSP_MINI_ALERT_MAP=1", *flags]
    for folder in INCLUDES + [arduinojson]:
        command += ["-I", str(folder)]
    command += [str(source) for source in SOURCES] + ["-o", str(binary)]
    built = subprocess.run(command, capture_output=True, text=True)
    if built.returncode:
        logger.error(
            "the screen program does not build:\n{}", built.stderr[-3000:]
        )
        return False
    return True


def draw(binary, folder, cases):
    """Draw `cases` (all when empty) into `folder`, one <case>.ppm each.

    True when every case was drawn and passed the check of drawing the
    whole screen again (tests/screen_cases.cpp explains that check).
    """
    result = subprocess.run(
        [str(binary), str(folder), *cases], capture_output=True, text=True
    )
    output = (result.stdout + result.stderr).strip()
    if result.returncode:
        logger.error("the screen program failed:\n{}", output[-3000:])
        return False
    logger.info("{}", output)   # "<n> cases drawn, 0 failed"
    return True


def ppm_rgb(data):
    """The RGB bytes of a picture that the screen program made."""
    if not data.startswith(PPM_HEADER) or len(data) != PPM_SIZE:
        raise ValueError("not a picture of the screen program")
    return data[len(PPM_HEADER):]


def read_ppm(path):
    """The RGB bytes of a picture file that the screen program wrote."""
    return ppm_rgb(path.read_bytes())


def png_chunk(kind, data):
    """One part of a PNG file: its length, kind, data and check sum."""
    body = kind + data
    return (
        struct.pack(">I", len(data)) + body
        + struct.pack(">I", zlib.crc32(body))
    )


def png_file(rgb):
    """The bytes of a PNG file with the RGB bytes of a picture."""
    stride = WIDTH * 3
    # Each row starts with 0: its points are stored as they are.
    rows = b"".join(
        b"\0" + rgb[y * stride:(y + 1) * stride] for y in range(HEIGHT)
    )
    return (
        PNG_SIGNATURE
        + png_chunk(b"IHDR", PNG_HEADER)
        + png_chunk(b"IDAT", zlib.compress(rows, 9))
        + png_chunk(b"IEND", b"")
    )


def write_png(path, rgb):
    """Write the RGB bytes of a picture as a PNG file."""
    path.write_bytes(png_file(rgb))


def png_chunks(data):
    """The (kind, data) parts of a PNG file, checked one by one.

    Each part must fit in the file and have the right check sum, the
    last one must be IEND, and nothing may follow it. Any damage gives a
    ValueError, so a broken reference never passes.
    """
    if not data.startswith(PNG_SIGNATURE):
        raise ValueError("not a PNG file")
    chunks, pos = [], len(PNG_SIGNATURE)
    while not chunks or chunks[-1][0] != b"IEND":
        if pos + 12 > len(data):
            raise ValueError("the file is cut short")
        length, kind = struct.unpack(">I4s", data[pos:pos + 8])
        end = pos + 12 + length   # length, kind, data and check sum
        if end > len(data):
            raise ValueError("the file is cut short")
        body = data[pos + 8:end - 4]
        if data[end - 4:end] != struct.pack(">I", zlib.crc32(kind + body)):
            raise ValueError(f"wrong check sum of the {kind!r} part")
        chunks.append((kind, body))
        pos = end
    if pos != len(data):
        raise ValueError("data after the end of the picture")
    return chunks


def read_png(path):
    """The RGB bytes of a PNG file that write_png() wrote.

    Only that kind of file is read; for any other (for example one saved
    again by a picture editor) or a damaged one a ValueError says so.
    """
    chunks = png_chunks(path.read_bytes())
    stride = WIDTH * 3 + 1
    size = stride * HEIGHT   # the unpacked rows
    # write_png() writes exactly these three parts, in this order.
    kinds = [kind for kind, _ in chunks]
    if kinds != [b"IHDR", b"IDAT", b"IEND"] or chunks[0][1] != PNG_HEADER \
            or chunks[2][1]:
        raise ValueError("not a picture of this panel written by this test")
    unpack = zlib.decompressobj()
    # One byte more than needed: a longer picture shows up as too long.
    rows = unpack.decompress(chunks[1][1], size + 1)
    # rows[0::stride] are the first bytes of the rows: 0 in our files.
    if (len(rows) != size or not unpack.eof or unpack.unused_data
            or any(rows[0::stride])):
        raise ValueError(
            "not a picture written by this test; make it again with --update"
        )
    return b"".join(
        rows[y * stride + 1:(y + 1) * stride] for y in range(HEIGHT)
    )


def different_points(a, b):
    """Numbers (y * WIDTH + x) of the points whose colours differ."""
    if a == b:
        return []
    return [
        i for i in range(WIDTH * HEIGHT)
        if a[3 * i:3 * i + 3] != b[3 * i:3 * i + 3]
    ]


def diff_picture(reference, points):
    """The reference three times darker, with `points` in magenta."""
    picture = bytearray(colour // 3 for colour in reference)
    for i in points:
        picture[3 * i:3 * i + 3] = b"\xff\x00\xff"
    return bytes(picture)


def compare(name, folder):
    """Compare the picture of case `name` with its reference.

    True when they are equal. When they differ, <case>.diff.png is
    written to `folder` to look at.
    """
    reference_path = REFERENCES / f"{SAME_AS.get(name, name)}.png"
    if not reference_path.is_file():
        logger.error("{}: no reference picture; make it with --update", name)
        return False
    try:
        reference = read_png(reference_path)
    except (ValueError, zlib.error) as error:
        logger.error("{}: cannot read {}: {}",
                     name, reference_path.name, error)
        return False
    points = different_points(read_ppm(folder / f"{name}.ppm"), reference)
    if not points:
        return True
    xs = [i % WIDTH for i in points]
    ys = [i // WIDTH for i in points]
    logger.error(
        "{}: {} points differ from the reference, "
        "between x={} y={} and x={} y={}",
        name, len(points), min(xs), min(ys), max(xs), max(ys),
    )
    write_png(folder / f"{name}.diff.png", diff_picture(reference, points))
    return False


def drawn_cases(folder):
    """Names of the cases whose pictures are in `folder`."""
    return sorted(
        p.name[:-len(".ppm")] for p in folder.glob("*.ppm")
        if not p.name.endswith(".repaint.ppm")
    )


def stale_references(names):
    """Reference pictures of cases that are not in `names` (all cases)."""
    return sorted(p for p in REFERENCES.glob("*.png") if p.stem not in names)


def check(names, folder, all_cases):
    """Compare every drawn case with its reference; True when all match.

    When all cases were drawn, a reference without a case fails too: its
    case was renamed or removed, and the picture would stay unchecked.
    """
    passed = [compare(name, folder) for name in names].count(True)
    stale = stale_references(names) if all_cases else []
    for path in stale:
        logger.error("{}: no case draws it; delete it or run --update",
                     path.name)
    if passed == len(names) and not stale:
        logger.success("{} screens match their reference pictures", passed)
        return True
    logger.error("{} of {} screens differ from their references",
                 len(names) - passed, len(names))
    return False


def update(names, folder, all_cases):
    """Write the drawn pictures as the new references.

    When all cases were drawn, references of cases that are gone are
    deleted.
    """
    REFERENCES.mkdir(exist_ok=True)
    for name in names:
        if name in SAME_AS:
            continue   # checked against the picture of the other case
        picture = read_ppm(folder / f"{name}.ppm")
        write_png(REFERENCES / f"{name}.png", picture)
    for path in stale_references(names) if all_cases else []:
        path.unlink()
        logger.info("deleted {}: no case draws it", path.name)
    logger.success("{} reference pictures written to {}",
                   len(names), REFERENCES)


def keep_pictures(folder):
    """Turn the drawn pictures in `folder` into PNG files, to look at."""
    for path in folder.glob("*.ppm"):
        write_png(path.with_suffix(".png"), read_ppm(path))
        path.unlink()
    logger.error(
        "the pictures are in {}: <case>.png as drawn now, <case>.diff.png "
        "the differences in magenta, <case>.repaint.png the screen drawn "
        "again whole",
        folder,
    )


def parse_args():
    """The command line options (see --help)."""
    parser = argparse.ArgumentParser(
        description=__doc__.split("\n")[0],
        epilog="The cases and their settings: tests/screen_cases.cpp.",
    )
    parser.add_argument(
        "--arduinojson",
        type=Path,
        default=os.environ.get("ARDUINOJSON"),
        help="folder with ArduinoJson.h 7.4.3 "
             "(default: the ARDUINOJSON environment variable)",
    )
    parser.add_argument(
        "--update",
        action="store_true",
        help="write the drawn pictures as the new references",
    )
    parser.add_argument(
        "cases", nargs="*", help="names of the cases to draw (default: all)"
    )
    args = parser.parse_args()
    if not args.arduinojson:
        parser.error("give the folder with ArduinoJson.h: --arduinojson "
                     "or the ARDUINOJSON environment variable")
    return args


def main():
    """Draw the screens and compare them (or update the references)."""
    args = parse_args()
    folder = Path(tempfile.mkdtemp(prefix="usp-screens-"))
    binary = folder / "screen_cases"
    ok = build(binary, args.arduinojson.resolve())
    ok = ok and draw(binary, folder, args.cases)
    names = drawn_cases(folder)
    if ok and args.update:
        update(names, folder, not args.cases)
    elif ok:
        ok = check(names, folder, not args.cases)
    if ok or not names:
        shutil.rmtree(folder)   # nothing to look at
    else:
        keep_pictures(folder)
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
