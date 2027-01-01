"""Make the JavaScript and the CSS of the settings page smaller.

The published builds use it (USP_WEBUI_MINIFY=1, see docs/BUILD.md,
"Smaller settings page"). A build without that variable does not need this
file, Node.js or the two programs below.

terser and clean-css-cli come from package.json, so every computer uses the
same versions and gets the same page. Install them in the project folder:

    npm ci
"""
import json
import re
import shutil
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
# Program -> the npm package it comes from
PACKAGES = {"terser": "terser", "cleancss": "clean-css-cli"}
# The page is written in JavaScript of 2017. A higher number lets terser
# write newer code ("??" needs 2020), which older phones cannot run.
ECMA = "2017"

STYLE = re.compile(rb"(<style>)(.*?)(</style>)", re.DOTALL)


def tool_path(name, root=ROOT):
    """The full path of "terser" or "cleancss" in node_modules.

    Raises RuntimeError when the program is missing or is not the version
    that package.json names: another version could give another page.
    """
    package = PACKAGES[name]
    wanted = json.loads((root / "package.json").read_text(encoding="utf-8"))
    wanted = wanted["devDependencies"][package]
    path = shutil.which(name, path=str(root / "node_modules" / ".bin"))
    info = root / "node_modules" / package / "package.json"
    found = "nothing"
    if path and info.exists():
        found = json.loads(info.read_text(encoding="utf-8"))["version"]
    if found != wanted:
        raise RuntimeError(f"{package} {wanted} is needed, found {found}: "
                           f"run 'npm ci' in {root}")
    return path


def run_tool(name, options, text):
    """Send `text` (bytes) through one program and return its output."""
    return subprocess.run([tool_path(name), *options], input=text,
                          stdout=subprocess.PIPE, check=True).stdout


def minify_script(match):
    """One script block made smaller. Names stay as they are."""
    result = run_tool("terser", ["--compress", "--ecma", ECMA], match[2])
    if b"</script" in result.lower():
        raise ValueError("Minified script contains an HTML closing tag")
    return match[1] + result + match[3]


def minify_style(match):
    """One style block made smaller."""
    result = run_tool("cleancss", ["-O1"], match[2])
    if b"</style" in result.lower():
        raise ValueError("Minified CSS contains an HTML closing tag")
    return match[1] + result + match[3]
