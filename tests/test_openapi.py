#!/usr/bin/env python3
"""Compare the description of the local API with the firmware.

docs/openapi.yaml describes the requests a panel answers, for programs.
This test fails when:
1. an address, its method, its size limit or its build flag differs from
   the table kRoutes in src/WebPortal.cpp;
2. the screens of /api/screen differ from pageName() in MiniRotation.h;
3. the description is not valid OpenAPI, for example a "$ref" points to
   nothing;
4. docs/LOCAL_API.md, the guide for people, does not name a screen;
5. the description refuses a value that the Home server screen takes (a
   number, a text or null) or takes one that the panel refuses;
6. the description of /api/view refuses the longest forecast (5 days) or
   takes a longer one.

Run: python3 tests/test_openapi.py (needs the packages of
tests/requirements.txt; no device, no network, no build).
"""
import re
import unittest
from pathlib import Path

import yaml
from openapi_schema_validator import OAS30Validator
from openapi_spec_validator import validate

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src"
ROUTE = re.compile(r'\{"(/[^"]*)", HTTP_(\w+), \w+, ([\w:]+)\}')
# Answered outside kRoutes: the firmware upload (server.on in WebPortal.cpp).
OUTSIDE_TABLE = {("/update", "post")}


def read(path):
    """Return the text of a file of the repository."""
    return path.read_text(encoding="utf-8")


def constant(name):
    """Return the value of a size limit, a number or a C++ constant."""
    if name.isdigit():
        return int(name)
    pattern = re.compile(
        rf"constexpr \w+ {name.split('::')[-1]} = (\d+);")
    for path in sorted(SRC.glob("*.*")):
        found = pattern.search(read(path))
        if found:
            return int(found.group(1))
    raise ValueError(f"no value found for {name}")


def firmware_routes():
    """Return {(address, method): (size limit, build flag or None)}."""
    text = read(SRC / "WebPortal.cpp")
    table = text.split("kRoutes[] PROGMEM = {", 1)[1].split("\n};", 1)[0]
    routes, flag = {}, None
    for line in table.splitlines():
        if line.startswith("#if "):
            flag = line[4:].strip()
        elif line.startswith("#endif"):
            flag = None
        for address, method, limit in ROUTE.findall(line):
            routes[address, method.lower()] = (constant(limit), flag)
    return routes


def firmware_screens():
    """Return the names of the screens that a request can ask for."""
    text = read(SRC / "MiniRotation.h")
    names = dict(re.findall(r'case Page::(\w+):return "(\w+)"', text))
    listed = text.split("kPages[]={", 1)[1].split("};", 1)[0]
    # The clock is the answer of pageName() for everything else.
    return {names.get(page, "time")
            for page in re.findall(r"Page::(\w+)", listed)}


class OpenApiTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.api = yaml.safe_load(read(ROOT / "docs" / "openapi.yaml"))

    def test_addresses_match_the_firmware(self):
        """The same addresses, methods, size limits and build flags."""
        described = {
            (address, method): (call.get("x-max-body", 0),
                                call.get("x-feature"))
            for address, calls in self.api["paths"].items()
            for method, call in calls.items()}
        for key in OUTSIDE_TABLE:
            described.pop(key)
        self.assertEqual(described, firmware_routes())

    def test_screens_match_the_firmware(self):
        """/api/screen names exactly the screens of the firmware."""
        listed = self.api["components"]["schemas"]["ScreenName"]["enum"]
        self.assertEqual(len(listed), len(set(listed)))
        self.assertEqual(set(listed), firmware_screens())

    def test_description_is_valid(self):
        """The file follows OpenAPI and every "$ref" leads somewhere."""
        validate(self.api)

    def test_home_server_values(self):
        """A value is a number, a text or null, and nothing else."""
        item = OAS30Validator(self.api["components"]["schemas"]["Value"])
        for value in (92, -3.5, "on", None):
            self.assertTrue(item.is_valid({"name": "UPS", "v": value}), value)
        for value in (True, [1], {"a": 1}):
            self.assertFalse(item.is_valid({"name": "UPS", "v": value}), value)
        self.assertFalse(item.is_valid({"name": "UPS"}), "v is left out")

    def test_view_takes_the_longest_forecast(self):
        """/api/view may have five forecast days, and not six."""
        view = self.api["components"]["schemas"]["View"]
        weather = OAS30Validator(view["properties"]["weather"])
        days = [[f"{day:02}.01", 25, -14] for day in range(1, 7)]
        for count in (0, 2, 3, 5):
            self.assertTrue(weather.is_valid({"days": days[:count]}), count)
        self.assertFalse(weather.is_valid({"days": days}), "six days")

    def test_guide_names_every_screen(self):
        """The guide for people does not lag behind the firmware."""
        guide = read(ROOT / "docs" / "LOCAL_API.md")
        missing = [screen for screen in sorted(firmware_screens())
                   if f"`{screen}`" not in guide]
        self.assertEqual(missing, [])


if __name__ == "__main__":
    unittest.main()
