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
| 11 | Release-candidate packaging, manifest and installer contract | Asset plan prototype PASS; final-source evidence pending |
| 12 | Physical qualification, recovery, resource and soak evidence | Pending |
| 13 | Review release and publish a coherent final-source set | Pending |

## RC4 integration branch, 2026-12-13

Stage 10 completed on c619ce5. Its artifacts are separate from RC4.
Stage 11 combines 65009a9 with 9ded63f. See [integration notes](docs/RC4.md).
The combined host suite passed 38 tests. Rebuild all standard variants and
loader on the merged source, verify the identities, inventory and extracted
OTA handler, then freeze only the reviewed hashes. Hardware gates remain open.

## Checkpoints and evidence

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
  The server runner holds the exclusive SDK lock. Recheck live logs before
  reporting new results. Source and environment receipts are mandatory.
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
Regenerate from Stage 10 after its full audit. Loader qualification remains
pending. Define an exact board/variant registry and distinct app/factory roles.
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
