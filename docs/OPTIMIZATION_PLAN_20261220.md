# Ultra optimization and qualification plan · 2026-12-20

This is the execution order for [#86](https://github.com/iSentinel/ukraine-status-panel-mini/issues/86) and [#83](https://github.com/iSentinel/ukraine-status-panel-mini/issues/83). Preserve every supported screen, provider, language, board profile and certificate check. Use separate branches so each change can be measured or dropped independently.

## Reference builds

Compare against main at `17251d2c4b5ca0dd7c393bb46f21146d19e0d96cf2728f2069c8a5192cf2456d`. Record exact commit, environment, dependency versions, build flags and BIN SHA-256 for each run. Rebuild both sides together when main moves.

| Ultra release profile | BIN bytes | Free bytes in 1,044,464-byte slot |
| --- | ---: | ---: |
| Main | 953,280 | 91,184 |
| Combined QA build #177 | 926,624 | 117,840 |

The combined build saved 26,656 bytes in the comparison and passed 70 display comparisons. Its static RAM was 40,784 bytes. Keep #170 and #177 as integration references. Review the component changes individually. Do not count the combined saving again when merging a component. #178 reduces the reset frame from 1,616 to 48 bytes in the local comparison and costs 368 BIN bytes. Measure steady-state stack separately.

## Work order

| Order | Change | Evidence for keeping the change |
| --- | --- | --- |
| P0 | #179 bounds each refused-body read by the bytes left. | Uneven reads stop at 16,384 bytes. Check 413 and close, the 500 ms total and 50 ms idle limits and the next valid request. |
| P0 | #180 streams the scan document after releasing the driver results. | Compare body bytes, peak heap, largest block and stack. Keep the first 25 results in driver order. Require a measurable memory benefit under load and no alert or stack regression. |
| P0 | Profile the deepest live paths with #175 and runtime low-water marks. | Inspect serviceShelly, status and rendering first. Check caller and callee lifetimes before splitting frames. Reject changes that move pressure into heap or permanent RAM without a net gain. |
| P1 | Scope Transfer-Encoding and Content-Encoding strings separately in MiniClient. | Retain Age, length, chunked and unsupported-encoding decisions. Test both cores. Drop if no measurable improvement. A 192-byte URL buffer would narrow the weather URL contract. |
| P1 | Test weather timeouts behind a default-off switch. | Simulate slow connect, stalled body, disconnect and timer rollover. Compare alert lateness and the age of both cities. A 6 s start window cannot guarantee a deadline when HTTP gets a fresh budget after connect. |
| P2 | Rank flash changes from ELF symbols and actual per-profile BIN deltas. | Check lossless glyph packing, web compression and duplicate literals against screen references, RU/UA labels, browser tests and OTA headroom. Exclude feature removal. |
| P2 | Improve stale-data feedback. | Show time since last successful update separately from connectivity. Verify offline recovery and no extra redraw of unchanged fields. |

## Qualification sequence

1. Run host, web and board CI for each change. Test the portal with HTTP/1.0 and 1.1, zero, one, 25 and more than 25 networks, hidden and escaped SSIDs, Unicode, a short write, a stalled reader and allocation failure. Verify that a failed document returns 503 before sending 200 and that the next request works.
2. Compare clean baseline, drain-only, scan-only and combined builds under identical settings after a fresh boot. Repeat without clients, with status every 15 seconds and with several tabs. Capture cold and warm request p50, p95 and maximum, missed alert polls, successful updates, lowHeap, lowBlk, contstk, resets and provider error codes. Use a controlled test network for faults.
3. If [#115](https://github.com/iSentinel/ukraine-status-panel-mini/issues/115) recurs, record free heap and largest block before and after loading trust anchors, required thresholds and active provider. The error string alone cannot distinguish those limits. The previous static RAM reduction was followed by 220/220 successful checks over 40 minutes. Preserve TLS admission limits. Avoid forced idle disconnects and session resets without evidence.
4. Run the exact selected Ultra BIN for 24 hours with responsive Shelly and MQTT, SvitloBot, alerts, two cities, rates and power schedules. Require minimum free continuation stack of 900 bytes, no unexpected reset, no malformed response, no lost feature, no TLS admission failure or alert regression and no sustained weather starvation. Record successful alert checks and maximum gaps independently of status requests. Repeat qualification after a binary change.
5. Block promotion on a failed gate. Revert the isolated change, retain the last known good image and rerun the affected checks. Track ESP32 hardware acceptance separately under #136.
