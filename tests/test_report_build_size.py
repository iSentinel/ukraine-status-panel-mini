#!/usr/bin/env python3
"""Verify persistent build-size reports without a PlatformIO build."""
import json
import tempfile
import unittest
from pathlib import Path

from test_compare_build_size import BASE, NEW, fake_build
import report_build_size as report


class ReportTests(unittest.TestCase):
    def test_snapshot_and_delta(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            new, base = root / "new", root / "base"
            fake_build(new, "v", 80, {"a": (50, 1), "b": (2, 1)}, b"x" * 300)
            fake_build(base, "v", 64, {"a": (40, 1), "c": (5, 1)}, b"x" * 30)
            new_log, base_log = root / "n.log", root / "b.log"
            new_log.write_text(NEW)
            base_log.write_text(BASE)
            output = root / "size.json"
            args = ["--variant", "v", "--commit", "head", "--root", str(new),
                    "--log", str(new_log), "--output", str(output)]
            self.assertEqual(report.main(args), 0)
            data = json.loads(output.read_text())
            self.assertEqual(data["comparison_status"], "not_applicable")
            self.assertEqual(data["current"]["slot_bytes"], 1572864)
            self.assertEqual(data["current"]["static_ram_bytes"], 53811)
            self.assertEqual(data["current"]["slot_free_bytes"],
                             1572864 - data["current"]["bin_bytes"])
            self.assertEqual(report.main(args + ["--base-commit", "base"]), 0)
            self.assertEqual(json.loads(output.read_text())["comparison_status"],
                             "new_variant")
            self.assertEqual(report.main(args + [
                "--base-commit", "base", "--base-log", str(base_log),
                "--base-root", str(base)]), 0)
            data = json.loads(output.read_text())
            self.assertEqual(data["comparison_status"], "compared")
            self.assertEqual(data["delta"]["static_ram_bytes"], 311)
            self.assertEqual(data["delta"]["linked_flash_bytes"], 632)
            self.assertEqual(data["delta"]["sections_bytes"], {".text": 16})
            self.assertEqual(data["delta"]["largest_symbol_changes"], [
                {"name": "a", "bytes": 50, "delta_bytes": 10},
                {"name": "c", "bytes": 0, "delta_bytes": -5},
                {"name": "b", "bytes": 2, "delta_bytes": 2}])

    def test_missing_final_size_line_fails(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            log = root / "log"
            log.write_text(NEW + "Flash: broken\n")
            output = root / "size.json"
            self.assertEqual(report.main([
                "--variant", "v", "--commit", "head", "--log", str(log),
                "--root", str(root), "--output", str(output)]), 1)
            self.assertFalse(output.exists())


if __name__ == "__main__":
    unittest.main()
