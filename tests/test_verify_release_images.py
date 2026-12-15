#!/usr/bin/env python3
"""Try tools/verify_release_images.py on the newest release and broken copies.

The newest release is the version in firmware/latest.json. Run from the
repository folder:

    python3 tests/test_verify_release_images.py

Needs: Python 3.8+ and loguru (pip install loguru).
"""
import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from verify_release_images import checks_by_name  # noqa: E402

VERSION = json.loads((ROOT / "firmware" / "latest.json").read_text())["version"]


def passes(root):
    """Run the image check on firmware folder `root`; True when it passes."""
    command = [sys.executable, str(ROOT / "tools" / "verify_release_images.py"),
               VERSION, "--root", str(root)]
    return subprocess.run(command, capture_output=True).returncode == 0


class ReleaseImageTests(unittest.TestCase):
    def test_newest_release_passes(self):
        self.assertTrue(passes(ROOT / "firmware"))

    def test_changed_byte_refused(self):
        """One changed byte in any panel image stops the release."""
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp) / VERSION
            shutil.copytree(ROOT / "firmware" / VERSION, folder)
            for image in sorted(folder.glob("usp-mini-*.bin")):
                raw = bytearray(image.read_bytes())
                raw[len(raw) // 2] ^= 1
                image.write_bytes(raw)
                self.assertFalse(passes(Path(temp)), image.name)
                raw[len(raw) // 2] ^= 1
                image.write_bytes(raw)

    def test_new_boards_have_their_own_check(self):
        """From 0.6.0 on every new board image and factory file is known."""
        names = set(checks_by_name("0.6.0"))
        for board in ("c2", "nmtv", "pro"):
            for end in ("", "-shelly", "-nopower", "-factory"):
                self.assertIn(f"usp-mini-0.6.0-{board}{end}.bin", names)


if __name__ == "__main__":
    unittest.main(verbosity=2)
