# Exact-candidate alert-day observation (ESP8266 and SDC2)

Issue #83 tracks **hardware qualification**. The new read-only
`panel_soak.py --kind alert-day` is an additional evidence gate, not a
replacement for matched normal/slow-TLS qualification or the legacy
0.6.0 service/power observation. It uses the current firmware's
`/api/status` identity and actual alert counters.

Install the same Python dependencies as the existing panel soak.
Record the exact candidate BIN SHA-256 (from the actual install
artifact), the clean source commit, board/profile, settings and
observer source commit/hash in the acceptance record. Do not flash
or change settings with this tool.

Start on an already configured panel after a fresh boot, once at least
one valid alert answer is present (within 600 seconds of boot). Use
the actual candidate values; the following shell variables are inputs,
not fixed release values:

```sh
python3 tools/panel_soak.py --kind alert-day --host "$PANEL" \
  --variant esp8266 --version "$VERSION" --build "$BUILD_COMMIT" \
  --bin-sha256 "$BIN_SHA256" --scenario normal \
  --max-alert-late-ms "$LATE_LIMIT_MS" --max-alert-age-sec "$AGE_LIMIT_SEC" \
  --output normal.jsonl
```

Review offline by replacing `--host "$PANEL" --output normal.jsonl`
with `--review normal.jsonl`, retaining all other arguments. Repeat
independently for `--scenario slow` only on an authorized isolated
network fixture. The scenario label is operator evidence, not proof
that network shaping was applied. Choose and document lateness/age
limits against the configured alert provider's contract before
collecting data, then use identical limits for reference and candidate.

The observer captures 1,441 samples over 24 hours, checks exact source
identity and target marker at each read, and records only selected
numeric and boolean status fields. It rejects unknown, dirty,
unchecked or mismatched source identifiers. The supplied BIN hash
is retained with each sample but **the device does not attest it**.

Observed gates:

- Complete 24-hour coverage with 45–75 s spacing, continuous uptime
  and monotonically increasing alert counters (including maximum late).
- No observed safe mode, disconnected Wi-Fi, unsynced clock, display
  failure or alert transport error.
- ESP8266: continuation stack >= 900 B and firmware low heap >= 5,120 B;
  report the low largest block as evidence.
- Actual started and successful alert counter deltas both advance
  and match. An in-flight request crossing an observation boundary
  can make this conservative gate incomplete; inspect the raw
  evidence rather than overriding it.
- Maximum sampled/boot-wide alert start lateness and last-good age
  stay within the explicitly recorded limits.

Exit 0: ALERT_GATES_PASS, 1: invalid evidence or failed read,
2: incomplete observed gates (including partial logs).
Missing telemetry fails closed. `hardware_qualified`,
`running_bin_verified` and `install_authorized` remain false.
The tool cannot prove physical alert rendering, sub-sample heap/stack
minima, provider refresh behaviour outside alerts, settings-import
reboots or a controlled TLS scenario. These remain separate #83
acceptance items. No changes to legacy version whitelists.

## SDC2

Use `--variant sdc2`, `sdc2-noshelly` or `sdc2-nopower`; everything else is
the same. Firmware 0.6.2 or later is needed: an older one does not report the
losses of the Wi-Fi, and the log would show none.

- **The limits of the Ultra are not used.** The board has no limit for the
  free memory yet: the summary shows the lowest value and `no limit yet`.
  Measure it on a real board, then write the limit into `LIMITS` in
  `tools/alert_soak.py`.
- **A value the board does not report is `not measured`**, never 0. The
  firmware does not measure the free stack of this board, so the gate of the
  stack always says so.
- Because of these two a run on the SDC2 ends as INCOMPLETE (exit code 2)
  even when all other gates passed. Read the gates in the summary.
- **Losses of the Wi-Fi** (`miniWifiDrops`) are saved with each sample and
  counted in `wifi_losses`: how many ended during the run, the longest, and
  the time and the reason codes of each. The panel lists only the last four;
  `unlisted` is the number of those that were no longer in the list, and the
  longest does not include them. Where the uptime jumped (a restart) nothing
  is counted: `unclear` shows the two numbers, and the count goes on from
  there. The log holds no names and no addresses.

The profile was checked only with made-up statuses, not yet on a real board.

## Known limit: large TLS records of an alert server

A server sends its answer in encrypted pieces (TLS records), and the panel
must hold one whole record in memory. An alert check starts with a buffer for
4,096 bytes of data (4,421 with the encryption). When a record does not fit, the next check asks for 8,192
bytes, so it needs 4,096 bytes more free memory (31,060 bytes after the
certificates are loaded, instead of 26,964).

- **Real server:** NEPTUN sent records of 1.4 KB, and of 4,229 bytes with
  the encryption after about 55 KB of one answer. Both fit the usual buffer.
- **Practice server, 24 December 2026, Ultra:** records of 8,192 bytes
  together with a long region list gave no good answer in 7 checks, for lack
  of memory.

So a server that changes to 8 KB records can stop the alert checks of an
Ultra. The panel then says that its alert data is old. `miniAlertSkip` in
`/api/status` shows the missing memory.
