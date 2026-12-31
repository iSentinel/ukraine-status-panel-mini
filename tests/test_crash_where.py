#!/usr/bin/env python3
"""Checks of tools/crash_where.py and of the files with function names that
tools/build_release_set.py keeps for it (nothing is built, no panel needed).
"""
import json
import sys
import tempfile
import unittest
import zipfile
from argparse import Namespace
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import build_names  # noqa: E402
import build_release_set as release  # noqa: E402
import check_release_dir as checks  # noqa: E402
import crash_where as cw  # noqa: E402
from image_target import expected  # noqa: E402
from test_compare_build_size import tiny_elf  # noqa: E402

BUILD = "ab" * 32
OLDER = "cd" * 32           # another commit of the same version
OTHER = {"other": (0x99, 1, 0x40100000, 2)}   # functions of another build
STATUS = {
    "version": "0.6.2-dev1", "variant": "esp8266", "build": BUILD,
    "lastCrash": {"fw": "0.6.2", "epc": "0x40100012", "addr": "0x00000000",
                  "failAddr": "0x40100040", "trace": ["0x40100090"]},
}
FUNC, DATA = 2, 1
CODE, DEBUG = 1, 2          # sections of tiny_elf()
SYMBOLS = {
    "first": (0x40, CODE, 0x40100000, FUNC),
    "second": (0x20, CODE, 0x40100040, FUNC),
    ".L1": (0, CODE, 0x40100010, 0),
    "table": (0x80, CODE, 0x40100008, DATA),
    "elsewhere": (8, DEBUG, 0x40100010, FUNC),
    "chip_rom": (0, cw.SHN_ABS, 0x40000F00, 0),
}


class CrashWhereTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)
        self.write_build(BUILD, SYMBOLS)

    def write_build(self, commit, symbols, variant="esp8266"):
        """Write firmware.elf and firmware.bin of one build."""
        elf = tiny_elf(16, symbols) + commit.encode() \
            + expected(variant).encode()
        (self.folder / "firmware.elf").write_bytes(elf)
        (self.folder / "firmware.bin").write_bytes(bytes(99) + commit.encode())

    def find(self, status, address=None, crash_build=None, built=None):
        """Run the tool on `status` with the build of setUp()."""
        path = self.folder / "status.json"
        path.write_text(json.dumps(status), encoding="utf-8")
        return cw.find(Namespace(status=path, built=built or self.folder,
                                 address=address, crash_build=crash_build))

    def refused(self, words, **changes):
        """The status with `changes` is refused with `words`."""
        with self.assertRaisesRegex(cw.CrashError, words):
            self.find({**STATUS, **changes})

    def test_names_of_a_crash(self):
        """Each code address gets its function; a call may end a function."""
        self.assertEqual(self.find(STATUS).splitlines()[-3:], [
            "epc      0x40100012  first +0x12",
            "failAddr 0x40100040  first +0x40",
            "trace    0x40100090  unknown, after second",
        ])

    def test_only_functions_are_used(self):
        """Marks, data and other sections give no names; the chip does."""
        data = (self.folder / "firmware.elf").read_bytes()
        names = [s.name for s in cw.read_symbols(data)]
        self.assertEqual(names, ["chip_rom", "first", "second"])

    def test_given_addresses(self):
        """--address needs no crash in the status."""
        status = {k: v for k, v in STATUS.items() if k != "lastCrash"}
        text = self.find(status, [0x40000F10, 0x40002000, 0x10])
        self.assertIn("0x40000f10  chip_rom +0x10\n", text)
        self.assertIn("0x40002000  unknown, after chip_rom\n", text)
        self.assertIn("0x00000010  unknown\n", text)

    def test_refused_statuses(self):
        """A status that cannot give the right names is refused."""
        self.refused("no crash", lastCrash=None)
        self.refused("no address", lastCrash={"fw": "0.6.2"})
        self.refused("from version 0.6.1",
                     lastCrash={**STATUS["lastCrash"], "fw": "0.6.1"})
        self.refused("not exactly one", build=BUILD + "-dirty")
        self.refused("not exactly one", build=BUILD[:12])
        self.refused("no published build", variant="esp8266-mine")
        self.refused("is not made from", build=OLDER)
        with self.assertRaisesRegex(cw.CrashError, "has no build"):
            self.find({"version": "0.6.2", "variant": "esp8266"})

    def test_crash_of_another_build_of_the_same_version(self):
        """The version cannot tell two builds apart: it is never "verified".

        The status shows BUILD, but the crash happened in OLDER, where other
        functions are at the same addresses.
        """
        text = self.find(STATUS)
        self.assertTrue(text.startswith(f"NOT VERIFIED: names of the build "
                                        f"esp8266 {BUILD}\n"), text)
        with self.assertRaisesRegex(cw.CrashError, "not made from"):
            self.find(STATUS, crash_build=(OLDER, "esp8266"))
        self.write_build(OLDER, OTHER)
        text = self.find(STATUS, crash_build=(OLDER, "esp8266"))
        self.assertNotIn("NOT VERIFIED", text)
        self.assertIn(OLDER, text)
        self.assertIn("epc      0x40100012  other +0x12\n", text)

    def test_crash_of_another_build_of_the_same_commit(self):
        """The commit alone does not name a build, its features count too.

        The panel crashed in "esp8266" and then got "esp8266-noshelly" of
        the same commit, where other functions are at the same addresses.
        """
        crashed = (BUILD, "esp8266")
        status = {**STATUS, "variant": "esp8266-noshelly"}
        self.assertIn("first +0x12", self.find(status, crash_build=crashed))
        self.write_build(BUILD, OTHER, "esp8266-noshelly")
        self.assertTrue(self.find(status).startswith(
            f"NOT VERIFIED: names of the build esp8266-noshelly {BUILD}\n"))
        with self.assertRaisesRegex(cw.CrashError, "is not esp8266$"):
            self.find(status, crash_build=crashed)

    def test_published_file_of_another_variant(self):
        """A known file of other features is refused by its checksum."""
        digest = cw.sha256_of(self.folder / "firmware.bin")
        app = ("0.6.2", "esp8266-noshelly")
        with mock.patch.object(cw, "known_apps", lambda: {digest: app}):
            self.refused("published 0.6.2 esp8266-noshelly, not esp8266")

    def test_crash_of_an_older_version(self):
        """With the build given by the user the version may differ."""
        crash = {**STATUS["lastCrash"], "fw": "0.6.1"}
        self.assertIn("first +0x12", self.find(
            {**STATUS, "lastCrash": crash},
            crash_build=(BUILD, "esp8266")))

    def test_kept_file(self):
        """The file of a release is used, and only for the right build."""
        for env in release.IMAGES:
            build = self.folder / ".pio" / "build" / env
            build.mkdir(parents=True)
            for name in ("firmware.elf", "firmware.bin"):
                (build / name).write_bytes((self.folder / name).read_bytes())
        with mock.patch.object(release, "ROOT", self.folder):
            kept = release.collect_elf("0.7.0", self.folder)
        self.assertEqual(kept.name, "usp-mini-0.7.0-elf.zip")
        self.assertIn("first +0x12", self.find(STATUS, built=kept))
        with self.assertRaisesRegex(cw.CrashError, "not made from"):
            self.find({**STATUS, "build": OLDER}, built=kept)
        with self.assertRaisesRegex(cw.CrashError, "has no build"):
            self.find({**STATUS, "variant": "sdc2"}, built=kept)

    def test_kept_file_of_the_version_is_found(self):
        """Without --built the file in firmware/<version>/ is taken."""
        version = STATUS["version"]
        (self.folder / version).mkdir()
        kept = self.folder / version / f"usp-mini-{version}-elf.zip"
        with zipfile.ZipFile(kept, "w") as pack:
            pack.write(self.folder / "firmware.elf", "esp8266.elf")
        args = Namespace(built=None)
        with mock.patch.object(cw, "FIRMWARE", self.folder):
            data = cw.find_elf(args, STATUS, cw.Build(BUILD, "esp8266"))
        self.assertEqual(data, (self.folder / "firmware.elf").read_bytes())

    def test_kept_file_must_belong_to_the_image(self):
        """firmware.elf of another build is not taken into a release."""
        release.check_elf("env", self.folder)
        (self.folder / "firmware.bin").write_bytes(b"another image")
        with self.assertRaises(SystemExit):
            release.check_elf("env", self.folder)

    def test_release_must_have_the_file(self):
        """From 0.7.0 on it is part of the set, with its checksum."""
        name = checks.elf_file("0.7.0")
        self.assertIn(name, checks.release_files("0.7.0"))
        self.assertNotIn(checks.elf_file("0.6.2"),
                         checks.release_files("0.6.2"))
        sums = dict.fromkeys(checks.release_files("0.7.0") - {name}, "")
        with self.assertRaisesRegex(checks.ReleaseError, name):
            checks.check_inventory(self.folder, "0.7.0", sums)
        (self.folder / "firmware.bin").unlink()
        (self.folder / name).write_bytes(b"zip")
        with self.assertRaisesRegex(checks.ReleaseError, "not in SHA256SUMS"):
            checks.check_files(self.folder, "0.7.0", {})
        listed = self.folder / "SHA256SUMS"
        release.write_sums([self.folder / name], self.folder)
        checks.check_files(self.folder, "0.7.0", checks.read_sums(listed))
        (self.folder / name).write_bytes(b"changed")
        with self.assertRaisesRegex(checks.ReleaseError, "differs"):
            checks.check_files(self.folder, "0.7.0", checks.read_sums(listed))

    def test_published_build_must_be_the_same(self):
        """Another file than the published one of that name is refused."""
        app = tuple(STATUS[k] for k in ("version", "variant"))
        with mock.patch.object(cw, "known_apps", lambda: {"0" * 64: app}):
            self.refused("differs from the published file")
        same = cw.sha256_of(self.folder / "firmware.bin")
        with mock.patch.object(cw, "known_apps", lambda: {same: app}):
            self.assertIn("first", self.find(STATUS))

    def test_every_build_has_an_environment(self):
        """Every build offered as an update can be made again."""
        ini = (ROOT / "platformio.ini").read_text(encoding="utf-8")
        builds = {board + kind for board in build_names.SLOT_BYTES
                  for kind in build_names.KINDS} - set(checks.RETIRED_BUILDS)
        for build in builds:
            self.assertIn(f"[env:{cw.environment_of(build)}]", ini)


if __name__ == "__main__":
    unittest.main()
