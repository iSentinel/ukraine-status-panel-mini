# Power TLS admission diagnostics (RC7)

RC4 returned "trust or TLS heap" for schedule requests without a TLS
handshake. That message combines an empty trust-anchor list and a failed
post-trust resource check. The global TLS statistics can be overwritten
by a different request before the status endpoint is read.

RC7 stores a power-specific receipt of at most 32 bytes and streams it
through /api/status as miniPowerTlsAdmission. Stages are not-attempted,
pre-trust, trust-empty, post-trust, admitted. The pre/post free heap,
largest block, minimum required free heap and minimum block refer to the
same attempt. The ESP8266 root count is zero if not reached or unavailable;
ESP32 parses trust anchors during the TLS connection, so post fields
remain zero. Admitted means the resource gates passed, not that TLS,
certificate validation, HTTP or the schedule parser succeeded.

For rx=4096 on ESP8266 the existing pre-trust threshold is 29012 bytes;
post-trust is 26964 bytes; the largest-block threshold is 6400 bytes.
The Wi-Fi reserve remains 5120 bytes. No thresholds, trust anchors,
certificate checks, polling cadence or retry logic were relaxed.
Host fixtures exercise full-width readings and streamed JSON; hardware
measurements and target builds are still required.

RC4 live observations include repeated schedule failures, other successful
HTTPS requests and a planned hostname restart. Its continuous soak is
incomplete. Do not infer the exact failure cause from aggregate heap lows.
