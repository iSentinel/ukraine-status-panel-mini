// SilentClient.h - keeps a connection that has not sent anything yet, while
// the web page serves another client (ESP8266, issue #330).
//
// Why: the web page serves one connection at a time. When the first packets
// of a client get lost, the client sends them again after 0.2 s, then at
// 0.6, 1.4, 3, 6.2 and 12.6 s. The web server of the core gave such a
// connection up after 5 s, or after 30 ms when another client waited. The
// client got no answer: a firmware upload ended at its start.
//
// How: a connection may stay silent for kFirstByteMs. When other clients
// wait, the silent one is put aside here after a short time (patience()) and
// served later. One place only: a connection takes memory. A second silent
// connection takes the place of the first, which is then closed (often one
// that a browser opened in advance and never used). expired() is asked in
// every round, whoever is served, so the wait also ends while other clients
// keep the page busy.
//
// No Arduino types, so that tests/test_silent_client.cpp builds it on a
// computer.
#pragma once
#include <stdint.h>

namespace silentclient {

// The longest wait for the first byte. Room for the repeat at 12.6 s.
constexpr uint32_t kFirstByteMs = 15000;
// How long it stays in hand while others need the web page: the time of the
// core's web server. A trial with 1 s for a list full of silent connections
// was worse: with three of them on a SmallTV Ultra 7 of 22 requests got no
// answer within 10 s, with the core's web server none of 58.
constexpr uint32_t kOthersWaitMs = 30;

// How long a silent connection may stay in hand before it is put aside.
//   dataWaits  a waiting connection has already sent something
//   listFull   no more connections can wait: a client with a request could
//              not get in
constexpr uint32_t patience(bool dataWaits, bool listFull) {
  return dataWaits || listFull ? kOthersWaitMs : kFirstByteMs;
}

// `Client` is the connection (WiFiClient). Client() is an empty one, and a
// connection closes when its last copy is gone.
template <class Client>
class Aside {
 public:
  // Puts `client` aside. `takenAt` is when the web page first took it: the
  // time aside counts too.
  void put(const Client& client, uint32_t takenAt) {
    client_ = client;
    takenAt_ = takenAt;
    used_ = true;
  }

  // Closes the connection that is aside, if there is one.
  void close() {
    client_ = Client();
    used_ = false;
  }

  // The connection that is aside: true when there is one, and itself.
  bool used() const { return used_; }
  Client& client() { return client_; }

  // True when the connection that is aside has something to read.
  bool hasData() { return used_ && client_.available() > 0; }

  // True when the connection that is aside must be closed now: it is still
  // silent, and its time is over or its client has left. One that has data
  // is served, also when the panel was busy and sees the data only after
  // kFirstByteMs: it cannot tell when they came.
  bool expired(uint32_t now) {
    if (!used_ || client_.available() > 0) return false;
    return !client_.connected() || now - takenAt_ > kFirstByteMs;
  }

  // Gives the connection back. False when none is aside.
  bool take(Client& client, uint32_t& takenAt) {
    if (!used_) return false;
    client = client_;
    takenAt = takenAt_;
    close();
    return true;
  }

 private:
  Client client_;
  uint32_t takenAt_ = 0;
  bool used_ = false;
};

}  // namespace silentclient
