// Stand-in for the panel around src/MiniAida64.cpp, for the test of when it
// connects to the PC (service_cases.cpp). Time and free memory are plain
// numbers that a case sets. The other headers of this folder lead here.
#pragma once
#include <cstdint>
#include <cstdlib>
#include <new>
#include <vector>

#include "MiniAida64Session.h"
#include "WifiReserve.h"

struct Panel {
  uint32_t now = 0;
  uint32_t heap = 30000;
  bool wifi = true, starved = false, largeBody = false, windowOpen = true;
  bool noMemory = false;     // new gives nothing
  uint8_t goodChecks = 0;    // good alert checks after a skipped one
  uspmini::Aida64Connect answer = uspmini::Aida64Connect::Failed;
  const char* data = "";     // what the PC sends after the connection
  std::vector<uint32_t> opens;   // times of the connections
  uint32_t allocations = 0;
};
inline Panel panel;

inline uint32_t millis() { return panel.now; }
struct EspClass {
  uint32_t getFreeHeap() { return panel.heap; }
};
inline EspClass ESP;
inline bool netConnected() { return panel.wifi; }
inline bool webPortalTakingLargeBody() { return panel.largeBody; }

struct IPAddress {
  uint32_t value;
  explicit operator uint32_t() const { return value; }
};

namespace uspmini {
/** Free memory that an alert check needs; the figure of the real one. */
inline uint32_t tlsFreeNeed(uint32_t) { return 29012; }

struct MiniClientStub {
  struct Skip {
    uint8_t goodSince;
  };
  bool alertsEnabled() const { return true; }
  bool alertStarved() const { return panel.starved; }
  Skip alertSkip() const { return {panel.goodChecks}; }
  uint16_t alertRx() const { return 4096; }
  bool lanStepFits(uint32_t) const { return panel.windowOpen; }
};
inline MiniClientStub miniClient;

/** The connection to the PC: notes when it was opened. */
class Aida64Tcp final : public Aida64Port {
 public:
  Aida64Tcp(const IPAddress&, uint16_t) {}
  Aida64Connect begin() override {
    panel.opens.push_back(panel.now);
    at_ = panel.data;
    return panel.answer;
  }
  Aida64Connect poll() override { return panel.answer; }
  size_t read(uint8_t* out, size_t capacity) override {
    size_t n = 0;
    while (n < capacity && *at_) out[n++] = uint8_t(*at_++);
    return n;
  }
  bool connected() override { return true; }
  void close() override {}

 private:
  const char* at_ = "";
};
}  // namespace uspmini
