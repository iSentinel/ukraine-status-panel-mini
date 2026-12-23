#!/usr/bin/env python3
"""Offline tests of the MQTT acceptance runner, no broker or panel needed."""
import contextlib
import io
import json
from pathlib import Path
import sys
from types import SimpleNamespace
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import mqtt_widget_acceptance as qa

IDENTITY = dict(fw="USP Mini", version="0.6.1", variant="esp8266", build="a" * 40)
CONFIG = SimpleNamespace(topic="usp-test/ultra", broker="192.168.1.10", port=1883)


class FakePanel:
    """Simulate expected endpoint behaviour; not a real firmware parser."""
    def __init__(self):
        self.now = 0
        self.heard = 24
        self.widget = {"fresh": False}
        self.expiry = None
        self.error = ""
        self.active = False
        self.published = []
        self.topic = CONFIG.topic
        self.drop = False
        self.early = False

    def clock(self):
        return self.now

    def sleep(self, seconds):
        self.now += seconds

    def get(self, path):
        if path == "/api/status":
            return dict(IDENTITY, mqtt="online", mqttListen="on", miniAlertError="",
                        miniAlert="active" if self.active else "clear",
                        miniSafeMode=False, miniDisplayReady=True,
                        mqttHeard=self.heard, mqttHeardError=self.error)
        if path == "/api/config":
            return {"clock": {"miniScreens": 32768},
                    "mqtt": dict(enabled=True, widgetTopic=self.topic,
                                 host=CONFIG.broker, port=CONFIG.port)}
        if self.expiry is not None and self.now >= self.expiry:
            return {"fresh": False}
        return dict(self.widget, ageSec=self.now) if self.widget.get("fresh") else self.widget

    def send(self, payload):
        self.published.append(payload)
        if self.drop:
            return
        self.heard += 1
        case = next(c for c in qa.cases() if c.payload == payload)
        self.error = case.error
        if not case.error:
            self.widget = dict(fresh=True, title=case.title, items=[
                dict(name=n, v=v, u=u, st=st) for n, v, u, st in case.items])
        if case.name == "expiry":
            self.expiry = self.now + (1 if self.early else qa.TTL)


def execute(panel):
    """Run the scenario with fake time and capture output."""
    with contextlib.redirect_stdout(io.StringIO()) as out:
        qa.run_cases(panel, panel, CONFIG, IDENTITY, panel.sleep, panel.clock)
    return out.getvalue()


class AcceptanceTests(unittest.TestCase):
    def test_default_is_offline(self):
        with contextlib.redirect_stdout(io.StringIO()) as out:
            self.assertEqual(qa.main([]), 0)
        self.assertEqual(len(json.loads(out.getvalue())), 7)

    def test_fixture_limits_and_null(self):
        cases = qa.cases()
        self.assertEqual(len(cases), 7)
        self.assertIsNone(json.loads(cases[0].payload)["items"][1]["v"])
        self.assertTrue(all(len(c.payload) <= 512 for c in cases if not c.error))
        self.assertEqual(len(cases[4].payload), 600)
        self.assertEqual(cases[1].items, cases[2].items)

    def test_success_and_expiry(self):
        panel = FakePanel()
        self.assertIn("PASS TTL expiry", execute(panel))
        self.assertEqual(len(panel.published), 7)
        self.assertEqual(panel.now, qa.TTL)

    def test_active_alert_blocks_all_sends(self):
        panel = FakePanel()
        panel.active = True
        with self.assertRaises(qa.AcceptanceError):
            execute(panel)
        self.assertFalse(panel.published)

    def test_existing_widget_and_wrong_topic(self):
        for field, value in (("widget", {"fresh": True}), ("topic", "production")):
            panel = FakePanel()
            setattr(panel, field, value)
            with self.assertRaises(qa.AcceptanceError):
                execute(panel)
            self.assertFalse(panel.published)

    def test_no_receipt_stops_after_first_send(self):
        panel = FakePanel()
        panel.drop = True
        with self.assertRaisesRegex(qa.AcceptanceError, "did not observe"):
            execute(panel)
        self.assertEqual(len(panel.published), 1)
        self.assertEqual(panel.now, qa.WAIT)

    def test_early_expiry_fails(self):
        panel = FakePanel()
        panel.early = True
        with self.assertRaisesRegex(qa.AcceptanceError, "expired too early"):
            execute(panel)

    def test_identity_and_counter_guard(self):
        panel = FakePanel()
        with self.assertRaises(qa.AcceptanceError):
            qa.healthy(panel.get("/api/status"), dict(IDENTITY, build="b" * 40))
        with self.assertRaisesRegex(qa.AcceptanceError, "another publisher"):
            qa.wait_for_case(panel, qa.cases()[0], IDENTITY, 20, panel.sleep, panel.clock)

    def test_topic_and_ip_guard(self):
        for topic in ("#", "production", "usp-test/x/set", "usp-test/+", "usp-test/" + "a" * 49):
            with self.assertRaises(qa.AcceptanceError):
                qa.test_topic(topic)
        self.assertEqual(qa.test_topic("usp-test/ultra"), "usp-test/ultra")
        for addr in ("8.8.8.8", "0.0.0.0", "224.0.0.1"):
            with self.assertRaises(qa.AcceptanceError):
                qa.local_ip(addr)

    def test_wrong_widget_output_fails(self):
        with self.assertRaises(qa.AcceptanceError):
            qa.verify_widget({"fresh": True, "title": "wrong"}, qa.cases()[0])
        case = qa.cases()[0]
        with self.assertRaises(qa.AcceptanceError):
            qa.verify_widget({"fresh": True, "title": case.title, "items": []}, case)

    def test_run_requires_explicit_identity(self):
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            qa.parse_args(["--run"])


if __name__ == "__main__":
    unittest.main()
