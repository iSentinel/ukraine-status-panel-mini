#!/usr/bin/env python3
"""Check that every build of a board keeps the options of that board.

platformio.ini describes each board once ([env:usp_mini_nmtv], ...) and
its other builds take the rest over with "extends". The compiler flags
shared by the builds of a board live in a section of their own
([usp_mini_nmtv_flags], ...). When such a section was made for NM-TV in
PR 74, the lines after its flags (source filter, libraries, the options
of the Espressif libraries) moved into it by mistake, and the NM-TV
builds silently lost them. This test keeps that from happening again:

1. a shared flags section holds build_flags and nothing else;
2. every build of an ESP32 board has the options a panel build needs
   (platform, board, partitions, source filter, libraries, sdkconfig);
3. every other build of a board has the same values of these options
   as the main build of the board, the touch builds too;
4. MQTT is turned off only in the builds that have no room for it;
5. every build the project supports is still in platformio.ini.

Run: python3 tests/test_build_options.py (no device, no network).
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))

import page_builds  # noqa: E402

BOARDS = ("sdc2", "c2", "nmtv", "pro")
# Options every build of an ESP32 board must have, equal to its main build.
KEPT = ("platform", "board", "framework", "board_build.partitions",
        "build_src_filter", "lib_deps", "lib_ignore", "extra_scripts",
        "custom_sdkconfig")
# The builds without MQTT (docs/MQTT_HOME_ASSISTANT.md).
NO_MQTT = {"usp_mini_c2_noshelly", "usp_mini_nmtv_noshelly",
           "usp_mini_nmtv_nopower_touch"}


# Every build of the project. A new build is added here on purpose.
SUPPORTED = (
    {"usp_mini_release", "usp_mini_release_noshelly", "usp_mini_release_nopower",
     "usp_mini_loader", "usp_mini_pro_noshelly_touch", "usp_mini_nmtv_nopower_touch",
     "usp_mini_ultra_soak"}             # test runs on the Ultra, not a release
    | {f"usp_mini_{board}{kind}" for board in BOARDS for kind in ("", "_noshelly", "_nopower")}
) - {"usp_mini_sdc2", "usp_mini_c2",    # no Shelly builds for these boards (PR 97)
     "usp_mini_nmtv"}                       # nor for NM-TV-154 (PR 109)


def check_supported(ini):
    """Step 5: the builds of platformio.ini are exactly the supported ones."""
    found = {s[4:] for s in ini.sections() if s.startswith("env:")}
    errors = [f"{name}: build is missing in platformio.ini" for name in sorted(SUPPORTED - found)]
    errors += [f"{name}: new build, add it to SUPPORTED in this test"
               for name in sorted(found - SUPPORTED)]
    return errors


def option(ini, section, name):
    """The value of an option of a section, taken from the section it
    extends when it has none itself; None when nobody sets it."""
    while section:
        if ini.has_option(section, name):
            return ini.get(section, name, raw=True).strip()
        section = ini.get(section, "extends", raw=True, fallback="").strip()
    return None


def builds_of(ini, board):
    """Names of the builds of a board, the main one first."""
    prefix = f"usp_mini_{board}"
    names = [s[4:] for s in ini.sections() if s.startswith("env:")]
    # The main build of SD PRO, SmallTV (ESP32-C2) and NM-TV-154 is the one
    # without Shelly: they have no Shelly build (PR 97, PR 109).
    main = prefix if prefix in names else prefix + "_noshelly"
    return [main] + sorted(n for n in names if n.startswith(prefix + "_") and n != main)


def check_shared_sections(ini):
    """Step 1: a "..._flags" section has only build_flags."""
    errors = []
    for section in ini.sections():
        if section.endswith("_flags"):
            extra = sorted(set(ini.options(section)) - {"build_flags"})
            if extra:
                errors.append(f"[{section}] must hold only build_flags, also has: {extra}")
    return errors


def check_board(ini, board):
    """Steps 2 and 3 for the builds of one board."""
    errors = []
    builds = builds_of(ini, board)
    main = "env:" + builds[0]
    for build in builds:
        # build_src_flags may differ between builds (a feature flag of the
        # panel sources), but the sources are always found the same way.
        if "-iquote src" not in (option(ini, "env:" + build, "build_src_flags") or ""):
            errors.append(f"{build}: build_src_flags lost -iquote src")
    for name in KEPT:
        wanted = option(ini, main, name)
        if not wanted:
            errors.append(f"{builds[0]}: no {name}")
        for build in builds[1:]:
            if option(ini, "env:" + build, name) != wanted:
                errors.append(f"{build}: {name} differs from {builds[0]}")
    return errors


def check_mqtt(ini):
    """Step 4: -D USP_MINI_MQTT=0 in the listed builds and nowhere else."""
    errors = []
    names = [s[4:] for s in ini.sections() if s.startswith("env:")]
    for name in sorted(NO_MQTT - set(names)):
        errors.append(f"{name}: not found in platformio.ini")
    for name in names:
        off = "USP_MINI_MQTT=0" in page_builds.effective_defines(ini, name)
        if off != (name in NO_MQTT):
            errors.append(f"{name}: MQTT is {'off' if off else 'on'}, expected the opposite")
        if page_builds.defines(option(ini, "env:" + name, "build_unflags") or ""):
            errors.append(f"{name}: build_unflags must not name a macro, the real build ignored it")
    return errors


def main():
    """Run every check; print the problems and return 1 when there are any."""
    ini = page_builds.read_ini()
    errors = check_supported(ini) + check_shared_sections(ini) + check_mqtt(ini)
    for board in BOARDS:
        errors += check_board(ini, board)
    for line in errors:
        print("FAIL:", line)
    print("build options:", "all checks passed" if not errors else f"{len(errors)} failed")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
