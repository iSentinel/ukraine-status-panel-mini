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
