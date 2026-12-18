// Packets a made-up MQTT broker sends to the panel, shared by
// tests/test_mqtt_packet.cpp and tests/test_mqtt_session.cpp.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "MiniMqttPacket.h"

namespace mqtttest {

/**
 * A PUBLISH packet from the broker with QoS 0: `topic`, then `text`.
 * `flags` are the low four bits of the first byte (1 = retained, 2 = QoS 1).
 */
inline std::vector<uint8_t> incoming(const std::string& topic, const std::string& text,
                                     uint8_t flags = 0) {
  const size_t body = 2 + topic.size() + text.size();
  std::vector<uint8_t> out = {uint8_t(uspmini::kMqttPublish | flags)};
  uint8_t length[4];
  const size_t n = uspmini::mqttLength(uint32_t(body), length, sizeof(length));
  out.insert(out.end(), length, length + n);
  out.push_back(uint8_t(topic.size() >> 8));
  out.push_back(uint8_t(topic.size() & 0xFF));
  out.insert(out.end(), topic.begin(), topic.end());
  out.insert(out.end(), text.begin(), text.end());
  return out;
}

}  // namespace mqtttest
