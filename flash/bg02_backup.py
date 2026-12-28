"""Save the BG02's stock data (0x104000 to 0x1DD000, 868 KB) to a file on this PC.

    python bg02_backup.py ADDRESS

It only sends the pin's "read" command, so nothing on the pin changes. The pin must
show its Update screen, off the charger. If it stops halfway, run it again: it goes on
from where it was. Put this next to the other downloads: the backup is saved there.
"""
import argparse
import hashlib
import logging
import re
import struct
import sys
import time
from pathlib import Path

from qix_ble.auth import AuthSession
from qix_ble.frame import QixFrame
from qix_ble.transport import QixTransport

START, SPLIT, END = 0x104000, 0x18D000, 0x1DD000
BLOCK = 4096
READ, READ_REPLY = 0xD2, 0xDA
SIZES = (16, 15, 14, 13)    # replies carry no address: the changing size shows if one is lost
HERE = Path(__file__).resolve().parent
OUT, PART = HERE / "bg02-stock-data.bin", HERE / "bg02-stock-data.part"


class Lost(Exception):
    """A reply went missing."""


class Reader:
    def __init__(self, link):
        self.link = link
        self.window = 24        # requests that wait for a reply at one time
        self.room = max(20, (getattr(link._client, "mtu_size", 0) or 23) - 3)

    def once(self, addr, turn):
        plan, at = [], addr
        while at < addr + BLOCK:
            size = min(SIZES[(len(plan) + turn) % 4], addr + BLOCK - at)
            plan.append((at, size))
            at += size
        data, sent, got = bytearray(), 0, 0
        while got < len(plan):
            batch = max(1, min(self.window // 3, self.room // 11))
            while sent < len(plan) and sent - got + batch <= max(batch, self.window):
                part = plan[sent:sent + batch]
                self.link.write_fd02_raw(b"".join(
                    QixFrame(0, READ, struct.pack("<IB", a, n)).encode() for a, n in part))
                sent += len(part)
            reply = self.link.recv_frame(timeout=3)
            if reply is None:
                raise Lost("no reply")
            if reply.cmd != READ_REPLY:
                continue
            if reply.payload[:1] != b"\0" or len(reply.payload) != 1 + plan[got][1]:
                raise Lost("a reply is missing")
            data += reply.payload[1:]
            got += 1
        return bytes(data)

    def settle(self):
        """Let late replies arrive, so that they are not taken for new ones."""
        while self.link.recv_frame(timeout=1) is not None:
            pass

    def block(self, addr):
        """Read a block until two readings in a row agree."""
        last = None
        for attempt in range(12):
            try:
                data = self.once(addr, attempt)
            except Lost:
                last = None
                self.window = max(1, self.window * 2 // 3)
                self.settle()
                continue
            if data == last:
                self.window = min(24, self.window + 1)
                return data
            last = data
        raise Lost(f"no steady answer at 0x{addr:X}")


def copy(address):
    with QixTransport(address) as link:
        AuthSession(link, step_timeout=10).do_handshake()
        link.drain()
        reader = Reader(link)
        begun, first = time.monotonic(), PART.stat().st_size
        with PART.open("ab") as f:
            while START + f.tell() < END:
                f.write(reader.block(START + f.tell()))
                f.flush()
                done, total = f.tell(), END - START
                left = (time.monotonic() - begun) / (done - first) * (total - done)
                print(f"\r  {done * 100 // total:3d}%  about {int(left // 60)} min "
                      f"{int(left % 60):02d} s left   ", end="", flush=True)
    print()


def blank_kb(data):
    return sum(not data[i:i + BLOCK].strip(b"\xff") for i in range(0, len(data), BLOCK)) * 4


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("address")
    address = p.parse_args().address.upper()
    if not re.fullmatch(r"([0-9A-F]{2}:){5}[0-9A-F]{2}", address):
        p.error("ADDRESS must look like AA:BB:CC:DD:EE:FF")
    logging.getLogger("qix_ble").setLevel(logging.ERROR)
    if OUT.exists():
        raise SystemExit(f"{OUT} is already there. Move it away first to make a new one.")
    if PART.exists():
        with PART.open("r+b") as f:         # only whole blocks count
            f.truncate(min(PART.stat().st_size // BLOCK * BLOCK, END - START))
        print("Going on with the unfinished backup.")
    else:
        PART.touch()
    print("Connecting... (the pin must show Settings > Update)")
    stuck = 0
    while PART.stat().st_size < END - START:
        before = PART.stat().st_size
        try:
            copy(address)
        except KeyboardInterrupt:
            raise
        except Exception as e:
            print(f"\n  The connection stopped ({type(e).__name__}: {e}).")
            stuck = 0 if PART.stat().st_size > before else stuck + 1
            if stuck == 3:
                raise SystemExit("STOPPED. The pin is unchanged. Restart the pin, open its Update "
                                 "screen and run this again: it goes on from here.") from None
            time.sleep(3)
    data = PART.read_bytes()
    a, b = data[:SPLIT - START], data[SPLIT - START:]
    PART.rename(OUT)
    print(f"\nDONE. Saved {len(data)} bytes to {OUT}\n"
          f"blank {blank_kb(a)} + {blank_kb(b)} K   (the pin's own test said 12 + 40 K)\n"
          f"sha256 {hashlib.sha256(data).hexdigest()}")


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        sys.exit("\nStopped. The pin is unchanged. Run this again to go on from here.")
