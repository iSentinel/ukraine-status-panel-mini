// Cases of tests/test_portal_queue.py: the real rounds of PortalServer
// (src/WebPortal.cpp, in portal_code.inc) with made-up connections and a
// made-up clock. Which client is served, when a silent one is closed, and
// what the test build notes about it (issue #330).
#include <cassert>
#include <cstdio>
#include <deque>
#include <memory>
#include <string>

#include "ConnectionEnds.h"
#include "RequestIntake.h"
#include "SilentClient.h"
#include "WaitingClients.h"

namespace {

uint32_t clockMs = 0;
uint32_t freeBytes = 30000;
uint32_t millis() { return clockMs; }
void yield() {}
uint32_t platformFreeHeap() { return freeBytes; }
uint32_t platformMaxFreeBlock() { return 20000; }

// The other end of a connection, as the test sees it.
struct Peer {
  uint16_t port = 0;
  std::string data;       // arrived and not read yet
  bool here = true;       // the client keeps its side open
  bool answered = false;
  bool closed = false;    // the panel has let go of the connection
};
using PeerRef = std::shared_ptr<Peer>;

// The panel's side: closed with its last copy, as the core does it.
struct Link {
  PeerRef peer;
  explicit Link(PeerRef p) : peer(std::move(p)) {}
  ~Link() { peer->closed = true; }
};

enum { CLOSED = 0, ESTABLISHED = 4 };

class WiFiClient {
 public:
  WiFiClient() = default;
  explicit WiFiClient(const PeerRef& peer) : link_(std::make_shared<Link>(peer)) {}
  explicit operator bool() { return available() || connected(); }
  int available() { return link_ ? int(link_->peer->data.size()) : 0; }
  bool connected() { return link_ && link_->peer->here; }
  int status() { return connected() ? ESTABLISHED : CLOSED; }
  uint16_t remotePort() { return link_ ? link_->peer->port : 0; }
  size_t peekAvailable() { return size_t(available()); }
  const char* peekBuffer() { return link_->peer->data.data(); }
  void peekConsume(size_t count) { link_->peer->data.erase(0, count); }
  void abort() { link_.reset(); }
  void answer() { link_->peer->answered = true; }

 private:
  std::shared_ptr<Link> link_;
};

// The listening server: one connection may wait, as on the panel.
#define MAX_PENDING_CLIENTS_PER_PORT 1
struct Listener {
  std::deque<WiFiClient> waiting;
  bool hasClient() { return !waiting.empty(); }
  size_t hasClientData() {
    for (WiFiClient& one : waiting)
      if (one.available()) return size_t(one.available());
    return 0;
  }
  bool hasMaxPendingClients() { return waiting.size() >= MAX_PENDING_CLIENTS_PER_PORT; }
  WiFiClient accept() {
    if (waiting.empty()) return {};
    WiFiClient next = waiting.front();
    waiting.pop_front();
    return next;
  }
};

constexpr uint32_t HTTP_MAX_CLOSE_WAIT = 2000;
enum Status { HC_NONE, HC_WAIT_READ, HC_WAIT_CLOSE };
struct HTTPUpload { size_t totalSize = 0, currentSize = 0; };
struct Address { bool operator==(const char*) const { return false; } };
#define F(text) text

#if USP_MINI_PORTAL_DIAG
enum class PortalMemReason : uint8_t { Intake = 1, AlertRoom };
struct { uint32_t taken = 0; } g_portalDiag;
connends::Log g_connectionEnds;
void recordPortalMemory(PortalMemReason, uint32_t) {}
void recordPortalHeader(const intake::Intake&) {}
namespace loopdiag {
struct Totals { char download = '-'; };
Totals& totals() { static Totals t; return t; }
}  // namespace loopdiag
#endif

uint32_t routeLimit(const reqrules::Target&) { return 0; }

// The members of the real class that the rounds use.
class PortalServer {
 public:
  void serve();
  void makeRoom(const waitingclients::Room& need);
  bool takingLargeBody() const;
#if USP_MINI_PORTAL_DIAG
  void noteEnd(connends::Why why, uint16_t code = 0);
#else
  void noteEnd(connends::Why, uint16_t = 0) {}
#endif
  Listener _server;
  bool keepOpen = false;   // see answerRequest()

 private:
  bool takeNextClient();
  bool readRound();
  bool closeRound();
  // The page itself is not part of this test: every request is answered.
  // Its connection is closed, or waits for the client to close it.
  bool answerRequest() {
    _currentClient.answer();
    _currentClient.peekConsume(_currentClient.peekAvailable());
    if (!keepOpen) return false;
    _currentStatus = HC_WAIT_CLOSE;
    _statusChange = millis();
    return true;
  }
  void refuseRequest(portalbody::Verdict) {}
  void dropClient();
  void closeAside(connends::Why why);
  void swapAside();
  intake::Intake _request;
  silentclient::Aside<WiFiClient> _aside;
  WiFiClient _currentClient;
  Status _currentStatus = HC_NONE;
  unsigned long _statusChange = 0;
  bool _keepAlive = false;
  std::unique_ptr<HTTPUpload> _currentUpload;
  Address _currentUri;
};

#include "portal_code.inc"

const char kGet[] = "GET /api/status HTTP/1.1\r\n\r\n";

// One panel with its clock; every case starts with a new one.
struct Panel {
  PortalServer server;
  uint16_t lastPort = 100;

  Panel() {
    clockMs += 100000;
    freeBytes = 30000;
#if USP_MINI_PORTAL_DIAG
    g_connectionEnds = connends::Log();
#endif
  }
  // A client connects; `data` has arrived with it.
  PeerRef connect(const char* data = "") {
    auto peer = std::make_shared<Peer>();
    peer->port = ++lastPort;
    peer->data = data;
    server._server.waiting.emplace_back(peer);
    return peer;
  }
  // The main loop runs for `ms`, one round every 10 ms.
  void run(uint32_t ms) {
    for (uint32_t end = clockMs + ms; clockMs != end;) {
      clockMs += 10;
      server.serve();
    }
  }
  // Other clients ask without a break for `ms`.
  void runBusy(uint32_t ms) {
    for (uint32_t end = clockMs + ms; clockMs != end; run(10)) {
      if (!server._server.hasClient()) connect(kGet);
    }
  }
};

// The newest entry of the list is about `peer`. Nothing to check in a
// normal build, which keeps no list.
void assertNoted(const PeerRef& peer, connends::Why why, uint32_t count) {
#if USP_MINI_PORTAL_DIAG
  assert(g_connectionEnds.count() == count);
  const connends::End& end = g_connectionEnds.newest(0);
  assert(end.port == peer->port && end.why == why);
#else
  (void)peer; (void)why; (void)count;
#endif
}

void assertNothingNoted() {
#if USP_MINI_PORTAL_DIAG
  assert(g_connectionEnds.count() == 0);
#endif
}

// Alone: the first bytes may take almost 15 s, and no longer.
void testAlone() {
  Panel panel;
  const PeerRef late = panel.connect();
  panel.run(14900);
  assert(!late->closed);
  late->data = kGet;
  panel.run(20);
  assert(late->answered);
  assertNothingNoted();

  const PeerRef silent = panel.connect();
  panel.run(14900);
  assert(!silent->closed);
  panel.run(200);
  assert(silent->closed && !silent->answered);
  assertNoted(silent, connends::Why::NothingSent, 1);
}

// Another client is served after 30 ms; the silent one is served as soon as
// its data are there.
void testOthersAreServedMeanwhile() {
  Panel panel;
  const PeerRef late = panel.connect();
  panel.run(20);
  const PeerRef other = panel.connect(kGet);
  panel.run(60);
  assert(other->answered && !late->closed);
  panel.runBusy(6000);
  assert(!late->closed);
  late->data = kGet;
  panel.connect(kGet);         // also waits, and comes after it
  panel.run(20);
  assert(late->answered);
  assertNothingNoted();
}

// Clients that arrive without a break do not keep a silent one open: it is
// closed on time, and data that come later find it closed.
void testContinuousArrivals() {
  Panel panel;
  const PeerRef silent = panel.connect();
  panel.run(10);
  panel.runBusy(14900);
  assert(!silent->closed);
  panel.runBusy(200);
  assert(silent->closed);
  assertNoted(silent, connends::Why::NothingSent, 1);
  silent->data = kGet;
  panel.runBusy(1000);
  assert(!silent->answered);
}

// The panel was busy with a download when the time ran out, and the data
// came meanwhile. When exactly is not known: the client gets its answer.
void testDataDuringALongPause() {
  Panel panel;
  const PeerRef late = panel.connect();
  panel.run(10);
  panel.runBusy(1000);
  clockMs += 18000;
  late->data = kGet;
  panel.run(20);
  assert(late->answered);
  // The same without data: closed in the first round after the pause.
  const PeerRef silent = panel.connect();
  panel.run(10);
  panel.runBusy(1000);
  clockMs += 18000;
  panel.run(10);
  assert(silent->closed);
}

// A silent client that leaves while it is aside is let go at once.
void testLeavesWhileAside() {
  Panel panel;
  const PeerRef gone = panel.connect();
  panel.run(10);
  panel.runBusy(500);
  gone->here = false;
  panel.runBusy(20);
  assert(gone->closed);
  assertNoted(gone, connends::Why::ClientLeft, 1);
}

// One place aside: the second silent client takes it from the first.
void testSecondSilentClient() {
  Panel panel;
  const PeerRef first = panel.connect();
  panel.run(10);
  panel.runBusy(500);
  panel.run(20);               // nobody waits: it is in hand again
  assert(!first->closed);
  const PeerRef second = panel.connect();
  panel.run(60);               // the list is full of silent ones
  panel.runBusy(500);
  assert(first->closed && !second->closed);
  assertNoted(first, connends::Why::MadeWay, 1);
  second->data = kGet;
  panel.run(30);
  assert(second->answered);
}

// Silent clients that come back at once when they are closed do not hold up
// one with a request: it gets in within 100 ms every time.
void testManySilentClients() {
  Panel panel;
  std::deque<PeerRef> silent;
  for (int asks = 0; asks < 50; ++asks) {
    for (int round = 0; round < 20; ++round) {
      if (!panel.server._server.hasClient()) silent.push_back(panel.connect());
      panel.run(10);
    }
    uint32_t waited = 0;
    for (; panel.server._server.hasClient(); waited += 10) panel.run(10);
    assert(waited <= 100);
    const PeerRef asking = panel.connect(kGet);
    panel.run(60);
    assert(asking->answered);
  }
}

// The silent client that is aside sends its request while another silent one
// is in hand: it is served at once, with and without a third client. The
// other one goes aside and keeps its own time and port.
void testDataWhileAnotherIsSilent(bool withThird) {
  Panel panel;
  const PeerRef ready = panel.connect();
  panel.run(10);
  const PeerRef silent = panel.connect();
  panel.run(60);               // the first is aside, the second in hand
  ready->data = kGet;
  const PeerRef third = withThird ? panel.connect(kGet) : nullptr;
  panel.run(10);
  assert(ready->answered && !silent->closed);
  panel.run(50);
  assert(!third || third->answered);
  assertNothingNoted();
  panel.run(14850);
  assert(!silent->closed);
  panel.run(200);
  assert(silent->closed);
  assertNoted(silent, connends::Why::NothingSent, 1);
}

// The same with a client in hand that has its answer and does not close.
// Checked by its effect: the data are read in the next round.
void testDataWhileAnAnswerIsClosing() {
  Panel panel;
  const PeerRef late = panel.connect();
  panel.run(10);
  const PeerRef other = panel.connect(kGet);
  panel.server.keepOpen = true;
  panel.run(50);
  assert(other->answered && !other->closed && !late->closed);
  late->data = kGet;
  panel.run(20);
  assert(late->answered);
  assertNothingNoted();
}

// An alert check closes it only when the memory is short.
void testAlertCheck() {
  Panel panel;
  const PeerRef silent = panel.connect();
  panel.run(10);
  panel.runBusy(500);
  panel.server.makeRoom({28000, 6400});
  assert(!silent->closed);
  freeBytes = 20000;
  panel.server.makeRoom({28000, 6400});
  assert(silent->closed);
  assertNoted(silent, connends::Why::MadeWay, 1);
}

}  // namespace

int main() {
  testAlone();
  testOthersAreServedMeanwhile();
  testContinuousArrivals();
  testDataDuringALongPause();
  testLeavesWhileAside();
  testSecondSilentClient();
  testManySilentClients();
  testDataWhileAnotherIsSilent(false);
  testDataWhileAnotherIsSilent(true);
  testDataWhileAnAnswerIsClosing();
  testAlertCheck();
  std::puts(USP_MINI_PORTAL_DIAG ? "PASS: portal queue, test build"
                                 : "PASS: portal queue, normal build");
}
