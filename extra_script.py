Import("env")
import os
import subprocess
import sys

# Only the Ultra applications with the power service use this core ABI.
if env.subst("$PIOENV") in ("usp_mini_release", "usp_mini_release_noshelly"):
    env.Append(CPPDEFINES=[("USP_POWER_CONNECT_TRACE", 1)])
    env.Append(LINKFLAGS=["-Wl,--wrap=_ZN23ESP8266WiFiGenericClass10hostByNameEPKcR9IPAddress",
                          "-Wl,--wrap=_ZN10WiFiClient7connectE9IPAddresst",
                          "-Wl,--wrap=br_ssl_client_reset"])

# Windows: SCons's default cmd.exe-based SPAWN can mis-tokenize quoted/long
# build-tool command lines, dropping args. This re-tokenizes and dispatches directly.
PROJECT_DIR = env.subst("$PROJECT_DIR")

# Never compile a stale generated Web UI, even for local development builds.
subprocess.run([sys.executable, os.path.join(PROJECT_DIR, "tools", "gzip_webui.py"),
                "--check"], cwd=PROJECT_DIR, check=True)



def _tokenize(cmdline):
    # \"-escaped quotes (e.g. ESP8266's ARDUINO_BOARD_ID=\"esp12e\") must become a
    # literal " in the token, not get dropped like a bare ".
    tokens = []
    current = []
    in_quotes = False
    i, n = 0, len(cmdline)
    while i < n:
        c = cmdline[i]
        if c == "\\" and i + 1 < n and cmdline[i + 1] == '"':
            current.append('"')
            i += 2
            continue
        if c == '"':
            in_quotes = not in_quotes
        elif c.isspace() and not in_quotes:
            if current:
                tokens.append("".join(current))
                current = []
        else:
            current.append(c)
        i += 1
    if current:
        tokens.append("".join(current))
    return tokens


def _spawn(sh, escape, cmd, args, spawnenv):
    full_env = dict(os.environ)
    full_env.update(spawnenv)
    cmdline = " ".join(str(a) for a in args)
    real_args = _tokenize(cmdline)
    try:
        return subprocess.run(real_args, env=full_env, shell=False, cwd=PROJECT_DIR).returncode
    except OSError:
        return subprocess.run(cmdline, env=full_env, shell=True, cwd=PROJECT_DIR).returncode

# Windows-only: POSIX SCons spawns via sh with single-quote escaping, which
# the double-quote-only tokenizer above would mis-parse.
if os.name == "nt":
    env["SPAWN"] = _spawn


# ---------------------------------------------------------------------------
# Build identity: the git commit this firmware was built from.
#
# The panel shows it on the Wi-Fi setup screen and in /api/status ("build"),
# so a running panel can tell which source it runs, not only the release
# number. The rules ("-dirty", "unknown" ...) are in tools/build_commit.py.
# Only src/BuildId.cpp gets the value, so a new commit recompiles that one
# file and not the whole firmware.
sys.path.insert(0, os.path.join(PROJECT_DIR, "tools"))
from build_commit import build_commit  # noqa: E402


def _with_build_commit(node_env, node):
    """Compile BuildId.cpp with FW_BUILD_COMMIT set (a build middleware)."""
    file_env = node_env.Clone()
    file_env.Append(CPPDEFINES=[
        ("FW_BUILD_COMMIT", file_env.StringifyMacro(BUILD_COMMIT))])
    return file_env.Object(node)


BUILD_COMMIT = build_commit(PROJECT_DIR)
print("Build commit: " + BUILD_COMMIT)
env.AddBuildMiddleware(_with_build_commit, "*BuildId.cpp")


# ---------------------------------------------------------------------------
# Settings page of this build.
#
# src/webui.h holds the page with the settings of every feature. A build
# that turns a feature off with its flag (for example -D USP_MINI_FUEL=0)
# gets a page without the parts marked for that flag in src/webui.html, so
# their bytes do not take flash (docs/WEB_PAGE_PARTS.md). The page is made
# in the build folder, and only WebPortal.cpp (which serves it) is compiled
# with USP_WEBUI_CUT=1 to use it. A build that turns nothing off uses
# src/webui.h as before.
import gzip_webui  # noqa: E402
if os.environ.get("USP_WEBUI_MINIFY") == "1":
    import webui_minify  # noqa: E402,F401
    # Load before SCons invokes middleware with its own import path.


def _with_build_page(node_env, node):
    """Compile WebPortal.cpp with the page of this build (a build middleware)."""
    folder = os.path.join(node_env.subst("$BUILD_DIR"), "webui")
    minify = os.environ.get("USP_WEBUI_MINIFY") == "1"
    off = gzip_webui.build_page(node_env.get("CPPDEFINES", []), folder,
                                minify=minify)
    if not off and not minify:
        return node
    print("Settings page without " + (", ".join(sorted(off)) or "nothing"))
    if minify:
        print("Settings page: JS/CSS minification enabled")
    if gzip_webui.zopfli_gzip is None:
        # The page still works; only its compressed bytes are larger
        print(gzip_webui.NO_ZOPFLI_NOTE)
    file_env = node_env.Clone()
    file_env.Append(CPPDEFINES=[("USP_WEBUI_CUT", 1)])
    file_env.Prepend(CPPPATH=[folder])
    return file_env.Object(node)


env.AddBuildMiddleware(_with_build_page, "*WebPortal.cpp")
