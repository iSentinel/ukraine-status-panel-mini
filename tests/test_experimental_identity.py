#!/usr/bin/env python3
"""Ensure opt-in touch identities cannot pass standard image admission."""
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from test_board_profiles import compile_case
from test_board_identity import fixture
from verify_esp32_app import verify


class ExperimentalTests(unittest.TestCase):
    def test_compiler_identity(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            for board, power, expected in (
                ("PRO", "1", "pro-noshelly-touch"),
                ("NMTV", "1", "nmtv-noshelly-touch"),
                ("NMTV", "0", "nmtv-nopower-touch"),
            ):
                code = ('#include <string_view>\n#include "config.h"\n'
                        f'static_assert(std::string_view(FW_VARIANT)=="{expected}");\n')
                result = compile_case(folder, board, "ESP32", code, (
                    "-DUSP_ENABLE_EXPERIMENTAL_TOUCH=1", "-DUSP_MINI_SHELLY=0",
                    f"-DUSP_MINI_POWER={power}"))
                self.assertEqual(result.returncode, 0, result.stderr)
            for board, chip, flags in (
                ("C2", "ESP32C2", ("-DUSP_MINI_SHELLY=0",)),
                ("SDC2", "ESP32C2", ("-DUSP_MINI_SHELLY=0",)),
                ("", "", ("-DUSP_MINI_SHELLY=0",)),
                ("PRO", "ESP32", ()),
                ("PRO", "ESP32", ("-DUSP_MINI_SHELLY=0", "-DUSP_MINI_POWER=0")),
                ("NMTV", "ESP32", ("-DUSP_MINI_POWER=0",)),
            ):
                result = compile_case(folder, board, chip, '#include "config.h"\n',
                                      ("-DUSP_ENABLE_EXPERIMENTAL_TOUCH=1", *flags))
                self.assertNotEqual(result.returncode, 0)
            result = compile_case(folder, "PRO", "ESP32", '#include "config.h"\n',
                                  ("-DUSP_ENABLE_EXPERIMENTAL_TOUCH=0", "-DUSP_MINI_SHELLY=0"))
            self.assertNotEqual(result.returncode, 0)

    def test_strict_rejection(self):
        for board, variant in (("pro", "pro-noshelly-touch"),
                               ("nmtv", "nmtv-noshelly-touch"),
                               ("nmtv", "nmtv-nopower-touch")):
            raw = fixture(board, variant)
            for kwargs in ({"require_identity": True},
                           {"variant": board + "-noshelly"},
                           {"variant": board + "-nopower"},
                           {"variant": variant},
                           {"allow_experimental": True}):
                with self.assertRaises(ValueError):
                    verify(raw, board, **kwargs)
            result = verify(raw, board, variant=variant, allow_experimental=True)
            self.assertEqual(result["identity"]["variant"], variant)
            self.assertFalse(result["install_authorized"])

    def test_wrong_board(self):
        for board, variant in (("c2", "c2-noshelly-touch"),
                               ("pro", "pro-nopower-touch")):
            raw = fixture(board, variant)
            with self.assertRaises(ValueError):
                verify(raw, board, variant=variant, allow_experimental=True)


if __name__ == "__main__":
    unittest.main(verbosity=2)
