Import("env")
import os
import subprocess
import sys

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
# so a running panel can tell exactly which source it runs, not only the
# release number. Only src/BuildId.cpp gets the value, so a new commit
# recompiles that one file and not the whole firmware.


def _git(*args):
    """Run git in the project folder; return its output, or None on error."""
    try:
        done = subprocess.run(["git", *args], cwd=PROJECT_DIR,
                              capture_output=True, text=True, timeout=10)
    except (OSError, subprocess.SubprocessError):
        return None
    return done.stdout.strip() if done.returncode == 0 else None


def build_commit():
    """Short commit id, "-dirty" added when tracked files have edits.

    "unknown" when git or the .git folder is missing (a source archive).
    """
    commit = _git("rev-parse", "--short=12", "HEAD")
    if not commit:
        return "unknown"
    # Edited tracked files mean the image is not exactly that commit.
    edited = _git("status", "--porcelain", "--untracked-files=no")
    return commit + "-dirty" if edited else commit


def _with_build_commit(node_env, node):
    """Compile BuildId.cpp with FW_BUILD_COMMIT set (a build middleware)."""
    file_env = node_env.Clone()
    file_env.Append(CPPDEFINES=[
        ("FW_BUILD_COMMIT", file_env.StringifyMacro(BUILD_COMMIT))])
    return file_env.Object(node)


BUILD_COMMIT = build_commit()
print("Build commit: " + BUILD_COMMIT)
env.AddBuildMiddleware(_with_build_commit, "*BuildId.cpp")
