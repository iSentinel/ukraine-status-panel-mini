#!/usr/bin/env python3
"""Check that the settings pages free the request body on every way out.

The ESP8266 core keeps a request body in memory until the next request
arrives (src/BodyRelease.h, issue #131). The two pages that take settings,
handlePostConfig() (/api/config) and handleImport() (/api/import), must
set up bodyrelease::ReleaseOnExit before their first early answer (the
login check), so that a refused login also frees the body. This test reads
src/WebPortal.cpp and checks that order.

Run: python3 tests/test_body_release_routes.py (no device, no network).
"""
import re
import sys
from pathlib import Path

SOURCE = Path(__file__).resolve().parent.parent / "src" / "WebPortal.cpp"
HANDLERS = ("handlePostConfig", "handleImport")
GUARD = "bodyrelease::ReleaseOnExit<PortalServer> release(server);"
LOGIN = "if (!requireAuth()) return;"


def handler_body(text, name):
    """Return the code of `name` up to its first closing brace line."""
    match = re.search(rf"static void {name}\(\) {{\n(.*?)\n}}\n", text, re.S)
    return match.group(1) if match else None


def check(text):
    """Return a problem for each handler that can leave its body behind."""
    errors = []
    for name in HANDLERS:
        body = handler_body(text, name)
        if body is None:
            errors.append(f"{name}: not found")
        elif GUARD not in body or LOGIN not in body:
            errors.append(f"{name}: no body release or no login check")
        elif body.index(GUARD) > body.index(LOGIN):
            errors.append(f"{name}: body release comes after the login check")
    return errors


def self_test():
    """The check finds a release that comes too late."""
    late = f"static void handleImport() {{\n  {LOGIN}\n  {GUARD}\n}}\n"
    assert any("after the login" in e for e in check(late))


def main():
    """Run the check; print each problem; exit 1 on any."""
    self_test()
    errors = check(SOURCE.read_text(encoding="utf-8"))
    for error in errors:
        print("FAILED:", error)
    print("FAILED" if errors else "all passed: both settings pages free the body")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
