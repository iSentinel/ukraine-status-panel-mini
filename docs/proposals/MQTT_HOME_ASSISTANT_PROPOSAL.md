# MQTT / Home Assistant integration proposal

> **Status: idea, not planned.** Kept for reference after the owner review of the 2026-12-15 audit. Nothing here is a commitment or confirmed support. Work starts only as a separate, agreed task. See the [proposals index](README.md).

**Update 2026-12-17:** the first step (panel -> broker: state, availability, Home Assistant discovery; MQTT-01, MQTT-02 and MQTT-04 in part) is implemented, see [MQTT_HOME_ASSISTANT.md](../MQTT_HOME_ASSISTANT.md). Screens with Home Assistant data (MQTT-03), commands, TLS and the device measurements of section 9 are not done.

Companion to [architecture and UX audit](../REVIEW_ARCHITECTURE_UX_ROADMAP_20261215.md), F09. The version labels in this document (0.6.2, 0.7.x) are historical, from the original review, and are not binding; the agreed order is in [ROADMAP.md](../../ROADMAP.md). This document specifies a proposed design, not an implemented or tested firmware feature.

## 1. Goals and non-goals

- HA can publish selected sensor/entity values to generic panel pages via a local MQTT broker (Mosquitto or compatible).
- The panel can publish sanitized operational status and optionally register HA MQTT Discovery entities.
- MQTT is optional, disabled by default, and compiled out in resource-constrained variants when needed. A panel without a broker or HA remains a standalone panel. Native alert/weather/power providers continue independently.
- No mandatory HA addon, external helper, internet MQTT broker, or cloud service. HA templates/automations are sufficient. HA discovery registers **panel** entities in HA; it does not automatically enumerate HA entities on the panel.
- No arbitrary commands, remote code, HTML, firmware update, reset, settings overwrite, or disabling native alerts via MQTT. Optional brightness/page selection is a later, separately reviewed, explicit opt-in.
- Do not trust HA data as an official alert source, or substitute it for an independent medical, power or other safety monitor.

## 2. Architecture and integration seams

    Sensors / Shelly / UPS / inverter / Proxmox
                      |
               Home Assistant
          entities -> template -> MQTT publish
                      |
              local MQTT broker
             /                  \
       USP Mini ESP8266     USP Mini ESP32
       generic screens      generic screens
             \                  /
             status / availability / discovery
                      |
               Home Assistant

HA owns entity mapping, unit conversion and complex calculations. Panel consumes a small versioned payload rather than implementing separate API parsers per device. The same firmware works with other MQTT publishers.

Proposed new files (names illustrative, not existing files):
- MiniMqtt.h/.cpp: bounded connection state machine, subscription, publish queue, diagnostics.
- MiniMqttPayload.h: pure parser/validation, fixed-capacity snapshot, TTL rules, host testable.
- MiniWidget.h: data model, template selection and revision key.
- Settings.cpp and WebPortal.cpp: validated opt-in config and sanitized status; Web UI generated asset rebuilt by existing gzip tooling.
- MiniMode.cpp: integrate widget pages into existing screen order and dirty redraw; no second renderer or framebuffer.
- platformio.ini / BoardTarget.h: optional compile-time MQTT capability and explicit profile/build metadata.
- tests/test_mqtt_payload.cpp, tests/test_mqtt_policy.cpp, HA example YAML and protocol fixture tests.

Candidate transport: PubSubClient or a comparably small MQTT 3.1.1 client with fixed packet budget. Verify library footprint, supported QoS and ability to bound synchronous DNS/TCP/CONNECT/read/write before selection. A socket read timeout does NOT guarantee a bounded end-to-end connection. In particular PubSubClient defaults are not acceptable without measurement; its publish path is QoS 0, even when subscribing at QoS 1. If it cannot meet scheduling and memory gates, choose a different bounded client or defer ESP8266 support; do not weaken TLS or alert guards. Do not add an RTOS/task dependency to ESP8266.

Connection state: Disabled -> WaitingNetwork -> Backoff -> Connecting -> Subscribing -> Online. Connection attempts are one bounded step, never a blocking retry loop. MQTT service is low priority behind native alerts and native network admission; process only a small fixed batch of packets per iteration, coalesce pending display snapshots and telemetry, cap queue and processing time. No reconnect or heavy discovery burst during active/unknown alert or insufficient heap/stack. A due native alert always wins before starting optional work. On memory pressure, defer MQTT or disconnect it with a controlled retry. Exponential backoff with bounded jitter (proposal: 2–60 seconds), keepalive initially 30 seconds, no tight loops. Reconnect when IP/settings change; resubscribe exact allowed topics. Measure DNS, connect, CONNACK, partial frames, publish and disconnect separately, including broker blackholes and slow peers. Keep native Wi-Fi reconnect ownership.

## 3. Proposed MQTT protocol v1

Use a unique stable panel ID (not mutable DHCP hostname; e.g. full station MAC with board prefix), configurable base topic such as usp-mini/livingroom. Broker client ID must be unique per panel. ASCII topic segments limited to safe letters, digits, dash and underscore, slash as separator; no + or # in configured topic. No anonymous broker access in the recommended setup.

| Topic relative to base | Direction | Retain | QoS policy |
|---|---|---|---|
| screen/1 .. screen/N | HA -> panel | Optional, with timestamp | Publish QoS 1; subscribe up to 1 |
| availability | Panel -> HA | Yes | LWT offline; online on successful session; use supported publish QoS |
| state | Panel -> HA | Optional; never treat retained as live without availability/age | QoS 0 sufficient for periodic snapshot |
| diagnostics | Panel -> HA | No | QoS 0; on demand locally or infrequent |
| cmd/brightness | HA -> panel (later, opt-in) | No | QoS 0/1, idempotent |
| cmd/screen | HA -> panel (later, opt-in) | No | QoS 0/1, idempotent |

Discovery config topics use the configured HA discovery prefix (default homeassistant), e.g. homeassistant/sensor/<stable-id>/heap/config. Exact topics and ACL generated from one validated base. Do not subscribe broadly to homeassistant/# or other panels. Discovery is optional; no broad wildcard subscriptions. On clean disconnect publish offline if possible; LWT covers unexpected loss after broker detects it. Publish online and fresh state after reconnect. LWT alone does not establish data freshness; every value has its own age/validity.

### Widget snapshot example

Topic: usp-mini/livingroom/screen/1

```json
{
  "schema": 1,
  "ts": 1797350400,
  "ttl": 120,
  "title": "UPS APC",
  "layout": "battery",
  "items": [
    {"name": "Battery", "v": 92, "u": "%"},
    {"name": "Runtime", "v": 102, "u": "min"},
    {"name": "Load", "v": 28, "u": "%"}
  ]
}
```

Timestamp is illustrative Unix UTC seconds; real publisher supplies source observation time, not a fixed value. Each topic is a complete snapshot: validate into a temporary fixed-size representation, then replace atomically; invalid packets do not partially modify the display or refresh its freshness.

- schema must be supported integer; ts positive integral UTC epoch seconds, ttl positive bounded integer seconds (proposed 10–3600), layout enum (single, rows, grid, battery, bars).
- Title/name/unit/text lengths capped in UTF-8 **bytes** as well as glyphs; reject invalid UTF-8 and control characters, no arbitrary markup. Use existing fonts, localized panel chrome and supported glyphs; text truncation only at valid character boundaries.
- v is finite number within defined magnitude/precision, bounded string, or null (unavailable). Optional icon/color/status from fixed allowlists; optional min/max only for numeric gauges, require finite min < max. Unknown fields may be ignored only within the packet budget; unsupported schema or incompatible types reject.
- No arbitrary URLs, image downloads, expressions, commands or script execution. No dynamic unbounded object trees. Strict depth, size, count and range limits; reject oversize **before** allocating/parsing; account for MQTT topic/header bytes as well as JSON. If the library allocates based on incoming length, validate its implementation or select another.
- For retained replay, use trusted current wall clock to check source ts + ttl; reject implausible future times (proposed 30 s skew tolerance). Without synchronized time, do not present a retained or unverifiable sample as fresh. Derive remaining validity from trusted wall time then enforce monotonic expiry, re-evaluate on clock changes. Do not extend TTL for identical replay, out-of-order older data or duplicate deliveries. New observations after source restart use timestamp ordering; define handling for equal timestamps. Mixed sensor-age snapshots use oldest valid sample or per-item ages, and null for unavailable values. HA publishing heartbeat must not pretend that an unavailable/stale source generated a new measurement.
- Broker offline != all sensors offline; distinguish MQTT connectivity, individual widget expiry and source health. Render last valid data as STALE or hide per user choice; never show unknown as zero. Missing data must not create a misleading ON/OFF state.

### Proposed initial budgets (not measured)

| Budget | ESP8266 | ESP32 / SDC2 / C2 / NM-TV / Pro |
|---|---:|---:|
| Enabled default | No | No |
| Custom pages | 1–2 | 4 initially, up to 8 after proof |
| Items per page | <=4 | <=6 |
| Maximum complete MQTT packet (incl. overhead) | 512 B | 1024 B |
| Title / label / unit | 32 / 24 / 12 UTF-8 bytes | Same initially |
| Snapshot input | Fixed cap, no unbounded queue | Fixed cap, no unbounded queue |
| Display refresh | On change, coalesced; proposed max 1/s | Same initially |
| Status heartbeat | 60 s or meaningful change, rate limited | Same initially |
| MQTT over TLS | Only after measured feasibility | Evaluate first on ESP32 |

The total packet budget overrides per-field maxima. Discovery payloads may need a separate bounded outbound strategy; if a valid config cannot fit, publish fewer entities or defer discovery for that profile, not enlarge all buffers without measurement. MQTT off must not reserve large runtime buffers; a compiled-out build should show zero MQTT code/data delta except explicitly reviewed shared metadata. Preserve existing slot/heap/stack guards. Do not confuse ESP32 family members: C2/SDC2 and constrained NM-TV require their own measurements.

## 4. Supported use cases and display templates

| HA data source | Example content | Template |
|---|---|---|
| APC UPS, EcoFlow, Bluetti | charge %, remaining runtime, input/output power, load | Battery / rows |
| Deye, Victron, solar inverter | PV, home consumption, grid, battery SOC | 2x2 grid |
| Shelly / smart meter | voltage, power, energy, three phases | Rows / bars |
| Zigbee sensors | temperature, humidity, battery | Single / rows |
| Refrigerator | temperature, door, humidity, battery | Single / rows |
| Proxmox / servers | CPU, RAM, storage, VM/LXC health | Bars |
| Mains observation | actual state, confidence, duration | Single / rows |
| Smart home | door, leak, selected device state | Rows |

Generic renderer: 240x240, header y=0–27, content y=28–198, dedicated native alert footer y=199–239. Same screen ordering and alert override as existing pages. The MQTT connection badge belongs in content/header, never instead of alert footer. Show number + unit, label + icon/text, stale age, and bounded progress bars. No color-only meaning, no misleading medical thresholds: a refrigerator range must be configured by owner/HA for the specific product; panel not primary alarm. For power evidence mark HA as a separate source, with timestamp and confidence, not silently replace direct Shelly/ping observations. No invented history for missing samples.

Conceptual wireframes (not device screenshots):

    UPS APC 1400              HA
          [ BATTERY 92% ]
       Runtime  1h 42m
       Load          28%
       Voltage       231 V
       Sample age      8 s
    -------------------------
        Native alert footer

    ENERGY                    HA
       PV 2.4 kW | Home 0.8 kW
      Grid 0.0 kW| Battery 84%
          Source / age
    -------------------------
        Native alert footer

    FRIDGE                    HA
            +4.2 C
       Door          Closed
       Humidity         42%
       Sensor battery   96%
       Age / configured state
    -------------------------
        Native alert footer

    PROXMOX                  HA
       CPU      [##------] 24%
       RAM      [#####---] 62%
       Storage  [####----] 48%
       VM/LXC         12 / 12
       Age / connectivity
    -------------------------
        Native alert footer

Add settings to allow page enable, title, layout, fixed 1–2/4–8 slot count as supported, rotation position and stale behavior. Do not force new page into rotation when disabled or no valid config. Host-side rendering fixtures for long UA/RU/EN, negative values, 6 rows, missing/stale data, full alert, frame alert, unknown, user-requested page, brightness/night mode.

## 5. Web UI / configuration

Add an optional MQTT / Home Assistant section under Data/Integrations (or dedicated menu while keeping audit navigation compact). Fields:
- Enable, broker IPv4/hostname, port (1883 plain LAN; 8883 typical TLS only if supported), transport mode.
- Username, password (write-only, unchanged indicator, explicit clear); stable client ID; base topic and discovery toggle.
- Page slots, template selection, stale behavior, opt-in telemetry and optional later control permissions.
- Connection test as bounded asynchronous diagnostic, last error and reconnect time, subscribed topics, packet counts/dropped/invalid/oversize/stale counts, last successful message time.
- Show feature capability when not compiled, never offer unsupported TLS/discovery options.
- A copyable HA automation example with placeholders and exact selected topic, no password included. Display preview in browser from example data.
- Persist with existing validated transaction, backward-compatible defaults; no flash writes on telemetry. Redact broker password from normal status/config and diagnostics; include only in explicitly confirmed full secret backup according to existing secret-export policy. No automatic migration to an open broker. UA/RU/EN labels, mobile and keyboard accessibility.

## 6. Home Assistant configuration example

Use HA MQTT integration with an authenticated local broker. HA publishes selected entity states via MQTT publish action (no add-on specific API required). Replace example entity IDs with actual entities. The example uses oldest selected entity's last_updated as a conservative snapshot timestamp and refuses to refresh it on heartbeat alone. Adapt to each integration's real measurement timestamp/availability semantics; last_updated is HA state metadata, not universally a physical sample timestamp. This example is a proposed configuration, not tested on the user's HA.

```yaml
alias: USP Mini - UPS widget
mode: single
triggers:
  - trigger: state
    entity_id:
      - sensor.ups_battery
      - sensor.ups_runtime_minutes
      - sensor.ups_load
  - trigger: time_pattern
    minutes: "/1"
actions:
  - action: mqtt.publish
    data:
      topic: usp-mini/livingroom/screen/1
      qos: 1
      retain: true
      payload: >-
        {% set b = states('sensor.ups_battery') | float(none) %}
        {% set r = states('sensor.ups_runtime_minutes') | float(none) %}
        {% set l = states('sensor.ups_load') | float(none) %}
        {% set times = [
          as_timestamp(states.sensor.ups_battery.last_updated, 0)
            if states.sensor.ups_battery is defined else 0,
          as_timestamp(states.sensor.ups_runtime_minutes.last_updated, 0)
            if states.sensor.ups_runtime_minutes is defined else 0,
          as_timestamp(states.sensor.ups_load.last_updated, 0)
            if states.sensor.ups_load is defined else 0] %}
        {{ {'schema': 1, 'ts': (times | min | int),
            'ttl': 120, 'title': 'UPS APC', 'layout': 'battery',
            'items': [
              {'name': 'Battery', 'v': b, 'u': '%'},
              {'name': 'Runtime', 'v': r, 'u': 'min'},
              {'name': 'Load', 'v': l, 'u': '%'}]} | to_json }}
```

Production HA template should handle missing entities, source-specific sampling interval, source availability and unit validation; do not fabricate timestamps or force zero. If entities only update on state change, use the integration's actual observation time or explicitly label values as last reported; set an honest TTL. One expired sensor may conservatively stale the whole snapshot in v1; optional per-item ages can be a v2 extension. Avoid flooding on fast sensors (coalesce to at most one snapshot per second; periodic publish sufficient for slow sensors). QoS 1 and retained data are optional publisher choices; panel deduplicates.

## 7. Outbound telemetry and HA discovery

Publish compact state JSON (illustrative, no actual device data):

```json
{"schema":1,"fw":"0.6.2","uptime":86400,"rssi":-52,"heap":29000,"low_heap":7264,"alert":"clear","alert_late_ms":120,"safe":false,"screen":"clock"}
```

Recommended HA entities: firmware version, board/variant (device metadata), RSSI dBm, free/minimum heap bytes, uptime seconds, native alert state (informational only), alert polling lateness ms, safe mode binary sensor, current screen, panel availability. Optional MQTT connection/invalid-message counters in diagnostics. Publish only fields that actually exist on the build; unknown values remain null/unavailable. No location, Wi-Fi credentials, SvitloBot key, MQTT credentials or raw alert target details in telemetry/discovery.

Discovery example (one sensor; stable IDs and MQTT topic must match panel configuration):

```json
{
  "name": "Free heap",
  "unique_id": "usp_ultra_0200004d5e6f_heap",
  "state_topic": "usp-mini/livingroom/state",
  "value_template": "{{ value_json.heap }}",
  "unit_of_measurement": "B",
  "availability_topic": "usp-mini/livingroom/availability",
  "device": {
    "identifiers": ["usp_ultra_0200004d5e6f"],
    "name": "USP Mini",
    "model": "SmallTV Ultra"
  }
}
```

Publish discovery config retained only for supported entities (e.g. homeassistant/sensor/usp_ultra_0200004d5e6f/heap/config); rate-limit registration, republish after reconnect/HA birth if enabled, remove stale config by retained empty payload when deliberately disabling/removing discovery and broker reachable. Do not rely on a retained online message forever: use LWT and freshness/expiry for telemetry, validate HA restart behavior. Prefer HA's native MQTT sensor expiry configuration where appropriate. Discovery should not consume all ESP8266 packet/heap headroom; feature gate and stage registration.

## 8. Security and local broker ACL

- Local trusted isolated LAN/VLAN only for plaintext MQTT. Port 1883 does not encrypt credentials or data; no WAN exposure, no anonymous access, no shared HA admin credential on a panel. Where transport TLS is implemented, validate broker hostname/certificate; no insecure fallback. Plaintext may remain explicit local-only option if TLS cannot fit.
- Each panel uses a unique credential and least-privilege broker ACL. Conceptual Mosquitto ACL (adjust stable ID, topic prefix and enabled features):

```text
user usp_livingroom
topic read usp-mini/livingroom/screen/#
topic write usp-mini/livingroom/availability
topic write usp-mini/livingroom/state
topic write usp-mini/livingroom/diagnostics
topic write homeassistant/sensor/usp_ultra_0200004d5e6f/+/config
topic write homeassistant/binary_sensor/usp_ultra_0200004d5e6f/+/config
```

HA publisher credential can write allowed screen topics and read panel state/discovery; panel cannot write another panel's data or subscribe to other devices. Tighten wildcard slots to exact topics when feasible. If HA birth handling enabled, grant only read of configured birth topic. No commands ACL by default. Later brightness/screen controls validate range/capability and require explicit opt-in; never retained commands or effect on native alert priority. Prevent stale command replay; do not expose OTA/reset/alert disable/settings through MQTT. Broker credentials and topics should not leak into exported diagnostics.

## 9. Implementation stages / acceptance gates

| ID | Milestone (historical label, not binding) | Deliverable |
|---|---|---|
| MQTT-01 | 0.6.2 feasibility | Prototype bounded client, offline/default-off behavior, broker failure/reconnect, resource baseline per board |
| MQTT-02 | 0.6.2 | Validated settings, UI section, feature flag, connection diagnostics |
| MQTT-03 | 0.6.2 | Versioned payload, TTL/stale rules, generic rows/grid/battery/bars pages; HA examples |
| MQTT-04 | 0.6.2 if resources permit | Compact telemetry, LWT and optional HA Discovery |
| MQTT-05 | 0.7.x optional | Explicitly enabled brightness/page commands, security tests |
| MQTT-06 | 0.7.x optional | More pages, graphs/history, per-item age, ESP32-first extended widgets |
| MQTT-07 | Every stage / before release | Exact-image measurements, test matrix, 24h soak, documentation |

Release blockers:
1. Native alerts must remain independently configured/received and rendered. No change to native alert schedule or guard thresholds. Test all MQTT pages during real source-state fixtures (clear, active, unknown, test); official warning channels independent.
2. Baseline vs compiled-out, compiled-in disabled, connected idle, sustained messages, reconnect storm and broker loss. Measure Flash/IRAM/static RAM, free/low heap, max contiguous block, stack minima, DNS/connection/read/publish delays; retain existing hard slot reserve >=8192 B, review warnings below 32768 B, preserve WifiReserve/TlsGate. No universal runtime heap claim before measurements.
3. Run existing host and variant CI; add parser fixtures (oversize, malformed JSON, depth, invalid UTF-8, wrong schema, invalid value/TTL/timestamp, null, duplicate/out-of-order, time not synced, expiry, retain after reboot, invalid commands); bounded memory and queue stress. Include maximum legal packet incl. topic/QoS header.
4. Broker with bad credentials, wrong DNS/IP, blackhole, partial MQTT frame, reboot, Wi-Fi drop/reconnect, duplicate client ID, subscription denial, broker restart, HA restart, retained stale snapshot, availability LWT and HA discovery cleanup. No tight retry, no crash, no false freshness, no cross-panel traffic.
5. Compare exact candidate with baseline using 31-minute normal/slow/bad network runs per supported tested profile, all optional screens as feasible, MQTT stress and Web UI. Existing alert lateness <=22000 ms gate, complete source/attempt/success evidence, no restart/Safe Mode. If no physical device evidence, state NOT RUN; do not claim an untested board is qualified.
6. Continuous >=24h soak on exact candidate, including planned broker outages/restarts and recovery. Record low-water marks, skipped TLS, MQTT disconnect/reconnect stats, source age and latency; no unexplained drift or reset. ESP8266 is the strictest initial budget, ESP32 test separately. No release if MQTT compromises native operation; feature remains compile-disabled/test-only until qualified.
7. Documentation: install/configuration, HA YAML sample, broker ACL, protocol version, variant capability table, supported limitations, migration and removal, sanitized diagnostics. No external service required when MQTT disabled. Publish only tested artifact bytes, no automatic OTA.

## References for implementation

- [Home Assistant MQTT integration](https://www.home-assistant.io/integrations/mqtt/) (publish action, MQTT Discovery, availability).
- [HA automation actions](https://www.home-assistant.io/docs/automation/action/), [templating](https://www.home-assistant.io/docs/configuration/templating/).
- [PubSubClient candidate API](https://pubsubclient.knolleary.net/api) (buffer/timeout and supported operations).
- [Mosquitto configuration / ACL](https://mosquitto.org/man/mosquitto-conf-5.html).
- [Existing project audit](../REVIEW_ARCHITECTURE_UX_ROADMAP_20261215.md) and current native scheduling, memory and screen modules. Verify library versions and APIs at implementation time; documentation examples above are not executed tests.

Status: PROPOSED; implementation, compile results, resource deltas, physical device/HA tests and OTA: NOT RUN.
