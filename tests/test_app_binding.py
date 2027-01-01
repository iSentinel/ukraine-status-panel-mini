"""Regression tests for host-side board matching. No device access."""
import hashlib
import json
import re
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import MagicMock, patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import check_app as guard
import keep_known_apps as keep

# The host runner requires loguru but need not install the optional HTTP client.
http = MagicMock()
http.RequestException = OSError
with patch.dict(sys.modules, {"requests": http, "requests.auth": MagicMock()}):
    import ota_upload as ota

STABLE = ROOT / "firmware/0.5.4"
IMAGE = STABLE / "usp-mini-0.5.4.bin"
STATUS = dict(fw="USP Mini", version="0.5.3", variant="esp8266", uptime=300,
              freeSketchBytes=1100000, heap=26000, maxblk=16000)


class GuardTest(unittest.TestCase):
    """Check same-chip failures and CLI boundaries."""

    def test_matrix(self):
        rows = json.loads(guard.CATALOG.read_text())
        self.assertEqual(len(rows), len(set(map(tuple, rows.values()))))
        variants = {v for version, v in rows.values() if version == "0.6.0-rc1"}
        self.assertEqual(variants, set(guard.VARIANTS))
        for variant, board in guard.VARIANTS.items():
            app = guard.App("0.6.0-rc1", variant, board, guard.LAYOUTS[board], "")
            for target in guard.LAYOUTS:
                if target == board:
                    guard.match(app, target, variant)
                else:
                    with self.assertRaises(ValueError):
                        guard.match(app, target)
                state = dict(STATUS, variant=target)
                if target == board and board in guard.WEB_BOARDS:
                    guard.panel_check(app, state)
                else:
                    with self.assertRaises(ValueError):
                        guard.panel_check(app, state)

    def test_published(self):
        files = sorted(STABLE.glob("*.bin"))
        self.assertEqual(len(files), 8)
        for path in files:
            raw = path.read_bytes()
            if "loader" in path.name:
                with self.assertRaises(ValueError):
                    guard.identify(raw)
                continue
            app = guard.identify(raw)
            self.assertEqual(app.board, "sdc2" if "-sdc2" in path.name else "esp8266")
            self.assertEqual(app.version, "0.5.4")
            for bad in (raw[:-1], raw + b"\0", raw[:7] + bytes([raw[7] ^ 1]) + raw[8:]):
                with self.assertRaises(ValueError):
                    guard.identify(bad)

    def test_released_files(self):
        """Every published update is known, a loader or factory file is not."""
        updates = 0
        for path in sorted((ROOT / "firmware").glob("*/*.bin")):
            raw = path.read_bytes()
            if "loader" in path.name or "factory" in path.name:
                with self.assertRaises(ValueError):
                    guard.identify(raw)
                continue
            app = guard.identify(raw)
            updates += 1
            self.assertEqual(app.version, path.parent.name)
            for board in guard.LAYOUTS:
                if board != app.board:
                    with self.assertRaises(ValueError):
                        guard.match(app, board)
            with self.assertRaises(ValueError):
                guard.identify(raw[:-1] + bytes([raw[-1] ^ 1]))
        # Six files of 0.5.4 and the 14 or more of at least one later version.
        self.assertGreaterEqual(updates, 6 + 14)

    def test_removed_folder(self):
        """The files of 0.6.1 are known without a folder in firmware/."""
        app = "8d676acb35a079a659bfeb70907852028031c8422fb3445c857c99d3f76e85c0"
        loader = "01a2ba4d0d328cd7f796722409eb19518333bef681296ae315a6981fa2e29f7e"
        factory = "c84a3227994a7f6efc73dd02332d2b7f8c57ca494e47915245f245755668d0cc"
        with patch.object(guard, "published_apps", return_value={}):
            known = guard.known_apps()
        self.assertEqual(tuple(known[app]), ("0.6.1", "esp8266-noshelly"))
        self.assertNotIn(loader, known)
        self.assertNotIn(factory, known)

    def test_older_versions(self):
        """A version stays known after its folder is deleted."""
        notes = (ROOT / "RELEASE_NOTES.md").read_text(encoding="utf-8")
        versions = re.findall(
            r"^# (?:Ukraine Status Panel Mini )?(\d+\.\d+\.\d+)$", notes, re.M)
        self.assertIn("0.6.1", versions)
        known = {version for version, _ in guard.known_apps().values()}
        # The newest text is written before its files are published.
        for version in versions[1:]:
            self.assertIn(version, known, "run tools/keep_known_apps.py "
                          "before the folder is deleted")

    def test_keep_before_deleting(self):
        """The helper adds the files of one version and keeps the others."""
        rows = {"b" * 64: ("9.0.0", "esp8266"), "c" * 64: ("9.1.0", "sdc2")}
        with tempfile.TemporaryDirectory() as folder:
            catalog = Path(folder) / "known_apps.json"
            catalog.write_text(keep.catalog_text({"a" * 64: ("8.0.0", "c2")}))
            with patch.object(keep, "CATALOG", catalog), \
                    patch.object(keep, "published_apps", return_value=rows):
                with patch.object(sys, "argv", ["keep", "9.0.0"]):
                    keep.main()
                self.assertEqual(json.loads(catalog.read_text()), {
                    "a" * 64: ["8.0.0", "c2"], "b" * 64: ["9.0.0", "esp8266"]})
                with patch.object(sys, "argv", ["keep", "7.0.0"]), \
                        patch("sys.stderr"), self.assertRaises(SystemExit):
                    keep.main()

    def test_own_build(self):
        """A test build needs its exact SHA-256 and the right panel."""
        path = ROOT / "firmware/0.6.2/usp-mini-0.6.2-nopower.bin"
        raw = path.read_bytes()
        digest = hashlib.sha256(raw).hexdigest()
        with patch.object(guard, "known_apps", return_value={}):
            for allowed in (None, "0" * 64):
                with self.assertRaises(ValueError):
                    guard.identify(raw, allowed)
            app = guard.identify(raw, digest)
            self.assertEqual(app.variant, "esp8266-nopower")
            good = dict(STATUS, version="0.7.0-dev1", variant=app.variant,
                        imageTarget=guard.expected(app.variant))
            guard.panel_check(app, good, after=True)
            for other in ("esp8266", "sdc2-nopower"):
                bad = dict(good, variant=other,
                           imageTarget=guard.expected(other))
                with self.assertRaises(ValueError):
                    guard.panel_check(app, bad, after=True)
            self.assertEqual(self.simulate([STATUS, STATUS, good], image=path,
                                           sha256=digest), 0)
            self.assertEqual(self.simulate([STATUS], image=path), 1)
            loader = (STABLE / "usp-mini-loader-0.5.4.bin").read_bytes()
            with self.assertRaises(ValueError):
                guard.identify(loader, hashlib.sha256(loader).hexdigest())

    def test_back_from_a_chosen_set(self):
        """A panel with "<board>-custom" takes the usual builds of its board."""
        path = ROOT / "firmware/0.6.2/usp-mini-0.6.2.bin"
        app = guard.identify(path.read_bytes())
        target = guard.expected("esp8266")
        own = dict(STATUS, version="0.7.0", variant="esp8266-custom", imageTarget=target)
        usual = dict(own, version="0.6.2", variant=app.variant,
                     imageTarget=guard.expected(app.variant))
        self.assertEqual(self.simulate([own, own, usual], image=path), 0)
        # After the upload it still has the old name: the new file did not start
        self.assertEqual(self.simulate([own, own, own], image=path), 1)
        for bad in (dict(own, variant="sdc2-custom"), dict(own, variant="other-custom"),
                    dict(own, imageTarget=guard.expected("sdc2"))):
            with self.assertRaises(ValueError):
                guard.panel_check(app, bad)

    def test_upload_of_a_chosen_set(self):
        """The file is known by its SHA-256, and the panel must take its name."""
        path = ROOT / "firmware/0.6.2/usp-mini-0.6.2-nopower.bin"
        raw = path.read_bytes().replace(b"esp8266-nopower\0", b"esp8266-custom\0\0")
        digest = hashlib.sha256(raw).hexdigest()
        with self.assertRaises(ValueError):
            guard.identify(raw)
        # The checksum inside the file does not fit the changed name
        with patch.object(guard, "esp8266"):
            app = guard.identify(raw, digest)
        self.assertEqual((app.variant, app.board), ("esp8266-custom", "esp8266"))
        booted = dict(STATUS, version="0.7.0", variant="esp8266-custom",
                      imageTarget=guard.expected("esp8266-nopower"))
        guard.panel_check(app, STATUS)
        guard.panel_check(app, booted, after=True)
        with self.assertRaises(ValueError):
            guard.panel_check(app, dict(booted, variant="esp8266-nopower"), after=True)
        # From one chosen set to another: the name is the same, only the
        # target shows which of them runs
        for other in ("esp8266", "esp8266-noshelly"):
            old = dict(booted, imageTarget=guard.expected(other))
            guard.panel_check(app, old)
            with self.assertRaises(ValueError):
                guard.panel_check(app, old, after=True)
        silent = {key: booted[key] for key in booted if key != "imageTarget"}
        with self.assertRaises(ValueError):
            guard.panel_check(app, silent, after=True)

    def test_panel_record(self):
        app = guard.identify(IMAGE.read_bytes())
        status = dict(STATUS, version="0.6.0-rc2")
        with self.assertRaises(ValueError):
            guard.panel_check(app, status)
        status["version"] = "0.6.0-rc3"
        with self.assertRaises(ValueError):
            guard.panel_check(app, status)
        status["version"] = "0.6.0-rc5"
        with self.assertRaises(ValueError):
            guard.panel_check(app, status)
        self.assertTrue(guard.requires_descriptor(status["version"]))
        self.assertFalse(guard.requires_descriptor("0.6.0-rc3"))
        status["imageTarget"] = "@USP1:app:sdc2:dual180:S!"
        with self.assertRaises(ValueError):
            guard.panel_check(app, status)
        status["imageTarget"] = "@USP1:app:esp8266:4m1m:S!"
        guard.panel_check(app, status)
        with self.assertRaises(ValueError):
            guard.panel_check(app._replace(version="0.6.0-rc1"), status)

    def test_bad_status(self):
        app = guard.identify(IMAGE.read_bytes())
        for state in [None, {}, dict(STATUS, fw="other"), dict(STATUS, version=""),
                      dict(STATUS, variant=[]), dict(STATUS, variant="esp8266-other")]:
            with self.assertRaises(ValueError):
                guard.panel_check(app, state)
        guard.panel_check(app, dict(STATUS, variant="esp8266-full"))

    def simulate(self, statuses, check=False, image=IMAGE, code=200, body="OK",
                 sha256=None):
        """Use the real main function with an isolated HTTP adapter."""
        http.reset_mock()
        args = SimpleNamespace(user="", password="", host="test.invalid",
                               image=image, yes=True, check_only=check,
                               sha256=sha256)
        http.get.side_effect = [MagicMock(status_code=200, **{"json.return_value": s})
                                for s in statuses]
        http.post.return_value = MagicMock(status_code=code, text=body)
        with patch.object(ota, "parse_args", return_value=args), patch("time.sleep"):
            return ota.main()

    def test_no_post(self):
        self.assertEqual(self.simulate([STATUS], check=True), 0)
        http.post.assert_not_called()
        for states in ([dict(STATUS, variant="sdc2")], [dict(STATUS, maxblk=4096)],
                       [dict(STATUS, freeSketchBytes=20000)], [dict(STATUS, heap=1)],
                       [STATUS, dict(STATUS, variant="esp8266-nopower")],
                       [STATUS, dict(STATUS, version="0.5.2")],
                       [STATUS, dict(STATUS, heap=100)]):
            self.assertEqual(self.simulate(states), 1)
            http.post.assert_not_called()
        loader = STABLE / "usp-mini-loader-0.5.4.bin"
        self.assertEqual(self.simulate([], image=loader), 1)
        http.get.assert_not_called()
        http.post.assert_not_called()

    def test_upload_interruption(self):
        """One failed upload must not trigger a second transmission."""
        http.post.side_effect = OSError("write timed out")
        try:
            self.assertEqual(self.simulate([STATUS, STATUS]), 1)
            http.post.assert_called_once()
            self.assertEqual(http.post.call_args.kwargs["timeout"], 180)
            self.assertFalse(http.post.call_args.kwargs["allow_redirects"])
        finally:
            http.post.side_effect = None

    def test_result(self):
        good = dict(STATUS, version="0.5.4", variant="esp8266-noshelly")
        self.assertEqual(self.simulate([STATUS, STATUS, good]), 0)
        self.assertFalse(http.post.call_args.kwargs["allow_redirects"])
        self.assertFalse(http.get.call_args.kwargs["allow_redirects"])
        self.assertEqual(http.post.call_args.kwargs["files"]["firmware"][1], IMAGE.read_bytes())
        for final in (STATUS, dict(good, variant="esp8266"), dict(good, version="0.5.3")):
            self.assertEqual(self.simulate([STATUS, STATUS, final]), 1)
        for code, body in [(200, "unrelated"), (307, "OK"), (500, "error")]:
            self.assertEqual(self.simulate([STATUS, STATUS], code=code, body=body), 1)


if __name__ == "__main__":
    unittest.main()
