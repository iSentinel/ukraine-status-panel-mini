"""Gives the ESP32-C2 instruction set flags to the linker and the assembler.

Used by the SDC2 builds in platformio.ini as a "pre:" script. Taken from
smalltv-mod v3.17.0 (tools/c2_link_rv32imc.py, WTFPL).

Why: the ESP32-C2 has no atomic ("A") instructions. The -march/-mabi flags in
build_flags reach only the C and C++ compiler. Without them the linker takes
the standard libraries built for chips that have those instructions, and an
assembler file marks the program as needing them. The chip then stops at
start with "Illegal instruction".

It must be a "pre:" script: PlatformIO copies the settings for every library
before any "post:" script runs, so a flag added later would miss them.
"""

Import("env")  # noqa: F821  (SCons provides Import and env)

# The instruction set of the ESP32-C2: integer, multiply, compressed.
C2_ISA_FLAGS = ["-march=rv32imc_zicsr_zifencei", "-mabi=ilp32"]
env.Append(LINKFLAGS=C2_ISA_FLAGS, ASFLAGS=C2_ISA_FLAGS)  # noqa: F821

# SIZE-03A-R1: LTO for application objects only, not ESP-IDF.
if env.subst("$PIOENV") == "usp_mini_sdc2_noshelly":
    env.AppendUnique(LINKFLAGS=["-flto=auto"])

# SIZE-03A-R2: only the two explicitly selected dependency trees.
def dependency_lto(build_env, node):
    parts = node.srcnode().get_abspath().replace('\\', '/').split('/')
    if 'libdeps' in parts and any(name in parts for name in
                                  ('ArduinoJson', 'GFX Library for Arduino')):
        cloned = build_env.Clone()
        cloned.AppendUnique(CCFLAGS=['-flto=auto', '-ffat-lto-objects'])
        return cloned.Object(node)[0]
    return node

if env.subst('$PIOENV') == 'usp_mini_sdc2_noshelly':
    env.AddBuildMiddleware(dependency_lto)
