#!/usr/bin/env python3
"""Check which certificates the ESP8266 loads for each list.

The panel names a list by its number (src/TrustRef.h). This test builds the
real loader (src/TlsRoots.h) on the computer, loads every list and compares
the result with the PEM texts of src/MiniTrust.h: the same certificates, in
the same order, byte for byte. It also checks that the PEM texts do not come
back into the ESP8266 program: they would take more than 15 KB of flash
(issue 481).

Usage: python3 tests/test_trust_lists.py
"""
import re
import ssl
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src"
CASES = ROOT / "tests" / "host_trust_lists"
LIST_RE = re.compile(r'(k\w+)\[\] PROGMEM = R"PEM\((.*?)\)PEM"', re.S)
CERT_RE = re.compile(
    r"-----BEGIN CERTIFICATE-----.*?-----END CERTIFICATE-----", re.S)


def pem_lists():
    """Return {list name: [certificate as bytes, ...]} of MiniTrust.h."""
    text = (SRC / "MiniTrust.h").read_text(encoding="utf-8")
    return {name: [ssl.PEM_cert_to_DER_cert(c) for c in CERT_RE.findall(body)]
            for name, body in LIST_RE.findall(text)}


def loaded_lists():
    """Build and run the loader; return its lists in the same form."""
    with tempfile.TemporaryDirectory() as folder:
        binary = Path(folder) / "cases"
        command = ["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror"]
        for path in (CASES, ROOT / "tests" / "host_settings", SRC):
            command += ["-I", str(path)]
        subprocess.run(
            command + [str(CASES / "list_cases.cpp"), "-o", str(binary)],
            check=True)
        output = subprocess.run(
            [str(binary)], check=True, capture_output=True, text=True).stdout
    lines = [line.split() for line in output.splitlines()]
    return {name: [bytes.fromhex(c) for c in certificates]
            for name, *certificates in lines}


def included_files(name, seen):
    """Add to `seen` the file `name` and every project file it includes.

    An #include for the other boards only (after #else of the check for the
    ESP8266) does not count.
    """
    path = SRC / name
    if name in seen or not path.is_file():
        return
    seen.add(name)
    text = path.read_text(encoding="utf-8")
    text = re.sub(r"(#if defined\(ARDUINO_ARCH_ESP8266\)\n(?:(?!#endif).)*?)"
                  r"#else\n.*?#endif", r"\1#endif", text, flags=re.S)
    for other in re.findall(r'^#include "([^"]+)"', text, re.M):
        included_files(other, seen)


class TrustListTests(unittest.TestCase):
    def test_same_certificates_in_the_same_order(self):
        """Every list loads exactly the certificates of its PEM text."""
        wanted = pem_lists()
        self.assertGreater(len(wanted), 0)
        self.assertEqual(loaded_lists(), wanted)

    def test_esp8266_requests_do_not_include_the_pem_texts(self):
        """The binary copies are used, and the PEM file is not included."""
        seen = set()
        included_files("MiniClient.cpp", seen)
        self.assertIn("MiniTrustDer.h", seen)
        self.assertNotIn("MiniTrust.h", seen)


if __name__ == "__main__":
    unittest.main()
