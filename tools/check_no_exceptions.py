#!/usr/bin/env python3
"""Check a built program that must not have C++ exceptions (SDC2).

The SDC2 builds leave exceptions out to save room (docs/BUILD.md). The
settings alone do not prove it: the ESP-IDF libraries must really have been
built again, and src/NothrowNew.cpp must really be in use. So this looks
at the finished program, firmware.elf:

1. it has no tables for exceptions;
2. new (std::nothrow) asks malloc() directly. The version of the C++
   library calls the ordinary new, which restarts the panel when there is
   no memory;
3. it has no new (std::nothrow) with a wish for alignment: that one is not
   in src/NothrowNew.cpp and would restart the panel too;
4. delete gives the memory back to free(), the partner of malloc().

Usage:
    python3 tools/check_no_exceptions.py \\
        --elf .pio/build/usp_mini_sdc2_noshelly/firmware.elf \\
        --objdump <path of riscv32-esp-elf-objdump>

Exit code: 0 when all is good, 1 when a check failed, 2 when the check
could not run. Needs: loguru (pip install loguru).
"""
import argparse
import re
import subprocess
import sys
from pathlib import Path

from loguru import logger

from elf_sizes import ElfError, read_elf

# Sections that only a program with exceptions has.
EXCEPTION_TABLES = (".eh_frame", ".gcc_except_table")

# Compiler name of a function: the function it must hand the work to.
MEMORY_FUNCTIONS = {
    "_ZnwjRKSt9nothrow_t": "malloc",  # new (std::nothrow) T
    "_ZnajRKSt9nothrow_t": "malloc",  # new (std::nothrow) T[n]
    "_ZdlPv": "free",                 # delete
}

# Part of the compiler name of every new (std::nothrow) with alignment.
ALIGNED_NOTHROW = "St11align_val_tRKSt9nothrow_t"

# "42033770 <name>:" starts a function in the output of objdump -d.
FUNCTION_START = re.compile(r"^[0-9a-f]+ <(.+)>:$")
# "... <name>" at the end of a line is the place a jump or call goes to.
# "<name+0x4>", a place inside a function, is not wanted.
TARGET = re.compile(r"<([^<>+]+)>$")


def jump_targets(disassembly):
    """Return {function: names it jumps to or calls, in order}."""
    functions, current = {}, []
    for line in disassembly.splitlines():
        start = FUNCTION_START.match(line)
        if start:
            current = functions.setdefault(start.group(1), [])
            continue
        target = TARGET.search(line)
        if target:
            current.append(target.group(1))
    return functions


def table_problems(sections):
    """Return a problem for each exception table among the sections."""
    return [f"the program still has {name} ({sections[name]} bytes): "
            "a part was built with exceptions"
            for name in EXCEPTION_TABLES if sections.get(name)]


def memory_problems(functions):
    """Return the problems of the functions that ask for memory."""
    problems = []
    for name, wanted in MEMORY_FUNCTIONS.items():
        if name not in functions:
            problems.append(f"the program has no function {name}")
        elif set(functions[name]) != {wanted}:
            problems.append(f"{name} goes to {functions[name]}, "
                            f"expected only {wanted}")
    problems += [f"{name} is not covered by src/NothrowNew.cpp"
                 for name in functions if ALIGNED_NOTHROW in name]
    return problems


def parse_args():
    """Read the command line."""
    parser = argparse.ArgumentParser(
        description="Check that a built program has no C++ exceptions and "
                    "that new (std::nothrow) gives nullptr without memory.")
    parser.add_argument("--elf", required=True, type=Path,
                        help="the built program, "
                             ".pio/build/ENV/firmware.elf")
    parser.add_argument("--objdump", required=True,
                        help="objdump of the compiler that built it")
    return parser.parse_args()


def main():
    """Run the checks; exit 0 (all good), 1 (problem) or 2 (cannot run)."""
    args = parse_args()
    try:
        sections, _ = read_elf(args.elf)
        disassembly = subprocess.run(
            [args.objdump, "-d", str(args.elf)], capture_output=True,
            text=True, check=True).stdout
    except (OSError, ElfError, subprocess.CalledProcessError) as error:
        logger.error(f"cannot check: {error}")
        return 2
    functions = jump_targets(disassembly)
    problems = table_problems(sections) + memory_problems(functions)
    for problem in problems:
        logger.error(problem)
    # A failed library check ends in abort(): the number shows that the
    # checks are still in the program.
    aborts = sum(names.count("abort") for names in functions.values())
    logger.info(f"{len(functions)} functions read, abort() is called from "
                f"{aborts} places")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
