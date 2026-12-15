#!/usr/bin/env python3
"""Estimate direct Xtensa call0 stack frames from demangled objdump text."""

import argparse
import json
import re
import sys

SYMBOL = re.compile(r"^([0-9a-f]+) <(.+)>:$")
INSN = re.compile(r"^\s*[0-9a-f]+:\s+[0-9a-f]+\s+(.+)$")
IMM = r"(-?(?:0x[0-9a-f]+|[0-9]+))"


def frame(instructions):
    """Recognize direct immediate or adjacent constant-register adjustment."""
    previous = None
    for instruction in instructions[:10]:
        text = instruction.strip()
        match = re.fullmatch(r"addi(?:\.n)?\s+a1,\s*a1,\s*" + IMM, text)
        if match and int(match[1], 0) < 0:
            return -int(match[1], 0)
        match = re.fullmatch(r"(sub|add)(?:\.n)?\s+a1,\s*a1,\s*(a\d+)", text)
        if match and previous and previous[0] == match[2]:
            delta = previous[1] * (-1 if match[1] == "sub" else 1)
            if delta < 0:
                return -delta
        match = re.fullmatch(r"movi(?:\.n)?\s+(a\d+),\s*" + IMM, text)
        previous = (match[1], int(match[2], 0)) if match else None
    return None


def scan(lines):
    """Keep only first-prologue estimates; never sum unknown call chains."""
    result = []
    symbol = None
    instructions = []
    for line in lines:
        match = SYMBOL.fullmatch(line.strip())
        if match:
            if symbol:
                save_frame(result, symbol, instructions)
            symbol = match.groups()
            instructions = []
        elif symbol and len(instructions) < 10:
            match = INSN.match(line)
            if match:
                instructions.append(match[1])
    if symbol:
        save_frame(result, symbol, instructions)
    return sorted(result, key=lambda row: -row["frame_bytes"])


def save_frame(result, symbol, instructions):
    """Append only recognized direct adjustments."""
    size = frame(instructions)
    if size is not None:
        result.append(
            dict(address=symbol[0], symbol=symbol[1], frame_bytes=size)
        )


def main():
    """Read disassembly from stdin; output conservative static estimates."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.parse_args()
    rows = scan(sys.stdin)
    if not rows:
        parser.exit(1, "FAIL: no recognized prologues\n")
    keys = (
        "MiniClient::service",
        "MiniMode::draw",
        "sendStatus",
        "statusPowerAdmission",
        "statusWeatherAdmission",
    )
    print(
        json.dumps(
            dict(
                method="direct immediate and adjacent movi/add or sub; "
                "not total call depth",
                recognized_frames=len(rows),
                top_frames=rows[:20],
                application_frames=[
                    r for r in rows if any(k in r["symbol"] for k in keys)
                ],
                hardware_qualified=False,
            ),
            indent=2,
        )
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
