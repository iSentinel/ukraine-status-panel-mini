// Reads the bytes of the MQTT broker one by one, without asking the network
// before every single one of them (issue #493).
//
// available() of the ESP32 core asks the network stack on every call, even
// when the bytes are in memory already. This class remembers the answer for
// the bytes that are known to be there and asks again when they are used up.
// It keeps no data itself. An object of it must not live longer than one call
// of the MQTT service. No Arduino code in here: tests/test_mqtt_session.cpp
// runs it on a computer.
#pragma once
#include "MiniMqttSession.h"

namespace uspmini {

class MqttUnread {
 public:
  // The next byte of `client`, or -1 when there is none now. Never waits.
  template <class Client>
  int read(Client& client) {
    if (left_ <= 0) {
      const int there = client.available();
      left_ = there < kMqttReadBatch ? there : kMqttReadBatch;
      if (left_ <= 0) return -1;
    }
    const int b = client.read();
    if (b < 0) left_ = 0;   // the line failed: ask again next time
    else --left_;
    return b;
  }

  // The connection is closed: nothing of it may be used for the next one.
  void forget() { left_ = 0; }

 private:
  int left_ = 0;   // bytes that are there for certain
};

}  // namespace uspmini
