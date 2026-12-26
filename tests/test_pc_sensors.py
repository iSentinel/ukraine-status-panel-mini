"""Host tests of tools/pc_sensors.py: made-up programs and a real connection.

The messages are also read by the panel's own code (src/MiniAida64Stream.h),
built here with g++.
"""
import json
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import unittest
import unittest.mock
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import pc_sensors as tool

# The request of the panel, see src/MiniAida64Tcp.cpp.
REQUEST = b"GET /sse HTTP/1.0\r\nAccept: text/event-stream\r\n\r\n"

# Reads the answer to the panel from the standard input and prints, for each
# message, which readings are there and their values in hundredths.
READER = """
#include "MiniAida64Stream.h"
#include <cstdio>
int main() {
  uspmini::Aida64Stream parser(true);
  uspmini::Aida64Sample sample;
  for (int c; (c = getchar()) != EOF;)
    if (parser.feed(char(c), sample)) {
      printf("%d", sample.valid);
      for (int value : sample.values) printf(" %d", value);
      printf("\\n");
    }
}
"""


def sensor(kind, number, name, raw):
    """One sensor as LibreHardwareMonitor writes it in data.json."""
    return {"Text": name, "Type": kind, "SensorId": number, "RawValue": raw,
            "Children": []}


def tree(*sensors):
    """The tree of data.json with the sensors two levels down."""
    return {"Text": "Sensor", "Children": [
        {"Text": "PC", "HardwareId": "/x", "Children": list(sensors)}]}


# A PC with an Intel processor, two drives, two adapters and two graphics.
# The numbers are texts with a comma, as versions 0.9.5 and 0.9.6 write them.
INTEL = tree(
    sensor("Load", "/intelcpu/0/load/0", "CPU Total", "13,4 %"),
    sensor("Load", "/intelcpu/0/load/1", "CPU Core Max", "88,0 %"),
    sensor("Temperature", "/intelcpu/0/temperature/8", "CPU Package", "61,0 \u00b0C"),
    sensor("Temperature", "/intelcpu/0/temperature/9", "Core Max", "70,0 \u00b0C"),
    sensor("Power", "/intelcpu/0/power/0", "CPU Package", "15,9 W"),
    sensor("Load", "/ram/load/0", "Memory", "27,0 %"),
    sensor("Load", "/vram/load/1", "Memory", "91,0 %"),
    sensor("Temperature", "/nvme/0/temperature/0", "Composite Temperature", "49,0 \u00b0C"),
    sensor("Temperature", "/nvme/0/temperature/11", "Critical Temperature", "84,0 \u00b0C"),
    sensor("Temperature", "/hdd/1/temperature/0", "Temperature", "36,0 \u00b0C"),
    sensor("Throughput", "/nic/{A}/throughput/8", "Download Speed", "0,0 B/s"),
    sensor("Throughput", "/nic/{B}/throughput/8", "Download Speed", "2048,0 B/s"),
    sensor("Throughput", "/nic/{B}/throughput/7", "Upload Speed", "512,0 B/s"),
    sensor("Load", "/gpu-intel-integrated/1/load/0", "D3D 3D", "99,0 %"),
    sensor("Load", "/gpu-nvidia/0/load/0", "GPU Core", "64,0 %"),
    sensor("Temperature", "/gpu-nvidia/0/temperature/0", "GPU Core", "70,0 \u00b0C"),
    sensor("Factor", "/gpu-amd/0/factor/0", "Fullscreen FPS", "-1,000"))
INTEL_READINGS = {
    "CPU_LOAD": 13.4, "CPU_TEMP": 61, "CPU_POWER": 15.9, "RAM_LOAD": 27, "SSD_TEMP": 49,
    "NET_RX": 2, "NET_TX": 0.5, "GPU_LOAD": 64, "GPU_TEMP": 70}


def lhm(data):
    """The readings that the panel gets from the tree `data`."""
    program = tool.LibreHardwareMonitor("http://pc")
    answer = unittest.mock.MagicMock()
    answer.__enter__.return_value.read.return_value = json.dumps(data).encode()
    with unittest.mock.patch.object(tool.urllib.request.OpenerDirector, "open",
                                    return_value=answer):
        return program.read()


def hwinfo_reading(name, unit, value, longer=0):
    """One reading of the shared memory; newer versions have `longer` ones."""
    return struct.pack("<III128s128s16s4d", 1, 0, 7, name.encode(), b"My own name",
                       unit.encode("latin-1"), value, 0, 0, 0) + bytes(longer)


def hwinfo_memory(readings, updated=1000, signature=b"SiWH", longer=0):
    """The shared memory of HWiNFO with the given (name, unit, value) lines."""
    lines = [hwinfo_reading(*reading, longer=longer) for reading in readings]
    size = len(hwinfo_reading("", "", 0, longer))
    sensors = bytes(264)        # one sensor; its name is not needed
    start = tool.HWINFO_HEADER.size + 4
    header = tool.HWINFO_HEADER.pack(signature, 2, 1, updated, start, len(sensors), 1,
                                     start + len(sensors), size, len(lines))
    return header + bytes(4) + sensors + b"".join(lines)


HWINFO = [("Total CPU Usage", "%", 13), ("CPU (Tctl/Tdie)", "\u00b0C", 60),
          ("CPU Package", "\u00b0C", 75), ("CPU Package Power", "W", 15.9),
          ("Physical Memory Load", "%", 27), ("Drive Temperature", "\u00b0F", 120.2),
          ("Current DL rate", "MB/s", 1.5), ("Current UP rate", "KB/s", 3),
          ("Framerate", "FPS", 144), ("GPU D3D Usage", "%", 99),
          ("GPU Core Load", "%", 64), ("GPU Temperature", "\u00b0C", 70)]
HWINFO_READINGS = {
    "CPU_LOAD": 13, "CPU_TEMP": 60, "CPU_POWER": 15.9, "RAM_LOAD": 27, "SSD_TEMP": 49,
    "NET_RX": 1536, "NET_TX": 3, "FPS": 144, "GPU_LOAD": 64, "GPU_TEMP": 70}


class LibreHardwareMonitorTests(unittest.TestCase):
    def test_usual_pc(self):
        self.assertEqual(lhm(INTEL), INTEL_READINGS)

    def test_amd_with_plain_numbers(self):
        """Later versions write the number itself, and "NaN" as a text."""
        self.assertEqual(lhm(tree(
            sensor("Temperature", "/amdcpu/0/temperature/0", "Core (Tctl)", 88),
            sensor("Temperature", "/amdcpu/0/temperature/1", "Core (Tdie)", 61.5),
            sensor("Power", "/amdcpu/0/power/0", "Package", 40),
            sensor("Factor", "/gpu-amd/0/factor/0", "Fullscreen FPS", 60),
            sensor("Load", "/gpu-amd/0/load/0", "GPU Core", "NaN"),
            sensor("Load", "/ram/load/0", "Memory", None))),
            {"CPU_TEMP": 61.5, "CPU_POWER": 40, "FPS": 60})

    def test_old_version_is_named(self):
        with self.assertRaisesRegex(ValueError, "0.9.5"):
            lhm(tree({"Text": "CPU Total", "Type": "Load", "Value": "13,4 %",
                      "SensorId": "/intelcpu/0/load/0", "Children": []}))


class HwinfoTests(unittest.TestCase):
    def test_usual_pc(self):
        for longer in (0, 144):
            memory = hwinfo_memory(HWINFO, longer=longer)
            self.assertEqual(tool.hwinfo_size(memory[:tool.HWINFO_HEADER.size]), len(memory))
            self.assertEqual(tool.Hwinfo(lambda: memory).read(), HWINFO_READINGS)

    def test_sharing_is_off_or_unknown(self):
        for bad in (hwinfo_memory(HWINFO, signature=b"DAED"),
                    tool.HWINFO_HEADER.pack(b"SiWH", 2, 1, 0, 0, 0, 0, 0, 8, 5),
                    tool.HWINFO_HEADER.pack(b"SiWH", 2, 1, 0, 0, 0, 0, 0, 460, 2**31)):
            with self.assertRaises(ValueError):
                tool.hwinfo_size(bad[:tool.HWINFO_HEADER.size])

    def test_stopped_program_is_noticed(self):
        """The free version stops after 12 hours and leaves the old values."""
        now, updated = [100.0], [1]
        program = tool.Hwinfo(lambda: hwinfo_memory(HWINFO, updated[0]), lambda: now[0])
        self.assertTrue(program.read())
        now[0] += tool.STALE - 1
        self.assertTrue(program.read())
        now[0] += 1
        with self.assertRaisesRegex(ValueError, "stopped"):
            program.read()
        updated[0] = 2
        self.assertTrue(program.read())

    @unittest.skipIf(sys.platform == "win32", "only where HWiNFO does not work")
    def test_other_systems(self):
        with self.assertRaisesRegex(OSError, "Windows"):
            tool.hwinfo_memory()


class Source:
    """A program with sensors whose readings the test sets."""

    readings = INTEL_READINGS

    def read(self):
        """The readings, or the failure of the program."""
        if self.readings is None:
            raise OSError("the program is closed")
        return self.readings


class ServerTests(unittest.TestCase):
    def setUp(self):
        self.source = Source()
        self.server = tool.Server(("127.0.0.1", 0), self.source, interval=0.01)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.server.shutdown)

    def ask(self, request=REQUEST, length=2000):
        """The first `length` bytes of the answer (less when it ends)."""
        data = b""
        with socket.create_connection(self.server.server_address, timeout=5) as link:
            link.sendall(request)
            while len(data) < length:
                part = link.recv(length - len(data))
                if not part:
                    break
                data += part
        return data

    def panel_reads(self, answer):
        """What the code of the panel understands: one list per message."""
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder, "reader.cpp")
            source.write_text(READER)
            subprocess.run(["g++", "-std=c++17", "-I", str(ROOT / "src"), str(source),
                            "-o", f"{folder}/reader"], check=True)
            lines = subprocess.run([f"{folder}/reader"], input=answer, check=True,
                                   capture_output=True).stdout.decode().splitlines()
        return [[int(number) for number in line.split()] for line in lines]

    def test_panel_understands_every_reading(self):
        self.source.readings = HWINFO_READINGS
        messages = self.panel_reads(self.ask())
        self.assertGreater(len(messages), 2)
        for message in messages:
            self.assertEqual(message, [1023, 1300, 6000, 1590, 2700, 4900, 153600, 300,
                                       14400, 6400, 7000])

    def test_missing_reading_is_not_zero(self):
        self.source.readings = {"CPU_LOAD": 0, "GPU_TEMP": 70}
        self.assertEqual(self.panel_reads(self.ask())[0],
                         [1 + 512, 0, 0, 0, 0, 0, 0, 0, 0, 0, 7000])

    def test_largest_values_are_understood(self):
        self.source.readings = {label: limits[2] for label, limits in tool.READINGS.items()}
        self.assertEqual(self.panel_reads(self.ask())[0][0], 1023)

    def test_closed_program_gives_no_readings(self):
        self.source.readings = None
        answer = self.ask(length=300)
        self.assertIn(b": no readings", answer)
        self.assertEqual(self.panel_reads(answer), [])

    def test_other_address(self):
        self.assertIn(b" 404 ", self.ask(b"GET / HTTP/1.0\r\n\r\n").splitlines()[0])

    def test_number_of_connections_is_limited(self):
        """Silent connections count too: no thread is started above the limit."""
        before = threading.active_count()
        silent = [socket.create_connection(self.server.server_address, timeout=5)
                  for _ in range(tool.MAX_CONNECTIONS)]
        try:
            for _ in range(3):
                with socket.create_connection(self.server.server_address, timeout=5) as extra:
                    self.assertEqual(extra.recv(1), b"")    # closed at once
            self.assertEqual(threading.active_count(), before + tool.MAX_CONNECTIONS)
        finally:
            for link in silent:
                link.close()
        for _ in range(tool.MAX_CONNECTIONS):       # every place is free again
            self.assertTrue(self.server.places.acquire(timeout=5))
        self.server.places.release(tool.MAX_CONNECTIONS)
        self.assertIn(b" 200 ", self.ask().splitlines()[0])


class ProgramTests(unittest.TestCase):
    """The whole way: a web server with data.json and the command line."""

    def test_show(self):
        class Program(BaseHTTPRequestHandler):
            """Answers as LibreHardwareMonitor does."""

            def do_GET(self):
                """Send the tree of the sensors."""
                self.send_response(200 if self.path == "/data.json" else 404)
                self.end_headers()
                self.wfile.write(json.dumps(INTEL).encode())

            def log_message(self, *args):
                """No lines about requests in the test output."""

        with HTTPServer(("127.0.0.1", 0), Program) as server:
            threading.Thread(target=server.handle_request, daemon=True).start()
            shown = subprocess.run(
                [sys.executable, str(ROOT / "tools/pc_sensors.py"), "lhm", "--show",
                 "--url", f"http://127.0.0.1:{server.server_port}/"],
                capture_output=True, text=True, timeout=30, check=True).stdout
        self.assertIn("CPU_LOAD   13.4%", shown)
        self.assertRegex(shown, r"FPS +-\n")

    def test_nothing_to_read(self):
        self.assertEqual(tool.main(["lhm", "--show", "--url", "http://127.0.0.1:1"]), 1)


if __name__ == "__main__":
    unittest.main()
