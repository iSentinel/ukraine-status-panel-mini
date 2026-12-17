"""Checks of the flash binding check (tools/check_flash_bindings.py).

No compiler is run: the macro lists, the compile database and the output
of nm and objdump are made here, in the shape the ESP8266 tools print.
The check on the real build runs in CI (.github/workflows/ci.yml).
Run: python3 tests/test_check_flash_bindings.py
"""
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
import check_flash_bindings as cfb  # noqa: E402

# Macros as the ESP8266 core 3.1.2 leaves them, after Arduino_GFX.h
CORE = ("#define pgm_read_byte(addr) pgm_read_byte_inlined(addr)\n"
        "#define pgm_read_dword(a) pgm_read_dword_unaligned(a)\n"
        "#define pgm_read_word(addr) (*(const unsigned short *)(addr))\n"
        "#define PROGMEM ICACHE_RODATA_ATTR\n")


class MacroTests(unittest.TestCase):
    """The macro list of one source file is read and judged."""

    def test_core_binding_passes(self):
        self.assertEqual(cfb.macro_problems("a.cpp", cfb.parse_macros(CORE)),
                         [])

    def test_memcpy_p_as_macro_fails(self):
        macros = cfb.parse_macros(CORE + "#define memcpy_P memcpy\n")
        problems = cfb.macro_problems("a.cpp", macros)
        self.assertEqual(len(problems), 1)
        self.assertIn("memcpy_P is a macro (memcpy)", problems[0])

    def test_plain_byte_read_fails(self):
        plain = CORE.replace("pgm_read_byte_inlined(addr)",
                             "(*(const unsigned char *)(addr))")
        problems = cfb.macro_problems("a.cpp", cfb.parse_macros(plain))
        self.assertEqual(len(problems), 1)
        self.assertIn("pgm_read_byte", problems[0])

    def test_plain_dword_read_fails(self):
        plain = CORE.replace("pgm_read_dword_unaligned(a)",
                             "(*(const unsigned long *)(a))")
        self.assertEqual(len(cfb.macro_problems(
            "a.cpp", cfb.parse_macros(plain))), 1)

    def test_file_without_flash_header_is_skipped(self):
        self.assertEqual(cfb.macro_problems("a.c", {"X": "1"}), [])


class CommandTests(unittest.TestCase):
    """A compile command becomes a macro listing command."""

    def test_output_and_compile_flags_dropped(self):
        command = cfb.macro_command(
            ["xtensa-lx106-elf-g++", "-o", "x.o", "-c", "-Os", "a.cpp"])
        self.assertEqual(command, ["xtensa-lx106-elf-g++", "-Os", "a.cpp",
                                   "-E", "-dM"])

    def test_command_string_and_list(self):
        self.assertEqual(cfb.entry_arguments({"command": "g++ -c 'a b.cpp'"}),
                         ["g++", "-c", "a b.cpp"])
        self.assertEqual(cfb.entry_arguments({"arguments": ["g++"]}), ["g++"])

    def test_only_project_sources(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            entries = [
                {"directory": folder, "file": "src/MiniMode.cpp"},
                {"directory": folder, "file": ".pio/libdeps/e/GFX/src/G.cpp"},
                {"directory": folder, "file": "src/MiniFont.h"},
            ]
            found = cfb.firmware_sources(entries, root)
            self.assertEqual([path.name for path, _ in found],
                             ["MiniMode.cpp"])

    def test_toolchain_tool(self):
        self.assertEqual(cfb.tool_next_to("/t/bin/xtensa-lx106-elf-g++", "nm"),
                         "/t/bin/xtensa-lx106-elf-nm")


class BinaryTests(unittest.TestCase):
    """memcpy_P must be a function of firmware.elf and be called."""

    SYMBOLS = "40201234 T memcpy_P\n40205678 T memcpy\n"
    CALL = "40210000:\tc0 00 00 \tcall0\t40201234 <memcpy_P>\n"

    def test_called_function_passes(self):
        self.assertEqual(cfb.binary_problems(self.SYMBOLS, self.CALL),
                         ([], 1))

    def test_missing_function_fails(self):
        problems, _ = cfb.binary_problems("40205678 T memcpy\n", "")
        self.assertEqual(len(problems), 2)

    def test_never_called_fails(self):
        problems, calls = cfb.binary_problems(self.SYMBOLS, "call0 <memcpy>")
        self.assertEqual((problems, calls),
                         (["firmware.elf never calls memcpy_P"], 0))


if __name__ == "__main__":
    unittest.main()
