# Developer handoff — 2026-12-23

Use main as the integration baseline. Handoff branches are snapshots, not merge approvals. Reconcile existing PRs before cherry-picking.

| Branch (handoff/, suffix -20261223) | Purpose |
|---|---|
| aida64-weather-alert | AIDA UI, weather and background scheduling |
| net-stability | Wi-Fi retry and DHCP grace |
| ultra-soak | Exact running soak source |
| sdc2-size | Size control |
| sdc2-lto-r1 | Best size candidate |
| sdc2-font, sdc2-lto, sdc2-lto-r2 | Experimental archives, not release candidates |

## Next steps
- Reconcile open PRs and run full firmware matrix; do not merge snapshots wholesale.
- Weather: validate two cities during actual priority alerts; check combined layout and starvation.
- Background feeds: verify real TLS deadlines and alert latency; unknown/stale alert blocks optional feeds.
- AIDA64: sensor discovery, selection, templates, FPS, profile generation (issue #291). Obtain genuine sanitized RemoteSensor export before implementing profile format.
- Wi-Fi: cooperative recovery, primary/backup profiles, network generation, safe-mode and OTA guards; no forced failback.
- Size optimization is paused; best SDC2 candidate 1362368 bytes, not hardware validated. Keep 1536 KiB OTA slots.

## Evidence and acceptance
Host poll tests passed including two-city model and alert state transitions. AIDA UI browser tests 21/21 passed before final scheduling changes. Ultra build passed before final policy extraction; rebuild exact final commit. Run `tools/gzip_webui.py --check`, host tests, browser tests and CI matrix. Running Ultra soak source 092b7c9; do not interrupt it. Real active-alert behavior is not yet validated. No private settings or credentials belong in Git.

## Review
Independent review by isentinel-reviewer; approve only after reviewing latest SHA, tests and blockers. Never self-approve as owner. Current server GitHub login is iSentinel; reviewer authentication must be restored separately.
