#!/usr/bin/env python3
"""Checks of the alert relay (tools/alert_relay) without the internet.

- the signed messages, against the same example as in
  tests/test_alert_relay.cpp (the panel's side);
- reading the lists of the services, made up in their form;
- which level a place gets, also when a service falls silent;
- the running server: a change reaches the panel at once, a wrong request
  or an unknown place closes the connection.

Run: python3 tests/test_alert_relay.py
"""
import asyncio
import json
import sys
import time
import unittest
from datetime import datetime, timezone
from pathlib import Path

from loguru import logger

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "alert_relay"))
import alert_relay  # noqa: E402
import protocol  # noqa: E402
import sources  # noqa: E402
from protocol import Level  # noqa: E402

KEY = "0123456789abcdefghijklmnopqrstuv"
NOW = datetime(2026, 12, 25, 12, 0, tzinfo=timezone.utc)
# The same request and frame as in tests/test_alert_relay.cpp.
EXAMPLE_SIGNATURE = "4437cec79196a39913dc04178f9c0bd0"
EXAMPLE_TIME = 1798200000123


def region(number, name, children=()):
    """One region of the official list; children: (id, name, [communities])."""
    return {"regionId": number, "regionName": name, "regionChildIds": [
        {"regionId": key, "regionName": title,
         "regionChildIds": [{"regionId": c, "regionName": c} for c in inner]}
        for key, title, inner in children]}


PLACES = sources.Places({"states": [
    region("9", "Дніпропетровська область", [("47", "Нікопольський район", ["351"]),
                                             ("42", "Кам’янський район", [])]),
    region("14", "Київська область", [("75", "Бучанський район", [])]),
    region("12", "Запорізька область", [("149", "Запорізький район", [])]),
    region("564", "м. Запоріжжя"),
    region("9999", "Автономна Республіка Крим"),
    region("31", "м. Київ"),
]})


def official(number, kind="District", level="Red", since="2026-12-25T11:00:00Z", what="AIR"):
    """One record of the official list."""
    return {"regionId": number, "regionType": kind, "activeAlerts": [
        {"type": what, "lastUpdate": since, "activeAlertLevels": [{"alertLevel": level}]}]}


def source(alerts, age=0.0, name="made up"):
    """A service whose last good answer came `age` seconds ago."""
    made = sources.Source(name, "", 5, sources.read_official)
    made.alerts, made.good_at = alerts, time.monotonic() - age
    return made


class Messages(unittest.TestCase):
    def test_example(self):
        """The bytes stay the same: panels at home know this form."""
        request = protocol.build_request(14, "бучанськ")
        self.assertEqual(request.hex(), "555350480110000e" + "бучанськ".encode().hex())
        frame = protocol.build_frame(KEY, request, Level.RED, EXAMPLE_TIME)
        self.assertEqual(frame[:16].hex(), "5553504101020000000001a2ad127e7b")
        self.assertEqual(frame[16:].hex(), EXAMPLE_SIGNATURE)
        self.assertEqual(protocol.read_frame(KEY, request, frame), (Level.RED, EXAMPLE_TIME))

    def test_changed_message_is_refused(self):
        request = protocol.build_request(14)
        frame = protocol.build_frame(KEY, request, Level.RED, EXAMPLE_TIME)
        for place in range(len(frame)):
            wrong = bytearray(frame)
            wrong[place] ^= 1
            with self.assertRaises(ValueError):
                protocol.read_frame(KEY, request, bytes(wrong))
        with self.assertRaises(ValueError):
            protocol.read_frame(KEY, protocol.build_request(9), frame)

    def test_new_key(self):
        self.assertTrue(protocol.valid_key(protocol.new_key()))
        self.assertNotEqual(protocol.new_key(), protocol.new_key())
        self.assertFalse(protocol.valid_key(KEY[:-1] + "-"))


class Lists(unittest.TestCase):
    def read(self, *records):
        return sources.read_official(list(records), PLACES, NOW)

    def test_official_list(self):
        self.assertEqual(self.read(
            official("9999", "State"), official("75", level="Yellow"),
            official("564", "State"), official("47", what="ARTILLERY")),
            {(9999, None): Level.RED, (14, "бучанський"): Level.YELLOW,
             (12, "запорізький"): Level.RED})

    def test_long_alert_of_a_community_is_never_clear(self):
        new = official("351", "Community")
        old = official("351", "Community", since="2026-12-24T11:00:00Z")
        self.assertEqual(self.read(new), {(9, "нікопольський"): Level.RED})
        self.assertEqual(self.read(old), {(9, "нікопольський"): Level.UNKNOWN})
        # A new alert in the same district still counts, in any order.
        for records in ((old, official("47", level="Yellow")),
                        (official("47", level="Yellow"), old)):
            self.assertEqual(self.read(*records), {(9, "нікопольський"): Level.YELLOW})
        # A district or region with a long alert keeps it.
        long_one = official("47", since="2022-04-04T16:45:39Z")
        self.assertEqual(self.read(long_one), {(9, "нікопольський"): Level.RED})

    def test_missing_level_is_red_and_the_highest_wins(self):
        bare = official("47")
        bare["activeAlerts"][0]["activeAlertLevels"] = None
        self.assertEqual(self.read(official("351", "Community", "Yellow"), bare),
                         {(9, "нікопольський"): Level.RED})

    def test_unknown_place_is_an_error(self):
        """Never a silent all-clear: the answer does not count at all."""
        made = source({}, age=1000)
        with self.assertRaises(KeyError):
            made.accept(json.dumps([official("777")]), PLACES)
        self.assertFalse(made.fresh())

    def test_alerts_in_ua(self):
        def item(kind, title, oblast, **more):
            return {"alert_type": "air_raid", "location_type": kind, "location_title": title,
                    "location_oblast_uid": oblast, "started_at": "2026-12-25T11:00:00.000Z",
                    "finished_at": None, **more}
        read = sources.read_alerts_in_ua({"alerts": [
            item("oblast", "Автономна Республіка Крим", "29"),
            item("raion", "Бучанський район", 14, alert_level="yellow"),
            item("hromada", "Нікопольська", "9", location_raion="Нікопольський район"),
            item("city", "м. Запоріжжя", "12"),
            item("hromada", "Кам'янська", "9", location_raion="Кам'янський район",
                 started_at="2026-12-20T11:00:00.000Z"),
            item("oblast", "м. Київ", "31", finished_at="2026-12-25T11:30:00.000Z"),
        ]}, PLACES, NOW)
        self.assertEqual(read, {
            (9999, None): Level.RED, (14, "бучанський"): Level.YELLOW,
            (9, "нікопольський"): Level.RED, (12, None): Level.RED,
            (9, "кам'янський"): Level.UNKNOWN})

    def test_token(self):
        """alerts.in.ua is asked only with a token, which never shows in a log."""
        self.assertNotIn("alerts.in.ua", [s.name for s in sources.make_sources({})])
        made = sources.make_sources({"ALERTS_IN_UA_TOKEN": "top-secret"})
        self.assertEqual(made[-1].token, "top-secret")
        self.assertNotIn("top-secret", repr(made))


class Levels(unittest.TestCase):
    def test_region_and_district(self):
        made = [source({(9, "нікопольський"): Level.RED, (12, None): Level.YELLOW})]
        for number, district, level in (
                (9, None, Level.RED), (9, "нікопольський", Level.RED),
                (9, "кам'янський", Level.CLEAR), (12, "запорізький", Level.YELLOW),
                (31, None, Level.CLEAR)):
            self.assertEqual(sources.level_for(made, number, district), level)

    def test_silent_service_with_an_alert_is_not_clear(self):
        """The service that reported the alert falls silent, then is back."""
        alert, clear = source({(31, None): Level.RED}), source({})
        both = [alert, clear]
        self.assertEqual(sources.level_for(both, 31, None), Level.RED)
        alert.good_at -= sources.FRESH_S
        self.assertEqual(sources.level_for(both, 31, None), Level.UNKNOWN)
        alert.accept("[]", PLACES)
        self.assertEqual(sources.level_for(both, 31, None), Level.CLEAR)

    def test_partial_outage(self):
        """One silent service: alerts of the others count, an all-clear does not."""
        silent, works = source({}, age=1000), source({(14, None): Level.YELLOW})
        self.assertEqual(sources.level_for([silent, works], 14, None), Level.YELLOW)
        self.assertEqual(sources.level_for([silent, works], 31, None), Level.UNKNOWN)
        works.good_at -= sources.FRESH_S
        self.assertEqual(sources.level_for([silent, works], 14, None), Level.UNKNOWN)

    def test_long_community_alert(self):
        """Its district and region are not clear, the rest of the region is."""
        made = [source({(9, "нікопольський"): Level.UNKNOWN}), source({})]
        for district, level in (("нікопольський", Level.UNKNOWN), (None, Level.UNKNOWN),
                                ("кам'янський", Level.CLEAR)):
            self.assertEqual(sources.level_for(made, 9, district), level)
        made[1].alerts = {(9, "нікопольський"): Level.RED}
        self.assertEqual(sources.level_for(made, 9, "нікопольський"), Level.RED)

    def test_panel_names_of_districts(self):
        self.assertEqual(sources.district_key("Кам’янський район"), "кам'янський")
        self.assertEqual(sources.district_key("червоноградський"), "шептицький")


class Server(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.source = source({})
        relay = alert_relay.Relay(KEY, [self.source], PLACES)
        self.relay = relay
        self.server = await asyncio.start_server(relay.handle, "127.0.0.1", 0)
        self.port = self.server.sockets[0].getsockname()[1]
        self.writers = []

    async def asyncTearDown(self):
        for writer in self.writers:
            writer.close()
        self.server.close()

    async def connect(self, request):
        reader, writer = await asyncio.open_connection("127.0.0.1", self.port)
        self.writers.append(writer)
        writer.write(request)
        return reader

    async def level(self, reader, request):
        frame = await asyncio.wait_for(reader.readexactly(32), 2)
        level, sent = protocol.read_frame(KEY, request, frame)
        self.assertLess(abs(time.time() * 1000 - sent), 2000)
        return level

    async def test_change_comes_at_once(self):
        request = protocol.build_request(9, "нікопольський")
        reader = await self.connect(request)
        self.assertEqual(await self.level(reader, request), Level.CLEAR)
        began = time.monotonic()
        self.source.alerts = {(9, None): Level.YELLOW}
        self.assertEqual(await self.level(reader, request), Level.YELLOW)
        self.assertLess(time.monotonic() - began, 1)
        self.source.good_at -= sources.FRESH_S
        self.assertEqual(await self.level(reader, request), Level.UNKNOWN)

    async def test_wrong_requests_are_closed(self):
        for request in (b"GET / HTTP/1.1\r\n\r\n", protocol.build_request(6),
                        protocol.build_request(9, "неіснуючий")):
            reader = await self.connect(request)
            self.assertEqual(await asyncio.wait_for(reader.read(), 2), b"")

    async def test_number_of_panels_is_limited(self):
        request = protocol.build_request(31)
        for _ in range(alert_relay.MAX_PANELS):
            self.assertEqual(await self.level(await self.connect(request), request), Level.CLEAR)
        extra = await self.connect(request)
        with self.assertRaises((asyncio.IncompleteReadError, ConnectionError)):
            await self.level(extra, request)


if __name__ == "__main__":
    logger.remove()
    unittest.main(verbosity=2)
