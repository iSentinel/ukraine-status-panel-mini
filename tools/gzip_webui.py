#!/usr/bin/env python3
"""Regenerate src/webui.h (and the loader page) from their HTML sources.

The web UI ships as a gzip-compressed byte array in PROGMEM and is served with
`Content-Encoding: gzip` (see handleRoot in src/WebPortal.cpp). src/webui.html
is the source of truth: edit it, then rerun:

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

Python 3 stdlib only. Output is deterministic (gzip header mtime=0), so
re-running without changes leaves the headers untouched on the same machine.
Another zlib build (zlib-ng, say) can compress to other bytes, so CI runs
`python tools/gzip_webui.py --check`, which compares what each header
decompresses to with its source instead.
"""

import gzip
import hashlib
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent

# source, generated header, array name, what the array is
FILES = [
    (
        "webui.html",
        "webui.h",
        "WEBUI_HTML_GZ",
        "Gzip-compressed single-page config UI, served from PROGMEM with\n"
        "// `Content-Encoding: gzip` by handleRoot in WebPortal.cpp.",
    ),
    (
        "loader/loader.html",
        "loader/loader_page.h",
        "LOADER_HTML_GZ",
        "Gzip-compressed upload page of the loader, served from PROGMEM with\n"
        "// `Content-Encoding: gzip` by src/loader/LoaderMain.cpp.",
    ),
]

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

HEADER = """\
// GENERATED FILE -- do not edit by hand.
// Produced by tools/gzip_webui.py from src/{src} (the source of truth).
// Regenerate after editing it:  python tools/gzip_webui.py
//
// {what}
#pragma once
#include <Arduino.h>

static const uint8_t {name}[] PROGMEM = {{
"""


def read_lf(path: pathlib.Path) -> bytes:
    """Read a file with LF line ends.

    The repo stores LF; a Windows checkout with core.autocrlf has CRLF.
    """
    return path.read_bytes().replace(b"\r\n", b"\n")


def source(src: str) -> bytes:
    """The page as it is served.

    Its file with every include line filled in and every comment-only
    script line left out (see COMMENT_LINE).
    """

    def include(match):
        # The file's last line end is dropped: the include line keeps its own.
        return read_lf(ROOT / "src" / match.group(1).decode()).rstrip(b"\n")

    page = INCLUDE.sub(include, read_lf(ROOT / "src" / src))
    return SCRIPT.sub(lambda m: m[1] + script_without_comments(src, m[2]) + m[3], page)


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
    """Return 0 when every header matches its source (page bytes and ETag)."""
    bad = 0
    for src, out, name, _ in FILES:
        text = (ROOT / "src" / out).read_text(encoding="utf-8")
        body = text.split("PROGMEM = {", 1)[1]
        blob = bytes(int(b, 16) for b in re.findall(r"0x([0-9a-f]{2})", body))
        raw = source(src)
        if gzip.decompress(blob) == raw and etag_line(name, raw) in text:
            print(f"{out} matches {src}")
        else:
            print(f"{out} is out of date: run python tools/gzip_webui.py")
            bad = 1
    return bad


def main() -> None:
    """Write every generated header from its source."""
    for src, out, name, what in FILES:
        raw = source(src)
        blob = gzip.compress(raw, compresslevel=9, mtime=0)
        lines = [HEADER.format(src=src, what=what, name=name)]
        for i in range(0, len(blob), 16):
            chunk = blob[i : i + 16]
            lines.append("  " + ", ".join(f"0x{b:02x}" for b in chunk) + ",\n")
        lines.append("};\n")
        lines.append(f"static const size_t {name}_LEN = sizeof({name});\n")
        lines.append(etag_line(name, raw))
        (ROOT / "src" / out).write_text(
            "".join(lines), encoding="utf-8", newline="\n"
        )
        print(
            f"{src}: {len(raw)} B -> gzip {len(blob)} B "
            f"({100 * len(blob) / len(raw):.1f}%) -> {out}"
        )


if __name__ == "__main__":
    if sys.argv[1:] == ["--check"]:
        sys.exit(check())
    main()
