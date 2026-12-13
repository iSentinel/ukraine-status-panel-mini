"""Run real OTA callbacks against binary fixtures on a Linux host with libcrypto."""
import argparse
import json
import subprocess
import tempfile
from pathlib import Path

from test_board_profiles import BOARDS, ROOT


def build(folder, name, board, chip):
    """Compile the handler with no Arduino or network side effects."""
    src = (ROOT / "src/WebPortal.cpp").read_text()
    code = src[src.index("static bool g_updateRefused"):src.index("// ---- captive portal")]
    (folder / "callbacks.inc").write_text(code)
    (folder / "sdkconfig.h").write_text(
        f"#define CONFIG_IDF_TARGET_{chip} 1\n" if chip else "")
    arch = "ESP32" if chip else "ESP8266"
    exe = folder / name
    cmd = ["g++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
           "-I", str(folder), "-I", str(ROOT / "src"), f"-DARDUINO_ARCH_{arch}"]
    cmd.extend(["-I", str(ROOT / "tests/ota")])
    if board:
        cmd.append(f"-DUSP_BOARD_{board}")
    subprocess.run(cmd + [str(ROOT / "tests/ota/portal.cpp"), "-l:libcrypto.so.3",
                          "-o", str(exe)], check=True)
    return exe


def run_cases(exe, legacy, images):
    """Only Ultra and SDC2 accept an exact published 0.5.4 rollback."""
    if legacy:
        subprocess.run([exe, "full", *legacy], check=True)
    if images:
        subprocess.run([exe, "full", *images], check=True)


def reject_malformed(folder, exe, raw):
    """Prove the ESP32 stream parser stops before the SDK activation call."""
    start = raw.index(b"@USP1:app:")
    end = raw.index(b"!", start) + 2
    tag = raw[start:end]
    cases = []
    for i in (start, start+4, start+6, start+10, end-4, end-3, end-2, end-1,
              0, 1, 12, 23, 32):
        cases.append(raw[:i] + b"?" + raw[i+1:])
    cases += [raw[:310] + tag + raw[310+len(tag):],
              raw[:28] + b"\xff"*4 + raw[32:],
              raw[:28] + bytes(4) + raw[32:], raw + tag, raw[:-32]]
    paths = []
    for index, value in enumerate(cases):
        path = folder / f"bad{index}"
        path.write_bytes(value)
        paths.append(path)
    subprocess.run([exe, "reject", *paths], check=True)


def require_matrix(images):
    """No partial directory is evidence for a complete qualification run."""
    if images is None:
        return
    apps = {"usp_mini_loader"}
    factories = set()
    for name, _, chip, _ in BOARDS:
        prefix = "usp_mini_" + ("release" if name == "esp8266" else name)
        targets = {prefix + s for s in ("", "_noshelly", "_nopower")}
        apps.update(targets)
        if chip:
            factories.update(targets)
    for targets, filename in ((apps, "firmware.bin"), (factories, "firmware.factory.bin")):
        if {p.parent.name for p in images.glob("*/" + filename)} != targets:
            raise ValueError(f"incomplete or unexpected {filename} set in {images}")


def qualify(folder, images, rc1):
    """Directly exercise experimental handlers in isolation, never register them."""
    require_matrix(images)
    require_matrix(rc1)
    manifest = json.loads((ROOT / "firmware/latest.json").read_text())
    published = {ROOT / "firmware/0.5.4" / x["name"]: v.split("-")[0]
                 for v, x in manifest["files"].items() if v != "esp8266-full"}
    reject = list((ROOT / "firmware/0.5.4").glob("*loader*.bin"))
    if rc1:
        reject += list(rc1.glob("*/firmware.bin"))
    for name, board, chip, _ in BOARDS:
        exe = build(folder, name, board, chip)
        good = [p for p, target in published.items() if target == name]
        wrong = [p for p in published if p not in good] + reject
        own = []
        if images:
            prefix = "usp_mini_" + ("release" if name == "esp8266" else name)
            for p in images.glob("*/firmware.bin"):
                (own if p.parent.name in {prefix, prefix + "_noshelly",
                                         prefix + "_nopower"} else wrong).append(p)
            wrong += list(images.glob("*/firmware.factory.bin"))
        print(name, "stable", len(good), "candidate", len(own), "reject", len(wrong),
              flush=True)
        if chip and images:
            reject_malformed(folder, exe, (images / (prefix + "_noshelly") /
                                           "firmware.bin").read_bytes())
        run_cases(exe, good, own)
        subprocess.run([exe, "reject", *wrong], check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--images", type=Path)
    parser.add_argument("--rc1", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        qualify(Path(temp), args.images, args.rc1)
