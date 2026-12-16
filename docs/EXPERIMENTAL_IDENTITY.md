# Distinguish experimental touch images

Stage 7 touch-enabled builds at fcfbcc3 were compiled with the same V1
variant as standard Main builds. Their ENV.txt, BUILD.log, ELF and hashes
distinguish them, but the embedded V1 descriptor alone does not. Keep those
images exclusively as development evidence; never include in a release.

Future explicitly enabled touch builds use the separate FW_VARIANT
pro-noshelly-touch, nmtv-noshelly-touch or nmtv-nopower-touch. The last
one is the NM-TV touch build without the outage schedule: with touch and
the schedule its 1.5 MB program slot keeps less than the required 8 KB
free. Compile-time checks reject unsupported boards, value 0, Shelly, and
NoPower on any board except NM-TV.
The standard C++ prefix admission, Python strict identity verifier and
qualification inventory reject these variants. For offline inspection only,
the Python verifier accepts --allow-experimental with an exact --variant.
No installation authorization or change to the disabled Web OTA route.

The old artifacts cannot be retroactively disambiguated by their descriptor.
This fix must be compiled on both classic ESP32 boards in a later pinned
source checkpoint. The active Stage 8 standard matrix is unchanged.
