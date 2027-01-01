#!/usr/bin/env python3
"""Show which ciphers the servers of the panel accept.

The panel offers a list of ciphers (kCiphers in src/MiniClient.cpp) and each
server picks one. This tool asks every HTTPS server named in src/ and prints
a table: what the server picks from that list, what it picks when it is also
offered ciphers that the firmware leaves out (CCM), and how many ciphers of
the list it takes. A server that picks nothing from the whole list is an
error, because that list is what the panel offers. So is one that takes fewer
than two ciphers: it could become unreachable when it changes its settings.

One server gets a shorter list, only for its RSA certificate (kRsaCiphers).
It has a table of its own, with the answers to that list.

It needs a direct connection to the Internet: behind a proxy that opens the
encryption the answers are those of the proxy.

Examples:
    python3 tools/check_server_ciphers.py
    python3 tools/check_server_ciphers.py --host siren.pp.ua
"""
import argparse
import re
import socket
import ssl
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from loguru import logger

SRC = Path(__file__).resolve().parents[1] / "src"
TIMEOUT = 8          # seconds for one connection
LEAST_ACCEPTED = 2   # a server has to take that many ciphers of the panel
# Left out by tools/leave_out_unused.py. OpenSSL no longer has 3DES, the
# other one left out, which the library offered last.
LEFT_OUT = ("ECDHE-ECDSA-AES128-CCM", "ECDHE-ECDSA-AES256-CCM", "AES128-CCM", "AES256-CCM")


def client_code():
    """The source that has the lists of ciphers and the requests."""
    return (SRC / "MiniClient.cpp").read_text(encoding="utf-8")


def panel_ciphers(name="kCiphers"):
    """OpenSSL names of the ciphers in the list `name`, the best first."""
    block = re.search(rf"\b{name}\[\] PROGMEM=\{{(.*?)\}}", client_code(), re.S).group(1)
    return [openssl_name(cipher) for cipher in re.findall(r"BR_TLS_(\w+)", block)]


def rsa_only_hosts():
    """Servers whose request sets rsaOnly, so that they get kRsaCiphers."""
    code = client_code()
    requests = re.findall(r"FetchRequest rq\{(k\w+)[^;]*;\s*rq\.rsaOnly=true", code)
    return [re.search(rf'\b{url}\[\][^"]*"https://([\w.-]+)', code).group(1) for url in requests]


def openssl_name(name):
    """The OpenSSL name of a cipher.

    "ECDHE_RSA_WITH_AES_128_GCM_SHA256" is "ECDHE-RSA-AES128-GCM-SHA256".
    OpenSSL does not name the RSA key exchange and the CBC mode.
    """
    keys, cipher = name.split("_WITH_")
    cipher = cipher.replace("AES_", "AES").replace("_CBC", "")
    cipher = cipher.replace("CHACHA20_POLY1305_SHA256", "CHACHA20_POLY1305")
    prefix = "" if keys == "RSA" else keys + "_"
    return (prefix + cipher).replace("_", "-")


def panel_hosts():
    """Every server that a text in src/ names with https://, sorted."""
    hosts = set()
    for path in SRC.glob("Mini*"):
        for line in path.read_text(encoding="utf-8").splitlines():
            if not line.lstrip().startswith(("//", "*", "/*")):
                hosts.update(re.findall(r'"https://([\w.-]+\.\w+)[/"]', line))
    return sorted(hosts)


def pick(host, ciphers):
    """The cipher `host` picks from `ciphers`, or "" when it takes none."""
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    context.check_hostname = False       # only the cipher is of interest
    context.verify_mode = ssl.CERT_NONE
    context.maximum_version = ssl.TLSVersion.TLSv1_2   # the newest the panel has
    context.set_ciphers(":".join(ciphers) + ":@SECLEVEL=0")
    context.set_ecdh_curve("prime256v1")   # trial: the only curve offered
    try:
        with socket.create_connection((host, 443), TIMEOUT) as plain:
            with context.wrap_socket(plain, server_hostname=host) as secure:
                return secure.cipher()[0]
    except (ssl.SSLError, ConnectionResetError):
        return ""


def answers_computer(host):
    """True when `host` answers the usual offer of this computer."""
    context = ssl.create_default_context()
    context.check_hostname = False
    context.verify_mode = ssl.CERT_NONE
    try:
        with socket.create_connection((host, 443), TIMEOUT) as plain:
            with context.wrap_socket(plain, server_hostname=host):
                return True
    except OSError:
        return False


def ask(host, ciphers):
    """What `host` picks and takes; None when it answers nobody here.

    Returns (picked from `ciphers`, picked from those and LEFT_OUT, list of
    accepted ciphers).
    """
    try:
        return (pick(host, ciphers), pick(host, [*ciphers, *LEFT_OUT]),
                [name for name in ciphers if pick(host, [name])])
    except OSError as error:
        if answers_computer(host):   # only the offer of the panel fails
            logger.error("{}: answers this computer, not the panel ({})", host, error)
            return "", "", []
        logger.warning("{}: no connection, also not with the usual offer of this computer ({})",
                       host, error)
        return None


def table(answers):
    """The answers {host: ask()} as lines of a Markdown table."""
    lines = ["| Server | Picks | With CCM offered too | Takes | ECDSA / RSA key |",
             "| --- | --- | --- | ---: | --- |"]
    for host, answer in answers.items():
        if answer is None:
            lines.append(f"| {host} | no connection | | | |")
            continue
        picked, before, accepted = answer
        ecdsa = sum("ECDSA" in name for name in accepted)
        lines.append(f"| {host} | {picked or 'none'} | {before or 'none'} | "
                     f"{len(accepted)} | {ecdsa} / {len(accepted) - ecdsa} |")
    return lines


def parse_args():
    """Read the command line."""
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--host", action="append",
                        help="ask only this server (may be given several times)")
    return parser.parse_args()


def report(title, hosts, ciphers):
    """Ask `hosts`, print their table; True when all answers are good."""
    with ThreadPoolExecutor(8) as pool:
        answers = dict(zip(hosts, pool.map(lambda host: ask(host, ciphers), hosts)))
    print("\n".join([f"**{title}**", "", *table(answers), ""]))
    poor = [host for host, answer in answers.items()
            if answer and (not answer[0] or len(answer[2]) < LEAST_ACCEPTED)]
    if poor:
        logger.error("nothing picked from the offer of the panel, or too few common "
                     "ciphers: {}", ", ".join(poor))
    return not poor and any(answers.values())


def main():
    """Ask all servers; 0 when each one reached takes enough ciphers."""
    asked = parse_args().host
    rsa_only = [host for host in rsa_only_hosts() if not asked or host in asked]
    general = [host for host in asked or panel_hosts() if host not in rsa_only]
    good = True
    if general:
        good = report("General list (kCiphers)", general, panel_ciphers())
    if rsa_only:
        good &= report("Only for the RSA certificate (kRsaCiphers)", rsa_only,
                       panel_ciphers("kRsaCiphers"))
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
