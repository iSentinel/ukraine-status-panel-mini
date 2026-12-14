#!/usr/bin/env python3
"""Try tools/make_flasher_site.py on a made-up release folder.

Run from the repository folder:

    python3 tests/test_flasher_site.py

Needs: Python 3.8+ and loguru (pip install loguru). Exits with 1 when a
case gives the wrong answer.
"""
import hashlib
import json
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from make_flasher_site import BOARDS, make_site  # noqa: E402

VERSION = "0.6.0"


def fake_release(firmware):
    """Make firmware/0.6.0 with a small factory file for every board."""
    folder = firmware / VERSION
    folder.mkdir(parents=True)
    lines = []
    for board in BOARDS:
        data = f"factory {board}".encode()
        name = f"usp-mini-{VERSION}-{board}-factory.bin"
        (folder / name).write_bytes(data)
        lines.append(f"{hashlib.sha256(data).hexdigest()}  {name}")
    (folder / "SHA256SUMS").write_text("\n".join(lines) + "\n")
    return folder


def check(ok, what):
    """Stop the test with a plain message when a check fails."""
    if not ok:
        sys.exit(f"FAILED: {what}")


def test_good_release(tmp):
    """A complete release gives the page, three files and three manifests."""
    fake_release(tmp / "firmware")
    out = tmp / "site"
    make_site(tmp / "firmware", VERSION, out)
    check((out / "index.html").is_file(), "index.html is copied")
    for board, (_, chip) in BOARDS.items():
        made = json.loads((out / f"manifest-{board}.json").read_text())
        build = made["builds"][0]
        part = build["parts"][0]
        check(made["version"] == VERSION, f"{board}: version")
        check(build["chipFamily"] == chip, f"{board}: chip")
        check(part["offset"] == 0, f"{board}: written from address 0")
        check((out / part["path"]).read_bytes() == f"factory {board}".encode(),
              f"{board}: the factory file is copied unchanged")


def test_changed_file(tmp):
    """A factory file that differs from SHA256SUMS stops the site."""
    folder = fake_release(tmp / "firmware")
    (folder / f"usp-mini-{VERSION}-c2-factory.bin").write_bytes(b"other")
    try:
        make_site(tmp / "firmware", VERSION, tmp / "site")
    except ValueError:
        return
    check(False, "a changed factory file must be refused")


def test_page_buttons():
    """The page has one install button for every board."""
    page = (ROOT / "flasher" / "index.html").read_text()
    for board in BOARDS:
        check(f'manifest="manifest-{board}.json"' in page,
              f"the page has a button for {board}")


def main():
    """Run every case in its own temporary folder."""
    for case in (test_good_release, test_changed_file):
        with tempfile.TemporaryDirectory() as tmp:
            case(Path(tmp))
    test_page_buttons()
    print("ALL PASSED")


if __name__ == "__main__":
    main()
