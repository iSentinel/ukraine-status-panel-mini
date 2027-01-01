"""Leave out code that prints and reads fractions ("%f") on the ESP8266.

Runs by itself in every ESP8266 build (extra_scripts in platformio.ini);
there is nothing to start by hand.

The ESP8266 core always adds this code, about 16 KB. Our firmware does not
use it: src/MiniDecimal.h writes numbers with a fraction. Without it, "%f"
prints nothing, so tests/test_no_float_printf.py refuses a "%f" in src/.
"""

Import("env")  # noqa: F821 (given by PlatformIO)

UNUSED = ("_printf_float", "_scanf_float")


def without_unused(flags):
    """Return the linker flags without each "-u <name>" pair in UNUSED."""
    kept = []
    for flag in flags:
        if flag in UNUSED and kept and kept[-1] == "-u":
            kept.pop()
        else:
            kept.append(flag)
    return kept


env.Replace(LINKFLAGS=without_unused(env["LINKFLAGS"]))  # noqa: F821
