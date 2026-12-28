"""Put Doom's data on the BG02, in the space of the stock pictures.

    python bg02_doom.py install ADDRESS     erase the stock pictures and write Doom's data
    python bg02_doom.py restore ADDRESS     put the stock pictures back from your backup

The pin needs firmware v15 or later and must show its Update screen, off the charger. The
files doom-data.bin and bg02-stock-data.bin belong next to this script. Only sectors that
differ are written, so after a problem you can simply run it again. The first sector (the
index) and everything outside the picture space stay as they are.
"""
import argparse
import logging
import re
import struct
import sys
import time
import zlib
from pathlib import Path

from qix_ble.auth import AuthSession
from qix_ble.frame import QixFrame
from qix_ble.transport import QixTransport

HERE = Path(__file__).resolve().parent
DATA, BACKUP = HERE / "doom-data.bin", HERE / "bg02-stock-data.bin"
BACKUP_FROM, FROM, END, SECTOR, PIECE = 0x104000, 0x105000, 0x1DC000, 4096, 256
ERASE, WRITE, CHECK = 0xD0, 0xD1, 0xD5


class Lost(Exception):
    """An answer did not come, or was wrong."""


class Refused(Exception):
    """The pin does not know this, or does not allow it."""


class Pin:
    def __init__(self, link):
        self.link = link
        self.room = max(20, (getattr(link._client, "mtu_size", 0) or 23) - 3)

    def send(self, cmd, payload):
        raw = QixFrame(0, cmd, payload).encode()
        for i in range(0, len(raw), self.room):
            self.link.write_fd02_raw(raw[i:i + self.room])

    def answer(self, cmd, timeout=4):
        end = time.monotonic() + timeout
        while (left := end - time.monotonic()) > 0:
            reply = self.link.recv_frame(timeout=left)
            if reply is None:
                break
            if reply.cmd == 0xFF and reply.payload[:1] == bytes([cmd]):
                raise Refused("this firmware cannot do that. Install v15 first")
            if reply.cmd == cmd + 8 and len(reply.payload) == 5:
                state, value = struct.unpack("<BI", reply.payload)
                if state == 2:
                    raise Refused("the pin does not allow that")
                return state, value
        raise Lost("no answer")

    def settle(self):
        while self.link.recv_frame(timeout=0.7) is not None:
            pass

    def crc(self, addr, size):
        self.send(CHECK, struct.pack("<II", addr, size))
        return self.answer(CHECK)[1]

    def sector(self, addr, data):
        self.send(ERASE, struct.pack("<II", addr, SECTOR))
        if self.answer(ERASE) != (0, addr):
            raise Lost("the sector did not get blank")
        at = sent = 0
        while at < SECTOR:
            while sent < SECTOR and sent - at < 4 * PIECE:
                self.send(WRITE, struct.pack("<I", addr + sent) + data[sent:sent + PIECE])
                sent += PIECE
            at += PIECE
            if self.answer(WRITE) != (0, addr + at):
                raise Lost("a write failed")


def put(address, start, data, left):
    """Write what differs. left: the sectors that are still to be checked."""
    with QixTransport(address) as link:
        AuthSession(link, step_timeout=10).do_handshake()
        link.drain()
        pin, total, begun, wrote, first = Pin(link), len(data) // SECTOR, time.monotonic(), 0, len(left)
        while left:
            n = left[0]
            want = data[n * SECTOR:(n + 1) * SECTOR]
            addr = start + n * SECTOR
            for attempt in range(6):
                try:
                    if pin.crc(addr, SECTOR) == zlib.crc32(want):
                        break
                    pin.sector(addr, want)
                    wrote += 1
                except Lost:
                    pin.settle()
            else:
                raise Lost(f"the storage at 0x{addr:X} does not take the data")
            left.pop(0)
            seconds = (time.monotonic() - begun) / (first - len(left)) * len(left)
            print(f"\r  {(total - len(left)) * 100 // total:3d}%  about {int(seconds // 60)} min "
                  f"{int(seconds % 60):02d} s left   ", end="", flush=True)
        # Everything once more, in one go.
        for at in range(0, len(data), 65536):
            part = data[at:at + 65536]
            for attempt in range(4):
                try:
                    good = pin.crc(start + at, len(part)) == zlib.crc32(part)
                    break
                except Lost:
                    pin.settle()
            else:
                raise Lost("no answer to the last check")
            if not good:
                left.extend(range(at // SECTOR, (at + len(part)) // SECTOR))
    print()


def load(action):
    backup = BACKUP.read_bytes() if BACKUP.is_file() else b""
    if len(backup) != 0x1DD000 - BACKUP_FROM or backup[16:19] != b"JL\0":
        raise SystemExit(f"STOPPED: your backup is missing. Put {BACKUP.name} next to this script.")
    if action == "restore":
        return backup[FROM - BACKUP_FROM:END - BACKUP_FROM]
    if not DATA.is_file():
        raise SystemExit(f"STOPPED: put {DATA.name} next to this script.")
    data = DATA.read_bytes()
    size, crc = struct.unpack_from("<II", data, 8) if len(data) > 64 else (0, 0)
    if size != len(data) or zlib.crc32(data[64:]) != crc:
        raise SystemExit(f"STOPPED: {DATA.name} is damaged. Download it again.")
    return data + b"\xff" * (-len(data) % SECTOR)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("action", choices=("install", "restore"))
    p.add_argument("address")
    a = p.parse_args()
    address = a.address.upper()
    if not re.fullmatch(r"([0-9A-F]{2}:){5}[0-9A-F]{2}", address):
        p.error("ADDRESS must look like AA:BB:CC:DD:EE:FF")
    logging.getLogger("qix_ble").setLevel(logging.ERROR)
    data = load(a.action)
    assert FROM + len(data) <= END
    if a.action == "install":
        print("Your backup is here. This ERASES the stock pictures on the pin and puts Doom's data there.")
        word = "ERASE"
    else:
        print("This puts the stock pictures back. Doom stops working until you install it again.")
        word = "RESTORE"
    if input(f"Type {word} to continue: ").strip() != word:
        raise SystemExit("Cancelled. Nothing was changed.")
    print("Connecting... (the pin must show Settings > Update)")
    left, stuck = list(range(len(data) // SECTOR)), 0
    while left:
        before = len(left)
        try:
            put(address, FROM, data, left)
        except Refused as e:
            raise SystemExit(f"\nSTOPPED: {e}.") from None
        except Exception as e:
            print(f"\n  The connection stopped ({type(e).__name__}: {e}).")
        stuck = 0 if len(left) < before else stuck + 1
        if left and stuck == 3:
            raise SystemExit("STOPPED before the end. The menus and updates still work. Restart the pin, "
                             "open its Update screen and run this again: it goes on from here.")
        if left:
            time.sleep(3)
    print("DONE. Everything on the pin was checked. Now restart the pin."
          + ("\nThen: Games > Controller to connect, back, and Doom." if a.action == "install" else ""))


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        sys.exit("\nStopped. The menus and updates still work. Run this again to go on from here.")
