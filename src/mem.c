/* The address space as Musashi sees it. */
#include "amiga.h"
#include "m68k.h"
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>

uint8_t ram[0x1000000];

static int custom(uint32_t a) { return a >= 0xDFF000 && a < 0xE00000; }
static int cia(uint32_t a) { return a >= 0xBF0000 && a < 0xC00000; }
static int mapped(uint32_t a)               /* chip, slow memory and our ROM stubs */
{
    return a < CHIP_SIZE || (a >= SLOW_BASE && a < SLOW_BASE + SLOW_SIZE) || a >= ROM_BASE;
}

unsigned int m68k_read_memory_8(unsigned int a)
{
    a &= 0xFFFFFF;
    if (custom(a)) return chips_read(a, 1);
    if (cia(a)) return cia_read(a);
    return mapped(a) ? rd8(a) : 0;
}
unsigned int m68k_read_memory_16(unsigned int a)
{
    a &= 0xFFFFFF;
    if (custom(a)) return chips_read(a, 2);
    if (cia(a)) return cia_read(a & ~1u) << 8 | cia_read(a | 1);
    return mapped(a) ? rd16(a) : 0;
}
unsigned int m68k_read_memory_32(unsigned int a)
{
    return m68k_read_memory_16(a) << 16 | m68k_read_memory_16(a + 2);
}
/* tests: CF_WWATCH=lo-hi logs CPU writes there (CF_WWATCH_FROM=frame: from then on) */
static uint32_t ww_lo = 1, ww_hi;
static void wwatch(uint32_t a, uint32_t v, int size)
{
    if (ww_lo == 1) {
        const char *e = getenv("CF_WWATCH");
        ww_lo = 0; ww_hi = 0;
        if (e) sscanf(e, "%x-%x", &ww_lo, &ww_hi);
    }
    if (a + (uint32_t)size <= ww_lo || a > ww_hi) return;
    static int n;
    if (n++ < 400000) fprintf(stderr, "w%d $%06X = %X pc $%06X\n", size, a, v, m68k_get_reg(NULL, M68K_REG_PPC));
}

void m68k_write_memory_8(unsigned int a, unsigned int v)
{
    a &= 0xFFFFFF;
    if (ww_hi) wwatch(a, v, 1);
    else if (ww_lo == 1) wwatch(a, v, 1);
    if (custom(a)) chips_write(a, v & 0xFF, 1);
    else if (cia(a)) cia_write(a, v & 0xFF);
    else if (mapped(a) && a < ROM_BASE) wr8(a, v);
}
void m68k_write_memory_16(unsigned int a, unsigned int v)
{
    a &= 0xFFFFFF;
    if (ww_hi) wwatch(a, v, 2);
    else if (ww_lo == 1) wwatch(a, v, 2);
    if (custom(a)) chips_write(a, v & 0xFFFF, 2);
    else if (cia(a)) { cia_write(a & ~1u, (v >> 8) & 0xFF); cia_write(a | 1, v & 0xFF); }
    else if (mapped(a) && a < ROM_BASE) wr16(a, v);
}
void m68k_write_memory_32(unsigned int a, unsigned int v)
{
    m68k_write_memory_16(a, v >> 16);
    m68k_write_memory_16(a + 2, v & 0xFFFF);
}
unsigned int m68k_read_disassembler_8(unsigned int a) { return rd8(a); }
unsigned int m68k_read_disassembler_16(unsigned int a) { return rd16(a); }
unsigned int m68k_read_disassembler_32(unsigned int a) { return rd32(a); }

void log_msg(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
}
