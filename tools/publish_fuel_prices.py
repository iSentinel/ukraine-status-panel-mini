#!/usr/bin/env python3
"""Collect the fuel prices and publish them as the branch "fuel-data".

The panels read one small file, fuel.json, from the branch "fuel-data" of
the repository (docs/FUEL_PRICES.md). This program does the whole round:

  1. downloads the file published last time (none on the very first run);
  2. runs tools/fuel_prices.py, which reads the sites of the chains; a
     chain that cannot be read now keeps its prices from the old file for
     a day;
  3. publishes the new file as the only commit of the branch "fuel-data"
     (each run replaces that commit, so the repository does not grow).

It is used in two places: by GitHub every four hours
(.github/workflows/fuel-prices.yml) and, where a chain does not answer
GitHub's servers, by a computer at home on a timer.

Examples:
    python3 tools/publish_fuel_prices.py --repo owner/name
    python3 tools/publish_fuel_prices.py --repo owner/name --dry-run
    python3 tools/publish_fuel_prices.py --help

A line for crontab that runs it every six hours, at 47 minutes past:
    47 */6 * * * cd /path/to/repository && python3 tools/publish_fuel_prices.py \\
        --repo owner/name >> ~/fuel-prices.log 2>&1

Pushing needs the right to write to the repository: on GitHub the job's
own token (the environment variable GITHUB_TOKEN), at home the git login
already set up on that computer.

Needs: Python 3.8+, git 2.29+, loguru (pip install loguru).
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import urllib.error
import urllib.request
from datetime import datetime, timezone
from pathlib import Path

from loguru import logger

from fuel_prices import TIMEOUT_SEC, USER_AGENT

BRANCH = "fuel-data"
FILE_NAME = "fuel.json"
COLLECTOR = Path(__file__).with_name("fuel_prices.py")
# Name and address written into the commit of the branch.
AUTHOR = ("fuel-price-collector", "fuel-price-collector@users.noreply.github.com")


def previous_url(repo):
    """The public address of the file published last time."""
    return f"https://raw.githubusercontent.com/{repo}/{BRANCH}/{FILE_NAME}"


def remote_url(repo, token):
    """Where to push: with the job's token on GitHub, plain at home."""
    login = f"x-access-token:{token}@" if token else ""
    return f"https://{login}github.com/{repo}.git"


class GitError(Exception):
    """A git command failed. The text never holds the address pushed to,
    because on GitHub that address carries the job's token."""


def download_previous(repo, target):
    """Save the file published last time to `target`; False when there is none."""
    request = urllib.request.Request(previous_url(repo),
                                     headers={"User-Agent": USER_AGENT})
    try:
        with urllib.request.urlopen(request, timeout=TIMEOUT_SEC) as answer:
            target.write_bytes(answer.read())
    except (urllib.error.URLError, OSError) as error:
        logger.info("no previous file ({}): every chain is read anew", error)
        return False
    return True


def collect(work, previous):
    """Run the collector; returns the new file, or None when it failed."""
    data = work / "data"
    data.mkdir()
    command = [sys.executable, str(COLLECTOR), "--out", str(data / FILE_NAME)]
    if previous:
        command += ["--previous", str(previous)]
    if subprocess.run(command, check=False).returncode != 0:
        return None
    return data / FILE_NAME


def git(folder, *words):
    """Run one git command in `folder`; raises GitError when it fails."""
    if subprocess.run(["git", "-C", str(folder), *words], check=False).returncode != 0:
        raise GitError(f"git {words[0]} failed")


def commit(folder, stamp):
    """Make `folder` a repository with one commit that holds the file.

    The repository of the project uses SHA-256 commit ids, so the new
    one must too.
    """
    name, email = AUTHOR
    git(folder, "init", "--quiet", "--object-format=sha256", f"--initial-branch={BRANCH}")
    git(folder, "add", FILE_NAME)
    git(folder, "-c", f"user.name={name}", "-c", f"user.email={email}",
        "commit", "--quiet", "-m", f"Fuel prices of {stamp}")


def utc_stamp():
    """The time now for the commit message, such as 2026-12-15T01:17Z."""
    return datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%MZ")


def add_to_summary(file):
    """On GitHub, show the published file on the page of the run."""
    summary = os.environ.get("GITHUB_STEP_SUMMARY")
    if summary:
        with open(summary, "a", encoding="utf-8") as page:
            page.write(file.read_text(encoding="utf-8"))


def parse_args(argv=None):
    """Read the command line."""
    parser = argparse.ArgumentParser(
        description=__doc__.split("\n")[0],
        epilog="See docs/FUEL_PRICES.md. The exit code is 0 after a "
               "publication, 1 when no chain could be read (nothing is "
               "published, the old file stays).")
    parser.add_argument("--repo", default=os.environ.get("GITHUB_REPOSITORY"),
                        help="repository as owner/name (on GitHub taken from "
                             "GITHUB_REPOSITORY)")
    parser.add_argument("--remote",
                        help="git address to push to, when it is not "
                             "https://github.com/<owner>/<name>.git (for "
                             "example an SSH address)")
    parser.add_argument("--dry-run", action="store_true",
                        help="collect and make the commit, but do not push")
    args = parser.parse_args(argv)
    if not args.repo or args.repo.count("/") != 1:
        parser.error("--repo owner/name is needed")
    return args


def publish(args, work):
    """One round in the folder `work`; returns the exit code."""
    previous = work / "previous.json"
    found = download_previous(args.repo, previous)
    file = collect(work, previous if found else None)
    if file is None:
        logger.error("nothing published: the old file stays")
        return 1
    commit(file.parent, utc_stamp())
    add_to_summary(file)
    if args.dry_run:
        logger.info("dry run: not pushed. The file: {}", file.read_text().strip())
        return 0
    remote = args.remote or remote_url(args.repo, os.environ.get("GITHUB_TOKEN"))
    git(file.parent, "push", "--quiet", "--force", remote, BRANCH)
    logger.success("published to the branch {} of {}", BRANCH, args.repo)
    return 0


def main(argv=None):
    """Collect and publish; returns the exit code."""
    args = parse_args(argv)
    work = Path(tempfile.mkdtemp(prefix="fuel-prices-"))
    try:
        return publish(args, work)
    except GitError as error:
        logger.error("{}: nothing published, the old file stays", error)
        return 1
    finally:
        shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
