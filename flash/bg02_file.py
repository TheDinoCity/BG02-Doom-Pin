"""Check that a .ufw file is complete custom firmware for the BG02.

File layout follows ElectronicCats/jieli-ble-badge-research (MIT, see
THIRD_PARTY_NOTICES.md).
"""
import re
import struct
from binascii import crc_hqx

CHIP_KEY, CODE_START = 0xB165, 0x1000
MAX_FILE, MAX_CODE, MAX_UPDATER = 2 * 1024 * 1024, 0xF9000 - 32, 0x1FB000 - 0x1DD000


class FileError(ValueError):
    pass


def _unscramble(data, key):
    out = bytearray(data)
    for i in range(len(out)):
        out[i] ^= key & 0xFF
        key = ((key << 1) ^ (0x1021 if key & 0x8000 else 0)) & 0xFFFF
    return bytes(out)


def _unscramble_code(data):
    return b"".join(_unscramble(data[i:i + 32], CHIP_KEY ^ (i >> 2))
                    for i in range(0, len(data), 32))


def _need(ok, problem):
    if not ok:
        raise FileError(f"This firmware file cannot be used: {problem}.")


def _entry(data, at):
    """Read one 32-byte directory entry: data checksum, offset, size, name."""
    raw = data[at:at + 32]
    _need(len(raw) == 32, "it is cut short")
    head_crc, crc, offset, size = struct.unpack_from("<HHII", raw)
    _need(crc_hqx(raw[2:], 0) == head_crc, "its directory is damaged")
    return crc, offset, size, raw[16:].split(b"\0")[0]


def check_file(data):
    """Check that this is a complete BG02 image. Returns the name that it shows."""
    _need(64 < len(data) <= MAX_FILE, "the size is wrong")
    head = _unscramble(data[:64], 0xFFFF)
    crc, list_crc, total, count = struct.unpack_from("<HHIH", head)
    _need(crc == crc_hqx(head[2:], 0), "it is not a JieLi update file")
    end = 64 + 80 * count
    _need(total == len(data) and end <= total, "it is incomplete")
    _need(list_crc == crc_hqx(data[64:end], 0), "its file list is damaged")
    members = {}
    for at in range(64, end, 80):
        item = _unscramble(data[at:at + 80], 0xFFFF)
        _need(item[0] != 0x32, "it would also overwrite the pin's stored pictures")
        crc, offset, size = struct.unpack_from("<H2xII", item, 4)
        _need(end <= offset <= offset + size <= total, "its file list is damaged")
        members[item[64:].split(b"\0")[0]] = (crc, data[offset:offset + size])
    for name in (b"flash.bin", b"ota.bin"):
        _need(name in members, f"it has no {name.decode()}")
        crc, raw = members[name]
        _need(crc == crc_hqx(raw, 0), f"{name.decode()} is damaged")

    updater = members[b"ota.bin"][1]
    first, sizes = _entry(updater, 0)[1], []
    _need(32 <= first <= len(updater), "its updater is damaged")
    for at in range(0, first - 31, 32):
        crc, offset, size, name = _entry(updater, at)
        _need(crc == crc_hqx(updater[offset:offset + size], 0), "its updater is damaged")
        if name == b"ble_app_ota.bin":
            sizes.append(size)
    _need(len(sizes) == 1 and 0 < sizes[0] <= MAX_UPDATER, "its updater does not fit this pin")

    flash = members[b"flash.bin"][1]
    _need(CODE_START + 64 < len(flash) <= MAX_CODE + 32, "it does not fit this pin")
    code = _unscramble_code(flash[CODE_START:])
    _need(code[16:30] == b"app_area_head\0", "it was made for a different chip")
    crc, offset, size, name = _entry(code, 32)
    app = code[offset:offset + size]
    _need(name == b"app.bin" and len(app) == size and CODE_START + offset + size <= MAX_CODE
          and crc == crc_hqx(app, 0), "the program inside is damaged")
    label = re.search(rb"BG02 UPDATE[ A-Za-z0-9.]{0,12}(?=\n)", app)
    _need(label, "it is not custom firmware for the BG02")
    return label[0].decode("ascii")
