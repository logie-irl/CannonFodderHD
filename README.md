# CannonFodderHD

A faithful macOS port of **Cannon Fodder** (Sensible Software, 1993), Amiga
version, in the style of [FrontierHD](https://github.com/logie-irl/FrontierHD): the
original 68000 program from your own disks runs on a Musashi 68000 core.

Unlike Frontier, Cannon Fodder does not use AmigaOS: it boots from its own boot
block and reads its disks with its own loader ("SOS", Sensible's disk format),
straight from the hardware. So CannonFodderHD emulates an Amiga 500 with 1 MB of
chip memory and 512 KB more, as far as the game needs: the custom chips (copper,
blitter, bitplanes, sprites, Paula's audio and disk DMA), both CIAs (timers,
keyboard, drive control) and the floppy drive, reading your IPF disk images.

No game data is in this repository. You need your own disks as IPF (or ADF)
images: the 3-disk version.

## Status

Boots from your disks, runs the intro, Boot Hill and the mission briefing, and
plays Mission 1. The game's Copylock is skipped with the key it checks for (see
docs/NOTES.md). `tools/sos.py` reads the disks the way the game does.

## Building (macOS)

    brew install cmake sdl3
    git clone https://github.com/logie-irl/CannonFodderHD.git && cd CannonFodderHD
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build
    sh tools/make_app.sh --with-data ~/Downloads/cannon-fodder   # your 3 IPF disks inside
    open CannonFodderHD.app

Without `--with-data` the app has no game inside and the launcher asks for your
disks (CHOOSE DISKS: pick all three; each goes to its slot by what is on it).
An app with your disks inside is for your own use only.

## The launcher

- **Disks**: your three IPF images. The game asks for disks 2 and 3; they are
  swapped for you.
- **Picture**: window size, full screen (F11), display PIXEL / SMOOTH / 4:3
  (Cmd+D), scanlines (Cmd+L), filter NONE / EDGES / CRT (Cmd+G).
- **Enhancements**: each row's first value is the original game.
  - LANGUAGE: ENGLISH (the default) puts the German version's texts into
    English: briefings, mission and phase names, objectives, Boot Hill,
    credits, the load, save and disk menus, and the words drawn as pictures
    (TRY AGAIN, COMPLETE, GAME OVER, the roll of honour's banners). GERMAN
    leaves them as on the disks.
  - CPU SPEED: A500, x2, x4, x8 (Cmd+- / Cmd+= in the game): less slowdown
    when the screen is busy.
  - MOUSE SPEED: how far the pointer goes for a move of your Mac's mouse.
  - STEREO: AMIGA (each channel hard left or right), WIDE, MONO.

- **Trainer** (same kind of rows, in their own panel):
  - INVINCIBLE: nothing kills your troops (the game's own invincibility
    power-up, kept on). Cmd+I in the game.
  - RECRUITS: ENDLESS keeps at least 30 on Boot Hill. Cmd+R adds 15 any time.
  - SQUAD SIZE: MAP, or at least 4, 6 or 8 troops each phase (8 is the most
    the game can handle).

  Adding one: a name in `enum` in src/launcher.h, a row in `ENHANCEMENTS[]` in
  src/launcher.c, then use `set.enh[ENH_...]` where it takes effect. The
  launcher draws the row and saves it.

In the game: click to capture the mouse, F12 lets it go, Cmd+Q quits.

## Command line

    build/cannonfodder                          # the launcher
    build/cannonfodder D1.ipf D2.ipf D3.ipf     # straight into the game
    build/cannonfodder --probe D2.ipf           # which disk an image is (prints 2)
