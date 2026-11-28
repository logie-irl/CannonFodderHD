# Notes on Cannon Fodder (Amiga, 3 disks, 1993)

Studied from the German release (Virgin, "(DE)"): three SPS IPF images.

## Machine

The game needs 1 MB of chip memory and 512 KB of other memory (WHDLoad's
read-me). It takes over the machine from the boot block: no AmigaOS calls.
Copy protection: the "SOS" track format itself; the game also carries Rob
Northen Copylock routines, but according to the WHDLoad install all four accept
any disk (they force the serial key).

## Disks

Disk 1 track 0 (cylinder 0, head 0) is a standard AmigaDOS boot block ("DOS\0").
Every other used track is one SOS block after the sync $4489 $4489:

- 1539 longs, written as their even bits (1539 MFM longs, `value & $55555555`)
  then their odd bits (1539 more, `(value >> 1) & $55555555`)
- long 0 'SOS6', long 1 the track number (disk number << 16 | track), long 2 a
  check value, then 1536 longs = 6144 bytes of data, 12 blocks of 512
- check: -'SOS6' + long1 - long2 - (sum of the data longs) = 0 (mod 2^32)

The track numbers in the data are 2-159 on each disk (cylinder 1 onwards; disk
1 uses 160 tracks less 2, disks 2 and 3 carry their disk number in the top word).

Track 2 is the directory: "Sensi disk", "Requested ", the number of entries
(word at +26), then 32-byte entries from +32:

| offset | size | |
|---|---|---|
| 0 | 16 | name |
| 16 | 4 | size |
| 20 | 6 | ? |
| 26 | 1 | first track |
| 27 | 1 | first block (0-11) |
| 28 | 4 | size |

A file is a chain of 512-byte blocks: 510 bytes of data, then the track and
block of the next. Disk 1 has 24 files (the intro pictures and music, `fload`,
the game programs `FODDERS`, `FODDERF`, `FODDERC`, about 76 KB each), disk 2 141
and disk 3 139 (maps `*.map`/`*.spt`, pictures `*.lbm` (IFF), sounds). Many are
packed with Rob Northen's RNC method 1 (`RNC\1`). `tools/sos.py` lists and
copies them.

## Booting

The boot block (entered at +12) turns off interrupts and DMA, copies its loader
to $72222 and runs it. The loader drives the hardware directly:

- CIA-A PRA bit 5 (/DSKRDY), bit 4 (/DSKTRACK0); CIA-B PRB motor, select, side,
  direction, step
- CIA-B timer A (ICR $BFDD00 bit 0) for its delays
- disk DMA: ADKCON $A500/$5A00 (MFM, word sync), DSKSYNC $4489, DSKPT, DSKLEN
  written twice with the length in words | $8000, then INTREQR bit 1 (DSKBLK)
  polled
- reads track 2 (the directory), checks 'SOS6', finds its file by number and
  loads it block by block, then jumps to it

## The Copylock

Starting a mission (clicking Boot Hill's "go") copies a Rob Northen Copylock
from $8A812 to $75F60 and enters it with `JMP $75F60`, registers loaded from a
table beside it. The copylock comes back to the instruction after the JMP,
`CMP.L #$3D742CF1,D0` (German version), and from there to the caller. What we
learned getting it to run for real:

- It runs in trace mode: the trace handler (built on the stack) decrypts each
  instruction and mixes the stacked SR into its keys, so Musashi needs
  `M68K_EMULATE_TRACE`.
- It reads cylinder 0, upper head of disk 2 through DSKBYTR, not DMA: waits for
  WORDEQUAL with DSKSYNC $8911, $8912, $8914 (and $8951), then counts loop
  turns for 1023 bytes. The IPF marks that track with density type 3
  ("Copylock Amiga"): the sectors after $8912, $8911 and $8914 were written
  5.5% fast, 0.5% fast and 4.5% slow, from the gap before each sector. With
  that timing our counts come out $D3C, $DFE, $EBF.
- DSKBYTR's byte shifter restarts at the end of a matching sync word (with
  WORDSYNC on); the sync word's own low byte is not reported as a byte.
- Even so, its exit pops the table's encrypted A1 as the return address
  ($9AA05B62) instead of $8A792, so something in its final stage still differs
  from a real 68000 and Amiga. Since the key is fixed anyway (WHDLoad's notes:
  all four copylocks force it), `copylock()` in main.c returns at once: it
  spots the copylock's first three instructions (`MOVEM.L D0-A7,-(SP)`,
  `PEA`, `MOVE.L (SP)+,$10`), checks it was entered with `JMP` and that the
  next instruction is `CMP.L #key,D0`, and resumes there with that key in D0.

Test hooks used for this (headless runner): `CF_WATCH=hex` prints registers
when the PC gets there, `CF_RING=1` prints the last 4000 instructions before an
unhandled exception or `CF_STOP_AT`, `CF_VECLOG=1` logs exceptions taken.

## The trainer (src/trainer.c)

Found from the routine that counts the troops a phase needs ($9E37E in the
German version; OpenFodder's Phase_Soldiers_Count), so it follows the game if
another version puts it elsewhere: the sprite table (45 sprites of 118 bytes at
$FDB2C), the squad (8 records of 12 bytes at $80664) and the recruits left
(word at $80638). Sprite fields: +0 x (-32768 free), +4 y, +24 type (0 your
troops), +70 its squad record, +117 power-up flags (bit 1 invincible). Squad
record +4: its sprite's offset in the table.

- Invincible: bit 1 of +117 set on your troops every frame.
- Bigger squad: when the counting routine starts, troop sprites are copied
  into free slots among the first 30, so the game takes more recruits.
- Recruits: the word kept at 30 or more; Cmd+R adds 15.

Test hooks: CF_TRAINER=invincible,recruits,squad; CF_WWATCH=lo-hi logs writes.

## English (src/translate.c, src/english.h)

The German version's texts are plain bytes in its program, $FF after each
(Ä Ö Ü as $8E $99 $9A in the briefing font, ä ö ü $84 $94 $81 elsewhere):
credits at $9D28C (read in sequence, a layout byte or two before each piece),
objectives at $A4EDE (pointer table $A4EBE), Boot Hill's score line $A659E,
the briefing at $A84C2-$A8665, mission names (pointers at $A8932, 24) and phase
names (pointers at $A8992, 72), the load/save/disk menus at $AA756-$AB552.

tools/make_english.py writes src/english.h from a dump taken at a briefing: each
German text with its English. At run time an English text that fits goes where
the German was; a longer one goes into our ROM space ($F88000 on) and the game's
pointers to the German are moved to it; credits keep their length (spaces both
sides, they are centred). The program is unpacked as it loads, copying from what
it has already unpacked, so nothing is changed until every text is there and
has not changed for 10 frames.

English mission and phase names are the English version's as far as known (a
SNES walkthrough's list; the SNES renamed a few).

### Words drawn as pictures

- In a mission: VERSUCH ES / NOCHEINMAL (sprite sheets $CA + $CB, side by side,
  64 pixels apart), BEENDET under MISSION / PHASE ($A0), SPIELENDE ($C1). They
  are cut from the terrain's copt picture (320 x 337, 4 planes of 13480 bytes
  at $3294A) through the in-game sheet table at $8DE8E: each sheet {picture,
  mask, columns, rows}, drawn (columns - 1) x 16 pixels wide; the mask is the
  planes ORed, columns x 2 bytes a row, made by the game (0 until then).
- The roll of honour's banners SIEGREICHE HELDON and IN AUSFUEHRUNG SEINER
  DIENSTE VERSCHWUNDEN: rankfont picture (320 x 256, 5 planes of 10240 bytes,
  also at $3294A), rows 186 and 214, 224 x 28, gold colour 12 on stone.

make_english.py redraws them in English (TRY AGAIN, COMPLETE, GAME OVER, HEROES
IN VICTORY, LOST IN SERVICE): the small letters from the German ones plus T, Y,
G drawn to match; the big ones rendered with Liberation Serif, outlined like the
German; banner letters replaced with stone from the picture's empty stone
block. translate.c puts them in when a sheet's (or banner's) pixels are the
German word, checked 10 times a second. Only the jungle terrain's copt picture
has been checked; another terrain whose words differ stays German until added.
