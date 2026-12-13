# Stage 6: non-activating ESP32 staging prototype

BoardImageStaging.h accepts one declared-size byte stream, buffers only the
352-byte prefix and a 32-byte expected digest, checks board identity before
calling begin(), and fails closed on extra/missing bytes, repeated start,
backend errors or abort. Full request admission is required before finish().
The backend interface intentionally has no activation method.

BoardOtaEsp32.h checks physical and configured flash capacity, exactly two
OTA slots at the expected offsets, FS and OTA-data geometry, and that the
running slot is also selected for boot. It uses sequential erase/write,
esp_ota_end() for SDK image validation, then hashes the declared number of
bytes read back with esp_partition_read() in 256-byte blocks.

Important: the IDF implementation of esp_ota_begin() can invalidate inactive
OTA metadata when rollback is enabled. Staging destroys the previous inactive
image; it is not a harmless probe. The current boot selection is checked but
power-fail and rollback guarantees require hardware testing. No call to
esp_ota_set_boot_partition() is present. No URL or Web UI enables this adapter.

Expected SHA-256 must come from a separately authenticated admission source.
The app descriptor and image SHA-256 alone are NOT authenticity. Do not accept
a digest supplied solely by the multipart client as proof of origin.
No key management, release signing, full request admission or activation
transaction is implemented in this stage.

Host test: 1036 cases using a mock backend, including every split/truncation.
Mock readback is an interface test, not a real cryptographic or flash test.
The ESP-IDF adapter requires target compilation and physical qualification.
Do not expose the route until all gates pass; existing experimental board
Web OTA block is unchanged. No hardware writes are performed by tests.

## Exact partition admission and common policy

The development backend now receives the same board policy that passed
prefix admission; it no longer accepts a second independent policy at
construction. It checks the compiled board name and the known chip,
flash capacity and slot geometry. The device partition iterator must
report exactly the five expected entries, including NVS, each with the
expected type, subtype, name, offset and size. Extra, duplicate, missing,
encrypted or read-only entries are rejected. Physical and configured flash
checks, current running/boot partition checks and inactive target selection
remain mandatory. No activation route or automatic retry was added.

Host tests exercise 172 layout cases and 1037 staging cases. This is not
proof of an actual device's layout or authorization. Target compilation
and physical admission/recovery checks are still required.
