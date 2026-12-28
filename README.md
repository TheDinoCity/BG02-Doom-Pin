# BG02 Doom Pin

DOOM on a $4.50 electronic anime pin, with sound, music and an Xbox controller.

This is custom firmware for the **BG02** pin with the **LJ733_MB_V1.5** board: a JieLi AC7076A6
chip, 2 MB of flash, about 220 KB of main memory and a round 240x240 screen. It is installed
over Bluetooth.

> **Work in progress.** Doom still crashes and restarts the pin after a few minutes. The cause is not
> known yet.

> **Risk.** Only for the board above: other pins called BG02 can be different. Flashing can brick the
> pin, and without a full flash dump of your own pin there is no way back to the stock firmware.

## What works

- The first level of shareware Doom, full screen, with sound effects and music
- An Xbox controller connected straight to the pin (Bluetooth LE, controller firmware 5 or newer)
- A 3D maze shooter, Pong, Breakout and Snake
- Updates over Bluetooth from Windows

Not yet: the other levels, and saving.

## What is here

| Folder | What it is |
|---|---|
| `firmware/` | Adds the games to the ElectronicCats firmware and builds it. `firmware/doom/` is the engine |
| `doom-data/` | Makes `doom-data.bin`, the game data, from squashware |
| `flash/` | Sends the firmware and the game data to the pin |
| `docs/firmware.md` | Controls, the crash report, and how the parts work |

There are no finished firmware files, game data or stock pictures here. You make the first two
yourself with the steps below.

## 1. Make the game data (64-bit Linux)

    sudo apt install git curl make python3 xz-utils clang gcc-multilib

Get `newdoom1.wad` and `newdoom1_1lev.wad` from
[squashware](https://github.com/fragglet/squashware), then:

    cd doom-data
    ./make_data.sh /path/to/newdoom1_1lev.wad /path/to/newdoom1.wad

This writes `flash/doom-data.bin`. If it says that `doom_data.h` has changed, that is fine: just do
this step before the next one. The firmware only accepts the data that it was built with.

## 2. Build the firmware (64-bit Intel/AMD Linux, about 8 GB free)

    cd firmware
    ./build.sh v26

The result is `firmware/bg02-v26.ufw`. The compiler and SDK are downloaded from JieLi.

## 3. Install it (Windows, Python 3.10 or newer)

The tools need `qix-ble` from
[jieli-ble-badge-research](https://github.com/ElectronicCats/jieli-ble-badge-research):

    pip install ./jieli-ble-badge-research/tools/qix-ble

**From the stock firmware**, follow that project's own guide first, including its warnings and how to
make a dump: [BG02 notes](https://github.com/ElectronicCats/jieli-ble-badge-research/blob/main/docs/bg02-hardware.md).

**On a pin that already runs this firmware**, open Settings > Update on the pin, take it off the
charger, and use its Bluetooth address:

    cd flash
    python bg02_flash.py update AA:BB:CC:DD:EE:FF ..\firmware\bg02-v26.ufw

**Doom's data** goes in the space of the stock pictures. Back those up first, with the pin on the
Update screen again each time:

    python bg02_backup.py AA:BB:CC:DD:EE:FF
    python bg02_doom.py install AA:BB:CC:DD:EE:FF

`python bg02_doom.py restore ADDRESS` puts the pictures back. The backup holds the pictures only, not
the stock firmware.

## Credits

- [jieli-ble-badge-research](https://github.com/ElectronicCats/jieli-ble-badge-research) by Electronic
  Cats: the firmware this builds on, and how to talk to the pin
- [MG21DOOM](https://github.com/gbuzogany/MG21DOOM), Nicola Wrachien's Doom port for small chips, based
  on doomhack's [GBADoom](https://github.com/doomhack/GBADoom) and PrBoom
- [squashware](https://github.com/fragglet/squashware) by Simon Howard: the shrunken game data
- id Software: DOOM

Much of the code was written with Claude.

## Licenses

- `firmware/doom/`, and `doom-data/host.c`, which is built together with it: GNU GPL version 2, see
  `firmware/doom/LICENSE`. The engine was changed for this pin in December 2026.
- Parts adapted from Electronic Cats' project: MIT, see `flash/THIRD_PARTY_NOTICES.md`.
- Everything else: MIT, see `LICENSE`.

The JieLi SDK and libraries are not included and have their own terms. A finished firmware file joins
them with the GPL engine, so do not pass one on without checking those licenses.

DOOM is a trademark of id Software. This is an unofficial fan project.
