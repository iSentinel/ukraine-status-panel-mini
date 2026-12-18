# Universal development asset plan

tools/universal_asset_plan.py re-audits a complete standard matrix from one
source and produces universal-development-assets.json. The proposed minimum
distribution set consists of 12 application binaries (three legacy ESP8266
and nine ESP32, as the SDC2, C2 and NM-TV-154 have no Shelly build since
0.6.1) and four
Main factory images (one per ESP32 board profile).
The ESP8266 compatibility alias remains metadata-only, not another binary.

Every asset records its role, archived member, variant, planned name, actual
byte count and SHA-256. Only Main factory images are proposed; other factory
variants remain archived evidence. Experimental Touch images are excluded.
Factory images are serial-install artifacts, never app OTA payloads.
The reference version models names; it is not a new firmware version.

The plan is metadata only and cannot be written as latest.json or overwrite
an existing plan. It grants no installation or release authorization and
does not copy, rename, upload or flash binaries. Legacy loader qualification,
trusted metadata, hardware/recovery qualification and release workflow
review are separate gates. No public release files were changed.

The initial plan was generated from the Stage 8 matrix (4b7f43d): 19 assets,
26552592 bytes. Regenerate for Stage 10 only after its independent full
audit. Never mix Stage 8, Stage 9 and Stage 10 images in one release set.
