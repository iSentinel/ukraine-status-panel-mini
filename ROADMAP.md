# USP Mini — universal release roadmap

Status checkpoint: 2026-12-13. Public base: 0.5.4, main 27c2d6f.
The objective is a release-quality standard firmware set for five board
families, not merely successful compilation. Development artifacts are not
production updates. No device installation is authorized by this document.

| Stage | Scope | Status at checkpoint |
| --- | --- | --- |
| 1–5 | Board inventory, target profiles, C2, Pro, NM-TV | Offline build PASS |
| 6 | Board-bound OTA preflight, staging and exact partition admission | Host PASS; target and hardware pending |
| 7 | Opt-in capacitive touch | Compile PASS; physical QA pending |
| 8 | Fifteen standard applications from one source | 15/15 offline PASS |
| 9 | Full-width heap diagnostics and experimental image identity | 5/5 target PASS |
| 10 | Rebuild all standard applications with exact partition admission | 15/15 offline PASS on c619ce5 |
| 11 | Release-candidate packaging, manifest and installer contract | RC10 offline PASS, final distribution and recovery pending |
| 12 | Physical qualification, recovery, resource and soak evidence | ESP8266 Shelly dev13 under observation. dev11 interrupted with weather failures |
| 13 | Review release and publish a coherent final-source set | Pending |

## RC4 integration branch, 2026-12-13

Stage 10 completed on c619ce5. Its artifacts are separate from RC4.
Stage 11 combines 65009a9 with 9ded63f. See [integration notes](docs/RC4.md).
Firmware bce6ab5 and qualification tools e67259a passed 40 host tests.
All 15 standard apps, 12 factory images and the separate Ultra loader passed
offline qualification. The proposed distribution includes 15 applications
and four no-Shelly factories. The recovery path remains unverified.
The candidate digest catalog is separate from the stable manifest.

| Board | RAM with Shelly (bytes) | Minimum app margin (bytes) |
| --- | ---: | ---: |
| esp8266 | 41232 | 198640 |
| sdc2 | 39150 | 73200 |
| c2 | 38982 | 80560 |
| pro | 53011 | 720928 |
| nmtv | 53011 | 65552 |

RC4 qualification ZIP SHA-256 is bf47f197f0842044aef77f73359f28c4ce64070bcf6cc2caff1d03b0f0d4a84b.

Check NM-TV with Shelly first for future flash regressions. Review SDK
warnings separately. Next, validate hardware identity, backup, physical
recovery and actual flash layout. Measure TLS p50/p95 and live heap and
stack with both rates pages enabled, then run 24 hours per profile.
No physical test, activation or publication is implied by the offline audit.

# Checkpoints and evidence

- Stage 8 source:
  4b7f43d86ff7b4ff3d94fd4540944057e51d0587244c5e7f7198f805a57bff7c.
  All fifteen standard apps independently audited. ESP8266 has structure
  and CRC evidence only; the four ESP32 profiles have board identity.
- Stage 9 source:
  e74499cb41a97a22bb2b5ef9bd4aa762617a430c79725e5f026a69aea61e0a47.
  ESP8266 Main, SDC2 Main, C2 Main, Pro Touch and NM-TV Touch verified.
  Experimental Touch IDs are rejected by the standard image verifier.
- Stage 10 pinned source:
  c619ce5317985dfdce26e3d9c564fe04e8c7e597c5ef8efda652b94377f995c3.
  Exact partition admission, common staging policy, upstream documentation.
  Host regression: 31/31; layout cases: 172; staging cases: 1037.
  The server runner used an exclusive SDK lock. Source and environment receipts are mandatory.
- Server workspace: universal-20261212. Keep matrix artifacts and audit
  reports by full source ID. Stage 10 must not overwrite Stage 8 or 9.

## Stage 10 exit gate

Require 15 successful standard builds, exact source and environment receipts,
SHA-256 for every archived file, independent application and ELF checks,
factory layout/boot metadata verification for ESP32, and a complete
development catalog. Review memory and flash budgets. Treat build success
as offline qualification only. Keep Touch outside the standard matrix.
Do not mix images from different source checkpoints.

## Stage 11 packaging gates

The offline asset plan prototype now selects 15 standard apps and four Main
ESP32 factory images from one audited matrix. See docs/UNIVERSAL_ASSET_PLAN.md.
The RC4 plan was regenerated from its own audited source. Physical loader
recovery remains pending. Define an exact board/variant registry and distinct app/factory roles.
Keep existing production update URLs and compatibility alias unchanged
until the new client and distribution contract are qualified. Verify compact
per-board metadata with the actual final source artifacts. Audit loader
size, recovery path and the release workflow; reject extra, missing, mixed
source, incompatible and experimental files. No automatic publication.

## Stage 12 hardware gates

Confirm actual PCB, flash and boot security configuration; verified stock
backup and recovery path first. Test display, network, NTP, settings,
weather, alert state transitions, power schedule and Shelly where enabled.
Measure TLS latency, heap and stack margins and complete at least 24 hours
of soak. Use official alert channels independently. Verify safe update
admission and recovery with a lab fixture before activation is enabled.
Follow docs/HARDWARE_QUALIFICATION.md and docs/TOUCH_QUALIFICATION.md.
No eFuse changes. No new-board Web OTA activation until qualified.

## Stage 13 release gates

Review trusted distribution metadata and authenticity, final source
identity, actual feature support, hardware evidence, installer guidance,
rollback/recovery and release assets. Confirm GitHub write access and
review before changing production releases. The current public 0.5.4
manifest is not a universal release.

## Workspace discipline

Keep development and production separate. Use the existing exclusive build
lock and 10 GiB admission / 6 GiB running disk reserve. Preserve evidence
before deleting generated duplicates. Do not touch unrelated projects or
virtual disks. Continue with the first unmet gate, not a repeated completed
build. Update this roadmap when evidence changes.

## Stage 12 ESP8266 baseline, 2026-12-13

A network-only observation of the existing 0.5.4 full Ultra profile reported
4 MiB configured and physical flash, 2,301,952 usable OTA bytes, 32,248 bytes
free and 28,560 bytes in the largest block. The firmware minima were 5,448
and 3,944 bytes respectively. The observed minimum heap was 328 bytes above
the 5,120-byte Wi-Fi reserve. Compare this against fresh RC4 readings before
and after enabling the crypto page. Do not attribute these values to RC4.
The saved bank screen and rotation are compatible with RC4. Crypto remains
opt-in. USB serial ports on the build host are unrelated to these devices.

The revised observer now reports sampled firmware lows and rejects sparse
refresh evidence. All 40 host suites passed. Hardware recovery and 24-hour
qualification remain open.

## Stage 12 ESP8266 RC4 live check, 2026-12-13

Full ESP8266 profile only. OTA from 0.5.4 reached HTTP 200 on the second
authorized transfer. The first connection dropped after seven seconds.
The successful POST took 15.43 s. The device reported 0.6.0-rc4 and
@USP1:app:esp8266:4m1m:S! after restarting. The persisted configuration
compared equal before enabling the additional screen. Only the rotation
mask (59 to 123) and the new coin selection (7) differ after enabling it.

- Live gzip UI matched the 55,050 bytes embedded in the candidate.
- The status endpoint reported all six rotation pages at five-second intervals.
  The physical display appearance has not been inspected.
- First Kraken response was HTTP 200 with 845 body bytes. The firmware
  recorded 855 ms for the handshake and 1,006 ms for the request.
- Power, weather, currency and alert requests returned HTTP 200. This is
  transport evidence only. The observed minimum heap at monitor start was
  6,608 bytes. Do not compare short runs with long-term minima as a speedup.
- A read-only 24-hour observation started 2026-12-13 13:08:20 Europe/Kyiv.
  Review coverage, repeated ticker updates, low heap, TLS skips, uptime,
  worst latency and operator display observations before hardware sign-off.
  Do not count missing events as success. No other board was exercised.

## RC5 main Rates menu, 2026-12-13

A dedicated Rates tab follows Screens. The two rate pages have independent
rotation controls. Saving rates reads the current screen mask before updating
only the bank, currency and coin choices and the two rate bits. Other form
edits are left alone. The Screens shortcut uses the same tab.

Chromium passed English (320 px), Russian (390 px) and Ukrainian (1280 px)
checks with mocked panel endpoints, including navigation, validation, save,
reload and preservation of unrelated rotation bits. See tests/rates_menu.cjs.
The RC4 observation is separate. A new firmware boot starts a new observation.

## RC6 unique hostname, 2026-12-13

Automatic Wi-Fi station MAC hostname, shared by DHCP, mDNS, web Host
validation, boot screen and status. Default and restored generated names
are resolved on the actual device; manual custom names remain supported.
RC4 panel at the lab IP was renamed using a settings-only transaction,
with backup and exact other-settings comparison. Planned restart breaks
the prior uninterrupted RC4 soak. See docs/UNIQUE_HOSTNAME.md.
RC6 is a separate source checkpoint; RC5 matrix remains pinned.

## RC6 independent Rates settings, 2026-12-13

The main Rates tab contains separate fiat and cryptocurrency cards and a
dedicated save button. General settings no longer collect miniCurrency
or unsaved rate rotation choices. Both save paths read the current rotation
mask, preserve bits outside their own scope and serialize writes within
one browser page. This is not a cross-client atomic update protocol.
Chromium mock-endpoint tests pass at RU 390 px, UK 1280 px and EN 320 px,
including preservation of unsaved rate edits when general settings save.
RC4 is still the live firmware; the new UI requires a qualified update.

## RC7 power TLS admission diagnostics, 2026-12-13

RC5 finished all 15 applications and the separate loader and archive
verification (28 binaries); RC6 continues on its pinned source. RC4 live
schedule requests report "trust or TLS heap" before the handshake.
RC7 splits the failure causes and adds a small power-specific admission
receipt to status. Resource thresholds and certificate validation are
unchanged. See docs/POWER_TLS_ADMISSION.md. The cause remains unconfirmed
until an instrumented target build is qualified and measured on hardware.

## RC7 embedded Web UI consistency gate, 2026-12-13

RC6 compiled its standard applications with an outdated generated webui.h.
The source HTML passed browser tests but the gzip payload lacked the new
effective hostname and independent save guard. RC6 is superseded for
distribution; preserve its offline artifacts without packaging or flashing.
RC7 regenerates both embedded pages and checks their decompressed bytes
and ETags before PlatformIO builds and during host regression. Existing
RC7 queued work at 735a707 was cancelled before compilation. Requalify
the corrected source on ESP8266 and C2 first, then complete the matrix.

## RC7 qualification tools, 2026-12-13

Pinned firmware source 258a760 remains unchanged during the build. The
independent nine-image partial audit passed. The separate admission-review
branch adds a host-only status receipt classifier for the existing RC7
schema and exact resource gates. It reports no hardware PASS and rejects
RC4 receipts. Keep this host tooling separate from the frozen binary
source; only integrate into a distribution after provenance review.

## RC7 complete offline qualification, 2026-12-13 14:39 EET

Firmware source 258a760: all 15 standard applications, 12 factory images
and the loader passed offline audit. Distribution ZIP SHA256:
8e5a7b9db10440439e6ed89273b303816eef953cc025c2ea705dd724cdacfc29.
All 15 embedded UIs match the expanded HTML. Browser tests pass in three
languages. Archive checks include 210 wrong variants, 225 panel checks,
45 corruptions, 28 checksums and refusal of factory and loader images as
applications. Pinned-source suite 43/43; separate host review suite 44/44.

The ESP8266 Shelly RC7 candidate (847936 bytes, SHA256
05a7e9584dbe8182b170dedc0b89c90cf3e43def5fc53d3471e0ebd2802548ef)
passed live read-only OTA preflight against the RC4 lab panel. The exact
RC4 recovery candidate and a new private settings backup are retained.
Preflight plan SHA256:
fb54003ee6ee2eac4328851cea53e2844facc3be9104cd99b937234718c98ac8.
No upload, reboot, settings write or release publication was performed.
Physical recovery readiness is unverified. Next gate: confirm recovery
and lab operating conditions, qualify one controlled install, review
actual power admission telemetry, physical UI and 24h uninterrupted soak.

## RC7 bounded Power TLS observation tool

The separately maintained QA branch now contains a read-only short-session
observer and offline JSONL reviewer. It checks RC7 identity, validates the
admission receipt, tracks observation gaps and uptime discontinuities, and
keeps no raw status or credentials. Host fixtures exercise repeated
receipts, HTTP 200 without a reported schedule, restart/gap handling and
malformed/private fields. The pinned RC7 build remains unchanged.
Hardware deployment and recovery readiness are still separate gates.

## RC7 bidirectional host recovery rehearsal

The exact RC4 and RC7 ESP8266 Shelly images were rehashed against their
respective audited matrices. Each frozen source's actual upload callbacks
were compiled with its host mock SDK and tested against the other version's
BIN. Both directions pass the full callback suite, including rejected
abort, short write, heap, SDK, authentication, truncated and trailing data
cases. Evidence SHA256:
0d861eae377d5496507be4a71bf65ba78ec2e8beb6a0bbe2e229de163416016a.
This does not verify physical flash, boot or UART recovery. No actual OTA
was attempted. The superseded RC6 reproducible SCons cache was removed
under the exclusive build lock; archived images and evidence remain.
The next hardware gate still requires confirmation of actual recovery
readiness and stable lab operating conditions.

## RC7 hardware activation and measured Power TLS failure, 2026-12-13

Owner confirmed backup power and recovery readiness and requested flashing.
One RC7 ESP8266 Shelly OTA completed with HTTP 200 OK in 18.46 s;
the panel subsequently reported RC7. Previous RC4 observation was stopped.
The full exported settings compare equal before and after; the effective
hostname remains usp-mini-ec64c9d85812. The served gzip UI matches the
55559-byte embedded payload exactly. No retry or rollback was performed.
First postcheck evidence SHA256:
bef8e478240e292b635b25033de6b8b9ba518e27f349be84d6217dae574784d0.
Actual Power TLS receipt: preFree=31384, preNeed=29012, postFree=26784,
postNeed=26964, roots=4, preBlock=postBlock=20584, blockNeed=6400.
POST_TRUST_RESOURCE is now confirmed on the real target: 4600-byte heap
delta and 180-byte deficit after loading trust, with no block deficit.
A bounded RC7 observer was submitted. Next: a separately qualified power-only
compact YE1+X2 trust profile, deterministic later-cycle fallback, unchanged
TLS validation and Wi-Fi reserve. No physical display check, recovery test,
24h soak or complete hardware qualification has yet been achieved.

## RC8 compact Power TLS trust profile

Based on measured RC7 hardware evidence, ESP8266 Power TLS now starts with
the existing YE1+X2 trust subset. Only an untrusted-chain error selects
the full profile for the next normal poll, with session reset. Full-profile
failure returns to compact; success retains full. Other services and ESP32
are unchanged. Resource gates, deadlines, alert priority and validation
remain unchanged. The status receipt now records the profile and the
host reviewer supports RC7 and RC8 explicitly. Target builds and live
measurement are required before claiming a power schedule fix.

## RC9 expanded crypto catalog, 2026-12-13

RC8 passed both target builds and independent artifact audit; ESP8266
static RAM is unchanged versus RC7. Its compact TLS behavior remains
unverified on hardware. Keep the RC8 candidate intact for isolated testing.

RC9 adds a curated 24-coin Kraken catalog, symbol search and up to three
selected quotes. Request only selected pairs and retain the 2048-byte body
cap. Use a persistent 32-bit selection and three price slots, with up to
eight decimals below 1 USD. The previous BTC/ETH/SOL settings retain their
meaning. Regenerated gzip Web UI passed Chromium selection tests at 320,
390 and 1280 pixels. Target builds and physical display/network tests are
still required; see docs/CRYPTO_CATALOG.md.

## RC9 target builds and captured Kraken catalog validation

The pinned firmware source 2ab04dd passed ESP8266 Shelly and C2 Main.
ESP8266: 852176 B application, 192288 B slot margin, -24 B static RAM
versus RC8. C2: 1487952 B, 84912 B margin, +40 B static RAM.
The remaining 13 applications and loader are building under the same
source ID, followed by full archive qualification.

A single public Kraken response on 2026-12-13 contained all 24 expected
pair keys. Reconstructed payloads for every one-, two- and three-coin
selection (2324 cases) passed the production ticker stream parser with
7-byte reads and independent decimal expected values. Maximum compact
reconstructed body: 1020 B of the 2048 B cap. This is not 2324 live API
calls or hardware qualification. Public fixture SHA256:
403c51ae5569a00622838d4640bd180dc066733baa8fdd30f45c80ea3087a3ef.
Validation log SHA256:
682a73c11d41e2d21deec37590f31ad3bcab61b78bd8c9c66bf4129294abdd71.

The separate QA branch extends the admission reviewer to explicit RC9
identity without changing the frozen build. RC8 remains a separate
two-target candidate for isolating the Power TLS fix. RC7 is still
installed; no RC8/RC9 OTA or public release has been performed.

## RC9 interim matrix and profile-aware QA observer

Independent partial audit passed eight completed applications; all eight
contain the 24-coin gzip UI and selected ticker keys. The pinned build
source remains 2ab04dd. The separate QA branch extends the bounded
observer to explicit RC7, RC8 and RC9 identities, separating sampled
trust allocation deltas and signed resource margins by profile.
Reanalysis of the archived RC7 live observation confirms a 4600-byte
pre/post heap delta and negative post-trust margin. This is not new
hardware evidence for RC8 or RC9.

## RC9 upgrade/downgrade rehearsal

Exact audited RC7, RC8 and RC9 ESP8266 binaries and pinned OTA callbacks
passed all six cross-version host directions. Exact extracted currency
settings functions passed all seven legacy masks, missing-field default,
2317 expanded masks (accepted only by RC9), and invalid-mask rejection.
Evidence SHA256:
48630300d46f7893820546660fa6cc280cd5528fc98b7fc2e12c7caea7880197.
The old currency parser rejects expanded masks as a whole, including
the fiat fields. The host-only read-only downgrade compatibility checker
now advises a legacy-compatible selection before a planned downgrade.
Full settings persistence, flash and boot are not proven by these tests.
No device settings or firmware were changed.

## RC10 crypto display geometry correction

During RC9 matrix compilation, generated font metrics exposed a layout
edge case: the ATOM symbol (56 px) and a maximal price (162 px) could
overlap by 2 px. RC10 computes the available price width from the
actual ticker width with an 8 px minimum separation, selecting the
existing smaller font when necessary. No extra heap allocation is
introduced. Host geometry checks cover every symbol and representative
maximum-width prices using the actual firmware fonts and formatter.
The frozen RC9 matrix is retained as a reference; this issue must be
closed in the final release. Physical display verification is pending.

## RC9 complete offline qualification; RC10 target transition

The RC9 matrix (2ab04dd) completed at 16:11:04 EET on 2026-12-13.
The separate archive qualifier completed at 16:12:06 EET with EXIT=0.
All 15 apps, 12 factory images, separate loader, 28 checksums, 210 wrong
variant pairs, 225 panel checks, 45 corruption cases, exact embedded
catalog UI, three Chromium language/viewport cases and 48 host test
suites passed. The development ZIP is not hardware-qualified or published.
ZIP SHA256:
eac4317e28db74856abf2c5cd5aed3489460ce63700866a75ce4ed08425a6e87.
Audit evidence SHA256:
80129744a82d701f21debe6a763e57a627f097c1ea945660bdef189513100af7.
RC10 source 30b44e7 passed 50 host suites and 168 geometry checks;
its target compilation started at 16:12:17 EET. Keep both sources pinned.
At 16:10–16:12 EET the RC7 lab panel stopped answering HTTP, ARP and ICMP;
its mDNS name did not resolve. The Proxmox bridge was up and the LAN
router responded. The panel cause and exact onset remain unknown.
No OTA, reboot or configuration write was issued during this check.
Hardware testing is blocked until the panel is reachable and identified.
Do not infer a firmware crash or power loss without further evidence.

## RC10 interim ESP8266 audit and laboratory connectivity recovery

The RC10 ESP8266 Shelly image passed independent interim audit: 852224 B,
192240 B slot margin, +48 B flash and unchanged static RAM versus RC9.
Image SHA256:
29a05ac6c523315d9178e2c13189a2ff4a5fcf8c183da8f656dc603ee12976d6.
The panel responded again as RC7 with uptime consistent with continued
operation. The exact cause of its earlier unreachability is unknown.
Power still reports post-trust heap rejection. A subsequent cryptocurrency
receipt reported HTTP -1 and request deadline (15158 ms), while alert and
weather HTTP were 200. This is one observation, not a diagnosed regression.
No device changes were made. The full RC10 matrix and archive qualifier
are queued behind the successful two-target audit, with disk reserve and
exclusive build lock. Only the reproducible RC9 SCons cache may be removed
by that job after verification of the preserved RC9 archive and evidence.

## RC10 two-target qualification and successful RC7 power observation

RC10 target compilation and independent audit completed at 16:17:27 EET.
ESP8266: 852224 B, 192240 B free; C2 Main: 1487984 B, 84880 B free.
Static RAM is unchanged from RC9 on both. Full RC10 matrix began at
16:17:32 EET. Superseded RC9 SCons cache cleanup freed 1129428 KiB;
archived firmware, source and qualification evidence remain intact.
RC10 ESP8266 read-only OTA preflight passed, with current settings equal
to the prior verified backup and both candidate and recovery hashes checked.
Plan SHA256: b757aa6847122db61f8a4804b18dc518536ca2048f5663eae1c1ebc49f3a57ef.
The live RC7 power receipt subsequently showed ADMITTED, four roots,
32240 B pre-trust, 27640 B post-trust, +676 B post-trust margin,
HTTP 200, reported schedule state, 795 B body, 2496 ms elapsed and
2340 ms handshake. Crypto and currency HTTP both recovered to 200.
Evidence SHA256: ddbf74f9065ecc539f745c363edc42553be18443f3573d85325d78530f3782bc.
This establishes intermittent successful RC7 admission, not a stable
fix. No new firmware or settings were written. Compact trust performance
and physical screen output remain to be verified; target-only preflight
is not full matrix or hardware qualification.

## RC10 cross-service laboratory observation

The QA branch now accepts explicit RC10 identity and includes a bounded
observer for Power TLS, crypto, currency, alert and weather HTTP metrics
from a single read-only status request per minute. It records only
allowlisted numeric values and error presence, rejects mixed firmware
and malformed records, and preserves partial evidence on read failure.
It does not count repeated status receipts as independent requests or
qualify official alert delivery, physical display or 24-hour stability.
The pinned RC10 firmware remains unchanged.

## RC10 paired diagnostics preparation

QA regression after the cross-service observer passed 50 host suites.
Added a bounded offline RC7/RC10 log comparator with exact firmware
identity, sample coverage, profile-specific heap deltas and explicit
nonqualification flags. Synthetic fixtures verify incomplete/mixed logs
and the distinction between a sampled receipt and unique requests.
See docs/RC10_LAB_ACCEPTANCE.md for the post-OTA physical checks.
No RC10 hardware comparison or install has yet occurred.

## RC10 interim 14-target audit and upgrade/recovery rehearsal

Four cross-version ESP8266 OTA host directions passed using the exact
archived portal callbacks and audited binaries: RC7 to RC10, RC10 to
RC7, RC9 to RC10 and RC10 to RC9. Mock Flash only; no physical writes,
boot or recovery test occurred. Evidence SHA256:
66b6a7b29c6f2f1e0d8cac346dfa21ee1ad6261b6c09bdff6c2e1eb40b32b813.
Independent audit of 14 completed RC10 applications confirmed their
pinned source and 24-coin embedded UI. Flash deltas versus RC9 were
16–64 B with zero static RAM delta for all audited targets. Minimum
remaining slot margin was 60992 B. Comparison evidence SHA256:
c23335b71ff1984c1a3100da32cb7652057cde29568f0aef246b53c7e90d9947.
The ongoing RC7 baseline had 14 samples over 780 s, with HTTP 200
observations for power, crypto, currency, alerts and weather, no sampling
gaps, uptime discontinuities or safe-mode samples. Full trust delta was
4600 B; post-trust margin ranged from +676 to +1060 B. These are sampled
status receipts, not distinct requests or uninterrupted availability.
Complete the baseline and full archive qualification before RC10 lab
activation. Keep the previous recovery image and private settings backup.

## RC10 full qualification and initial hardware activation, 2026-12-13

Full matrix completed at 16:40:01 EET and ZIP qualifier EXIT=0 at
16:41:09 EET: 15 apps, 12 factories, loader, 28 hashes, 210 wrong
variant pairs, 225 panel checks, 45 corruptions and 50 host suites.
ZIP SHA256: 93539a94375615ad7eb5a7231458c7fd0297ee7e5b61bc8a6b425c83cd52cf37.
Audit SHA256: cecc165600e8a7d8fa13c26772f4ec2535d1b113b10f903ead380c984e0f563f.
RC7 baseline completed 21 samples in 1200 s with HTTP 200 receipts
for five services, no gaps or uptime discontinuities. Full-profile
heap delta 4600 B and post-trust margin +676 to +1060 B.
Baseline JSONL SHA256: a289ca6c94cfc6d9a6cbe29de3b13883460576bad815e3c9a2c7da5dd4929157.
Using the owner's earlier standing flash permission and readiness
confirmation, one RC10 OTA was performed after live reconciliation.
Upload HTTP 200 OK in 16.77 s; device reported RC10 at 16:45:20 EET.
No retry or rollback. All exported settings equal; served 56344-byte
compressed UI matches the exact embedded BIN payload and 24-coin catalog.
Initial compact receipt: preFree 32560 B, postFree 30888 B, roots 2,
postNeed 26964 B, admitted. Observed heap delta 1672 B versus RC7 4600 B
(reduction 2928 B), post margin +3924 B. Power HTTP 200 with 914 B,
2426 ms total, 2332 ms handshake; schedule state still 0 at first check.
Evidence SHA256: 42158a990f7cf608acce82437225e6283dbf3a9e39aa6e70b86d2aea3b3985ff.
RC10 paired 20-minute service observation submitted, followed by offline
comparison. Physical display, full schedule state, selected new coin
requests, recovery, and 24h soak remain open. No claim of release-ready.

## RC10 initial reported schedule and long-run service QA

The first five RC10 service observations cover 240 seconds: all five
services HTTP 200, all admission receipts compact YE1+X2, heap delta
1672 B and post-trust margin +3684 to +3924 B. Four observations show
reported schedule state. No sampled uptime gaps or safe mode.
Added a distinct 24-hour read-only cross-service soak collector and
offline review, with synthetic full-day and negative tests. It requires
full sample coverage, resource reserve, observed refreshes and service
states; it never marks hardware qualified. The short comparison is
still running. Physical checks and long-run evidence remain open.

## Stage 12 — RC10 source and service review, 2026-12-13

Reconciled the frozen 30b44e7 firmware and f117d1b laboratory tools on
the service coverage branch. The merged host suite passes 53/53. Kept
the candidate catalog separate from the stable 0.5.4 manifest.
The hourly bank poll was previously evaluated with the 15-minute Kraken
gap. Use separate freshness and gap thresholds, distinct receipt latency
percentiles and first-reply timing. The simulated 289-sample day, delayed
initial read and missed bank refresh tests are host evidence only.
See [RC10 laboratory acceptance](docs/RC10_LAB_ACCEPTANCE.md).

## Stage 12 — ESP8266 Shelly, paired results and live soak

2026-12-13, Europe/Kyiv. RC7 and RC10 each have 21 observations in
1200 s with no sampling gaps, uptime discontinuities or safe mode.
All five feeds retained HTTP 200 at all sample times. RC10 reported a
schedule at 20/21 samples, including the last. At the first sample its
schedule was not yet reported. This does not verify schedule content.

| Sampled metric | RC7 | RC10 |
| --- | ---: | ---: |
| Power trust allocation delta, B | 4600 | 1672 |
| Minimum post-trust margin, B | 676 | 3108 |
| Firmware minimum heap, B | 6072 | 6816 |
| Distinct Kraken receipts estimated from age | 5 | 4 |
| Kraken total p50, ms | 1010 | 1012 |
| Kraken handshake p50, ms | 857 | 848 |

The measured trust allocation fell by 2928 B. These short observations
do not establish faster requests. The independent paired report matches
the laboratory output byte for byte. RC10 log SHA-256
3a2b8fb3266ecb1fc6718004beaf53d0dd528afabcade4c8b02cf0e89a746f26.
Comparison SHA-256
184f659e25373600ab13ee17dfa5b7bb81c11e5449d722728e88a6ada53ad492.

One supervised read-only run began 2026-12-13 17:06:54 EET using QA
commit 6fc1481. Unit usp-mini-rc10-soak107.service, output under
rates-rc10-targets/lab107-rc10-soak. Expected end 2026-12-14 17:06:54
EET. Review the existing JSONL using service_soak.py before starting
any further run. At start all five feeds reported HTTP 200, schedule
reported, Wi-Fi margin 1696 B, primary stack 772 B, zero TLS skips.
Do not reset the panel, change settings or overlap observers during the run.

Shelly Pro 3EM availability, owner clarification 2026-12-13: the meter
periodically loses power during local outages. Treat temporary
unreachability as an expected operating condition. A missing response
alone cannot identify the cause or establish zero voltage. Check automatic
recovery after the meter and LAN are available again, without rebooting
the cube. Investigate persistent failures after power returns. See the
[recovery check](docs/RC10_LAB_ACCEPTANCE.md#shelly-pro-3em-recovery).
The five-service result excludes Shelly. SvitloBot is disabled. Regional
target retrieval was not checked. No settings or OTA changes in this run.

Generated 15 pending physical test forms directly from the reviewed RC10
bundle. Matched their SHA-256 values to ZIP apps and verified rejection
of all incomplete forms. Final host run 53/53. Physical screen, rates
selection and persistence, independent alert checks, meter, recovery,
other boards and full soak review remain open. Stage 13 stays pending.

## Parallel development — 0.6.0-dev11, 2026-12-13

Branch dev/power-plan-fact, separate from the RC10 service observation.
Added two optional Power layouts for the selected Shelly phase and a
SvitloBot IP estimate. One two-bit measurement per five-minute interval,
80 bytes of RAM for the current Kyiv day. The IP view reuses the existing
node, ping schedule, failure count and delay. A failed Shelly read is
never plotted as measured zero voltage. The schedule remains independent.
The new SvitloBot status page uses bit 256. Alert bit 128 is unchanged.
It shows the local source separately from the latest send and HTTP errors.
See [setup and limitations](docs/POWER_COMPARISON.md).

Offline host tests 54/54. Chromium RU 390, UK 1280 and EN 320 passed on
the decompressed embedded page. Tested saving screen choices separately
from rate settings and host configuration validation. ESP8266 apps passed
image verification and target checks for Shelly (858128 B), NoShelly
(849952 B) and NoPower (846160 B). The standard Shelly build uses
41592 B static RAM, up 188 B from RC10. Runtime heap still needs testing.

No deployment, live service changes or release publication. RC10 stays
on the running cube. Next check the remaining four board families,
physical display and source recovery, plus an isolated SvitloBot response
test. Keep the scheduled RC10 soak separate from dev11 evidence.

## ESP8266 Shelly activation — 2026-12-13, Europe/Kyiv

Owner requested only the existing dev11 Shelly application. No other
builds ran. RC10 observation stopped for the update after five samples
over 1200 s without gaps. The RC10 day is incomplete. Kept its log and
the partial report separately.

One Web OTA from RC10 to 0.6.0-dev11, source 82b55a9, 858128 bytes,
SHA-256 763f349bb176c123475f06ab57ea39b1d1f82ae4028c9dac02f11bc641d255b5.
HTTP 200 OK in 16.86 s. Verified the new version, ESP8266 Shelly target,
connected Wi-Fi, synced clock, display initialization and safe mode off.
Full settings export unchanged. The 57270-byte compressed Web UI matches
the image exactly. Retained screen mask 123, original layout 0 and disabled
SvitloBot. The new optional views have not been exercised on hardware.

At uptime 165 s all five HTTP statuses were 200 with a reported schedule.
Shelly was unreachable. This is not a voltage measurement. A separate
read-only dev11 soak started 17:33:33 EET, unit usp-mini-dev11-soak107,
under plan-fact-build/lab107-dev11/soak. Use the matching observer/tools
copy for offline review. First sample low heap 7984 B, primary stack
640 B. Monitor stack headroom and verify actual meter recovery separately.
No other firmware activation or release publication.

## Screen order — 0.6.0-dev12, 2026-12-13

User-defined screen rotation on the dev/screen-order branch. Default
order now ends with Shelly and SvitloBot together. Users can move
rows, restore the default and save their own order in Screens.
The alert slot is conditional. Priority alerts retain control.
See [screen order and migration](docs/SCREEN_ORDER.md).

Host suites 55/55, including JSON round trips for all 40320 orders.
Chromium passed RU 390, UK 1280 and EN 320. Only ESP8266 Shelly was
built. Verified target, checksum, version and embedded Web UI.
Application 861328 bytes, static RAM 41620 bytes (+28 from dev11).
SHA-256 ec13f82a78bea09b32a8108c3dd8dfdcef6f997e51391628e532112a450b89a7.
Device remains on dev11 during its read-only soak. Physical reboot
persistence and LCD rotation on dev12 remain unverified. No publication.

## Stage 12 — ESP8266 Shelly weather, 2026-12-13

The dev11 observer remains active. In the first 30 samples (17:33:33
to 19:58:33 EET), 21 showed a weather error and 15 showed stale data.
Weather recovered at the 19:33:33 sample. The existing day cannot meet
the clean-day criteria. Preserve it for recurrence analysis until the
scheduled end on 2026-12-14 at 17:33:33 EET. There were no gaps, uptime
discontinuities or safe mode samples in this window. All 30 samples
reported HTTP 200 for alerts, schedule, fiat and crypto. Schedule data
does not establish Shelly connectivity or mains voltage.

0.6.0-dev13 builds on dev12 and keeps screen ordering. It reduces the
initial weather trust set on ESP8266 and reports weather admission
independently from the schedule. See [weather evidence and next
checks](docs/WEATHER_TLS.md). The device is still on dev11.

Only the ESP8266 Shelly application was built. Host suites 57/57 passed.
The 863472-byte image passed CRC, target, version and embedded UI checks.
Static RAM 41660 bytes. Chromium passed RU 390, UK 1280 and EN 320.
SHA-256 92cb75475189f4c535cb6b36295af2d95de9cf97c414dc36336f73bd22d0d6f7.
No OTA, other board builds, manifest changes or release publication.

Next steps

1. Review the completed dev11 log for recurrences and resource lows.
2. Test dev13 on ESP8266 Shelly in a separate window. Check the weather
   receipts, actual heap delta, meter recovery, screen ordering after a
   reboot and a separate full-day observation. Keep previous logs intact.
3. Hardware recovery and other targets remain pending. Stage 13 is blocked.

## Stage 12 — dev13 activated on ESP8266 Shelly, 2026-12-13 EET

The owner requested the update before the end of the dev11 observation.
The dev11 log closed with 32 samples spanning 9300 seconds. No time gaps,
uptime discontinuities or safe mode samples. Preserve the incomplete log
and digest. Do not combine it with dev13 observations.

One Web OTA of 4e087cf, the exact dev13 image above. HTTP 200 OK in
16.92 seconds. The panel returned on dev13 with the expected Shelly
identity, Wi-Fi, synchronized time, display ready and safe mode off.
The saved export matched the verified preflight backup. The live config
showed the default order [0,1,3,5,6,7,4,8] with the existing mask 379.
The export streams the original file and need not include the new key
until a save. No settings were written. The compressed UI matched all
58742 bytes. SvitloBot mode remained off. Shelly was unreachable.

First weather request passed on X1, HTTP 200, 492 B, 1632 ms handshake,
1735 ms total. Free heap fell from 32728 to 30656 B around trust setup.
This is one sample. At uptime 170 s all five services reported HTTP 200
and the schedule was reported. The first observer sample showed 7336 B
low heap and 788 B continuation stack.

The independent read-only unit usp-mini-dev13-soak107 started 20:14:10
EET. Review weather-tls-build/lab107-dev13/soak/services.jsonl with the
matching observer/tools and --version 0.6.0-dev13. Expected end on
2026-12-14 at 20:14 EET. Repeat weather refreshes, meter recovery,
physical LCD checks and the full day are pending. No other builds or OTA.

## Stage 12 — dev13 interim service and meter reconciliation

The read-only dev13 soak remains active; do not interrupt it for a new
build or combine logs from earlier firmware. The completed RC10 paired
comparison measured a 2928 B reduction in schedule trust heap usage.
The interrupted dev11 window had 21 weather HTTP 0 samples out of 32,
15 stale-weather observations and 104 shared TLS skips. The first three
dev13 soak samples over 600 s reported HTTP 200 for all five services,
no weather errors, no stale weather, no sampled gaps or uptime resets,
and zero additional TLS skips. The next live weather refresh at about
uptime 968 s again passed using X1; 2072 B pre/post heap delta and a
1348 B post-trust margin (28312 vs 26964 B). Keep the full-day test.

The cube still reports Shelly not reachable. A direct read-only request
from Proxmox to the configured Pro 3EM endpoint returned HTTP 200 with
all three voltage fields in about 59 ms; the device also answered ICMP
and device-info HTTP. The panel-to-meter path remains unproven. Do not
interpret the cube's zero value as a voltage measurement or change the
configured endpoint without further evidence. Preserve the interim
status and direct RPC result in lab107-dev13/interim-weather-meter-review.json.
Next: observe weather recurrences and meter recovery; investigate the
panel-specific LAN transport separately. No firmware or settings changes.

## Stage 12 — Shelly spontaneous recovery and meter evidence hygiene

At 20:29:57 EET the dev13 panel reported Shelly state "reported", no
meter error and 207.8 V at uptime 1117 s, after the earlier unavailable
state. No settings, network or firmware changes were issued. The exact
reason for the interruption remains unknown. The existing firmware
backs off to 15 s after the first failure, 60 s after the second and
300 s from the third; alert scheduling can postpone a due poll further.
This explains a possible delayed recovery, not the original failure.

Added an offline dev13 Shelly status reviewer and four host tests. It
suppresses unknown, stale, off and error-bearing readings, preserves
a reported zero if genuinely available and does not count cached
receipts as distinct transactions. The active frozen full-day observer
is unchanged; its five-service coverage does not include the meter.
Keep independent meter evidence and physical checks as separate gates.
Four soak samples over 901 s remained clean for the five HTTP services,
with no observed TLS skips, weather shortfalls or uptime discontinuity.
Historical heap low 6856 B, block low 3504 B, continuation stack 768 B.
No new firmware build or OTA during the active dev13 observation.

## Stage 12 — dev13 resource trend review

At 20:39 EET the panel reported all five HTTP services successful and
Shelly reported 211.7 V with no error. Six soak observations covered
1500 seconds, with no weather errors, TLS skips, gaps or uptime resets.
Historical heap and contiguous-block lows stabilized at 6856 and 3504 B
after the 901 s sample. Sampled continuation-stack headroom decreased
to 624 B; this warrants observation, but is not evidence of overflow.
Added an offline resource trend reviewer with synthetic tests, separating
sampled heap minima, boot-local low-water changes and signed TLS margins.
It never changes or restarts the active observer or marks hardware
qualified. Full-day evidence and physical checks remain pending.

## Stage 12 — continuation stack static review

Seven dev13 observations over 1800 s retained successful HTTP states
for all five observed services, zero TLS skips, weather freshness
and no uptime discontinuities. Live Shelly reported 213.1 V. The
boot-local heap and block lows remained 6856 and 3504 B. Core source
confirms contstk is a painted-stack watermark, not instantaneous
headroom; the 4096 B stack had 624 B untouched while miniStackNow
reported 3264 B. No observed overflow. The exact retained dev13 ELF
and matching BIN were inspected without rebuilding. The improved
static prologue reviewer recognizes immediate and movi/register
stack adjustments. serviceShelly has a 560 B direct frame, service
272 B and drawPowerParts 288 B. These are not cumulative call-depth
bounds, nor proof of the cause of the runtime watermark. Retain
the full-day observer unchanged; use this evidence to prioritize
future stack optimization if runtime headroom falls further.

## Stage 12 — Shelly stack optimization preparation

At 20:57:45 EET dev13 was at uptime 2785 s, with all five HTTP services
successful, fresh weather and Shelly reported 214.1 V. Nine soak samples
over 2400 s retained zero skipped TLS, no uptime discontinuities and
unchanged boot-local heap/block/stack lows (6856/3504/624 B).
The latest X1 weather refresh had +1956 B post-trust margin. Source
review identified the network/JSON objects on the inlined Shelly
request path. Added host regression coverage for all four meter RPC
methods, field selection, bounded URL buffer, IPv4 and voltage ranges.
Aligned the QA reviewer with firmware's 0..400 V measurement range.
See docs/SHELLY_STACK_REVIEW.md for measured-candidate requirements.
Do not move stack objects to heap without measuring both budgets.
No firmware edits, builds or OTA during the active soak.

## Stage 12 — bounded Shelly body proof of concept

Ten dev13 soak observations over 2700 seconds remained clean, with
zero skipped TLS, no new resource lows or uptime discontinuities.
At 21:03:20 the cube reported uptime 3120 s and Shelly 218.6 V.
Full QA regression 61/61 completed. Source review identified an
unproven body bound for unknown-length Shelly responses; a host-only
strict bounded reader prototype now exercises the real ArduinoJson
filter, response completion, size/deadline and timer-wrap checks.
Direct meter response: HTTP 200, 421 B declared length, no transfer
encoding, 52.8 ms. Unknown-length compatibility and a nonblocking
adapter must be validated before any firmware integration. No
firmware edits, builds, OTA or changes to the active observer.

## Stage 12 — cooperative bounded body wait prototype

At 21:14:22 EET dev13 uptime was 3783 s, Shelly 218.7 V and all five
HTTP services successful. Thirteen soak samples over 3600 s show
no weather errors, skipped TLS, uptime discontinuities or safe mode.
Fiat refreshed twice; crypto 12 observed updates. Heap watermark
decreased 160 B to 6696 B (+1576 B over Wi-Fi reserve); block/stack
lows remain 3504/624 B. Added a host-only polling adapter and
deadline-aware temporary-empty handling to the bounded reader.
Both C++ suites pass with ArduinoJson 7.4.3 and strict warnings.
No firmware integration, build, OTA or observer restart. Full-day
qualification and target resource measurements remain pending.

## Experimental dev14 — bounded Shelly body, isolated candidate

Dev13 remains installed, with 14 observations over 3900 s, no gaps,
uptime discontinuities or skipped TLS, and all five HTTP services
successful. At 21:23:59 EET the panel reported uptime 4359 s, Shelly
218.9 V and unchanged resource minima 6696/3504/624 B. QA 63/63 passed.
This branch experimentally integrates the host-tested bounded reader
on ESP8266 only and separates JSON parsing from the HTTP client.
Known positive Content-Length <=2048 is required; unknown-length
compatibility remains an explicit blocker. ESP32 keeps its old path.
No change to current dev13, its observer or settings. Build and
inspect the exact candidate before any hardware decision; do not
infer total stack savings from one smaller frame.

### Experimental dev14 build result

ESP8266 Shelly candidate 0dfa4be built successfully, 863696 B (+224 B)
with unchanged static RAM 41660 B. Verified exact BIN identity, CRC
and embedded UI. SHA256:
f9d9ebc39f9e0b8c92f589833e8dedf938ab246c20b53e42f3d5b13ac18dec2c.
Direct caller frame fell from 560 to 336 B, but the nested parser
reserves another 352 B. The two simultaneously active frames total
688 B (+128 B), before deeper calls. This is not a measured peak
stack reduction and fails the intended static optimization gate.
Retain as an isolated body-bound experiment, not an OTA candidate.
Next compare a non-split bounded parser with the same toolchain;
require no growth in the relevant cumulative frame estimate, then
check runtime heap, stack and response compatibility on hardware.
The dev13 soak remains uninterrupted; no OTA or settings changes.

### Experimental dev14 — static frame convergence, 2026-12-13

Dev13 remains installed. Sixteen soak observations cover 4500 s,
all five services HTTP 200, zero TLS skips and no uptime breaks.
At 21:32:24 EET, uptime 4864 s, Shelly 220.2 V. Heap low 6584 B,
block low 3504 B, live continuation watermark 596 B. Further
observation required. Do not combine experimental binaries with
live dev13 evidence.
Three isolated ESP8266 Shelly builds after split parser rejection:
inline c499c92: 608 B direct frame; compact reader 7073599: 576 B;
bounded URL capacity 579ab0f: 560 B, equal to original dev13.
The last image is 863632 B (+160 B), static RAM 41660 B unchanged.
SHA256 7aa9b140308baf1011f7fe6560ea60acc715d26ff514185b2c5c8ce22297a34d.
All four supported RPC URLs tested at maximum IPv4 length; 14 compact
reader scenarios passed. Final host suites 64/64; BIN structure and
embedded UI verified. Static direct-frame gate met, not a measured
peak stack saving. Known Content-Length requirement remains a model
compatibility risk. Do not deploy while dev13 soak is active. Next:
review exact response framing, deeper call paths and resource
admission, then isolate hardware qualification. No OTA/publication.

### Experimental dev14 — bounded close-delimited reply support

At 21:40:48 EET dev13 uptime 5368 s, Shelly 222.4 V, all five HTTP
services successful. 18 samples over 5100 s, no skips, weather errors
or uptime breaks. Resource minima remain 6584/3504/596 B.
Candidate 0c71f67 extends the compact reader to close-delimited bodies
without exceeding 2048 B and explicitly rejects chunked transfer mode.
22 reader scenarios and full host regression 64/64 passed. Verified
BIN 863776 B (+304 B vs dev13), static RAM 41660 B, direct stack
frame 560 B (unchanged). SHA256:
88c7a9ac096e212ae51591d9f635debb001cc127f5c3a5cd435ff93613e7e71d.
The prior unknown-length compatibility restriction is addressed in
host simulation, not yet qualified on other physical models. Core
HTTP header parsing and connect/header timing remain separate risks.
Next: review full call paths and qualify the exact candidate on a
separate hardware window after dev13 observation, not by interrupting
it. No release, OTA or settings changes.
