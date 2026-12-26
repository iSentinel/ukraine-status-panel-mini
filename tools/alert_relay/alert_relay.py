#!/usr/bin/env python3
"""Own alert server for the panels at home.

It asks the public alert services and tells the panels of the home network
about an alert at once, over a plain TCP connection that stays open. The
panel keeps asking its own sources too, so it works without this server.

  alert_relay.py key                    print a new key
  alert_relay.py serve                  run the server
  alert_relay.py check --region 14      ask a running server, like a panel
  alert_relay.py --help                 all options

The key and the tokens come from environment variables, never from the
command line: ALERT_RELAY_KEY (required) and ALERTS_IN_UA_TOKEN (optional).
README.md explains the installation.

Needs: Python 3.11+, loguru (pip install loguru).
"""
import argparse
import asyncio
import json
import os
import socket
import sys
import time
import urllib.request
from pathlib import Path

from loguru import logger

import protocol
from protocol import Level
from sources import REGIONS_URL, Places, district_key, level_for, make_sources

PORT = 8642
MAX_BYTES = 2_000_000     # a longer answer of a service is not read
ANSWER_S = 8              # longest wait for a service
REFUSED_PAUSE_S = 300     # pause after "forbidden" or "too many requests"
MAX_PANELS = 16
REQUEST_S = 5             # a panel must send its request within this time
REPEAT_S = 5              # a frame goes out this often without a change
LOOK_S = 0.2              # how often a change is looked for
SEND_S = 10               # a panel that takes no data for so long is dropped


def download(url, token=""):
    """Return the text of a page; raises OSError or ValueError on trouble."""
    headers = {"User-Agent": "home-alert-relay/1.0"}
    if token:
        headers["Authorization"] = f"Bearer {token}"
    request = urllib.request.Request(url, headers=headers)
    with urllib.request.urlopen(request, timeout=ANSWER_S) as answer:
        body = answer.read(MAX_BYTES + 1)
    if len(body) > MAX_BYTES:
        raise ValueError("the answer is too long")
    return body.decode("utf-8")


def load_places(saved):
    """Load the list of regions; use the saved copy when the site is silent."""
    try:
        text = download(REGIONS_URL)
        places = Places(json.loads(text))
        saved.write_text(text, encoding="utf-8")
        return places
    except (OSError, ValueError, KeyError) as error:
        logger.warning("The list of regions did not load, using the saved copy: {!r}", error)
        return Places(json.loads(saved.read_text(encoding="utf-8")))


async def watch(source, places):
    """Ask one service for ever and keep its last answer."""
    failed = None   # None: no answer yet
    while True:
        began = time.monotonic()
        pause = source.every
        try:
            source.accept(await asyncio.to_thread(download, source.url, source.token), places)
            if failed is not False:
                logger.info("{}: answers", source.name)
            failed = False
        except Exception as error:  # a strange answer must not stop the server
            if not failed:
                logger.warning("{}: no good answer: {!r}", source.name, error)
            failed = True
            if getattr(error, "code", 0) in (403, 429):
                pause = REFUSED_PAUSE_S
        await asyncio.sleep(max(1.0, pause - (time.monotonic() - began)))


class Relay:
    """Answers the panels."""

    def __init__(self, key, sources, places):
        """Keep the key, the services to look at and the list of places."""
        self.key, self.sources, self.places = key, sources, places
        self.panels = 0

    async def read_request(self, reader):
        """Return (request, region, district) of a panel; ValueError when wrong."""
        head = await reader.readexactly(protocol.REQUEST_HEAD.size)
        region, size = protocol.read_request_head(head)
        name = await reader.readexactly(size)
        district = district_key(name.decode("utf-8")) or None
        if not self.places.knows(region, district):
            raise ValueError(f"unknown place: region {region}, district {district}")
        return head + name, region, district

    async def send_levels(self, writer, request, region, district):
        """Send a frame at every change, and every REPEAT_S seconds."""
        last, sent_at = None, 0.0
        while not writer.is_closing():
            level = level_for(self.sources, region, district)
            now = time.monotonic()
            if level != last or now - sent_at >= REPEAT_S:
                if level != last:
                    logger.info("Region {}, district {}: {}", region, district, level.name)
                writer.write(protocol.build_frame(
                    self.key, request, level, time.time_ns() // 1_000_000))
                async with asyncio.timeout(SEND_S):
                    await writer.drain()
                last, sent_at = level, now
            await asyncio.sleep(LOOK_S)

    async def talk(self, reader, writer):
        """Serve one panel until it leaves."""
        # Without this a panel that lost its power would hold its place
        # for a quarter of an hour.
        writer.get_extra_info("socket").setsockopt(
            socket.IPPROTO_TCP, socket.TCP_USER_TIMEOUT, SEND_S * 1000)
        writer.transport.set_write_buffer_limits(high=0)
        async with asyncio.timeout(REQUEST_S):
            request, region, district = await self.read_request(reader)
        await self.send_levels(writer, request, region, district)

    async def handle(self, reader, writer):
        """Take a new connection, unless there are too many already."""
        address = writer.get_extra_info("peername")[0]
        self.panels += 1
        try:
            if self.panels > MAX_PANELS:
                raise ValueError("too many connections")
            logger.info("{}: connected", address)
            await self.talk(reader, writer)
        except (OSError, ValueError, EOFError) as error:   # TimeoutError is an OSError
            logger.info("{}: connection ended: {!r}", address, error)
        finally:
            self.panels -= 1
            writer.close()


async def serve(options, key):
    """Run the server until it is stopped."""
    places = await asyncio.to_thread(load_places, options.data / "regions.json")
    sources = make_sources(os.environ)
    relay = Relay(key, sources, places)
    server = await asyncio.start_server(relay.handle, options.bind, options.port)
    logger.info("Listening on port {}, services: {}", options.port,
                ", ".join(source.name for source in sources))
    async with server, asyncio.TaskGroup() as tasks:
        for source in sources:
            tasks.create_task(watch(source, places))
        await server.serve_forever()


def check(options, key):
    """Connect like a panel and print what comes."""
    request = protocol.build_request(options.region, options.district)
    size = protocol.FRAME_BODY.size + protocol.SIGNATURE_SIZE
    with socket.create_connection((options.host, options.port), timeout=3 * REPEAT_S) as link:
        link.sendall(request)
        with link.makefile("rb") as stream:
            for _ in range(options.count):
                frame = stream.read(size)
                if len(frame) < size:
                    raise ValueError("the server closed the connection: is the place right?")
                level, sent = protocol.read_frame(key, request, frame)
                logger.info("{}, sent {} ms ago", level.name, time.time_ns() // 1_000_000 - sent)


def parse_args(argv=None):
    """Read the command line."""
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("key", help="print a new key")
    server = commands.add_parser("serve", help="run the server")
    server.add_argument("--bind", default="0.0.0.0", help="own address to listen on (default: all)")
    server.add_argument("--data", type=Path, default=Path("."),
                        help="folder for the saved list of regions")
    asker = commands.add_parser("check", help="ask a running server, like a panel")
    asker.add_argument("--host", default="127.0.0.1", help="address of the server")
    asker.add_argument("--region", type=int, default=31, help="region number (31: Kyiv city)")
    asker.add_argument("--district", default="", help="district, for example бучанський")
    asker.add_argument("--count", type=int, default=3, help="how many messages to wait for")
    for command in (server, asker):
        command.add_argument("--port", type=int, default=PORT, help=f"port (default: {PORT})")
    return parser.parse_args(argv)


def main():
    """Start the chosen command; returns the exit code."""
    options = parse_args()
    if options.command == "key":
        print(protocol.new_key())
        return 0
    key = os.environ.get("ALERT_RELAY_KEY", "").strip()
    if not protocol.valid_key(key):
        logger.error("Set ALERT_RELAY_KEY to the key printed by: alert_relay.py key")
        return 1
    try:
        if options.command == "serve":
            asyncio.run(serve(options, key))
        else:
            check(options, key)
    except KeyboardInterrupt:
        logger.info("Stopped")
    except (OSError, ValueError) as error:
        logger.error("{}", error)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
