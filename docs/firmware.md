# BG02 / LJ733_MB_V1.5 firmware build kit

Builds the ElectronicCats BADGE TOOL firmware for the BG02 without a flash dump.
Needs 64-bit Intel/AMD Linux and about 8 GB of free space.

    sudo apt install git curl make python3 xz-utils
    ./build.sh

The result is `bg02-custom-UNVERIFIED.ufw`. Nothing here connects to a badge.

"UNVERIFIED" means that two checks were skipped because they need a dump of the badge:
that its stock firmware is the exact version the project studied, and that the storage
the updater uses is empty. Make a dump before flashing: without one there
is no way back to the stock firmware.

The compiler and SDK come straight from JieLi's servers. They are not included here.

## Games and a version label

    ./build.sh v26

This adds a Games menu with Maze, Pong, Breakout, Snake, sound and Xbox controller support and shows
"BG02 UPDATE v26" on the Update screen. The result is `bg02-v26.ufw`.

To make room for games, it leaves out the lock screen picture, Bluetooth Mouse and
Bluetooth Spoofing.

The games are in `badge_games.h`, `badge_pong.h` and `badge_maze.h`, and the sounds in
`badge_sound.h`. Speeds, lives and sizes are at the top
of each game.

## Maze

Find the key, then the portal. Each level is a new, bigger maze.

    left stick   walk                right trigger, A   fire
    right stick  turn                Y, LB              map
    start        pause               select             leave

Without a controller: drag to turn, keep holding to walk, tap to fire.

Frames are timed to the screen (`badge_screen.h`), so that the picture does not tear.

## Doom

Games -> Doom is the real engine with the first level of the shareware game. It needs its data
(`doom-data.bin`) in the space of the stock pictures: `flash/bg02_doom.py install` puts it there and
`bg02_doom.py restore` puts the pictures back from your backup. The data and the firmware have
to come from the same kit.

    left stick   walk, sidestep      right trigger, A   fire
    right stick  turn                B, X               open doors, use switches
    left trigger walk slowly         LB, RB or Y        weapons
    start        menu                select             map; hold it to leave

The view is 160 by 120 and fills the round screen, with the status bar on top; what the round edge
hides is not drawn. The sound goes straight into the speaker hardware's buffer: JieLi's own code for that restarts the
whole pin when its count of the samples is off by one. If the hardware ever stops, the sound is started
again and the game goes on. The line at the top then says "SOUND 1" and shows, three seconds
each, "1" with where the hardware was, and a letter for each setting that had changed
(the list is `snd_regs` in `badge_sound.h`).

While Doom runs, the processor is at 192 MHz (`DOOM_CLOCK`), not at its limit of 288 MHz.

If the program itself crashes, or hangs for 8 seconds, the pin restarts. Open Doom again afterwards: it
then shows how the last game went, and if it is known where it crashed, three more pages, one each time that you open it (`badge_crash.h`).
`bg02-v26-names.tar.xz` from the same build turns those numbers into names.

Doom has a task of its own, at a lower priority than everything else in the firmware, and the sound just below
Bluetooth. When it did not, the other tasks fell behind until the pin ran out of memory.

While Doom runs, its engine lives in LVGL's memory, because the memory that the speaker and Bluetooth
share is small. The line at the top shows how
much of that is left, the seconds played, and whether the sound or the music had to be restarted.

The music is the game's own, played by a small synth (`doom/doom_music.c`). All nine songs of the
shareware game are there: each time you finish the level, it starts again with the next one.
Menu -> Options -> Sound sets how loud the music and the effects are; music at 0 costs no time.

A button on the pin leaves too. Leaving restarts the pin. Saving does not work yet.

The engine in `doom/` is Nicola Wrachien's port for small chips (MG21DOOM), based on doomhack's
GBADoom and PrBoom, with the changes for this pin, under the GPL version 2 (`doom/LICENSE`).
The level data was made smaller by Simon Howard's squashware. `badge_doom.h` is the menu's side
and `badge_load.h` writes the data. If the engine does not build, `build.sh` leaves it out.

The firmware's settings database, which was empty, is switched off: it was in the way.

## Test

Games -> Test (`badge_test.h`) shows free memory, flash speed and how much of the stock data area
is blank. It only reads. More tries the largest block of memory, then reading the flash directly, then how fast frames reach the screen.

## Controller

Open Games > Controller, then hold the controller's pair button until its light blinks fast.
It needs Bluetooth LE, so an Xbox controller with firmware 5 or newer. Once it is connected,
the d-pad or left stick moves, A selects and B goes back. It stays connected until you leave
the Games menu. The code is in `badge_pad.h`.

Once connected, that screen shows both sticks, both triggers and every button. Before that,
the grey line lists what happened, newest last. The number is in hex:

    C trying to connect, method 1 to 4      W how late the pin's software was (0.1 ms)
    V radio rounds before a link ended      r answers heard in them
    P, p pairing step                       E encrypted (0 = fine)
    A asked for pairing                     N button reports found
    R button report arrived (its size)      T gave up waiting at a step
    D disconnected (the reason)             K could not connect (the reason)
    G, M what the controller advertises
