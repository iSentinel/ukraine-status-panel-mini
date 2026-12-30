#!/usr/bin/env python3
"""Collect the fuel prices and publish them as the branch "fuel-data".

The panels read small files from the branch "fuel-data" of the
repository (docs/FUEL_PRICES.md): fuel.json with the prices of the chains
and fuel-average.json with the average prices of all Ukraine. This program
does the whole round:

  1. runs tools/fuel_prices.py, which reads the sites of the chains, and
     tools/fuel_average.py, which reads the average prices (AZS24);
  2. fetches the commit published now and adds from its files what they
     know better: a chain that cannot be read now keeps its prices for a
     day, the average for as long as its day is current (see
     AVERAGE_KEEP_HOURS), and a newer record is never replaced by an
     older one;
  3. publishes the new files as the only commit of the branch "fuel-data"
     (each run replaces that commit, so the repository does not grow).

When no chain can be read but the average was read now, only the
average is renewed: fuel.json is published again exactly as it was (the
panels keep ageing it), and the run still ends with exit code 1, so the
failure of the chains is seen. When neither can be read, nothing is
published.

It is used in two places: by GitHub every four hours
(.github/workflows/fuel-prices.yml) and, where a chain does not answer
GitHub's servers, by a computer at home on a timer. The two may run at
the same moment, so the push names the commit it replaces. When the
branch has changed in the meantime the push is refused; the program then
fetches the newer commit, merges again and tries once more (three tries
in all, the sites are not read again).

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
import random
import shutil
import subprocess
import sys
import tempfile
import time
from datetime import datetime, timezone
from pathlib import Path

from loguru import logger

from fuel_average import AREAS, AVERAGE_KEEP_HOURS, SOURCE
from fuel_prices import (CHAINS, KEEP_HOURS, file_text, load_previous,
                         merge_chains, write_file)

BRANCH = "fuel-data"
REF = f"refs/heads/{BRANCH}"
FILE_NAME = "fuel.json"                    # prices of the chains
AVERAGE_FILE_NAME = "fuel-average.json"   # average prices of all Ukraine
PRICE_FILES = (FILE_NAME, AVERAGE_FILE_NAME)  # all files of the branch
COLLECTOR = Path(__file__).with_name("fuel_prices.py")
AVERAGE_COLLECTOR = Path(__file__).with_name("fuel_average.py")
# Name and address written into the commit of the branch.
AUTHOR = ("fuel-price-collector", "fuel-price-collector@users.noreply.github.com")
MAX_TRIES = 3            # pushes tried when the branch keeps changing
RETRY_PAUSE_SEC = (1, 5)  # wait a random time in this range before the next try
GIT_TIMEOUT_SEC = 120    # a git command that takes longer is stopped
NO_SUCH_BRANCH = 2       # exit code of "git ls-remote --exit-code"


def remote_url(repo, token):
    """Where to fetch from and push to: with the job's token on GitHub,
    plain at home."""
    login = f"x-access-token:{token}@" if token else ""
    return f"https://{login}github.com/{repo}.git"


class GitError(Exception):
    """A git command failed. The text never holds the address of the
    repository, because on GitHub that address carries the job's token."""


def run_git(folder, *words):
    """Run one git command in `folder`; returns the finished process.

    Raises GitError when the command takes longer than GIT_TIMEOUT_SEC.
    """
    try:
        return subprocess.run(["git", "-C", str(folder), *words], check=False,
                              stdout=subprocess.PIPE, text=True,
                              timeout=GIT_TIMEOUT_SEC)
    except subprocess.TimeoutExpired:
        # "from None": the original error names the whole command line.
        raise GitError(f"git {words[0]} took too long") from None


def git(folder, *words):
    """Run one git command in `folder` and return what it printed.

    Raises GitError when the command fails.
    """
    done = run_git(folder, *words)
    if done.returncode != 0:
        raise GitError(f"git {words[0]} failed")
    return done.stdout.strip()


def collect(work, collector=COLLECTOR):
    """Run one collector; returns the records read now, or None when it failed."""
    file = work / f"{collector.stem}.json"
    command = [sys.executable, str(collector), "--out", str(file)]
    if subprocess.run(command, check=False).returncode != 0:
        return None
    return load_previous(file)


def collect_average(work):
    """Run the collector of the average prices; returns its records ({}
    when it could not read them: the average is not needed to publish)."""
    return collect(work, AVERAGE_COLLECTOR) or {}


def published_records(folder, name):
    """The records of the file `name` in the fetched commit ({} when the
    commit has no usable file of that name)."""
    shown = run_git(folder, "show", f"FETCH_HEAD:{name}")
    if shown.returncode != 0:
        logger.warning("the published commit has no {}", name)
        return {}
    copy = folder / f"published-{name}"
    copy.write_text(shown.stdout, encoding="utf-8")
    return load_previous(copy)


def fetch_published(folder, remote):
    """Fetch the commit published now into the repository `folder`.

    Returns the id of that commit and the records of its files, by file
    name. The id is "" when the branch does not exist yet; the records of
    a file are {} when there is no usable file. Raises GitError when the
    remote cannot be reached.
    """
    nothing = {name: {} for name in PRICE_FILES}
    listing = run_git(folder, "ls-remote", "--exit-code", remote, REF)
    if listing.returncode == NO_SUCH_BRANCH:
        logger.info("the branch {} does not exist yet", BRANCH)
        return "", nothing
    if listing.returncode != 0:
        raise GitError("git ls-remote failed")
    git(folder, "fetch", "--quiet", "--depth=1", remote, REF)
    commit_id = git(folder, "rev-parse", "FETCH_HEAD")
    return commit_id, {name: published_records(folder, name) for name in nothing}


def start_repository(folder, branch=BRANCH):
    """Make `folder` an empty repository on `branch` ("fuel-data" here;
    tools/publish_mono_rates.py names its own).

    The repository of the project uses SHA-256 commit ids, so the new
    one must too.
    """
    folder.mkdir()
    git(folder, "init", "--quiet", "--object-format=sha256", f"--initial-branch={branch}")


def keep_published_chains(folder, published):
    """Put the published fuel.json back into `folder` unchanged.

    Used when no chain could be read now: the file of the chains stays
    exactly as it is (same prices, same times), so only the average is
    renewed. `published` holds its records; when it has none (no branch
    yet or a broken file) fuel.json is left out of the commit.
    """
    if published:
        shutil.copyfile(folder / f"published-{FILE_NAME}", folder / FILE_NAME)


def publisher_provenance():
    """Identify the publisher and its checkout without exposing a host or token."""
    in_actions = os.environ.get("GITHUB_ACTIONS") == "true"
    origin = "github-actions" if in_actions else "local"
    try:
        revision = git(Path(__file__).resolve().parent, "rev-parse", "HEAD")
    except GitError:
        revision = "unknown"
    if len(revision) not in (40, 64) or any(c not in "0123456789abcdef" for c in revision):
        revision = "unknown"
    return f"Publisher: {origin}\nCheckout: {revision}"


def commit(folder, stamp):
    """Make the one commit of the repository `folder`: it holds the files
    of prices that are there (and nothing else, such as the copies of the
    published files)."""
    files = [file for file in PRICE_FILES if (folder / file).exists()]
    commit_files(folder, files, f"Fuel prices of {stamp}", AUTHOR)


def commit_files(folder, files, title, author):
    """Commit `files` of the repository `folder` under the first line
    `title`, as `author` (name, address). The message also says who
    published (publisher_provenance)."""
    name, email = author
    git(folder, "add", *files)
    git(folder, "-c", f"user.name={name}", "-c", f"user.email={email}",
        "commit", "--quiet", "-m", title, "-m", publisher_provenance())


def prepare(folder, remote, fresh, average=None):
    """Make in the new folder `folder` the commit to publish.

    The chains read now (`fresh`) and the average read now (`average`,
    may be None or {}) are merged with the files published at this
    moment. When `fresh` is empty, the published fuel.json is kept as it
    is (see keep_published_chains). The average file is left out when
    there is no usable average at all. Returns the id of the published
    commit, which the push must replace ("" when the branch does not
    exist yet).
    """
    start_repository(folder)
    expected, published = fetch_published(folder, remote)
    now = int(time.time())
    if fresh:
        chains = merge_chains(list(CHAINS), fresh, published[FILE_NAME], now,
                              KEEP_HOURS * 3600)
        write_file(folder / FILE_NAME, file_text(chains, now))
    else:
        keep_published_chains(folder, published[FILE_NAME])
    areas = merge_chains(list(AREAS), average or {}, published[AVERAGE_FILE_NAME],
                         now, AVERAGE_KEEP_HOURS * 3600)
    if areas:
        write_file(folder / AVERAGE_FILE_NAME, file_text(areas, now, SOURCE))
    commit(folder, utc_stamp())
    return expected


def push(folder, remote, expected, branch=BRANCH):
    """Publish the commit of `folder` as `branch`, but only in place of
    `expected`.

    Git refuses the push when the branch no longer points at the commit
    `expected` (for "": when the branch exists by now), so the work of
    another run is never overwritten unseen. Returns False when the push
    was refused or failed.
    """
    ref = f"refs/heads/{branch}"
    lease = f"--force-with-lease={ref}:{expected}"
    return run_git(folder, "push", "--quiet", lease, remote, f"{branch}:{ref}").returncode == 0


def utc_stamp():
    """The time now for the commit message, such as 2026-12-15T01:17Z."""
    return datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%MZ")


def price_texts(folder):
    """The text of each price file in `folder`, one after the other."""
    return "".join((folder / name).read_text(encoding="utf-8")
                   for name in PRICE_FILES if (folder / name).exists())


def add_to_summary(folder):
    """On GitHub, show the published files on the page of the run."""
    summary = os.environ.get("GITHUB_STEP_SUMMARY")
    if not summary:
        return
    with open(summary, "a", encoding="utf-8") as page:
        if not (folder / AVERAGE_FILE_NAME).is_file():
            message = "No usable fuel-average.json. Check the AZS24 collector."
            print(f"::warning::{message}")
            page.write(f"**Warning** {message}\n\n")
        page.write(price_texts(folder))


def parse_args(argv=None):
    """Read the command line."""
    parser = argparse.ArgumentParser(
        description=__doc__.split("\n")[0],
        epilog="See docs/FUEL_PRICES.md. The exit code is 0 after a "
               "publication, 1 when no chain could be read (then only a "
               "fresh average is published, fuel.json stays as it is; "
               "without a fresh average nothing is published).")
    parser.add_argument("--repo", default=os.environ.get("GITHUB_REPOSITORY"),
                        help="repository as owner/name (on GitHub taken from "
                             "GITHUB_REPOSITORY)")
    parser.add_argument("--remote",
                        help="git address to push to, when it is not "
                             "https://github.com/<owner>/<name>.git (for "
                             "example an SSH address)")
    parser.add_argument("--dry-run", action="store_true",
                        help="collect, merge and make the commit, but do not push")
    args = parser.parse_args(argv)
    if not args.repo or args.repo.count("/") != 1:
        parser.error("--repo owner/name is needed")
    return args


def publish(args, work):
    """One round in the folder `work`; returns the exit code.

    The code is 1 whenever no chain could be read, even when the average
    alone was published: the failure of the chains must not go unseen.
    """
    fresh = collect(work) or {}
    average = collect_average(work)
    if not fresh and not average:
        logger.error("nothing published: the old files stay")
        return 1
    if not fresh:
        logger.error("no chain could be read: only the average is renewed, "
                     "fuel.json stays as it is")
    code = push_round(args, work, fresh, average)
    return code if fresh else 1


def push_round(args, work, fresh, average):
    """Make the commit and push it, trying again when the branch changed
    in the meantime; returns the exit code."""
    remote = args.remote or remote_url(args.repo, os.environ.get("GITHUB_TOKEN"))
    refused = None   # the commit the last refused push wanted to replace
    for attempt in range(1, MAX_TRIES + 1):
        folder = work / f"try{attempt}"
        expected = prepare(folder, remote, fresh, average)
        if args.dry_run:
            logger.info("dry run: not pushed. The files: {}",
                        price_texts(folder).strip())
            return 0
        if expected == refused:
            # The branch did not change, so the push failed for another reason.
            raise GitError("git push failed")
        commit_id = git(folder, "rev-parse", "HEAD")
        files = git(folder, "ls-tree", "--name-only", "HEAD").splitlines()
        if push(folder, remote, expected):
            add_to_summary(folder)
            logger.success("published to the branch {} of {}: commit {}, files {}",
                           BRANCH, args.repo, commit_id, ", ".join(files))
            return 0
        logger.warning("the push was not accepted (try {} of {})", attempt, MAX_TRIES)
        refused = expected
        time.sleep(random.uniform(*RETRY_PAUSE_SEC))
    logger.error("the branch changed during every try: nothing published")
    return 1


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
