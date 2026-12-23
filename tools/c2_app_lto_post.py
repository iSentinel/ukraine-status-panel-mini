"""Restore application-only LTO after framework linker flags are set."""
Import('env')
if env.subst('$PIOENV') == 'usp_mini_sdc2_noshelly':
    env.Replace(LINKFLAGS=[f for f in env.get('LINKFLAGS', [])
                           if str(f) != '-fno-lto'])
    env.AppendUnique(LINKFLAGS=['-flto=auto'])
