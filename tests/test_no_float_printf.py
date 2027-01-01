#!/usr/bin/env python3
"""The ESP8266 builds have no code for "%f": check that nothing needs it.

There, printf("%f") prints nothing and sscanf("%f") reads nothing, without
any message (tools/no_float_printf.py). Numbers with a fraction are written
with src/MiniDecimal.h, which tests/test_decimal.cpp checks.

Run: python3 tests/test_no_float_printf.py
"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TEXT = re.compile(r'"(?:[^"\\\n]|\\.)*"')
FLOAT = re.compile(r"(?<!%)(?:%%)*%[-+ #0]*(?:\d+|\*)?(?:\.(?:\d+|\*)?)?[lL]?[aAeEfFgG]")
# Made by tools/gzip_webui.py: the settings page, no text of the firmware.
GENERATED = {"webui.h"}


def float_formats(code):
    """The texts in a C++ source that print or read a number with a fraction.

    Lines that are only a comment do not count.
    """
    return [text for line in code.splitlines() for text in TEXT.findall(line)
            if FLOAT.search(text) and not line.lstrip().startswith(("//", "/*", "*"))]


class FloatFormatTests(unittest.TestCase):
    def test_firmware_has_none(self):
        """If this fails, use formatDecimal() or wholeNumber() instead."""
        files = [path for folder in ("src", "lib") for path in (ROOT / folder).rglob("*")
                 if path.suffix in (".h", ".c", ".cpp") and path.name not in GENERATED]
        self.assertGreater(len(files), 100)
        found = {str(path.relative_to(ROOT)): texts for path in files
                 if (texts := float_formats(path.read_text(encoding="utf-8")))}
        self.assertEqual(found, {})

    def test_what_is_found(self):
        for text in ("%f", "%.0f", "%+.0f°C", "~%.3f, %s", "%.*f", "%8.2lf", "%g", "%%%f"):
            with self.subTest(text):
                self.assertTrue(float_formats(f'  printf("{text}", v);'))

    def test_what_is_right(self):
        for text in ("%d%%", "%%f", "%s", "%0*lu", "%+d°C", "%lu.%lu"):
            with self.subTest(text):
                self.assertFalse(float_formats(f'printf("{text}", v);'))
        self.assertFalse(float_formats('// "%f" is only named here'))

    def test_every_esp8266_build_leaves_the_code_out(self):
        """All of them take the scripts of usp_mini_release."""
        ini = (ROOT / "platformio.ini").read_text(encoding="utf-8")
        self.assertEqual(ini.count("platform = espressif8266"), 1)
        release = ini.split("[env:usp_mini_release]")[1].split("\n[")[0]
        self.assertIn("post:tools/no_float_printf.py", release)
        self.assertEqual(ini.count("${env:usp_mini_release.extra_scripts}"), 0)


if __name__ == "__main__":
    unittest.main()
