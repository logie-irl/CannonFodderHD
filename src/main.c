/* CannonFodderHD: Cannon Fodder's own 68000 program from your disks, on an
 * emulated Amiga 500 (1 MB chip memory, 512 KB slow memory, no Kickstart).
 *
 *   cannonfodder                                          the launcher, then the game
 *   cannonfodder DISK1.ipf DISK2.ipf DISK3.ipf            straight into the game
 *   cannonfodder DISK1.ipf ... --headless FRAMES          no window (tests)
 *
 * Tests (headless): CF_SHOTS=f1,f2,... saves frame_N.ppm; CF_CLICK=frame:dx:dy,...
 * clicks the left button after moving; CF_KEYS=frame:hex[d|u|p],...; CF_TRACE=1
 * logs each new PC page; CF_STOP_AT=hex stops when the PC gets there. */
#include "amiga.h"
#include "m68k.h"
#include "launcher.h"
#include "trainer.h"
#include "translate.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int cpu_mult = 1;
static uint64_t cycles_base;
static int in_cpu, stopped;
static uint32_t frame;

uint64_t cycles_now(void) { return cycles_base + (in_cpu ? (uint64_t)m68k_cycles_run() : 0); }

static void run_cpu(int cycles)
{
    if (stopped) { cycles_base += (uint64_t)cycles * (uint64_t)cpu_mult; return; }
    in_cpu = 1;
    int done = m68k_execute((unsigned)(cycles * cpu_mult));
    in_cpu = 0;
    cycles_base += (uint64_t)done;
}

/* tests: the last instructions run (CF_RING=1), printed when an exception has no handler */
#define RING 4000
static struct { uint32_t pc, op, d0, d1, a0, sp; uint16_t sr; } ring[RING];
static unsigned ring_n;
static int ring_on = -1;
static void ring_dump(void)
{
    for (unsigned i = ring_n > RING ? ring_n - RING : 0; i < ring_n; i++) {
        unsigned k = i % RING;
        fprintf(stderr, "r %06X %08X sr %04X d0 %08X d1 %08X a0 %08X sp %08X\n", ring[k].pc, ring[k].op, ring[k].sr, ring[k].d0, ring[k].d1, ring[k].a0, ring[k].sp);
    }
}

/* exceptions we have no handler for: vector n points at ROM_BASE + 2n, an ILLEGAL */
static int illg(int opcode)
{
    uint32_t pc = m68k_get_reg(NULL, M68K_REG_PPC);
    if (pc >= ROM_BASE && pc < ROM_BASE + 512) {
        uint32_t n = (pc - ROM_BASE) / 2, sp = m68k_get_reg(NULL, M68K_REG_A7);
        uint32_t at = n == 2 || n == 3 ? rd32(sp + 10) : rd32(sp + 2);
        if (ring_on > 0) ring_dump();
        fprintf(stderr, "exception %u (no handler) from $%06X, frame %u\n", n, at, frame);
        stopped = 1;
        m68k_end_timeslice();
        return 1;
    }
    (void)opcode;
    return 0;
}

/* the game's disk routine (section "SOS"): d0 = what, a0 = a file name. When it
 * looks for "disk1", "disk2" or "disk3" (to see which disk is in the drive),
 * the drive gets that disk, as if you had swapped it. */
#define SOS_ENTRY 0x08B41A
static void sos_call(void)
{
    static const uint8_t sig[6] = {0x42, 0x79, 0x00, 0x08, 0xC6, 0x3A};   /* clr.w $8c63a */
    if (memcmp(ram + SOS_ENTRY, sig, 6)) return;
    uint32_t a0 = m68k_get_reg(NULL, M68K_REG_A0);
    if (a0 >= CHIP_SIZE - 8) return;
    const char *n = (const char *)ram + a0;
    if (!strncmp(n, "disk", 4) && n[4] >= '1' && n[4] <= '3' && n[5] == 0) {
        uint32_t w = rd16(0x8289C);                /* the disk the game is asking for */
        int want = w >= 1 && w <= 3 ? (int)w - 1 : n[4] - '1';
        if (disk_current() != want) { fprintf(stderr, "disk %d in the drive\n", want + 1); disk_insert(want); }
    }
}

extern void (*m68k_vector_hook)(unsigned vector);
static void vec_hook(unsigned v)
{
    static unsigned n;
    if (v != 9 && n++ < 400) fprintf(stderr, "vector %u from $%06X sp %08X frame %u\n", v, m68k_get_reg(NULL, M68K_REG_PPC), m68k_get_reg(NULL, M68K_REG_SP), frame);
}

/* Rob Northen Copylock. Cannon Fodder's copylocks are decoys: each one hands
 * back a fixed key whatever disk is in the drive (the WHDLoad install notes say
 * so too), and the game only checks that key. The protection itself leans on
 * trace-mode decryption and the bit timing of a key track, so rather than run
 * it we return at once with the key the game is going to check for.
 * The game enters with JMP $xxxxxx and the copylock comes back to the next
 * instruction, a CMP.L #key,D0. */
static int copylock(unsigned pc, uint32_t from)
{
    if (pc + 12 > CHIP_SIZE || rd32(pc) != 0x48E7FFFF || rd32(pc + 4) != 0x487A0018 || rd32(pc + 8) != 0x21DF0010) return 0;
    from &= 0xFFFFFF;
    if (rd16(from) != 0x4EF9 || rd32(from + 2) != pc) return 0;
    uint32_t back = from + 6;
    if (rd16(back) != 0xB0BC && rd16(back) != 0x0C80) return 0;             /* not the pattern we know: let it run */
    uint32_t key = rd32(back + 2);
    if (getenv("CF_DISKLOG")) fprintf(stderr, "copylock at $%06X: key $%08X, back to $%06X\n", pc, key, back);
    m68k_set_reg(M68K_REG_D0, key);
    m68k_set_reg(M68K_REG_PC, back);
    return 1;
}

static void trace(unsigned pc)
{
    if (pc == SOS_ENTRY) sos_call();
    static uint32_t prev_pc;
    uint32_t from = prev_pc;
    prev_pc = pc;
    if (copylock(pc, from)) { prev_pc = 0; return; }
    trainer_pc(pc);
    if (ring_on < 0) ring_on = getenv("CF_RING") != NULL;
    if (ring_on > 0 && pc >= 0x1000000) ring_on = 2;
    if (ring_on == 1) {
        unsigned k = ring_n++ % RING;
        ring[k].pc = pc; ring[k].op = rd32(pc & 0xFFFFFF);
        ring[k].d0 = m68k_get_reg(NULL, M68K_REG_D0); ring[k].d1 = m68k_get_reg(NULL, M68K_REG_D1);
        ring[k].a0 = m68k_get_reg(NULL, M68K_REG_A0); ring[k].sp = m68k_get_reg(NULL, M68K_REG_SP);
        ring[k].sr = (uint16_t)m68k_get_reg(NULL, M68K_REG_SR);
    }
    static uint8_t seen[0x10000];
    static int on = -1;
    static uint32_t stop_at;
    if (on < 0) {
        on = getenv("CF_TRACE") != NULL;
        stop_at = getenv("CF_STOP_AT") ? (uint32_t)strtoul(getenv("CF_STOP_AT"), NULL, 16) : 0;
    }
    static uint32_t watch = 1;
    if (watch == 1) watch = getenv("CF_WATCH") ? (uint32_t)strtoul(getenv("CF_WATCH"), NULL, 16) : 0;
    if (watch && pc == watch) {
        static int wn;
        if (wn++ < 200) fprintf(stderr, "watch $%06X f%u d0 %08X d1 %08X d2 %08X d3 %08X a0 %08X a3 %08X sync %04X\n", pc, frame,
            m68k_get_reg(NULL, M68K_REG_D0), m68k_get_reg(NULL, M68K_REG_D1), m68k_get_reg(NULL, M68K_REG_D2), m68k_get_reg(NULL, M68K_REG_D3),
            m68k_get_reg(NULL, M68K_REG_A0), m68k_get_reg(NULL, M68K_REG_A3), chips_reg(0x7E)); if (wn < 200) fprintf(stderr, "  sp %08X ret %08X cyc %llu\n", m68k_get_reg(NULL, M68K_REG_SP), rd32(m68k_get_reg(NULL, M68K_REG_SP)), (unsigned long long)cycles_now());
    }
    if (stop_at && pc == stop_at) { if (ring_on > 0) ring_dump(); fprintf(stderr, "stop at $%06X, frame %u\n", pc, frame); stopped = 1; m68k_end_timeslice(); }
    if (!on) return;
    uint32_t k = (pc >> 8) & 0xFFFF;
    if (!seen[k]) { seen[k] = 1; fprintf(stderr, "pc $%06X (frame %u)\n", pc, frame); }
}

static int boot(char *err, size_t n)
{
    uint8_t bb[1024];
    if (disk_bootblock(bb)) { snprintf(err, n, "DISK 1 HAS NO BOOT BLOCK"); return -1; }
    if (memcmp(bb, "DOS", 3)) { snprintf(err, n, "DISK 1'S BOOT BLOCK IS NOT A BOOT BLOCK"); return -1; }
    memcpy(ram + 0x20000, bb, 1024);                 /* where Kickstart would have read it */
    for (uint32_t v = 2; v < 64; v++) wr32(4 * v, ROM_BASE + 2 * v);
    for (uint32_t v = 0; v < 256; v++) wr16(ROM_BASE + 2 * v, 0x4AFC);
    for (uint32_t v = 24; v < 32; v++) wr16(ROM_BASE + 2 * v, 0x4E73);   /* interrupts: RTE until the game sets its own */
    m68k_init();
    m68k_set_cpu_type(M68K_CPU_TYPE_68000);
    m68k_set_illg_instr_callback(illg);
    m68k_set_instr_hook_callback(trace);
    if (getenv("CF_VECLOG")) m68k_vector_hook = vec_hook;
    wr32(0, 0x7FFF0);                                /* reset: stack and PC */
    wr32(4, 0x20000 + 12);
    m68k_pulse_reset();
    wr32(4, 0);                                      /* ExecBase: none */
    m68k_set_reg(M68K_REG_SR, 0x2700);
    m68k_set_reg(M68K_REG_A6, 0);
    m68k_set_reg(M68K_REG_A1, 0);
    cia_reset();
    disk_insert(0);
    return 0;
}

static void one_frame(void)
{
    frame++;
    trainer_frame();
    translate_frame();
    chips_frame_start();
    cia_vsync();
    for (int l = 0; l < FRAME_LINES; l++) {
        chips_line(l, run_cpu);
        cia_sync();
        cia_hsync();
        cia_line();
        disk_line();
    }
}

static void save_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n320 256\n255\n");
    for (int y = 0; y < 256; y++)
        for (int x = 0; x < 320; x++) {
            uint32_t c = chips_fb[y][x];
            uint8_t px[3] = {(uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c};
            fwrite(px, 1, 3, f);
        }
    fclose(f);
}

/* tests: scripted input */
static void scripted(void)
{
    const char *s = getenv("CF_SHOTS");
    for (const char *p = s; p && *p;) {
        if ((uint32_t)atoi(p) == frame) { char fn[64]; snprintf(fn, sizeof fn, "frame_%u.ppm", frame); save_ppm(fn); }
        p = strchr(p, ','); if (p) p++;
    }
    const char *c = getenv("CF_CLICK");               /* frame:dx:dy */
    for (const char *p = c; p && *p;) {
        int fr, dx, dy;
        if (sscanf(p, "%d:%d:%d", &fr, &dx, &dy) == 3) {
            if (frame >= (uint32_t)fr && frame < (uint32_t)fr + 10) {   /* the move spread over 10 frames */
                int k = (int)(frame - (uint32_t)fr);
                chips_mouse(dx * (k + 1) / 10 - dx * k / 10, dy * (k + 1) / 10 - dy * k / 10, 0, 0);
            }
            if ((uint32_t)fr + 10 == frame) chips_mouse(0, 0, 1, 0);
            if ((uint32_t)fr + 14 == frame) chips_mouse(0, 0, 0, 0);
        }
        p = strchr(p, ','); if (p) p++;
    }
    const char *pk = getenv("CF_POKE");               /* frame:addr:len:byte (hex), ... */
    for (const char *p = pk; p && *p;) {
        unsigned fr, a, n, v;
        if (sscanf(p, "%u:%x:%x:%x", &fr, &a, &n, &v) == 4 && fr == frame)
            for (unsigned i = 0; i < n; i++) wr8(a + i, v);
        p = strchr(p, ','); if (p) p++;
    }
    const char *k = getenv("CF_KEYS");                /* frame:hex[d|u|p] */
    for (const char *p = k; p && *p;) {
        int fr; unsigned code; char what = 'p';
        if (sscanf(p, "%d:%2x%c", &fr, &code, &what) >= 2) {
            if ((uint32_t)fr == frame && what != 'u') cia_key((int)code, 1);
            if (((uint32_t)fr == frame && what == 'u') || ((uint32_t)fr + 3 == frame && what == 'p')) cia_key((int)code, 0);
        }
        p = strchr(p, ','); if (p) p++;
    }
}

static int rawkey(SDL_Scancode sc)
{
    static const struct { SDL_Scancode sc; uint8_t k; } map[] = {
        {SDL_SCANCODE_GRAVE, 0x00}, {SDL_SCANCODE_1, 0x01}, {SDL_SCANCODE_2, 0x02}, {SDL_SCANCODE_3, 0x03},
        {SDL_SCANCODE_4, 0x04}, {SDL_SCANCODE_5, 0x05}, {SDL_SCANCODE_6, 0x06}, {SDL_SCANCODE_7, 0x07},
        {SDL_SCANCODE_8, 0x08}, {SDL_SCANCODE_9, 0x09}, {SDL_SCANCODE_0, 0x0A}, {SDL_SCANCODE_MINUS, 0x0B},
        {SDL_SCANCODE_EQUALS, 0x0C}, {SDL_SCANCODE_BACKSLASH, 0x0D},
        {SDL_SCANCODE_Q, 0x10}, {SDL_SCANCODE_W, 0x11}, {SDL_SCANCODE_E, 0x12}, {SDL_SCANCODE_R, 0x13},
        {SDL_SCANCODE_T, 0x14}, {SDL_SCANCODE_Y, 0x15}, {SDL_SCANCODE_U, 0x16}, {SDL_SCANCODE_I, 0x17},
        {SDL_SCANCODE_O, 0x18}, {SDL_SCANCODE_P, 0x19}, {SDL_SCANCODE_LEFTBRACKET, 0x1A}, {SDL_SCANCODE_RIGHTBRACKET, 0x1B},
        {SDL_SCANCODE_A, 0x20}, {SDL_SCANCODE_S, 0x21}, {SDL_SCANCODE_D, 0x22}, {SDL_SCANCODE_F, 0x23},
        {SDL_SCANCODE_G, 0x24}, {SDL_SCANCODE_H, 0x25}, {SDL_SCANCODE_J, 0x26}, {SDL_SCANCODE_K, 0x27},
        {SDL_SCANCODE_L, 0x28}, {SDL_SCANCODE_SEMICOLON, 0x29}, {SDL_SCANCODE_APOSTROPHE, 0x2A},
        {SDL_SCANCODE_Z, 0x31}, {SDL_SCANCODE_X, 0x32}, {SDL_SCANCODE_C, 0x33}, {SDL_SCANCODE_V, 0x34},
        {SDL_SCANCODE_B, 0x35}, {SDL_SCANCODE_N, 0x36}, {SDL_SCANCODE_M, 0x37}, {SDL_SCANCODE_COMMA, 0x38},
        {SDL_SCANCODE_PERIOD, 0x39}, {SDL_SCANCODE_SLASH, 0x3A},
        {SDL_SCANCODE_SPACE, 0x40}, {SDL_SCANCODE_BACKSPACE, 0x41}, {SDL_SCANCODE_TAB, 0x42},
        {SDL_SCANCODE_KP_ENTER, 0x43}, {SDL_SCANCODE_RETURN, 0x44}, {SDL_SCANCODE_ESCAPE, 0x45},
        {SDL_SCANCODE_DELETE, 0x46}, {SDL_SCANCODE_UP, 0x4C}, {SDL_SCANCODE_DOWN, 0x4D},
        {SDL_SCANCODE_RIGHT, 0x4E}, {SDL_SCANCODE_LEFT, 0x4F},
        {SDL_SCANCODE_F1, 0x50}, {SDL_SCANCODE_F2, 0x51}, {SDL_SCANCODE_F3, 0x52}, {SDL_SCANCODE_F4, 0x53},
        {SDL_SCANCODE_F5, 0x54}, {SDL_SCANCODE_F6, 0x55}, {SDL_SCANCODE_F7, 0x56}, {SDL_SCANCODE_F8, 0x57},
        {SDL_SCANCODE_F9, 0x58}, {SDL_SCANCODE_F10, 0x59},
        {SDL_SCANCODE_KP_0, 0x0F}, {SDL_SCANCODE_KP_1, 0x1D}, {SDL_SCANCODE_KP_2, 0x1E}, {SDL_SCANCODE_KP_3, 0x1F},
        {SDL_SCANCODE_KP_4, 0x2D}, {SDL_SCANCODE_KP_5, 0x2E}, {SDL_SCANCODE_KP_6, 0x2F}, {SDL_SCANCODE_KP_7, 0x3D},
        {SDL_SCANCODE_KP_8, 0x3E}, {SDL_SCANCODE_KP_9, 0x3F}, {SDL_SCANCODE_KP_PERIOD, 0x3C},
        {SDL_SCANCODE_KP_MINUS, 0x4A}, {SDL_SCANCODE_KP_DIVIDE, 0x5C}, {SDL_SCANCODE_KP_MULTIPLY, 0x5D},
        {SDL_SCANCODE_KP_PLUS, 0x5E}, {SDL_SCANCODE_HOME, 0x5F},                 /* Home: Help */
        {SDL_SCANCODE_LSHIFT, 0x60}, {SDL_SCANCODE_RSHIFT, 0x61}, {SDL_SCANCODE_CAPSLOCK, 0x62},
        {SDL_SCANCODE_LCTRL, 0x63}, {SDL_SCANCODE_RCTRL, 0x63}, {SDL_SCANCODE_LALT, 0x64}, {SDL_SCANCODE_RALT, 0x65},
        {SDL_SCANCODE_LGUI, 0x66}, {SDL_SCANCODE_RGUI, 0x67},
    };
    for (size_t i = 0; i < sizeof map / sizeof map[0]; i++)
        if (map[i].sc == sc) return map[i].k;
    return -1;
}


/* ---- the game in a window, one emulated PAL frame per 20 ms ---- */
static Settings set;
static const char *toast;
static Uint64 toast_until;
static SDL_Texture *tex, *mid, *ftex, *crt_mask;
static uint32_t fb2[512][640], fb4[1024][1280];   /* FILTER EDGES: the picture at 2x and 4x */
static int mid_h;
#define PH 256                                  /* the PAL picture's lines */

static void say(const char *t) { toast = t; toast_until = SDL_GetTicks() + 1800; }

/* Scale2x (EPX): each pixel becomes four, a corner taking a neighbour's colour
 * where two neighbours agree, which rounds off the stair steps of edges */
static void scale2x(const uint32_t *src, int w, int h, int sp, uint32_t *dst, int dp)
{
    for (int y = 0; y < h; y++) {
        const uint32_t *r = src + y * sp, *up = y ? r - sp : r, *dn = y + 1 < h ? r + sp : r;
        uint32_t *o0 = dst + 2 * y * dp, *o1 = o0 + dp;
        for (int x = 0; x < w; x++) {
            uint32_t P = r[x], A = up[x], D = dn[x], C = x ? r[x - 1] : P, B = x + 1 < w ? r[x + 1] : P;
            o0[2 * x] = C == A && C != D && A != B ? A : P;
            o0[2 * x + 1] = A == B && A != C && B != D ? B : P;
            o1[2 * x] = D == C && D != B && C != A ? C : P;
            o1[2 * x + 1] = B == D && B != A && D != C ? D : P;
        }
    }
}

/* PIXEL: whole-number scaling of 320 x 256. SMOOTH and 4:3 (and the filters):
 * the picture is first drawn 5x into `mid`, sharp, and that is scaled smoothly. */
static void apply_display(SDL_Window *win, SDL_Renderer *ren, int resize)
{
    int h = set.display == 2 ? 240 : PH;
    if (resize && !(SDL_GetWindowFlags(win) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED))) {
        int w, wh;
        SDL_GetWindowSize(win, &w, &wh);
        SDL_SetWindowSize(win, w, w * h / 320);
    }
    if (set.display == 0 && !set.filter) {
        SDL_SetRenderLogicalPresentation(ren, 320, PH, SDL_LOGICAL_PRESENTATION_INTEGER_SCALE);
        return;
    }
    int mh = set.display == 2 ? 1200 : 5 * PH;
    if (!mid || mid_h != mh) {
        if (mid) SDL_DestroyTexture(mid);
        mid = SDL_CreateTexture(ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_TARGET, 1600, mh);
        mid_h = mh;
        if (mid) SDL_SetTextureScaleMode(mid, SDL_SCALEMODE_LINEAR);
    }
    if (!mid) { set.display = 0; set.filter = 0; apply_display(win, ren, 0); return; }
    SDL_SetRenderLogicalPresentation(ren, 1600, mh, SDL_LOGICAL_PRESENTATION_LETTERBOX);
}

static void scanlines_a(SDL_Renderer *ren, float w, float rowh, int alpha)
{
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, (Uint8)alpha);
    float band = rowh / 2;
    for (int y = 0; y < PH; y++) {
        SDL_FRect r = {0, (float)y * rowh + (rowh - band), w, band};
        SDL_RenderFillRect(ren, &r);
    }
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
}

static void draw_toast(SDL_Renderer *ren)
{
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_FRect bg = {2, 2, 8.0f * (float)SDL_strlen(toast) + 4, 12};
    SDL_RenderFillRect(ren, &bg);
    SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
    SDL_RenderDebugText(ren, 4, 4, toast);
}

static void present(SDL_Renderer *ren)
{
    void *px;
    int pitch;
    if (SDL_LockTexture(tex, NULL, &px, &pitch)) {
        for (int y = 0; y < PH; y++) memcpy((char *)px + y * pitch, chips_fb[y], 320 * 4);
        SDL_UnlockTexture(tex);
    }
    int show = toast && SDL_GetTicks() < toast_until;
    if ((set.display >= 1 || set.filter) && mid) {
        SDL_SetRenderTarget(ren, mid);
        if (set.filter == 1) {                            /* EDGES: Scale2x twice, then smooth scaling */
            if (!ftex) {
                ftex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, 1280, 4 * PH);
                if (ftex) SDL_SetTextureScaleMode(ftex, SDL_SCALEMODE_LINEAR);
            }
            scale2x(&chips_fb[0][0], 320, PH, 320, &fb2[0][0], 640);
            scale2x(&fb2[0][0], 640, 2 * PH, 640, &fb4[0][0], 1280);
            if (ftex) SDL_UpdateTexture(ftex, NULL, fb4, 1280 * 4);
            SDL_RenderTexture(ren, ftex ? ftex : tex, NULL, NULL);
        } else if (set.filter == 2) {                     /* CRT: soft picture, scanlines, an aperture grille */
            SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_LINEAR);
            SDL_RenderTexture(ren, tex, NULL, NULL);
            if (!crt_mask) {
                static const uint32_t m[3] = {0xFFFFDCDC, 0xFFDCFFDC, 0xFFDCDCFF};
                crt_mask = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 3, 1);
                if (crt_mask) {
                    SDL_UpdateTexture(crt_mask, NULL, m, 12);
                    SDL_SetTextureScaleMode(crt_mask, SDL_SCALEMODE_NEAREST);
                    SDL_SetTextureBlendMode(crt_mask, SDL_BLENDMODE_MOD);
                }
            }
            scanlines_a(ren, 1600, (float)mid_h / PH, 70);
            if (crt_mask) SDL_RenderTextureTiled(ren, crt_mask, NULL, 3.0f, NULL);
            SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_ADD);   /* a little glow */
            SDL_SetTextureAlphaMod(tex, 40);
            SDL_RenderTexture(ren, tex, NULL, NULL);
            SDL_SetTextureAlphaMod(tex, 255);
            SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_NONE);
            SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);
        } else SDL_RenderTexture(ren, tex, NULL, NULL);
        if (set.scanlines && set.filter != 2) scanlines_a(ren, 1600, (float)mid_h / PH, 110);
        if (show) { SDL_SetRenderScale(ren, 1600.0f / 320, (float)mid_h / PH); draw_toast(ren); SDL_SetRenderScale(ren, 1, 1); }
        SDL_SetRenderTarget(ren, NULL);
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        SDL_RenderTexture(ren, mid, NULL, NULL);
    } else {
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        SDL_RenderTexture(ren, tex, NULL, NULL);
        if (set.scanlines) scanlines_a(ren, 320, 1, 110);
        if (show) draw_toast(ren);
    }
    SDL_RenderPresent(ren);
}

/* the stereo enhancement: Paula's channels 0 and 3 are on the left, 1 and 2 on
 * the right, nothing in between */
static void stereo(int16_t *s, int n)
{
    int e = set.enh[ENH_STEREO];
    if (!e) return;
    int keep = e == 1 ? 70 : 50;                       /* WIDE: 70% own side; MONO: 50/50 */
    for (int i = 0; i + 1 < n; i += 2) {
        int l = s[i], r = s[i + 1];
        s[i] = (int16_t)((l * keep + r * (100 - keep)) / 100);
        s[i + 1] = (int16_t)((r * keep + l * (100 - keep)) / 100);
    }
}

static int run_window(SDL_Window *win, SDL_Renderer *ren)
{
    SDL_SetWindowTitle(win, APP_TITLE);
    {
        int h = set.display == 2 ? 240 : PH;
        SDL_SetWindowSize(win, 320 * set.scale, h * set.scale);
        SDL_SetWindowPosition(win, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
        SDL_SetWindowFullscreen(win, set.fullscreen);
    }
    SDL_SetRenderVSync(ren, 1);
    tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, 320, PH);
    SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);
    apply_display(win, ren, 0);
    SDL_AudioSpec spec = {SDL_AUDIO_S16, 2, 44100};
    SDL_AudioStream *audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
    if (audio) SDL_ResumeAudioStreamDevice(audio);
    int captured = 0, left = 0, right = 0;
    Uint64 next = SDL_GetTicksNS();
    static int16_t snd[8192];
    static const char *const DN[3] = {"DISPLAY: PIXEL", "DISPLAY: SMOOTH", "DISPLAY: 4:3"};
    static const char *const FN[3] = {"FILTER: NONE", "FILTER: EDGES", "FILTER: CRT"};
    static const char *const CN[4] = {"CPU: A500", "CPU: X2", "CPU: X4", "CPU: X8"};
    say("CLICK TO CAPTURE THE MOUSE, F12 LETS IT GO");
    while (!stopped) {
        SDL_Event ev;
        float dx = 0, dy = 0;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) stopped = 1;
            else if (ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_KEY_UP) {
                int down = ev.type == SDL_EVENT_KEY_DOWN;
                if (down && ev.key.scancode == SDL_SCANCODE_F12) { captured = 0; SDL_SetWindowRelativeMouseMode(win, false); continue; }
                if (down && ev.key.scancode == SDL_SCANCODE_F11) {
                    set.fullscreen = !(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN);
                    SDL_SetWindowFullscreen(win, set.fullscreen);
                    continue;
                }
                if (ev.key.mod & SDL_KMOD_GUI) {              /* Cmd keys are ours, not the game's */
                    if (!down || ev.key.repeat) continue;
                    switch (ev.key.key) {
                    case SDLK_Q: stopped = 1; break;
                    case SDLK_D: set.display = (set.display + 1) % 3; apply_display(win, ren, 1); say(DN[set.display]); break;
                    case SDLK_L: set.scanlines = !set.scanlines; say(set.scanlines ? "SCANLINES ON" : "SCANLINES OFF"); break;
                    case SDLK_G: set.filter = (set.filter + 1) % 3; apply_display(win, ren, 0); say(FN[set.filter]); break;
                    case SDLK_I:
                        set.enh[TR_INVINCIBLE] = tr_invincible = !tr_invincible;
                        if (!tr_invincible) trainer_mortal();
                        say(tr_invincible ? "TRAINER: INVINCIBLE TROOPS" : "TRAINER: TROOPS CAN DIE");
                        break;
                    case SDLK_R: {
                        static char m[48];
                        int v = trainer_add_recruits(15);
                        if (v < 0) SDL_snprintf(m, sizeof m, "TRAINER: NOT IN THE GAME YET");
                        else SDL_snprintf(m, sizeof m, "TRAINER: %d RECRUITS", v);
                        say(m);
                        break;
                    }
                    case SDLK_MINUS: case SDLK_EQUALS: {
                        int c = set.enh[ENH_CPU] + (ev.key.key == SDLK_MINUS ? -1 : 1);
                        if (c >= 0 && c < ENHANCEMENTS[ENH_CPU].count) { set.enh[ENH_CPU] = c; cpu_mult = CPU_MULT[c]; }
                        say(CN[set.enh[ENH_CPU]]);
                        break;
                    }
                    }
                    continue;
                }
                if (ev.key.repeat) continue;
                int k = rawkey(ev.key.scancode);
                if (k >= 0) cia_key(k, down);
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev.type == SDL_EVENT_MOUSE_BUTTON_UP) {
                int down = ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                if (!captured && down) { captured = 1; SDL_SetWindowRelativeMouseMode(win, true); continue; }
                if (ev.button.button == SDL_BUTTON_LEFT) left = down;
                if (ev.button.button == SDL_BUTTON_RIGHT) right = down;
            } else if (ev.type == SDL_EVENT_MOUSE_MOTION && captured) { dx += ev.motion.xrel; dy += ev.motion.yrel; }
            else if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST) { captured = 0; left = right = 0; SDL_SetWindowRelativeMouseMode(win, false); }
        }
        static const float MOUSE[4] = {0.5f, 0.33f, 0.75f, 1.0f};   /* Amiga counts per Mac point */
        static float fx, fy;
        fx += dx * MOUSE[set.enh[ENH_MOUSE] & 3]; fy += dy * MOUSE[set.enh[ENH_MOUSE] & 3];
        int ix = (int)fx, iy = (int)fy;
        fx -= (float)ix; fy -= (float)iy;
        chips_mouse(SDL_clamp(ix, -100, 100), SDL_clamp(iy, -100, 100), captured && left, captured && right);
        one_frame();
        if (audio) {
            int n = chips_audio(snd, 8192);
            stereo(snd, n);
            if (SDL_GetAudioStreamQueued(audio) < 44100 * 4 / 5) SDL_PutAudioStreamData(audio, snd, n * 2);
        }
        const char *ws = getenv("CF_WINDOW_SHOT");        /* tests: frame:file.bmp, then stop */
        if (ws && (uint32_t)atoi(ws) == frame && strchr(ws, ':')) {
            SDL_Surface *sf = SDL_RenderReadPixels(ren, NULL);
            if (sf) { SDL_SaveBMP(sf, strchr(ws, ':') + 1); SDL_DestroySurface(sf); }
            stopped = 1;
        }
        present(ren);
        next += 20000000;
        Uint64 now = SDL_GetTicksNS();
        if (next > now) SDL_DelayNS(next - now);
        else if (now - next > 100000000) next = now;
    }
    if (audio) SDL_DestroyAudioStream(audio);
    return 0;
}

int main(int argc, char **argv)
{
    int headless = 0, frames = 100, nd = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--probe") && i + 1 < argc) { printf("%d\n", disk_probe(argv[i + 1])); return 0; }
        if (!strcmp(argv[i], "--headless")) { headless = 1; if (i + 1 < argc) frames = atoi(argv[++i]); }
        else {
            char err[256];
            if (disk_load(nd, argv[i], err, sizeof err)) { fprintf(stderr, "%s\n", err); return 1; }
            nd++;
        }
    }
    if (headless && !nd) { fprintf(stderr, "usage: cannonfodder [DISK1.ipf DISK2.ipf DISK3.ipf] [--headless FRAMES]\n"); return 1; }

    SDL_Window *win = NULL;
    SDL_Renderer *ren = NULL;
    settings_defaults(&set);
    if (!headless) {
        if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
        /* settings: ~/Library/Application Support/CannonFodderHD/CannonFodderHD/ */
        char base[1024] = "", cfg[1200];
        char *pref = SDL_GetPrefPath("CannonFodderHD", "CannonFodderHD");
        if (pref) { SDL_strlcpy(base, pref, sizeof base); SDL_free(pref); }
        SDL_snprintf(cfg, sizeof cfg, "%scannonfodder.cfg", base);
        settings_load(&set, cfg);
        const char *res = SDL_GetBasePath();             /* an app with the disks inside: Resources/diskN.ipf */
        char bundled[3][1200];
        int nb = 0;
        for (int d = 0; d < 3; d++) {
            SDL_snprintf(bundled[d], sizeof bundled[d], "%sdisk%d.ipf", res ? res : "", d + 1);
            FILE *bf = fopen(bundled[d], "rb");
            if (bf) { fclose(bf); nb++; }
        }
        if (nb == 3) { for (int d = 0; d < 3; d++) SDL_strlcpy(set.disk[d], bundled[d], sizeof set.disk[d]); set.bundled = 1; }
        if (!SDL_CreateWindowAndRenderer(APP_TITLE, 1280, 800, SDL_WINDOW_RESIZABLE, &win, &ren)) {
            fprintf(stderr, "SDL: %s\n", SDL_GetError());
            return 1;
        }
        if (!nd) {                                      /* the launcher, then its disks */
            int r = launcher_run(win, ren, &set, base);
            settings_save(&set, cfg);
            if (!r) { SDL_Quit(); return 0; }
            for (int d = 0; d < 3; d++) {
                char err[256];
                if (disk_load(d, set.disk[d], err, sizeof err)) {
                    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, APP_TITLE, err, win);
                    SDL_Quit();
                    return 1;
                }
            }
        }
        cpu_mult = CPU_MULT[set.enh[ENH_CPU]];
    }
    tr_invincible = set.enh[TR_INVINCIBLE];
    tr_recruits = set.enh[TR_RECRUITS];
    tr_squad = set.enh[TR_SQUAD];
    translate_on = set.enh[ENH_LANGUAGE];
    if (getenv("CF_ENGLISH")) translate_on = atoi(getenv("CF_ENGLISH"));   /* tests */
    if (getenv("CF_TRAINER")) sscanf(getenv("CF_TRAINER"), "%d,%d,%d", &tr_invincible, &tr_recruits, &tr_squad);   /* tests */
    if (getenv("CF_CPU")) cpu_mult = atoi(getenv("CF_CPU"));
    char err[256];
    if (boot(err, sizeof err)) {
        fprintf(stderr, "%s\n", err);
        if (win) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, APP_TITLE, err, win);
        return 1;
    }
    if (!headless) {
        run_window(win, ren);
        {                                               /* keep display changes made in the game */
            char *pref = SDL_GetPrefPath("CannonFodderHD", "CannonFodderHD");
            if (pref) {
                char cfg[1200];
                SDL_snprintf(cfg, sizeof cfg, "%scannonfodder.cfg", pref);
                SDL_free(pref);
                settings_save(&set, cfg);
            }
        }
        SDL_Quit();
        return 0;
    }
    for (int f = 0; f < frames && !stopped; f++) { scripted(); one_frame(); }
    fprintf(stderr, "PC $%06X SR $%04X\n", m68k_get_reg(NULL, M68K_REG_PC), m68k_get_reg(NULL, M68K_REG_SR));
    chips_report();
    if (getenv("CF_DUMP")) {                         /* tests: memory to a file (chip, then slow) */
        FILE *f = fopen(getenv("CF_DUMP"), "wb");
        if (f) { fwrite(ram, 1, CHIP_SIZE, f); fwrite(ram + SLOW_BASE, 1, SLOW_SIZE, f); fclose(f); }
    }
    return 0;
}
