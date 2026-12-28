"""Update a BG02 / LJ733_MB_V1.5 that already runs the custom firmware.

    python bg02_flash.py update ADDRESS FILE    install (the pin must show its Update screen)
    python bg02_flash.py resume ADDRESS FILE    finish part 2 if the pin is stuck in the updater

FILE is a .ufw that you built.

ADDRESS is always the pin's normal address, also for resume. Not for macOS, which
hides Bluetooth addresses: use BG02 Mac Explorer there.
"""
import argparse
import asyncio
import logging
import re
import sys
from pathlib import Path

from bg02_file import FileError, check_file
from bleak import BleakScanner
from qix_ble import cli
from qix_ble.auth import AuthSession
from qix_ble.rcsp_ota import E6_RESULT, RcspOtaUpdater
from qix_ble.transport import QixTransport

HERE = Path(__file__).resolve().parent
LOG = HERE / "flash-log.txt"
log = logging.getLogger("qix_ble.bg02")


def firmware(name):
    """Find the file and check it. Returns its path and the name that it will show."""
    path = Path(name)
    if not path.is_file():
        path = HERE / f"bg02-{name}.ufw"
    if not path.is_file():
        raise SystemExit(f"STOPPED: file not found: {name}")
    try:
        label = check_file(path.read_bytes())
    except FileError as e:
        raise SystemExit(f"STOPPED: {e}") from None
    print(f"{path.name} is OK. Its Update screen will say \"{label}\".")
    return path, label


def updater_address(address):
    """The updater uses the pin's address with 1 added to the last byte."""
    head, last = address[:-2], int(address[-2:], 16)
    return f"{head}{(last + 1) & 0xFF:02X}"


async def _look_for(addresses, timeout):
    found, done = {}, asyncio.Event()

    def seen(device, adv):
        address = device.address.upper()
        if address in addresses and address not in found:
            found[address] = adv
            # How the pin names itself, needed for a future Mac version.
            log.info("saw %s name=%r services=%s makers=%s", address, adv.local_name,
                     adv.service_uuids, {k: len(v) for k, v in adv.manufacturer_data.items()})
            done.set()

    async with BleakScanner(detection_callback=seen):
        try:
            await asyncio.wait_for(done.wait(), timeout)
            await asyncio.sleep(1)      # allow time for both addresses to show up
        except asyncio.TimeoutError:
            pass
    return found


def find_loader(address, timeout=40.0):
    """Prefer the updater's address, else the normal one. The caller checks the mode."""
    address = address.upper()
    wanted = [updater_address(address), address]
    found = asyncio.run(_look_for(wanted, timeout))
    return next((a for a in wanted if a in found), None)


def update(address, path, label):
    print("Looking for the pin...")
    found = asyncio.run(_look_for([address, updater_address(address)], 20))
    if updater_address(address) in found:
        raise SystemExit("STOPPED: the pin is already waiting in the updater. Use resume.")
    if address not in found:
        raise SystemExit("STOPPED: pin not found. Open Settings > Update on it and try again.")
    print(f"Found {address} ({found[address].local_name or 'no name'})\n\n"
          f"This installs \"{label}\" on that pin. It should be off the charger and showing\n"
          "BG02 UPDATE / waiting for connection.")
    if input("Type UPDATE to continue: ").strip() != "UPDATE":
        raise SystemExit("Cancelled. Nothing was changed.")
    cli._find_loader = find_loader
    code = cli.main(["-v", "rcsp-flash", address, str(path), "--check-app",
                     "--timeout", "10", "--relink-delay", "7"])
    if code:
        print("\nNOT FINISHED. Leave the pin on and do not run update again yet.\n"
              f"Try resume. The details are in {LOG.name}.")
    return code


def resume(address, path, label):
    data = path.read_bytes()
    print("Looking for the updater (up to 40 seconds)...")
    found = find_loader(address)
    if not found:
        raise SystemExit("STOPPED: the pin was not found. Nothing was sent.")
    print(f"Found {found}")
    with QixTransport(found) as t:
        AuthSession(t, step_timeout=10).do_handshake()
        updater = RcspOtaUpdater(t)
        if not updater.looks_like_loader(timeout=10):
            raise SystemExit("STOPPED: the pin is running normal firmware, not the updater. "
                             "Nothing was sent.")
        result = updater.flash_pass2(
            data, timeout=10,
            on_progress=lambda p: print(f"\r  part 2: {int(p * 100)}%", end="", flush=True))
    print(f"\nResult: 0x{result:02X} ({E6_RESULT.get(result, 'unknown')})")
    return 0 if result == 0 else 3


def main():
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("action", choices=("update", "resume"))
    p.add_argument("address")
    p.add_argument("file")
    a = p.parse_args()
    if sys.platform == "darwin":
        raise SystemExit("STOPPED: use Windows. This cannot find the pin after it restarts on a Mac.")
    address = a.address.upper()
    if not re.fullmatch(r"([0-9A-F]{2}:){5}[0-9A-F]{2}", address):
        p.error("ADDRESS must look like AA:BB:CC:DD:EE:FF")
    handler = logging.FileHandler(LOG, encoding="utf-8")
    handler.setFormatter(logging.Formatter("%(asctime)s %(name)s %(message)s"))
    logging.getLogger().addHandler(handler)
    logging.getLogger("qix_ble").setLevel(logging.INFO)
    return {"update": update, "resume": resume}[a.action](address, *firmware(a.file))


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except KeyboardInterrupt:
        raise SystemExit("\nInterrupted. If part 1 or 2 had started, leave the pin on and try resume.")
    except Exception as e:
        logging.getLogger("bg02").exception("failed")
        raise SystemExit(f"\nSTOPPED: {type(e).__name__}: {e}")
