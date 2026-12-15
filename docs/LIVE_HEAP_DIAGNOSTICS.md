# Live heap diagnostics on ESP32

The old live sampler reused the ESP8266 compact crash-record format, which
saturated at 65535 and hid that value as an unknown reading. The live ESP32
sampler now stores full uint32_t minima. The status API omits only UINT32_MAX;
65535 and 65536 are valid measured values. ESP8266 keeps its existing sampler
and translates its legacy unknown marker at the live status boundary. The
100-byte RTC crash record and crash decoding are unchanged.

The ESP32 timer, snapshot and reset share a short portMUX critical section.
Heap queries execute outside it; a generation check discards a sample taken
across reset. The timer retains the 100 ms free-heap cadence, one-second
largest-block cadence and 20 quiet ticks. These remain sampled minima, not a
continuous allocator trace. No network, Flash or OTA behavior is changed.

Host tests cover full-width values, zero, cadence and reset generation.
Target compilation of this new checkpoint and physical concurrency/heap
measurements remain pending. The running standard matrix retains 4b7f43d.

The streamed status JSON test uses ArduinoJson 7.4.3 and a 17-byte piece
writer; 24 cases check exact numeric values and omission of unknown keys.
Host-only pgmspace stubs are restricted to this test compilation.
