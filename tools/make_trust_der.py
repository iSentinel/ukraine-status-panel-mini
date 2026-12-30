#!/usr/bin/env python3
"""Turn the PEM certificate lists of src/MiniTrust.h into src/MiniTrustDer.h.

Why: on the ESP8266 the TLS library decodes PEM text at the start of every
HTTPS request. That decoding grows a temporary buffer step by step, which
costs extra memory and leaves gaps in it. The same certificates in binary
(DER) form are copied in one piece instead. This tool makes the binary
copies once, on the computer, so the panel never decodes PEM text.

Each list keeps its name (kAlertRoots and so on), but on the ESP8266 the
name stands for a number (src/TrustRef.h), so the PEM text itself is not
in the program. A certificate that appears in several lists is stored only
once.

Examples:
    python3 tools/make_trust_der.py           # write src/MiniTrustDer.h
    python3 tools/make_trust_der.py --check   # fail when it is out of date

Needs: Python 3.8+, loguru (pip install loguru).
"""

import argparse
import base64
import re
import sys
from pathlib import Path

from loguru import logger

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "src" / "MiniTrust.h"
TARGET = ROOT / "src" / "MiniTrustDer.h"

# One PEM list: static const char kName[] PROGMEM = R"PEM( ... )PEM";
LIST_RE = re.compile(
    r'static const char (k\w+)\[\] PROGMEM = R"PEM\((.*?)\)PEM";', re.S
)
CERT_RE = re.compile(
    r"-----BEGIN CERTIFICATE-----(.*?)-----END CERTIFICATE-----", re.S
)
BYTES_PER_LINE = 16

HEADER = """\
// MiniTrustDer.h: the certificates of MiniTrust.h in binary (DER) form.
// Made by tools/make_trust_der.py from MiniTrust.h. Do not edit by hand:
// change MiniTrust.h and run the tool again (a host test checks this).
// All tables are in flash (PROGMEM): read them with memcpy_P().
// ESP8266 only: the other boards use the PEM text of MiniTrust.h.
#pragma once
#include <Arduino.h>
#include "TrustRef.h"

namespace uspmini {

/** One certificate in binary (DER) form, kept in flash. */
struct DerCert {
  const uint8_t* data;
  uint16_t size;
};

/** The binary copies of one PEM list of MiniTrust.h. */
struct DerTrustList {
  const DerCert* certs;   // its certificates, in the same order
  uint8_t count;
};
"""


def read_lists(text):
    """Return [(name, [der bytes, ...]), ...] in the order of the file."""
    lists = []
    for name, body in LIST_RE.findall(text):
        certs = [
            base64.b64decode("".join(block.split()))
            for block in CERT_RE.findall(body)
        ]
        if not certs:
            raise ValueError(f"{name} holds no certificate")
        lists.append((name, certs))
    if not lists:
        raise ValueError("no PEM lists found")
    return lists


def c_array(name, data):
    """Return one certificate as C++ source lines."""
    lines = [f"static const uint8_t {name}[] PROGMEM = {{"]
    for start in range(0, len(data), BYTES_PER_LINE):
        chunk = data[start : start + BYTES_PER_LINE]
        lines.append("  " + ",".join(f"0x{b:02x}" for b in chunk) + ",")
    lines.append("};")
    return lines


def unique_certs(lists):
    """Give each different certificate one C++ name, in first-seen order."""
    names = {}
    for _, certs in lists:
        for der in certs:
            names.setdefault(der, f"kDerCert{len(names)}")
    return names


def render(text):
    """Return the full text of MiniTrustDer.h for MiniTrust.h `text`."""
    lists = read_lists(text)
    names = unique_certs(lists)
    out = [HEADER]
    for der, name in names.items():
        out += c_array(name, der)
    out.append("")
    for list_name, certs in lists:
        items = ",".join(f"{{{names[d]},{len(d)}}}" for d in certs)
        out.append(
            f"static const DerCert {list_name}Der[] PROGMEM = {{{items}}};"
        )
    out.append("// Every list, in the order of its number. The first is 1.")
    out.append("static const DerTrustList kDerTrustLists[] PROGMEM = {")
    out += [f"  {{{name}Der,{len(certs)}}}," for name, certs in lists]
    out.append("};")
    out.append(f"constexpr uint8_t kDerTrustListCount = {len(lists)};")
    for number, (name, _) in enumerate(lists, start=1):
        out.append(f"constexpr TrustRef {name}{{{number}}};")
    out += ["", "}  // namespace uspmini", ""]
    return "\n".join(out)


def main():
    """Write MiniTrustDer.h, or with --check only compare it."""
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument(
        "--check",
        action="store_true",
        help="only check that MiniTrustDer.h is up to date",
    )
    args = parser.parse_args()
    wanted = render(SOURCE.read_text())
    if args.check:
        if not TARGET.exists() or TARGET.read_text() != wanted:
            logger.error(
                "{} is out of date: run tools/make_trust_der.py", TARGET.name
            )
            sys.exit(1)
        logger.info("{} is up to date", TARGET.name)
        return
    TARGET.write_text(wanted)
    logger.success("wrote {}", TARGET)


if __name__ == "__main__":
    main()
