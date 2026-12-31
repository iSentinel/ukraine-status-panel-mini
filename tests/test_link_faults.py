#!/usr/bin/env python3
"""Checks the bad connections of the made-up panel (tools/link_faults.py).

What the settings page does with them: tests/bad_link.cjs.

Run: python3 tests/test_link_faults.py
"""
import http.client
import json
import sys
import threading
import unittest
from http.server import ThreadingHTTPServer
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import link_faults  # noqa: E402
import mock_panel  # noqa: E402


class OrderTests(unittest.TestCase):
    def test_one_in_three(self):
        faults = link_faults.LinkFaults()
        faults.set(" cut 3\n")
        self.assertEqual([faults.next() for _ in range(6)], ["good", "good", "cut"] * 2)

    def test_wrong_orders_change_nothing(self):
        faults = link_faults.LinkFaults()
        for text in ("", "bad", "cut 0", "cut -1", "cut 3 4", "cut 99999"):
            with self.subTest(text), self.assertRaises(ValueError):
                faults.set(text)
        self.assertEqual((faults.mode, faults.every), ("good", 1))


class PanelTests(unittest.TestCase):
    def setUp(self):
        self.addCleanup(mock_panel.Panel.faults.set, "good")
        self.server = ThreadingHTTPServer(("127.0.0.1", 0), mock_panel.Panel)
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.server.shutdown)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()

    def ask(self, method, path, body=None):
        """Send one request; return the code and the answer."""
        connection = http.client.HTTPConnection(*self.server.server_address, timeout=5)
        self.addCleanup(connection.close)
        connection.request(method, path, body)
        answer = connection.getresponse()
        return answer.status, answer.read()

    def order(self, text):
        """Change the fault as curl does; return the code."""
        return self.ask("POST", "/mock/link", text)[0]

    def test_faults(self):
        self.assertEqual(self.order("cut"), 200)
        with self.assertRaises(http.client.IncompleteRead):
            self.ask("GET", "/api/config")
        self.order("close")
        with self.assertRaises(http.client.RemoteDisconnected):
            self.ask("GET", "/api/status")
        self.order("error")
        self.assertEqual(self.ask("GET", "/api/status")[0], 503)
        self.assertEqual(self.ask("GET", "/")[0], 200, "the page always opens")

    def test_waits(self):
        for fault, seconds in link_faults.WAIT_SEC.items():
            self.order(fault)
            with self.subTest(fault), mock.patch.object(link_faults.time, "sleep") as sleep:
                if fault == "silent":
                    with self.assertRaises(http.client.RemoteDisconnected):
                        self.ask("GET", "/api/status")
                else:
                    self.assertTrue(json.loads(self.ask("GET", "/api/status")[1])["connected"])
                sleep.assert_called_with(seconds)

    def test_wrong_order(self):
        self.assertEqual(self.order("nonsense"), 400)
        self.assertEqual(self.ask("GET", "/api/status")[0], 200)


if __name__ == "__main__":
    unittest.main()
