#!/usr/bin/env python3
"""An own build keeps the settings of features it does not have (#569).

The real src/Settings.cpp is built on this computer: once with every
feature and once without each one. For every such build:
1. the settings file of the full build is the same after a save, but for
   the one setting that was changed, and the full build takes it again;
2. a factory reset erases the settings of the left out feature too;
3. when the old file cannot be read, a save fails and the file stays as
   it was; the next save works and keeps everything;
4. a new panel starts;
5. a save of a ready-made build writes its own settings only, as before.

A new setting inside "#if USP_MINI_..." makes this test fail until
markLeftOut() in src/Settings.cpp knows it.

Run: ARDUINOJSON=<folder> python3 tests/test_settings_kept.py (needs g++;
no device, no network).
"""
import json
import os
import re
import subprocess
import sys
import tempfile
import unittest
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from feature_list import FEATURES, with_dependents  # noqa: E402

SOURCE = ROOT / "tests" / "settings_kept.cpp"
# Settings that differ from a new panel in every group.
FULL = re.search(r'kFull = R"\((.*?)\)"',
                 (ROOT / "tests" / "test_settings.cpp").read_text(encoding="utf-8"), re.S)[1]
MORE = {
    "mode": "mini",
    "mqtt": {"enabled": True, "host": "192.168.1.10", "user": "panel", "pass": "broker-secret",
             "topic": "home/panel", "widgetTopic": "home/values", "commands": True},
    "aida64": {"enabled": True, "host": "192.168.1.20", "port": 8080},
    "alertRelay": {"enabled": True, "host": "192.168.1.30", "key": "0123456789abcdef" * 2},
}

MORE_CLOCK = {
    "miniScreens": 0xFFFF,   # every screen there is
    "miniMeds": "1111100 2027-01-05 15:20 ---------- 08:00,20:00 Made up|1 tablet",
    "miniMedsPrivate": True,
}


def flags_without(off):
    """Compiler flags of a build with every feature but the ones in `off`."""
    return [f"-D{feature.flag}={int(feature.flag not in off)}" for feature in FEATURES]


def build(folder, name, flags):
    """Compile the program with these flags; returns its path."""
    program = Path(folder) / name
    subprocess.run(["g++", "-O0", "-std=c++17", f"-I{ROOT / 'tests/host_settings'}",
                    f"-I{ROOT / 'src'}", f"-I{os.environ['ARDUINOJSON']}", *flags,
                    str(SOURCE), "-o", str(program)], check=True)
    return program


def run(program, config, what="save"):
    """The settings file the panel leaves after it started with `config`.

    `what` happens to it: see tests/settings_kept.cpp. Its exit code says
    which step went wrong.
    """
    path = program.with_suffix(".json")
    path.write_text(json.dumps(config, ensure_ascii=False), encoding="utf-8")
    result = subprocess.run([program, path, str(what)], capture_output=True, check=True)
    return json.loads(result.stdout)


class SettingsKeptTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        """Build everything once; a few at a time."""
        cls.folder = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.folder.cleanup)
        cls.off = {feature.name: with_dependents({feature.flag}) for feature in FEATURES}
        jobs = {name: ["-DUSP_CUSTOM_BUILD", *flags_without(off)]
                for name, off in cls.off.items()}
        jobs["full"] = flags_without(set())
        jobs["ready"] = flags_without(cls.off["mqtt"])
        with ThreadPoolExecutor(os.cpu_count()) as pool:
            built = pool.map(lambda job: build(cls.folder.name, *job), jobs.items())
            cls.programs = dict(zip(jobs, built))
        given = {**json.loads(FULL), **MORE}
        given["clock"].update(MORE_CLOCK)
        cls.full = run(cls.programs["full"], given)

    def test_the_full_file_has_everything(self):
        """Otherwise the other tests would not notice a loss."""
        for group in ("mqtt", "aida64", "alertRelay"):
            with self.subTest(group):
                self.assertLessEqual(MORE[group].items(), self.full[group].items())
        self.assertLessEqual(json.loads(FULL)["clock"].keys(), self.full["clock"].keys())
        for key in ("miniMeds", "miniMedsPrivate"):
            self.assertEqual(self.full["clock"][key], MORE_CLOCK[key])

    def test_every_setting_survives_a_save(self):
        for name in self.off:
            with self.subTest(without=name):
                saved = run(self.programs[name], self.full)
                self.assertEqual(saved, self.full)
                # Back to the full build: it takes every setting again
                self.assertEqual(run(self.programs["full"], saved), self.full)

    def test_reset_erases_them(self):
        for name in self.off:
            with self.subTest(without=name):
                text = json.dumps(run(self.programs[name], self.full, "reset"))
                for secret in ("broker-secret", "channel-key-1", "192.168.1.", "home-pass-1",
                               "0123456789abcdef", "Made up"):
                    self.assertNotIn(secret, text)

    def test_old_file_cannot_be_read(self):
        """It does not open, or the reading stops early."""
        size = len(json.dumps(self.full, ensure_ascii=False).encode())
        for readable in (0, 1, size // 2, size - 1):
            with self.subTest(readable=readable):
                self.assertEqual(run(self.programs["mqtt"], self.full, readable), self.full)

    def test_new_panel(self):
        self.assertEqual(run(self.programs["mqtt"], {}, "new")["brightness"], 41)

    def test_ready_made_build(self):
        """The owner's choice of 18.12.2026: it leaves them out."""
        saved = run(self.programs["ready"], self.full)
        self.assertEqual(saved, {k: v for k, v in self.full.items() if k != "mqtt"})


if __name__ == "__main__":
    unittest.main()
