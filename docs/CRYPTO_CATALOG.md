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
