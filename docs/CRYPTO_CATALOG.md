# Crypto catalog (RC9)

The Rates tab has 24 Kraken USD spot pairs, a symbol search, a selected count
and a maximum of three selected coins to fit the 240x240 screen. The
catalog is a curated firmware-local list, not an automatic exchange-wide
asset download. BTC, ETH and SOL retain settings bits 1, 2 and 4; future
entries must append only. Existing settings remain valid. The full selection
uses a 32-bit mask; a zero, out-of-range or more-than-three-bit mask is invalid.
Missing legacy settings default to BTC/ETH/SOL.

Only selected pairs are requested. The same 2048-byte HTTP response cap,
five-minute refresh, stale/expired limits, alert priority and TLS validation
are kept. Three fixed slots store prices, not the whole catalog. The catalog
is in flash on the targets. Prices >=1 USD have two decimal places; smaller
prices preserve up to eight decimal places, rounded, and never display a
positive quote as zero. An unrepresentably small positive price is rejected.
The selected mask accompanies the snapshot; changing the selection clears
cached prices and session before a new normal-priority request. Incomplete
results do not publish a mixed snapshot.

All 24 pair names and result keys were verified with the public Kraken ticker
endpoint on 2026-12-13. Host regression tests include high-bit selections,
SHIB/PEPE, partial results, bad masks, key mapping and the previous defaults.
Chromium mock API tests exercise the search, three-coin limit, independent
save and reload for RU, UK and EN. Physical display width, heap and live
network behavior must still be verified after target compilation.

No extra API key or helper service is required. The current implementation
does not support selecting more than three simultaneously or automatically
importing new Kraken listings. Older firmware cannot understand the added
mask bits; reset to legacy BTC/ETH/SOL choices before a downgrade if needed.

## Downgrade compatibility rehearsal

The archived RC7/RC8/RC9 currencyFromJson implementations were tested
against all 2324 valid selections. All three accept the seven original
BTC/ETH/SOL masks and the missing-field default. RC9 accepts the other
2317 selections. RC7 and RC8 reject them before modifying any of the
three currency fields. This can cause defaults on boot; it is not a
migration of the newer selection into an older firmware.

Before a planned downgrade from RC9, export a fresh private settings
backup. Pipe the exported document into the read-only
tools/check_crypto_downgrade.py checker in the QA branch. Exit 0 means
the old currency mask is compatible; 2 means select an old-compatible
mask in the RC9 Rates tab and save it before downgrade; 1 means invalid
input. The suggested legacy_mask preserves selected BTC/ETH/SOL bits,
or proposes 7 if none are selected. The checker never writes settings
or authorizes a downgrade. Retain the original RC9 settings separately
for eventual restoration. Emergency recovery is not blocked by this
advisory, and may require restoring rates choices manually afterward.
