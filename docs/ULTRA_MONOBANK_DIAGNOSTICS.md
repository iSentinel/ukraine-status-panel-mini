# SmallTV Ultra — monobank rates on ESP8266

Investigation dated 2026-12-19 against main `b731b92`. This is a proposal for a diagnostic build. Production support remains disabled. No firmware was flashed for this investigation.

## What prevents an update

[PR #13](https://github.com/iSentinel/ukraine-status-panel-mini/pull/13) documented about 30.5 KB free on an Ultra during the original investigation. That historical measurement is approximate. Measure again on the current image with the user's normal features enabled.

- [MiniClient.cpp](../src/MiniClient.cpp) sets a local error in `setCurrency()`. When `monoTooLarge()` is true, `currencyDue()` returns false before any HTTP request.
- [MiniCurrency.h](../src/MiniCurrency.h) returns an empty currency mask for monobank on ESP8266. [webui.html](../src/webui.html) disables the source and its checkboxes. A diagnostic override must cover all three paths.
- `CurrencyScan` already parses one object at a time using a 200-byte buffer and a 16,384-byte response cap. It runs after TLS has received a record. Reducing the JSON buffer cannot make an oversized record fit.
- [MiniPollPolicy.h](../src/MiniPollPolicy.h) grows RX from 4,096 to 8,192 and then 16,384 bytes on a record-size error. These are shared defaults. Leave other sources alone.

## What the server returned

Host probes from the local network used TLS 1.2, certificate and hostname verification, and the [public bank endpoint](https://api.monobank.ua/docs/). No account token is required. These observations describe one network and client configuration. The device's BearSSL negotiation and future responses can differ.

| Request | HTTP | JSON bytes | Largest observed TLS application record payload on the wire |
|---|---|---:|---:|
| Identity encoding | 200 | 8,496 | 8,753 B |
| Immediate retry requesting gzip and 4,096-byte fragments | 429 | — | Rate-limit response only |
| Identity encoding, requested 4,096-byte fragments after a pause | 200 | 8,494 | 8,751 B |

The last response exceeded the requested fragment size. Wire lengths include TLS overhead and do not give the exact minimum BearSSL buffer size. The results make 8 KiB unreliable and do not establish gzip support. The 429 was a separate host test, unrelated to the firmware's local refusal.

To repeat the fragment test, send one request and inspect incoming application records in the OpenSSL trace. Space probes apart and respect rate limits.

```sh
printf 'GET /bank/currency HTTP/1.1\r\nHost: api.monobank.ua\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n' |
  timeout 15 openssl s_client -connect api.monobank.ua:443 \
    -servername api.monobank.ua -verify_hostname api.monobank.ua \
    -verify_return_error -tls1_2 -maxfraglen 4096 -msg -tlsextdebug -ign_eof
```

Only accept pairs against UAH (980). The observed USD (840) and EUR (978) entries contained buy and sell prices. PLN (985) supplied only `rateCross`. Label it as a cross rate. Never invent a spread or silently substitute another bank.

## Memory budget

[admitTls](../src/MiniClient.cpp), [TlsGate.h](../src/TlsGate.h), [TlsGate.cpp](../src/TlsGate.cpp) and [WifiReserve.h](../src/WifiReserve.h) give the following ESP8266 minima in bytes. Check both free heap and contiguous space at each stage.

| RX | Free before trust | Free after trust | Largest block required |
|---:|---:|---:|---:|
| 4,096 | 29,012 | 26,964 | 6,400 |
| 8,192 | 33,108 | 31,060 | 9,216 |
| 9,216 | 34,132 | 32,084 | 10,240 |
| 10,240 | 35,156 | 33,108 | 11,264 |
| 16,384 | 41,300 | 39,252 | 17,408 |

Before trust, add 4,096 B, the 15,700 B handshake estimate and 5,120 B Wi-Fi reserve to RX. After loading roots use 2,048 B instead of 4,096 B. The block threshold is the larger of 6,400 B and RX + 1,024 B. Recheck the actual low point during transfer. Passing admission alone does not prove safety.

## First experiment — direct HTTPS (MONO-DIAG)

1. Take a baseline on the same Ultra and configuration. Record the firmware SHA, build flags, enabled features, free heap and largest block before and after allocating the scanner, loading roots and releasing the HTTP client. Check the effect of [#140](https://github.com/iSentinel/ukraine-status-panel-mini/pull/140) separately. Earlier connection cleanup cannot guarantee extra idle heap.
2. Use an off-by-default diagnostic build flag for Ultra only. Keep saved settings compatible. Test a per-request RX of 9,216 B, then 10,240 B only if records still exceed the first size and both gates pass. Never grow automatically to 16 KiB on this path. Reset the profile on a source change. Keep ESP32 and normal ESP8266 builds unchanged.
3. Budget an estimated 4–6 KiB of additional headroom. Identify actual reclaimable transient allocations before changing lifetimes. Defer when memory is short. Keep hostname, certificate, clock, Wi-Fi reserve and deadline checks intact. Keep alert resources available.
4. Run after a successful alert check only with sufficient time before the next check. Keep one TLS operation at a time and avoid the gap between power summary and group. Retain hourly polling, 10-minute failure backoff and one hour on 403/429. Honor longer server delays. Preserve the last good rates on failure, mark them old after three hours and expire after 24 hours. Clear stale data on source changes.
5. Log RX, free heap and largest block at both gates, minimum heap, duration, TLS error, HTTP status, decoded bytes, parse result, alert lateness and skip counters. Distinguish admission refusal, oversized record, rate limit and invalid JSON. Never log credentials or full user settings.

## Alternatives if direct access cannot pass

- **Gzip** — first confirm a verified 200 with gzip. Measure the largest record, decoder workspace, flash cost and latency. Bound decompressed data by the existing JSON cap. Abandon this path if peak memory increases or the server ignores compression.
- **Optional local cache on Proxmox** — one upstream fetch for all cubes. Cache verified UAH pairs, preserve their timestamps and return a compact array of the same objects, targeting at most 512 B. Poll no faster than the bank's five-minute cache interval. Prefer hourly refresh. Verify the local HTTPS endpoint and measure its TLS records too. Reject expired or incomplete data and show the original source and age. No server dependency for other sources.
- **MQTT / Home Assistant** — where a broker already exists, publish the same validated subset with source time, expiry and pair IDs. Use authenticated transport and reject stale retained data. Qualify broker memory alongside alerts before enabling it on Ultra.

## Acceptance for a separate implementation PR

- [ ] Unit-test source selection, RX reset, gate refusal, cross-only PLN, duplicate or malformed pairs, oversized records, 429 backoff, expiration and source changes. Verify web controls and ESP32 behavior.
- [ ] Compare Flash and static RAM to the same baseline. Include runtime heap minima and largest blocks for each RX profile.
- [ ] Complete 20/20 scheduled successful updates during a 24-hour soak with the normal feature set. Count all attempts, deferrals and failures. Test forced failures separately.
- [ ] Verify all three pairs, correct labels, recovery after network loss and no stale rates beyond 24 hours.
- [ ] Require zero skipped alert checks, no alert deadline regression, no crashes or resets, at least 5,120 B free at the measured low point and no weather or power regression.
- [ ] Attach logs and a go/no-go decision. If the direct path fails, keep production disabled and qualify the local cache separately. Update the support matrix only after device acceptance.
