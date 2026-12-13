# Shelly stack review

The retained dev13 ESP8266 ELF reports a 560 B direct frame in
MiniClient::serviceShelly(). fetchShelly() is inlined in that image.
WiFiClient, HTTPClient and two ArduinoJson documents are created on
the request path. The observed continuation watermark is 624 B;
this does not attribute the deepest path to Shelly. HTTP parsing,
network callbacks and display rendering can contribute to stack use.

The current observer has no new TLS skips and no new heap/block lows
after the initial 15-minute window. Do not introduce a new permanent
workspace or heap allocation merely to move bytes out of the stack.
Do not modify the installed application during the active soak.

Candidate work after the full-day review: isolate and measure network
and JSON parsing phases with identical toolchain and compiler flags,
inspect direct frames and nested call depth, and compare dynamic heap,
largest block and actual stack watermark. Preserve the four model URLs,
voltage range 0..400 V, the original timeout/backoff and alert priority.
Reject any change that only moves the cost into heap fragmentation or
reduces correctness. The current host tests lock the existing URL,
field selection, voltage and validation contracts before such changes.

No firmware candidate or runtime stack saving is claimed by this review.
