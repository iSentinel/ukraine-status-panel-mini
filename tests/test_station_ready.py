#!/usr/bin/env python3
"""Check that an ESP32 board notices every loss of the home Wi-Fi (#436).

The ESP32 core does not change WiFi.status() when a connection ends with
reason 2 (AUTH_EXPIRE). The test cuts stationReady() out of src/Net.cpp and
builds it with a made-up radio that behaves like core 3.3.13, together with
the real rules for joining again (MiniWifiRetryPolicy.h). After such a loss
the panel must join again every 10 seconds.

Run: python3 tests/test_station_ready.py
"""
import subprocess
import sys
import tempfile
from pathlib import Path

from loguru import logger

from test_data_file_requests import ROOT, cut_function

NET = ROOT / "src" / "Net.cpp"
CASES = r"""
#include <cassert>
#include "MiniWifiRetryPolicy.h"

enum { WL_DISCONNECTED, WL_CONNECTED };
constexpr int kAuthExpire = 2, kBeaconTimeout = 200;

// The two ways to ask the radio, as the cores have them.
struct Radio {
  int word = WL_DISCONNECTED;   // status()
  bool address = false;         // the state of the connection itself
  int status() const { return word; }
  bool isConnected() const { return address; }
  void gotAddress() { word = WL_CONNECTED; address = true; }
  void lost(int reason) {
    address = false;
#if defined(ARDUINO_ARCH_ESP32)
    if (reason == kAuthExpire) return;   // STA.cpp: the word stays
#endif
    word = WL_DISCONNECTED;
  }
} WiFi;

@FUNCTION@

// Joins that the panel starts in the 35 seconds after a loss.
int joinsAfter(int reason) {
  uspmini::SteadyLinkRetry link;
  WiFi.gotAddress();
  assert(stationReady());
  uint32_t now = 0;
  for (; now < 60000; now += 100) link.step(now, stationReady(), true, 1);
  WiFi.lost(reason);
  assert(!stationReady());
  int joins = 0;
  for (const uint32_t end = now + 35000; now < end; now += 100)
    joins += link.step(now, stationReady(), false, 1) == uspmini::LinkStep::Again;
  return joins;
}

int main() {
  assert(!stationReady());
  assert(joinsAfter(kBeaconTimeout) == 3);
  assert(joinsAfter(kAuthExpire) == 3);
}
"""


def run(folder, flags):
    """Build and run the cases with `flags`; False when they fail."""
    text = CASES.replace("@FUNCTION@", cut_function(
        NET.read_text(encoding="utf-8"), "static bool stationReady("))
    source, binary = Path(folder) / "cases.cpp", Path(folder) / "cases"
    source.write_text(text, encoding="utf-8")
    for command in (["g++", "-std=c++17", "-Wall", "-Wextra", *flags, "-I",
                     str(ROOT / "src"), str(source), "-o", str(binary)],
                    [str(binary)]):
        result = subprocess.run(command, capture_output=True, text=True)
        if result.returncode:
            logger.error("{}", (result.stdout + result.stderr)[-3000:])
            return False
    return True


def main():
    """Run the cases for both chips; return the exit code."""
    with tempfile.TemporaryDirectory() as folder:
        for flags in (["-DARDUINO_ARCH_ESP32"], []):
            if not run(folder, flags):
                return 1
    logger.success("PASS: every loss of the home Wi-Fi is noticed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
