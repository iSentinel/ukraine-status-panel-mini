#!/usr/bin/env python3
"""The firmware has one copy of the code that writes and reads JSON text.

Each new kind of target or source given to the JSON library adds 1 to 2 KB
to the firmware, without any message. src/JsonText.h gives the library
always the same kind; this test checks that the other files use it.

Run: python3 tests/test_one_json_copy.py
"""
import re
import unittest
from pathlib import Path

SRC = Path(__file__).resolve().parents[1] / "src"
CALL = re.compile(r"\b((?:de)?serializeJson(?:Pretty)?|measureJson)\s*\(")
# These read a file or a connection piece by piece, without a buffer for the
# whole text.
READ_BY_PIECES = {"Settings.cpp", "MiniClient.cpp"}


def library_calls(code):
    """Names of the library functions a C++ source calls, without comments."""
    lines = (line.split("//")[0] for line in code.splitlines())
    return {name for line in lines for name in CALL.findall(line)}


class OneJsonCopyTests(unittest.TestCase):
    def test_only_json_text_calls_the_library(self):
        """If this fails, use writeJson(), jsonLength() or readJson()."""
        # The loader is a separate small program with one call of each.
        files = [path for path in SRC.glob("*") if path.suffix in (".h", ".cpp")
                 and path.name not in ("JsonText.h", "webui.h")]
        self.assertGreater(len(files), 100)
        for path in files:
            allowed = {"deserializeJson"} if path.name in READ_BY_PIECES else set()
            with self.subTest(path.name):
                calls = library_calls(path.read_text(encoding="utf-8"))
                self.assertLessEqual(calls, allowed)

    def test_what_is_found(self):
        self.assertEqual(library_calls("n = measureJson(doc);"), {"measureJson"})
        self.assertEqual(library_calls("if (deserializeJson (d, f))"), {"deserializeJson"})
        self.assertEqual(library_calls("x(); // serializeJson(doc, out)"), set())


if __name__ == "__main__":
    unittest.main()
