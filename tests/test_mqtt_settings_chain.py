#!/usr/bin/env python3
"""Check that MQTT settings survive an update to a build without MQTT and back.

The NM-TV, C2 and SDC2 builds with the outage schedule have no MQTT
(docs/MQTT_HOME_ASSISTANT.md). A panel can be updated from a build with
MQTT to one of them and later back. This test does that with the real
settings code (src/Settings.cpp), built twice on this computer
(tests/mqtt_settings_chain.cpp), and one settings file passed between
the two programs:

1. the build with MQTT stores the longest allowed MQTT settings;
2. the build without MQTT loads the file, saves another setting, and
   refuses objects it must not keep (wrong kind, too long, a page
   command, a backup without the password);
3. after each of these steps the "mqtt" object in the file is the same;
4. it is not longer than the limit of the build without MQTT;
5. the build with MQTT loads the file and finds every value unchanged.

Run: USP_ARDUINOJSON=<folder with ArduinoJson.h> python3 tests/test_mqtt_settings_chain.py
(tools/run_host_tests.py sets the variable itself.)
"""
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "tests" / "mqtt_settings_chain.cpp"
# Limit of the build without MQTT (kMqttKeptMax in src/MiniMqttSettings.h).
KEPT_MAX = 384


def build(folder, mqtt):
    """Build the step program with or without MQTT; return its path."""
    binary = Path(folder) / f"chain_mqtt{mqtt}"
    command = ["g++", "-std=c++17", f"-DUSP_MINI_MQTT={mqtt}",
               "-I", str(ROOT / "tests" / "host_settings"), "-I", str(ROOT / "src"),
               "-I", os.environ.get("USP_ARDUINOJSON", "."), str(SOURCE), "-o", str(binary)]
    built = subprocess.run(command, capture_output=True, text=True)
    if built.returncode:
        sys.exit(f"mqtt_settings_chain.cpp does not build:\n{built.stderr[-2000:]}")
    return binary


def step(binary, name, file):
    """Run one step; return the "mqtt" object the file holds after it."""
    done = subprocess.run([str(binary), name, str(file)], capture_output=True, text=True)
    if done.returncode:
        sys.exit(f"FAIL: step {name} of {binary.name}: {done.stdout}{done.stderr}")
    return json.loads(Path(file).read_text(encoding="utf-8")).get("mqtt")


def main():
    """Run the chain; exit with a message on the first failed step."""
    with tempfile.TemporaryDirectory() as folder:
        with_mqtt, without = build(folder, 1), build(folder, 0)
        file = Path(folder) / "config.json"
        stored = step(with_mqtt, "store", file)
        if not stored or len(stored["pass"]) != 64:
            sys.exit("FAIL: the build with MQTT did not store the settings")
        size = len(json.dumps(stored, separators=(",", ":"), ensure_ascii=False).encode())
        if size > KEPT_MAX:
            sys.exit(f"FAIL: the longest settings take {size} bytes, more than {KEPT_MAX}")
        for name in ("save", "refuse", "save"):
            if step(without, name, file) != stored:
                sys.exit(f"FAIL: step {name} of the build without MQTT changed the settings")
        if step(with_mqtt, "check", file) != stored:
            sys.exit("FAIL: the build with MQTT changed the settings it read back")
    print(f"mqtt settings chain: all steps passed (longest settings: {size} bytes)")


if __name__ == "__main__":
    main()
