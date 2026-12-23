"""TEMPORARY: print the size of every larger symbol of a built firmware.

Used only by the SDC2 size probe builds in platformio.ini as a "post:"
script. After the program is linked it prints one line per symbol of at
least 32 bytes, so two builds can be compared symbol by symbol from their
build output. Removed together with the probe builds.

Line format:  SYM <size in bytes> <kind> <name>
"""

import subprocess

Import("env")  # noqa: F821  (SCons provides Import and env)

MIN_BYTES = 32  # smaller symbols are left out to keep the output short


def print_symbols(source, target, env):
    """Run "nm" on the linked program and print the larger symbols."""
    nm_tool = env.subst("$CC").replace("-gcc", "-nm")
    listing = subprocess.run(
        [nm_tool, "-S", "--size-sort", "-C", "--radix=d", str(target[0])],
        capture_output=True, text=True, check=True).stdout
    for line in listing.splitlines():
        parts = line.split(None, 3)
        if len(parts) == 4 and int(parts[1]) >= MIN_BYTES:
            print("SYM {} {} {}".format(int(parts[1]), parts[2], parts[3]))


env.AddPostAction("$BUILD_DIR/${PROGNAME}.elf", print_symbols)  # noqa: F821
