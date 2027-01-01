#!/usr/bin/env python3
"""Compile target selectors with host SDK stubs; check partition boundaries."""
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BOARDS = [
    ("esp8266", "", "", (14, 13, 0, 2, 15, 5)),
    ("sdc2", "SDC2", "ESP32C2", (1, 2, 0, 3, -1, 5)),
    ("c2", "C2", "ESP32C2", (4, 6, 5, 1, -1, 18)),
    ("nmtv", "NMTV", "ESP32", (14, 13, 2, -1, 15, 19)),
    ("pro", "PRO", "ESP32", (18, 23, 2, 4, -1, 25)),
    ("radar360", "RADAR360", "ESP32S3", (12, 11, 13, 8, -1, 5)),
    ("amoled216", "AMOLED216", "ESP32S3",
     {"QSPI_SCLK": 38, "QSPI_D0": 4, "QSPI_D3": 7, "QSPI_CS": 12, "RST": 39}),
    ("muma154", "MUMA154", "ESP32S3", (4, 2, 47, 38, 5, 42)),
    ("strip349", "STRIP349", "ESP32S3",
     {"QSPI_SCLK": 10, "QSPI_D0": 11, "QSPI_D3": 14, "QSPI_CS": 9, "RST": -1, "BL": 42}),
    ("strip349v1", "STRIP349 -DUSP_STRIP349_V1=1", "ESP32S3",
     {"QSPI_SCLK": 10, "QSPI_D0": 11, "QSPI_D3": 14, "QSPI_CS": 9, "RST": 21, "BL": 8}),
]


def compile_case(folder, board, chip, code, flags=()):
    """Run host compiler without any device access."""
    (folder / "sdkconfig.h").write_text(
        f"#define CONFIG_IDF_TARGET_{chip} 1\n" if chip else "")
    arch = "ESP32" if chip else "ESP8266"
    cmd = ["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
           "-fsyntax-only", "-x", "c++", "-I", str(folder),
           "-I", str(ROOT / "src"), f"-DARDUINO_ARCH_{arch}", *flags]
    if board:
        cmd += f"-DUSP_BOARD_{board}".split()
    return subprocess.run(cmd + ["-"], input=code, text=True,
                          capture_output=True)


def profiles(folder):
    """Check all variants and exact pin maps."""
    count = 0
    for name, board, chip, pins in BOARDS:
        src = '#include <string_view>\n#include "config.h"\n'
        src += f'static_assert(std::string_view(FW_BOARD)=="{name}");\n'
        # The pins of an SPI screen in this order; another screen names its own.
        named = pins if isinstance(pins, dict) else dict(
            zip(("SCLK", "MOSI", "DC", "RST", "CS", "BL"), pins))
        for pin, val in named.items():
            src += f"static_assert(TFT_{pin}=={val});\n"
        # Web updates are on for every board: none is marked experimental.
        src += "#ifdef USP_EXPERIMENTAL_BOARD\n#error experimental board\n#endif\n"
        if name == "nmtv":
            src += "#define LOW 0\nstatic_assert(TFT_PWR_PIN==21 && TFT_PWR_ON==0);\n"
        if name == "muma154":   # the battery stays on only while it is high
            src += "#define HIGH 1\nstatic_assert(TFT_PWR_PIN==3 && TFT_PWR_ON==1);\n"
        for suffix, flags in (("", ()), ("-noshelly", ("-DUSP_MINI_SHELLY=0",)),
                              ("-nopower", ("-DUSP_MINI_SHELLY=0", "-DUSP_MINI_POWER=0"))):
            check = src + f'static_assert(std::string_view(FW_VARIANT)=="{name}{suffix}");\n'
            result = compile_case(folder, board, chip, check, flags)
            if result.returncode:
                raise AssertionError(result.stderr)
            count += 1
        # A build with a chosen set of features has a name of its own, also
        # when it leaves out the features that give a usual build its name.
        custom = src + f'static_assert(std::string_view(FW_VARIANT)=="{name}-custom");\n'
        for flags in ((), ("-DUSP_MINI_SHELLY=0", "-DUSP_MINI_POWER=0")):
            result = compile_case(folder, board, chip, custom, ("-DUSP_CUSTOM_BUILD",) + flags)
            if result.returncode:
                raise AssertionError(result.stderr)
    return count


def rejections(folder):
    """Wrong board and architecture must fail compilation."""
    cases = (("C2", "ESP32", ()), ("PRO", "ESP32C2", ()),
             ("RADAR360", "ESP32", ()), ("AMOLED216", "ESP32", ()),
             ("MUMA154", "ESP32", ()), ("STRIP349", "ESP32", ()),
             ("C2", "", ()), ("", "ESP32", ()),
             ("SDC2", "ESP32C2", ("-DUSP_BOARD_C2",)))
    for board, chip, flags in cases:
        r = compile_case(folder, board, chip, '#include "config.h"\n', flags)
        assert r.returncode != 0
    return len(cases)


def layouts():
    """Check both ESP32 partition maps."""
    for name, size, slot in (("usp_sdc2_4mb_ota.csv", 0x400000, 0x180000),
                             ("usp_pro_8mb_ota.csv", 0x800000, 0x220000)):
        rows = [line.split(",") for line in
                (ROOT / "partitions" / name).read_text().splitlines()
                if line.strip() and not line.startswith("#")]
        parts = {r[0].strip(): (int(r[3], 16), int(r[4], 16)) for r in rows}
        end = 0
        for start, length in sorted(parts.values()):
            assert start >= end and start % 4096 == 0 and length % 4096 == 0
            end = start + length
        assert end == size
        assert parts["app0"] == (0x10000, slot)
        assert parts["app1"] == (0x10000 + slot, slot)
        assert parts["spiffs"][0] == 0x10000 + 2 * slot
    return 2


def main():
    """Print PASS count or exit nonzero."""
    with tempfile.TemporaryDirectory() as tmp:
        count = profiles(Path(tmp)) + rejections(Path(tmp))
    print(f"PASS: {count + layouts()} board/partition cases")


if __name__ == "__main__":
    main()
