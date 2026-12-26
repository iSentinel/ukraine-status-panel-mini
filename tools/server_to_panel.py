#!/usr/bin/env python3
"""Send the state of Proxmox or of a GitHub repository to the panel.

The values appear on the "Home server" screen (docs/LOCAL_API.md):

    proxmox   processor, memory, the fullest storage and running guests
    github    result of the checks on the main branch, passed runs, open
              pull requests and open issues

Each call reads the source once and sends the values once, so run the
script again and again, for example with cron. First switch the screen on:
Screens -> Screen rotation -> Home server. Setup step by step:
docs/SERVER_SCREENS.md.

The keys stay on this computer and never go to the panel. Put them into
environment variables, not on the command line, where other users of the
computer can see them:

    PROXMOX_TOKEN   user@realm!name=secret, with the role PVEAuditor
    GITHUB_TOKEN    needed for a private repository, or to ask more often
                    than every 5 minutes
    PANEL_PASSWORD  the web password of the panel, if it has one

A value that is not known is shown as a dash, never as zero. When the
source does not answer, nothing is sent: the panel marks the last values
as old and later takes the screen out of the rotation by itself.

Examples:
    python3 tools/server_to_panel.py proxmox --url https://192.168.1.5:8006 \\
        --ca pve-root-ca.pem --panel http://192.168.1.50
    python3 tools/server_to_panel.py github --repo owner/name --show --lang en

Needs: Python 3.8+, loguru (pip install loguru) and the file
ups_to_panel.py in the same folder.
"""

import argparse
import json
import os
import re
import ssl
import sys
import urllib.error
import urllib.request

from loguru import logger

from ups_to_panel import TIMEOUT, encode, send

MAX_ANSWER = 8 * 1024 * 1024    # bytes; no answer of a source is longer
RUNS = 20                       # how many of the last GitHub runs are counted
GITHUB = "https://api.github.com"
FAILED = {"failure", "timed_out", "startup_failure"}    # results of a failed run
NO_RESULT = {"skipped", "neutral"}      # the run had nothing to check

# Percent: above the first number a value is yellow, above the second red.
LIMITS = {"cpu": (80, 95), "memory": (85, 95), "storage": (80, 90)}

WORDS = {
    "uk": {"cpu": "Процесор", "memory": "Пам'ять", "storage": "Сховище",
           "guests": "ВМ працюють", "nodes": "Сервери", "checks": "Перевірки",
           "passed": "Успішні", "pulls": "Відкриті PR", "issues": "Задачі",
           "ok": "успішно", "bad": "помилка", "wait": "тривають", "unclear": "неясно"},
    "ru": {"cpu": "Процессор", "memory": "Память", "storage": "Хранилище",
           "guests": "ВМ работают", "nodes": "Серверы", "checks": "Проверки",
           "passed": "Успешные", "pulls": "Открытые PR", "issues": "Задачи",
           "ok": "успешно", "bad": "ошибка", "wait": "идут", "unclear": "неясно"},
    "en": {"cpu": "CPU", "memory": "Memory", "storage": "Storage",
           "guests": "VMs running", "nodes": "Servers", "checks": "Checks",
           "passed": "Passed", "pulls": "Open PRs", "issues": "Issues",
           "ok": "passed", "bad": "failed", "wait": "running", "unclear": "unclear"},
}


def fetch(url, authorization="", ca_file=None):
    """Read JSON from `url`; returns the data and the header "Link"."""
    # The certificate and the name of the server are always checked. A file
    # given by the user holds the server's own certificate authority. The
    # one Proxmox makes lacks some fields that new versions of Python want,
    # so only that extra check of the form is switched off for it.
    context = ssl.create_default_context(cafile=ca_file)
    if ca_file:
        context.verify_flags &= ~ssl.VERIFY_X509_STRICT
    request = urllib.request.Request(url, headers={"User-Agent": "server-to-panel"})
    if authorization:
        # "Unredirected": the key is not sent on to another address.
        request.add_unredirected_header("Authorization", authorization)
    handlers = [urllib.request.HTTPSHandler(context=context)]
    if ca_file:
        # A server at home: never go through a proxy.
        handlers.append(urllib.request.ProxyHandler({}))
    with urllib.request.build_opener(*handlers).open(request, timeout=TIMEOUT) as answer:
        return json.loads(answer.read(MAX_ANSWER)), answer.headers.get("Link", "")


# --- Proxmox ----------------------------------------------------------------

def percent(used, total):
    """How many percent of `total` are used, or None when not known."""
    return round(100 * used / total) if used is not None and total else None


def total_of(entries, name):
    """The sum of the field `name`, or None when an entry does not have it."""
    values = [entry.get(name) for entry in entries]
    return sum(values) if values and None not in values else None


def level(name, value):
    """The colour for a value in percent; empty for the usual colour."""
    yellow, red = LIMITS[name]
    if value is None or value <= yellow:
        return {}
    return {"st": "bad" if value > red else "warn"}


def busy_processors(nodes):
    """Processor load of all servers together, a larger one counts more."""
    if any("cpu" not in node or "maxcpu" not in node for node in nodes):
        return None
    return percent(sum(node["cpu"] * node["maxcpu"] for node in nodes),
                   total_of(nodes, "maxcpu"))


def proxmox_items(resources, words):
    """The four values made from the list /cluster/resources."""
    nodes = [entry for entry in resources if entry["type"] == "node"]
    online = [node for node in nodes if node.get("status") == "online"]
    guests = [entry for entry in resources
              if entry["type"] in ("qemu", "lxc") and not entry.get("template")]
    running = sum(guest.get("status") == "running" for guest in guests)
    storages = [percent(entry.get("disk"), entry.get("maxdisk")) for entry in resources
                if entry["type"] == "storage" and entry.get("status") == "available"]
    fullest = max((used for used in storages if used is not None), default=None)
    values = {"cpu": busy_processors(online),
              "memory": percent(total_of(online, "mem"), total_of(online, "maxmem")),
              "storage": fullest}
    items = [{"name": words[name], "v": value, "u": "%", "d": 0, **level(name, value)}
             for name, value in values.items()]
    # No guests in the list can also mean that the key may not see them.
    items.append({"name": words["guests"],
                  "v": f"{running}/{len(guests)}" if guests else None})
    if len(online) < len(nodes):
        # A server that is off matters more than the load of the others.
        items[0] = {"name": words["nodes"], "v": f"{len(online)}/{len(nodes)}", "st": "bad"}
    return items


def read_proxmox(options, words):
    """Ask Proxmox once; returns the values for the panel."""
    token = os.environ.get("PROXMOX_TOKEN", "")
    if not token:
        raise ValueError("the environment variable PROXMOX_TOKEN is not set")
    answer, _ = fetch(options.url.rstrip("/") + "/api2/json/cluster/resources",
                      "PVEAPIToken=" + token, options.ca)
    return proxmox_items(answer["data"], words)


# --- GitHub -----------------------------------------------------------------

def checks_item(runs, words):
    """The state of the main branch: the newest run of every workflow.

    "Passed" needs a success and nothing against it. A run that was
    cancelled, waits for a person or ended in a way this script does not
    know makes the state unclear, never green.
    """
    newest = {}
    for run in runs:            # the newest run comes first
        newest.setdefault(run["workflow_id"], run)
    results = {run["conclusion"] for run in newest.values()} - NO_RESULT
    if results & FAILED:
        return {"name": words["checks"], "v": words["bad"], "st": "bad"}
    if None in results:         # a run that has not ended has no conclusion
        return {"name": words["checks"], "v": words["wait"], "st": "warn"}
    if results - {"success"}:
        return {"name": words["checks"], "v": words["unclear"], "st": "warn"}
    if results:
        return {"name": words["checks"], "v": words["ok"], "st": "ok"}
    return {"name": words["checks"], "v": None}


def passed_item(runs, words):
    """How many of the last runs passed; cancelled ones do not count."""
    results = [run["conclusion"] for run in runs]
    passed = results.count("success")
    total = passed + sum(results.count(bad) for bad in FAILED)
    return {"name": words["passed"], "v": f"{passed}/{total}" if total else None}


def open_pulls(first_page, link):
    """The number of open pull requests, asked for one per page.

    The header "Link" then names the number of the last page. Without the
    header there is only one page, with one pull request or none.
    """
    last = re.search(r'[?&]page=(\d+)[^>]*>; rel="last"', link)
    return int(last.group(1)) if last else len(first_page)


def read_github(options, words):
    """Ask GitHub three times; returns the values for the panel."""
    token = os.environ.get("GITHUB_TOKEN", "")
    authorization = "Bearer " + token if token else ""
    address = f"{GITHUB}/repos/{options.repo}"
    about, _ = fetch(address, authorization)
    pulls = open_pulls(*fetch(f"{address}/pulls?state=open&per_page=1", authorization))
    branch = urllib.request.quote(about["default_branch"], safe="")
    answer, _ = fetch(f"{address}/actions/runs?branch={branch}&per_page={RUNS}", authorization)
    # A pull request can come from a branch of the same name in a copy of
    # the repository; it says nothing about the main branch.
    runs = [run for run in answer["workflow_runs"] if run["event"] != "pull_request"]
    return [checks_item(runs, words), passed_item(runs, words),
            {"name": words["pulls"], "v": pulls},
            # GitHub counts the pull requests as issues too.
            {"name": words["issues"], "v": max(0, about["open_issues_count"] - pulls)}]


# --- Sending ----------------------------------------------------------------

def repository(text):
    """Check the name of a repository from the command line."""
    if not re.fullmatch(r"[\w.-]+/[\w.-]+", text, re.ASCII):
        raise argparse.ArgumentTypeError("write it as owner/name")
    return text


def secure_address(text):
    """Check the address of Proxmox: the key is sent only over HTTPS."""
    if not text.startswith("https://"):
        raise argparse.ArgumentTypeError("the address must start with https://")
    return text


def arguments(argv):
    """Read the command line."""
    common = argparse.ArgumentParser(add_help=False)
    where = common.add_mutually_exclusive_group(required=True)
    where.add_argument("--panel", help="address of the panel, such as http://192.168.1.50")
    where.add_argument("--show", action="store_true", help="print the text, send nothing")
    common.add_argument("--title", help="title of the screen (default: Proxmox or GitHub)")
    common.add_argument("--lang", choices=sorted(WORDS), default="uk",
                        help="language of the words on the screen (default: uk)")
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sources = parser.add_subparsers(dest="source", required=True)
    proxmox = sources.add_parser("proxmox", parents=[common], help="a Proxmox VE server")
    proxmox.add_argument("--url", required=True, type=secure_address,
                         help="its address, such as https://192.168.1.5:8006")
    proxmox.add_argument("--ca", help="its file /etc/pve/pve-root-ca.pem; not needed "
                                      "when the server has a public certificate")
    # How long the values stay fresh and then stay as old ones, in seconds.
    proxmox.set_defaults(name="Proxmox", read=read_proxmox, ttl=180, keep=600)
    github = sources.add_parser("github", parents=[common], help="a GitHub repository")
    github.add_argument("--repo", required=True, type=repository, help="its name: owner/name")
    github.set_defaults(name="GitHub", read=read_github, ttl=900, keep=1800)
    return parser.parse_args(argv)


def screen(options):
    """Read the source and make the text for the panel."""
    return encode({"title": options.title or options.name, "ttl": options.ttl,
                   "keep": options.keep, "items": options.read(options, WORDS[options.lang])})


def main(argv=None):
    """Read the source once and send or print its state; 0 when all went well."""
    options = arguments(argv)
    try:
        body = screen(options)
    except urllib.error.HTTPError as error:
        logger.error("{} refused the request: {}", options.source, error)
        return 1
    except (OSError, ValueError, KeyError, TypeError) as error:
        logger.error("No values from {}: {}", options.source, error)
        return 1
    if options.show:
        print(body.decode("utf-8"))
        return 0
    try:
        send(options.panel, body, os.environ.get("PANEL_PASSWORD", ""))
    except urllib.error.HTTPError as error:
        logger.error("The panel refused the values: {} {}", error.code,
                     error.read(200).decode("utf-8", "replace"))
        return 1
    except OSError as error:
        logger.error("The values were not sent: {}", error)
        return 1
    logger.info("The state of {} is on the panel", options.source)
    return 0


if __name__ == "__main__":
    sys.exit(main())
