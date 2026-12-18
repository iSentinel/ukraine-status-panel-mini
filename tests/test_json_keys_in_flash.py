"""Every JSON key in the panel firmware is written with USP_KEY().

On the ESP8266 (SmallTV Ultra) a plain text constant such as doc["tz"]
takes RAM all the time, and that RAM is what the secure alert checks need
(TlsGate.h, the RAM budget in tools/ram_budget.json). USP_KEY("tz") keeps
the key in flash there (src/MiniFlashText.h). This test fails when a new
plain key appears, so the RAM does not creep back.

Run: python3 tests/test_json_keys_in_flash.py
"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src"
# A key written in quotes right inside the brackets: doc["name"].
PLAIN_KEY = re.compile(r'\[\s*"[A-Za-z0-9_]+"\s*\]')


def plain_keys(text):
    """Returns the plain keys found in `text`, one per match."""
    return PLAIN_KEY.findall(text)


def firmware_files():
    """The panel sources (the loader in src/loader/ is a separate image)."""
    return sorted(p for p in SRC.iterdir() if p.suffix in (".cpp", ".h"))


class JsonKeysInFlashTest(unittest.TestCase):
    """Guards the rule above."""

    def test_finder(self):
        self.assertEqual(plain_keys('doc["tz"] = 1; o[ "a_1" ]'), ['["tz"]', '[ "a_1" ]'])
        self.assertEqual(plain_keys('doc[USP_KEY("tz")]; s[i]; v["x y"]'), [])

    def test_no_plain_keys(self):
        found = []
        for path in firmware_files():
            for number, line in enumerate(path.read_text().splitlines(), 1):
                found += [f"{path.name}:{number}: {key}" for key in plain_keys(line)]
        self.assertEqual(found, [], "write these keys as [USP_KEY(\"name\")]")


if __name__ == "__main__":
    unittest.main()
