"""Keep service profiles byte-exact subsets of the original trust anchors."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class TrustSubset(unittest.TestCase):
    def test_subset(self):
        source = (ROOT / "src/MiniTrust.h").read_text()
        def anchors(name):
            pem = source.split(name + "[]", 1)[1].split(')PEM";', 1)[0]
            return re.findall(r"-----BEGIN CERTIFICATE-----.*?-----END CERTIFICATE-----",
                              pem, re.S)
        full = anchors("kWeatherRoots")
        compact = anchors("kPowerCompactRoots")
        self.assertEqual(len(full), 4)
        self.assertEqual(anchors("kWeatherX1"), [full[3]])
        self.assertEqual(compact, [full[0], full[2]])
        alert = anchors("kAlertRoots")
        self.assertEqual(len(alert), 3)
        self.assertEqual(anchors("kAlertGoogleRoots"), alert[:2])


if __name__ == "__main__":
    unittest.main()
