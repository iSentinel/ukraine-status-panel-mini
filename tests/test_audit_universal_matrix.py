#!/usr/bin/env python3
"""Test receipt parsing and complete checksum coverage."""
import hashlib
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from audit_universal_matrix import BASE_FILES, check_sums, completed, memory_usage


class AuditTests(unittest.TestCase):
    def test_receipts(self):
        line = "PASS: pro; archived and generated objects cleaned"
        self.assertEqual(completed(line + "\nSTART nmtv"), {"pro"})
        self.assertEqual(completed("START pro\nfirmware.bin: OK"), set())
        with self.assertRaises(ValueError):
            completed(line.replace("pro", "unknown"))
        # A receipt for a retired build (SDC2 or C2 Shelly) is not accepted.
        for retired in ("sdc2", "c2"):
            with self.assertRaises(ValueError):
                completed(line.replace("pro", retired))

    def test_memory(self):
        log = ("RAM: [==] 10% (used 100 bytes from 1000 bytes)\n"
               "Flash: [==] 20% (used 200 bytes from 1000 bytes)")
        self.assertEqual(memory_usage(log)["ram"]["used_bytes"], 100)
        for bad in ("", log.replace("used 100 bytes", "used 1001 bytes")):
            with self.assertRaises(ValueError):
                memory_usage(bad)

    def test_checksums(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            lines = []
            for name in sorted((BASE_FILES - {"firmware.map"}) | {"ELF_SECTIONS.txt"}):
                raw = name.encode()
                (root / name).write_bytes(raw)
                lines.append(hashlib.sha256(raw).hexdigest() + "  " + name)
            sums = root / "SHA256SUMS"
            sums.write_text("\n".join(lines))
            check_sums(root, "esp8266")
            for bad in (lines[:-1], lines + lines[:1],
                        lines + ["a" * 64 + "  ../other"]):
                sums.write_text("\n".join(bad))
                with self.assertRaises(ValueError):
                    check_sums(root, "esp8266")
            sums.write_text("\n".join(lines))
            (root / "firmware.bin").write_bytes(b"corrupt")
            with self.assertRaises(ValueError):
                check_sums(root, "esp8266")


if __name__ == "__main__":
    unittest.main(verbosity=2)
