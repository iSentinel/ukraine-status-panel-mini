"""Host tests of tools/server_to_panel.py: made-up Proxmox, GitHub and panel.

The made-up Proxmox has certificates made with the same openssl commands as
a real one (gen_pve_ssl_cert in PVE/Cluster/Setup.pm of pve-cluster).
"""
import io
import json
import os
import ssl
import subprocess
import sys
import tempfile
import threading
import unittest
import urllib.error
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import server_to_panel as tool

GIB = 1024 ** 3
SECRET = "panel@pve!panel=01234567-89ab-cdef-0123-456789abcdef"


def node(name="pve", **changes):
    """One server of the list /cluster/resources."""
    return dict({"type": "node", "node": name, "status": "online", "cpu": 0.25,
                 "maxcpu": 8, "mem": 12 * GIB, "maxmem": 32 * GIB}, **changes)


def guest(status="running", kind="qemu", **changes):
    """One guest of the list."""
    return dict({"type": kind, "status": status}, **changes)


def storage(disk, status="available"):
    """One storage of 100 GiB of the list."""
    return {"type": "storage", "status": status, "disk": disk * GIB, "maxdisk": 100 * GIB}


ONE_SERVER = [node(), guest(), guest(kind="lxc"), guest("stopped"),
              guest("stopped", template=1), storage(30), storage(62),
              {"type": "sdn", "status": "ok"}]


def run(conclusion, workflow=1, event="push"):
    """One run of a GitHub workflow."""
    return {"workflow_id": workflow, "conclusion": conclusion, "event": event}


class ProxmoxTests(unittest.TestCase):
    def shown(self, resources):
        """The names, values and colours for the list `resources`."""
        items = tool.proxmox_items(resources, tool.WORDS["en"])
        return [(item["name"], item["v"], item.get("st")) for item in items]

    def test_one_server(self):
        self.assertEqual(self.shown(ONE_SERVER), [
            ("CPU", 25, None), ("Memory", 38, None), ("Storage", 62, None),
            ("VMs running", "2/3", None)])

    def test_cluster_counts_the_larger_server_more(self):
        shown = self.shown([node(cpu=1, maxcpu=2), node(cpu=0, maxcpu=6, mem=0)])
        self.assertEqual([value for _, value, _ in shown], [25, 19, None, None])

    def test_server_that_is_off(self):
        shown = self.shown([node(), node("two", status="offline", cpu=0)])
        self.assertEqual(shown[0], ("Servers", "1/2", "bad"))
        self.assertEqual(shown[1], ("Memory", 38, None))

    def test_colours(self):
        shown = self.shown([node(cpu=0.81), storage(91)])
        self.assertEqual([colour for _, _, colour in shown], ["warn", None, "bad", None])

    def test_not_known_is_not_zero(self):
        """A key without rights gets the servers without their numbers."""
        bare = {"type": "node", "node": "pve", "status": "online"}
        for resources in ([bare], [node(), bare], []):
            self.assertIsNone(self.shown(resources)[0][1])
            self.assertIsNone(self.shown(resources)[1][1])
        unknown = [storage(99, "unknown"), {"type": "storage", "status": "available"}]
        self.assertIsNone(self.shown(unknown)[2][1])
        self.assertIsNone(self.shown(unknown)[3][1])


class GithubTests(unittest.TestCase):
    def checks(self, *runs):
        """The value and the colour of the checks."""
        item = tool.checks_item(runs, tool.WORDS["en"])
        return item["v"], item.get("st")

    def test_newest_run_of_every_workflow_counts(self):
        self.assertEqual(self.checks(run("success"), run("failure")), ("passed", "ok"))
        self.assertEqual(self.checks(run("success"), run("failure", 2)), ("failed", "bad"))
        self.assertEqual(self.checks(run(None), run("success", 2)), ("running", "warn"))
        self.assertEqual(self.checks(run("skipped"), run("success", 2)), ("passed", "ok"))
        self.assertEqual(self.checks(run("skipped")), (None, None))
        self.assertEqual(self.checks(), (None, None))

    def test_only_success_is_green(self):
        """A success of one workflow does not hide the result of another."""
        success = run("success", 9)
        for result, shown in (("cancelled", ("unclear", "warn")),
                              ("action_required", ("unclear", "warn")),
                              ("stale", ("unclear", "warn")),
                              ("a new result", ("unclear", "warn")),
                              ("neutral", ("passed", "ok"))):
            self.assertEqual(self.checks(run(result), success), shown, result)
            self.assertEqual(self.checks(success, run(result)), shown, result)
        self.assertEqual(self.checks(run("cancelled")), ("unclear", "warn"))
        self.assertEqual(self.checks(run("cancelled"), run("failure", 2), success),
                         ("failed", "bad"))
        self.assertEqual(self.checks(run("cancelled"), run(None, 2), success),
                         ("running", "warn"))

    def test_passed_runs(self):
        for results, shown in ((("success", "timed_out", None, "cancelled"), "1/2"),
                               ((), None), ((None,), None)):
            runs = [run(result) for result in results]
            self.assertEqual(tool.passed_item(runs, tool.WORDS["en"])["v"], shown)

    def test_open_pulls(self):
        page = "<https://api.github.com/repositories/1/pulls?state=open&per_page=1&page="
        link = f'{page}2>; rel="next", {page}24>; rel="last"'
        self.assertEqual(tool.open_pulls([{}], link), 24)
        self.assertEqual(tool.open_pulls([{}], ""), 1)
        self.assertEqual(tool.open_pulls([], ""), 0)

    def test_all_values(self):
        answers = {
            "/repos/me/panel": {"default_branch": "dev/a b", "open_issues_count": 5},
            "/repos/me/panel/pulls?state=open&per_page=1": [{}],
            "/repos/me/panel/actions/runs?branch=dev%2Fa%20b&per_page=20":
                {"workflow_runs": [run("failure", event="pull_request"), run("success")]}}
        asked = []

        def fetch(url, authorization):
            asked.append(authorization)
            return answers[url[len(tool.GITHUB):]], ""

        options = tool.arguments(["github", "--repo", "me/panel", "--show", "--lang", "en"])
        with mock.patch.object(tool, "fetch", fetch), \
                mock.patch.dict(os.environ, {"GITHUB_TOKEN": "key"}):
            items = json.loads(tool.screen(options))["items"]
        self.assertEqual([item["v"] for item in items], ["passed", "1/1", 1, 4])
        self.assertEqual(asked, ["Bearer key"] * 3)


class TextTests(unittest.TestCase):
    def test_words_fit_the_panel(self):
        """The limits of src/MiniWidget.h: names 24 bytes, values 16."""
        for lang, words in tool.WORDS.items():
            self.assertEqual(words.keys(), tool.WORDS["en"].keys())
            for key, word in words.items():
                limit = 16 if key in ("ok", "bad", "wait", "unclear") else 24
                self.assertLessEqual(len(word.encode()), limit, (lang, word))

    def test_longest_text_fits(self):
        full = [node(cpu=1, mem=32 * GIB), storage(100)] + [guest()] * 1000
        for lang in tool.WORDS:
            options = tool.arguments(["proxmox", "--url", "https://pve", "--show",
                                      "--lang", lang, "--title", "x" * 32])
            options.read = lambda _, words: tool.proxmox_items(full, words)
            self.assertLessEqual(len(tool.screen(options)), 512)

    def test_wrong_command_lines(self):
        for line in (["proxmox", "--url", "http://pve:8006", "--show"],
                     ["github", "--repo", "me/panel/../x", "--show"],
                     ["github", "--repo", "me/panel"]):
            with mock.patch("sys.stderr", io.StringIO()), self.assertRaises(SystemExit):
                tool.arguments(line)


class Handler(BaseHTTPRequestHandler):
    """Proxmox and the panel in one: keeps what it was asked."""

    def do_GET(self):
        """Answer as /cluster/resources of Proxmox."""
        self.server.seen.append((self.path, self.headers["Authorization"]))
        allowed = self.headers["Authorization"] == "PVEAPIToken=" + SECRET
        self.reply(200 if allowed else 401, {"data": ONE_SERVER})

    def do_POST(self):
        """Take the values as the panel does."""
        body = self.rfile.read(int(self.headers["Content-Length"]))
        self.server.seen.append((self.path, body))
        self.reply(self.server.code, {"ok": True})

    def reply(self, code, data):
        """Send `data` as JSON."""
        self.send_response(code)
        self.end_headers()
        self.wfile.write(json.dumps(data).encode())

    def log_message(self, *args):
        """No lines about requests in the test output."""


def openssl(folder, *args):
    """Run openssl in `folder`."""
    subprocess.run(["openssl", *args], cwd=folder, check=True, capture_output=True)


def make_certificates(folder):
    """The authority ca.pem and the server certificate, as Proxmox makes them."""
    openssl(folder, "req", "-batch", "-days", "3650", "-new", "-x509", "-nodes",
            "-newkey", "rsa:2048", "-keyout", "ca.key", "-out", "ca.pem",
            "-subj", "/CN=Proxmox Virtual Environment/OU=1/O=PVE Cluster Manager CA/")
    Path(folder, "names").write_text(
        "basicConstraints=CA:FALSE\nextendedKeyUsage=serverAuth\n"
        "subjectAltName=IP:127.0.0.1,DNS:localhost\n")
    openssl(folder, "req", "-batch", "-new", "-nodes", "-newkey", "rsa:2048",
            "-keyout", "node.key", "-out", "node.csr",
            "-subj", "/OU=PVE Cluster Node/O=Proxmox Virtual Environment/CN=pve")
    openssl(folder, "x509", "-req", "-in", "node.csr", "-days", "700", "-CA", "ca.pem",
            "-CAkey", "ca.key", "-CAcreateserial", "-extfile", "names", "-out", "node.pem")


class WholeWayTests(unittest.TestCase):
    """From a Proxmox with its own certificate to the panel."""

    @classmethod
    def setUpClass(cls):
        folder = tempfile.TemporaryDirectory()
        cls.addClassCleanup(folder.cleanup)
        cls.folder = Path(folder.name)
        make_certificates(cls.folder)

    def serve(self, secure):
        """Start a server; returns it."""
        server = HTTPServer(("127.0.0.1", 0), Handler)
        server.seen, server.code = [], 200
        if secure:
            context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            context.load_cert_chain(self.folder / "node.pem", self.folder / "node.key")
            server.socket = context.wrap_socket(server.socket, server_side=True)
            server.handle_error = lambda *_: None   # a refused certificate
        threading.Thread(target=server.serve_forever, daemon=True).start()
        self.addCleanup(server.server_close)
        self.addCleanup(server.shutdown)
        return server

    def setUp(self):
        self.proxmox, self.panel = self.serve(True), self.serve(False)

    def run_tool(self, *extra, host="127.0.0.1", token=SECRET):
        """Run the script; returns its exit code and what it logged."""
        with mock.patch.dict(os.environ, {"PROXMOX_TOKEN": token}), \
                mock.patch.object(tool, "logger") as log:
            code = tool.main([
                "proxmox", "--url", f"https://{host}:{self.proxmox.server_port}",
                "--panel", f"http://127.0.0.1:{self.panel.server_port}", *extra])
        return code, str(log.mock_calls)

    def ca(self):
        """The option with the file of the authority."""
        return "--ca", str(self.folder / "ca.pem")

    def test_values_reach_the_panel(self):
        self.assertEqual(self.run_tool(*self.ca())[0], 0)
        self.assertEqual(self.proxmox.seen[0][0], "/api2/json/cluster/resources")
        path, body = self.panel.seen[0]
        self.assertEqual(path, "/api/widgets")
        self.assertEqual([item["v"] for item in json.loads(body)["items"]],
                         [25, 38, 62, "2/3"])
        self.assertNotIn(SECRET.encode(), body)

    def test_unknown_certificate_or_name_is_refused(self):
        """The key must not reach a server that only claims to be Proxmox."""
        self.assertEqual(self.run_tool()[0], 1)
        self.assertEqual(self.run_tool(*self.ca(), host="127.0.0.2")[0], 1)
        self.assertEqual(self.proxmox.seen + self.panel.seen, [])

    def test_key_is_never_logged(self):
        for token in (SECRET, SECRET + "wrong"):
            self.panel.code = 409
            code, log = self.run_tool(*self.ca(), token=token)
            self.assertEqual(code, 1)
            self.assertNotIn(SECRET, log)

    def test_without_a_key_nothing_is_asked(self):
        self.assertEqual(self.run_tool(*self.ca(), token="")[0], 1)
        self.assertEqual(self.proxmox.seen, [])


class RedirectTests(unittest.TestCase):
    def test_key_does_not_follow_to_another_address(self):
        seen = []

        class Moved(Handler):
            """Sends every request on to another address of this server."""

            def do_GET(self):
                seen.append((self.path, self.headers["Authorization"]))
                self.send_response(302 if self.path == "/old" else 200)
                self.send_header("Location", "/new")
                self.end_headers()
                self.wfile.write(b"{}")

        with HTTPServer(("127.0.0.1", 0), Moved) as server:
            threading.Thread(target=server.serve_forever, daemon=True).start()
            with mock.patch.dict(os.environ, {"no_proxy": "127.0.0.1"}):
                tool.fetch(f"http://127.0.0.1:{server.server_port}/old", "key")
            server.shutdown()
        self.assertEqual(seen, [("/old", "key"), ("/new", None)])


if __name__ == "__main__":
    unittest.main()
