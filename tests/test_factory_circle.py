#!/usr/bin/env python3
"""Checks of factory_test/circle.py with a made-up panel on this computer.

The made-up panel is a small web server that changes from one program to the
next as a real Ultra does: factory firmware, loader and USP Mini, test
program, factory firmware. It holds a storage with an invented Wi-Fi.

Run: python3 tests/test_factory_circle.py
"""
import contextlib
import functools
import hashlib
import io
import json
import sys
import threading
import unittest
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch
from urllib.parse import parse_qs, urlsplit

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "factory_test"))
import circle  # noqa: E402
import reader  # noqa: E402
from littlefs import LittleFS, UserContext  # noqa: E402
from loguru import logger  # noqa: E402

NAME, PASSWORD = 'Дім "2.4"', "back\\slash 1"
KEY = "0123"
LOADER = b"\xe9loader USP-mini-Loader latest.json"
READER = "\0".join(("reader factory-reader", KEY, NAME, PASSWORD))
READER = b"\xe9" + READER.encode()
FACTORY = b"\xe9factory"


def write_config(flash, text):
    """Save /config.json as the factory firmware does."""
    files = bytearray(flash[reader.FILES])
    storage = LittleFS(
        UserContext(buffer=files), read_size=64, prog_size=64, cache_size=64,
        block_size=reader.BLOCK_SIZE,
        block_count=len(files) // reader.BLOCK_SIZE,
    )
    with storage.open("/config.json", "w", encoding="utf-8") as file:
        file.write(text)
    storage.unmount()
    flash[reader.FILES] = files


@functools.cache
def make_copy():
    """A flash with the storage of the factory firmware.

    The panel was in another Wi-Fi before: its name and password are still
    among the raw bytes, as on a real panel.
    """
    flash = bytearray(b"\xff" * reader.FLASH_SIZE)
    write_config(flash, '{"a":"Old network","p":"old password"}')
    wifi = {"a": NAME, "p": PASSWORD}
    write_config(flash, json.dumps(wifi, ensure_ascii=False))
    flash[0x2FFF00:0x300100] = bytes(range(256)) * 2
    return bytes(flash)


def copy_with(text):
    """The same flash with another /config.json."""
    flash = bytearray(make_copy())
    write_config(flash, text)
    return bytes(flash)


class Panel(ThreadingHTTPServer):
    """The state of the made-up panel, and faults a test can switch on."""

    daemon_threads = True

    def __init__(self):
        super().__init__(("127.0.0.1", 0), Handler)
        self.flash = bytearray(make_copy())
        self.program = "factory"
        self.restarted = False
        self.wifi_in_chip = False   # USP Mini forgot to clear the chip
        self.joins = True           # USP Mini joins the Wi-Fi by itself
        self.joins_again = True     # ... also after a restart
        self.bad_sector = False     # a sector cannot be written
        self.sent = []

    def install(self, body):
        """Start the program that is inside an uploaded file."""
        name = next(n for n in ("loader", "reader", "factory")
                    if b"\xe9" + n.encode() in body)
        self.sent.append(name)
        if name == "loader":
            # The download and the settings of USP Mini go over the storage.
            self.flash[0x201000:0x380000] = b"\x55" * (0x380000 - 0x201000)
            name = "usp"
        self.program = name


class Handler(BaseHTTPRequestHandler):
    """Answers of the program that runs now."""

    def log_message(self, fmt, *args):
        """Keep the test output clean."""

    def reply(self, body, code=200):
        """Send bytes, a text or an object as JSON."""
        if isinstance(body, dict):
            body = json.dumps(body)
        body = body.encode() if isinstance(body, str) else body
        self.send_response(code)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def report(self):
        """What the test program tells."""
        store = bytes(self.server.flash[reader.STORE])
        return {"shaNow": hashlib.sha256(store).hexdigest(),
                "chipHasName": self.server.wifi_in_chip}

    def status(self):
        """The status of USP Mini, as far as the test reads it."""
        panel = self.server
        joined = panel.joins_again if panel.restarted else panel.joins
        return {"fw": "USP Mini", "version": "0.6.2", "variant": "esp8266",
                "mode": "sta" if joined else "ap", "connected": joined,
                "miniRestart": "button" if panel.restarted else "update"}

    def do_GET(self):
        """Pages of the factory firmware, USP Mini and the test program."""
        url = urlsplit(self.path)
        args = {k: v[0] for k, v in parse_qs(url.query).items()}
        page = (self.server.program, url.path)
        if page == ("factory", "/v.json"):
            self.reply({"m": "SmallTV-Ultra", "v": circle.FACTORY_VERSION})
        elif page == ("usp", "/api/status"):
            self.reply(self.status())
        elif page == ("reader", "/info"):
            self.reply({"version": "factory-reader"})
        elif page[0] == "reader" and args.get("key") != KEY:
            self.reply("key", 403)
        elif page == ("reader", "/reader"):
            self.reply(self.report())
        elif page == ("reader", "/flash"):
            start, size = int(args["at"]), int(args["len"])
            self.reply(bytes(self.server.flash[start:start + size]))
        else:
            self.reply("Not found", 404)

    def do_POST(self):
        """A firmware file, a sector of the storage or a restart."""
        body = self.rfile.read(int(self.headers.get("Content-Length", 0)))
        url = urlsplit(self.path)
        panel = self.server
        if url.path == "/api/reboot":
            panel.restarted = True
        elif url.path == "/store":
            if panel.bad_sector:
                self.reply("flash", 500)
                return
            start = int(parse_qs(url.query)["at"][0])
            data = bytes.fromhex(body.decode())
            panel.flash[start:start + len(data)] = data
        else:
            panel.install(body)
        self.reply("ok")


class CircleTest(unittest.TestCase):
    """The commands against the made-up panel."""

    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)
        self.panel = Panel()
        threading.Thread(target=self.panel.serve_forever, daemon=True).start()
        self.addCleanup(self.panel.server_close)
        self.addCleanup(self.panel.shutdown)
        self.host = f"127.0.0.1:{self.panel.server_port}"
        for name, data in (("copy", make_copy()), ("loader", LOADER),
                           ("reader", READER), ("factory", FACTORY)):
            (self.folder / name).write_bytes(data)
        digest = hashlib.sha256(make_copy()).hexdigest()
        (self.folder / "copy.sha256").write_text(f"{digest}  copy\n")
        self.key_file = key_file = self.folder / "ReaderKey.h"
        key_file.write_text(f'#define READER_KEY "{KEY}"\n')
        md5 = hashlib.md5(FACTORY).hexdigest()
        for place, name, value in (
                (circle, "PAUSE_SECONDS", 0.01),
                (circle, "INSTALL_SECONDS", 0.3),
                (circle, "RESTART_SECONDS", 0.3),
                (circle, "FACTORY_MD5", md5),
                (reader, "KEY_FILE", key_file)):
            patcher = patch.object(place, name, value)
            patcher.start()
            self.addCleanup(patcher.stop)

    def run_command(self, command):
        """Run one command with all files; return its exit code and log."""
        args = [command, self.host]
        for name in ("copy", "loader", "reader", "factory"):
            args += [f"--{name}", str(self.folder / name)]
        log = io.StringIO()
        logger.remove()
        logger.add(log, format="{message}")
        return circle.main(args), log.getvalue()

    def test_circle(self):
        """The whole way: the panel ends as it began."""
        code, log = self.run_command("circle")
        self.assertEqual(code, 0, log)
        self.assertEqual(self.panel.sent, ["loader", "reader", "factory"])
        self.assertEqual(self.panel.program, "factory")
        self.assertEqual(bytes(self.panel.flash), make_copy())
        self.assertNotIn(PASSWORD, log)

    def test_no_join(self):
        """USP Mini that does not join by itself fails the test."""
        self.panel.joins = False
        code, log = self.run_command("circle")
        self.assertEqual(code, 1)
        self.assertIn("USP Mini joined the Wi-Fi by itself", log)
        self.assertEqual(self.panel.sent, ["loader"])

    def test_no_join_after_restart(self):
        """The network must be in the settings, not only in the chip."""
        self.panel.joins_again = False
        code, log = self.run_command("forward")
        self.assertEqual(code, 1)
        self.assertIn("after a restart", log)

    def test_network_left_in_chip(self):
        """A failure, but the panel still gets its factory firmware back."""
        self.panel.wifi_in_chip = True
        code, log = self.run_command("circle")
        self.assertEqual(code, 1)
        self.assertIn("left a network in the chip", log)
        self.assertEqual(self.panel.program, "factory")
        self.assertEqual(bytes(self.panel.flash), make_copy())

    def test_back_after_broken_run(self):
        """The factory firmware is sent only with a whole storage, and the
        way back can be started again."""
        self.panel.program = "usp"
        self.panel.flash[0x300000] ^= 1
        self.panel.bad_sector = True
        self.assertEqual(self.run_command("back")[0], 1)
        self.assertEqual(self.panel.sent, ["reader"])
        self.panel.bad_sector = False
        self.assertEqual(self.run_command("back")[0], 0)
        self.assertEqual(self.panel.sent, ["reader", "factory"])

    def test_files_checked_first(self):
        """A wrong file stops the test before the panel gets anything."""
        changed = bytearray(make_copy())
        changed[0x180000] ^= 1
        for name, data in (("copy", b"short"), ("copy", bytes(changed)),
                           ("copy.sha256", b""), ("factory", b"\xe9other"),
                           ("loader", b"text"), ("loader", READER),
                           ("reader", b""), ("reader", LOADER),
                           ("reader", READER.replace(KEY.encode(), b"4")),
                           ("ReaderKey.h", b"#define READER_KEY\n")):
            with self.subTest(name):
                good = (self.folder / name).read_bytes()
                (self.folder / name).write_bytes(data)
                self.assertEqual(self.run_command("circle")[0], 1)
                (self.folder / name).write_bytes(good)
        self.key_file.unlink()
        self.assertEqual(self.run_command("circle")[0], 1)
        self.assertEqual(self.panel.sent, [])

    def test_changed_copy_after_broken_run(self):
        """The way back never writes a copy that has changed."""
        self.panel.program = "reader"
        self.panel.flash[0x300000] ^= 1
        before = bytes(self.panel.flash)
        changed = bytearray(make_copy())
        changed[0x180000] ^= 1
        (self.folder / "copy").write_bytes(changed)
        code, log = self.run_command("back")
        self.assertEqual(code, 1)
        self.assertIn("has changed", log)
        self.assertEqual(bytes(self.panel.flash), before)
        self.assertEqual(self.panel.sent, [])

    def test_key_not_in_log(self):
        """Another key on the panel, or no panel at all: the log names the
        problem, not the key."""
        key = "secret77"
        self.key_file.write_text(f'#define READER_KEY "{key}"\n')
        reader_file = self.folder / "reader"
        reader_file.write_bytes(READER.replace(KEY.encode(), key.encode()))
        self.panel.program = "reader"
        code, log = self.run_command("back")
        self.assertEqual(code, 1)
        self.assertIn("HTTP 403", log)
        self.assertNotIn(key, log)
        self.host = "127.0.0.1:1"
        with patch.object(circle, "reader_runs", return_value=True):
            code, log = self.run_command("back")
        self.assertEqual(code, 1)
        self.assertIn("ConnectionError", log)
        self.assertNotIn(key, log)

    def test_wrong_start(self):
        """Another program than expected on the panel gets no file."""
        self.assertEqual(self.run_command("back")[0], 1)
        self.panel.program = "usp"
        self.assertEqual(self.run_command("circle")[0], 1)
        self.assertEqual(self.panel.sent, [])

    def test_copy(self):
        """The copy is whole, private, and never written over another one."""
        self.panel.program = "reader"
        target = self.folder / "copy"
        self.assertEqual(self.run_command("copy")[0], 1)
        target.unlink()
        self.assertEqual(self.run_command("copy")[0], 0)
        self.assertEqual(target.read_bytes(), make_copy())
        self.assertEqual(target.stat().st_mode & 0o777, 0o600)
        self.assertEqual(reader.read_copy(target), make_copy())


class KeyFileTest(unittest.TestCase):
    """ReaderKey.h is made from the copy."""

    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.path = Path(folder.name) / "ReaderKey.h"
        patcher = patch.object(reader, "KEY_FILE", self.path)
        patcher.start()
        self.addCleanup(patcher.stop)

    def test_made(self):
        """Name and password are in it, only for the owner; a new key."""
        reader.write_key_file(make_copy())
        text = self.path.read_text(encoding="utf-8")
        self.assertIn('READER_NAME "Дім \\"2.4\\""\n', text)
        self.assertIn('READER_PASSWORD "back\\\\slash 1"\n', text)
        self.assertEqual(self.path.stat().st_mode & 0o777, 0o600)
        key = reader.read_key()
        reader.write_key_file(make_copy())
        self.assertNotEqual(reader.read_key(), key)

    def test_old_network(self):
        """The network of now is taken, not one from before."""
        self.assertIn(b"Old network", make_copy())
        self.assertEqual(reader.find_wifi(make_copy()), (NAME, PASSWORD))

    def test_longest(self):
        """The longest name and password, and an open network."""
        for name, password in (("я" * 16, "p" * 64), ("Home", "")):
            copy = copy_with(json.dumps({"a": name, "p": password}))
            self.assertEqual(reader.find_wifi(copy), (name, password))

    def test_no_network(self):
        """A file that is not as expected: nothing is guessed, and the key
        file from before stays as it was."""
        self.path.write_bytes(b"from before")
        copies = [b"\xff" * reader.FLASH_SIZE]
        copies += map(copy_with, (
            "", "{", "[]", '"Home"', "null", "{}", '{"p":"1"}', '{"a":"Home"}',
            '{"a":"","p":""}', '{"a":5,"p":"1"}', '{"a":"Home","p":12345678}',
            '{"a":"Home","p":null}', '{"a":["Home"],"p":"1"}',
            '{"a":"Ho\\nme","p":"1"}', '{"a":"\\ud800","p":"1"}',
            json.dumps({"a": "я" * 16 + "n", "p": "1"}),
            json.dumps({"a": "Home", "p": "p" * 65}),
        ))
        file = self.path.with_name("copy")
        for number, copy in enumerate(copies):
            with self.subTest(number):
                file.write_bytes(copy)
                digest = hashlib.sha256(copy).hexdigest()
                reader.digest_path(file).write_text(digest)
                logger.remove()
                code = circle.main(["prepare", "--copy", str(file)])
                self.assertEqual(code, 1)
                self.assertEqual(self.path.read_bytes(), b"from before")


class CommandLineTest(unittest.TestCase):
    """Wrong command lines."""

    def test_missing(self):
        """An address or a file that is missing is named."""
        for args in (["circle"], ["back", "192.0.2.1", "--copy", "x"]):
            with contextlib.redirect_stderr(io.StringIO()) as text, \
                    self.assertRaises(SystemExit):
                circle.parse_args(args)
            self.assertIn("missing", text.getvalue())


if __name__ == "__main__":
    unittest.main()
