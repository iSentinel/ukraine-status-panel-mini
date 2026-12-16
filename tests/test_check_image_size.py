"""Checks of the firmware size check (tools/check_image_size.py).

No firmware is built: the build output and the file are made here.
Run: python3 tests/test_check_image_size.py
"""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
import check_image_size as cis  # noqa: E402

# Two size lines as an ESP32 build prints them: the boot loader, then the program
LOG = ("Flash: [=         ]   1.2% (used 20000 bytes from 32768 bytes)\n"
       "Flash: [==========]  98.7% (used 1553056 bytes from 1572864 bytes)\n")


class SizeTests(unittest.TestCase):
    """The slot is read from the log and the free room is judged."""

    def test_slot_from_log(self):
        self.assertEqual(cis.slot_size(LOG), 1572864)   # the last line counts
        self.assertIsNone(cis.slot_size("RAM: used 1 bytes from 2 bytes"))

    def test_limits(self):
        slot = 1572864
        self.assertEqual(cis.verdict(slot - 8191, slot), "fail")
        self.assertEqual(cis.verdict(slot - 8192, slot), "warn")
        self.assertEqual(cis.verdict(slot - 32767, slot), "warn")
        self.assertEqual(cis.verdict(slot - 32768, slot), "ok")
        # A lower limit for the experimental touch builds (--min-free)
        self.assertEqual(cis.verdict(slot - 7552, slot, 4096), "warn")
        self.assertEqual(cis.verdict(slot - 4095, slot, 4096), "fail")

    def run_tool(self, image_bytes, log=LOG, extra=()):
        """Exit code of the script for a file of `image_bytes` bytes."""
        with tempfile.TemporaryDirectory() as folder:
            (Path(folder) / "build.log").write_text(log, encoding="utf-8")
            (Path(folder) / "firmware.bin").write_bytes(b"\0" * image_bytes)
            return subprocess.run(
                [sys.executable, str(TOOLS / "check_image_size.py"),
                 "--log", str(Path(folder) / "build.log"),
                 "--image", str(Path(folder) / "firmware.bin"), *extra],
                capture_output=True, check=False).returncode

    def test_exit_codes(self):
        self.assertEqual(self.run_tool(1553056), 0)            # 19,808 free: warning
        self.assertEqual(self.run_tool(1572864 - 8000), 1)     # too little room
        self.assertEqual(self.run_tool(100, log="no sizes"), 2)
        self.assertEqual(self.run_tool(1572864 - 8000, extra=("--min-free", "4096")), 0)
        self.assertEqual(self.run_tool(1572864 - 4000, extra=("--min-free", "4096")), 1)

    def test_bad_reserve(self):
        """A --min-free out of 1..32768 or not a number is a usage error (2)."""
        for bad in ("-1", "0", "32769", "lots"):
            self.assertEqual(self.run_tool(1553056, extra=("--min-free", bad)), 2, bad)
        self.assertEqual(self.run_tool(1553056, extra=("--min-free", "32768")), 1)
        self.assertEqual(self.run_tool(1553056, extra=("--min-free", "1")), 0)


if __name__ == "__main__":
    unittest.main()
