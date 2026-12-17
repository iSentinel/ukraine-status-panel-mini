#!/usr/bin/env python3
"""Check which builds have the fuel screen (docs/BUILD.md, PR 73).

The owner chose (17.12.2026) to build every NM-TV-154 variant without the
fuel screen and so without the generator cost: with them its 1.5 MB slot
kept less than 8 KB free. This test reads platformio.ini and checks that:

1. every NM-TV variant, the touch one too, has -D USP_MINI_FUEL=0;
2. no build for another board has it, so they keep the fuel screen;
3. in the C++ sources everything that downloads the prices or reports
   them in /api/status sits inside "#if USP_MINI_FUEL", so a build
   without the screen neither asks for prices nor sends them;
4. only the full SDC2 and C2 builds (with Shelly) and the NM-TV builds
   (no fuel screen at all) have -D USP_MINI_FUEL_AVERAGE=0: no room for
   the row "Average" (owner's choice of 17.12.2026); the SDC2 and C2
   builds without Shelly keep it.
5. the step 4 check itself catches a build without the fuel screen that
   still has the average row (a made-up set of builds): such a page
   would get the average markup with no fuel card around it.

Run: python3 tests/test_fuel_boards.py (no device, no network).
"""
import configparser
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FUEL_OFF = "-D USP_MINI_FUEL=0"
AVERAGE_OFF = "-D USP_MINI_FUEL_AVERAGE=0"
AVERAGE_OFF_BUILDS = {"usp_mini_sdc2", "usp_mini_c2"}
# Names that only fuel code uses: the download and the status reply.
FUEL_WORDS = ("kFuelUrl", "writeFuelPrices", "miniFuelError", "miniFuelTime")


def read_envs():
    """Return {variant name: its build flags as one text}."""
    ini = configparser.ConfigParser(interpolation=None, strict=False)
    ini.read(ROOT / "platformio.ini")
    flags = {}

    def resolve(section):
        # "${other.build_flags}" is replaced by the flags of the section
        # "other": a variant ("env:name") or a shared list of flags.
        if section not in flags:
            text = ini[section].get("build_flags", "")
            if not text and "extends" in ini[section]:
                text = resolve(ini[section]["extends"])
            flags[section] = re.sub(r"\$\{([\w:]+)\.build_flags\}",
                                    lambda m: resolve(m.group(1)), text)
        return flags[section]

    return {s[4:]: resolve(s) for s in ini.sections() if s.startswith("env:")}


def check_boards(envs):
    """Steps 1 and 2: the flag is on every NM-TV build and nowhere else."""
    errors = []
    for name, flags in envs.items():
        nmtv = "-D USP_BOARD_NMTV" in flags
        if nmtv and FUEL_OFF not in flags:
            errors.append(f"{name}: NM-TV build with the fuel screen")
        if not nmtv and FUEL_OFF in flags:
            errors.append(f"{name}: another board lost the fuel screen")
    if not any("-D USP_BOARD_NMTV" in f for f in envs.values()):
        errors.append("no NM-TV build found in platformio.ini")
    return errors


def check_average(envs):
    """Step 4: the average row is off only in the full SDC2 and C2 builds."""
    errors = []
    for name, flags in envs.items():
        off = name in AVERAGE_OFF_BUILDS or FUEL_OFF in flags
        if off and AVERAGE_OFF not in flags:
            errors.append(f"{name}: has the average row, no room for it")
        if not off and AVERAGE_OFF in flags:
            errors.append(f"{name}: lost the average row")
    missing = AVERAGE_OFF_BUILDS - set(envs)
    if missing:
        errors.append("builds not found: " + ", ".join(sorted(missing)))
    return errors


def check_average_rule():
    """Step 5: check_average() itself finds a build without the fuel
    screen that still has the average row (its page would get the
    average markup with no fuel card around it)."""
    base = {name: AVERAGE_OFF for name in AVERAGE_OFF_BUILDS}
    bad = dict(base, fake_nmtv=FUEL_OFF)
    good = dict(base, fake_nmtv=f"{FUEL_OFF} {AVERAGE_OFF}")
    if check_average(good) or not check_average(bad):
        return ["check_average() misses a build without fuel but with the average"]
    return []


def unguarded_lines(path):
    """Step 3: lines with a fuel word outside "#if USP_MINI_FUEL"."""
    errors, stack = [], []
    for number, line in enumerate(path.read_text().splitlines(), 1):
        text = line.strip()
        if text.startswith("#if"):
            stack.append("USP_MINI_FUEL" in text and "!" not in text)
        elif text.startswith("#else") and stack:
            stack[-1] = False   # the other side of the fuel block
        elif text.startswith("#endif") and stack:
            stack.pop()
        elif any(w in text for w in FUEL_WORDS) and not any(stack):
            errors.append(f"{path.name}:{number}: fuel code without the guard")
    return errors


def main():
    """Run the checks; print each problem; exit 1 on any."""
    envs = read_envs()
    errors = check_boards(envs) + check_average(envs) + check_average_rule()
    for name in ("WebPortal.cpp", "MiniClient.cpp"):
        errors += unguarded_lines(ROOT / "src" / name)
    for error in errors:
        print("FAILED:", error)
    nmtv = sorted(n for n, f in envs.items() if "-D USP_BOARD_NMTV" in f)
    print(f"NM-TV builds without fuel: {', '.join(nmtv)}")
    print("FAILED" if errors else "all passed")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
