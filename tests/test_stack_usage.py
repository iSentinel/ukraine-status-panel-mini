"""Exercise the stack evidence reader with GCC output and faulty input."""

import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
import report_stack_usage as stack


class StackReport(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)

    def test_real_gcc(self):
        """Read the sidecars produced with the same object naming as PlatformIO."""
        for name in stack.REQUIRED:
            subprocess.run(
                ["g++", "-x", "c++", "-fstack-usage", "-c", "-",
                 "-o", str(self.root / f"{name}.cpp.o")],
                input="int sample(int n) { volatile int x = n; return x; }",
                text=True, check=True,
            )
        output = self.root / "report.json"
        subprocess.run(
            [sys.executable, str(TOOLS / "report_stack_usage.py"),
             "--src", str(self.root), "--variant", "test", "--commit", "abc",
             "--output", str(output)], check=True,
        )
        report = json.loads(output.read_text())
        self.assertEqual((report["commit"], report["variant"]), ("abc", "test"))
        self.assertEqual(len(report["frames"]), 3)
        self.assertTrue(all("sample" in row["symbol"] for row in report["frames"]))

    def test_sort_and_qualifiers(self):
        """Keep qualified names and distinguish dynamic frames."""
        for name, size, kind in zip(sorted(stack.REQUIRED), (8, 96, 32),
                                    ("dynamic", "static", "dynamic,bounded")):
            (self.root / f"{name}.su").write_text(
                f"src/{name}.cpp:4:1:void X::run()\t{size}\t{kind}\n")
        rows = stack.collect(self.root)
        self.assertEqual([r["bytes"] for r in rows], [96, 32, 8])
        self.assertEqual(rows[-1]["kind"], "dynamic")
        self.assertIn("X::run()", rows[0]["symbol"])

    def test_missing_or_empty(self):
        (self.root / "MiniMode.cpp.su").touch()
        with self.assertRaisesRegex(ValueError, "MiniMode"):
            stack.collect(self.root)

    def test_invalid(self):
        for line in ("bad", "fn\t-1\tstatic", "fn\t12\tunknown"):
            (self.root / "bad.su").write_text(line)
            with self.assertRaisesRegex(ValueError, "bad.su:1"):
                stack.collect(self.root)


if __name__ == "__main__":
    unittest.main()
