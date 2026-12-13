#!/usr/bin/env python3
"""Keep the legacy ESP8266 image test independent of universal release assets."""
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from run_host_tests import image_files


class ImageSelectionTests(unittest.TestCase):
    def test_universal_directory(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            expected = {
                "usp-mini-0.5.4.bin", "usp-mini-0.5.4-shelly.bin",
                "usp-mini-0.5.4-nopower.bin", "usp-mini-loader-0.5.4.bin",
            }
            excluded = {"smalltv-mod-loader-v3.17.0.bin", "usp-mini-0.5.4-dev.bin",
                        "usp-mini-0.5.4-factory.bin", "usp-mini-00.5.4.bin"}
            for board in ("sdc2", "c2", "pro", "nmtv"):
                for suffix in ("", "-shelly", "-nopower", "-factory", "-noshelly-touch"):
                    excluded.add(f"usp-mini-0.5.4-{board}{suffix}.bin")
            for name in expected | excluded:
                (root / name).write_bytes(b"fixture")
            (root / "usp-mini-0.5.5.bin").symlink_to(root / "usp-mini-0.5.4.bin")
            (root / "usp-mini-0.5.6.bin").mkdir()
            self.assertEqual({Path(p).name for p in image_files(root)}, expected)

    def test_none(self):
        self.assertEqual(image_files(None), [])


if __name__ == "__main__":
    unittest.main(verbosity=2)
