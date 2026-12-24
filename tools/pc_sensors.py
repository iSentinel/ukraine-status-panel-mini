#!/usr/bin/env python3
"""Show the sensors of a PC without AIDA64 on the panel's PC screen.

Runs on the Windows PC and reads the sensors from one of two free programs:

    lhm     LibreHardwareMonitor 0.9.5 or newer. Switch on its web server:
            Options -> Remote Web Server -> Run (port 8085).
    hwinfo  HWiNFO64. Switch on Settings -> Shared Memory Support. The free
            version switches it off again after 12 hours.

The panel already reads PC sensors from AIDA64 over the home network. This
script answers in the same way, so the panel needs no new firmware: on its
AIDA64 tab enter the address of the PC and the port of this script. Only
one program can use a port, so give this script another one (--port) when
AIDA64 runs on the same PC.

A sensor the PC does not have is left out, never sent as zero. When the
program with the sensors stops, nothing is sent and after 15 seconds the
panel takes the screen out of the rotation by itself.

Examples:
    python tools/pc_sensors.py lhm --show
    python tools/pc_sensors.py lhm
    python tools/pc_sensors.py hwinfo --port 8081

Needs: Python 3.8+, loguru (pip install loguru). Setup step by step:
docs/SERVER_SCREENS.md.
"""

import argparse
import ctypes
import json
import re
import struct
import sys
import threading
import time
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

from loguru import logger

INTERVAL = 2                    # seconds between two sets of readings
TIMEOUT = 10                    # seconds to wait for a program or a panel
STALE = 15                      # seconds without a change: HWiNFO has stopped
MAX_CONNECTIONS = 8             # open at the same time, a panel uses one
MAX_BYTES = 16 * 1024 * 1024    # no list of sensors is longer than this

# What the panel reads (src/MiniAida64Stream.h): label -> unit, lowest and
# highest value. A value outside the limits is left out.
READINGS = {
    "CPU_LOAD": ("%", 0, 100),
    "CPU_TEMP": (" C", -100, 200),
    "CPU_POWER": (" W", 0, 5000),
    "RAM_LOAD": ("%", 0, 100),
    "SSD_TEMP": (" C", -100, 200),
    "NET_RX": (" KB/s", 0, 9000000),
    "NET_TX": (" KB/s", 0, 9000000),
    "FPS": (" FPS", 0, 10000),
    "GPU_LOAD": ("%", 0, 100),
    "GPU_TEMP": (" C", -100, 200),
}

# Where each reading comes from: label -> pattern of the group, then the
# patterns of the sensor name, the best one first. The group is made by the
# functions below. When several sensors fit one pattern (two drives, two
# network adapters), the largest value is taken, as with AIDA64.
LHM_RULES = {
    "CPU_LOAD": (r"Load /\w*cpu/", ("CPU Total",)),
    "CPU_TEMP": (r"Temperature /\w*cpu/",
                 ("CPU Package", r"Core \(Tctl/Tdie\)", r"Core \(Tdie\)", r"Core \(Tctl\)")),
    "CPU_POWER": (r"Power /\w*cpu/", ("(CPU )?Package",)),
    "RAM_LOAD": (r"Load /ram/", ("Memory",)),
    "SSD_TEMP": (r"Temperature /(nvme|ssd|hdd|ata|scsi|sas|raid|ahci|usb|disk)/",
                 ("(Composite )?Temperature",)),
    "NET_RX": (r"Throughput /nic/", ("Download Speed",)),
    "NET_TX": (r"Throughput /nic/", ("Upload Speed",)),
    "FPS": (r"Factor /gpu", ("Fullscreen FPS",)),
    "GPU_LOAD": (r"Load /gpu", ("GPU Core", "D3D 3D")),
    "GPU_TEMP": (r"Temperature /gpu", ("GPU Core",)),
}
HWINFO_RULES = {
    "CPU_LOAD": ("%", ("Total CPU Usage",)),
    "CPU_TEMP": ("C", (r"CPU \(Tctl/Tdie\)", "CPU Package")),
    "CPU_POWER": ("W", ("CPU Package Power", r"CPU Package Power \(SMU\)")),
    "RAM_LOAD": ("%", ("Physical Memory Load",)),
    "SSD_TEMP": ("C", ("Drive Temperature",)),
    "NET_RX": ("KB/s", ("Current DL rate",)),
    "NET_TX": ("KB/s", ("Current UP rate",)),
    "FPS": ("FPS", ("Framerate",)),
    "GPU_LOAD": ("%", ("GPU Core Load", "GPU Utilization", "GPU D3D Usage")),
    "GPU_TEMP": ("C", ("GPU Temperature",)),
}


def choose(sensors, rules):
    """Pick the readings of the panel from a list of (group, name, value)."""
    chosen = {}
    for label, (group, names) in rules.items():
        _, low, high = READINGS[label]
        for name in names:
            values = [round(value, 2) for kind, own_name, value in sensors
                      if re.fullmatch(name, own_name) and re.match(group, kind)]
            values = [value for value in values if low <= value <= high]
            if values:
                chosen[label] = max(values)
                break
    return chosen


def frame(readings):
    """One message in the format of AIDA64 RemoteSensor."""
    items = (f"Simple{place}|{label} {value:.2f}{READINGS[label][0]}{{|}}"
             for place, (label, value) in enumerate(readings.items(), 1))
    return f"data: Page0|{{|}}{''.join(items)}\n\n".encode("ascii")


# --- LibreHardwareMonitor ---------------------------------------------------

def lhm_number(raw):
    """The number in "45.0 C" or "45,0 C"; None when there is no number.

    Versions 0.9.5 and 0.9.6 send such a text, with the decimal comma of the
    Windows language. Later versions send the number itself.
    """
    match = re.match(r"-?\d+([.,]\d+)?", str(raw))
    return float(match.group().replace(",", ".")) if match else None


def lhm_sensors(node):
    """All sensors of the tree data.json as (type and id, name, value)."""
    value = lhm_number(node.get("RawValue"))
    if value is not None:
        yield f"{node['Type']} {node['SensorId']}", node["Text"], value
    for child in node.get("Children", ()):
        yield from lhm_sensors(child)


class LibreHardwareMonitor:
    """Reads the web server of LibreHardwareMonitor on this PC."""

    def __init__(self, url):
        """Remember the address of the list of sensors."""
        self.url = url.rstrip("/") + "/data.json"

    def read(self):
        """The readings now; raises an exception when there are none."""
        # The program runs on this PC: never go through a proxy.
        opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
        with opener.open(self.url, timeout=TIMEOUT) as answer:
            sensors = list(lhm_sensors(json.loads(answer.read(MAX_BYTES))))
        if not sensors:
            raise ValueError("no values from LibreHardwareMonitor, 0.9.5 or newer is needed")
        # The network rates come in bytes per second.
        return choose([(kind, name, value / 1024 if kind.startswith("Throughput") else value)
                       for kind, name, value in sensors], LHM_RULES)


# --- HWiNFO -----------------------------------------------------------------

# The start of the shared memory: signature, version, revision, time of the
# last update, then place, size and number of the sensors and the readings.
HWINFO_HEADER = struct.Struct("<4sIIqIIIIII")
# The start of one reading: type, sensor, id, name in English, name given by
# the user, unit and the value. More fields follow and are not needed.
HWINFO_READING = struct.Struct("<III128s128s16sd")
# Units that HWiNFO may use -> the unit of the rules above and a function.
HWINFO_UNITS = {
    "%": ("%", lambda value: value),
    "W": ("W", lambda value: value),
    "FPS": ("FPS", lambda value: value),
    "KB/s": ("KB/s", lambda value: value),
    "MB/s": ("KB/s", lambda value: value * 1024),
    "GB/s": ("KB/s", lambda value: value * 1024 * 1024),
    "\N{DEGREE SIGN}C": ("C", lambda value: value),
    "\N{DEGREE SIGN}F": ("C", lambda value: (value - 32) / 1.8),
}


def c_text(raw):
    """The text before the first zero byte."""
    return raw.split(b"\0", 1)[0].decode("latin-1").strip()


def hwinfo_size(header):
    """Check the start of the shared memory; returns the length of all data."""
    signature, _, _, _, _, _, _, start, size, count = HWINFO_HEADER.unpack(header)
    if signature != b"SiWH":
        raise ValueError("HWiNFO does not share its sensors, see Shared Memory Support")
    total = start + size * count
    if size < HWINFO_READING.size or total > MAX_BYTES:
        raise ValueError("the shared memory of HWiNFO has an unknown form")
    return total


def hwinfo_sensors(memory):
    """All readings of the shared memory as (unit, name, value)."""
    start, size, count = HWINFO_HEADER.unpack_from(memory)[7:]
    for place in range(start, start + size * count, size):
        _, _, _, name, _, unit, value = HWINFO_READING.unpack_from(memory, place)
        if c_text(unit) in HWINFO_UNITS:
            unit, convert = HWINFO_UNITS[c_text(unit)]
            yield unit, c_text(name), convert(value)


def windows_functions():
    """The functions of Windows that open and read shared memory."""
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.OpenFileMappingW.restype = ctypes.c_void_p
    kernel.OpenFileMappingW.argtypes = (ctypes.c_uint32, ctypes.c_int, ctypes.c_wchar_p)
    kernel.MapViewOfFile.restype = ctypes.c_void_p
    kernel.MapViewOfFile.argtypes = (ctypes.c_void_p, ctypes.c_uint32, ctypes.c_uint32,
                                     ctypes.c_uint32, ctypes.c_size_t)
    kernel.UnmapViewOfFile.argtypes = (ctypes.c_void_p,)
    kernel.CloseHandle.argtypes = (ctypes.c_void_p,)
    return kernel


def hwinfo_memory():
    """A copy of the memory that HWiNFO shares with other programs."""
    if sys.platform != "win32":
        raise OSError("HWiNFO works only on Windows, run this script on the same PC")
    kernel = windows_functions()
    read_only = 4       # FILE_MAP_READ
    # Only opens the memory. Python's own mmap would create it when HWiNFO
    # is not running, and HWiNFO could then not share its sensors.
    handle = kernel.OpenFileMappingW(read_only, False, "Global\\HWiNFO_SENS_SM2")
    if not handle:
        raise OSError("HWiNFO is not running or its Shared Memory Support is off")
    try:
        view = kernel.MapViewOfFile(handle, read_only, 0, 0, 0)
        if not view:
            raise OSError("Windows did not open the shared memory of HWiNFO")
        try:
            total = hwinfo_size(ctypes.string_at(view, HWINFO_HEADER.size))
            return ctypes.string_at(view, total)
        finally:
            kernel.UnmapViewOfFile(view)
    finally:
        kernel.CloseHandle(handle)


class Hwinfo:
    """Reads the sensors that HWiNFO shares with other programs on this PC."""

    def __init__(self, memory=hwinfo_memory, clock=time.monotonic):
        """`memory` and `clock` are replaced by the tests."""
        self.memory, self.clock = memory, clock
        self.updated = None     # time of the last update, as HWiNFO writes it
        self.seen = 0           # when this script saw that time change
        self.lock = threading.Lock()

    def read(self):
        """The readings now; raises an exception when there are none."""
        with self.lock:
            memory = self.memory()
            updated = HWINFO_HEADER.unpack_from(memory)[3]
            if updated != self.updated:
                self.updated, self.seen = updated, self.clock()
            if self.clock() - self.seen >= STALE:
                raise ValueError("HWiNFO has stopped updating its sensors")
        return choose(list(hwinfo_sensors(memory)), HWINFO_RULES)


# --- The answer to the panel ------------------------------------------------

class Server(ThreadingHTTPServer):
    """Sends the readings to every panel that asks for them."""

    daemon_threads = True       # Ctrl+C does not wait for the panels
    # On Windows this setting would let two programs use one port, and the
    # panel would get no answer. Without it the script says the port is busy.
    allow_reuse_address = sys.platform != "win32"

    def __init__(self, address, source, interval=INTERVAL):
        """Listen on `address`; `source` is one of the two classes above."""
        super().__init__(address, Panel)
        self.source, self.interval = source, interval
        self.places = threading.BoundedSemaphore(MAX_CONNECTIONS)
        self.problem = None     # the last problem, to write it only once

    def process_request(self, request, client_address):
        """Start a thread for a new connection, or close it when all are taken."""
        if not self.places.acquire(blocking=False):
            self.shutdown_request(request)
            return
        try:
            super().process_request(request, client_address)
        except Exception:       # the thread did not start
            self.places.release()
            raise

    def process_request_thread(self, request, client_address):
        """Serve one connection in its thread, then free its place."""
        try:
            super().process_request_thread(request, client_address)
        finally:
            self.places.release()

    def next_message(self):
        """The readings, or a line the panel passes over when there are none."""
        try:
            readings, problem = self.source.read(), None
        except (OSError, ValueError, KeyError, struct.error) as error:
            readings, problem = {}, str(error)
        if problem != self.problem:
            self.problem = problem
            if problem:
                logger.warning("No readings: {}", problem)
            else:
                logger.info("The readings are back")
        return frame(readings) if readings else b": no readings\n\n"


class Panel(BaseHTTPRequestHandler):
    """One panel. It asks for /sse once and then only listens."""

    timeout = TIMEOUT           # a silent connection is closed

    def do_GET(self):
        """Send the readings until the panel closes the connection."""
        if self.path != "/sse":
            self.send_error(404)
            return
        try:
            self.stream()
        except OSError:
            logger.info("{} has closed the connection", self.client_address[0])

    def stream(self):
        """Send one message after another; ends with an exception."""
        logger.info("{} reads the sensors", self.client_address[0])
        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream")
        self.end_headers()
        while True:
            self.wfile.write(self.server.next_message())
            time.sleep(self.server.interval)

    def log_message(self, *args):
        """No line for every request: stream() writes what matters."""


def arguments(argv):
    """Read the command line."""
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("program", choices=("lhm", "hwinfo"),
                        help="where the sensors come from")
    parser.add_argument("--url", default="http://127.0.0.1:8085",
                        help="address of LibreHardwareMonitor (default: %(default)s)")
    parser.add_argument("--port", type=int, default=8080,
                        help="port for the panel (default: %(default)s, as AIDA64)")
    parser.add_argument("--show", action="store_true",
                        help="print the readings once and stop")
    return parser.parse_args(argv)


def main(argv=None):
    """Serve the panels until Ctrl+C, or print the readings once."""
    options = arguments(argv)
    source = Hwinfo() if options.program == "hwinfo" else LibreHardwareMonitor(options.url)
    try:
        if options.show:
            readings = source.read()
            for label, (unit, _, _) in READINGS.items():
                print(f"{label:10}", f"{readings[label]}{unit}" if label in readings else "-")
            return 0
        with Server(("", options.port), source) as server:
            logger.info("Waiting for the panel on port {}", options.port)
            server.serve_forever()
    except KeyboardInterrupt:
        return 0
    except (OSError, ValueError, KeyError, struct.error) as error:
        logger.error("Stopped: {}", error)
        return 1


if __name__ == "__main__":
    sys.exit(main())
