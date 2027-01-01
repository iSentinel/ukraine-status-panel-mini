#!/usr/bin/env python3
"""Check the constructor: a build with a chosen set of features.

tools/build_custom.py and tools/feature_sizes.py without a real build:
1. every feature has its own name, and a wrong name is refused;
2. features that cannot work without a left out one go too;
3. for every board and every feature the build flags leave out exactly
   what was chosen, name no flag twice and keep the flags of the board;
4. no update list knows the name of such a build;
5. the report, the saved files and the table of sizes are right;
6. the form in GitHub Actions offers every feature.

Run: python3 tests/test_build_custom.py (needs PyYAML and loguru; no
device, no network, no build).
"""
import hashlib
import json
import re
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import yaml

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import build_custom as custom  # noqa: E402
import feature_sizes  # noqa: E402
from build_names import KINDS  # noqa: E402
from feature_list import FEATURES, KNOWN_NAMES, with_dependents  # noqa: E402
from gzip_webui import flags_off  # noqa: E402
from page_builds import build_flags, defines, read_ini  # noqa: E402

FORM = ROOT / ".github" / "workflows" / "custom.yml"
LOG = ("RAM:   [=====     ]  50.0% (used 40932 bytes from 81920 bytes)\n"
       "Flash: [==========]  97.4% (used 1013100 bytes from 1044464 bytes)\n")


class NameTests(unittest.TestCase):
    def test_names(self):
        """Each feature has one name; the known ones are screens."""
        names = [feature.name for feature in FEATURES]
        self.assertEqual(len(names), len(set(names)))
        self.assertIn("fuelAverage", names)
        rotation = (ROOT / "src" / "MiniRotation.h").read_text(encoding="utf-8")
        screens = set(re.findall(r'case Page::\w+:return "(\w+)"', rotation))
        self.assertLessEqual(set(KNOWN_NAMES.values()), screens)

    def test_reading_names(self):
        self.assertEqual(custom.flags_of(" Fuel, map,"),
                         {"USP_MINI_FUEL", "USP_MINI_ALERT_MAP"})
        self.assertEqual(custom.flags_of(""), set())
        with self.assertRaisesRegex(ValueError, "fule"):
            custom.flags_of("fuel,fule")


class ChoiceTests(unittest.TestCase):
    def test_dependents_go_too(self):
        off = custom.chosen_off(set(), set(), custom.flags_of("power"))
        self.assertEqual(off, with_dependents({"USP_MINI_POWER"}))
        self.assertIn("USP_MINI_POWER_TOTALS", off)

    def test_adding(self):
        """NM-TV-154 has no Shelly build; the owner may ask for it."""
        base = custom.base_off("nmtv")
        voltage = custom.flags_of("voltage")
        self.assertEqual(base, voltage)
        self.assertEqual(custom.chosen_off(base, voltage, set()), set())
        with self.assertRaisesRegex(ValueError, "voltage cannot work without power"):
            custom.chosen_off(base, voltage, custom.flags_of("power"))

    def test_flags_of_every_choice(self):
        """Exactly the chosen features are off, the rest stays as it was."""
        for board, variant in custom.BOARDS.items():
            usual = build_flags(read_ini(), variant)
            kept = {macro for macro in defines(usual)
                    if macro.split("=")[0] not in custom.ALL_FLAGS}
            for feature in FEATURES:
                with self.subTest(board=board, feature=feature.name):
                    off = custom.chosen_off(set(), set(), {feature.flag})
                    macros = defines("\n".join(custom.custom_flags(usual, off)))
                    self.assertEqual(flags_off(macros, custom.ALL_FLAGS), off)
                    self.assertLessEqual(kept | {"USP_CUSTOM_BUILD"}, set(macros))

    def test_other_flags_stay(self):
        """Linker flags are kept, in their order."""
        flags = custom.custom_flags("-Wl,--wrap=a -D X=1 -DUSP_MINI_FUEL=1 -mabi=b",
                                    {"USP_MINI_FUEL"})
        self.assertEqual(flags, ["-Wl,--wrap=a", "-D X=1", "-mabi=b",
                                 "-D USP_MINI_FUEL=0", "-D USP_CUSTOM_BUILD"])

    def test_no_update_for_a_custom_build(self):
        self.assertNotIn("-custom", KINDS)


class ProjectTests(unittest.TestCase):
    def test_second_run_finds_the_build(self):
        """The platform of the ESP32 starts PlatformIO again without our
        command line: platformio.ini itself has to know the build."""
        self.assertEqual(read_ini()["platformio"]["extra_configs"],
                         "${sysenv.USP_CUSTOM_INI}")
        with tempfile.TemporaryDirectory() as temporary, \
                mock.patch.object(custom.subprocess, "Popen") as popen:
            popen.return_value.__enter__.return_value = mock.Mock(
                stdout=["one\n"], returncode=0)
            project = custom.write_project("sdc2", set(), Path(temporary))
            self.assertEqual(custom.run_build(project), "one\n")
            named = Path(popen.call_args.kwargs["env"]["USP_CUSTOM_INI"])
            self.assertEqual(read_ini(named)[f"env:{custom.ENV}"]["extends"],
                             "env:usp_mini_sdc2")


class ResultTests(unittest.TestCase):
    def test_report_and_files(self):
        image = b"firmware"
        off = custom.flags_of("fuel,fuelAverage")
        with mock.patch.object(custom, "page_bytes", return_value=7):
            info = custom.report("ultra", off, image, LOG)
        self.assertEqual((info["file"], info["free"], info["ram"], info["page"]),
                         (8, 1044456, 40932, 7))
        self.assertEqual(info["without"], ["fuel", "fuelAverage"])
        self.assertNotIn("fuel", info["features"])
        with tempfile.TemporaryDirectory() as temporary:
            folder = Path(temporary) / "out"
            custom.save(info, image, folder)
            self.assertEqual((folder / "firmware.bin").read_bytes(), image)
            self.assertIn(hashlib.sha256(image).hexdigest(),
                          (folder / "firmware.bin.sha256").read_text(encoding="utf-8"))
            self.assertEqual(json.loads(
                (folder / "build.json").read_text(encoding="utf-8")), info)

    def test_log_without_sizes(self):
        with self.assertRaises(RuntimeError):
            custom.report("ultra", set(), b"", "nothing here")

    def test_file_a_panel_would_refuse(self):
        """The result has the name of its board and of a chosen set."""
        for board, name, good in (
                ("ultra", "esp8266-custom", True), ("sdc2", "sdc2-custom", True),
                ("sdc2", "sdc2", False), ("sdc2", "c2-custom", False)):
            info = {"board": board, "sha256": "0"}
            with self.subTest(name), mock.patch.object(
                    custom, "identify", return_value=mock.Mock(variant=name)):
                if good:
                    custom.check_image(b"", info)
                else:
                    with self.assertRaisesRegex(ValueError, name):
                        custom.check_image(b"", info)

    def test_too_large(self):
        """A firmware that leaves too little room is not saved."""
        info = {"free": 8191, "file": 1}
        with mock.patch.object(custom, "make", return_value=(info, b"")), \
                mock.patch.object(custom, "save") as save:
            self.assertEqual(custom.build("ultra", set()), 1)
        save.assert_not_called()

    def test_table_of_sizes(self):
        """The difference to the full build; a failed build has its row."""
        def fake(board, off):
            if "USP_MINI_CRYPTO" in off:
                raise RuntimeError("no")
            size = 1000 - 100 * len(off)
            return {"board": board, "file": size, "free": 5, "ram": 50, "page": 20,
                    "without": custom.names_of(off)}, b""
        with mock.patch.object(feature_sizes, "make", fake):
            text, worked = feature_sizes.table("ultra", custom.flags_of("fuel,crypto"))
        self.assertFalse(worked)
        self.assertIn("(`fuel`) | fuelAverage | -200 | +0 | +0 |", text)
        self.assertIn("(`crypto`) | | build failed |", text)


class FormTests(unittest.TestCase):
    def test_form_offers_every_feature(self):
        """A box for each feature, or its name in the text of the last field."""
        # YAML reads the key "on" as true
        form = yaml.safe_load(FORM.read_text(encoding="utf-8"))[True]
        inputs = form["workflow_dispatch"]["inputs"]
        boxes = {name for name, field in inputs.items() if field["type"] == "boolean"}
        small = set(re.findall(r"\w+", inputs["also_without"]["description"].split(":")[1]))
        self.assertEqual(sorted([*boxes, *small]), sorted(f.name for f in FEATURES))
        self.assertEqual(inputs["board"]["options"], list(custom.BOARDS))
        self.assertLessEqual(len(inputs), 25)   # the limit of GitHub


if __name__ == "__main__":
    unittest.main()
