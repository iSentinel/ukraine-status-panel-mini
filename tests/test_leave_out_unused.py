#!/usr/bin/env python3
"""Nothing in the firmware calls what tools/leave_out_unused.py leaves out.

A call of such a function builds without any message and then does nothing
(ESP8266) or restarts the panel (ESP32), and a cipher without its code would
stop the panel. So this is checked here.

Run: python3 tests/test_leave_out_unused.py
"""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from leave_out_unused import (  # noqa: E402
    ESP8266, ESP8266_PANEL, PICTURES, left_out, link_flags)

SRC = ROOT / "src"
# Made by tools/gzip_webui.py: the settings page, no code of the firmware.
GENERATED = {"webui.h", "loader_page.h"}


def plain_name(tail):
    """Name of a function from its compiled one: "4drawEss" is "draw"."""
    length = re.match(r"\d+", tail).group()
    return tail[len(length):][:int(length)]


def picture_functions():
    """Names of all left out drawing functions, as a C++ source has them."""
    return {plain_name(tail) for tails in PICTURES.values() for tail in tails}


def code_files(folder=SRC):
    """Every C++ source as {file: text}, without its // comments."""
    return {path: re.sub(r"//.*", "", path.read_text(encoding="utf-8"))
            for path in folder.rglob("*")
            if path.suffix in (".h", ".c", ".cpp") and path.name not in GENERATED}


class LeaveOutUnusedTests(unittest.TestCase):
    def refuse(self, pattern, files):
        """No text of `files` may have `pattern`."""
        self.assertGreater(len(files), 0)
        found = {path.name: match.group() for path, code in files.items()
                 if (match := re.search(pattern, code))}
        self.assertEqual(found, {})

    def test_no_pictures(self):
        names = picture_functions()
        self.assertIn("drawBitmap", names)
        self.assertIn("writeYCbCrPixels", names)
        self.refuse(r"(?:->|\.)(?:%s)\s*\(" % "|".join(names), code_files())

    def test_no_plain_printf(self):
        """Serial.printf() and snprintf() are other functions."""
        self.refuse(r"(?<![\w.>])printf(?:_P)?\s*\(", code_files())

    def test_panel_connections(self):
        """No certificate of the panel itself and no certificates as text."""
        panel = {path: code for path, code in code_files().items()
                 if path.parent == SRC}
        self.refuse(r"setClient(?:RSA|EC)Cert|setCiphersLessSecure", panel)
        self.refuse(r"X509List\s*\w*\s*\(|\.append\(k\w*Roots", panel)

    def test_ciphers_have_their_code(self):
        code = (SRC / "MiniClient.cpp").read_text(encoding="utf-8")
        lists = re.findall(r"Ciphers\[\] PROGMEM=\{(.*?)\}", code, re.S)
        self.assertEqual(len(lists), 2)
        for ciphers in lists:
            self.assertIn("BR_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256", ciphers)
            self.assertNotRegex(ciphers, "3DES|CCM")

    def test_which_build_leaves_out_what(self):
        panel = left_out(esp8266=True, loader=False)
        loader = left_out(esp8266=True, loader=True)
        esp32 = left_out(esp8266=False, loader=False)
        self.assertEqual(set(panel) - set(loader), set(ESP8266_PANEL))
        self.assertEqual(set(loader) - set(esp32), set(ESP8266))
        self.assertEqual(len(panel), len(set(panel)))

    def test_what_stands_in(self):
        """The ESP32 libraries are also linked alone, without src/."""
        self.assertEqual(link_flags(["printf"], esp8266=True),
                         ["-Wl,--defsym=printf=uspLeftOut"])
        self.assertEqual(link_flags(["printf"], esp8266=False),
                         ["-Wl,--defsym=printf=abort"])

    def test_every_build_runs_the_script(self):
        ini = (ROOT / "platformio.ini").read_text(encoding="utf-8")
        blocks = re.findall(r"^extra_scripts =\n((?:[ \t]+.*\n)+)", ini, re.M)
        self.assertGreater(len(blocks), 0)
        for block in blocks:
            self.assertIn("post:tools/leave_out_unused.py", block)

    def test_every_build_has_the_stand_in(self):
        """A build that names its files one by one needs LeftOut.cpp too."""
        for name in ("platformio.ini", "factory_test/platformio.ini"):
            ini = (ROOT / name).read_text(encoding="utf-8")
            chosen = re.findall(r"^build_src_filter =\n[ \t]+-<\*>\n((?:[ \t]+.*\n)+)", ini, re.M)
            self.assertGreater(len(chosen), 0)
            for files in chosen:
                self.assertIn("+<LeftOut.cpp>", files)


if __name__ == "__main__":
    unittest.main()
