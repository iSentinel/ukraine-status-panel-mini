# USP Mini optimization plan

18 December 2026 · [Source 3e5be48](https://github.com/iSentinel/ukraine-status-panel-mini/tree/3e5be48) · [Firmware matrix](FIRMWARE_MATRIX.md)

Start with **alert freshness on Ultra** and **space for the next update on the 4 MiB ESP32 boards**.
A panel can start every check on time while its last usable answer gets older.
A green build can leave less than 2 KiB for the next change.

This is an implementation guide for [the roadmap](../ROADMAP.md) and
[issue #86](https://github.com/iSentinel/ukraine-status-panel-mini/issues/86). Keep the agreed hardware order and release decisions there.
Each experiment below can be reviewed and reverted separately. Refresh the measurements
on the target branch before using them to select features.

## Why alert freshness comes first

The [original Run 7](https://github.com/iSentinel/ukraine-status-panel-mini/pull/93#issuecomment-7843148049) on Ultra passed both sets of
55 HTTP checks with the limits enabled. In idle operation the same PR had 110/205 and
45/105 valid alert answers. The original `18f5fff` control had 156/156.
The [next four boots](https://github.com/iSentinel/ukraine-status-panel-mini/pull/93#issuecomment-7845696540) show that the problem
also occurred on the earlier 9868b85 baseline and with the receive hook disabled.

| Ultra with Shelly | Boot | End uptime | Good / started | Highest sampled age | Worst start delay | Median largest free block |
|---|---:|---:|---:|---:|---:|---:|
| `9868b85` | 1 | 1,204 s | 90/117 | 49 s | 145 ms | 28,856 B |
| `9868b85` | 2 | 1,209 s | 72/130 | 82 s | 145 ms | 28,888 B |
| `8f9fefd` with `USP_MINI_BODY_LIMIT=0` | 1 | 1,203 s | 43/108 | 197 s | 114 ms | 28,504 B |
| Same diagnostic | 2 | 1,204 s | 63/130 | 221 s | 117 ms | 26,008 B |

The final status records give cumulative counters and lateness. The age and block columns use
periodic status samples from each new boot through 1,200 s, excluding the preceding boot.
A sampled maximum is a lower bound. Counts include retries and cannot tell how many real
alarms were missed. The two branches have different bases. These runs establish a
freshness problem, but cannot assign a cause to the hook, heap fragmentation or a provider.

| Local test image | SHA-256 |
|---|---|
| `9868b85` | `ae065706719b688bc37f5bedafdf7f89619f8ec0760ac12f24cebdafc6ee55c4` |
| `8f9fefd` limits disabled | `cfdb31a9fd73f42a72aa05af5a5539d0fc85bbb613edcedfa7947ca362c7144d` |
| `8f9fefd` limits enabled | `67a24b789b13ae026fac852f8a0672c907ae3c601e3d47a44512dc545697412d` |

The [repeat of the same 18f5fff image](https://github.com/iSentinel/ukraine-status-panel-mini/pull/93#issuecomment-7846023358)
returned only 65/128 good checks. [Shelly reachability changed](https://github.com/iSentinel/ukraine-status-panel-mini/pull/93#issuecomment-7846627646)
between tests. A regression specific to #93 has not been established. The table above uses
end-of-run counters. A cutoff at the last periodic sample can give slightly different counts.

### First change — measure successful answers

- [ ] Extend [panel_stress.py](../tools/panel_stress.py) and [the timing guide](LOAD_TIMING.md).
  Keep the 22,000 ms lateness check. Also record the change in `miniAlertGoodChecks`
  against `miniAlertChecks` and the largest `miniAlertGoodAgeSec` across each burst.
  With alerts enabled and a healthy test source, use the 60 s freshness target in #86.
  After time sync allow a bounded first-answer window. Missing evidence cannot qualify.
  Split on reset, re-enable or change of region. Report source outages separately.
- [ ] Replay a synthetic sequence where starts advance on schedule and good answers stop for
  221 s. It must fail. Cover recovery, disabled alerts, a missing age before the first success,
  counter reset and a malformed answer. Preserve the meaning of existing log versions.
  Have the panel record the longest gap as a follow-up if polling can hide a short breach.

### Second change — verify the recovered RAM in [#115](https://github.com/iSentinel/ukraine-status-panel-mini/issues/115)

The [matched historical windows](https://github.com/iSentinel/ukraine-status-panel-mini/pull/113#issuecomment-7840397091) showed five skips
on `18f5fff` and five on `800bb38`. Typical free heap was 31,128 B on both, 1,336 B below
the shorter dev2 sample. Sampling there was much faster than in Run 7. Repeat at matching
uptime, settings and polling intervals before comparing rates.

[MiniClient.cpp](../src/MiniClient.cpp) checks memory before and after loading trust anchors.
At the observed 4,096 B receive size, [TlsGate.h](../src/TlsGate.h) and
[WifiReserve.h](../src/WifiReserve.h) require 29,012 B free before trust, 26,964 B after,
and a block of at least 6,400 B at both points. These thresholds change with the receive
size. The 23 KiB block seen in Run 7 is well above the 6,400 B requirement.

- [ ] Give Kyiv and regional checks a [TLS receipt](../src/MiniTlsAdmission.h), as already used
  by weather and power. Capture free bytes, largest block, requirements, RX size, phase and
  failure counts by client. Count both tests independently when both fail. Keep diagnostics
  bounded and measure their cost. The shared `tlsGate` record can be overwritten by another source.
[The #119 device test](https://github.com/iSentinel/ukraine-status-panel-mini/pull/119#issuecomment-7849991300) compared
`7d05a08` with `9868b85` under active Shelly polling and no MQTT. Across two boots per
image, good checks improved from 162/252 to 215/216. Moving constants into flash and
sharing tables reduced static RAM from 44,248 to 42,548 B. The worst gate sample still
fell 76 B short. With [#118](https://github.com/iSentinel/ukraine-status-panel-mini/pull/118) included, CI #533 reports
**42,588 B** on main. Keep the standalone test and the integrated build distinct.

- [ ] [#122](https://github.com/iSentinel/ukraine-status-panel-mini/issues/122) comes first. Run two 20-minute or longer boots on Ultra
  with MQTT connected and Shelly responding. Repeat with MQTT off as a control.
  Record source reachability, MQTT disconnects and recovery, gate skips, minimum free
  bytes after trust, largest block, good counts and age. Split runs at power changes.
  Check the 5 to 60 minute backoff separately over a long enough window. If memory
  still runs short, measure flash storage for error strings and JSON keys one file at a time.
- [ ] [#120](https://github.com/iSentinel/ukraine-status-panel-mini/issues/120) should report static RAM for each ESP8266 profile
  against its own base. Read the final firmware ELF or final application RAM line.
  The proposed 42,600 B limit would leave only 12 B on the Shelly profile. Review the
  warning band and budget with maintainers before enforcing it. Require explicit
  review of increases and compare with live gate measurements.
- [ ] [#121](https://github.com/iSentinel/ukraine-status-panel-mini/issues/121) should exercise both flash and constructed URLs.
  Record a valid parsed response per supported client, including both weather places,
  power summary and group, release and beta. Test monobank on a supported ESP32,
  mark it unavailable on Ultra and keep the Ultra coverage list accurate.
- [ ] Trace allocation and release around `setWeather2`, `setPower`, trust loading and portal
  connections. Compare startup, the first 180 s and the 900–960 s interval. Restore margin at
  the failing phase without reducing TLS, certificate or Wi-Fi safeguards. Recheck without
  diagnostic instrumentation.

### Third change — qualify [#93](https://github.com/iSentinel/ukraine-status-panel-mini/pull/93) with the protection enabled

In [webPortalBegin at 8f9fefd](https://github.com/iSentinel/ukraine-status-panel-mini/blob/8f9fefd/src/WebPortal.cpp)
the extra `Transfer-Encoding` header is collected outside the flag guard. The ESP8266
linker still wraps `sendGeneric`. The disabled build's ELF lacks `watchBody`.
The disabled image is for diagnosis only.

If the matched protected build still regresses, use the historical diagnostic split below.
The [diagnostic branch](https://github.com/iSentinel/ukraine-status-panel-mini/commit/4206096) now provides three more profiles.
The table describes their intended flags. Verify the final link map and binary hashes
before interpreting the next device runs.

| Build on the #93 code | Receive hook | Extra header | Wrapper |
|---|:---:|:---:|:---:|
| `diag93_a` | Off | Off | Off |
| `diag93_b` | Off | On | Off |
| Original `BODY_LIMIT=0` | Off | On | On |
| `diag93_c` | On | Off | On |
| Full #93 | On | On | On |

- [ ] Repeat the original disabled build in the same session. Compare A with B for the
  header, B with the original disabled build for the wrapper, and the latter with full
  #93 for the hook. Compare C with full #93 for the header under active limits.
  Keep main as a separate control. Use the same toolchain, alternate order and collect
  two fresh boots per case with equal 20-minute idle windows. Repeat the baseline if
  conditions drift. Keep all diagnostic builds isolated from normal service.
- [ ] Repeat authenticated boundary and recovery tests on the exact protected candidate.
  Check refusal before allocation on both ESP8266 and ESP32, config/import recovery and
  streaming OTA authentication. Keep [#79](https://github.com/iSentinel/ukraine-status-panel-mini/issues/79) and
  [#95](https://github.com/iSentinel/ukraine-status-panel-mini/issues/95) distinct. Plain-body checks alone leave multipart, raw framing,
  headers and slow input to qualify. Compare protected `cfcd80d` with
  `3e5be48` under matched Shelly and MQTT conditions before attributing a difference to #93.

## Space for updates

[CI #533](https://github.com/iSentinel/ukraine-status-panel-mini/actions/runs/50371177075) passed 19 jobs. The table uses the 12 regular
panel images. The other builds are the loader and two touch experiments. Four jobs cover
host tests, web tests, build enumeration and the SDC2 installer.

All values are bytes. Add `usp_mini_` to the environment name. The
[image check](../tools/check_image_size.py) uses the actual BIN length. It fails below
8,192 B free and warns below 32,768 B. The last column is PlatformIO's linked RAM figure.
Measure available heap and stack on a running device separately.

| Environment and build log | BIN | Slot | Free | Above 8,192 | Static RAM |
|---|---:|---:|---:|---:|---:|
| [`release_noshelly`](https://github.com/iSentinel/ukraine-status-panel-mini/actions/runs/50371177075/job/155398561970) | 922,592 | 1,044,464 | 121,872 | 113,680 | 42,220 |
| [`release`](https://github.com/iSentinel/ukraine-status-panel-mini/actions/runs/50371177075/job/155398561950) | 932,336 | 1,044,464 | 112,128 | 103,936 | 42,588 |
| [`release_nopower`](https://github.com/iSentinel/ukraine-status-panel-mini/actions/runs/50371177075/job/155398562072) | 907,680 | 1,044,464 | 136,784 | 128,592 | 41,476 |
| [`sdc2_noshelly`](https://github.com/iSentinel/ukraine-status-panel-mini/actions/runs/50371177075/job/155398562209) | 1,562,848 | 1,572,864 | 10,016 | 1,824 | 40,246 |
| [`sdc2_nopower`](https://github.com/iSentinel/ukraine-status-panel-mini/actions/runs/50371177075/job/155398562098) | 1,563,184 | 1,572,864 | 9,680 | 1,488 | 40,542 |
| [`c2_noshelly`](https://github.com/iSentinel/ukraine-status-panel-mini/actions/runs/50371177075/job/155398562222) | 1,562,784 | 1,572,864 | 10,080 | 1,888 | 40,246 |
| [`c2_nopower`](https://github.com/iSentinel/ukraine-status-panel-mini/actions/runs/50371177075/job/155398562029) | 1,563,120 | 1,572,864 | 9,744 | 1,552 | 40,542 |
| [`nmtv_noshelly`](https://github.com/iSentinel/ukraine-status-panel-mini/actions/runs/50371177075/job/155398562157) | 1,559,936 | 1,572,864 | 12,928 | 4,736 | 54,267 |
| [`nmtv_nopower`](https://github.com/iSentinel/ukraine-status-panel-mini/actions/runs/50371177075/job/155398562100) | 1,558,224 | 1,572,864 | 14,640 | 6,448 | 54,419 |
| [`pro_noshelly`](https://github.com/iSentinel/ukraine-status-panel-mini/actions/runs/50371177075/job/155398562031) | 1,581,120 | 2,228,224 | 647,104 | 638,912 | 54,827 |
| [`pro`](https://github.com/iSentinel/ukraine-status-panel-mini/actions/runs/50371177075/job/155398562115) | 1,590,816 | 2,228,224 | 637,408 | 629,216 | 54,939 |
| [`pro_nopower`](https://github.com/iSentinel/ukraine-status-panel-mini/actions/runs/50371177075/job/155398562143) | 1,565,392 | 2,228,224 | 662,832 | 654,640 | 54,555 |

All six 1.5 MiB profiles are in the warning range. On SDC2, NoPower **adds 336 B** to
the image compared with standard. Its feature set also changes MQTT and F1.
Its 1,488 B margin is the smallest. Measure a linked integration build for #77, #93 and
#114 before enabling incoming widgets. Adding deltas from separate branches cannot prove fit.

On the [#114 stack](https://github.com/iSentinel/ukraine-status-panel-mini/pull/114#issuecomment-7851809537) at
`5b6492a`, SDC2 NoPower has 9,184 B free, only **992 B** above the floor even
with incoming MQTT disabled there. Compare shared code and page sections first.
A preliminary HTML-only experiment on `9868b85` removed the hidden power and
SvitloBot sections from NoPower and saved 2,295–2,341 B compressed. Guard all
related scripts and tests before measuring an actual BIN. No savings are assumed here.

### Next small changes under the existing roadmap

Use identical hardware, scenarios and settings for each before/after comparison.
For a measured display or portal bottleneck, target a 20% reduction in p95 time as
proposed in #86. Reject a speedup that reduces alert freshness, breaks screen output
or consumes the measured memory reserve.

| Area | Change to try | How to accept it |
|---|---|---|
| Size report and flash | Extend [the comparison tool](../tools/compare_build_size.py) with BIN, compressed page, section and top symbol deltas per profile. First inspect unused translations, icons and fonts in reduced builds. | Clean and incremental builds agree on features. [Embedded page checks](../tools/page_builds.py), browser tests in all three languages and screen references pass. Aim first for 16 KiB free on constrained profiles, then 32 KiB. Keep every approved feature and the 8 KiB floor. |
| Slow clients and optional sources | [Status](../src/WebPortal.cpp) already streams 128 B pieces. Measure total response time across the 1,500 ms stall timer. Bound total work. Track wait time by source in `serviceLowPriority` before changing its fixed order. | Replay a slow reader, two tabs, a stalled broker and slow weather with alerts due. Measure p95, maximum latency and data age per source. Keep the 6 s weather window and due-alert priority. A running request can still overrun. |
| Display | [MiniMode::needsRepaint](../src/MiniMode.cpp) compares a shared weather revision. Compare only values visible on the active layout, including freshness and the second place in combined mode. Reuse the clock weather approach. | An unrelated second-city update causes no full redraw on a primary-only page. Verify stale transitions, overlay, date and rotation with reference images. Measure SPI time and loop p95. Avoid a 115,200 B full framebuffer on Ultra. |
| Settings and release identity | [#91](https://github.com/iSentinel/ukraine-status-panel-mini/issues/91) needs real [Settings.cpp](../src/Settings.cpp) save/load tests. [#105](https://github.com/iSentinel/ukraine-status-panel-mini/issues/105) needs a release check for version overrides. | Test legacy 11/12-slot orders and the current [13 slots](../src/MiniRotation.h) with sports on/off, preserving bit 4096 and diagnostics. Reject conflicting version flags from the environment and inherited build options. Verify cached images under `--skip-build` against the intended version. |
| Recovery | Keep the [Wi-Fi journal](https://github.com/iSentinel/ukraine-status-panel-mini/pull/66) separate. A [later reboot](https://github.com/iSentinel/ukraine-status-panel-mini/pull/113#issuecomment-7840397091) took 14.2 minutes to reconnect after [#42](https://github.com/iSentinel/ukraine-status-panel-mini/issues/42) closed. | Capture association, reason and reset history before power cycling. Test clean restart and OTA recovery on the intended build. Establish the cause before linking incidents. |

## Keep the matrix current

Done: [tools/firmware_matrix.py](../tools/firmware_matrix.py) makes the
list and build tables of the [matrix](FIRMWARE_MATRIX.md) from the update
lists, `src/config.h`, `IMAGES`, `board_images()` and
`page_builds.effective_defines()` with header defaults, and CI fails when
they are out of date (part of steps 1, 2 and 4). Still open:

1. Generate one record per board and profile from `IMAGES` and `board_images()` in
   [the builder](../tools/build_release_set.py). Apply [versioned release rules](../tools/check_release_dir.py)
   separately for historical files, aliases, retired builds and held channels. Keep model aliases
   and physical test evidence separate from the board ID.
2. Reuse `page_builds.effective_defines()`. Verify the effective macros after header defaults,
   target selection and dependencies, including `USP_MINI_POWER` for SvitloBot and `USP_MINI_SHELLY` for meter mode.
   Compare firmware, actual embedded web page and update names in
   [C++](../src/MiniUpdateCheck.h) and [JavaScript](../src/webui.html). Flag unknown combinations.
3. Render the [matrix](FIRMWARE_MATRIX.md) and localized README rows from the same records.
   Keep capability, default setting, setup requirement, channel and hardware evidence separate.
   Attach commit, variant, file SHA-256 and sizes to CI artifacts. Keep the 2,048 B OTA lists small.
4. Fail CI for stale rows, missing or duplicate files, a retired profile offered as current,
   a loader or touch image offered as OTA, or a hidden feature exposed by the page.
   Test a historical 15-image set, the six dev2 files and the current 12-image set.
   Include negative fixtures for SDC2 versus C2, NoPower with SvitloBot and NM-TV with fuel.

## Stable candidate evidence

Follow [#83](https://github.com/iSentinel/ukraine-status-panel-mini/issues/83) on the exact Ultra release image. Record the BIN hash, source,
profile and tool version. Run a 24-hour normal soak and a separate controlled slow-network
test. Track heap, largest block, stack, resets, alert age and lateness. The proposed Ultra
stack target is at least 900 B. Investigate any lower result and stop on 512 B or less,
a crash or an unexpected restart. Preserve pre-reboot import evidence. Record the
Ultra and SDC2 results under the [release policy](BUILD.md), including any permitted
SDC2 exception. Publication remains an owner decision.
