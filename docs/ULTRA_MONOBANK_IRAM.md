# Ultra monobank IRAM experiment

This opt-in image tests a direct HTTPS request to monobank on the ESP8266.
Standard builds keep their previous source restrictions. No service, token
or change to the settings file format is required.

## Build on a clean checkout

```sh
PLATFORMIO_BUILD_FLAGS="-DUSP_MINI_MONO_IRAM=1 -DPIO_FRAMEWORK_ARDUINO_MMU_CACHE16_IRAM48_SECHEAP_SHARED -DUMM_STATS_FULL -DUMM_INFO" \
  pio run -e usp_mini_release
```

Keep this image separate from normal release artifacts. It uses the same
environment name. Build again without the flags for the normal version.
Before reverting, select PrivatBank or NBU so the saved source remains
available in the standard firmware.

## Why a second heap

The ESP8266 Arduino core 3.1.2 prefers IRAM for BearSSL I/O buffers in
`WiFiClientSecureCtx::_alloc_iobuf` when the secondary heap is enabled.
This profile trades 16 KiB of instruction cache for IRAM. It affects
the whole image, including alert TLS operations. The impact on timing
must be measured on the device.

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
handshake, not while the answer is read. This is an experimental
allocation model. Keep the feature off in releases until placement and
low-water marks have been verified under load.

`UMM_STATS_FULL` (about 132 B of IRAM) makes the core keep the lowest
free heap. The panel resets it before each rates request and reports the
low point of that request as `miniCurrencyDramMin`. Setting any heap
statistics flag turns off the core's default `UMM_INFO`, which
`ESP.getMaxFreeBlockSize()` needs, so `-DUMM_INFO` is given as well.

## Qualification

1. Compare to a normal Ultra on the same network and settings. Confirm
   `monoIram: true` in `/api/config`, then select monobank (IRAM beta) and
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
