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
plays Mission 1 (headless tests so far; the Mac window and launcher are next).
The game's Copylock is skipped with the key it checks for (see docs/NOTES.md).
`tools/sos.py` reads the disks the way the game does.

## Building (macOS)

    brew install cmake sdl3
    git clone https://github.com/logie-irl/CannonFodderHD.git && cd CannonFodderHD
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build
