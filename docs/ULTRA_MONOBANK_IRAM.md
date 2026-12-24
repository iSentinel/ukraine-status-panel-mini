# monobank on the Ultra (ESP8266): a second heap in IRAM

The ESP8266 panel builds ask monobank with a direct HTTPS request. No
service, token or change to the settings file format is required.

## Builds

The three panel builds (`usp_mini_release`, `usp_mini_release_noshelly`,
`usp_mini_release_nopower`) and the test build `usp_mini_ultra_soak` take
the four flags from the section `[usp_mini_mono_iram_flags]` of
[platformio.ini](../platformio.ini). The loader does not: it asks no
bank. The flags only work together (tests/test_build_flags.py).

```sh
pio run -e usp_mini_release
```

A build without the flags never asks monobank: the settings page greys
the choice out, and a saved monobank choice shows "monobank needs more
memory than the ESP8266 has". So before going back to a version without
monobank (0.6.1 or older), select PrivatBank or NBU.

Status: the feature is in the builds of the source by the owner's
decision of 2026-12-23. The day-long run and the low-memory, lost-network
and HTTP 429 checks of [issue 146](https://github.com/isentinel/ukraine-status-panel-mini/issues/146)
are done on the release candidate, before a release is published.

## Why a second heap

The ESP8266 Arduino core 3.1.2 prefers IRAM for BearSSL I/O buffers in
`WiFiClientSecureCtx::_alloc_iobuf` when the secondary heap is enabled.
This profile trades 16 KiB of instruction cache for IRAM. It affects
the whole image, including alert TLS operations. Measured on an Ultra on
2026-12-19 (one hour per image, issue 146): the worst lateness of an
alert check was 350 ms with the flags against 113 ms without, with no
skipped alert checks and no restarts on either image.

The first monobank request uses 9,216 B RX. A TLS record-size error
selects 10,240 B for the next scheduled attempt. The other sources start
at 4,096 B. No immediate retry. The existing low-priority scheduler,
certificate checks, streaming parser, age rules and backoff still apply.

For monobank only, admission budgets the normal 4,096 B in DRAM and
checks the full I/O allocation separately in IRAM. The DRAM thresholds
remain 29,012 B before trust and 26,964 B after trust, including 5,120 B
of Wi-Fi reserve. The required contiguous IRAM block is RX + 325 + 512
+ 85 + 1,024 B (11,162 or 12,186 B). The checks run before and after
loading trust anchors and again immediately before connect.

The core can fall back to DRAM if IRAM allocation fails. A size check
does not reserve memory. So after the handshake the panel compares the
drop in free IRAM with RX. A smaller drop means the receive buffer went
to DRAM: the connection is closed at once and the error reads
"monobank RX not in IRAM". The buffer is then held in DRAM only for the
handshake, not while the answer is read.

`UMM_STATS_FULL` (about 132 B of IRAM) makes the core keep the lowest
free heap. The panel resets it before each rates request and reports the
low point of that request as `miniCurrencyDramMin`. Setting any heap
statistics flag turns off the core's default `UMM_INFO`, which
`ESP.getMaxFreeBlockSize()` needs, so `-DUMM_INFO` is given as well.

## Qualification

1. Compare to an Ultra build without the flags on the same network and
   settings. Confirm `monoIram: true` in `/api/config`, then select monobank and
   USD, EUR and PLN. Expect buy/sell for USD and EUR and a PLN cross rate.
2. Capture `/api/status` after each scheduled attempt. Check
   `miniCurrencyRx`, `miniMonoIramBlock` (last check), `miniMonoIramUsed`
   (net decrease in free IRAM across connect), `miniCurrencyDramMin`
   (lowest free DRAM during the request), `miniCurrencyHttp`,
   `miniCurrencyBytes`, `miniCurrencyError` and `miniCurrencyAgeSec`.
   The delta includes overhead and is only an indicator of placement.
   Investigate a successful connection with a delta smaller than RX.
3. Switch bank and switch back. Check that old quotes disappear, RX
   restarts at the initial size, and failure leaves prior same-bank quotes
   intact until expiry. Check low memory, network loss and HTTP 429.
4. Require 20 successful scheduled updates over 24 hours with at least
   5,120 B DRAM left at the low point. Compare alert timings and TLS
   skips to baseline with weather, power and the settings page active.
   Stop on resets, skipped alerts, reduced Wi-Fi reserve or regressions.
