/* CannonFodderHD trainer: invincible troops, endless recruits, a bigger squad.
 *
 * It works on the game's own data, found from one routine of the game: the one
 * that counts the soldiers a phase needs (OpenFodder calls it
 * Phase_Soldiers_Count). In the German version it is at $9E37E:
 *
 *   clr.w   needed            ; 4279 0008 0D48
 *   lea     sprites,a0        ; 41F9 000F DB2C   45 sprites of 118 bytes
 *   move.w  #$1D,d6           ; 3C3C 001D        the first 30 are counted
 *   ...     +$28: lea squad,a0      41F9 0008 0664   8 troops of 12 bytes
 *   ...     +$5A: cmp.w recruits,d5 BA79 0008 0638   recruits left (word)
 *
 * A sprite: +0 x (-32768 = free), +4 y, +24 type (0 = one of your troops),
 * +70 its troop record, +117 power-up flags (bit 1: invincible, as the game's
 * own invincibility power-up). A troop record: +4 its sprite's offset in the
 * sprite table (-1 none). */
#include "amiga.h"
#include "trainer.h"
#include <stdio.h>

int tr_invincible, tr_recruits, tr_squad;

static uint32_t routine, sprites, squad, recruits;

static int routine_at(uint32_t r)
{
    return r + 0x60 < CHIP_SIZE && rd16(r) == 0x4279 && rd16(r + 6) == 0x41F9 && rd32(r + 12) == 0x3C3C001D &&
           rd16(r + 0x28) == 0x41F9 && rd16(r + 0x5A) == 0xBA79;
}

static int find(void)
{
    if (routine && routine_at(routine)) return 1;
    routine = 0;
    static unsigned tries;
    if (tries++ % 50) return 0;                    /* look again once a second */
    for (uint32_t r = 0x10000; r + 0x60 < CHIP_SIZE; r += 2)
        if (rd16(r) == 0x4279 && routine_at(r)) {
            routine = r;
            sprites = rd32(r + 8);
            squad = rd32(r + 0x2A);
            recruits = rd32(r + 0x5C);
            if (sprites + 45 * 118 > CHIP_SIZE || squad + 96 > CHIP_SIZE || recruits + 2 > CHIP_SIZE) { routine = 0; return 0; }
            return 1;
        }
    return 0;
}

/* the sprite of troop i, or 0 */
static uint32_t troop_sprite(int i)
{
    uint32_t t = squad + 12u * (uint32_t)i;
    uint16_t off = rd16(t + 4);
    if (off == 0xFFFF || off % 118 || off >= 45 * 118) return 0;
    uint32_t s = sprites + off;
    if (rd32(s + 70) != t || rd16(s + 24) != 0 || rd16(s) == 0x8000) return 0;
    return s;
}

/* the counting routine is about to run: add troops to the map up to the squad size */
void trainer_pc(uint32_t pc)
{
    if (pc != routine || !tr_squad || !routine_at(pc)) return;
    static const int size[4] = {0, 4, 6, 8};
    int want = size[tr_squad & 3], have = 0;
    uint32_t first = 0;
    for (int i = 0; i < 30; i++) {
        uint32_t s = sprites + 118u * (uint32_t)i;
        if (rd16(s) != 0x8000 && rd16(s + 24) == 0) { have++; if (!first) first = s; }
    }
    if (!first) return;
    for (int i = 0; i < 30 && have < want; i++) {
        uint32_t s = sprites + 118u * (uint32_t)i;
        if (rd16(s) != 0x8000) continue;
        for (int k = 0; k < 118; k++) wr8(s + (uint32_t)k, rd8(first + (uint32_t)k));
        wr16(s, (uint16_t)(rd16(first) + 6 * (have % 4)));          /* beside the others */
        wr16(s + 4, (uint16_t)(rd16(first + 4) + 6 * (have / 4) + 3));
        have++;
    }
}

void trainer_frame(void)
{
    if (!find()) return;
    if (tr_recruits && rd16(recruits) < 30) wr16(recruits, 30);
    if (tr_invincible)
        for (int i = 0; i < 8; i++) {
            uint32_t s = troop_sprite(i);
            if (s) wr8(s + 117, (uint8_t)(rd8(s + 117) | 2));
        }
}

void trainer_mortal(void)
{
    if (!find()) return;
    for (int i = 0; i < 8; i++) {
        uint32_t s = troop_sprite(i);
        if (s) wr8(s + 117, (uint8_t)(rd8(s + 117) & ~2));
    }
}

int trainer_add_recruits(int n)
{
    if (!find()) return -1;
    int v = rd16(recruits) + n;
    if (v > 999) v = 999;
    wr16(recruits, (uint16_t)v);
    return v;
}
