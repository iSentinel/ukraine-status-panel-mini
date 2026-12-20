"""Run the real low-priority dispatcher with simultaneous fuel and sports polls."""

import subprocess
import tempfile
import unittest
from pathlib import Path

SRC = Path(__file__).resolve().parents[1] / "src"

HARNESS = r"""
#include <cassert>
#include "MiniPollPolicy.h"
#include "MiniPowerBudget.h"
using namespace uspmini;

uint32_t nowMs = 10000;
uint32_t millis() { return nowMs; }
struct MiniClient {
    bool alertsEnabled_ = false, weatherEnabled_ = false, networkTried_ = false;
    uint32_t alertAt_ = 0, alertDelay_ = 0, weatherAt_ = 0, weatherDelay_ = 0;
    uint32_t networkDone_ = 0;
    int fuel = 0, sports = 0;
    void servicePower(uint32_t) {}
    bool powerGroupNext() { return false; }
    bool weather2Due(uint32_t) { return false; }
    bool updateDue(uint32_t) { return false; }
    bool currencyDue(uint32_t) { return false; }
    bool cryptoDue(uint32_t) { return false; }
    bool airDue(uint32_t) { return false; }
    void serviceWeather2() { assert(false); }
    void serviceUpdate() { assert(false); }
    void serviceCurrency() { assert(false); }
    void serviceCrypto() { assert(false); }
    void serviceAir() { assert(false); }
#if USP_MINI_FUEL
    int fuelDue(uint32_t) { return fuel ? -1 : 0; }
    void serviceFuel(int file) {
        assert(file == 0);
        ++fuel;
        networkTried_ = true;
        networkDone_ = millis();
    }
#endif
#if USP_MINI_SPORTS
    bool sportsDue(uint32_t) { return !sports; }
    void serviceSports() { ++sports; }
#endif
    void serviceLowPriority(uint32_t);
};

int main() {
    MiniClient client;
    client.serviceLowPriority(millis());
    assert(client.fuel == USP_MINI_FUEL);
    assert(client.sports == (USP_MINI_SPORTS && !USP_MINI_FUEL));
    // The next eligible turn must still pick up the pending calendar.
    nowMs += kNetworkGapMs - 1;
    client.serviceLowPriority(millis());
    assert(client.sports == (USP_MINI_SPORTS && !USP_MINI_FUEL));
    ++nowMs;
    client.serviceLowPriority(millis());
    assert(client.fuel == USP_MINI_FUEL);
    assert(client.sports == USP_MINI_SPORTS);
}
"""


class DispatchTest(unittest.TestCase):
    def test_one_request_per_turn(self):
        """Compile the production method for each pair of feature flags."""
        source = (SRC / "MiniClient.cpp").read_text(encoding="utf-8")
        start = source.index("void MiniClient::serviceLowPriority(")
        end = source.index("\n}", start) + 2
        with tempfile.TemporaryDirectory() as folder:
            binary = Path(folder) / "dispatch"
            for fuel, sports in ((1, 1), (1, 0), (0, 1), (0, 0)):
                with self.subTest(fuel=fuel, sports=sports):
                    subprocess.run(
                        ["g++", "-std=c++17", "-I", str(SRC),
                         f"-DUSP_MINI_FUEL={fuel}", f"-DUSP_MINI_SPORTS={sports}",
                         "-x", "c++", "-", "-o", str(binary)],
                        input=HARNESS + source[start:end], text=True, check=True,
                    )
                    subprocess.run([str(binary)], cwd=folder, check=True)


if __name__ == "__main__":
    unittest.main()
