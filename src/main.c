/* CannonFodderHD: Cannon Fodder's own 68000 program from your disks, on an
 * emulated Amiga 500 (1 MB chip memory, 512 KB slow memory, no Kickstart).
 *
 *   cannonfodder DISK1.ipf DISK2.ipf DISK3.ipf            in a window
 *   cannonfodder DISK1.ipf ... --headless FRAMES          no window (tests)
 *
 * Tests (headless): CF_SHOTS=f1,f2,... saves frame_N.ppm; CF_CLICK=frame:dx:dy,...
 * clicks the left button after moving; CF_KEYS=frame:hex[d|u|p],...; CF_TRACE=1
 * logs each new PC page; CF_STOP_AT=hex stops when the PC gets there. */
#include "amiga.h"
#include "m68k.h"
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
            if ((uint32_t)fr == frame) chips_mouse(dx, dy, 0, 0);
            if ((uint32_t)fr + 10 == frame) chips_mouse(0, 0, 1, 0);
            if ((uint32_t)fr + 14 == frame) chips_mouse(0, 0, 0, 0);
        }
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


static int run_window(void)
{
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    SDL_Window *win;
    SDL_Renderer *ren;
    if (!SDL_CreateWindowAndRenderer("CannonFodderHD", 960, 768, SDL_WINDOW_RESIZABLE, &win, &ren)) return 1;
    SDL_SetRenderLogicalPresentation(ren, 320, 256, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    SDL_SetRenderVSync(ren, 1);
    SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, 320, 256);
    SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);
    SDL_AudioSpec spec = {SDL_AUDIO_S16, 2, 44100};
    SDL_AudioStream *audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
    if (audio) SDL_ResumeAudioStreamDevice(audio);
    int captured = 0, left = 0, right = 0;
    Uint64 next = SDL_GetTicksNS();
    static int16_t snd[8192];
    while (!stopped) {
        SDL_Event ev;
        float dx = 0, dy = 0;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) stopped = 1;
            else if (ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_KEY_UP) {
                int down = ev.type == SDL_EVENT_KEY_DOWN;
                if (down && ev.key.scancode == SDL_SCANCODE_F12) { captured = 0; SDL_SetWindowRelativeMouseMode(win, false); continue; }
                if ((ev.key.mod & SDL_KMOD_GUI) && ev.key.key == SDLK_Q) { stopped = 1; continue; }
                if (ev.key.repeat) continue;
                int k = rawkey(ev.key.scancode);
                if (k >= 0) cia_key(k, down);
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev.type == SDL_EVENT_MOUSE_BUTTON_UP) {
                int down = ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                if (!captured && down) { captured = 1; SDL_SetWindowRelativeMouseMode(win, true); continue; }
                if (ev.button.button == SDL_BUTTON_LEFT) left = down;
                if (ev.button.button == SDL_BUTTON_RIGHT) right = down;
            } else if (ev.type == SDL_EVENT_MOUSE_MOTION && captured) { dx += ev.motion.xrel; dy += ev.motion.yrel; }
        }
        static float fx, fy;
        fx += dx / 2; fy += dy / 2;
        int ix = (int)fx, iy = (int)fy;
        fx -= (float)ix; fy -= (float)iy;
        chips_mouse(SDL_clamp(ix, -100, 100), SDL_clamp(iy, -100, 100), captured && left, captured && right);
        one_frame();
        if (audio) { int n = chips_audio(snd, 8192); SDL_PutAudioStreamData(audio, snd, n * 2); }
        void *px; int pitch;
        if (SDL_LockTexture(tex, NULL, &px, &pitch)) {
            for (int y = 0; y < 256; y++) memcpy((char *)px + y * pitch, chips_fb[y], 320 * 4);
            SDL_UnlockTexture(tex);
        }
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        SDL_RenderTexture(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);
        next += 20000000;
        Uint64 now = SDL_GetTicksNS();
        if (next > now) SDL_DelayNS(next - now);
        else if (now - next > 100000000) next = now;
    }
    SDL_Quit();
    return 0;
}

int main(int argc, char **argv)
{
    int headless = 0, frames = 100, nd = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--headless")) { headless = 1; if (i + 1 < argc) frames = atoi(argv[++i]); }
        else {
            char err[256];
            if (disk_load(nd, argv[i], err, sizeof err)) { fprintf(stderr, "%s\n", err); return 1; }
            nd++;
        }
    }
    if (!nd) { fprintf(stderr, "usage: cannonfodder DISK1.ipf [DISK2.ipf DISK3.ipf] [--headless FRAMES]\n"); return 1; }
    if (getenv("CF_CPU")) cpu_mult = atoi(getenv("CF_CPU"));
    char err[256];
    if (boot(err, sizeof err)) { fprintf(stderr, "%s\n", err); return 1; }
    if (!headless) return run_window();
    for (int f = 0; f < frames && !stopped; f++) { scripted(); one_frame(); }
    fprintf(stderr, "PC $%06X SR $%04X\n", m68k_get_reg(NULL, M68K_REG_PC), m68k_get_reg(NULL, M68K_REG_SR));
    chips_report();
    if (getenv("CF_DUMP")) {                         /* tests: memory to a file (chip, then slow) */
        FILE *f = fopen(getenv("CF_DUMP"), "wb");
        if (f) { fwrite(ram, 1, CHIP_SIZE, f); fwrite(ram + SLOW_BASE, 1, SLOW_SIZE, f); fclose(f); }
    }
    return 0;
}
