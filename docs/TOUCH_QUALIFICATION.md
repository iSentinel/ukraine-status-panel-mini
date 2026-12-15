# Stage 7: experimental touch input

Only classic ESP32 profiles Pro and NM-TV have USP_TOUCH_PIN (GPIO32).
The hardware handler remains disabled unless USP_ENABLE_EXPERIMENTAL_TOUCH
is explicitly defined. No setting or Web UI change yet.

- A short released touch advances one enabled screen.
- A long released touch (1–5 s after debounce) selects the first enabled
  screen; it never enables a disabled screen.
- Priority alert overrides all actions, including stale active alerts.
- The 20 ms sampler, 32-sample baseline, 60 ms debounce, 85/92% hysteresis
  and 250 ms gap reset are provisional. Invalid raw values reset sampling.
- Startup with a finger on the electrode cannot establish a reliable idle
  baseline from raw samples alone. Physical calibration is mandatory.
- Long synchronous network requests can cancel a gesture. Verify actual
  usability before enabling; do not queue a gesture across a long gap.
- AP and crash/recovery mode retain their existing display behavior.

Host: test_touch.cpp and existing rotation tests pass. Full 19-suite run
passes. Hardware, target compile with the opt-in flag, calibrated threshold,
false-trigger rate and long-alert use remain unqualified.

## Physical qualification

Identify board, preserve stock backup, establish recovery, then record idle
and touched raw values at boot, during Wi-Fi/TLS and with varied power
supplies. Test 100 short and 50 long touches per board, bounce, held-at-boot,
long network gaps, stale active alert, priority on/off, rotation with clock
removed, and 24h unattended operation. Require zero unintended actions during
priority alert or idle soak. Do not use touch to dismiss alarms or reset settings.
