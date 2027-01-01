#!/usr/bin/env python3
"""Turn the HTML pages into C headers for the firmware.

The web UI ships as a gzip-compressed byte array in PROGMEM and is served with
`Content-Encoding: gzip` (see handleRoot in src/WebPortal.cpp).

The settings page needs no command: edit src/webui.html, and every firmware
build makes its header in the build folder (extra_script.py). The header is
not in the repository, so two changes of the page never collide in it.

The page of the loader and the page /diag of the diagnostic firmware are
small and rarely change. Their headers are in the repository. After an edit
of src/loader/loader.html or src/web/diag.html run:

    python tools/gzip_webui.py

The header also gets {name}_ETAG, a short hash of the page source. The
panel sends it as the page's ETag, so a browser that already has this page
gets "304 Not Modified" instead of the whole page again.

Code used by more than one page lives in its own file under src/web/. A
page pulls it in with a line of its own:

    //@include web/sha256.js

The whole line is replaced with the file (path relative to src/) before
compression, so each page still ships as one self-contained file. Lines
of a <script> block that hold only a comment ("// ...") are left out of
the stored page.

A part of a page that belongs to one feature can be marked with two lines
of their own, in the comment style of the place (HTML, script or style):

    <!--@if USP_MINI_FUEL-->        //@if USP_MINI_FUEL        /*@if USP_MINI_FUEL*/
    ...                            ...                        ...
    <!--@endif-->                  //@endif                   /*@endif*/

The marker lines never reach the panel. A build that sets the flag to 0
(-D USP_MINI_FUEL=0 in platformio.ini) gets a page without that part
(docs/WEB_PAGE_PARTS.md). Parts cannot be nested.

Pages are compressed with Zopfli when the Python package "zopfli" is
installed (pip install zopfli). Zopfli writes ordinary gzip that every
browser reads, about 3 KB (4%) smaller than zlib at its best level, so the
firmware has more free flash (issue #86). Without the package the script
falls back to zlib from the Python standard library and says so; the page
works the same, only its bytes are larger. CI installs the package, so
the images it builds and measures use Zopfli.

Output is deterministic (gzip header mtime=0), so re-running without
changes leaves the header untouched on the same machine. Another
compressor (zlib instead of Zopfli, or zlib-ng) gives other bytes, so CI
runs `python tools/gzip_webui.py --check`, which compares what these
headers decompress to with their sources instead. It also reads the settings
page, so a wrong marker or script line in it is found as well.
"""

import argparse
import gzip
import hashlib
import pathlib
import re
import sys

from feature_list import with_dependents

try:
    # Optional: smaller gzip bytes, see compress()
    import zopfli.gzip as zopfli_gzip
except ImportError:
    zopfli_gzip = None

ROOT = pathlib.Path(__file__).resolve().parent.parent

# Each page: source, array name, what the array is
SETTINGS_PAGE = (
    "webui.html",
    "WEBUI_HTML_GZ",
    "Gzip-compressed single-page config UI, served from PROGMEM with\n"
    "// `Content-Encoding: gzip` by handleRoot in WebPortal.cpp.",
)
LOADER_PAGE = (
    "loader/loader.html",
    "LOADER_HTML_GZ",
    "Gzip-compressed upload page of the loader, served from PROGMEM with\n"
    "// `Content-Encoding: gzip` by src/loader/LoaderMain.cpp.",
)
DIAG_PAGE = (
    "web/diag.html",
    "DIAG_HTML_GZ",
    "Gzip-compressed page /diag of the diagnostic firmware (MiniDiag.h),\n"
    "// served from PROGMEM by handleDiagPage in WebPortal.cpp.",
)
# The headers of these pages, kept in the repository
LOADER_HEADER = "loader/loader_page.h"
DIAG_HEADER = "web/diag_page.h"
STORED_PAGES = ((LOADER_PAGE, LOADER_HEADER), (DIAG_PAGE, DIAG_HEADER))

# A line that pulls in a shared file, for example "//@include web/sha256.js".
INCLUDE = re.compile(rb"^[ \t]*//@include ([\w./-]+)[ \t]*$", re.MULTILINE)

# A plain script block: "<script>" without attributes, up to "</script>".
SCRIPT = re.compile(rb"(<script>)(.*?)(</script>)", re.DOTALL)

# A line of a script block that holds only a comment, such as
# "  // Fill the list". These lines explain the code to people and do
# nothing in the browser, so they are left out of the page the panel stores
# and sends: that saves about 8 KB of flash. A comment after code on the
# same line stays, and nothing outside script blocks is touched.
COMMENT_LINE = re.compile(rb"^[ \t]*//[^\n]*\n", re.MULTILINE)

# Script text that could make a line starting with "//" part of a string
# instead of a comment (a "*/" on such a line is checked as well, see
# script_without_comments()): a template string (`...`, which may span lines) or
# a line that ends with "\" (a string continued on the next line). The
# pages do not use either; if one appears, the build stops with a message
# instead of silently changing the text.
TEMPLATE = re.compile(rb"`")
CONTINUED = re.compile(rb"\\[ \t]*$")

# A line that starts or ends a part of one feature (see the notes at the
# top), for example "<!--@if USP_MINI_FUEL-->" or "//@endif". Group 1 is
# the flag name of a start line and empty for an end line.
PART_MARK = re.compile(
    rb"^[ \t]*(?:<!--|//|/\*)@(?:if ([A-Z][A-Z0-9_]*)|endif)(?:-->|\*/)?[ \t]*$"
)

# A feature that is off takes the features that need it along
# (with_dependents() of tools/feature_list.py). A page without the outage
# schedule also loses the Shelly card, the hint about today's totals and
# the home diagnostics, even when the build does not set their flags to 0:
# a firmware without the schedule has none of them. This is why the Power
# tab can hold these parts.

# Features that a build has only when it sets their flag to 1: the default
# in the code is 0, and so the page leaves their parts out as well.
DEFAULT_OFF = ("USP_MINI_AIDA64", "USP_MINI_ALERT_MAP", "USP_MINI_ALERT_RELAY")

# File name of the settings page of a build, in the folder that
# build_page() is given. Its parts are cut to the features of the build.
CUT_HEADER = "webui_cut.h"

HEADER = """\
// GENERATED FILE -- do not edit by hand.
// Produced by tools/gzip_webui.py from src/{src} (the source of truth).
// How to make it again: see the top of tools/gzip_webui.py.
//
// {what}
#pragma once
#include <Arduino.h>

static const uint8_t {name}[] PROGMEM = {{
"""


# Zopfli rounds of work per page. More rounds take longer and save only
# a few more bytes: on the settings page 15 rounds take about 1 s and
# 100 rounds save 34 B more in about 2.5 s.
ZOPFLI_ITERATIONS = 15
# What compress() uses, for the messages of this script and extra_script.py
COMPRESSOR = "zopfli" if zopfli_gzip else "zlib"
NO_ZOPFLI_NOTE = (
    "zopfli is not installed: the settings page is compressed with zlib "
    "and takes about 3 KB more flash (pip install zopfli)"
)


def compress(raw: bytes) -> bytes:
    """The gzip bytes of one page, the same on every run.

    Uses Zopfli when it is installed, otherwise zlib at its best level.
    Both write the gzip header with time 0, so an unchanged page gives
    unchanged bytes.
    """
    if zopfli_gzip is None:
        return gzip.compress(raw, compresslevel=9, mtime=0)
    return zopfli_gzip.compress(raw, numiterations=ZOPFLI_ITERATIONS)


def read_lf(path: pathlib.Path) -> bytes:
    """Read a file with LF line ends.

    The repo stores LF; a Windows checkout with core.autocrlf has CRLF.
    """
    return path.read_bytes().replace(b"\r\n", b"\n")


def source(src: str, off=frozenset(), *, minify=False) -> bytes:
    """The page as it is served.

    Its file with every include line filled in, the parts of the features
    named in `off` and of the parts that need them left out (see
    PART_MARK) and every comment-only script
    line left out (see COMMENT_LINE). With `off` empty the page keeps
    every part.
    """

    def include(match):
        # The file's last line end is dropped: the include line keeps its own.
        return read_lf(ROOT / "src" / match.group(1).decode()).rstrip(b"\n")

    page = INCLUDE.sub(include, read_lf(ROOT / "src" / src))
    page = without_parts(src, page, with_dependents(off))
    page = SCRIPT.sub(lambda m: m[1] + script_without_comments(src, m[2]) + m[3], page)
    if minify:
        from webui_minify import STYLE, minify_script, minify_style
        page = STYLE.sub(minify_style, SCRIPT.sub(minify_script, page))
    return page


def without_parts(src: str, page: bytes, off) -> bytes:
    """The page without its marker lines and without the parts in `off`.

    `off` holds flag names such as "USP_MINI_FUEL". The lines between
    "@if FLAG" and "@endif" stay when FLAG is not in `off`. Raises
    ValueError for a part inside a part, an "@endif" without its "@if"
    or an "@if" without its "@endif".
    """
    kept = []
    flag = None  # name of the open part, None outside a part
    for number, line in enumerate(page.split(b"\n"), 1):
        mark = PART_MARK.match(line)
        if not mark:
            if flag is None or flag not in off:
                kept.append(line)
            continue
        name = mark.group(1).decode() if mark.group(1) else None
        if (name is None) == (flag is None):
            what = "a part inside a part" if name else "@endif without @if"
            raise ValueError(f"{src}: line {number}: {what}")
        flag = name
    if flag is not None:
        raise ValueError(f"{src}: @if {flag} has no @endif")
    return b"\n".join(kept)


def page_flags(src: str) -> set:
    """Names of the flags that mark parts of a page, such as
    {"USP_MINI_FUEL"}."""
    page = INCLUDE.sub(
        lambda m: read_lf(ROOT / "src" / m.group(1).decode()),
        read_lf(ROOT / "src" / src),
    )
    return {
        m.group(1).decode()
        for m in (PART_MARK.match(line) for line in page.split(b"\n"))
        if m and m.group(1)
    }


def flags_off(defines, flags) -> set:
    """The flags of `flags` that a build turns off.

    `defines` is the build's list of macros as SCons keeps them
    (CPPDEFINES): "NAME", ("NAME", value) or ["NAME", value]. A flag is
    off when the build sets it to 0. The flags of DEFAULT_OFF are off
    unless the build sets them. Any other flag the build does not set
    keeps its part, as the full page does, unless it needs a flag that is
    off (with_dependents). A flag of `flags` set twice with different
    values raises ValueError: which one the
    compiler keeps is not something to rely on.
    """
    values = {}
    for item in defines:
        if isinstance(item, (tuple, list)):
            name, value = str(item[0]), str(item[1]) if len(item) > 1 else "1"
        else:
            name, _, value = str(item).partition("=")
            value = value or "1"
        if name in flags and values.get(name, value) != value:
            raise ValueError(f"{name} is set twice, to {values[name]} and to {value}")
        values[name] = value
    for name in DEFAULT_OFF:
        values.setdefault(name, "0")
    # Every flag at 0 counts here, also one that marks no part of the page:
    # a feature that needs it still loses its own part.
    off = {name for name, value in values.items() if value == "0"}
    return with_dependents(off) & set(flags)


def script_without_comments(src: str, script: bytes) -> bytes:
    """One script block without its comment-only lines.

    Raises ValueError when the block has text that could turn a line
    starting with "//" into part of a string (see TEMPLATE, CONTINUED).
    The check runs after the include lines are filled in, so shared
    files are checked too.
    """
    for number, line in enumerate(script.split(b"\n"), 1):
        if COMMENT_LINE.match(line + b"\n"):
            # Inside a /* ... */ block such a line may hold the block's
            # end ("// x */ code();"): removing it would turn the code
            # after it into a comment. Such a line stops the build.
            if b"*/" in line:
                raise ValueError(
                    f"{src}: script line {number} looks like a comment but "
                    f"holds the end of a /* ... */ block"
                )
            continue  # a comment line is removed anyway
        if TEMPLATE.search(line) or CONTINUED.search(line):
            raise ValueError(
                f"{src}: script line {number} has a template string or a "
                f"line continuation, which the comment removal does not "
                f"support: {line.strip()[:60].decode(errors='replace')}"
            )
    return COMMENT_LINE.sub(b"", script)


def etag(raw: bytes) -> str:
    """ETag value (with its quotes) for a page source: 16 hex digits of
    SHA-256."""
    return '"' + hashlib.sha256(raw).hexdigest()[:16] + '"'


def etag_line(name: str, raw: bytes) -> str:
    """C line that defines the ETag string of one page."""
    quoted = etag(raw).replace('"', '\\"')
    return f'#define {name}_ETAG "{quoted}"\n'


def check() -> int:
    """Return 0 when every stored header matches its source (bytes and ETag).

    Raises ValueError when the settings page has a wrong marker or script
    line. Its header is made by every build, so it cannot be out of date.
    """
    source(SETTINGS_PAGE[0])
    stale = 0
    for (src, name, _), header in STORED_PAGES:
        text = (ROOT / "src" / header).read_text(encoding="utf-8")
        body = text.split("PROGMEM = {", 1)[1]
        blob = bytes(int(b, 16) for b in re.findall(r"0x([0-9a-f]{2})", body))
        raw = source(src)
        if gzip.decompress(blob) == raw and etag_line(name, raw) in text:
            print(f"{header} matches {src}")
        else:
            print(f"{header} is out of date: run python tools/gzip_webui.py")
            stale = 1
    return stale


def header_text(src: str, name: str, what: str, raw: bytes) -> tuple:
    """The C header for one page and its gzip bytes.

    `raw` is the page as it is served (see source()).
    """
    blob = compress(raw)
    lines = [HEADER.format(src=src, what=what, name=name)]
    for i in range(0, len(blob), 16):
        chunk = blob[i : i + 16]
        lines.append("  " + ", ".join(f"0x{b:02x}" for b in chunk) + ",\n")
    lines.append("};\n")
    lines.append(f"static const size_t {name}_LEN = sizeof({name});\n")
    lines.append(etag_line(name, raw))
    return "".join(lines), blob


def page_header(out: pathlib.Path, off, *, minify=False) -> int:
    """Write the settings page without the parts in `off` to `out`.

    The file is written only when its text changes, so an unchanged page
    does not make the compiler run again. Returns the size of the gzip
    bytes.
    """
    src, name, what = SETTINGS_PAGE
    note = (f"{what}\n// Built without the parts of: "
            f"{', '.join(sorted(off)) or 'nothing'}.")
    text, blob = header_text(src, name, note, source(src, off, minify=minify))
    out.parent.mkdir(parents=True, exist_ok=True)
    if not out.exists() or out.read_text(encoding="utf-8") != text:
        out.write_text(text, encoding="utf-8", newline="\n")
    return len(blob)


def build_page(defines, folder: pathlib.Path, *, minify=False) -> set:
    """Make the settings page of one firmware build (see extra_script.py).

    `defines` are the build's macros (see flags_off()). The page without
    the parts of the flags that are off is written to `folder`/CUT_HEADER,
    and these flags are returned. The page is made again on every build, so
    an edit of the page, of an included file or of the flags is never missed.
    """
    off = flags_off(defines, page_flags(SETTINGS_PAGE[0]))
    page_header(pathlib.Path(folder) / CUT_HEADER, off, minify=minify)
    return off


def main() -> None:
    """Write the stored headers from their sources."""
    if zopfli_gzip is None:
        print(NO_ZOPFLI_NOTE)
    for (src, name, what), header in STORED_PAGES:
        raw = source(src)
        text, blob = header_text(src, name, what, raw)
        (ROOT / "src" / header).write_text(text, encoding="utf-8", newline="\n")
        print(
            f"{src}: {len(raw)} B -> gzip {len(blob)} B "
            f"({100 * len(blob) / len(raw):.1f}%, {COMPRESSOR}) -> {header}"
        )


def show_saving(off) -> int:
    """Print how many bytes the settings page saves without the parts in
    `off` and of the parts that need them (with_dependents); writes nothing.
    Returns 1 for an unknown flag name."""
    src = SETTINGS_PAGE[0]
    unknown = set(off) - page_flags(src)
    off = with_dependents(off)
    if unknown:
        print(f"{src} has no parts of: {', '.join(sorted(unknown))}")
        return 1
    full = len(compress(source(src)))
    cut = len(compress(source(src, off)))
    print(f"{src} ({COMPRESSOR}): gzip {full} B, without {', '.join(sorted(off))}: "
          f"{cut} B, saves {full - cut} B")
    return 0


def parse_args(argv):
    """Read the command line (see --help)."""
    parser = argparse.ArgumentParser(
        description="Rebuild src/loader/loader_page.h from loader.html and "
        "src/web/diag_page.h from diag.html. "
        "The settings page needs no command: every firmware build makes it.",
        epilog="Examples:  python tools/gzip_webui.py   |   "
        "python tools/gzip_webui.py --check   |   "
        "python tools/gzip_webui.py --off USP_MINI_FUEL --off USP_MINI_SHELLY",
    )
    parser.add_argument(
        "--check", action="store_true",
        help="only compare the stored headers with their sources (exit code "
        "1 when one is out of date) and look for wrong lines in the settings page",
    )
    parser.add_argument(
        "--off", action="append", default=[], metavar="FLAG",
        help="only show how many bytes the settings page saves without the "
        "parts of FLAG (may be given more than once); writes nothing",
    )
    return parser.parse_args(argv)


if __name__ == "__main__":
    args = parse_args(sys.argv[1:])
    if args.check:
        sys.exit(check())
    if args.off:
        sys.exit(show_saving(set(args.off)))
    main()
