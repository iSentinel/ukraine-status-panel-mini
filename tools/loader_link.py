"""Leave the decimal-fraction code of the C library out of the loader.

Runs by itself during "pio run -e usp_mini_loader" (extra_scripts in
platformio.ini); there is nothing to start by hand.

The ESP8266 core always adds the code that prints and reads fractions
("%f"), about 13 KB. The loader never uses it, and its file must stay small
for the update page of the factory firmware.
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
