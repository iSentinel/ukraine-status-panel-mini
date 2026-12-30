#!/usr/bin/env python3
"""Collect the monobank rates and publish them as the branch "rates-data".

The SmallTV Ultra and the other ESP8266 panels cannot receive the
bank's own list of rates (docs/MONOBANK_RATES_FILE.md), so they read a
small file, monobank.json, from the branch "rates-data" of the
repository. This program does the whole round:

  1. runs the reader of tools/mono_rates.py, which asks the bank once
     and keeps the three pairs the panel shows;
  2. publishes the file as the only commit of the branch "rates-data"
     (each run replaces that commit, so the repository does not grow).

When the bank cannot be read, nothing is published: the old file stays
and the panels show its rates as old.

It is used by GitHub several times a day (.github/workflows/mono-rates.yml;
GitHub starts scheduled jobs rarely and not on time). It
may also run on a timer on a computer at home, if the bank stops
answering GitHub's servers. The two may run at the same moment, so the
push names the commit it replaces. Before each push the program reads
the file published at that moment: when that file is as new as its own
or newer, it publishes nothing, so newer rates are never replaced by
older ones. A refused push means that the other one has just published;
the program then looks at the branch again in the same way (three tries
in all, the bank is not asked again).

Examples:
    python3 tools/publish_mono_rates.py --repo owner/name
    python3 tools/publish_mono_rates.py --repo owner/name --dry-run
    python3 tools/publish_mono_rates.py --help

A line for crontab that runs it every hour, at 11 minutes past:
    11 * * * * cd /path/to/repository && python3 tools/publish_mono_rates.py \\
        --repo owner/name >> ~/mono-rates.log 2>&1

Pushing needs the right to write to the repository: on GitHub the job's
own token (the environment variable GITHUB_TOKEN), at home the git login
already set up on that computer.

Needs: Python 3.8+, git 2.29+, loguru (pip install loguru).
"""
import argparse
import os
import random
import shutil
import sys
import tempfile
import time
from pathlib import Path

from loguru import logger

from mono_rates import file_time, read_rates
# The git steps are the ones of the fuel price publisher.
from publish_fuel_prices import (MAX_TRIES, NO_SUCH_BRANCH, RETRY_PAUSE_SEC,
                                 GitError, commit_files, git, push,
                                 remote_url, run_git, start_repository,
                                 utc_stamp)

BRANCH = "rates-data"
REF = f"refs/heads/{BRANCH}"
FILE_NAME = "monobank.json"
# Name and address written into the commit of the branch.
AUTHOR = ("rates-collector", "rates-collector@users.noreply.github.com")


def fetch_published(folder, remote):
    """Fetch the commit published now into the repository `folder`.

    Returns the id of that commit and the text of its file. The id is ""
    when the branch does not exist yet; the text is "" when the commit
    has no such file. Raises GitError when the remote cannot be reached.
    """
    listing = run_git(folder, "ls-remote", "--exit-code", remote, REF)
    if listing.returncode == NO_SUCH_BRANCH:
        logger.info("the branch {} does not exist yet", BRANCH)
        return "", ""
    if listing.returncode != 0:
        raise GitError("git ls-remote failed")
    git(folder, "fetch", "--quiet", "--depth=1", remote, REF)
    shown = run_git(folder, "show", f"FETCH_HEAD:{FILE_NAME}")
    text = shown.stdout if shown.returncode == 0 else ""
    return git(folder, "rev-parse", "FETCH_HEAD"), text


def prepare(folder, remote, text):
    """Make in the new folder `folder` the commit with the file `text`.

    Returns the id of the published commit, which the push must replace
    ("" when the branch does not exist yet), and whether that commit
    already holds a file as new as `text` or newer. The two belong
    together: the push replaces exactly the commit whose file was
    compared, so newer rates published in between are never lost.
    """
    start_repository(folder, BRANCH)
    expected, published = fetch_published(folder, remote)
    (folder / FILE_NAME).write_text(text, encoding="utf-8")
    commit_files(folder, [FILE_NAME], f"monobank rates of {utc_stamp()}", AUTHOR)
    return expected, file_time(published) >= file_time(text)


def add_to_summary(text):
    """On GitHub, show the published file on the page of the run."""
    summary = os.environ.get("GITHUB_STEP_SUMMARY")
    if summary:
        with open(summary, "a", encoding="utf-8") as page:
            page.write(text)


def parse_args(argv=None):
    """Read the command line."""
    parser = argparse.ArgumentParser(
        description=__doc__.split("\n")[0],
        epilog="See docs/MONOBANK_RATES_FILE.md. The exit code is 0 after "
               "a publication and 1 when nothing was published.")
    parser.add_argument("--repo", default=os.environ.get("GITHUB_REPOSITORY"),
                        help="repository as owner/name (on GitHub taken from "
                             "GITHUB_REPOSITORY)")
    parser.add_argument("--remote",
                        help="git address to push to, when it is not "
                             "https://github.com/<owner>/<name>.git (for "
                             "example an SSH address)")
    parser.add_argument("--json", help="saved copy of the bank's answer to "
                        "read in place of the bank, for trying the program")
    parser.add_argument("--dry-run", action="store_true",
                        help="read the rates and make the commit, but do not push")
    args = parser.parse_args(argv)
    if not args.repo or args.repo.count("/") != 1:
        parser.error("--repo owner/name is needed")
    return args


def push_round(args, work, text):
    """Make the commit and push it, trying again when the branch changed
    in the meantime; returns the exit code."""
    remote = args.remote or remote_url(args.repo, os.environ.get("GITHUB_TOKEN"))
    refused = None   # the commit the last refused push wanted to replace
    for attempt in range(1, MAX_TRIES + 1):
        folder = work / f"try{attempt}"
        expected, newer_published = prepare(folder, remote, text)
        if newer_published:
            logger.info("a file as new or newer is already published: left as it is")
            return 0
        if args.dry_run:
            logger.info("dry run: not pushed. The file: {}", text.strip())
            return 0
        if expected == refused:
            # The branch did not change, so the push failed for another reason.
            raise GitError("git push failed")
        if push(folder, remote, expected, BRANCH):
            add_to_summary(text)
            logger.success("published to the branch {} of {}: commit {}",
                           BRANCH, args.repo, git(folder, "rev-parse", "HEAD"))
            return 0
        logger.warning("the push was not accepted (try {} of {})", attempt, MAX_TRIES)
        refused = expected
        time.sleep(random.uniform(*RETRY_PAUSE_SEC))
    logger.error("the branch changed during every try: nothing published")
    return 1


def main(argv=None):
    """Collect and publish; returns the exit code."""
    args = parse_args(argv)
    text = read_rates(args.json)
    if text is None:
        logger.error("nothing published: the old file stays")
        return 1
    work = Path(tempfile.mkdtemp(prefix="mono-rates-"))
    try:
        return push_round(args, work, text)
    except GitError as error:
        logger.error("{}: nothing published, the old file stays", error)
        return 1
    finally:
        shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
