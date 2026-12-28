#!/usr/bin/env python3
"""Package a BG02 firmware build without a flash dump of the badge.

The project's own scripts copy a 64-byte storage table out of a private V35922
dump. This rebuilds that table from the values in docs/bg02-hardware.md.

WHAT THIS CANNOT CHECK: the project also uses the dump to confirm that the stock
firmware is the version it studied and that the updater's work area is empty.
Neither is checked here, so the output is named UNVERIFIED. This script only
writes files. It does not talk to a badge.

    package_without_dump.py --repo DIR --selftest
    package_without_dump.py --repo DIR --app app.bin --ufw update.ufw --out FILE
"""
import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

CHIPKEY = 0xB165
# Name, start, size: "Factory flash geometry" in docs/bg02-hardware.md.
BG02_AREAS = [("RESFS", 0x18D000, 0x06E000)]


def make_table(areas, crc16):
    """Build the EXT_RESERVED directory: one header, then one entry per area."""
    def entry(data_crc, offset, size, flags, reserve, last, name):
        body = struct.pack("<HIIBBH", data_crc, offset, size, flags, reserve, last)
        body += (name.encode("ascii") + b"\0").ljust(16, b"\xff")
        return struct.pack("<H", crc16(body)) + body

    children = b"".join(
        entry(0xFFFF, start, size, 0x92, 0x81, int(i == len(areas) - 1), name)
        for i, (name, start, size) in enumerate(areas))
    # The header's data CRC covers the children.
    return entry(crc16(children), 0x20, 0x20 + len(children), 0x93, 0xFF, 0,
                 "EXT_RESERVED") + children


def load(repo):
    sys.path[:0] = [str(repo / "scripts"), str(repo / "tools" / "ufw-repack")]
    import fix_area_table
    import inspect_bg02_ota
    return fix_area_table, inspect_bg02_ota


def graft(tool, table, source, target):
    """Run the project's splice step, with `table` in place of a dump."""
    original, argv = tool._descrambled, sys.argv
    tool._descrambled = lambda _path, _key: (bytearray(table + bytes(32)), 0)
    sys.argv = ["fix_area_table", str(source), "-o", str(target),
                "--oem", "table-from-documentation", "--chipkey", hex(CHIPKEY)]
    try:
        if tool.main():
            raise SystemExit("Could not add the storage table.")
    finally:
        tool._descrambled, sys.argv = original, argv


def selftest(repo, tool):
    """Rebuild the tables of two published dumps and compare every byte."""
    for name, key in (("oem_DG01.bin", 0xB165), ("dump_E87.bin", 0x9847)):
        flash, app_dir = tool._descrambled(repo / "firmware" / name, key)
        found = next(e for e in tool._chain(flash, app_dir) if e["name"] == "EXT_RESERVED")
        real = bytes(flash[found["off"]:found["off"] + found["esize"]])
        areas = [(e["name"], e["eoff"], e["esize"]) for e in
                 (tool._unpack(real[i:i + 32]) for i in range(32, len(real), 32))]
        if make_table(areas, tool.jl_crc16) != real:
            raise SystemExit(f"SELF-TEST FAILED on {name}. Do not use this kit.")
        print(f"  {name}: rebuilt {len(real)}-byte table matches the real one")


def package(repo, tool, check, app, native, out):
    if native.stat().st_mtime < app.stat().st_mtime:
        raise SystemExit("update.ufw is older than app.bin, so packaging did not run.")
    if out.exists():
        raise SystemExit(f"{out} already exists. Move it first.")
    with tempfile.TemporaryDirectory() as tmp:
        slim, keyed, done = (Path(tmp) / n for n in ("slim.ufw", "keyed.ufw", "done.ufw"))
        run = lambda *a: subprocess.run([sys.executable, *map(str, a)], check=True)
        run(repo / "tools/ufw-repack/make_app_only_ufw.py", native, slim)
        run(repo / "scripts/inject_chipkey.py", "--ufw", slim, "--output", keyed,
            "--chipkey", hex(CHIPKEY))
        graft(tool, make_table(BG02_AREAS, tool.jl_crc16), keyed, done)
        # The project's own checks, apart from the ones that need a dump.
        data = done.read_bytes()
        loader = check.loader_size(data)
        check.check_capacity(loader)
        check.check_code(check.geometry._flash_bin_from_ufw(data), app.read_bytes())
        with out.open("xb") as stream:
            stream.write(data)
    print(f"\nWrote {out} ({len(data):,} bytes, updater {loader:,} bytes)")
    print("Layout, checksums, app and updater size: OK")
    print("Stock firmware version and empty work area: NOT CHECKED (needs a dump)")


def main():
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--repo", type=Path, required=True)
    p.add_argument("--selftest", action="store_true")
    p.add_argument("--app", type=Path)
    p.add_argument("--ufw", type=Path)
    p.add_argument("--out", type=Path)
    a = p.parse_args()
    repo = a.repo.resolve()
    tool, check = load(repo)
    selftest(repo, tool)
    if a.selftest:
        return
    if not (a.app and a.ufw and a.out):
        p.error("--app, --ufw and --out are required")
    try:
        package(repo, tool, check, a.app, a.ufw, a.out)
    except (OSError, ValueError, RuntimeError, struct.error,
            subprocess.CalledProcessError) as e:
        raise SystemExit(f"Packaging failed: {e}")


if __name__ == "__main__":
    main()
