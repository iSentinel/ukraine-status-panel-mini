#!/usr/bin/env python3
"""Check the one list of builds (tools/build_names.py) and what is made of it."""
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import build_names  # noqa: E402
from board_image_identity import LAYOUTS as IDENTITY_BOARDS  # noqa: E402
from build_release_set import IMAGES  # noqa: E402
from verify_esp32_app import BOARDS as APP_BOARDS  # noqa: E402
from verify_usp_mini_image import FLASH_LIMIT  # noqa: E402


class BuildNamesTests(unittest.TestCase):
    def test_made_files_are_up_to_date(self):
        """The panel and the page have the list as it is today."""
        self.assertEqual(build_names.out_of_date(), [],
                         "run tools/build_names.py, then tools/gzip_webui.py")

    def test_tool_writes_the_same_files(self):
        """In an empty folder and over an old file, byte for byte."""
        names = ("UpdateBuilds.h", "web/update_builds.js")
        with tempfile.TemporaryDirectory() as folder:
            made = Path(folder)
            (made / "web").mkdir()
            (made / names[0]).write_text("old", encoding="utf-8")
            with mock.patch.object(build_names, "SRC", made):
                for arguments, code in ((["--check"], 1), ([], 0), (["--check"], 0)):
                    with mock.patch.object(sys, "argv", ["build_names.py", *arguments]):
                        self.assertEqual(build_names.main(), code)
            for name in names:
                self.assertEqual((made / name).read_bytes(),
                                 (ROOT / "src" / name).read_bytes(), name)

    def test_released_names_stay(self):
        """Released panels look for exactly these names of the update lists."""
        lists = sorted((ROOT / "firmware").glob("latest*.json"))
        self.assertTrue(lists)
        for path in lists:
            data = json.loads(path.read_text(encoding="utf-8"))
            for build, file in data["files"].items():
                with self.subTest(list=path.name, build=build):
                    board = build.split("-")[0]
                    ending = build_names.listed_builds(board)[build]
                    self.assertEqual(file["name"],
                                     f"usp-mini-{data['version']}{ending}.bin")
                    self.assertLessEqual(file["size"], build_names.SLOT_BYTES[board])

    def test_former_build_gets_the_file_of_its_replacement(self):
        builds = build_names.listed_builds("esp8266")
        self.assertEqual(builds["esp8266-full"], builds["esp8266"])
        self.assertNotIn("esp8266-full", build_names.board_builds("esp8266"))

    def test_release_images_use_the_same_names(self):
        """The environments of the first board give the builds of the list."""
        made = {build: ending for ending, build in IMAGES.values()}
        self.assertEqual(made, build_names.board_builds("esp8266"))

    def test_image_checks_have_the_same_slot_sizes(self):
        """The image checks keep a chip or flash size next to the slot size."""
        slots = dict(build_names.SLOT_BYTES)
        self.assertEqual(slots.pop("esp8266"), FLASH_LIMIT)
        for boards in (APP_BOARDS, IDENTITY_BOARDS):
            self.assertEqual({name: row[1] for name, row in boards.items()}, slots)


if __name__ == "__main__":
    unittest.main(verbosity=2)
