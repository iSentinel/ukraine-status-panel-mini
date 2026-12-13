"""Verify the browser and firmware use exactly the same persistent coin bits."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class CatalogUi(unittest.TestCase):
    def test_persistent_mapping(self):
        source = (ROOT / "src/MiniCoinCatalog.h").read_text()
        codes = re.findall(r'\{"([A-Z]+)","[A-Z]+","[A-Z]+"\}', source)
        html = (ROOT / "src/webui.html").read_text()
        choices = re.findall(r'id="coin([A-Z]+)" data-coin-bit="(\d+)"', html)
        self.assertEqual(len(codes), 24)
        self.assertEqual(len(set(codes)), 24)
        self.assertEqual(codes[:3], ["BTC", "ETH", "SOL"])
        self.assertEqual(choices, [(code, str(1 << i))
                                   for i, code in enumerate(codes)])


if __name__ == "__main__":
    unittest.main()
