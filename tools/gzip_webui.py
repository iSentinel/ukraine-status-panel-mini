#!/usr/bin/env python3
"""Regenerate src/webui.h from src/webui.html.

The web UI ships as a gzip-compressed byte array in PROGMEM and is served with
`Content-Encoding: gzip` (see handleRoot in src/WebPortal.cpp). src/webui.html
is the source of truth: edit it, then rerun:

    python tools/gzip_webui.py

The header also gets {name}_ETAG, a short hash of the page source. The
panel sends it as the page's ETag, so a browser that already has this page
gets "304 Not Modified" instead of the whole page again.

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
    ("webui.html", "webui.h", "WEBUI_HTML_GZ",
     "Gzip-compressed single-page config UI, served from PROGMEM with\n"
     "// `Content-Encoding: gzip` by handleRoot in WebPortal.cpp."),

]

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


def source(src: str) -> bytes:
    # The repo stores LF; a Windows checkout with core.autocrlf has CRLF.
    return (ROOT / "src" / src).read_bytes().replace(b"\r\n", b"\n")


def etag(raw: bytes) -> str:
    """ETag value (with its quotes) for a page source: 16 hex digits of SHA-256."""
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
            chunk = blob[i:i + 16]
            lines.append("  " + ", ".join(f"0x{b:02x}" for b in chunk) + ",\n")
        lines.append("};\n")
        lines.append(f"static const size_t {name}_LEN = sizeof({name});\n")
        lines.append(etag_line(name, raw))
        (ROOT / "src" / out).write_text("".join(lines), encoding="utf-8", newline="\n")
        print(f"{src}: {len(raw)} B -> gzip {len(blob)} B "
              f"({100 * len(blob) / len(raw):.1f}%) -> {out}")


if __name__ == "__main__":
    if sys.argv[1:] == ["--check"]:
        sys.exit(check())
    main()
