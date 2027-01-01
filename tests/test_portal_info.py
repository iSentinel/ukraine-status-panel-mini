#!/usr/bin/env python3
"""Check GET /api/info and the refusals of the local API.

1. The answer of src/PortalInfo.h is JSON with the agreed fields and fits
   the schema of docs/openapi.yaml.
2. Its features have the names of tools/feature_list.py, for the full
   build and for a build without each feature (with everything that needs
   it).
3. Its screens are the ones of the build.
4. A refusal (src/PortalRefusal.h) is JSON with a code for every HTTP
   status, and a reason that is too long is cut without breaking it.
5. src/WebPortal.cpp writes no JSON refusal by hand, and the codes are the
   ones of docs/openapi.yaml.
6. A request that the guard stops gets JSON, a firmware upload the same
   reason as plain text.

Run: ARDUINOJSON=<folder> python3 tests/test_portal_info.py (needs g++ and
the packages of tests/requirements.txt; no device, no network).
"""
import ast
import json
import os
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import yaml
from openapi_schema_validator import OAS30Validator

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from feature_list import FEATURES, with_dependents  # noqa: E402

SRC = ROOT / "src"
BASE = ["weather", "weather2", "air"]   # in every build, no build flag
CODE = r"""
#include <cstdio>
#include <cstring>
#include <string>
#define strlcpy(dst, src, size) snprintf(dst, size, "%s", src)
#include "PortalInfo.h"
#include "PortalRefusal.h"
struct Text : smalltv::Sink {
  std::string body;
  bool write(const char* data, size_t size) override { body.append(data, size); return true; }
};
static void refusal(int status, const char* error) {
  char body[portalrefusal::kBodySize];
  const size_t size = portalrefusal::writeBody(body, portalrefusal::usualCode(status), error);
  printf("%d %.*s\n", status, int(size), body);
}
int main() {
  Text text;
  smalltv::PieceWriter<17> out(text);
  smalltv::writePortalInfo(out, {"usp-ultra-4d5e6f", "esp8266", "esp8266", "0.7.0", "abc",
                                 240, 240, 512, 512, 512});
  out.flush();
  puts(text.body.c_str());
  for (int status : {400, 403, 404, 408, 409, 413, 415, 431, 500, 501, 503}) refusal(status, "why");
  refusal(400, std::string(500, 'x').c_str());
}
"""

# The guard of src/WebPortal.cpp (put in for @@) with a stand-in for the web
# server: it stops every request.
GUARD_CODE = r"""
#include <cstdio>
#include <string>
#include "PortalRefusal.h"
#define F(text) text
using PGM_P = const char*;
struct Server {
  std::string address;
  const std::string& uri() const { return address; }
  void send_P(int status, const char* type, const char* text) {
    send_P(status, type, text, strlen(text));
  }
  void send_P(int status, const char* type, const char* text, size_t size) {
    printf("%d|%s|%.*s\n", status, type, int(size), text);
  }
} server;
static PGM_P guardReject() { return PSTR("Reboot pending"); }
@@
int main() {
  for (const char* address : {"/update", "/api/config"}) {
    server.address = address;
    if (guardRequest()) return 1;
  }
}
"""


def compiler(off):
    """The g++ command of a build without the features `off`."""
    flags = [f"-D{f.flag}={int(f.flag not in off)}" for f in FEATURES]
    return ["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", f"-I{SRC}",
            f"-I{ROOT / 'tests/host_include'}", f"-I{os.environ['ARDUINOJSON']}", *flags]


def run_code(off, code=CODE):
    """Build and run `code`; returns the lines it printed."""
    with tempfile.TemporaryDirectory() as folder:
        source, program = Path(folder) / "info.cpp", Path(folder) / "info"
        source.write_text(code, encoding="utf-8")
        subprocess.run([*compiler(off), str(source), "-o", str(program)], check=True)
        return subprocess.run([str(program)], check=True, text=True,
                              capture_output=True).stdout.splitlines()


def feature_names(off):
    """The features of a build without `off`, read from the preprocessor."""
    code = '#include "PortalInfo.h"\n@@ USP_FEATURE_NAMES\n'
    result = subprocess.run([*compiler(off), "-E", "-P", "-xc++", "-"], input=code,
                            check=True, text=True, capture_output=True)
    pieces = result.stdout.rsplit("@@", 1)[1]
    return json.loads("[" + ast.literal_eval("(" + pieces.strip() + ")") + "]")


class PortalInfoTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.schemas = yaml.safe_load(
            (ROOT / "docs" / "openapi.yaml").read_text(encoding="utf-8"))["components"]["schemas"]
        first, *cls.refusals = run_code(set())
        cls.info = json.loads(first)

    def test_fields(self):
        """All agreed fields, as docs/openapi.yaml describes them."""
        # "$ref" is resolved by hand: the validator gets one schema only
        schema = json.loads(json.dumps(self.schemas["Info"]))
        schema["properties"]["screens"]["items"] = self.schemas["ScreenName"]
        OAS30Validator(schema).validate(self.info)
        self.assertEqual(set(self.info), set(schema["properties"]))
        self.assertEqual(self.info["api"], 1)
        self.assertEqual(self.info["id"], "usp-ultra-4d5e6f")

    def test_features(self):
        """The names are right in the full build and without each feature."""
        self.assertEqual(self.info["features"], feature_names(set()))
        for left_out in ("", *(f.flag for f in FEATURES)):
            off = with_dependents({left_out} - {""})
            with self.subTest(left_out=left_out):
                expected = BASE + [f.name for f in FEATURES if f.flag not in off]
                self.assertCountEqual(feature_names(off), expected)

    def test_screens(self):
        """A full build has every screen, the smallest one only the base."""
        self.assertCountEqual(self.info["screens"], self.schemas["ScreenName"]["enum"])
        smallest = json.loads(run_code({f.flag for f in FEATURES})[0])
        self.assertEqual(smallest["screens"], ["time", "weather", "weather2"])
        self.assertEqual(smallest["features"], BASE)

    def test_refusals(self):
        codes = {}
        for line in self.refusals[:-1]:
            status, body = line.split(" ", 1)
            answer = json.loads(body)
            self.assertEqual((answer["ok"], answer["error"]), (False, "why"))
            codes[int(status)] = answer["code"]
        self.assertEqual(codes, {
            400: "invalid", 403: "invalid", 404: "invalid", 408: "time", 409: "off",
            413: "large", 415: "invalid", 431: "large", 500: "save", 501: "invalid", 503: "memory"})
        cut = json.loads(self.refusals[-1].split(" ", 1)[1])
        self.assertRegex(cut["error"], "^x{50,}$")

    def test_guard(self):
        """The same refusal: JSON for the API, plain text for /update."""
        portal = (SRC / "WebPortal.cpp").read_text(encoding="utf-8")
        functions = re.search(r"^__attribute__\(\(noinline\)\) static void refuse\(.*?"
                              r"^static bool guardRequest\(\) \{.*?^\}", portal, re.S | re.M)
        upload, api = [line.split("|") for line in
                       run_code(set(), GUARD_CODE.replace("@@", functions.group(0)))]
        self.assertEqual(upload, ["403", "text/plain", "Reboot pending"])
        self.assertEqual(api[:2], ["403", "application/json"])
        self.assertEqual(json.loads(api[2]),
                         {"ok": False, "code": "invalid", "error": "Reboot pending"})

    def test_portal_uses_them(self):
        """Every refusal goes through refuse(), with described codes only."""
        portal = (SRC / "WebPortal.cpp").read_text(encoding="utf-8")
        self.assertNotRegex(portal, r'error\\?":')
        # Only the firmware upload answers with plain text: stopped by the
        # guard (403), no file (400), no memory (500), a wrong file (422)
        plain = re.findall(r'send(?:_P)?\(([45]\d\d), "text/plain"', portal)
        self.assertEqual(plain, ["403", "400", "500", "422"])
        named = set(re.findall(r'PSTR\("(repeat|full|save|time)"\)', portal))
        usual = set(re.findall(r'return PSTR\("(\w+)"\)',
                               (SRC / "PortalRefusal.h").read_text(encoding="utf-8")))
        described = self.schemas["Error"]["properties"]["code"]["enum"]
        self.assertEqual(sorted(named | usual), sorted(described))
        longest = max(re.findall(r'(?:refuse\(\d+, |rejectSettings\(|return )PSTR\("([^"]*)"',
                                 portal), key=len)
        self.assertLess(len('{"ok":false,"code":"invalid","error":""}' + longest), 160)


if __name__ == "__main__":
    unittest.main()
