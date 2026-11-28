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

typedef struct Text { uint32_t addr; int len; const char *de; const char *en; } Text;
#include "english.h"

#define NTEXTS ((int)(sizeof TEXTS / sizeof TEXTS[0]))
#define POOL (ROM_BASE + 0x8000u)               /* past the exception stubs */

int translate_on;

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
    if (!translate_on || !ready()) return;
    uint32_t pool = POOL;
    for (int i = 0; i < NTEXTS; i++) {
        const Text *t = &TEXTS[i];
        int n = (int)strlen(t->en);
        if (is_de(t)) apply(i, pool);
        if (n > t->len) pool += (uint32_t)n + 2;
    }
}
