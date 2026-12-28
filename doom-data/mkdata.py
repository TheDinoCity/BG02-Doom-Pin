"""Make doom_data.h and doom-data.bin: mkdata.py WAD WORKDIR [WAD WITH MUSIC]"""
import re, shutil, struct, subprocess, sys, zlib, os
from pathlib import Path
def with_music(wad, other):
    """Add the other file's songs after everything else, so that little on the pin has to change."""
    lumps = lambda d: [struct.unpack_from('<ii8s', d, struct.unpack_from('<i', d, 8)[0] + 16 * i) for i in range(struct.unpack_from('<i', d, 4)[0])]
    rows, at = lumps(wad), struct.unpack_from('<i', wad, 8)[0]
    assert at + 16 * len(rows) == len(wad) and not any(m.startswith(b'D_') for _, _, m in rows)
    out = bytearray(wad[:at])
    for a, n, m in lumps(other):
        if m.startswith(b'D_') and m != b'D_INTROA':       # that one is D_INTRO again
            out += b'\0' * (-len(out) % 4); rows.append((len(out), n, m)); out += other[a:a + n]
            print('song', m.rstrip(b'\0').decode(), n)
    out += b'\0' * (-len(out) % 4)
    struct.pack_into('<ii', out, 4, len(rows), len(out))
    return bytes(out) + b''.join(struct.pack('<ii8s', *r) for r in rows)
wad = Path(sys.argv[1]).read_bytes()
if len(sys.argv) > 3: wad = with_music(wad, Path(sys.argv[3]).read_bytes())
w = Path(sys.argv[2]); H = Path(__file__).parent
MARK, FLASH = 0x4D4F4F44, 0x105000                 # one sector after the start: the factory's index stays
BASE = 0x0C000000 + FLASH - 0x1000
al = lambda n, a=64: (n + a - 1) // a * a
tab = 64 + 1024; t = [tab, tab + 40960, tab + 57344, tab + 65540, ]
wadat = al(tab + 40960 + 16384 + 8196 + 8192) + 60  # so that the length word is on a multiple of 64
wadp = wadat + 4; cache = al(wadp + len(wad))
def head(size, sizes):
    s = f'''/* Made by mkdata.py. Where things are in the game data, as the pin's processor sees it. */
#ifndef DOOM_DATA_H
#define DOOM_DATA_H
#define DOOM_BASE        0x{BASE:08X}u
#define DOOM_MARK        0x{MARK:08X}u
#define DOOM_BLANK       (DOOM_BASE + 64)
#define DOOM_FINESINE    (DOOM_BASE + {t[0]})
#define DOOM_FINETANGENT (DOOM_BASE + {t[1]})
#define DOOM_TANTOANGLE  (DOOM_BASE + {t[2]})
#define DOOM_VIEWANGLETOX (DOOM_BASE + {t[3]})
#define DOOM_WAD         (DOOM_BASE + {wadp})
#define DOOM_CACHE       (DOOM_BASE + {cache})
#define DOOM_CACHE_SIZE  {size}
'''
    for k, v in sizes.items(): s += f'#define DOOM_SIZE_{k} {v}\n'
    return s + '#endif\n'
names = dict(SEG='seg_t', NODE='mapnode_t', SECTOR='sector_t', SUB='subsector_t', MOBJ='mobj_t', STATIC='static_mobj_t', NODE2='msecnode_t', FIXED='wad_immutable_flash_data_t', LEVEL='wad_level_flash_data_t')
env = dict(os.environ, H=str(H))
(w / 'doom').mkdir(exist_ok=True)
shutil.copytree(H.parent / 'firmware/doom', w / 'doom', dirs_exist_ok=True)
if not (w / 'doom/doom_names.h').exists(): (w / 'doom/doom_names.h').write_text('')
# ask a compiler how large the engine's records are
(w / 'doom/doom_data.h').write_text(head(65536, {}))
(w / 'q.c').write_text('#include "doomstat.h"\n#include "w_wad.h"\n#include "p_mobj.h"\n#include "r_defs.h"\n#include "global_data.h"\n' + ''.join(f'char q_{k}[sizeof({v})];\n' for k, v in names.items()))
subprocess.run('gcc -m32 -w -c -fno-pie -DDOOM_SIM -include doom/doom_port.h -Idoom q.c -o q.o', shell=True, check=True, cwd=w)
nm = subprocess.run('nm -S q.o', shell=True, check=True, cwd=w, capture_output=True, text=True).stdout
sizes = {m[2]: int(m[1], 16) for m in re.finditer(r' ([0-9a-f]+) \w q_(\w+)', nm)}
(w / 'doom/doom_data.h').write_text(head(65536, sizes))
img = bytearray(b'\0' * wadat + struct.pack('<I', len(wad)) + wad)
(w / 'first.bin').write_bytes(img)
subprocess.run('bash $H/mk.sh first -O1 -DDOOM_MAKE && ./first first.bin 300 1 1 cache.bin dump', shell=True, check=True, cwd=w, env=env)
c = (w / 'cache.bin').read_bytes().rstrip(b'\xff'); c += b'\xff' * (al(len(c), 64) - len(c))
img[tab:tab + 73732] = (w / 'tables.bin').read_bytes()
img += b'\0' * (cache - len(img)) + c; img += b'\xff' * (-len(img) % 256)
MARK = zlib.crc32(img[64:])                       # tells the firmware that this is the data it was built for
(w / 'doom/doom_data.h').write_text(head(len(c), sizes))
struct.pack_into('<IIII', img, 0, MARK, BASE, len(img), zlib.crc32(img[64:]))
(w / 'doom-data.bin').write_bytes(img)
print('image', len(img), 'ends at flash 0x%X' % (FLASH + len(img)), 'cache', len(c), sizes)
assert FLASH + len(img) <= 0x1DC000
