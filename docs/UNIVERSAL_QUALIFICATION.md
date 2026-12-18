# Stage 8: universal development inventory

Five board profiles, three standard feature variants per board. A development
inventory is not a release manifest. tools/universal_inventory.py accepts
only an explicit full source ID and individual artifact directories with
SOURCE.txt, ENV.txt, VERIFY.json and firmware.bin. It independently verifies
the bytes and exact ESP32 descriptor and variant. For ESP8266 it checks
the existing eboot image structure and CRC only; provenance is a local build
receipt and not a cryptographic signature. Touch test environments are not
standard variants. Every entry and the report have install_authorized=false.
An unbuilt variant is not advertised. Output is restricted to the filename
universal-qualification.json and cannot overwrite an existing report.

Initial report from Stage 6: three standard Main images with exact identity
on source a9e3e3f82f6661e6e69705bf148e4d5aefa8801e20626dcfaaf487c44bc6f814.
Their environment names are confirmed by archived build logs. Other twelve
entries remain NOT_BUILT for that source. Released 0.5.4 images are not
mixed into a different source checkpoint.

## Compatibility budget

Production latest.json 0.5.4: 1282 bytes, six variants plus one legacy alias.
A model adding nine new variants (same simple name/size/hash fields) is
2872 bytes pretty-printed or 2299 bytes compact. Both exceed the initial
2048-byte receive buffer. nextRx() grows to 8192 then 16384 only when
recordTooLarge is reported; actual body/TLS/JSON memory behavior on old
ESP8266 and SDC2 must be qualified. These sizes are a model, not a measured
live request. Keep the existing production manifest untouched. Prefer
a versioned per-board manifest in future clients; preserve legacy URLs and
aliases. Do not publish any development or touch-test images there.

## Remaining gates

Build the 12 standard variants from one pinned source (the SDC2, C2 and
NM-TV-154 have no Shelly build since 0.6.1, see RETIRED_BUILDS in
tools/check_release_dir.py), batch by chip to
reuse the SDK, preserve exact environment and source receipts. Distinguish
offline verification from hardware qualification. Confirm recovery, TLS,
heap/stack, alert behavior, LCD and button operation on each physical board.
No release authorization is granted by this tool.

## Older release candidates

These tools (inventory, audit, catalog, asset plan, RC packaging, RC
bundle audit and hardware receipts) know only the current set of 12
builds (the NM-TV-154 Shelly build is also retired from 0.6.1). A release candidate made before 0.6.1 (0.6.0-rcN, with 15 builds
including the SDC2 and C2 Shelly builds) is refused with an error instead
of being checked against an incomplete set. Check the files of such a
candidate with tools/check_app.py: its list tools/known_apps.json keeps
their SHA-256 (see docs/HOST_VERIFICATION.md). The reference version of the
catalog and the asset plan only sets the planned file names; the set of
builds is always the current one.
