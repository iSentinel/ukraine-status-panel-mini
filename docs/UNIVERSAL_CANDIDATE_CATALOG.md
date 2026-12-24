# Offline universal development catalog

tools/universal_candidate_catalog.py re-audits the archived standard matrix
and produces universal-development-catalog.json, with actual BIN hashes,
byte counts and planned names for the five board families. It requires all
12 standard variants from one pinned source (the SDC2, C2 and NM-TV-154 have
no Shelly build since 0.6.1). The esp8266-full alias references the Shelly image; it
does not create another binary.

The reference version is a naming model, not a verification of the embedded
application version or a new release version. The planned names are not
download URLs. No files are copied into the production firmware directory.
The report is explicitly non-installable, and cannot overwrite an existing
report or be named latest.json.

The model_body_bytes field measures the compact board record before adding
the measurement itself. It is a serialized body estimate, not runtime heap
or TLS buffer qualification. Production distribution still requires signed
metadata, actual final-source images, loader and recovery qualification,
physical evidence, and a release workflow that recognizes each board.
The existing legacy release gate remains unchanged.

Initial real catalog: Stage 8 source 4b7f43d, 15 standard applications.
Stage 9 compile checks are a different source and must not be substituted
into this catalog. No publication, device access, or installation performed.
