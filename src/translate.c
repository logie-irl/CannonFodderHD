/* CannonFodderHD: the German version in English.
 *
 * The game's texts are plain bytes in its program ($FF ends each one), so each
 * German text in english.h (made by tools/make_english.py) is replaced where it
 * is, once the game has loaded it, if its English fits; a longer English goes
 * into our own ROM space and the game's pointers to the German are moved to it.
 * Texts read in sequence (the intro's credits) keep their length, padded with
 * spaces on both sides as they are centred. Nothing is changed unless the
 * German text is there byte for byte. */
#include "amiga.h"
#include "translate.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct Text { uint32_t addr; int len; const char *de; const char *en; } Text;
/* a word drawn as a picture: sprite sheet `sheet`, w x h pixels, the German
 * and the English pixels' checksums, the English pixels (colour numbers, two a byte) */
typedef struct Picture { int sheet, w, h; uint32_t de, en; const char *px; } Picture;
/* a banner of the roll of honour: its first row in the rankfont picture (224 x 28), checksums, pixels a byte each */
typedef struct Banner { int row; uint32_t de, en; const char *px; } Banner;
#include "english.h"

#define NTEXTS ((int)(sizeof TEXTS / sizeof TEXTS[0]))
#define POOL (ROM_BASE + 0x8000u)               /* past the exception stubs */

int translate_on;
void translate_pictures(void);
static void translate_banners(void);

static void apply(int i, uint32_t pool)
{
    const Text *t = &TEXTS[i];
    int n = (int)strlen(t->en);
    if (n == t->len) { memcpy(ram + t->addr, t->en, (size_t)n); return; }
    if (n < t->len) { memcpy(ram + t->addr, t->en, (size_t)n); ram[t->addr + (uint32_t)n] = 0xFF; return; }
    memcpy(ram + pool, t->en, (size_t)n);                    /* too long: in our space instead */
    ram[pool + (uint32_t)n] = 0xFF;
    for (uint32_t a = 0x80000; a + 4 <= 0xC0000; a += 2)     /* the game's pointers to it */
        if (rd32(a) == t->addr) { wr16(a, pool >> 16); wr16(a + 2, pool & 0xFFFF); }
    memcpy(ram + t->addr, t->en, (size_t)t->len);            /* and what fits where it was */
}

/* The program is unpacked as it loads, a disk track at a time, and the
 * unpacker copies from what it has already written. So nothing is changed
 * until every text is there (in German or already in English) and they have
 * all stayed the same for a few frames: the unpacking is over. */
static int is_de(const Text *t) { return ram[t->addr + (uint32_t)t->len] == 0xFF && !memcmp(ram + t->addr, t->de, (size_t)t->len); }
static int is_en(const Text *t)
{
    size_t n = strlen(t->en);
    return n >= (size_t)t->len ? !memcmp(ram + t->addr, t->en, (size_t)t->len)
                               : !memcmp(ram + t->addr, t->en, n) && ram[t->addr + n] == 0xFF;
}

static int ready(void)
{
    static uint32_t last, same;
    int de = 0;
    uint32_t h = 2166136261u;
    for (int i = 0; i < NTEXTS; i++) {
        const Text *t = &TEXTS[i];
        if (is_de(t)) de++;
        else if (!is_en(t)) { same = 0; return 0; }
        for (int k = 0; k <= t->len; k++) h = (h ^ ram[t->addr + (uint32_t)k]) * 16777619u;
    }
    if (h != last) { last = h; same = 0; return 0; }
    return de && ++same >= 10;
}

void translate_frame(void)
{
    translate_pictures();
    if (!translate_on || !ready()) return;
    uint32_t pool = POOL;
    for (int i = 0; i < NTEXTS; i++) {
        const Text *t = &TEXTS[i];
        int n = (int)strlen(t->en);
        if (is_de(t)) apply(i, pool);
        if (n > t->len) pool += (uint32_t)n + 2;
    }
}

/* ---- the words drawn as pictures: VERSUCH ES NOCHEINMAL, BEENDET, SPIELENDE ----
 * They are sprites cut from the terrain's "copt" picture (4 planes, 40 bytes a
 * row) through the in-game sprite sheets; each sheet has its own mask (its
 * planes ORed, columns x 2 bytes a row). When a sheet's pixels are the German
 * word, the English is drawn there and the mask made again. */
static int pixel(uint32_t g, int x, int y)
{
    int v = 0;
    for (int p = 0; p < 4; p++) v |= (rd8(g + (uint32_t)p * COPT_PLANE + (uint32_t)(y * 40 + x / 8)) >> (7 - x % 8) & 1) << p;
    return v;
}

static uint32_t area_sum(uint32_t g, int w, int h)
{
    uint32_t v = 2166136261u;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) v = (v ^ (uint32_t)pixel(g, x, y)) * 16777619u;
    return v;
}

static int sheet(int k, uint32_t *g, uint32_t *m, int *cols, int *rows)
{
    uint32_t p = rd32(SPRITE_SHEETS + 4u * (uint32_t)k);
    if (p + 12 > CHIP_SIZE) return 0;
    *g = rd32(p); *m = rd32(p + 4); *cols = (int16_t)rd16(p + 8); *rows = (int16_t)rd16(p + 10);
    return *g >= 0x1000 && *g + 4u * COPT_PLANE < CHIP_SIZE && *m < CHIP_SIZE && *cols > 1 && *cols < 20 && *rows > 0 && *rows < 64;
}

void translate_pictures(void)
{
    static unsigned tick;
    if (!translate_on || tick++ % 5) return;                /* ten times a second, before the screen is drawn from it */
    translate_banners();
    for (int i = 0; i < (int)(sizeof PICTURES / sizeof PICTURES[0]); i++) {
        const Picture *pc = &PICTURES[i];
        uint32_t g, m;
        int cols, rows;
        if (!sheet(pc->sheet, &g, &m, &cols, &rows) || (cols - 1) * 16 != pc->w || rows != pc->h) continue;
        if (area_sum(g, pc->w, pc->h) != pc->de) continue;     /* not the German word (or done already) */
        for (int y = 0; y < pc->h; y++)
            for (int x = 0; x < pc->w; x++) {
                uint8_t b = (uint8_t)pc->px[(y * pc->w + x) / 2];
                int v = x & 1 ? b & 15 : b >> 4;
                for (int p = 0; p < 4; p++) {
                    uint32_t a = g + (uint32_t)p * COPT_PLANE + (uint32_t)(y * 40 + x / 8);
                    uint8_t bit = (uint8_t)(0x80 >> (x % 8));
                    wr8(a, v >> p & 1 ? rd8(a) | bit : rd8(a) & (uint8_t)~bit);
                }
            }
        if (m < 0x1000) continue;                               /* no mask yet: the game makes it from these planes */
        for (int y = 0; y < rows; y++)                          /* the mask: all planes ORed */
            for (int x = 0; x < cols * 2; x++) {
                uint8_t o = 0;
                for (int p = 0; p < 4; p++) o |= (uint8_t)rd8(g + (uint32_t)p * COPT_PLANE + (uint32_t)(y * 40 + x));
                wr8(m + (uint32_t)(y * cols * 2 + x), o);
            }
    }
}

/* ---- the roll of honour's banners: SIEGREICHE HELDON, IN AUSFUEHRUNG SEINER
 * DIENSTE VERSCHWUNDEN (the rankfont picture, 5 planes, drawn by the CPU) ---- */
static int rank_pixel(int x, int y)
{
    int v = 0;
    for (int p = 0; p < 5; p++) v |= (rd8(RANKFONT_PICTURE + (uint32_t)p * RANKFONT_PLANE + (uint32_t)(y * 40 + x / 8)) >> (7 - x % 8) & 1) << p;
    return v;
}

static void translate_banners(void)
{
    for (int i = 0; i < (int)(sizeof BANNERS_EN / sizeof BANNERS_EN[0]); i++) {
        const Banner *b = &BANNERS_EN[i];
        uint32_t v = 2166136261u;
        for (int y = 0; y < 28; y++)
            for (int x = 0; x < 224; x++) v = (v ^ (uint32_t)rank_pixel(x, b->row + y)) * 16777619u;
        if (v != b->de) continue;
        for (int y = 0; y < 28; y++)
            for (int x = 0; x < 224; x++) {
                int c = (uint8_t)b->px[y * 224 + x];
                for (int p = 0; p < 5; p++) {
                    uint32_t a = RANKFONT_PICTURE + (uint32_t)p * RANKFONT_PLANE + (uint32_t)((b->row + y) * 40 + x / 8);
                    uint8_t bit = (uint8_t)(0x80 >> (x % 8));
                    wr8(a, c >> p & 1 ? rd8(a) | bit : rd8(a) & (uint8_t)~bit);
                }
            }
    }
}
