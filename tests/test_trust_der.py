#!/usr/bin/env python3
"""Check that src/MiniTrustDer.h matches the PEM lists of src/MiniTrust.h."""
import base64
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import make_trust_der as generator  # noqa: E402


def der_arrays(text):
    """Return {C++ name: bytes} of every certificate in MiniTrustDer.h."""
    found = {}
    pattern = r"static const uint8_t (\w+)\[\] PROGMEM = \{(.*?)\};"
    for name, body in re.findall(pattern, text, re.S):
        values = re.findall(r"0x[0-9a-f]{2}", body)
        found[name] = bytes(int(x, 16) for x in values)
    return found


class TrustDerTests(unittest.TestCase):
    def test_header_is_up_to_date(self):
        """The checked-in header is what the tool makes today."""
        wanted = generator.render(generator.SOURCE.read_text())
        self.assertEqual(generator.TARGET.read_text(), wanted)

    def test_every_certificate_survives(self):
        """Each PEM certificate is present, byte for byte, in binary form."""
        arrays = set(der_arrays(generator.TARGET.read_text()).values())
        source = generator.SOURCE.read_text()
        for block in generator.CERT_RE.findall(source):
            der = base64.b64decode("".join(block.split()))
            self.assertIn(der, arrays)

    def test_lists_keep_order_and_count(self):
        """Each list has its certificates in the PEM order."""
        text = generator.TARGET.read_text()
        arrays = der_arrays(text)
        for name, certs in generator.read_lists(generator.SOURCE.read_text()):
            line = re.search(rf"{name}Der\[\] PROGMEM =\s*\{{(.*?)\}};", text,
                             re.S).group(1)
            used = re.findall(r"\{(kDerCert\d+),(\d+)\}", line)
            self.assertEqual([arrays[n] for n, _ in used], certs)
            self.assertEqual([int(size) for _, size in used],
                             [len(c) for c in certs])


if __name__ == "__main__":
    unittest.main()
