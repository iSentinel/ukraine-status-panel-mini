#!/usr/bin/env python3
"""Checks of the memory comparison of CI (tools/compare_build_size.py).

No firmware is built: the build outputs are written here.
Run: python3 tests/test_compare_build_size.py
"""
import contextlib
import io
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
import compare_build_size as cbs  # noqa: E402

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


if __name__ == "__main__":
    unittest.main()
