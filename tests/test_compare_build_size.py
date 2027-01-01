#!/usr/bin/env python3
"""Checks of the memory comparison of CI (tools/compare_build_size.py)
and of the ELF reader it uses (tools/elf_sizes.py).

No firmware is built: the build outputs, small ELF files and settings
page headers are written here.
Run: python3 tests/test_compare_build_size.py
"""
import contextlib
import gzip
import io
import struct
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
import compare_build_size as cbs  # noqa: E402
import elf_sizes  # noqa: E402

# An ESP32 build: the boot loader's line first, then the program's
NEW = ("RAM:   [==        ]  16.4% (used 53811 bytes from 327680 bytes)\n"
       "Flash: [=         ]   1.2% (used 20000 bytes from 32768 bytes)\n"
       "Flash: [==========]  97.4% (used 1532310 bytes from 1572864 bytes)\n")
BASE = ("RAM:   [==        ]  16.4% (used 53500 bytes from 327680 bytes)\n"
        "Flash: [==========]  97.3% (used 1531678 bytes from 1572864 bytes)\n")


class CompareTests(unittest.TestCase):
    """Size lines are read strictly; missing ones are errors."""

    def test_last_line_counts(self):
        self.assertEqual(cbs.used_bytes(NEW, "Flash"), 1532310)
        self.assertEqual(cbs.compare(NEW, BASE), (311, 632))

    def test_missing_line_is_not_zero(self):
        for text in ("", "RAM: used bytes\n", "Flash: (used x bytes from 9 bytes)\n"):
            with self.assertRaises(cbs.SizeMissing):
                cbs.used_bytes(text, "RAM")

    def test_broken_last_line_is_not_hidden(self):
        # A valid boot loader line must not stand in for a broken program line
        text = ("Flash: [=         ]   1.2% (used 20000 bytes from 32768 bytes)\n"
                "Flash: [==========]  97.4% (used ??? bytes)\n")
        with self.assertRaises(cbs.SizeMissing):
            cbs.used_bytes(text, "Flash")

    def run_main(self, new, base):
        """Run the program on two outputs; return (exit code, printed text)."""
        with tempfile.TemporaryDirectory() as folder:
            new_file, base_file = Path(folder, "n.log"), Path(folder, "b.log")
            new_file.write_text(new)
            base_file.write_text(base)
            out = io.StringIO()
            with contextlib.redirect_stdout(out), \
                    contextlib.redirect_stderr(io.StringIO()):
                code = cbs.main(["--variant", "v", "--base-commit", "abc",
                                 "--new", str(new_file), "--base", str(base_file)])
            return code, out.getvalue()

    def test_main_prints_and_warns(self):
        code, text = self.run_main(NEW, BASE)
        self.assertEqual(code, 0)
        self.assertIn("Against the base commit abc: RAM 311 bytes, flash 632 bytes", text)
        self.assertIn("::warning title=v::RAM use grew by 311 bytes", text)

    def test_main_fails_without_base_lines(self):
        code, text = self.run_main(NEW, "compiled, but no size lines\n")
        self.assertEqual(code, 1)
        self.assertIn("::error title=v::", text)


def tiny_elf(text_size, symbols):
    """A 32-bit little-endian ELF file with a ".text" section of
    `text_size` bytes (takes room), a ".debug_info" section (takes none)
    and the symbols {name: (size, section index)}; .text is section 1.
    A symbol can have two more values: its address and its kind."""
    names = b"\0.text\0.debug_info\0.symtab\0.strtab\0.shstrtab\0"
    strtab, table = b"\0", elf_sizes.SYMBOL.pack(0, 0, 0, 0, 0, 0)
    for name, (size, index, *place) in symbols.items():
        address, kind = place or (0, 0)
        table += elf_sizes.SYMBOL.pack(len(strtab), address, size, kind, 0,
                                       index)
        strtab += name.encode() + b"\0"
    body = bytes(text_size) + bytes(40) + table + strtab + names
    start = 52   # the sections follow the file header
    offsets = [start, start + text_size, start + text_size + 40]
    offsets += [offsets[2] + len(table), offsets[2] + len(table) + len(strtab)]
    # name, type, flags, offset, size, link of sections 1 to 5
    rows = [(1, 1, elf_sizes.SHF_ALLOC | 4, offsets[0], text_size, 0),
            (7, 1, 0, offsets[1], 40, 0),
            (19, elf_sizes.SHT_SYMTAB, 0, offsets[2], len(table), 4),
            (27, 3, 0, offsets[3], len(strtab), 0),
            (35, 3, 0, offsets[4], len(names), 0)]
    shoff = start + len(body)
    head = elf_sizes.ELF_MAGIC + bytes([1, 1, 1]) + bytes(9)
    head += elf_sizes.HEADER.pack(2, 94, 1, 0, 0, shoff, 0, 52, 0, 0,
                                  40, 6, 5)
    sections = bytes(40) + b"".join(
        elf_sizes.SECTION.pack(n, t, f, 0, o, z, ln, 0, 1, 0)
        for n, t, f, o, z, ln in rows)
    return head + body + sections


def fake_build(root, variant, text_size, symbols, page):
    """Write firmware.bin, firmware.elf and the page header of a build."""
    build = Path(root, ".pio", "build", variant)
    build.mkdir(parents=True)
    blob = gzip.compress(page, mtime=0)
    (build / "firmware.bin").write_bytes(b"\xe9" + blob + bytes(100))
    (build / "firmware.elf").write_bytes(tiny_elf(text_size, symbols))
    header = build / cbs.PAGE_HEADER
    header.parent.mkdir()
    body = ", ".join(f"0x{b:02x}" for b in blob)
    header.write_text(
        f"static const uint8_t WEBUI_HTML_GZ[] PROGMEM = {{\n{body}\n}};\n")


class ElfTests(unittest.TestCase):
    """Sizes read from a small ELF file (tools/elf_sizes.py)."""

    def test_sections_and_symbols(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder, "f.elf")
            path.write_bytes(tiny_elf(64, {"loop": (40, 1), "dup": (8, 1),
                                           "debug_only": (9, 2)}))
            sections, symbols = elf_sizes.read_elf(path)
        self.assertEqual(sections, {".text": 64})   # no debug section
        self.assertEqual(symbols, {"loop": 40, "dup": 8})

    def test_not_an_elf_file(self):
        with tempfile.TemporaryDirectory() as folder:
            for data in (b"", b"\x7fELF\x02\x01", b"hello world" * 10,
                         tiny_elf(8, {})[:60]):
                with self.subTest(data=data[:8]):
                    path = Path(folder, "f.elf")
                    path.write_bytes(data)
                    with self.assertRaises(elf_sizes.ElfError):
                        elf_sizes.read_elf(path)


def patched_elf(section, field, value):
    """tiny_elf(8, {"f": (4, 1)}) with one field of one section header
    changed. `field` is the field number (4 offset, 5 size, 6 link)."""
    data = bytearray(tiny_elf(8, {"f": (4, 1)}))
    shoff = struct.unpack_from("<I", data, 32)[0]
    pos = shoff + section * elf_sizes.SECTION.size + field * 4
    struct.pack_into("<I", data, pos, value)
    return bytes(data)


class BrokenElfTests(unittest.TestCase):
    """Broken files raise ElfError, never another error (review of #128)."""

    def assert_broken(self, data):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder, "f.elf")
            path.write_bytes(data)
            with self.assertRaises(elf_sizes.ElfError):
                elf_sizes.read_elf(path)

    def test_only_the_magic(self):
        self.assert_broken(elf_sizes.ELF_MAGIC)

    def test_header_cut_short(self):
        self.assert_broken(elf_sizes.ELF_MAGIC + bytes([1, 1]) + bytes(20))

    def test_name_table_number_too_big(self):
        # Section 3 is the symbol table, its link points to no section.
        self.assert_broken(patched_elf(3, 6, 99))

    def test_name_table_outside_file(self):
        # Section 4 holds the symbol names: make it end past the file.
        self.assert_broken(patched_elf(4, 5, 10 ** 6))

    def test_partial_symbol(self):
        # One byte more than whole symbols.
        size = 2 * elf_sizes.SYMBOL.size + 1
        self.assert_broken(patched_elf(3, 5, size))

    def test_symbol_table_outside_file(self):
        self.assert_broken(patched_elf(3, 4, 10 ** 6))

    def test_good_file_still_reads(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder, "f.elf")
            path.write_bytes(patched_elf(3, 6, 4))   # the link it had
            self.assertEqual(elf_sizes.read_elf(path)[1], {"f": 4})


class DetailTests(unittest.TestCase):
    """The file, page, section and symbol part (--new-dir, --base-dir)."""

    def test_report_of_two_builds(self):
        with tempfile.TemporaryDirectory() as new, \
                tempfile.TemporaryDirectory() as base:
            fake_build(new, "v", 80, {"a": (50, 1), "b": (2, 1)}, b"x" * 300)
            fake_build(base, "v", 64, {"a": (40, 1), "c": (5, 1)}, b"x" * 30)
            new_sizes = cbs.build_sizes(new, "v")
            lines = cbs.detail_lines(new_sizes, cbs.build_sizes(base, "v"))
        self.assertIsNotNone(new_sizes["page"])
        self.assertRegex(lines[0], r"^Update file: \d+ bytes \([+-]\d+\)$")
        self.assertRegex(lines[1], r"^Settings page \(compressed\): \d+ bytes")
        self.assertEqual(lines[2:], [
            "Sections that changed:", "  .text: 80 bytes (+16)",
            "Largest symbol changes (top 10):", "  a: 50 bytes (+10)",
            "  c: 0 bytes (-5)", "  b: 2 bytes (+2)"])

    def test_loader_has_no_page(self):
        with tempfile.TemporaryDirectory() as root:
            fake_build(root, "v", 8, {}, b"page")
            image = Path(root, ".pio", "build", "v", "firmware.bin")
            image.write_bytes(bytes(50))   # an image without that page
            sizes = cbs.build_sizes(root, "v")
        self.assertIsNone(sizes["page"])
        self.assertIn("Settings page: not in the image",
                      cbs.detail_lines(sizes, sizes))

    def test_missing_elf_fails_main(self):
        with tempfile.TemporaryDirectory() as new, \
                tempfile.TemporaryDirectory() as base:
            fake_build(new, "v", 8, {}, b"page")
            Path(new, "n.log").write_text(NEW)
            Path(new, "b.log").write_text(BASE)
            out = io.StringIO()
            with contextlib.redirect_stdout(out), \
                    contextlib.redirect_stderr(io.StringIO()):
                code = cbs.main(["--variant", "v", "--base-commit", "abc",
                                 "--new", f"{new}/n.log",
                                 "--base", f"{new}/b.log",
                                 "--new-dir", new, "--base-dir", base])
        self.assertEqual(code, 1)
        self.assertIn("::error title=v::", out.getvalue())

    def test_dirs_go_together(self):
        with self.assertRaises(SystemExit), \
                contextlib.redirect_stderr(io.StringIO()):
            cbs.parse_args(["--variant", "v", "--base-commit", "a", "--new",
                            "n", "--base", "b", "--new-dir", "."])


if __name__ == "__main__":
    unittest.main()
