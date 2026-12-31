#!/usr/bin/env python3
"""Compare the description of the local API with the firmware.

docs/openapi.yaml describes the requests a panel answers, for programs.
This test fails when:
1. an address, its method, its size limit or its build flag differs from
   the table kRoutes in src/WebPortal.cpp;
2. the screens of /api/screen differ from pageName() in MiniRotation.h;
3. a "$ref" in the description points to nothing;
4. docs/LOCAL_API.md, the guide for people, does not name a screen.

Run: python3 tests/test_openapi.py (needs PyYAML; no device, no network,
no build).
"""
import re
import unittest
from pathlib import Path

import yaml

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


def references(node):
    """Yield every "$ref" inside a part of the description."""
    if isinstance(node, dict):
        if "$ref" in node:
            yield node["$ref"]
        node = list(node.values())
    if isinstance(node, list):
        for part in node:
            yield from references(part)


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

    def test_references_exist(self):
        """Every "$ref" leads to a part of the same file."""
        for reference in references(self.api):
            part = self.api
            for step in reference.lstrip("#/").split("/"):
                self.assertIn(step, part, reference)
                part = part[step]

    def test_guide_names_every_screen(self):
        """The guide for people does not lag behind the firmware."""
        guide = read(ROOT / "docs" / "LOCAL_API.md")
        missing = [screen for screen in sorted(firmware_screens())
                   if f"`{screen}`" not in guide]
        self.assertEqual(missing, [])


if __name__ == "__main__":
    unittest.main()
