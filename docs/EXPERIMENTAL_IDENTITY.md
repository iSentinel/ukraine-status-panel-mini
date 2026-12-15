# Distinguish experimental touch images

Stage 7 touch-enabled builds at fcfbcc3 were compiled with the same V1
variant as standard Main builds. Their ENV.txt, BUILD.log, ELF and hashes
distinguish them, but the embedded V1 descriptor alone does not. Keep those
images exclusively as development evidence; never include in a release.

Future explicitly enabled touch builds use the separate FW_VARIANT
pro-noshelly-touch or nmtv-noshelly-touch. Compile-time checks reject
unsupported boards, value 0, Shelly and NoPower combinations.
The standard C++ prefix admission, Python strict identity verifier and
qualification inventory reject these variants. For offline inspection only,
the Python verifier accepts --allow-experimental with an exact --variant.
No installation authorization or change to the disabled Web OTA route.

The old artifacts cannot be retroactively disambiguated by their descriptor.
This fix must be compiled on both classic ESP32 boards in a later pinned
source checkpoint. The active Stage 8 standard matrix is unchanged.
