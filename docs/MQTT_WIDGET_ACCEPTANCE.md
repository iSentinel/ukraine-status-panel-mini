# MQTT widget acceptance (issue #108)

Use a dedicated Ultra or Pro test panel, a local test broker and a unique
topic such as `usp-test/ultra-qa`. Do not run this test on a production
display or while its long-running acceptance observation is in progress.
The runner sends synthetic test widgets, not live UPS / server readings.

## Offline plan and tests

```sh
python3 tools/mqtt_widget_acceptance.py
python3 tests/test_mqtt_widget_acceptance.py
```

No network, broker or device is needed for these commands. The unit tests
exercise the orchestration using simulated receipts, not the firmware's
MQTT parser. The existing C++ tests continue to cover packet parsing and
session behaviour.

## Real broker and panel

1. Start a **separate test broker** on your LAN. Install the Python
   MQTT client into a virtual environment (`paho-mqtt>=2,<3`).
2. Make a temporary panel account with read access to the exact test topic
   and a test publisher account with write-only access to that topic. Keep
   the panel's normal availability/state write ACLs as in
   [MQTT_HOME_ASSISTANT.md](MQTT_HOME_ASSISTANT.md). Do not grant wildcard
   write or command access to the test publisher.
3. On the dedicated device, enable MQTT and the Home server screen and
   select the test broker/topic. Disable other publishers, including Home
   Assistant automations, for that topic. Wait for an empty widget and
   subscription status `on`. Record the actual firmware identity and BIN
   digest in the test notes.
4. Supply broker credentials via the environment
   (`USP_TEST_MQTT_USER`, `USP_TEST_MQTT_PASSWORD`), and the web password
   if used via `USP_TEST_WEB_PASSWORD`. Do not put passwords into
   commands, logs, code or screenshots. The network is plaintext, as
   the current panel configuration expects; use only a trusted
   isolated network.
5. Run, replacing the variables with the test fixture's actual values:

```sh
python3 tools/mqtt_widget_acceptance.py --run \
  --panel "$TEST_PANEL_IP" --broker "$TEST_BROKER_IP" \
  --topic usp-test/ultra-qa --variant "$VARIANT" \
  --version "$VERSION" --build "$FULL_CLEAN_COMMIT"
```

The default broker port is 1883; use `--port` for a different port.
The runner verifies the panel identity, the configured broker and topic,
subscription, screen switch and absence of existing values. It stops
when an alert is observed, the panel is unhealthy, another publication
appears or the expected response does not arrive. All panel HTTP calls
are GET, and all MQTT publishes go to the single non-command test topic
with retain disabled. It does not change broker or panel configuration.

| Test | Required evidence |
|---|---|
| Climate | decimal formatting, correct UTF-8 unit and null preserved |
| UPS | battery warning colour, expected rendered value |
| Malformed JSON | rejection, previous complete widget intact |
| Missing v | rejection, previous complete widget intact |
| 600-byte payload | bounded rejection, no connection break or state replacement |
| Server recovery | four items, text, null and status colour after rejections |
| TTL expiry | fresh short-lived widget then absence, not premature loss |

Each test requires a new panel receive counter and reads the actual
widget representation from `/api/widgets`. The script stops on the
first failure. On failure any accepted synthetic widget expires after
its TTL (at most 60 seconds) unless an unrelated sender updates it.
Exit 0 is a completed script gate, not a production/release approval.

## Separate acceptance cases

The script intentionally does not stop/reconfigure a broker, retain
messages, trigger test alerts, or write commands. For these tests,
use the same isolated fixture and record the exact candidate build:

- Publish a retained snapshot while the panel is disconnected, before
  the panel reconnects. Confirm that it is rejected as an old retained
  message and the next non-retained snapshot is accepted. Remove the
  retained test message on that exact topic after the run.
- Stop and restore only the **test** broker. Compare state, availability,
  reconnect counters and fresh widget receipt against the documented
  backoff. Do not restart a shared service.
- Verify that the panel's alert rendering takes priority over widget
  rendering using its documented test alert in a separate authorized
  run. No message from the script simulates a real emergency.
- Run a matched 24-hour normal/slow-network candidate observation:
  measure alert good-check deltas, lateness, min heap, block and stack,
  MQTT connect count and received count. A short script PASS does not
  establish memory reserve or 24-hour stability.
- Verify Home Assistant discovery and command restrictions separately.
  Test output is not proof that an actual display rendered every pixel.

For integrations, use one exact topic per panel and one owner-approved
publisher: HA climate/CO2, UPS battery/runtime/load, Proxmox guest counts,
ServerLab RAID/backup state. Use JSON `null` for unavailable data, never
a made-up zero; publish before TTL runs out, with no retained snapshot
and within the firmware's 512-byte/4-item limit. Do not treat these
values as an official alert channel.

## Cleanup

Restore the dedicated panel's original settings manually, when approved
and after saving the evidence. Do not clear production topics or change
a production ACL. No live run is implied by adding this tool to CI.
