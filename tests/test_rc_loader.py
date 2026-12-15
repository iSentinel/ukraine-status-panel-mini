"""Negative and compatibility tests for the RC loader role."""
import sys
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from verify_rc_loader import LIMIT, inspect_loader


class LoaderTests(unittest.TestCase):
    def test_real_images(self):
        """A valid ESP8266 application cannot stand in for a loader."""
        folder = ROOT / "firmware/0.5.4"
        loader = (folder / "usp-mini-loader-0.5.4.bin").read_bytes()
        report = inspect_loader(loader, "0.5.4-rc4")
        self.assertFalse(report["install_authorized"])
        self.assertEqual(report["margin_bytes"], LIMIT - len(loader))
        panel = (folder / "usp-mini-0.5.4.bin").read_bytes()
        for raw in (panel, loader[:-1], loader + b"x", bytes(LIMIT + 1)):
            with self.assertRaises(ValueError):
                inspect_loader(raw, "0.5.4")
        with self.assertRaises(ValueError):
            inspect_loader(loader, "0.6.0-rc4")

    @patch("verify_rc_loader.verify", return_value={"sha256": "0" * 64})
    def test_ambiguous_roles(self, _verify):
        """Exercise marker checks independently of the image checksum."""
        marker = b"USP-mini loader 0.6.0\0"
        for raw in (marker * 2, marker + b"@USP1:app:", marker[:-1]):
            with self.assertRaises(ValueError):
                inspect_loader(raw, "0.6.0-rc4")


if __name__ == "__main__":
    unittest.main()
