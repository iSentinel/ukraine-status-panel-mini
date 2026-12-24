# Universal hardware qualification — evidence contract

Offline build, image audit and physical acceptance are separate gates.
tools/hardware_qualification.py validates local evidence completeness against
a specific audited standard image and source commit. It never flashes,
contacts a device or authorizes installation. Synthetic test receipts are
not evidence of physical behavior.

## Physical preparation

Identify the PCB and chip, physical and configured flash size, partition
layout and boot security settings. Obtain a full stock backup and verify its
length and SHA-256. Establish a tested recovery path on an appropriate lab
fixture before attempting an install. Do not change eFuses or use the device
as the sole source of official alerts. Factory and app images are distinct;
the factory image is not a Web OTA upload. Follow model-specific recovery
instructions; SDC2 and ordinary C2 have different wiring.

## Functional checks

For every standard variant record evidence of board identity, backup and
recovery, LCD, Wi-Fi reconnect, NTP, settings persistence, weather, priority
alert, stale alert and clear transitions, certificate validation, heap and
stack measurements, and reboot recovery. Also test the power schedule
except on NoPower, and Shelly voltage on Shelly builds. Validate night mode,
rotation and the optional currency screen when enabled. Keep official alert
channels independent. Exercise source failures with controlled fixtures,
not live emergency simulations.

Start during an alert (mandatory, owner's decision of 2026-12-23):
restart the panel while an alert for its place is already on, with every
optional source of the build switched on (for Ultra: monobank as the
bank). Read `/api/status` until every source has its first data and
record the time of each from the start, `miniAlertChecks`,
`miniAlertGoodChecks`, the worst alert lateness and the lowest heap.
Repeat once in the regional mode. A real alert is preferred; the test
alert counts only if the record shows that it sets the same `miniAlert`
state.

Sources that must have data, each only when it is switched on in the
settings of the tested panel and compiled into its build: weather, the
second city, air quality, the power schedule, the targets of a region,
exchange rates, crypto prices, fuel prices, the Formula 1 calendar, the
Shelly, and the first SvitloBot report. MQTT must be connected when a
broker is set. AIDA64 and MQTT widgets show what a computer or a broker
sends, so they are judged by their own documents (`AIDA64.md`,
`MQTT_WIDGET_ACCEPTANCE.md`), not by this check. A source may be recorded
as "legitimately unavailable" only with its error field as evidence that
the far side failed (for example HTTP 5xx, 429 or a file the collector
has not published); "no memory", an alert pause or an empty error do not
qualify.

Pass, on a normal home link: every such source has data within 10
minutes of the first valid alert answer; the check for new firmware comes
between 10 and 15 minutes after the start; `miniAlertGoodChecks` grows
at least once every 15 seconds on average and equals `miniAlertChecks`
unless the alert server itself failed; no screen of an available source
stays on "no data".

Why 10 minutes here and 30 in the host model: the model
(`tests/test_alert_feeds.cpp`, `testStartDuringAlert`, run by CI on every
change) gives 3 to 4 minutes on a normal link, and 10 minutes leaves room
for Wi-Fi, the clock and one failed request. Its 30 minute limit belongs
only to the degraded play, where every request takes its whole time limit
and a quarter of them fail; such a link is not a pass condition for
hardware. The model does not replace this check.

SvitloBot screen (on builds with the power screens, with SvitloBot
switched on): look at the screen on the panel itself and keep a photo of
each state that can be reached: power on with the start time, and on a
panel with a Shelly or a ping device also "no power" and the return of
power. Check that the colour band, the large digits and the line about
the service are whole and inside the card, that the length grows every
minute, and that a wrong channel key turns the bottom line to the warning
colour. Record `contstk` and `miniStackNow` from `/api/status` while the
screen is shown and compare them with the same panel on another screen.
The pictures of `tests/screens/` come from a stand-in of the display and
do not replace this check.

Record at least 24 hours of uninterrupted soak with no unexpected reboot,
watchdog reset or observed alert failure. Use timestamped logs and record
coverage; a missing alert event is not automatically a PASS. Review actual
heap/stack margins, latency, configuration and test conditions independently.
Touch-enabled builds require their separate experimental qualification;
they are not part of this standard receipt.

## Receipt format

JSON schema 1 includes board, variant, source (full Git commit), image_sha256
and checks. Each required check maps to an object with result "PASS",
file (a simple local filename) and sha256. The soak object contains seconds,
unexpected_reboots, watchdog_resets, alert_failures, file and sha256.
Use checks_for(variant) from the tool for the exact required keys. Evidence
files must be nonempty and match their digests. Do not store passwords,
network credentials or API keys in shared evidence.

Run the validator with --audit <matrix-audit.json> --receipt <receipt.json>
--evidence <local evidence directory>. EVIDENCE_COMPLETE means that the
declared record is complete and internally consistent. It does not prove
that measurements are genuine or grant permission to install. Independent
review, signed distribution and actual OTA activation/recovery qualification
remain separate release gates.

## Status

No physical receipts have been collected for the new boards. This contract
and its tests are preparatory work, not completed hardware qualification.

## Working directly from a release candidate

Use a new output directory. The command reconciles all 15 target
identifiers, application hashes, sizes and the source of the nested
audit against the reviewed inventory before writing pending forms.

    python3 tools/hardware_qualification.py --audit rc-evidence.json --drafts pending

Keep the original forms unchanged. Populate a separate copy with actual
measurements and evidence hashes. Null soak metrics mean unmeasured.
Review a completed record against the same bundle.

    python3 tools/hardware_qualification.py --audit rc-evidence.json \
      --receipt completed/esp8266.json --evidence evidence/esp8266

The original standalone matrix audit is still supported for review.
Generating a form is not evidence of a physical test.
