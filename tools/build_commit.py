#!/usr/bin/env python3
"""Tell which git commit a firmware build is made from.

The build (extra_script.py) puts the answer into the firmware: the panel
shows it on the Wi-Fi setup screen and reports it in /api/status as
"build". It is the source commit only. To be sure which file a panel runs,
compare the variant and the SHA-256 of the .bin file as well
(docs/BUILD.md, "Build commit").

The answer is one of:
    <full commit id>            the files are exactly that commit
    <full commit id>-dirty      tracked files were edited, or there are new
                                files git does not ignore (they may be built)
    <full commit id>-unchecked  git could not tell whether files were edited
    unknown                     no git, or the project folder is not the top
                                of its own git repository (for example a
                                source archive unpacked inside another one)

Example:
    python3 tools/build_commit.py            # for this project folder
    python3 tools/build_commit.py --help
"""

import argparse
import subprocess
from pathlib import Path

UNKNOWN = "unknown"


def run_git(folder, *args):
    """Run git in `folder`; return what it printed, or None on any error."""
    try:
        done = subprocess.run(
            ["git", *args],
            cwd=folder,
            capture_output=True,
            text=True,
            timeout=10,
        )
    except (OSError, subprocess.SubprocessError):
        return None
    return done.stdout.strip() if done.returncode == 0 else None


def own_repository(folder, git):
    """True when `folder` is the top folder of its own git repository.

    A folder inside some other repository would otherwise get that
    repository's commit, which says nothing about these files.
    """
    top = git(folder, "rev-parse", "--show-toplevel")
    if not top:
        return False
    return Path(top).resolve() == Path(folder).resolve()


def build_commit(folder, git=run_git):
    """The build identity of the files in `folder` (see the module help).

    `git` runs one git command; tests pass a fake one.
    """
    if not own_repository(folder, git):
        return UNKNOWN
    commit = git(folder, "rev-parse", "HEAD")
    if not commit:
        return UNKNOWN
    # New files count too: PlatformIO compiles every file in src/.
    # Ignored build output (.pio/ and others in .gitignore) is left out.
    changes = git(folder, "status", "--porcelain", "--untracked-files=all")
    if changes is None:
        return commit + "-unchecked"
    return commit + "-dirty" if changes else commit


def main():
    """Print the build identity of a project folder."""
    parser = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    parser.add_argument(
        "folder",
        nargs="?",
        default=Path(__file__).resolve().parent.parent,
        help="project folder (default: this project)",
    )
    print(build_commit(parser.parse_args().folder))


if __name__ == "__main__":
    main()
