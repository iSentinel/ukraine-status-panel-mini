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
