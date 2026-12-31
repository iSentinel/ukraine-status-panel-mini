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
import time
import unittest
import urllib.error
from datetime import datetime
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


# A made-up "claude" or "codex": it notes what it was asked, answers with the
# lines of the file "answer" and then waits, as the real ones do.
PROGRAM = """#!{python}
import pathlib, sys
folder = pathlib.Path(__file__).parent
with open(folder / "asked", "a") as asked:
    for _ in range({requests}):
        asked.write(sys.stdin.readline())
print((folder / "{name}.answer").read_text(), flush=True, end="")
sys.stdin.read()
"""


# A made-up "claude" that never stops writing messages about something else.
NOISY = """#!{python}
import os, pathlib, time
(pathlib.Path(__file__).parent / "process").write_text(str(os.getpid()))
while True:
    print('{{"type": "autocompact_state"}}', flush=True)
    time.sleep({pause})
"""


def claude_says(limits, **changes):
    """The lines of Claude Code: a message about something else, the answer."""
    answer = dict({"subtype": "success", "request_id": "1",
                   "response": {"rate_limits_available": bool(limits),
                                "rate_limits": limits}}, **changes)
    return [{"type": "autocompact_state"}, {"type": "control_response", "response": answer}]


def codex_says(primary, secondary=None):
    """The lines of "codex app-server": the start, a notice, the answer."""
    limits = {"limitId": "codex", "primary": primary, "secondary": secondary}
    return [{"id": 0, "result": {}}, {"method": "configWarning", "params": {}},
            {"id": 1, "result": {"rateLimits": limits, "rateLimitsByLimitId": None}}]


CLAUDE = claude_says({"five_hour": {"utilization": 28, "resets_at": "2027-01-01T10:00:00Z"},
                      "seven_day": {"utilization": 85.4, "resets_at": None}})
CODEX = codex_says({"usedPercent": 97, "windowDurationMins": 300, "resetsAt": 1798800000},
                   {"usedPercent": 100, "windowDurationMins": 10080, "resetsAt": 1799200000})


@unittest.skipIf(os.name == "nt", "the made-up programs need a Unix shell")
class AiTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)

    def install(self, name, lines):
        """Make the program `name` that answers with `lines`."""
        program = self.folder / name
        program.write_text(PROGRAM.format(python=sys.executable, name=name,
                                          requests=1 if name == "claude" else 3))
        program.chmod(0o755)
        text = "".join(json.dumps(line) + "\n" for line in lines)
        (self.folder / f"{name}.answer").write_text(text)

    def run_tool(self, *arguments):
        """Run the script with --show; returns its exit code, text and log."""
        with mock.patch.dict(os.environ, {"PATH": str(self.folder)}), \
                mock.patch("sys.stdout", new_callable=io.StringIO) as shown, \
                mock.patch.object(tool, "logger") as log:
            code = tool.main(["ai", *arguments, "--show", "--lang", "en"])
        return code, json.loads(shown.getvalue() or "null"), str(log.mock_calls)

    def values(self, *arguments):
        """The names, values and colours of a run that must succeed."""
        code, shown, _ = self.run_tool(*arguments)
        self.assertEqual(code, 0)
        return [(item["name"], item["v"], item.get("st")) for item in shown["items"]]

    def test_both_services(self):
        self.install("claude", CLAUDE)
        self.install("codex", CODEX)
        self.assertEqual(self.values("claude", "codex"), [
            ("Claude 5h", 72, None), ("Claude 7d", 15, "warn"),
            ("Codex 5h", 3, "bad"), ("Codex 7d", 0, "bad")])
        asked = [json.loads(line) for line in (self.folder / "asked").read_text().splitlines()]
        self.assertEqual(asked[0]["request"]["subtype"], "get_usage")
        self.assertEqual([line["method"] for line in asked[1:]],
                         ["initialize", "initialized", "account/rateLimits/read"])

    def test_service_named_twice_is_asked_once(self):
        self.install("claude", CLAUDE)
        self.assertEqual(len(self.values("claude", "claude")), 2)

    def test_text_fits_the_panel_in_every_language(self):
        self.install("claude", CLAUDE)
        self.install("codex", CODEX)
        for lang in tool.WORDS:
            for layout in ("cards", "rows"):
                _, shown, _ = self.run_tool("claude", "codex", "--layout", layout, "--lang", lang)
                self.assertEqual(shown["layout"], layout)
                self.assertLessEqual(len(shown["title"].encode()), 32)
                for item in shown["items"]:
                    self.assertLessEqual(len(item["name"].encode()), 24)
                    self.assertLessEqual(len(item["u"].encode()), 12)

    def test_one_limit_only(self):
        """Some subscriptions have only the limit for the week."""
        self.install("codex", codex_says({"usedPercent": 40, "windowDurationMins": 10080}))
        self.assertEqual(self.values("codex"), [("Codex 7d", 60, None)])

    def test_named_limit_of_codex_wins(self):
        lines = codex_says({"usedPercent": 1})
        lines[2]["result"]["rateLimitsByLimitId"] = {"codex": {"primary": {"usedPercent": 70}}}
        self.install("codex", lines)
        self.assertEqual(self.values("codex"), [("Codex", 30, None)])

    def test_not_known_is_not_zero(self):
        self.install("claude", claude_says({"five_hour": None, "seven_day": {"utilization": 0}}))
        self.assertEqual(self.values("claude"),
                         [("Claude 5h", None, None), ("Claude 7d", 100, None)])

    def test_one_service_fails(self):
        self.install("claude", CLAUDE)
        self.assertEqual(self.values("claude", "codex")[2:], [("Codex", None, None)])

    def test_no_service_answers(self):
        """Nothing is shown, so the panel keeps the last values as old ones."""
        failures = {"without a subscription": claude_says(None),
                    "refused": claude_says(None, subtype="error", error="unknown request"),
                    "silent": [], "another form": [{"type": "control_response"}]}
        for name, lines in failures.items():
            with self.subTest(name):
                self.install("claude", lines)
                with mock.patch.object(tool, "AI_WAIT", 1):
                    code, shown, _ = self.run_tool("claude")
                self.assertEqual((code, shown), (1, None))

    def test_claude_gives_no_limits_for_a_while(self):
        """Seen after several requests in a row: the sign-in is not at fault."""
        for signed_in, advice in ((True, "just now"), (False, "claude auth login")):
            answer = {"rate_limits_available": signed_in, "rate_limits": None}
            self.install("claude", claude_says(None, response=answer))
            self.assertIn(advice, self.run_tool("claude")[2])

    def test_program_that_never_stops_writing(self):
        """Slow messages meet the time limit, fast ones the limit of size."""
        self.install("codex", CODEX)
        for pause, wait, reason in ((0.01, 1, "did not answer"), (0, 30, "wrote too much")):
            with self.subTest(reason):
                program = self.folder / "claude"
                program.write_text(NOISY.format(python=sys.executable, pause=pause))
                program.chmod(0o755)
                start = time.monotonic()
                with mock.patch.multiple(tool, AI_WAIT=wait, AI_OUTPUT=100_000):
                    code, shown, log = self.run_tool("claude", "codex")
                self.assertLess(time.monotonic() - start, 10)
                self.assertIn(reason, log)
                self.assertEqual((code, [item["v"] for item in shown["items"]]),
                                 (0, [None, 3, 0]))
                # The program is gone and so is the thread that read it.
                with self.assertRaises(ProcessLookupError):
                    os.kill(int((self.folder / "process").read_text()), 0)
                for thread in threading.enumerate():
                    if "read_lines" in thread.name:
                        thread.join(5)
                        self.assertFalse(thread.is_alive())

    def test_codex_is_not_signed_in(self):
        self.install("codex", [{"id": 1, "error": {"message": "authentication required"}}])
        code, _, log = self.run_tool("codex")
        self.assertEqual(code, 1)
        self.assertIn("authentication required", log)

    def test_start_of_the_next_period(self):
        """A time within a day, otherwise a date; both of this computer."""
        options, now = mock.Mock(layout="rows"), time.time()
        for after, form in ((3600, "%H:%M"), (3 * 86400, "%d.%m")):
            item = tool.limit_item("Claude", 300, 10, now + after, options, tool.WORDS["en"])
            self.assertEqual(item["u"], f"% to {datetime.fromtimestamp(now + after):{form}}")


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
