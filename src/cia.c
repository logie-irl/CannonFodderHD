/* The two 8520 CIAs. CIA-A ($BFE001, odd addresses, interrupt level 2 via
 * INTREQ PORTS): mouse/joystick fire buttons and the drive's status lines on
 * PRA, the keyboard on the serial port, TOD counting frames. CIA-B ($BFD000,
 * even addresses, level 6 via EXTER): the drive's control lines on PRB, the
 * index pulse on FLG, TOD counting lines. Timers count the E clock, a tenth of
 * the CPU clock; they are brought up to date whenever a CIA is touched. */
#include "amiga.h"
#include <string.h>

typedef struct CIA {
    uint8_t pra, prb, ddra, ddrb;
    uint16_t ta, tb, la, lb;                  /* counters and latches */
    uint8_t cra, crb, icr, mask, sdr;
    uint32_t tod, alarm, latch;
    int latched, stopped;
} CIA;
static CIA c[2];                              /* 0 = A, 1 = B */
static uint64_t synced;                       /* the CPU cycle the timers are up to */
static uint32_t frac;

static void irq(int n, uint8_t bits)
{
    c[n].icr |= bits;
    if (c[n].icr & c[n].mask & 0x1F) chips_intreq_set(n ? 0x2000 : 0x0008);
}

/* count a timer down by `ticks`; returns its underflows */
static uint32_t count(uint16_t *t, uint16_t latch, uint8_t *cr, uint32_t ticks)
{
    uint32_t under = 0;
    while (ticks && (*cr & 1)) {
        if (ticks <= *t) { *t = (uint16_t)(*t - ticks); break; }
        ticks -= (uint32_t)*t + 1;
        under++;
        *t = latch;
        if (*cr & 8) *cr &= ~1;               /* one-shot: stops */
        if (under > 100000) break;
    }
    return under;
}

static void tick(int n, uint32_t ticks)
{
    CIA *x = &c[n];
    uint32_t ua = 0;
    if (x->cra & 1) { ua = count(&x->ta, x->la, &x->cra, ticks); if (ua) irq(n, 1); }
    if (x->crb & 1) {
        uint32_t t = (x->crb & 0x60) == 0x40 ? ua : ticks;   /* INMODE: count timer A's underflows */
        if (count(&x->tb, x->lb, &x->crb, t)) irq(n, 2);
    }
}

void cia_sync(void)
{
    uint64_t now = cycles_now();
    if (now <= synced) return;
    uint64_t d = now - synced;
    synced = now;
    d += frac;                                /* the E clock: one tick per 10 CPU cycles */
    uint32_t ticks = (uint32_t)(d / (10u * (uint32_t)cpu_mult));
    frac = (uint32_t)(d % (10u * (uint32_t)cpu_mult));
    if (!ticks) return;
    tick(0, ticks);
    tick(1, ticks);
}

static void tod_tick(int n)
{
    CIA *x = &c[n];
    if (x->stopped) return;
    x->tod = (x->tod + 1) & 0xFFFFFF;
    if (x->tod == x->alarm) irq(n, 4);
}
void cia_vsync(void) { tod_tick(0); }
void cia_hsync(void) { tod_tick(1); }
void cia_flag_b(void) { irq(1, 0x10); }

/* ---- the keyboard: one key at a time, the next once the game has read it */
static uint8_t keyq[64];
static int keyn, key_wait;
void cia_key(int rawkey, int down)
{
    if (keyn < 64) keyq[keyn++] = (uint8_t)(rawkey | (down ? 0 : 0x80));
}
void cia_line(void)
{
    if (key_wait > 0) { key_wait--; return; }
    if (!keyn || (c[0].icr & 8)) return;
    uint8_t k = keyq[0];
    memmove(keyq, keyq + 1, (size_t)--keyn);
    c[0].sdr = (uint8_t)~(k << 1 | k >> 7);   /* sent rotated left one bit, inverted */
    irq(0, 8);
    key_wait = 20;                            /* about the handshake's length */
}

void cia_reset(void)                          /* as Kickstart leaves them */
{
    memset(c, 0, sizeof c);
    c[0].ddra = 0x03; c[0].pra = 0xFC;
    c[1].ddra = 0xC0; c[1].pra = 0xFF;
    c[1].ddrb = 0xFF; c[1].prb = 0xFF;
    c[0].la = c[0].lb = c[1].la = c[1].lb = 0xFFFF;
    c[0].ta = c[0].tb = c[1].ta = c[1].tb = 0xFFFF;
}

uint8_t cia_b_prb(void) { return (uint8_t)((c[1].prb & c[1].ddrb) | ~c[1].ddrb); }

static uint32_t reg_read(int n, int r)
{
    CIA *x = &c[n];
    switch (r) {
    case 0: {
        uint8_t in = 0xFF;
        if (n == 0) {
            in = (uint8_t)(0xC0 | disk_cia_a_bits() | 3);
            if (chips_mouse_left()) in &= ~0x40;
        }
        return (x->pra & x->ddra) | (in & ~x->ddra);
    }
    case 1: return (x->prb & x->ddrb) | (0xFF & ~x->ddrb);
    case 2: return x->ddra;
    case 3: return x->ddrb;
    case 4: return x->ta & 0xFF;
    case 5: return x->ta >> 8;
    case 6: return x->tb & 0xFF;
    case 7: return x->tb >> 8;
    case 8: { uint32_t t = x->latched ? x->latch : x->tod; x->latched = 0; return t & 0xFF; }
    case 9: return ((x->latched ? x->latch : x->tod) >> 8) & 0xFF;
    case 10: if (!x->latched) { x->latch = x->tod; x->latched = 1; } return (x->latch >> 16) & 0xFF;
    case 12: return x->sdr;
    case 13: {
        uint8_t v = x->icr;
        if (v & x->mask & 0x1F) v |= 0x80;
        x->icr = 0;
        return v;
    }
    case 14: return x->cra;
    case 15: return x->crb;
    }
    return 0xFF;
}

static void reg_write(int n, int r, uint8_t v)
{
    CIA *x = &c[n];
    switch (r) {
    case 0: x->pra = v; break;
    case 1: {
        uint8_t old = cia_b_prb();
        x->prb = v;
        if (n == 1) disk_control(old, cia_b_prb());
        break;
    }
    case 2: x->ddra = v; break;
    case 3: x->ddrb = v; break;
    case 4: x->la = (uint16_t)((x->la & 0xFF00) | v); break;
    case 5:
        x->la = (uint16_t)((x->la & 0xFF) | v << 8);
        if (!(x->cra & 1)) x->ta = x->la;
        if (x->cra & 8) { x->ta = x->la; x->cra |= 1; }   /* one-shot: writing the high byte starts it */
        break;
    case 6: x->lb = (uint16_t)((x->lb & 0xFF00) | v); break;
    case 7:
        x->lb = (uint16_t)((x->lb & 0xFF) | v << 8);
        if (!(x->crb & 1)) x->tb = x->lb;
        if (x->crb & 8) { x->tb = x->lb; x->crb |= 1; }
        break;
    case 8: case 9: case 10: {
        int sh = (r - 8) * 8;
        if (x->crb & 0x80) x->alarm = (x->alarm & ~(0xFFu << sh)) | (uint32_t)v << sh;
        else {
            x->tod = (x->tod & ~(0xFFu << sh)) | (uint32_t)v << sh;
            x->stopped = r == 10;                 /* writing the high byte stops it until the low one */
        }
        break;
    }
    case 12: x->sdr = v; break;
    case 13:
        if (v & 0x80) x->mask |= v & 0x1F; else x->mask &= ~v;
        if (x->icr & x->mask & 0x1F) chips_intreq_set(n ? 0x2000 : 0x0008);
        break;
    case 14:
        if (v & 0x10) x->ta = x->la;              /* force load */
        x->cra = v & ~0x10;
        break;
    case 15:
        if (v & 0x10) x->tb = x->lb;
        x->crb = v & ~0x10;
        break;
    }
}

/* CIA-A answers odd addresses with A12 low, CIA-B even ones with A13 low */
uint32_t cia_read(uint32_t a)
{
    cia_sync();
    int r = (a >> 8) & 15;
    if (a & 1) return !(a & 0x1000) ? reg_read(0, r) : 0xFF;
    return !(a & 0x2000) ? reg_read(1, r) : 0xFF;
}
void cia_write(uint32_t a, uint32_t v)
{
    cia_sync();
    int r = (a >> 8) & 15;
    if (a & 1) { if (!(a & 0x1000)) reg_write(0, r, (uint8_t)v); }
    else if (!(a & 0x2000)) reg_write(1, r, (uint8_t)v);
}
