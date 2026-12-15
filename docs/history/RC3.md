# USP Mini 0.6.0-rc3 · Ticker performance and qualification

## Scope

The firmware reads the Kraken response in blocks of at most 128 bytes. It uses
one fixed-size parser object and publishes BTC, ETH and SOL together after a
complete, valid response within the deadline. Content-Length and chunked bodies
have the same 2048-byte limit. An incomplete reply, duplicate price field,
API error or invalid decimal leaves the old snapshot intact. The previous
15-minute stale and 60-minute expiry limits still apply.

On ESP8266 a separate Kraken session can be offered on the next request.
Failures and disabling the page invalidate it. Resumption depends on the
server and must be measured. ESP32 still uses its normal mbedTLS connection.
The firmware retains the existing trust roots, hostname checks, network
priority and timeouts. No helper server or new endpoint is required.

## Measured results

One public TLS 1.2 response was captured for replay. The seven host runs
alternated the order of both implementations, with 5000 iterations per path
in each trial. Both produced identical prices in integer cents.

| Metric | RC2 | RC3 |
| --- | ---: | ---: |
| Body bytes | 849 | 849 |
| Reader calls with all bytes available | 849 | 7 |
| Peak requested parser and body heap bytes on x86-64 | 6007 | 312 |
| Allocation and resize requests on x86-64 | 87 | 1 |
| Median host CPU benchmark, microseconds per reply | 27.418 | 14.225 |
| Ultra with Shelly, static RAM bytes | 41124 | 41228 |

The benchmark measures elapsed time for in-memory reads and parsing on the
build server. Timings use the default allocator. A separate counting pass
measures requested bytes excluding allocator overhead. No DNS, TLS, Wi-Fi
or display time is included. Reads increase on fragmented transport. The
host numbers do not predict device latency or total peak heap. RC2 released
TLS before constructing its JSON document. RC3 holds its small parser during TLS.

Cross-compiled object sizes for xtensa-lx106, riscv32-esp and xtensa-esp32
were each 284 bytes including a 140-byte reader. The firmware enforces a
384-byte upper bound at compile time. This excludes stack, allocator metadata
and TLS. On Ultra the extra 104 static bytes persist while the screen is off.

### Reproduce the host benchmark

Use ArduinoJson 7.4.3 and supply a complete Kraken result for XBTUSD, ETHUSD
and SOLUSD. Do not include HTTP headers in the fixture.

    g++ -std=c++17 -O2 -DARDUINOJSON_USE_DOUBLE=0 -Isrc -I/path/to/ArduinoJson/src tests/bench_ticker.cpp -o bench_ticker
    ./bench_ticker fixture.json

Absolute timings vary with the payload, host and toolchain. Use the same
fixture for both implementations. The production parser is also exercised
by tests/test_ticker_stream.cpp with truncation, deadlines and short reads.

## Hardware still required

Confirm the PCB, flash map and recovery path first. The firmware guard and
rollback limits in RC2.md apply unchanged. Ultra and SDC2 have guarded Web OTA.
C2 CH340C, Pro and NM-TV-154 remain serial-only. Direct installation from 0.5.4
uses the old uploader until a guarded build boots. Factory images and the loader
are never panel application files.

Enable the crypto screen for the optional 24-hour observer, then use a fresh log
on a trusted LAN. Never run during OTA. The included observer targets RC3 only.
Its --review mode reads the log offline.

    python3 tools/soak_rc.py --host PANEL_IP --variant sdc2-noshelly --output rc3.jsonl
    python3 tools/soak_rc.py --review rc3.jsonl --variant sdc2-noshelly

Compare ticker_ms and handshake_ms p50/p95 over distinct successful refreshes.
A shorter handshake is not proof of TLS session resumption. Check body_bytes,
uptime, min_heap, min_block and min_stack. Compare against the same board and
feature profile under the same network conditions. A sampled run cannot establish
the minimum instantaneous heap during a handshake. Manually check screen rotation,
Wi-Fi recovery, stale prices and settings migration on each board.
