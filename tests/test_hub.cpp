// The USP Hub at home (src/MiniHub.h): which addresses are accepted, and when
// the panel asks the Hub.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "../src/MiniHub.h"

using namespace uspmini;

static bool valid(const char* text) { return validHub(text, strlen(text)); }

static void testAddresses() {
  for (const char* good : {"", "192.168.1.10:8080", "1.2.3.4:1", "255.255.255.255:65535"})
    assert(valid(good));
  for (const char* bad : {"192.168.1.10", "192.168.1.10:", "192.168.1.10:0", "192.168.1.10:65536",
                          "192.168.1.10:999999", "192.168.1.10:80a", "192.168.1.10:-1", "hub.local:8080",
                          "192.168.1.256:80", "192.168.1:80", ":8080", "http://1.2.3.4:80",
                          "1.2.3.4:80/x", "1.2.3.4:80:80", "0192.0168.01.010:80", "192.168.1.10:0080800",
                          "1.2.3.4:4294967297", "1.2.3.4:4294975376", "1.2.3.4:000080"})
    assert(!valid(bad));
  assert(!validHub("1.2.3.4:80\0x", 12));
}

static void testPause() {
  HubState hub;
  const uint32_t start = UINT32_MAX - 1000;   // the clock begins again meanwhile
  assert(!hub.used() && !hub.ready(start));
  hub.use("192.168.1.10:8080");
  assert(hub.ready(start) && !strcmp(hub.address(), "192.168.1.10:8080"));
  hub.note(true, 200, start);
  hub.note(false, kHubNoAnswer, start);   // it works, but has nothing fresh
  assert(hub.ready(start) && hub.answers() == 1);
  hub.note(false, -1, start);
  assert(!hub.ready(start + kHubPauseMs - 1) && hub.paused());
  hub.use("192.168.1.10:8080");   // saving other settings does not end the pause
  assert(!hub.ready(start + 1));
  assert(hub.ready(start + kHubPauseMs) && !hub.paused());
  hub.note(false, 200, start);   // an answer that breaks off
  hub.use("192.168.1.11:8080");
  assert(hub.ready(start));
  hub.use("");
  assert(!hub.ready(start));
}

int main() {
  testAddresses();
  testPause();
  std::puts("PASS: address of the Hub and its pause");
}
