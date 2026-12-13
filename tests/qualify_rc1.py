"""Exercise the packaged binaries against every target without a device."""
import argparse
import hashlib
import json
import sys
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from check_app import VARIANTS, WEB_BOARDS, identify, match, panel_check


def reject(func, *args):
    """Require an explicit refusal even under python -O."""
    try:
        func(*args)
    except ValueError:
        return
    raise AssertionError(f"{func.__name__} unexpectedly allowed a mismatch")


def check_app(raw, variant, version):
    """Use the same preflight code as the uploader."""
    app = identify(raw)
    if app.version != version or app.variant != variant:
        raise AssertionError("wrong image in ZIP")
    for target, board in VARIANTS.items():
        if variant == target:
            match(app, board, target)
        else:
            reject(match, app, board, target)
        status = dict(fw="USP Mini", variant=target, version="0.5.4")
        if board in WEB_BOARDS and board == app.board:
            panel_check(app, status)
        else:
            reject(panel_check, app, status)
    for broken in (raw[:-1], raw + b"\0", raw[:33] + bytes([raw[33] ^ 1]) + raw[34:]):
        reject(identify, broken)


def check_archive(archive):
    """Require the complete candidate matrix and reject every other image role."""
    manifest = json.loads(archive.read("matrix.json"))
    version = manifest["version"]
    rows = manifest["images"]
    if manifest.get("hardware_verified") is not False:
        raise AssertionError("unexpected hardware claim")
    if len(archive.namelist()) != len(set(archive.namelist())):
        raise AssertionError("duplicate ZIP entry")
    if len(rows) != 15 or {r["variant"] for r in rows} != set(VARIANTS):
        raise AssertionError("incomplete matrix")
    sums = dict(line.split()[::-1] for line in archive.read("SHA256SUMS").decode().splitlines())
    names = [n for n in archive.namelist() if n.endswith(".bin")]
    if len(names) != 28 or set(names) != set(sums):
        raise AssertionError("incomplete or duplicated inventory")
    for name in names:
        data = archive.read(name)
        if hashlib.sha256(data).hexdigest() != sums[name]:
            raise AssertionError(name)
        if not name.startswith("app/"):
            reject(identify, data)
    for row in rows:
        if row["board"] != VARIANTS[row["variant"]] or sums[row["path"]] != row["sha256"]:
            raise AssertionError("invalid matrix metadata")
        raw = archive.read(row["path"])
        if not row["path"].startswith("app/" + row["board"] + "/") or len(raw) != row["size"]:
            raise AssertionError("incorrect application folder or length")
        if version != "0.6.0-rc1":
            from image_target import expected
            if row.get("image_target") != expected(row["variant"]):
                raise AssertionError("target identifier mismatch")
        check_app(raw, row["variant"], version)
    print("PASS: 15 apps, 210 wrong variant pairs, 225 panel checks, 45 corruptions")
    print("PASS: 28 checksums, 12 factory and one loader refused")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("archive", type=Path)
    with zipfile.ZipFile(cli.parse_args().archive) as bundle:
        check_archive(bundle)
