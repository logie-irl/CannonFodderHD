/* CannonFodderHD: the emulated Amiga 500 the game runs on.
 *
 * Memory: 1 MB of chip memory at $000000, 512 KB of "slow" memory at $C00000,
 * the custom chips at $DFF000, the CIAs at $BFxxxx. No Kickstart: the game
 * boots from its own boot block and drives the hardware itself. */
#ifndef AMIGA_H
#define AMIGA_H

#include <stdint.h>
#include <stddef.h>

#define CHIP_SIZE   0x100000u
#define SLOW_BASE   0xC00000u
#define SLOW_SIZE   0x080000u
#define ROM_BASE    0xF80000u            /* our own exception stubs live here */

extern uint8_t ram[0x1000000];

static inline uint32_t rd8(uint32_t a) { return ram[a & 0xFFFFFF]; }
static inline uint32_t rd16(uint32_t a) { a &= 0xFFFFFE; return (uint32_t)ram[a] << 8 | ram[a + 1]; }
static inline uint32_t rd32(uint32_t a) { return rd16(a) << 16 | rd16(a + 2); }
static inline void wr8(uint32_t a, uint32_t v) { ram[a & 0xFFFFFF] = (uint8_t)v; }
static inline void wr16(uint32_t a, uint32_t v) { a &= 0xFFFFFE; ram[a] = (uint8_t)(v >> 8); ram[a + 1] = (uint8_t)v; }
static inline void wr32(uint32_t a, uint32_t v) { wr16(a, v >> 16); wr16(a + 2, v); }
static inline int is_chip(uint32_t a) { return a < CHIP_SIZE; }

/* timing: a PAL line is 227 colour clocks = 454 CPU cycles (7.09 MHz) */
#define LINE_CYCLES 454
#define FRAME_LINES 313
uint64_t cycles_now(void);                 /* CPU cycles since power on (main.c) */
extern int cpu_mult;                       /* CPU speed: times the A500's */

/* chips.c: the custom chips */
uint32_t chips_read(uint32_t a, int size);
void     chips_write(uint32_t a, uint32_t v, int size);
void     chips_line(int line, void (*cpu)(int cycles));   /* one scan line: copper, CPU, display, sound */
void     chips_frame_start(void);
extern uint32_t chips_fb[256][320];        /* the 320 x 256 PAL picture, 0x00RRGGBB */
void     chips_intreq_set(uint16_t bits);
void     chips_mouse(int dx, int dy, int left, int right);
int      chips_mouse_left(void);
int      chips_audio(int16_t *out, int max);   /* stereo samples made since the last call */
int      chips_line_now(void);
uint16_t chips_adkcon(void);
uint16_t chips_dmacon(void);
uint16_t chips_reg(uint32_t off);
void     chips_report(void);

/* cia.c: the two CIAs */
uint32_t cia_read(uint32_t a);
void     cia_write(uint32_t a, uint32_t v);
void     cia_reset(void);
void     cia_sync(void);                   /* bring the timers up to now */
void     cia_vsync(void);                  /* CIA-A TOD */
void     cia_hsync(void);                  /* CIA-B TOD */
void     cia_flag_b(void);                 /* the drive's index pulse */
void     cia_key(int rawkey, int down);    /* queue a key for the keyboard */
void     cia_line(void);                   /* keyboard delivery */
uint8_t  cia_b_prb(void);                  /* drive control lines */

/* disk.c: the floppy drive DF0 */
int      disk_load(int n, const char *path, char *err, size_t errlen);   /* disk n (0-2): an IPF image */
void     disk_insert(int n);               /* -1: no disk */
int      disk_current(void);
uint8_t  disk_cia_a_bits(void);            /* CIA-A PRA bits 2-5: /CHNG /WPRO /TK0 /RDY */
void     disk_control(uint8_t old, uint8_t prb);   /* CIA-B PRB written */
void     disk_dsklen(uint16_t v);
void     disk_line(void);                  /* DMA completion, index pulses */
int      disk_bootblock(uint8_t out[1024]);   /* disk 1's boot block (AmigaDOS sectors 0-1) */
uint16_t disk_dskbytr(void);
int      disk_probe(const char *path);     /* which disk (1-3) an IPF image is, 0 none */

void log_msg(const char *fmt, ...);

#endif
