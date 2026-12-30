#!/usr/bin/env python3
"""Check a built program that must not have C++ exceptions.

The SDC2, C2 and NM-TV-154 builds leave exceptions out to save room
(docs/BUILD.md). The settings alone do not prove it: the ESP-IDF libraries
must really have been built again, and src/NothrowNew.cpp must really be
in use. So this looks at the finished program, firmware.elf:

1. it has no tables for exceptions;
2. new (std::nothrow) asks malloc() directly. The version of the C++
   library calls the ordinary new, which restarts the panel when there is
   no memory;
3. it has no new (std::nothrow) with a wish for alignment: that one is not
   in src/NothrowNew.cpp and would restart the panel too;
4. every kind of delete gives the memory back to free(), the partner of
   malloc();
5. the checks inside the libraries (assert) are still there, without their
   texts: a known function of FreeRTOS still restarts the panel when it is
   used wrongly.

It also reads sdkconfig.h, the options the ESP-IDF libraries were built
with.

Usage:
    python3 tools/check_no_exceptions.py \\
        --elf .pio/build/usp_mini_nmtv_noshelly/firmware.elf \\
        --objdump <path of xtensa-esp32-elf-objdump> \\
        --sdkconfig <path of sdkconfig.h of the libraries>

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
}

# Start of the compiler name of every kind of delete: T, T[n].
DELETE_NAMES = ("_ZdlPv", "_ZdaPv")

# The way of a failed library check: a function of FreeRTOS that checks its
# arguments with assert, the assert function of ESP-IDF, and the restart.
# Without the checks the first step is missing.
CHECK_PATH = ("xQueueGenericSend", "__assert_func", "esp_system_abort")

# Options of the libraries: True for on, False for off.
LIBRARY_OPTIONS = {
    "CONFIG_COMPILER_CXX_EXCEPTIONS": False,
    "CONFIG_COMPILER_OPTIMIZATION_ASSERTIONS_SILENT": True,
    "CONFIG_COMPILER_OPTIMIZATION_ASSERTIONS_DISABLE": False,
}

# Part of the compiler name of every new (std::nothrow) with alignment.
ALIGNED_NOTHROW = "St11align_val_tRKSt9nothrow_t"

# "40389680 g     F .iram0.text<tab>00000012 free": a line of the symbol table.
SYMBOL = re.compile(r"^([0-9a-f]{8}) .{7} \S+\t[0-9a-f]+ (\S+)$")
# "42033770 <name>:" starts a function in the output of objdump -d.
FUNCTION_START = re.compile(r"^[0-9a-f]+ <(.+)>:$")
# "... <name>" at the end of a line is the place a jump or call goes to.
# "<name+0x4>", a place inside a function, is not wanted. For a far call the
# ESP32 first loads the address: "l32r a8, 400d20d8 <...> (4008e6ec <malloc>)".
TARGET = re.compile(r"<([^<>+]+)>\)?$")


def other_names(listing):
    """Return {other name: malloc or free} for names of the same address.

    ESP-IDF gives free() a second name, cfree, and objdump prints only one
    of the two.
    """
    names = {}
    for line in listing.splitlines():
        symbol = SYMBOL.match(line)
        if symbol:
            names.setdefault(symbol.group(1), set()).add(symbol.group(2))
    return {other: name for group in names.values()
            for name in group & {"malloc", "free"} for other in group}


def jump_targets(listing):
    """Return {function: names it jumps to or calls, in order}."""
    functions, current, same = {}, [], other_names(listing)
    for line in listing.splitlines():
        start = FUNCTION_START.match(line)
        if start:
            current = functions.setdefault(start.group(1), [])
            continue
        target = TARGET.search(line)
        if target:
            name = target.group(1)
            current.append(same.get(name, name))
    return functions


def table_problems(sections):
    """Return a problem for each exception table among the sections."""
    return [f"the program still has {name} ({sections[name]} bytes): "
            "a part was built with exceptions"
            for name in EXCEPTION_TABLES if sections.get(name)]


def option_problems(header):
    """Return the problems of the library options in sdkconfig.h."""
    on = set(re.findall(r"^#define (\w+) 1$", header, re.MULTILINE))
    return [f"sdkconfig.h: {name} is {'off' if wanted else 'on'}"
            for name, wanted in LIBRARY_OPTIONS.items()
            if (name in on) != wanted]


def delete_problems(functions):
    """Return the problems of the delete functions of the program.

    Each one may call free() or hand the work to another delete that ends
    in free(). Two that only call each other never get there.
    """
    deletes = {name for name in functions if name.startswith(DELETE_NAMES)}
    good, before = {"free"}, set()
    while good != before:
        before = set(good)
        good |= {name for name in deletes
                 if functions[name] and good.issuperset(functions[name])}
    problems = [f"{name} goes to {functions[name]}, expected free"
                for name in sorted(deletes - good)]
    if not deletes:
        problems.append("the program has no delete")
    return problems


def check_problems(functions):
    """Return the problems when the library checks are not in the program."""
    return [f"{name} never calls {wanted}: the library checks are missing"
            for name, wanted in zip(CHECK_PATH, CHECK_PATH[1:])
            if wanted not in functions.get(name, [])]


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
    parser.add_argument("--sdkconfig", required=True, type=Path,
                        help="sdkconfig.h of the ESP-IDF libraries")
    return parser.parse_args()


def main():
    """Run the checks; exit 0 (all good), 1 (problem) or 2 (cannot run)."""
    args = parse_args()
    try:
        sections, _ = read_elf(args.elf)
        header = args.sdkconfig.read_text(encoding="utf-8")
        listing = subprocess.run(
            [args.objdump, "-t", "-d", str(args.elf)], capture_output=True,
            text=True, check=True).stdout
    except (OSError, ElfError, subprocess.CalledProcessError) as error:
        logger.error(f"cannot check: {error}")
        return 2
    functions = jump_targets(listing)
    problems = (option_problems(header) + table_problems(sections)
                + memory_problems(functions) + delete_problems(functions)
                + check_problems(functions))
    for problem in problems:
        logger.error(problem)
    logger.info(f"{len(functions)} functions read, "
                f"{len(problems)} problems")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
