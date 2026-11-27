/* The custom chips at $DFF000: interrupts, DMA control, the beam, the copper,
 * the display (bitplanes and sprites), the blitter, Paula's sound and the
 * disk registers (disk.c does the drive).
 *
 * A frame is 313 lines of 227 colour clocks (454 CPU cycles). On each line the
 * copper runs up to each WAIT, the CPU in between; the line is drawn at its end
 * from what was fetched, with colour changes the copper made along the line
 * placed where they happened. */
#include "amiga.h"
#include "m68k.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint16_t reg[256];                      /* last value written to each register */
static uint16_t intena, intreq, dmacon, adkcon;
static int line_no, frame_lof = 1;
static uint32_t frame_count;

uint16_t chips_reg(uint32_t off) { return reg[(off & 0x1FE) / 2]; }
uint16_t chips_adkcon(void) { return adkcon; }
uint16_t chips_dmacon(void) { return dmacon; }
int chips_line_now(void) { return line_no; }

/* ---- interrupts: the highest enabled, requested source sets the CPU's level */
static void update_irq(void)
{
    static const int level[14] = {1, 1, 1, 2, 3, 3, 3, 4, 4, 4, 4, 5, 5, 6};
    int lv = 0;
    if (intena & 0x4000) {
        uint16_t act = intena & intreq & 0x3FFF;
        for (int b = 13; b >= 0; b--)
            if (act >> b & 1 && level[b] > lv) lv = level[b];
    }
    {
        static int dbg = -1, last = -1;
        if (dbg < 0) dbg = getenv("CF_IRQLOG") != NULL;
        if (dbg && lv != last) fprintf(stderr, "irq level %d (INTENA %04X INTREQ %04X) line %d\n", lv, intena, intreq, line_no);
        last = lv;
    }
    m68k_set_irq((unsigned)lv);
}
void chips_intreq_set(uint16_t bits) { intreq |= bits; update_irq(); }

/* ---- the beam ---- */
static uint64_t line_t0;
static int line_cycle(void)                    /* CPU cycles into the line */
{
    int c = (int)((cycles_now() - line_t0) / (uint64_t)cpu_mult);
    return c < LINE_CYCLES ? c : LINE_CYCLES - 1;
}

/* ---- the mouse ---- */
static uint8_t mouse_x, mouse_y;
static int mouse_l, mouse_r;
void chips_mouse(int dx, int dy, int left, int right)
{
    mouse_x = (uint8_t)(mouse_x + dx);
    mouse_y = (uint8_t)(mouse_y + dy);
    mouse_l = left;
    mouse_r = right;
}
int chips_mouse_left(void) { return mouse_l; }

static void blit(void);
static void dma_changed(uint16_t old);
static void colour_change(int idx, uint16_t v);
static int bzero_flag;

uint32_t chips_read(uint32_t a, int size)
{
    uint32_t off = a & 0x1FE, v;
    switch (off) {
    case 0x02: v = dmacon | (bzero_flag ? 0x2000 : 0); break;
    case 0x04: v = (uint32_t)frame_lof << 15 | 0x2000 | ((line_no >> 8) & 1); break;   /* ECS Agnus (1 MB) */
    case 0x06: v = (uint32_t)(line_no & 0xFF) << 8 | (uint32_t)(line_cycle() / 2); break;
    case 0x0A: v = (uint32_t)mouse_y << 8 | mouse_x; break;
    case 0x0C: v = reg[0x0C / 2]; break;       /* joystick: set by main */
    case 0x10: v = adkcon; break;
    case 0x16: v = mouse_r ? 0xFB00 : 0xFF00; break;   /* POTGOR: right button */
    case 0x18: v = 0x3000; break;              /* SERDATR: transmit buffer empty */
    case 0x1A: v = disk_dskbytr(); break;
    case 0x1C: v = intena; break;
    case 0x1E: v = intreq; break;
    case 0x0E: v = 0; break;                   /* CLXDAT */
    default: v = 0xFFFF;                       /* write-only registers */
    }
    if (size == 1) return (a & 1) ? (v & 0xFF) : v >> 8;
    return v;
}

static void setclr(uint16_t *r, uint32_t v)
{
    if (v & 0x8000) *r |= v & 0x7FFF;
    else *r &= ~v;
}

void chips_write(uint32_t a, uint32_t v, int size)
{
    uint32_t off = a & 0x1FE;
    if (size == 1) v = (a & 1) ? v : v << 8 | v;   /* a byte goes to both halves */
    reg[off / 2] = (uint16_t)v;
    switch (off) {
    case 0x24: disk_dsklen((uint16_t)v); break;
    case 0x2A: break;                          /* VPOSW */
    case 0x58: blit(); break;
    case 0x88: case 0x8A: {                    /* COPJMP */
        extern uint32_t cop_pc_set(int which);
        cop_pc_set(off == 0x88 ? 1 : 2);
        break;
    }
    case 0x96: { uint16_t old = dmacon; setclr(&dmacon, v); dma_changed(old); break; }
    case 0x9A: setclr(&intena, v); update_irq(); break;
    case 0x9C: setclr(&intreq, v); update_irq(); break;
    case 0x9E: setclr(&adkcon, v); break;
    case 0x0C: case 0x36: break;
    }
    if (off >= 0x180 && off < 0x1C0) colour_change((int)(off - 0x180) / 2, (uint16_t)v);
}

/* ---- Paula: four DMA sound channels (0 and 3 left, 1 and 2 right) ---- */
#define AUDIO_RATE 44100
#define PAULA_CLOCK 3546895.0
typedef struct Chan { int on; uint32_t pt, left; double phase; int8_t cur; } Chan;
static Chan chan[4];
static int16_t abuf[AUDIO_RATE];
static int an;
static double aacc;

static void chan_start(int c)
{
    chan[c].pt = (uint32_t)reg[(0xA0 + 16 * c) / 2] << 16 | reg[(0xA2 + 16 * c) / 2];
    uint32_t len = reg[(0xA4 + 16 * c) / 2];
    chan[c].left = (len ? len : 0x10000) * 2;
    intreq |= (uint16_t)(0x80 << c);           /* AUDx: the next location may be set */
    update_irq();
}

static void dma_changed(uint16_t old)
{
    for (int c = 0; c < 4; c++) {
        int was = (old & 0x200) && (old >> c & 1), now = (dmacon & 0x200) && (dmacon >> c & 1);
        if (now && !was) { chan[c].on = 1; chan[c].phase = 0; chan_start(c); }
        if (!now) chan[c].on = 0;
    }
}

static void audio_samples(int n)
{
    for (int i = 0; i < n && an + 2 <= AUDIO_RATE; i++) {
        int mix[2] = {0, 0};
        for (int c = 0; c < 4; c++) {
            Chan *ch = &chan[c];
            if (!ch->on) continue;
            uint16_t per = reg[(0xA6 + 16 * c) / 2];
            if (per < 64) per = 64;
            int vol = reg[(0xA8 + 16 * c) / 2] & 0x7F;
            if (vol > 64) vol = 64;
            mix[c == 0 || c == 3 ? 0 : 1] += ch->cur * vol;
            ch->phase += PAULA_CLOCK / per / AUDIO_RATE;
            while (ch->phase >= 1.0) {
                ch->phase -= 1.0;
                ch->cur = (int8_t)rd8(ch->pt);
                ch->pt++;
                if (--ch->left == 0) chan_start(c);
            }
        }
        for (int k = 0; k < 2; k++) {
            int v = mix[k] * 2;
            abuf[an++] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
    }
}

int chips_audio(int16_t *out, int max)
{
    int n = an < max ? an : max;
    memcpy(out, abuf, (size_t)n * 2);
    memmove(abuf, abuf + n, (size_t)(an - n) * 2);
    an -= n;
    return n;
}

/* ---- the blitter: done at once when BLTSIZE is written ---- */
static void blit(void)
{
    uint16_t con0 = reg[0x40 / 2], con1 = reg[0x42 / 2], size = reg[0x58 / 2];
    uint32_t pa = ((uint32_t)reg[0x50 / 2] << 16 | reg[0x52 / 2]) & 0x1FFFFE, pb = ((uint32_t)reg[0x4C / 2] << 16 | reg[0x4E / 2]) & 0x1FFFFE;
    uint32_t pc = ((uint32_t)reg[0x48 / 2] << 16 | reg[0x4A / 2]) & 0x1FFFFE, pd = ((uint32_t)reg[0x54 / 2] << 16 | reg[0x56 / 2]) & 0x1FFFFE;
    int16_t ma = (int16_t)(reg[0x64 / 2] & 0xFFFE), mb = (int16_t)(reg[0x62 / 2] & 0xFFFE);
    int16_t mc = (int16_t)(reg[0x60 / 2] & 0xFFFE), md = (int16_t)(reg[0x66 / 2] & 0xFFFE);
    uint8_t mint = (uint8_t)con0;
    int h = size >> 6 ? size >> 6 : 1024, w = size & 63 ? size & 63 : 64;
    uint16_t adat = reg[0x74 / 2], bdat = reg[0x72 / 2], cdat = reg[0x70 / 2];
    uint16_t any = 0;
    if (con1 & 1) {                            /* line mode */
        int ash = con0 >> 12, oct = (con1 >> 2) & 7, sing = (con1 >> 1) & 1;
        int16_t err = (int16_t)(pa & 0xFFFF);
        uint16_t texture = bdat;
        int tsh = con1 >> 12;
        uint32_t cp = pc;
        int first = 1;
        for (int i = 0; i < h; i++) {
            uint16_t av = (uint16_t)(adat >> ash);
            uint16_t bv = (uint16_t)(((texture >> tsh) & 1) ? 0xFFFF : 0);
            uint16_t c = (uint16_t)rd16(cp), d = 0;
            for (int b = 0; b < 16; b++) {
                int idx = ((av >> b & 1) << 2) | ((bv >> b & 1) << 1) | (c >> b & 1);
                d |= (uint16_t)(((mint >> idx) & 1) << b);
            }
            if (!sing || first) { if (is_chip(cp)) wr16(cp, d); any |= d; }
            first = 0;
            int sud = (oct >> 2) & 1, sul = (oct >> 1) & 1, aul = oct & 1;
            int xs = 0, ys = 0;
            if (err >= 0) {
                if (sud) { ys = sul ? -1 : 1; xs = aul ? -1 : 1; }
                else { xs = sul ? -1 : 1; ys = aul ? -1 : 1; }
                err = (int16_t)(err + ma);
            } else {
                if (sud) ys = sul ? -1 : 1; else xs = sul ? -1 : 1;
                err = (int16_t)(err + mb);
            }
            if (ys) first = 1;
            if (xs) {
                ash += xs;
                if (ash > 15) { ash = 0; cp += 2; }
                if (ash < 0) { ash = 15; cp -= 2; }
            }
            if (ys) cp += (uint32_t)(ys * mc);
            tsh = (tsh + 15) & 15;
        }
        reg[0x52 / 2] = (uint16_t)err;
    } else {
        int desc = con1 & 2, ash = con0 >> 12, bsh = con1 >> 12;
        int fill = (con1 >> 3) & 3;
        int usea = con0 & 0x800, useb = con0 & 0x400, usec = con0 & 0x200, used = con0 & 0x100;
        int step = desc ? -2 : 2;
        for (int y = 0; y < h; y++) {
            int fc = (con1 >> 2) & 1;
            uint16_t aold = 0, bold = 0;
            for (int x = 0; x < w; x++) {
                uint16_t av = usea ? (uint16_t)rd16(pa) : adat, bv = useb ? (uint16_t)rd16(pb) : bdat;
                uint16_t cv = usec ? (uint16_t)rd16(pc) : cdat;
                if (usea) pa += (uint32_t)step;
                if (useb) pb += (uint32_t)step;
                if (usec) pc += (uint32_t)step;
                uint16_t am = av;
                if (x == 0) am &= reg[0x44 / 2];
                if (x == w - 1) am &= reg[0x46 / 2];
                uint16_t as, bs;
                if (!desc) {
                    as = (uint16_t)(((uint32_t)aold << 16 | am) >> ash);
                    bs = (uint16_t)(((uint32_t)bold << 16 | bv) >> bsh);
                } else {
                    as = (uint16_t)((((uint32_t)am << 16 | aold) << ash) >> 16);
                    bs = (uint16_t)((((uint32_t)bv << 16 | bold) << bsh) >> 16);
                }
                aold = am; bold = bv;
                uint16_t d = 0;
                for (int b = 0; b < 16; b++) {
                    int idx = ((as >> b & 1) << 2) | ((bs >> b & 1) << 1) | (cv >> b & 1);
                    d |= (uint16_t)(((mint >> idx) & 1) << b);
                }
                if (fill) {
                    uint16_t o = 0;
                    for (int b = 0; b < 16; b++) {
                        int bitv = d >> b & 1;
                        if (fill == 1) { o |= (uint16_t)((bitv | fc) << b); fc ^= bitv; }
                        else { fc ^= bitv; o |= (uint16_t)(fc << b); }
                    }
                    d = o;
                }
                any |= d;
                if (used) { if (is_chip(pd)) wr16(pd, d); pd += (uint32_t)step; }
            }
            if (usea) pa += (uint32_t)(desc ? -ma : ma);
            if (useb) pb += (uint32_t)(desc ? -mb : mb);
            if (usec) pc += (uint32_t)(desc ? -mc : mc);
            if (used) pd += (uint32_t)(desc ? -md : md);
        }
        reg[0x50 / 2] = (uint16_t)(pa >> 16); reg[0x52 / 2] = (uint16_t)pa;
        reg[0x4C / 2] = (uint16_t)(pb >> 16); reg[0x4E / 2] = (uint16_t)pb;
        reg[0x48 / 2] = (uint16_t)(pc >> 16); reg[0x4A / 2] = (uint16_t)pc;
        reg[0x54 / 2] = (uint16_t)(pd >> 16); reg[0x56 / 2] = (uint16_t)pd;
    }
    bzero_flag = !any;
    intreq |= 0x0040;                          /* BLIT */
    update_irq();
}

/* ---- the copper ---- */
static uint32_t cop_pc;
static int cop_state;                          /* 0 running, 1 waiting, 2 stopped */
static uint16_t cop_w1, cop_w2;

uint32_t cop_pc_set(int which)
{
    cop_pc = (uint32_t)reg[(which == 1 ? 0x80 : 0x84) / 2] << 16 | reg[(which == 1 ? 0x82 : 0x86) / 2];
    cop_state = 0;
    return cop_pc;
}

/* has the beam reached the WAIT's position? (vertical and horizontal, masked) */
static int cop_reached(int line, int hpos)
{
    int vp = (cop_w1 >> 8) & 0xFF, hp = cop_w1 & 0xFE;
    int vm = 0x80 | ((cop_w2 >> 8) & 0x7F), hm = cop_w2 & 0xFE;
    int bv = line & 0xFF, bh = hpos & 0xFE;
    if ((bv & vm) > (vp & vm)) return 1;
    if ((bv & vm) < (vp & vm)) return 0;
    return (bh & hm) >= (hp & hm);
}

/* run the copper at this line and position; returns the colour clock it waits for on this line, or -1 */
static int cop_hp = -1;                        /* where the copper is in the line while it runs */
static int copper(int line, int hpos)
{
    if (!(dmacon & 0x0200) || !(dmacon & 0x0080)) return -1;
    int lb = line & 0xFF;                     /* the copper compares the low 8 bits of the line */
    int hp = hpos;
    for (int n = 0; n < 400; n++) {
        if (cop_state == 2) return -1;
        if (cop_state == 1) {
            if (hp >= 0xE2) return -1;         /* too late in the line: looked at again on the next */
            if (!cop_reached(lb, hp)) {
                int vm = 0x80 | ((cop_w2 >> 8) & 0x7F);
                return (((cop_w1 >> 8) & vm) == (lb & vm)) ? (cop_w1 & 0xFE) : -1;
            }
            cop_state = 0;
        }
        if (hp >= 0xE2) return -1;             /* the end of the line: go on with the next */
        uint16_t w1 = (uint16_t)rd16(cop_pc), w2 = (uint16_t)rd16(cop_pc + 2);
        cop_pc += 4;
        hp += 4;                               /* two words fetched: four colour clocks */
        if (!(w1 & 1)) {                       /* MOVE */
            uint32_t r = w1 & 0x1FE;
            cop_hp = hp;
            if (r >= 0x80 || ((reg[0x2E / 2] & 2) && r >= 0x40)) chips_write(0xDFF000 + r, w2, 2);
            else { cop_state = 2; cop_hp = -1; return -1; }
            cop_hp = -1;
        } else if (!(w2 & 1)) {                /* WAIT */
            if (w1 == 0xFFFF && w2 == 0xFFFE) { cop_state = 2; return -1; }
            cop_w1 = w1; cop_w2 = w2; cop_state = 1;
        } else {                               /* SKIP */
            cop_w1 = w1; cop_w2 = w2;
            if (cop_reached(lb, hp)) cop_pc += 4;
        }
    }
    return -1;
}

/* ---- the display ---- */
uint32_t chips_fb[256][320];
static uint16_t pal[32];                       /* the colours at the start of the line */
typedef struct { int h; int idx; uint16_t v; } Change;
static Change changes[256];
static int nchanges;
static int line_drawing;

static void colour_change(int idx, uint16_t v)
{
    if (!line_drawing || nchanges >= 256) { pal[idx] = v & 0xFFF; return; }
    changes[nchanges].h = cop_hp >= 0 ? cop_hp : line_cycle() / 2;
    changes[nchanges].idx = idx;
    changes[nchanges].v = v & 0xFFF;
    nchanges++;
}

static uint32_t rgb12(uint16_t c)
{
    uint32_t r = (c >> 8) & 15, g = (c >> 4) & 15, b = c & 15;
    return (r * 17) << 16 | (g * 17) << 8 | (b * 17);
}

/* sprites: per sprite, its list pointer and current position */
typedef struct { uint32_t pt; int vstart, vstop, hstart, attach; uint16_t da, db; int on; } Spr;
static Spr spr[8];

static void sprite_ctl(Spr *s, uint32_t at)
{
    uint16_t pos = (uint16_t)rd16(at), ctl = (uint16_t)rd16(at + 2);
    s->vstart = (pos >> 8) | ((ctl & 4) << 6);
    s->vstop = (ctl >> 8) | ((ctl & 2) << 7);
    s->hstart = ((pos & 0xFF) << 1) | (ctl & 1);
    s->attach = ctl & 0x80;
    s->pt = at + 4;
}

void chips_frame_start(void)
{
    frame_count++;
    cop_pc_set(1);
    for (int n = 0; n < 8; n++) {
        Spr *s = &spr[n];
        s->on = 0;
        sprite_ctl(s, (uint32_t)reg[(0x120 + 4 * n) / 2] << 16 | reg[(0x122 + 4 * n) / 2]);
    }
    intreq |= 0x0020;                          /* VERTB */
    update_irq();
}

#define DIW_X0 0x81                            /* the picture: lores pixels from here */
#define DIW_Y0 0x2C                            /* and lines from here, 256 of them */

static void draw_line(int line)
{
    int y = line - DIW_Y0;
    uint16_t con0 = reg[0x100 / 2], con1 = reg[0x102 / 2], con2 = reg[0x104 / 2];
    int np = (con0 >> 12) & 7, hires = con0 >> 15, dual = (con0 >> 10) & 1, ham = (con0 >> 11) & 1;
    if (np > 6) np = 6;
    int ds = reg[0x92 / 2] & 0xFC, de = reg[0x94 / 2] & 0xFC;
    int diwv0 = reg[0x8E / 2] >> 8, diwv1 = (reg[0x90 / 2] >> 8) | (((reg[0x90 / 2] >> 15) ^ 1) << 8);
    int diwh0 = reg[0x8E / 2] & 0xFF, diwh1 = (reg[0x90 / 2] & 0xFF) | 0x100;
    int bpl_on = (dmacon & 0x0300) == 0x0300 && np && line >= diwv0 && line < diwv1;
    /* fetch: (DDFSTOP - DDFSTRT) / 8 + 1 words a plane in lores, twice the data in hires */
    int words = de >= ds ? (de - ds) / (hires ? 4 : 8) + 1 : 0;
    if (hires) words = (de - ds) / 8 * 2 + 2;
    if (words > 64) words = 64;
    static uint16_t data[6][64];
    uint32_t pt[6];
    for (int p = 0; p < np; p++) pt[p] = ((uint32_t)reg[(0xE0 + 4 * p) / 2] << 16 | reg[(0xE2 + 4 * p) / 2]) & 0x1FFFFE;
    if (bpl_on) {
        for (int p = 0; p < np; p++) {
            for (int w = 0; w < words; w++) data[p][w] = (uint16_t)rd16(pt[p] + 2u * (uint32_t)w);
            int16_t mod = (int16_t)reg[(p & 1 ? 0x10A : 0x108) / 2];
            uint32_t n = pt[p] + 2u * (uint32_t)words + (uint32_t)(int32_t)mod;
            reg[(0xE0 + 4 * p) / 2] = (uint16_t)(n >> 16);
            reg[(0xE2 + 4 * p) / 2] = (uint16_t)n;
        }
    }
    /* sprites for this line */
    uint16_t sa[8] = {0}, sb[8] = {0};
    int sh[8] = {0}, son[8] = {0};
    if ((dmacon & 0x0220) == 0x0220 && line >= 25)
        for (int n = 0; n < 8; n++) {
            Spr *s = &spr[n];
            if (line == s->vstop && s->vstart != s->vstop) { sprite_ctl(s, s->pt); }
            if (line >= s->vstart && line < s->vstop) {
                sa[n] = (uint16_t)rd16(s->pt); sb[n] = (uint16_t)rd16(s->pt + 2);
                s->pt += 4;
                sh[n] = s->hstart; son[n] = 1;
            }
        }
    if (y < 0 || y >= 256) {
        for (int i = 0; i < nchanges; i++) pal[changes[i].idx] = changes[i].v;
        nchanges = 0;
        return;
    }
    /* the first pixel of the fetched data: DDFSTRT $38 shows from DIW $81 (lores) */
    int first = ds * 2 + 17;
    int d1 = con1 & 15, d2 = (con1 >> 4) & 15;
    int ci = 0;
    uint32_t *out = chips_fb[y];
    for (int x = 0; x < 320; x++) {
        int hp = DIW_X0 + x;                   /* lores pixel position */
        while (ci < nchanges && changes[ci].h * 2 <= hp) { pal[changes[ci].idx] = changes[ci].v; ci++; }
        int c = 0, c1 = 0, c2 = 0;
        if (bpl_on && hp >= diwh0 && hp < diwh1) {
            for (int p = 0; p < np; p++) {
                int sx = hp - first - ((p & 1) ? d2 : d1);
                if (hires) sx *= 2;
                if (sx < 0 || sx >= words * 16) continue;
                int b = (data[p][sx >> 4] >> (15 - (sx & 15))) & 1;
                c |= b << p;
            }
            if (dual) {
                c1 = (c & 1) | ((c >> 1) & 2) | ((c >> 2) & 4);       /* planes 1 3 5 */
                c2 = ((c >> 1) & 1) | ((c >> 2) & 2) | ((c >> 3) & 4); /* planes 2 4 6 */
            }
        }
        uint32_t px;
        if (dual) {
            int pf2pri = con2 & 0x40;
            int col = pf2pri ? (c2 ? c2 + 8 : c1) : (c1 ? c1 : (c2 ? c2 + 8 : 0));
            px = rgb12(pal[col]);
        } else if (np == 6 && !ham && c >= 32) {   /* extra half-brite */
            uint16_t v = pal[c - 32];
            px = rgb12((uint16_t)((v >> 1) & 0x777));
        } else px = rgb12(pal[c & 31]);
        /* sprites in front (pairs: 0-1, 2-3, ...; attached odd sprites make 16 colours) */
        for (int n = 0; n < 8; n += 2) {
            int v0 = 0, v1 = 0;
            for (int k = 0; k < 2; k++) {
                int m = n + k;
                if (!son[m]) continue;
                int sx = hp - (sh[m] + 1);
                if (sx < 0 || sx >= 16) continue;
                int v = ((sa[m] >> (15 - sx)) & 1) | (((sb[m] >> (15 - sx)) & 1) << 1);
                if (k) v1 = v; else v0 = v;
            }
            if (son[n + 1] && spr[n + 1].attach) {
                int v = v0 | v1 << 2;
                if (v) { px = rgb12(pal[16 + v]); break; }
            } else {
                if (v0) { px = rgb12(pal[16 + (n / 2) * 4 + v0]); break; }
                if (v1) { px = rgb12(pal[16 + (n / 2) * 4 + v1]); break; }
            }
        }
        out[x] = px;
    }
    while (ci < nchanges) { pal[changes[ci].idx] = changes[ci].v; ci++; }
    nchanges = 0;
}

void chips_line(int line, void (*cpu)(int cycles))
{
    line_no = line;
    line_t0 = cycles_now();
    line_drawing = 1;
    int done = 0;                              /* CPU cycles run in this line */
    for (int guard = 0; guard < 64 && done < LINE_CYCLES; guard++) {
        int h = copper(line, done / 2);
        int until = h >= 0 ? h * 2 : LINE_CYCLES;
        if (until <= done) until = done + 2;
        if (until > LINE_CYCLES) until = LINE_CYCLES;
        cpu(until - done);
        done = until;
    }
    draw_line(line);
    line_drawing = 0;
    aacc += AUDIO_RATE / (50.0 * FRAME_LINES);
    int ns = (int)aacc;
    aacc -= ns;
    audio_samples(ns);
}

void chips_report(void)
{
    fprintf(stderr, "INTENA $%04X INTREQ $%04X DMACON $%04X COP1LC $%04X%04X BPLCON0 $%04X frames %u\n",
            intena, intreq, dmacon, reg[0x80 / 2], reg[0x82 / 2], reg[0x100 / 2], frame_count);
}
