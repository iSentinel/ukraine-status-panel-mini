# Unique network hostname — 0.6.0-rc6

The automatic hostname is usp-mini- followed by all twelve lowercase hex
digits of the station Wi-Fi MAC. No MAC separators, IP address or random
boot identifier are used. DHCP, mDNS, Host-header validation, boot display
and the status/UI use the same resolved hostname. Setup AP SSID is unchanged.

An empty saved hostname, usp-mini, or an existing usp-mini-<12 hex digits>
name selects automatic mode. Restoring a backup from another unit therefore
cannot copy its automatic identity. A valid explicitly chosen custom label
is preserved (manual names must be unique by operator choice). DNS label
validation rejects spaces, dots, non-ASCII, leading/trailing hyphens and
lengths over 31 (the ESP32 Arduino network manager stores a 32-byte
NUL-terminated hostname). Invalid old saved names use the automatic name. If hardware
MAC retrieval fails, log the failure and use usp-mini as a recovery fallback;
uniqueness is then not guaranteed. No settings write is needed at boot.

RC4 live panel: manually saved the generated hostname via a single normal
configuration transaction and rebooted. Private full configuration backup
was verified, and before/after settings match except hostname. The new
Host header returned HTTP 200; old name returned HTTP 403. A multicast
mDNS reply returned the panel IPv4. This is RC4 configuration evidence,
not live RC6 firmware qualification. The planned restart interrupted the
prior RC4 continuous soak and must be excluded from any continuous PASS.
