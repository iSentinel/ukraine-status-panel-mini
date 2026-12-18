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
4. -D USP_MINI_FUEL_AVERAGE=0 (no row "Average") is set exactly in the
   builds without the fuel screen and in the SDC2 and C2 builds (owner's
   choice of 18.12.2026, PR 77: no room next to the home server screen);
   every other build with the screen has the row;
5. the step 4 check itself catches a build without the fuel screen that
   still has the average row, and a build with the screen that lost it
   (a made-up set of builds): the first page would get the average
   markup with no fuel card around it.

Run: python3 tests/test_fuel_boards.py (no device, no network).
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from page_builds import effective_defines, read_ini  # noqa: E402  (the shared resolver)

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import page_builds  # noqa: E402

FUEL_OFF = "USP_MINI_FUEL=0"
AVERAGE_OFF = "USP_MINI_FUEL_AVERAGE=0"
NMTV = "USP_BOARD_NMTV"
# Names that only fuel code uses: the download and the status reply.
# Builds that keep the fuel screen but not its row "Average": no room
# next to the home server screen (owner's choice of 18.12.2026, PR 77).
AVERAGE_DROPPED = {
    "usp_mini_sdc2_noshelly", "usp_mini_sdc2_nopower",
    "usp_mini_c2_noshelly", "usp_mini_c2_nopower",
}
FUEL_WORDS = ("kFuelUrl", "writeFuelPrices", "miniFuelError", "miniFuelTime")


def read_envs():
    """Return {variant name: set of its macros, as "NAME=VALUE"}.

    The macros are read with tools/page_builds.py, the same reader the
    page builder uses (build_flags, build_src_flags, "extends" and
    "${...}" filled in).
    """
    ini = page_builds.read_ini()
    return {
        name[4:]: set(page_builds.effective_defines(ini, name[4:]))
        for name in ini.sections()
        if name.startswith("env:")
    }


def check_boards(envs):
    """Steps 1 and 2: the flag is on every NM-TV build and nowhere else."""
    errors = []
    for name, flags in envs.items():
        nmtv = NMTV in flags
        if nmtv and FUEL_OFF not in flags:
            errors.append(f"{name}: NM-TV build with the fuel screen")
        if not nmtv and FUEL_OFF in flags:
            errors.append(f"{name}: another board lost the fuel screen")
    if not any(NMTV in f for f in envs.values()):
        errors.append("no NM-TV build found in platformio.ini")
    return errors


def check_average(envs, dropped=frozenset(AVERAGE_DROPPED)):
    """Step 4: the average row is off where the fuel screen is off and in
    the builds of `dropped`; every other build has it."""
    errors = []
    for name, flags in envs.items():
        no_fuel = FUEL_OFF in flags
        no_row = AVERAGE_OFF in flags
        if no_fuel and not no_row:
            errors.append(f"{name}: no fuel screen, but has the average row")
        if not no_fuel and no_row != (name in dropped):
            errors.append(f"{name}: average row " + ("kept" if not no_row else "lost"))
    return errors


def check_average_rule():
    """Step 5: check_average() itself finds a build without the fuel
    screen that still has the average row (its page would get the
    average markup with no fuel card around it) and a build with the
    screen that lost the row."""
    good = {"fake_nmtv": {FUEL_OFF, AVERAGE_OFF}, "fake_c2": set()}
    orphan = dict(good, fake_nmtv={FUEL_OFF})
    lost = dict(good, fake_c2={AVERAGE_OFF})
    kept = dict(good, fake_sdc2=set())   # a build that must drop the row keeps it
    dropped = {"fake_sdc2"}
    if (check_average(good, dropped=set()) or not check_average(orphan, dropped=set())
            or not check_average(lost, dropped=set()) or not check_average(kept, dropped)):
        return ["check_average() misses a wrong mix of the fuel and average flags"]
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
    nmtv = sorted(n for n, f in envs.items() if NMTV in f)
    print(f"NM-TV builds without fuel: {', '.join(nmtv)}")
    print("FAILED" if errors else "all passed")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
