/* The floppy drive DF0 and Paula's disk DMA, reading SPS IPF images.
 *
 * Each IPF track is rebuilt into its raw MFM bits when the disk is loaded. The
 * drive is driven by CIA-B PRB (/MTR /SEL0 /SIDE DIR /STEP) and reports on
 * CIA-A PRA (/RDY /TK0 /WPRO /CHNG). Disk DMA (DSKLEN written twice) waits for
 * the sync word when ADKCON WORDSYNC is set, then copies the words that follow
 * into chip memory, and DSKBLK is raised a little later. The disk turns: the
 * read starts where the head is, and CIA-B FLG sees the index once a turn. */
#include "amiga.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TRACKS 168
typedef struct Track { uint8_t *bits; uint32_t n; } Track;   /* packed MSB first */
typedef struct Disk { Track t[TRACKS]; int loaded; } Disk;
static Disk disks[3];
static int cur = -1;                          /* the disk in the drive */
static int cyl, head, motor, changed = 1, selected;
static uint32_t rot;                           /* the bit under the head */
static uint64_t rot_at;                        /* when rot was right */

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

/* ---- IPF ---- */
typedef struct Bits { uint8_t *b; uint32_t n, cap; } Bits;
static int put(Bits *t, int v)
{
    if (t->n >= 1u << 18) return -1;
    if (t->n / 8 >= t->cap) {
        uint32_t c = t->cap ? t->cap * 2 : 16384;
        uint8_t *nb = realloc(t->b, c);
        if (!nb) return -1;
        memset(nb + t->cap, 0, c - t->cap);
        t->b = nb; t->cap = c;
    }
    if (v) t->b[t->n / 8] |= (uint8_t)(0x80 >> (t->n % 8));
    t->n++;
    return 0;
}

static int ipf_track(const uint8_t *imge, const uint8_t *ext, size_t extn, Bits *t)
{
    uint32_t blocks = be32(imge + 40);
    int prev = 0;
    for (uint32_t bi = 0; bi < blocks; bi++) {
        if ((size_t)bi * 32 + 32 > extn) return -1;
        const uint8_t *bd = ext + bi * 32;
        uint32_t gapbits = be32(bd + 4), flags = be32(bd + 20), p = be32(bd + 28);
        if (gapbits > 1u << 18) return -1;
        for (;;) {
            if (p >= extn) return -1;
            unsigned hd = ext[p++], type = hd & 31, w = hd >> 5;
            if (!type) break;
            if (p + w > extn) return -1;
            uint32_t size = 0;
            for (unsigned k = 0; k < w; k++) size = size << 8 | ext[p++];
            uint32_t nbits = (flags & 4) ? size : size * 8;
            if (p + (nbits + 7) / 8 > extn) return -1;
            const uint8_t *c = ext + p;
            p += (nbits + 7) / 8;
            for (uint32_t i = 0; i < nbits; i++) {
                int b = (c[i / 8] >> (7 - i % 8)) & 1;
                if (type == 1 || type == 4) { if (put(t, b)) return -1; prev = b; }
                else if (type == 2) { if (put(t, !prev && !b) || put(t, b)) return -1; prev = b; }
            }
        }
        for (uint32_t i = 0; i + 1 < gapbits; i += 2)
            if (put(t, 1) || put(t, 0)) return -1;
        prev = 0;
    }
    return 0;
}

int disk_load(int n, const char *path, char *err, size_t errlen)
{
    if (n < 0 || n > 2) return -1;
    FILE *f = fopen(path, "rb");
    if (!f) { snprintf(err, errlen, "CANNOT OPEN %s", path); return -1; }
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *d = len > 12 && len < 16 * 1024 * 1024 ? malloc((size_t)len) : NULL;
    if (!d || fread(d, 1, (size_t)len, f) != (size_t)len || memcmp(d, "CAPS", 4)) {
        fclose(f); free(d);
        snprintf(err, errlen, "NOT AN IPF IMAGE: %s", path);
        return -1;
    }
    fclose(f);
    Disk *dk = &disks[n];
    for (int T = 0; T < TRACKS; T++) { free(dk->t[T].bits); dk->t[T].bits = NULL; dk->t[T].n = 0; }
    const uint8_t *imge[TRACKS] = {0};
    uint32_t key[TRACKS] = {0};
    size_t o = 0, nn = (size_t)len;
    int ok = 0;
    while (o + 12 <= nn) {
        uint32_t l = be32(d + o + 4);
        if (l < 12 || o + l > nn) break;
        const uint8_t *body = d + o + 12;
        if (!memcmp(d + o, "IMGE", 4) && l >= 80) {
            uint32_t c = be32(body), s = be32(body + 4);
            if (c < 84 && s < 2) { imge[c * 2 + s] = body; key[c * 2 + s] = be32(body + 52); }
        }
        if (!memcmp(d + o, "DATA", 4) && l >= 28) {
            uint32_t dl = be32(body), k = be32(body + 12);
            for (int T = 0; T < TRACKS; T++)
                if (imge[T] && key[T] == k && o + l + dl <= nn) {
                    Bits b = {0};
                    if (ipf_track(imge[T], d + o + l, dl, &b) == 0 && b.n > 1000) {
                        dk->t[T].bits = b.b; dk->t[T].n = b.n; ok++;
                    } else free(b.b);
                }
            o += dl;
        }
        o += l;
    }
    free(d);
    if (!ok) { snprintf(err, errlen, "NO TRACKS IN %s", path); return -1; }
    dk->loaded = 1;
    return 0;
}

int disk_current(void) { return cur; }
void disk_insert(int n)
{
    cur = n >= 0 && n < 3 && disks[n].loaded ? n : -1;
    changed = 1;                               /* /CHNG low until the head steps with a disk in */
}

static const Track *track(void)
{
    if (cur < 0) return NULL;
    const Track *t = &disks[cur].t[cyl * 2 + head];
    return t->bits ? t : NULL;
}

static int bit(const Track *t, uint32_t i) { i %= t->n; return t->bits[i / 8] >> (7 - i % 8) & 1; }
static uint16_t word_at(const Track *t, uint32_t i)
{
    uint16_t v = 0;
    for (int k = 0; k < 16; k++) v = (uint16_t)(v << 1 | bit(t, i + (uint32_t)k));
    return v;
}

/* the head's position: 2 microseconds a bit, 300 turns a minute */
static uint32_t head_pos(const Track *t)
{
    uint64_t now = cycles_now();
    uint64_t bits = (now - rot_at) * 10 / (142u * (uint32_t)cpu_mult);   /* 14.2 cycles a bit */
    rot = (uint32_t)((rot + bits) % (t ? t->n : 100000));
    rot_at = now;
    return rot;
}

uint8_t disk_cia_a_bits(void)                 /* PRA bits 2 /CHNG, 3 /WPRO, 4 /TK0, 5 /RDY */
{
    uint8_t v = 0x3C;
    if (!selected) return v;
    if (changed || cur < 0) v &= ~0x04;
    v &= ~0x08;                                /* write protected (until saving is done) */
    if (cyl == 0) v &= ~0x10;
    if (motor && cur >= 0) v &= ~0x20;
    return v;
}

static int dlog = -1;
#define DLOG(...) do { if (dlog < 0) dlog = getenv("CF_DISKLOG") != NULL; if (dlog) fprintf(stderr, __VA_ARGS__); } while (0)

void disk_control(uint8_t old, uint8_t prb)
{
    int sel = !(prb & 0x08);                   /* /SEL0 */
    if (sel && (old & 0x08)) motor = !(prb & 0x80);   /* the motor is latched as the drive is selected */
    selected = sel;
    head = !(prb & 0x04);                      /* /SIDE low = upper head (1) */
    if (sel && (old & 0x01) && !(prb & 0x01)) { /* /STEP falling */
        if (prb & 0x02) { if (cyl > 0) cyl--; }   /* DIR high: outwards */
        else if (cyl < 83) cyl++;
        if (cur >= 0) changed = 0;
        DLOG("disk: step to cylinder %d\n", cyl);
    }
    if ((old ^ prb) & 0x84) DLOG("disk: prb %02X motor %d head %d sel %d\n", prb, motor, head, sel);
}

/* ---- DMA ---- */
static int dma_wait = -1;                       /* lines until DSKBLK */
static uint16_t last_len;

void disk_dsklen(uint16_t v)
{
    uint16_t prev = last_len;
    last_len = v;
    if (!(v & 0x8000) || !(prev & 0x8000)) { if (!(v & 0x8000)) dma_wait = -1; return; }
    if ((chips_dmacon() & 0x0210) != 0x0210) { DLOG("disk: DSKLEN with DMA off (DMACON %04X)\n", chips_dmacon()); return; }
    uint32_t words = v & 0x3FFF;
    DLOG("disk: DMA %u words cyl %d head %d to $%06X adkcon %04X\n", words, cyl, head, (uint32_t)chips_reg(0x20) << 16 | chips_reg(0x22), chips_adkcon());
    if (v & 0x4000) {                           /* a write: not yet (the game's saves come later) */
        dma_wait = 10;
        return;
    }
    const Track *t = track();
    if (!t) return;                            /* no disk: never finishes */
    uint32_t p = head_pos(t), dst = (uint32_t)chips_reg(0x20) << 16 | chips_reg(0x22);
    if (chips_adkcon() & 0x0400) {             /* WORDSYNC: wait for DSKSYNC */
        uint16_t sync = chips_reg(0x7E);
        uint32_t i;
        for (i = 0; i < t->n; i++) if (word_at(t, p + i) == sync) break;
        if (i == t->n) return;
        p += i + 16;
        chips_intreq_set(0x1000);              /* DSKSYNC */
    }
    for (uint32_t k = 0; k < words; k++, p += 16, dst += 2)
        if (is_chip(dst)) wr16(dst, word_at(t, p));
    dma_wait = 8;                              /* DSKBLK in a few lines (the loader clears it first) */
}

void disk_line(void)
{
    if (dma_wait > 0 && --dma_wait == 0) { chips_intreq_set(0x0002); dma_wait = -1; }
    static int lines;
    if (motor && cur >= 0 && ++lines >= 313 * 10) { lines = 0; cia_flag_b(); }   /* the index, once a turn */
}

uint16_t disk_dskbytr(void) { return 0; }

/* the boot block: AmigaDOS sectors 0 and 1 of cylinder 0, lower head */
int disk_bootblock(uint8_t out[1024])
{
    if (!disks[0].loaded || !disks[0].t[0].bits) return -1;
    const Track *t = &disks[0].t[0];
    int got = 0;
    for (uint32_t i = 0; i < t->n && got != 3; i++) {
        if (word_at(t, i) != 0x4489 || word_at(t, i + 16) != 0x4489) continue;
        uint32_t j = i + 32;
#define L(k) ((uint32_t)word_at(t, (k)) << 16 | word_at(t, (k) + 16))
        uint32_t info = (L(j) & 0x55555555) << 1 | (L(j + 32) & 0x55555555);
        unsigned sec = (info >> 8) & 255;
        if ((info >> 24) != 0xFF || sec > 1) continue;
        uint32_t data = j + 64 + 256 + 64 + 64;
        for (int k = 0; k < 128; k++) {
            uint32_t v = (L(data + 32u * (uint32_t)k) & 0x55555555) << 1 | (L(data + 32u * (uint32_t)(128 + k)) & 0x55555555);
            uint8_t *o = out + sec * 512 + 4 * k;
            o[0] = (uint8_t)(v >> 24); o[1] = (uint8_t)(v >> 16); o[2] = (uint8_t)(v >> 8); o[3] = (uint8_t)v;
        }
#undef L
        got |= 1 << sec;
    }
    return got == 3 ? 0 : -1;
}
