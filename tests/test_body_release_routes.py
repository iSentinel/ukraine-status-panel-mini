#!/usr/bin/env python3
"""Check that the web page frees a settings body on every way out.

The ESP8266 core keeps a request body in memory until the next request
arrives (src/BodyRelease.h, issue #131). WebPortal.cpp frees it in two
places, and this test reads the source and checks both:
  - readSettingsBody() (used by /api/config and /api/import) sets up
    bodyrelease::ReleaseOnExit on its first line, so every way out of it
    frees the body, the parse error and the 413 included;
  - requireAuth() frees the body when it refuses a request (no login, a
    refused Host or Origin), which happens before the body is read;
  - PortalServer::answerRequest() clears the core's "plain" flag before
    every request. The core never clears it, so after a firmware upload
    form the release would write past the end of the argument list (a
    heap crash on the Ultra, issue #131).

Run: python3 tests/test_body_release_routes.py (no device, no network).
"""
import re
import sys
from pathlib import Path

SOURCE = Path(__file__).resolve().parent.parent / "src" / "WebPortal.cpp"
GUARD = "bodyrelease::ReleaseOnExit<PortalServer> release(server);"
RELEASE = "server.releaseBody();"
CLEAR_FLAG = "_currentArgsHavePlain = 0;"
PARSE = "const ClientFuture next = _parseRequest(_currentClient);"


def function_body(text, signature):
    """Return the code lines of the function `signature`, without comments."""
    match = re.search(re.escape(signature) + r" \{\n(.*?)\n\}\n", text, re.S)
    if not match:
        return None
    lines = (line.strip() for line in match.group(1).splitlines())
    return [line for line in lines if line and not line.startswith("//")]


def check(text):
    """Return a problem for each place that can leave a body behind."""
    errors = []
    read = function_body(text, "static bool readSettingsBody(JsonDocument& doc)")
    if not read or read[0] != GUARD:
        errors.append("readSettingsBody: the body release is not its first line")
    auth = function_body(text, "static bool requireAuth()")
    if not auth or auth[-2:] != [RELEASE, "return false;"]:
        errors.append("requireAuth: a refused request does not free its body")
    answer = function_body(text, "bool PortalServer::answerRequest()")
    if (not answer or CLEAR_FLAG not in answer or PARSE not in answer
            or answer.index(CLEAR_FLAG) > answer.index(PARSE)):
        errors.append("answerRequest: the plain flag is not cleared before the parse")
    return errors


def self_test():
    """The check finds a release that is missing or comes too late."""
    late = ("static bool readSettingsBody(JsonDocument& doc) {\n"
            "  if (!x) return false;\n  " + GUARD + "\n}\n"
            "static bool requireAuth() {\n  return false;\n}\n")
    assert len(check(late)) == 3


def main():
    """Run the check; print each problem; exit 1 on any."""
    self_test()
    errors = check(SOURCE.read_text(encoding="utf-8"))
    for error in errors:
        print("FAILED:", error)
    print("FAILED" if errors else "all passed: a settings body is always freed")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
