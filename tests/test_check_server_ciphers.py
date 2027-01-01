#!/usr/bin/env python3
"""Tests of tools/check_server_ciphers.py, without the Internet.

Run: python3 tests/test_check_server_ciphers.py
"""
import ssl
import sys
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import check_server_ciphers as tool  # noqa: E402


class ServerCipherTests(unittest.TestCase):
    def test_names(self):
        """OpenSSL knows every cipher of the panel under the made name."""
        names = tool.panel_ciphers()
        self.assertGreater(len(names), 10)
        self.assertIn("ECDHE-RSA-CHACHA20-POLY1305", names)
        self.assertIn("AES128-SHA", names)
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
        for name in (*names, *tool.LEFT_OUT):
            with self.subTest(name):
                context.set_ciphers(name + ":@SECLEVEL=0")
                self.assertIn(name, [one["name"] for one in context.get_ciphers()])

    def test_servers(self):
        hosts = tool.panel_hosts()
        for host in ("kyiv.digital", "neptun.in.ua", "siren.pp.ua", "raw.githubusercontent.com"):
            self.assertIn(host, hosts)

    def test_rsa_only_server(self):
        """The server with its own list is found, and so is that list."""
        self.assertEqual(tool.rsa_only_hosts(), ["api.alerts.in.ua"])
        self.assertIn("api.alerts.in.ua", tool.panel_hosts())
        ciphers = tool.panel_ciphers("kRsaCiphers")
        self.assertEqual(ciphers, ["ECDHE-RSA-CHACHA20-POLY1305", "ECDHE-RSA-AES128-GCM-SHA256"])

    def test_two_tables(self):
        """Each server is asked with its own list; one poor answer fails."""
        full, short = tool.panel_ciphers(), tool.panel_ciphers("kRsaCiphers")
        for taken, code in ((2, 0), (1, 1)):
            asked = {}

            def ask(host, ciphers):
                asked[host] = ciphers
                return ciphers[0], "", ciphers[:taken if ciphers == short else 3]
            with mock.patch.object(tool, "ask", ask), mock.patch("sys.argv", ["tool"]), \
                    mock.patch("builtins.print"):
                self.assertEqual(tool.main(), code)
            self.assertEqual(asked.pop("api.alerts.in.ua"), short)
            self.assertGreater(len(asked), 5)
            self.assertTrue(all(ciphers == full for ciphers in asked.values()))

    def test_whole_offer_counts(self):
        """Single ciphers that work do not make up for a refused whole list."""
        for name in ("kCiphers", "kRsaCiphers"):
            ciphers = tool.panel_ciphers(name)
            for whole_works in (False, True):
                def pick(_, offer):
                    return offer[0] if len(offer) == 1 or whole_works else ""
                with self.subTest(name, whole_works=whole_works), \
                        mock.patch.object(tool, "pick", pick), mock.patch("builtins.print"):
                    self.assertEqual(tool.report("x", ["a.b"], ciphers), whole_works)

    def test_ask(self):
        """The server takes one cipher of the list and prefers CCM."""
        def pick(_, ciphers):
            return next((name for name in ("AES128-CCM", "AES128-SHA") if name in ciphers), "")
        with mock.patch.object(tool, "pick", pick):
            self.assertEqual(tool.ask("a.b", ["AES256-SHA", "AES128-SHA"]),
                             ("AES128-SHA", "AES128-CCM", ["AES128-SHA"]))

    def test_no_answer(self):
        """Silence only for the panel is an error, silence for all is not."""
        for others, answer in ((True, ("", "", [])), (False, None)):
            with mock.patch.object(tool, "pick", side_effect=TimeoutError), \
                    mock.patch.object(tool, "answers_computer", return_value=others):
                self.assertEqual(tool.ask("a.b", ["AES128-SHA"]), answer)

    def test_table(self):
        lines = tool.table({"a.b": ("X", "", ["ECDHE-ECDSA-X", "Y", "Z"]), "c.d": None})
        self.assertEqual(lines[2:], ["| a.b | X | none | 3 | 1 / 2 |",
                                     "| c.d | no connection | | | |"])


if __name__ == "__main__":
    unittest.main()
