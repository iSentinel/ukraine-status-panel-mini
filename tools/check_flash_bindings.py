#!/usr/bin/env python3
"""Check, on a real ESP8266 build, how the flash read functions are bound.

Why
---
The ESP8266 can read flash memory only in whole 32-bit words. The core's
memcpy_P(), strcmp_P() and the like, and its pgm_read_byte() and
pgm_read_dword(), read whole words and are safe. A header that replaces
one of them with a plain version (for example ``#define memcpy_P memcpy``,
or Arduino_GFX.h, which replaces pgm_read_word with a plain 16-bit read)
brings back the exception 3 crash of PR 85. Which version wins depends on
the order of the #include lines, so this script asks the real compiler.

What it checks
--------------
1. The compile database is the one of an ESP8266 build (the compiler is
   xtensa-lx106-elf) and holds every source file that reads flash tables
   (REQUIRED_SOURCES, MiniMode.cpp with the clock weather picture first).
2. For every source file of src/ in the build: the compiler is run again
   with the same options, only to list the macros it ends up with
   (``-E -dM``).
   - memcpy_P, memcmp_P, strncpy_P, strncmp_P and strnlen_P must not be
     macros: on the ESP8266 they are functions of the core.
   - strcpy_P, strcmp_P and strlen_P may be macros only in the exact form
     of the core 3.1.2 (newlib-xtensa sys/string.h), which hands them to
     the safe functions above with the length SIZE_IRRELEVANT
     (WRAPPERS). Any other form, a plain strcpy() for example, fails.
   - pgm_read_byte and pgm_read_dword must be the core's
     (``pgm_read_byte_inlined``, ``pgm_read_dword_unaligned`` or
     ``pgm_read_dword_aligned``). A required source file must have them;
     another file without the core's flash header at all is skipped.
3. In the built program (firmware.elf): memcpy_P is a function of its own
   and the program calls it.

Limits: the macro list is the state at the end of each source file, and
the number of calls to memcpy_P is counted for the whole program. Neither
proves that one given place (such as the clock weather picture) calls
memcpy_P; tests/test_flash_reads.py checks every place in the source.
pgm_read_word is left out here: Arduino_GFX.h does replace it, which is
why tests/test_flash_reads.py forbids it in the firmware.

Example (after a build; needs the tools of that build)::

    pio run -e usp_mini_release
    pio run -e usp_mini_release -t compiledb
    python3 tools/check_flash_bindings.py --compile-db compile_commands.json \\
        --elf .pio/build/usp_mini_release/firmware.elf
    python3 tools/check_flash_bindings.py --help

Exit code: 0 when everything is bound to the core, 1 on a problem, 2 when
the files cannot be read or the compiler cannot be run.

Needs: Python 3.8+, loguru (pip install loguru).
"""

import argparse
import json
import re
import shlex
import subprocess
import sys
from pathlib import Path

from loguru import logger

# Must stay functions of the core: no macro may replace them.
FUNCTIONS = ("memcpy_P", "memcmp_P", "strncpy_P", "strncmp_P", "strnlen_P")

# Macros of the core 3.1.2 (newlib-xtensa, sys/string.h) that hand a call
# to one of FUNCTIONS. Only this exact text is accepted.
WRAPPERS = {
    "strcpy_P": "strncpy_P((dest), (src), SIZE_IRRELEVANT)",
    "strcmp_P": "strncmp_P((str1), (str2P), SIZE_IRRELEVANT)",
    "strlen_P": "strnlen_P((strP), SIZE_IRRELEVANT)",
    "SIZE_IRRELEVANT": "0x7fffffff",
}

# Source files that read flash tables: each must be in the build and see
# the core's flash macros.
REQUIRED_SOURCES = ("MiniMode.cpp", "Gfx.cpp", "MiniClient.cpp",
                    "MiniFont.cpp", "MiniSmoothText.cpp", "Settings.cpp",
                    "WebPortal.cpp")

# The compiler of an ESP8266 build.
ESP8266_COMPILER = "xtensa-lx106-elf-"

# Macros that must be the core's: what their text must contain.
CORE_MACROS = {
    "pgm_read_byte": ("pgm_read_byte_inlined",),
    "pgm_read_dword": ("pgm_read_dword_unaligned", "pgm_read_dword_aligned"),
}

DEFINE = re.compile(r"^#define\s+(\w+)(\([^)]*\))?\s*(.*)$")
SOURCE_SUFFIXES = (".cpp", ".c")


def parse_macros(text):
    """Return {name: text of the macro} from the output of ``-E -dM``."""
    macros = {}
    for line in text.splitlines():
        found = DEFINE.match(line)
        if found:
            macros[found.group(1)] = found.group(3)
    return macros


def same_text(left, right):
    """True when two macro texts differ only in spaces."""
    return re.sub(r"\s+", "", left) == re.sub(r"\s+", "", right)


def wrapper_problems(source, macros):
    """Return the problems of the macros in WRAPPERS: when one is defined,
    it must be the core's exact text, and then SIZE_IRRELEVANT must be
    defined too (the wrappers use it)."""
    problems = [f"{source}: {name} is '{macros[name]}', not the core's "
                f"'{text}'" for name, text in WRAPPERS.items()
                if name in macros and not same_text(macros[name], text)]
    if any(name in macros for name in WRAPPERS) and \
            "SIZE_IRRELEVANT" not in macros:
        problems.append(f"{source}: SIZE_IRRELEVANT is missing, but the "
                        "string wrappers use it")
    return problems


def macro_problems(source, macros, required=False):
    """Return the problems in the macros of one source file.

    `source` is the file name, for the messages. A file that does not see
    the core's flash header (no pgm_read_byte at all) is not checked for
    the core macros, unless it is `required` (it reads flash tables).
    """
    problems = [f"{source}: {name} is a macro ({macros[name]}), "
                "not the core's function" for name in FUNCTIONS
                if name in macros]
    problems += wrapper_problems(source, macros)
    if "pgm_read_byte" not in macros and not required:
        return problems
    for name, wanted in CORE_MACROS.items():
        text = macros.get(name, "")
        if not any(word in text for word in wanted):
            problems.append(f"{source}: {name} is '{text}', "
                            f"not the core's ({' or '.join(wanted)})")
    return problems


def entry_arguments(entry):
    """Return the compiler command of a compile database entry as a list."""
    if "arguments" in entry:
        return list(entry["arguments"])
    return shlex.split(entry["command"])


def macro_command(arguments):
    """Turn a compile command into one that only lists the macros.

    The output file (-o) and -c are dropped; -E -dM prints the macros.
    """
    command, skip = [], False
    for argument in arguments:
        if skip:
            skip = False
        elif argument == "-o":
            skip = True
        elif argument != "-c" and not argument.startswith("-o"):
            command.append(argument)
    return command + ["-E", "-dM"]


def firmware_sources(entries, root):
    """Return (path, entry) for the files of `root`/src/ in the compile
    database; the libraries are left out."""
    found = []
    src = (root / "src").resolve()
    for entry in entries:
        path = Path(entry["directory"], entry["file"]).resolve()
        if src in path.parents and path.suffix in SOURCE_SUFFIXES:
            found.append((path, entry))
    return found


def database_problems(sources):
    """Return the problems of the compile database itself: not an ESP8266
    build, or a source file that reads flash tables is missing."""
    names = {path.name for path, _ in sources}
    problems = [f"{name} is not in the compile database"
                for name in REQUIRED_SOURCES if name not in names]
    problems += [f"{path.name} is not built by the ESP8266 compiler "
                 f"({entry_arguments(entry)[0]})" for path, entry in sources
                 if ESP8266_COMPILER not in entry_arguments(entry)[0]]
    return problems


def check_sources(sources):
    """Run -E -dM for every (path, entry) of `sources`; return problems."""
    problems = []
    for path, entry in sources:
        result = subprocess.run(macro_command(entry_arguments(entry)),
                                cwd=entry["directory"], capture_output=True,
                                text=True, check=False)
        if result.returncode != 0:
            raise RuntimeError(f"the compiler failed on {path}: "
                               f"{result.stderr.strip()[:500]}")
        problems += macro_problems(path.name, parse_macros(result.stdout),
                                   path.name in REQUIRED_SOURCES)
    return problems


def binary_problems(symbols, disassembly):
    """Return the problems of firmware.elf, from the output of nm and
    objdump -d: memcpy_P must be a function of its own and be called."""
    defined = re.search(r"^\S+\s+[Tt]\s+memcpy_P$", symbols, re.MULTILINE)
    calls = len(re.findall(r"\bcall[0-9x]*\s+\S+\s+<memcpy_P>",
                           disassembly))
    problems = []
    if not defined:
        problems.append("firmware.elf has no function memcpy_P")
    if not calls:
        problems.append("firmware.elf never calls memcpy_P")
    return problems, calls


def tool_next_to(compiler, name):
    """Return the path of tool `name` (nm, objdump) of the same toolchain
    as `compiler` (for example xtensa-lx106-elf-g++)."""
    return re.sub(r"(g\+\+|gcc|c\+\+)(\.exe)?$", name + r"\2", compiler)


def check_binary(elf, compiler):
    """Read firmware.elf with nm and objdump; return its problems."""
    def run(tool, *arguments):
        """Run one tool of the toolchain and return what it prints."""
        return subprocess.run([tool_next_to(compiler, tool), *arguments,
                               str(elf)], capture_output=True, text=True,
                              check=True).stdout

    problems, calls = binary_problems(run("nm"), run("objdump", "-d"))
    logger.info(f"firmware.elf calls memcpy_P {calls} times")
    return problems


def parse_args():
    """Read the command line."""
    parser = argparse.ArgumentParser(
        description="Check, on a real ESP8266 build, that memcpy_P and "
                    "pgm_read_byte/dword are the core's safe versions.")
    parser.add_argument("--compile-db", required=True, type=Path,
                        help="compile_commands.json of the build "
                             "(pio run -e ENV -t compiledb)")
    parser.add_argument("--elf", required=True, type=Path,
                        help="the built program, "
                             ".pio/build/ENV/firmware.elf")
    return parser.parse_args()


def main():
    """Run both checks; exit 0 (all good), 1 (problem) or 2 (cannot run)."""
    args = parse_args()
    try:
        entries = json.loads(args.compile_db.read_text())
        sources = firmware_sources(entries, args.compile_db.parent)
        if not sources:
            logger.error("no source file of src/ in the compile database")
            return 1
        problems = database_problems(sources)
        if problems:
            for problem in problems:
                logger.error(problem)
            return 1
        problems = check_sources(sources)
        compiler = entry_arguments(sources[0][1])[0]
        problems += check_binary(args.elf, compiler)
    except (OSError, ValueError, RuntimeError,
            subprocess.CalledProcessError) as error:
        logger.error(f"cannot check: {error}")
        return 2
    for problem in problems:
        logger.error(problem)
    logger.info(f"{len(sources)} source files checked")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
