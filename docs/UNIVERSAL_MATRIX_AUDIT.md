# Independent standard matrix audit

The running Stage 8 matrix is pinned to 4b7f43d. Audit snapshots are separate
from that source. The auditor uses completed archive receipts in the batch
log, checks the exact SHA256SUMS coverage and actual files, re-runs the app
inventory verifier, reads actual ELF headers/symbols, rejects Touch symbols in
standard builds, and records static linker RAM/flash usage. Incomplete builds
are not counted. The 128 KiB reserve warning is an engineering advisory, not
an installation authorization or a new release gate. The existing 8 KiB
minimum remains enforced by the inventory. Static RAM is not runtime heap.

Initial audit: 5/15 completed, all passed. Pro Main/Shelly/NoPower and NM-TV
Main/Shelly. No production publication or physical tests. Checksum receipts
are local provenance, not authenticated signatures. Actual runtime stability,
OTA transaction admission, activation and recovery remain unqualified.

## Factory layout audit and archival

The independent auditor now checks the exact five partition entries,
partition-table MD5 and erased padding, bootloader offset, chip and
configured flash size, and exact embedded bootloader/table/app bytes.
It does not independently authenticate the boot_app0 region, establish
stock board identity, or qualify hardware flashing. All six classic ESP32
standard variants passed these checks at source 4b7f43d.

Four superseded checkpoints (c2-stage3-3be0460, c2-054-2a5ae84,
pro-054-2a5ae84, nmtv-054-2a5ae84) were archived as tar.gz plus archive
SHA256 sidecars in the artifacts directory. Every member was verified
against its original SHA256SUMS before removing uncompressed duplicates.
To restore, verify the sidecar, extract to a new empty directory, and
run sha256sum -c SHA256SUMS there. Active matrix and identity/Touch evidence
were retained unchanged. The redundant matrix-source worktree was removed;
its branch and commits remain. Disk admission threshold was not reduced.

## Boot metadata and complete merged-image coverage

The extended factory auditor checks the bootloader segment checksum and
appended SHA-256, compares the entire 8192-byte boot_app0 area against the
observed Arduino ESP32 3.3.13 SDK SHA-256, and requires erased (0xff) gaps
outside the bootloader, partition table, boot_app0 and app. The pinned local
SDK reference is f94c5d786a7a8fab06ac5d10e33bf37711a6697636dc037559ea19cc410a17f0.
All seven completed matrix images passed, including the first C2 image.
This establishes byte consistency, not authenticated SDK provenance,
Secure Boot status, hardware compatibility or installation authorization.
The SDK pin must be reviewed if the framework changes. The production
manifest and the active matrix source remain unchanged.

## Legacy ESP8266 artifact format

PlatformIO espressif8266 4.2.1 does not emit a firmware.map with the pinned
source flags. Require the actual ELF plus an exact LC_ALL=C readelf -SWs
section/symbol receipt instead. Never label this receipt as a linker map.
ESP32 still requires firmware.map. The independent auditor recomputes the
ELF receipt and records linker_map_available=false for ESP8266.
The first successful ESP8266 image was recovered from the unchanged build
directory and its original successful log. No recompilation or replacement
of its BIN was needed. The resumed runner differs from the pinned runner
only in artifact collection; source, environment and build flags remain
unchanged. The legacy structural checks do not establish board identity.
