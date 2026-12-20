#!/usr/bin/env python3
"""Measure optional Terser minification without changing generated headers."""
import argparse

import gzip_webui as web


from webui_minify import STYLE, minify_script, minify_style


def measure(src, off):
    """Compare compressed sizes for one page and feature selection."""
    raw = web.source(src, off)
    compact = web.SCRIPT.sub(minify_script, raw)
    before = len(web.compress(raw))
    after = len(web.compress(compact))
    css = STYLE.sub(minify_style, raw)
    both = STYLE.sub(minify_style, compact)
    sizes = {"baseline": before, "JS": after,
             "CSS": len(web.compress(css)), "combined": len(web.compress(both))}
    print(f"{src} {sorted(off)}")
    for name, size in sizes.items():
        print(f"  {name}: {size} B; saved {before-size} B")
    best = min(sizes, key=sizes.get)
    print(f"  best: {best}; saved {before-sizes[best]} B")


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
