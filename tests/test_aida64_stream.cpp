#include "MiniAida64Stream.h"
#include <cassert>
#include <cstdio>
#include <string>

using namespace uspmini;

static int feed(Aida64Stream& parser, const std::string& bytes, Aida64Sample& sample) {
  int count = 0;
  for (char c : bytes) count += parser.feed(c, sample);
  return count;
}

int main() {
  const std::string event =
      "data: Page0|{|}Simple1|CPU_LOAD 13%{|}Simple2|CPU_TEMP 71\xc2\xb0" "C{|}"
      "Simple3|CPU_POWER 15.90 W{|}Simple4|RAM_LOAD 27%{|}"
      "Simple5|SSD_TEMP 49\xc2\xb0" "C{|}Simple6|NET_RX 0.0 KB/s{|}"
      "Simple7|NET_TX 0.0 KB/s{|}\n\n";
  Aida64Stream parser;
  Aida64Sample sample;
  assert(feed(parser, "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\n\r\n", sample) == 0);
  assert(feed(parser, event, sample) == 1);
  assert(sample.valid == 127 && sample.values[0] == 1300 && sample.values[1] == 7100);
  assert(sample.values[2] == 1590 && sample.values[3] == 2700 && sample.values[4] == 4900);
  assert(sample.values[5] == 0 && sample.values[6] == 0);
  for (size_t i = 0; i < event.size(); ++i) {
    Aida64Stream truncated;
    assert(feed(truncated, event.substr(0, i), sample) == 0);
  }
  assert(feed(parser, "data: " + std::string(300, 'x') + "\n\n", sample) == 0);
  assert(feed(parser, "data: X|CPU_LOAD 101%{|}\n\n", sample) == 0);
  // Several sensors for one reading: the largest valid value is kept,
  // whatever their order, and a sensor without a value is passed over.
  assert(feed(parser, "data: X|CPU_LOAD 1%{|}Y|CPU_LOAD 2%{|}\n\n", sample) == 1);
  assert(sample.valid == 1 && sample.values[0] == 200);
  assert(feed(parser, "data: A|NET_RX 0.0 KB/s{|}B|NET_RX 16.1 KB/s{|}"
                      "C|NET_RX 0.0 KB/s{|}\n\n", sample) == 1);
  assert(sample.valid == 32 && sample.values[5] == 1610);
  assert(feed(parser, "data: A|CPU_TEMP -5 C{|}B|CPU_TEMP -7 C{|}\n\n", sample) == 1);
  assert(sample.valid == 2 && sample.values[1] == -500);
  assert(feed(parser, "data: A|CPU_TEMP {|}B|CPU_TEMP 61\xc2\xb0" "C{|}"
                      "C|CPU_TEMP{|}\n\n", sample) == 1);
  assert(sample.valid == 2 && sample.values[1] == 6100);
  // Temperature spellings: with or without a space and a degree sign.
  for (const char* unit : {"\xc2\xb0" "C", " \xc2\xb0" "C", " C", "C"}) {
    const std::string field = std::string("data: X|SSD_TEMP 49.5") + unit;
    assert(feed(parser, field + "{|}\n\n", sample) == 1);
    assert(sample.valid == 16 && sample.values[4] == 4950);
  }
  for (const char* unit : {"", " ", "\xc2\xb0", "  C", " F", "\xb0" "C", " CC"}) {
    const std::string field = std::string("data: X|SSD_TEMP 49") + unit;
    assert(feed(parser, field + "{|}\n\n", sample) == 0);
  }
  assert(feed(parser, "data: X|CPU_POWER 999999999999 W{|}\n\n", sample) == 0);
  assert(feed(parser, "data: X|CPU_LOAD 1%{|}broken\n\n", sample) == 0);
  assert(feed(parser, event, sample) == 1);
  assert(feed(parser, "data: X|CPU_LOAD 1%{|}" + std::string(1, '\0') + "bad\n\n", sample) == 0);
  assert(feed(parser, "data: X|CPU_LOAD 1\r2%{|}\n\n", sample) == 0);
  assert(feed(parser, "data: X|CPU_LOAD 0%{|}\r\n\r\n", sample) == 1);
  assert(sample.valid == 1 && sample.values[0] == 0);
  for (const char* key : {"FPS", "AIDA FPS", "RTSS FPS"}) {
    const std::string fps = "data: Page0|{|}Simple8|" + std::string(key);
    assert(feed(parser, fps + " 60 FPS{|}\n\n", sample) == 1);
    assert(sample.valid == 128 && sample.values[7] == 6000);
    assert(feed(parser, fps + " 0 FPS{|}\n\n", sample) == 1);
    assert(sample.valid == 128 && sample.values[7] == 0);
    assert(feed(parser, fps + " -1 FPS{|}\n\n", sample) == 0);
  }
  assert(feed(parser, event.substr(0, event.size()-2) +
      "Simple8|AIDA FPS 49 FPS{|}\n\n", sample) == 1);
  assert(sample.valid == 255 && sample.values[7] == 4900);
  assert(feed(parser, "data: X|FPS 60 FPS{|}Y|RTSS FPS 30 FPS{|}\n\n", sample) == 1);
  assert(sample.valid == 128 && sample.values[7] == 6000);
  std::string longEvent = "data: Page0|{|}";
  for (int i = 0; i < 30; ++i) longEvent += "Unknown|unused sensor 123{|}";
  longEvent += "Simple8|FPS 144 FPS{|}\n\n";
  assert(feed(parser, longEvent, sample) == 1);
  assert(sample.valid == 128 && sample.values[7] == 14400);
  assert(feed(parser, "data: X|FPS 60 FPS{|}" + std::string(100, 'x') + "\n\n", sample) == 0);
  // A damaged CRLF must discard the complete pending sample, then recover.
  assert(feed(parser, "data: X|FPS 72 FPS{|}\r\r\n\r\n", sample) == 0);
  assert(feed(parser, "data: X|FPS 73 FPS{|}\rX\n\n", sample) == 0);
  assert(feed(parser, "data: X|FPS 0 FPS{|}\r\n\r\n", sample) == 1);
  assert(sample.valid == 128 && sample.values[7] == 0);
  // Braces inside unknown fields must not be treated as delimiters.
  assert(feed(parser, "data: Unknown|a}b{c|d}e{|}X|FPS 60 FPS{|}\n\n", sample) == 1);
  assert(sample.valid == 128 && sample.values[7] == 6000);
  // A sensor with a bad value does not hide another one for the same reading.
  assert(feed(parser, "data: X|CPU_LOAD bad{|}Y|CPU_LOAD 2%{|}\n\n", sample) == 1);
  assert(sample.valid == 1 && sample.values[0] == 200);
  assert(feed(parser, event, sample) == 1);
  // A partial event must never publish validity from a previous event.
  assert(feed(parser, event, sample) == 1);
  assert(feed(parser, "data: X|FPS 120 FPS{|}\n\n", sample) == 1);
  assert(sample.valid == 128 && sample.values[7] == 12000);
  assert(feed(parser, "data: X|CPU_LOAD 42%{|}\n", sample) == 0);
  parser.reset();
  assert(feed(parser, "\n", sample) == 0);
  assert(feed(parser, "data: X|RAM_LOAD 23%{|}\n\n", sample) == 1);
  assert(sample.valid == 8 && sample.values[3] == 2300);
  // Reusing a dirty line buffer must not expose bytes beyond the current line.
  assert(feed(parser, "data: " + std::string(95, 'x') + "\n\n", sample) == 0);
  parser.reset();
  assert(feed(parser, "data: ReLoad\n\n", sample) == 0);
  assert(parser.takeReload());
  assert(!parser.takeReload());
  assert(feed(parser, "data: X|FPS 1 FPS{|}\n\n", sample) == 1);
  assert(sample.valid == 128 && sample.values[7] == 100);
  for (unsigned i = 0; i < 7; ++i) assert(sample.values[i] == 0);
  // Prefix dispatch must not turn unknown labels into known sensors.
  for (const char* key : {"CPU_LOAD_EXTRA", "CPU", "RAM_LOAD_EXTRA",
                          "SSD_TEMP_EXTRA", "NET_RX_EXTRA", "NET_TX_EXTRA",
                          "FPS_EXTRA", "AIDA FPS_EXTRA", "RTSS FPS_EXTRA",
                          "AIDA", "RTSS", "unknown", ""}) {
    const std::string unknown = "data: X|" + std::string(key) + " 1%{|}";
    assert(feed(parser, unknown + "\n\n", sample) == 0);
    assert(feed(parser, unknown + "Y|FPS 60 FPS{|}\n\n", sample) == 1);
    assert(sample.valid == 128 && sample.values[7] == 6000);
  }
  // Truncated keys and longer lookalikes must not claim a sensor slot.
  const std::string all = event.substr(0, event.size() - 2) + "Z|FPS 60 FPS{|}\n\n";
  for (const std::string key : {"CPU_LOAD", "CPU_TEMP", "CPU_POWER", "RAM_LOAD",
                                "SSD_TEMP", "NET_RX", "NET_TX", "FPS"}) {
    for (size_t n = 0; n <= key.size(); ++n) {
      const std::string prefix = "data: X|" + key.substr(0, n);
      assert(feed(parser, prefix + "{|}" + all.substr(6), sample) == 1);
      assert(sample.valid == 255);
    }
    assert(feed(parser, "data: X|" + key + "_ALT 1{|}" + all.substr(6), sample) == 1);
    assert(sample.valid == 255);
  }
  // Numeric boundaries use hundredths. Only temperatures may be negative.
  for (const char* field : {"CPU_LOAD -0.01%", "RAM_LOAD 100.01%", "NET_RX -1 KB/s",
                            "CPU_POWER 1.234 W", "FPS 10000.01 FPS", "FPS 1. FPS",
                            "CPU_LOAD .5%", "FPS 60.001 FPS", "RAM_LOAD 00.000%"}) {
    assert(feed(parser, std::string("data: X|") + field + "{|}\n\n", sample) == 0);
  }
  assert(feed(parser, "data: A|CPU_LOAD 100.00%{|}B|CPU_TEMP -1.5°C{|}"
                      "C|RAM_LOAD 0%{|}D|FPS 10000 FPS{|}\n\n", sample) == 1);
  assert(sample.valid == 139 && sample.values[0] == 10000 && sample.values[1] == -150);
  assert(sample.values[3] == 0 && sample.values[7] == 1000000);
  // GPU readings: a load in percent and a temperature, places 8 and 9.
  assert(feed(parser, "data: A|GPU_LOAD 64%{|}B|GPU_TEMP 70 C{|}C|GPU_TEMP 77 C{|}"
                      "D|FPS 60 FPS{|}\n\n", sample) == 1);
  assert(sample.valid == 0x380 && sample.values[kAidaGpuLoad] == 6400);
  assert(sample.values[kAidaGpuTemp] == 7700 && sample.values[kAidaFps] == 6000);
  assert(feed(parser, "data: A|GPU_LOAD 101%{|}B|GPU_TEMP 77 W{|}\n\n", sample) == 0);
  assert(feed(parser, "data: A|GPU_LOAD_X 5%{|}B|GPU 5%{|}\n\n", sample) == 0);
  // A frame of the owner's PC with the ready profile (23.12.2026): empty
  // fields for adapters and a GPU sensor the PC lacks, "N/A" for the rest.
  std::string real = "data: Page0|{|}Simple1|CPU_LOAD 23%{|}Simple2|CPU_TEMP 60 C{|}"
      "Simple3|CPU_TEMP N/A C{|}Simple4|CPU_TEMP N/A C{|}Simple5|CPU_POWER 15.14 W{|}"
      "Simple6|CPU_POWER N/A W{|}Simple7|RAM_LOAD 33%{|}Simple8|SSD_TEMP 43 C{|}"
      "Simple9|SSD_TEMP 36 C{|}Simple10|{|}Simple11|{|}";
  for (const char* rate : {"0.0", "0.0", "0.0", "500.3"})
    real += std::string("SimpleA|NET_RX ") + rate + " KB/s{|}";
  real += "Simple16|{|}Simple17|{|}Simple18|{|}Simple19|{|}";
  for (const char* rate : {"0.0", "0.0", "0.0", "24.5"})
    real += std::string("SimpleB|NET_TX ") + rate + " KB/s{|}";
  real += "Simple24|{|}Simple25|{|}Simple26|{|}Simple27|{|}Simple28|FPS 0 FPS{|}"
          "Simple29|{|}Simple30|GPU_TEMP N/A C{|}Simple31|GPU_TEMP N/A C{|}\n\n";
  assert(feed(parser, real, sample) == 1);
  assert(sample.valid == 255 && sample.values[0] == 2300 && sample.values[1] == 6000);
  assert(sample.values[2] == 1514 && sample.values[3] == 3300 && sample.values[4] == 4300);
  assert(sample.values[5] == 50030 && sample.values[6] == 2450 && sample.values[7] == 0);
  Aida64Stream strict(true);
  assert(feed(strict, event, sample) == 0);
  assert(feed(strict, "HTTP/1.1 404 Not Found\r\nContent-Type: text/event-stream\r\n\r\n" + event, sample) == 0);
  const std::string headers = "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\n\r\n";
  assert(feed(strict, headers + event + headers + event, sample) == 2);
  // Allow content parameters but reject a longer media type or truncated prefix.
  for (const char* type : {"text/event-strea", "text/event-streaming", "text/plain"}) {
    strict.reset();
    const std::string bad = std::string("HTTP/1.1 200 OK\nContent-Type: ") + type + "\n\n";
    assert(feed(strict, bad + event, sample) == 0);
  }
  strict.reset();
  assert(feed(strict, "HTTP/1.1 200 OK\nContent-Type: text/event-stream; charset=utf-8\n\n"
                      + event, sample) == 1);
  strict.reset();
  assert(feed(strict, event, sample) == 0);
  std::printf("PASS: AIDA64 stream; parser=%zu sample=%zu bytes\n", sizeof(parser), sizeof(sample));
}
