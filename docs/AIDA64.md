# AIDA64 RemoteSensor on Ultra

The next 24-hour Ultra candidate should include -DUSP_MINI_AIDA64=1.
Normal builds omit the client and its web controls. A new configuration
leaves monitoring off until the owner enables it.

## Setup

1. Enable RemoteSensor on the PC. Use a trusted LAN since the stream is plain HTTP.
2. Configure Page0 with text labels CPU_LOAD (%), CPU_TEMP (°C), CPU_POWER (W),
   RAM_LOAD (%), SSD_TEMP (°C), NET_RX (KB/s) and NET_TX (KB/s).
3. On the WiFi tab enable AIDA64 RemoteSensor, enter the PC's IPv4 address
   and TCP port (default 8080), then use Save settings.
4. Open Status and check the readings. Missing sensors are omitted. A stale
   stream stops showing values after 15 seconds. The LCD page joins the end
   of the rotation automatically while readings are fresh. The saved screen
   order stays unchanged. Missing readings show a dash. Zero remains visible.
   An alert with priority enabled takes over the display immediately.

## Acceptance for the next Ultra soak

Check that the built image contains the enabled controls. Verify that a reboot
retains the endpoint and that an invalid update leaves all settings unchanged. Check that the LCD
page appears, updates individual readings and yields to a priority alert.
Compare Status with the PC under idle and load. Interrupt RemoteSensor and
restart it. Confirm stale values disappear, retries back off and fresh frames
return without a cube reset. Disable the client and verify frame counts stop.

During 24 hours sample /api/status alongside alert timing, heap, largest free
block, uptime and resets. Track miniAida64Connected, miniAida64Fresh,
miniAida64Frames, miniAida64Retries, miniAida64AgeMs, miniAida64ServiceMaxMs
and miniAida64HeapMin. Age and heap minimum use UINT32_MAX before measurement.
The miniAida64Mask bits 0 through 6 follow the label order above. Only valid,
fresh values are emitted. Divide fields ending in 100 by 100 for display.
