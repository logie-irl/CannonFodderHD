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
