#!/usr/bin/env python3
"""Save machine-readable firmware resource evidence for a CI build."""
import argparse
import json
import sys
from pathlib import Path

from check_image_size import slot_size, verdict
from compare_build_size import (
    ElfError, SizeMissing, build_sizes, changes, used_bytes,
)

TOP = 30


def largest(sizes):
    """Largest named symbols; sizes are not additive (aliases may overlap)."""
    return [{"name": name, "bytes": size} for name, size in
            sorted(sizes.items(), key=lambda x: (-x[1], x[0]))[:TOP]]


def snapshot(log_path, root, variant, commit):
    """Read checked build output and image/ELF without invoking a compiler."""
    log = log_path.read_text(encoding="utf-8", errors="replace")
    ram = used_bytes(log, "RAM")
    flash = used_bytes(log, "Flash")
    slot = slot_size(log)
    if not slot:
        raise SizeMissing("invalid flash slot")
    sizes = build_sizes(root, variant)
    data = {
        "commit": commit, "static_ram_bytes": ram, "linked_flash_bytes": flash,
        "bin_bytes": sizes["bin"], "slot_bytes": slot,
        "slot_free_bytes": slot - sizes["bin"],
        "slot_verdict": verdict(sizes["bin"], slot),
        "settings_gzip_bytes": sizes["page"],
        "sections_bytes": sizes["sections"],
        "largest_symbols": largest(sizes["symbols"]),
    }
    return data, sizes["symbols"]


def delta(new, base, new_symbols, base_symbols):
    """Report signed size changes, including removed and added symbols."""
    fields = ("static_ram_bytes", "linked_flash_bytes", "bin_bytes",
              "slot_bytes", "slot_free_bytes", "settings_gzip_bytes")
    result = {key: new[key] - base[key] if new[key] is not None
              and base[key] is not None else None for key in fields}
    result["sections_bytes"] = {
        name: change for name, (_, change) in
        changes(new["sections_bytes"], base["sections_bytes"]).items()}
    ordered = sorted(changes(new_symbols, base_symbols).items(),
                     key=lambda x: (-abs(x[1][1]), x[0]))[:TOP]
    result["largest_symbol_changes"] = [
        {"name": name, "bytes": size, "delta_bytes": change}
        for name, (size, change) in ordered]
    return result


def parse_args(argv):
    """Allow a baseline alone or a comparison with a complete base build."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--variant", required=True)
    parser.add_argument("--commit", required=True)
    parser.add_argument("--log", required=True, type=Path)
    parser.add_argument("--root", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--base-commit")
    parser.add_argument("--base-log", type=Path)
    parser.add_argument("--base-root", type=Path)
    args = parser.parse_args(argv)
    if bool(args.base_log) != bool(args.base_root) or (
            args.base_log and not args.base_commit):
        parser.error("base-log and base-root require each other and base-commit")
    return args


def main(argv=None):
    """Write a deterministic versioned report; missing evidence fails CI."""
    args = parse_args(argv)
    try:
        new, symbols = snapshot(args.log, args.root, args.variant, args.commit)
        report = {"schema_version": 1, "variant": args.variant, "current": new,
                  "comparison_status": "not_applicable", "base": None,
                  "delta": None}
        if args.base_log:
            base, base_symbols = snapshot(args.base_log, args.base_root,
                                          args.variant, args.base_commit)
            report.update(comparison_status="compared", base=base,
                          delta=delta(new, base, symbols, base_symbols))
        elif args.base_commit:
            report.update(comparison_status="new_variant",
                          base_commit=args.base_commit)
        args.output.write_text(json.dumps(report, sort_keys=True, indent=2)
                               + "\n", encoding="utf-8")
    except (OSError, SizeMissing, ElfError) as error:
        print(f"Cannot report {args.variant}: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
