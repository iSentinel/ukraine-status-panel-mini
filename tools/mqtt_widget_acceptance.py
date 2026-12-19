#!/usr/bin/env python3
"""Run bounded MQTT widget acceptance on an explicitly prepared test panel.

Default: print the synthetic scenario and do not use the network.
--run: publish non-retained test data on a dedicated usp-test/ topic;
read panel status/widgets over HTTP. Never alter settings or send commands.
Needs paho-mqtt 2.x only for a live run.
"""

import argparse
import ipaddress
import json
import os
import re
import sys
import threading
import time
import urllib.request
from dataclasses import dataclass

MAX_REPLY = 32768
WAIT = 12
TTL = 15
WIDGET_LIMIT = 512


class AcceptanceError(ValueError):
    """An explicitly safe diagnostic, without network or credential data."""


def require(ok, message):
    """Fail closed without dumping credentials or raw device responses."""
    if not ok:
        raise AcceptanceError(message)


def encoded(obj):
    """Write compact UTF-8 JSON without NaN or Infinity."""
    return json.dumps(obj, ensure_ascii=False, separators=(",", ":"),
                      allow_nan=False).encode("utf-8")


@dataclass(frozen=True)
class Case:
    """One transport payload and the expected observable outcome."""
    name: str
    payload: bytes
    title: str
    items: tuple
    error: str = ""


def project(items):
    """Represent the widget API's rendered values and units."""
    return tuple((item["name"], item["v"], item.get("u", ""),
                  item.get("st", "")) for item in items)


def fixture(name, title, items, expected, **extra):
    """Build a valid widget with an explicit expected rendered snapshot."""
    payload = encoded(dict(title=title, ttl=60, items=items, **extra))
    require(len(payload) <= WIDGET_LIMIT, "valid fixture exceeds firmware limit")
    return Case(name, payload, title, project(expected))


def cases():
    """Known fixtures, rejected atomic replacements and recovery."""
    climate = [{"name": "Temp", "v": 21.5, "u": "°C", "d": 1},
               {"name": "CO2", "v": None, "u": "ppm"}]
    expected = [dict(climate[0], v="21.5"), climate[1]]
    ups = [{"name": "Battery", "v": 38, "u": "%", "lo": 50}]
    ups_expected = [dict(ups[0], v="38", st="warn")]
    server = [{"name": "Guests", "v": 6}, {"name": "RAID", "v": "OK", "st": "ok"},
              {"name": "Backup", "v": None}, {"name": "Load", "v": 42, "u": "%"}]
    final = [dict(server[0], v="6"), server[1], server[2], dict(server[3], v="42")]
    c = fixture("climate-null", "QA Climate", climate, expected)
    u = fixture("ups-threshold", "QA UPS", ups, ups_expected,
                layout="status", status="On battery")
    rejected = encoded({"title": "QA rejected", "ttl": 60,
                        "items": [{"name": "Missing v"}]})
    # 600 bytes guarantees both the 512-byte text and the framed limit are
    # exceeded, but remains far below the firmware's 16 KiB skip limit.
    oversize = b" " * 600
    s = fixture("server-recovery", "QA Server", server, final)
    ending = Case("expiry", encoded({"title": "QA expiry", "ttl": TTL,
                                     "items": [{"name": "Value", "v": 1}]}),
                  "QA expiry", (("Value", "1", "", ""),))
    return (c, u, Case("malformed-json", b"{", u.title, u.items, "not a JSON object"),
            Case("missing-value", rejected, u.title, u.items, "v: a number"),
            Case("oversize", oversize, u.title, u.items, "text longer than 512 bytes"),
            s, ending)


def local_ip(value):
    """Accept only explicit local IPv4 addresses (no DNS/proxies)."""
    ip = ipaddress.IPv4Address(value)
    require((ip.is_private or ip.is_loopback) and not
            (ip.is_unspecified or ip.is_multicast or ip.is_reserved),
            "use a local unicast IPv4 address")
    return str(ip)


def test_topic(value):
    """Force an isolated exact topic, never a command or discovery topic."""
    require(bool(re.fullmatch(r"usp-test/[a-zA-Z0-9_-]+(?:/[a-zA-Z0-9_-]+)*", value)),
            "topic must be a dedicated usp-test/ topic")
    require(len(value.encode()) <= 48 and not value.lower().endswith("/set"),
            "invalid topic length or command topic")
    return value


class NoRedirect(urllib.request.HTTPRedirectHandler):
    """Never follow redirects with a request to a panel."""
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None


class Panel:
    """Read-only, bounded status and widget requests."""
    def __init__(self, host, password):
        self.base = "http://" + host
        handlers = [urllib.request.ProxyHandler({}), NoRedirect()]
        if password:
            auth = urllib.request.HTTPPasswordMgrWithDefaultRealm()
            auth.add_password(None, self.base, "admin", password)
            handlers.append(urllib.request.HTTPDigestAuthHandler(auth))
        self.opener = urllib.request.build_opener(*handlers)

    def get(self, path):
        """Read one known endpoint, without logging data or secrets."""
        require(path in ("/api/status", "/api/widgets", "/api/config"), "bad path")
        with self.opener.open(self.base + path, timeout=4) as reply:
            raw = reply.read(MAX_REPLY + 1)
            require(reply.status == 200 and len(raw) <= MAX_REPLY, "bad HTTP reply")
        data = json.loads(raw)
        require(isinstance(data, dict), "expected JSON object")
        return data


class Publisher:
    """MQTT 3.1.1 client, bounded connection and publish confirmation."""
    def __init__(self, host, port, topic, user, password):
        import paho.mqtt.client as mqtt
        self.topic, self.client = topic, mqtt.Client(
            mqtt.CallbackAPIVersion.VERSION2, protocol=mqtt.MQTTv311,
            reconnect_on_failure=False)
        if user:
            self.client.username_pw_set(user, password)
        self.connected = threading.Event()
        self.result = None

        def on_connect(client, userdata, flags, reason_code, properties):
            self.result = not reason_code.is_failure
            self.connected.set()

        self.client.on_connect = on_connect
        self.client.connect_async(host, port, keepalive=20)
        self.client.loop_start()
        if not self.connected.wait(WAIT) or not self.result:
            self.close()
            raise AcceptanceError("broker connection failed or timed out")

    def send(self, payload):
        """Confirm broker receipt, never retain the synthetic widget."""
        # QoS 1 to the broker; the panel's QoS 0 subscription is unchanged.
        receipt = self.client.publish(self.topic, payload, qos=1, retain=False)
        receipt.wait_for_publish(timeout=WAIT)
        require(receipt.is_published(), "broker publish not confirmed")

    def close(self):
        """Close only the test publisher, never the panel connection."""
        self.client.disconnect()
        self.client.loop_stop()


def healthy(status, identity):
    """Check exact identity, connectivity and alert priority before proceeding."""
    require(all(status.get(k) == v for k, v in identity.items()), "identity changed")
    require(status.get("mqtt") == "online" and status.get("mqttListen") == "on",
            "MQTT widget subscription is not online")
    require(status.get("miniAlert") == "clear" and status.get("miniSafeMode") is False
            and status.get("miniDisplayReady") is True
            and status.get("miniAlertError") == "", "panel not in clear healthy state")
    heard = status.get("mqttHeard")
    require(type(heard) is int and heard >= 0, "missing MQTT counter")
    return heard


def preflight(panel, config, identity):
    """Verify configured exact topic and no existing values before publishing."""
    status = panel.get("/api/status")
    heard = healthy(status, identity)
    settings = panel.get("/api/config")
    mqtt = settings.get("mqtt", {})
    screens = settings.get("clock", {}).get("miniScreens")
    require(type(screens) is int and bool(screens & 32768),
            "Home server screen is not enabled")
    require(mqtt.get("enabled") is True and mqtt.get("widgetTopic") == config.topic
            and mqtt.get("host") == config.broker
            and mqtt.get("port") == config.port, "test broker or topic mismatch")
    require(panel.get("/api/widgets") == {"fresh": False},
            "existing widgets present; use a dedicated idle panel")
    return heard


def verify_widget(snapshot, case):
    """Check the actual rendered output, not just a transport ACK."""
    require(snapshot.get("fresh") is True and snapshot.get("title") == case.title,
            "unexpected widget title/freshness")
    require(isinstance(snapshot.get("items"), list)
            and project(snapshot["items"]) == case.items, "unexpected widget items")


def wait_for_case(panel, case, identity, before, sleep=time.sleep, clock=time.monotonic):
    """Wait for exactly one new message, then verify acceptance or rejection."""
    deadline = clock() + WAIT
    while clock() < deadline:
        status = panel.get("/api/status")
        heard = healthy(status, identity)
        require(before <= heard <= before + 1, "counter reset or another publisher")
        if heard == before + 1:
            error = status.get("mqttHeardError")
            matched = (isinstance(error, str) and error.startswith(case.error)
                       if case.error else error == "")
            require(matched, "unexpected MQTT outcome")
            verify_widget(panel.get("/api/widgets"), case)
            return heard
        sleep(1)
    raise AcceptanceError("panel did not observe the published message")


def run_cases(panel, publisher, config, identity, sleep=time.sleep, clock=time.monotonic):
    """Run seven cases then verify expiry without altering any settings."""
    heard = preflight(panel, config, identity)
    for case in cases():
        # Check immediately before each send, not only while waiting.
        require(healthy(panel.get("/api/status"), identity) == heard,
                "unrelated MQTT publication")
        publisher.send(case.payload)
        heard = wait_for_case(panel, case, identity, heard, sleep, clock)
        print(f"PASS {case.name}")
    # The final publish was confirmed no more than WAIT seconds before
    # its observation; check age, not just absence after a wait.
    first_seen = clock()
    initial = panel.get("/api/widgets")
    verify_widget(initial, cases()[-1])
    age = initial.get("ageSec")
    require(type(age) is int and 0 <= age < TTL, "missing expiry age")
    deadline = first_seen + TTL + WAIT
    while clock() < deadline:
        require(healthy(panel.get("/api/status"), identity) == heard,
                "unrelated MQTT publication during expiry")
        snapshot = panel.get("/api/widgets")
        if snapshot == {"fresh": False}:
            require(clock() - first_seen + age >= TTL - 3, "widget expired too early")
            print("PASS TTL expiry")
            return
        verify_widget(snapshot, cases()[-1])
        sleep(1)
    raise AcceptanceError("widget did not expire")


def parse_args(argv=None):
    """Default to offline plan; require all target identity for real sends."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--run", action="store_true", help="publish to dedicated test topic")
    parser.add_argument("--panel", type=local_ip)
    parser.add_argument("--broker", type=local_ip)
    parser.add_argument("--port", type=int, default=1883)
    parser.add_argument("--topic", type=test_topic)
    parser.add_argument("--version")
    parser.add_argument("--variant")
    parser.add_argument("--build")
    args = parser.parse_args(argv)
    if args.run:
        if not all((args.panel, args.broker, args.topic, args.version, args.variant,
                    args.build)):
            parser.error("--run needs panel, broker, topic, version, variant and build")
        if not 1 <= args.port <= 65535:
            parser.error("invalid broker port")
        if not re.fullmatch(r"[0-9a-f]{40}|[0-9a-f]{64}", args.build):
            parser.error("build must be a full clean commit")
        if not re.fullmatch(r"(esp8266|pro)(-noshelly|-nopower|-noshelly-touch)?",
                            args.variant):
            parser.error("only Ultra/Pro widget-capable variants")
    return args


def main(argv=None):
    """Return 0 on plan/pass, 1 on an incomplete/failed live test."""
    args = parse_args(argv)
    if not args.run:
        print(json.dumps([dict(name=c.name, bytes=len(c.payload), expected=c.error or "accepted")
                          for c in cases()], indent=2))
        return 0
    identity = dict(fw="USP Mini", version=args.version, variant=args.variant, build=args.build)
    publisher = None
    try:
        panel = Panel(args.panel, os.getenv("USP_TEST_WEB_PASSWORD"))
        preflight(panel, args, identity)
        user = os.getenv("USP_TEST_MQTT_USER")
        password = os.getenv("USP_TEST_MQTT_PASSWORD")
        require(not password or bool(user), "MQTT password requires a user")
        publisher = Publisher(args.broker, args.port, args.topic, user, password)
        run_cases(panel, publisher, args, identity)
    except AcceptanceError as exc:
        print(f"FAIL: {exc}", file=sys.stderr)
        return 1
    except (ValueError, OSError, KeyError, TypeError, AttributeError, ImportError, RuntimeError):
        print("FAIL: acceptance stopped; inspect the dedicated test panel and broker",
              file=sys.stderr)
        return 1
    finally:
        if publisher is not None:
            publisher.close()
    print("PASS: MQTT widget round trip (not hardware qualification)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
