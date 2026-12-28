// Host test of src/SilentClient.h: a connection that has not sent anything
// yet is kept while another client is served (issue #330).
// Run: g++ -std=c++17 -Isrc tests/test_silent_client.cpp -o t && ./t
#include <cassert>
#include <cstdio>
#include <memory>

#include "SilentClient.h"

namespace {

using namespace silentclient;

// A connection: copies share it, and it closes with the last copy.
struct Client {
  std::shared_ptr<int> bytes;
  Client() = default;
  explicit Client(int ready) : bytes(std::make_shared<int>(ready)) {}
  int available() { return bytes ? *bytes : 0; }
  bool connected() { return bool(bytes); }
};

// The repeats of a lost first packet all fall into the wait, and a client
// with a request does not wait for a silent one.
void testTimes() {
  static_assert(kFirstByteMs > 12600, "the repeat at 12.6 s must fit");
  assert(patience(false, false) == kFirstByteMs);
  assert(patience(true, false) == kDataWaitsMs && patience(true, true) == kDataWaitsMs);
  assert(patience(false, true) == kListFullMs);
  assert(kDataWaitsMs < kListFullMs && kListFullMs < kFirstByteMs);
}

void testKeptAndGivenBack() {
  Aside<Client> aside;
  Client client(0);
  const std::weak_ptr<int> link = client.bytes;
  aside.put(client, 1234);
  client = Client();                 // the web page lets go of its copy
  assert(!link.expired() && !aside.hasData());
  *link.lock() = 536;                // its first packet arrives
  assert(aside.hasData());
  Client back;
  uint32_t takenAt = 0;
  assert(aside.take(back, takenAt));
  assert(back.bytes == link.lock() && takenAt == 1234);
  back = Client();
  assert(link.expired());            // no copy stays behind
  assert(!aside.hasData() && !aside.take(back, takenAt));
}

// One place: the second silent connection closes the first.
void testOnePlace() {
  Aside<Client> aside;
  Client first(0), second(0);
  const std::weak_ptr<int> one = first.bytes, two = second.bytes;
  aside.put(first, 1);
  first = Client();
  aside.put(second, 2);
  second = Client();
  assert(one.expired() && !two.expired());
  aside.close();                     // an alert check needs the memory
  assert(two.expired() && !aside.hasData());
}

}  // namespace

int main() {
  testTimes();
  testKeptAndGivenBack();
  testOnePlace();
  std::puts("test_silent_client: OK");
}
