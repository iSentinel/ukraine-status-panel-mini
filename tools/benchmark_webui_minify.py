#!/usr/bin/env python3
"""Measure optional Terser minification without changing generated headers."""
import argparse
import subprocess
import re

import gzip_webui as web


def minify_script(match):
    """Use a real JS parser; preserve global names and disable mangling."""
    result = subprocess.run(
        ["terser", "--compress", "--ecma", "2020"],
        input=match[2], stdout=subprocess.PIPE, check=True,
    )
    if b"</script" in result.stdout.lower():
        raise ValueError("Minified script contains an HTML closing tag")
    return match[1] + result.stdout + match[3]


STYLE = re.compile(rb"(<style>)(.*?)(</style>)", re.DOTALL)


def minify_style(match):
    """Use the CSS parser CLI, without modifying source files."""
    result = subprocess.run(
        ["cleancss", "-O1"], input=match[2],
        stdout=subprocess.PIPE, check=True,
    )
    if b"</style" in result.stdout.lower():
        raise ValueError("Minified CSS contains an HTML closing tag")
    return match[1] + result.stdout + match[3]


def measure(src, off):
    """Compare compressed sizes for one page and feature selection."""
    raw = web.source(src, off)
    compact = web.SCRIPT.sub(minify_script, raw)
    before = len(web.compress(raw))
    after = len(web.compress(compact))
    css = STYLE.sub(minify_style, raw)
    both = STYLE.sub(minify_style, compact)
    print(f"CSS only: {len(web.compress(css))} B; combined: {len(web.compress(both))} B")
    print(f"{src} {sorted(off)}: {before} -> {after} B; saved {before-after} B")


def main():
    """Run read-only measurements with an installed Terser CLI."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--off", action="append", default=[])
    args = parser.parse_args()
    src = web.FILES[0][0]
    unknown = set(args.off) - web.page_flags(src)
    if unknown:
        parser.error(f"Unknown flags: {sorted(unknown)}")
    print(f"Compressor: {web.COMPRESSOR}")
    measure(src, set(args.off))
    if not args.off:
        measure(web.FILES[1][0], set())


if __name__ == "__main__":
    main()
