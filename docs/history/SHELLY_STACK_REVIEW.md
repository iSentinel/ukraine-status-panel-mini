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

## Bounded body prototype

The existing Shelly path rejects Content-Length above 2048 B, but an
unknown length is not rejected by that check. ArduinoJson reads directly
from the HTTP stream, so a strict byte budget and complete-body check
are not demonstrated for all response framing. A host-only prototype
under tests/prototypes uses a known positive Content-Length up to 2048,
a wrap-safe deadline and explicit completion with whitespace-only tail.
It does not allocate a complete response buffer. Tests use the real
ArduinoJson 7.4.3 filter and cover truncation, invalid values, excessive
length, deadline, timer wrap and trailing garbage.

One direct Proxmox request to the configured meter returned HTTP 200
with Content-Length 421, no Transfer-Encoding and 52.8 ms elapsed.
This is not proof that all supported Shelly models use this framing.
Before integration, verify actual framing across models and implement
a nonblocking client adapter with a bounded wait; the prototype itself
cannot interrupt a blocking source.next(). Measure target stack and
heap costs separately. Do not deploy or alter the frozen soak.

## Cooperative body wait prototype

The host-only polling adapter distinguishes temporarily empty input
from EOF and always checks available bytes before connection state.
The bounded reader yields on temporary emptiness, applies one
wrap-safe body deadline across the entire parse and whitespace tail,
and does not call read() on an empty input. Host simulations cover
fragmented slow data, a stalled socket, truncation, a hanging tail,
timer wrap and delayed data exceeding the total budget. This is a
body-phase model, not a guarantee that HTTPClient connection/header
processing obeys an end-to-end deadline. Unknown-length and chunked
responses remain unsupported by this candidate. Actual ESP8266
adapter timing, heap/stack and other model compatibility are open.

## dev14 close-delimited experiment

The ESP8266 candidate accepts positive declared lengths up to 2048 B
or the core's unknown length (-1), with a clean socket close required
for the latter. It consumes at most 2048 B; even at the limit it must
observe EOF before the deadline. A stalled connection, trailing junk,
truncated JSON and oversized bodies fail. The HTTP client subclass
rejects transfer encoding classified as chunked by Arduino Core 3.1.2.
The implementation does not validate raw HTTP headers independently
of that core and does not bound connection/header phases end-to-end.
The 22 compact-reader cases and 64 host suites passed. The direct
serviceShelly frame stays at 560 B; static RAM 41660 B; BIN 863776 B.
These are offline results only; additional Shelly models and physical
heap/stack behavior remain unqualified. No OTA during dev13 soak.
