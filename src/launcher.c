/* CannonFodderHD launcher, see launcher.h. The drawing helpers and the file
 * dialog come from FrontierHD's launcher. */
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "launcher.h"
#include "amiga.h"

#define LW 640                      /* logical size of the launcher */
#define LH 400
#define CH 8                        /* SDL_RenderDebugText: 8x8 characters */

/* ---- the enhancements: value 0 is always the original game ---- */
const int CPU_MULT[] = {1, 2, 4, 8};
const Enhancement ENHANCEMENTS[ENH_COUNT] = {
    [ENH_LANGUAGE] = {0, "language", "LANGUAGE", 2, {"GERMAN", "ENGLISH"},
                      {"AS ON YOUR DISKS", "THE GAME'S TEXTS IN ENGLISH"}, NULL},
    [ENH_CPU] = {0, "cpu", "CPU SPEED", 4, {"A500", "X2", "X4", "X8"},
                 {"7 MHZ, AS THE AMIGA 500", "LESS SLOWDOWN", "LESS SLOWDOWN STILL", "NO SLOWDOWN"},
                 "CMD+- CMD+="},
    [ENH_MOUSE] = {0, "mouse", "MOUSE SPEED", 4, {"AMIGA", "SLOW", "FAST", "FASTER"},
                   {"AS AN AMIGA MOUSE ON THIS MAC", "FINER AIMING", "LESS DESK FOR THE SAME MOVE", "LESS DESK FOR THE SAME MOVE"},
                   NULL},
    [ENH_STEREO] = {0, "stereo", "STEREO", 3, {"AMIGA", "WIDE", "MONO"},
                    {"FULL LEFT AND RIGHT, AS THE AMIGA", "SOME OF EACH SIDE IN THE OTHER", "BOTH SIDES TOGETHER"},
                    NULL},
    [TR_INVINCIBLE] = {1, "invincible", "INVINCIBLE", 2, {"OFF", "ON"},
                       {"BULLETS AND BLASTS KILL", "NOTHING KILLS YOUR TROOPS"}, "CMD+I"},
    [TR_RECRUITS] = {1, "recruits", "RECRUITS", 2, {"NORMAL", "ENDLESS"},
                     {"15 MORE EACH MISSION", "NEVER RUN OUT ON BOOT HILL"}, "CMD+R +15"},
    [TR_SQUAD] = {1, "squad", "SQUAD SIZE", 4, {"MAP", "4", "6", "8"},
                  {"AS MANY AS THE MISSION GIVES", "AT LEAST 4 TROOPS EACH PHASE", "AT LEAST 6 TROOPS EACH PHASE", "8 TROOPS EACH PHASE"}, NULL},
};

void settings_defaults(Settings *s)
{
    memset(s, 0, sizeof *s);
    s->scale = 3;
    s->enh[ENH_LANGUAGE] = 1;                   /* English unless you choose German */
}

static void trim(char *t)
{
    size_t n = strlen(t);
    while (n && (t[n - 1] == '\n' || t[n - 1] == '\r' || t[n - 1] == ' ')) t[--n] = 0;
}

void settings_load(Settings *s, const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[1200];
    while (fgets(line, sizeof line, f)) {
        trim(line);
        char *v = strchr(line, '=');
        if (!v) continue;
        *v++ = 0;
        if (!strncmp(line, "disk", 4) && line[4] >= '1' && line[4] <= '3' && !line[5])
            SDL_strlcpy(s->disk[line[4] - '1'], v, sizeof s->disk[0]);
        else if (!strcmp(line, "scale")) s->scale = SDL_clamp(SDL_atoi(v), 1, 12);
        else if (!strcmp(line, "fullscreen")) s->fullscreen = SDL_atoi(v) != 0;
        else if (!strcmp(line, "display")) s->display = SDL_clamp(SDL_atoi(v), 0, 2);
        else if (!strcmp(line, "scanlines")) s->scanlines = SDL_atoi(v) != 0;
        else if (!strcmp(line, "filter")) s->filter = SDL_clamp(SDL_atoi(v), 0, 2);
        else if (!strcmp(line, "win_w")) s->win_w = SDL_atoi(v);
        else if (!strcmp(line, "win_h")) s->win_h = SDL_atoi(v);
        else if (!strncmp(line, "enh_", 4))
            for (int e = 0; e < ENH_COUNT; e++)
                if (!strcmp(line + 4, ENHANCEMENTS[e].key)) s->enh[e] = SDL_clamp(SDL_atoi(v), 0, ENHANCEMENTS[e].count - 1);
    }
    fclose(f);
}

int settings_save(const Settings *s, const char *path)
{
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    if (!s->bundled)
        for (int d = 0; d < 3; d++) fprintf(f, "disk%d=%s\n", d + 1, s->disk[d]);
    fprintf(f, "scale=%d\nfullscreen=%d\ndisplay=%d\nscanlines=%d\nfilter=%d\nwin_w=%d\nwin_h=%d\n",
            s->scale, s->fullscreen, s->display, s->scanlines, s->filter, s->win_w, s->win_h);
    for (int e = 0; e < ENH_COUNT; e++) fprintf(f, "enh_%s=%d\n", ENHANCEMENTS[e].key, s->enh[e]);
    fclose(f);
    return 0;
}

/* ---- drawing ---- */

typedef struct { float x, y, w, h; } Box;

static int inside(Box b, float x, float y) { return x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h; }
static void colour(SDL_Renderer *r, unsigned rgb)
{
    SDL_SetRenderDrawColor(r, (Uint8)(rgb >> 16), (Uint8)(rgb >> 8), (Uint8)rgb, 255);
}

static void text(SDL_Renderer *r, float x, float y, unsigned rgb, const char *t)
{
    colour(r, rgb);
    SDL_RenderDebugText(r, x, y, t);
}

static void frame(SDL_Renderer *r, Box b, unsigned fill, unsigned edge)
{
    SDL_FRect f = {b.x, b.y, b.w, b.h};
    colour(r, fill);
    SDL_RenderFillRect(r, &f);
    colour(r, edge);
    SDL_RenderRect(r, &f);
}

#define C_PANEL  0x1A2214u
#define C_GOLD   0xD8B048u
#define C_TEXT   0xE6DCB4u
#define C_VALUE  0xFFFFFFu
#define C_DIM    0x7C8670u
#define C_OK     0x70D060u
#define C_BAD    0xE05050u
#define C_HOVER  0x34442Au

static Box button(SDL_Renderer *r, float x, float y, float w, const char *t, int hover, int on)
{
    Box b = {x, y, w, 16};
    frame(r, b, hover && on ? C_HOVER : C_PANEL, on ? C_GOLD : C_DIM);
    text(r, x + (w - (float)strlen(t) * CH) / 2, y + 4, on ? C_VALUE : C_DIM, t);
    return b;
}

/* ---- the file dialog (its callback may come on another thread) ---- */

static SDL_Mutex *dlg_lock;
static char dlg_path[3][1024];
static int dlg_n, dlg_done;

static void SDLCALL dlg_result(void *user, const char *const *list, int filter)
{
    (void)user; (void)filter;
    SDL_LockMutex(dlg_lock);
    if (list && list[0]) {
        dlg_n = 0;
        for (int i = 0; list[i] && dlg_n < 3; i++) SDL_strlcpy(dlg_path[dlg_n++], list[i], sizeof dlg_path[0]);
        dlg_done = 1;
    }
    SDL_UnlockMutex(dlg_lock);
}

static void pick(SDL_Window *win)
{
    static const SDL_DialogFileFilter f[] = {{"Cannon Fodder disks (IPF)", "ipf"}, {"All files", "*"}};
    SDL_ShowOpenFileDialog(dlg_result, NULL, win, f, 2, NULL, true);
}

static int file_ok(const char *p)
{
    struct stat st;
    return p[0] && stat(p, &st) == 0 && st.st_size > 100000;
}

/* ---- the backdrop: Boot Hill at dusk, its crosses, the stars coming out ---- */
static void backdrop(SDL_Renderer *r, float t)
{
    for (int y = 0; y < LH; y += 4) {                  /* the sky: deep blue to a warm horizon */
        float k = (float)y / LH;
        unsigned rr = (unsigned)(10 + 70 * k * k), g = (unsigned)(14 + 40 * k * k), b = (unsigned)(40 + 30 * k);
        colour(r, rr << 16 | g << 8 | b);
        SDL_FRect l = {0, (float)y, LW, 4};
        SDL_RenderFillRect(r, &l);
    }
    static float sx[90], sy[90];
    static int made;
    if (!made) { for (int i = 0; i < 90; i++) { sx[i] = (float)SDL_rand(LW); sy[i] = (float)SDL_rand(LH / 2); } made = 1; }
    for (int i = 0; i < 90; i++) {
        float tw = 0.5f + 0.5f * SDL_sinf(t * 1.3f + (float)i);
        unsigned c = (unsigned)(80 + 150 * tw);
        colour(r, c << 16 | c << 8 | c);
        SDL_FRect p = {sx[i], sy[i], 1, 1};
        SDL_RenderFillRect(r, &p);
    }
    /* the hill */
#define HILL(hx) (366 + 25 * SDL_cosf(((hx) - 560) / 160.0f) - ((hx) > 420 && (hx) < 700 ? 34 * SDL_cosf(((hx) - 560) / 90.0f) : 0))
    for (int x = 0; x < LW; x += 2) {
        float hx = (float)x;
        float h = HILL(hx);
        for (float y = h; y < LH; y += 2) {
            float k = (y - h) / (LH - h + 1);
            unsigned g = (unsigned)(70 - 40 * k), rr = (unsigned)(30 - 15 * k);
            if (((x / 2 + (int)y / 2) % 7) == 0) g += 14;            /* grass texture */
            colour(r, rr << 16 | g << 8 | 18u);
            SDL_FRect p = {hx, y, 2, 2};
            SDL_RenderFillRect(r, &p);
        }
    }
    /* the crosses */
    static const float cx[] = {514, 538, 562, 586, 610, 526, 550, 574, 598};
    static const float cy[] = {6, 6, 6, 6, 6, 18, 18, 18, 18};     /* below the hilltop */
    for (int i = 0; i < 9; i++) {
        colour(r, 0xE8E4D8u);
        float base = HILL(cx[i]) + cy[i];
        SDL_FRect v = {cx[i], base - 14, 2, 14}, h = {cx[i] - 4, base - 10, 10, 2};
        SDL_RenderFillRect(r, &v);
        SDL_RenderFillRect(r, &h);
    }
}

static void upper(char *o, size_t n, const char *s)
{
    size_t k = 0;
    for (; *s && k + 1 < n; s++) o[k++] = (char)SDL_toupper((unsigned char)*s);
    o[k] = 0;
}

int launcher_run(SDL_Window *win, SDL_Renderer *ren, Settings *s, const char *base)
{
    (void)base;
    if (!dlg_lock) dlg_lock = SDL_CreateMutex();
    SDL_SetWindowTitle(win, APP_TITLE);
    SDL_SetWindowSize(win, s->win_w > 0 ? s->win_w : 2 * LW, s->win_h > 0 ? s->win_h : 2 * LH);
    SDL_SetWindowPosition(win, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    SDL_SetRenderLogicalPresentation(ren, LW, LH, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    SDL_ShowCursor();
    char note[160] = "";
    unsigned note_rgb = C_OK;
    int result = -1;
    Uint64 t0 = SDL_GetTicks();
    static const char *const DISPLAYS[3] = {"PIXEL", "SMOOTH", "4:3"};
    static const char *const DISPLAY_HELP[3] = {"SHARP SQUARE PIXELS", "FILLS THE WINDOW, STILL SHARP", "AMIGA MONITOR SHAPE"};
    static const char *const FILTERS[3] = {"NONE", "EDGES", "CRT"};
    while (result < 0) {
        SDL_Event ev;
        int click = 0;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) result = 0;
            if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_LEFT) click = 1;
            if (ev.type == SDL_EVENT_KEY_DOWN && (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER)) click = 2;
            if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_ESCAPE) result = 0;
        }
        float mx, my;
        SDL_GetMouseState(&mx, &my);
        SDL_RenderCoordinatesFromWindow(ren, mx, my, &mx, &my);

        /* chosen disks: each goes to the slot its own directory says (disk1/2/3) */
        SDL_LockMutex(dlg_lock);
        if (dlg_done) {
            dlg_done = 0;
            int got = 0, bad = 0;
            for (int i = 0; i < dlg_n; i++) {
                int d = disk_probe(dlg_path[i]);
                if (d) { SDL_strlcpy(s->disk[d - 1], dlg_path[i], sizeof s->disk[0]); got++; }
                else bad++;
            }
            if (bad) { SDL_snprintf(note, sizeof note, "%d FILE%s NOT A CANNON FODDER DISK (IPF)", bad, bad > 1 ? "S ARE" : " IS"); note_rgb = C_BAD; }
            else { SDL_snprintf(note, sizeof note, "%d DISK%s ADDED", got, got > 1 ? "S" : ""); note_rgb = C_OK; }
        }
        SDL_UnlockMutex(dlg_lock);

        float t = (float)(SDL_GetTicks() - t0) / 1000.0f;
        backdrop(ren, t);
        SDL_SetRenderScale(ren, 4, 4);
        static const char title[] = "CANNON FODDER";
        text(ren, (LW / 4.0f - (float)(sizeof title - 1) * CH) / 2 + 0.5f, 4.5f, 0x000000u, title);
        text(ren, (LW / 4.0f - (float)(sizeof title - 1) * CH) / 2, 4, C_GOLD, title);
        SDL_SetRenderScale(ren, 2, 2);
        static const char sub[] = "WAR HAS NEVER BEEN SO MUCH FUN";
        text(ren, (LW / 2.0f - (float)(sizeof sub - 1) * CH) / 2, 26, C_TEXT, sub);
        SDL_SetRenderScale(ren, 1, 1);

        const float L = 28, V = 160;
        float y = 70;
        Box b;
#define HOVER(bx) inside(bx, mx, my)
#define CLICKED(bx) (click == 1 && inside(bx, mx, my))
        /* the disks */
        int ok = 1;
        for (int d = 0; d < 3; d++) {
            char lab[16];
            SDL_snprintf(lab, sizeof lab, "DISK %d", d + 1);
            text(ren, L, y + 4, C_TEXT, lab);
            int have = file_ok(s->disk[d]);
            ok &= have;
            if (s->bundled) text(ren, V, y + 4, C_OK, "INSIDE THE APP");
            else if (have) {
                const char *nm = strrchr(s->disk[d], '/');
                char up[60];
                upper(up, sizeof up, nm ? nm + 1 : s->disk[d]);
                text(ren, V, y + 4, C_OK, up);
            } else text(ren, V, y + 4, C_BAD, "NOT SET");
            y += 12;
        }
        if (!s->bundled) {
            b = button(ren, LW - 28 - 120, 70, 120, "CHOOSE DISKS", HOVER(((Box){LW - 148, 70, 120, 16})), 1);
            if (CLICKED(b)) pick(win);
            text(ren, LW - 28 - 120, 90, C_DIM, "ALL 3, IPF IMAGES");
        }
        if (note[0]) text(ren, V, y + 2, note_rgb, note);
        y += 22;

        /* the picture */
        frame(ren, (Box){L - 8, y - 5, LW - 2 * L + 16, 12 + 3 * 16 + 4}, C_PANEL, C_DIM);
        text(ren, L, y, C_GOLD, "PICTURE");
        y += 12;
        text(ren, L, y + 4, C_TEXT, "WINDOW SIZE");
        b = button(ren, V, y, 20, "<", HOVER(((Box){V, y, 20, 16})), s->scale > 1);
        if (CLICKED(b) && s->scale > 1) s->scale--;
        char num[40];
        SDL_snprintf(num, sizeof num, "%dX", s->scale);
        button(ren, V + 24, y, 48, num, 0, 1);
        int maxs = 8;
        {
            SDL_Rect u;
            if (SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(win), &u))
                maxs = SDL_clamp(SDL_min(u.w / 320, (u.h - 32) / (s->display == 2 ? 240 : 256)), 1, 8);
        }
        if (s->scale > maxs) s->scale = maxs;
        b = button(ren, V + 76, y, 20, ">", HOVER(((Box){V + 76, y, 20, 16})), s->scale < maxs);
        if (CLICKED(b) && s->scale < maxs) s->scale++;
        SDL_snprintf(num, sizeof num, "%d X %d", 320 * s->scale, (s->display == 2 ? 240 : 256) * s->scale);
        text(ren, V + 104, y + 4, C_DIM, num);
        text(ren, 400, y + 4, C_TEXT, "FULL SCREEN");
        b = button(ren, 500, y, 48, s->fullscreen ? "ON" : "OFF", HOVER(((Box){500, y, 48, 16})), 1);
        if (CLICKED(b)) s->fullscreen = !s->fullscreen;
        text(ren, 556, y + 4, C_DIM, "F11");
        y += 16;
        text(ren, L, y + 4, C_TEXT, "DISPLAY");
        b = button(ren, V, y, 64, DISPLAYS[s->display % 3], HOVER(((Box){V, y, 64, 16})), 1);
        if (CLICKED(b)) s->display = (s->display + 1) % 3;
        text(ren, V + 76, y + 4, C_DIM, DISPLAY_HELP[s->display % 3]);
        text(ren, 516, y + 4, C_DIM, "CMD+D");
        y += 16;
        text(ren, L, y + 4, C_TEXT, "SCANLINES");
        b = button(ren, V, y, 64, s->scanlines ? "ON" : "OFF", HOVER(((Box){V, y, 64, 16})), 1);
        if (CLICKED(b)) s->scanlines = !s->scanlines;
        text(ren, V + 76, y + 4, C_DIM, "CMD+L");
        text(ren, V + 140, y + 4, C_TEXT, "FILTER");
        b = button(ren, V + 196, y, 64, FILTERS[s->filter % 3], HOVER(((Box){V + 196, y, 64, 16})), 1);
        if (CLICKED(b)) s->filter = (s->filter + 1) % 3;
        text(ren, 516, y + 4, C_DIM, "CMD+G");
        y += 24;

        /* the enhancements, then the trainer: rows from ENHANCEMENTS[] */
        for (int g = 0; g < 2; g++) {
            int rows = 0;
            for (int e = 0; e < ENH_COUNT; e++) rows += ENHANCEMENTS[e].trainer == g;
            frame(ren, (Box){L - 8, y - 5, LW - 2 * L + 16, 12 + 16 * (float)rows + 4}, C_PANEL, g ? 0x8A4030u : C_DIM);
            text(ren, L, y, g ? 0xF07050u : C_GOLD, g ? "TRAINER" : "ENHANCEMENTS");
            text(ren, 300, y, C_DIM, g ? "CHEATS: FOR FUN, NOT FOR GLORY" : "LEFT VALUE = THE ORIGINAL GAME");
            y += 12;
            for (int e = 0; e < ENH_COUNT; e++) {
                const Enhancement *E = &ENHANCEMENTS[e];
                if (E->trainer != g) continue;
                int v = s->enh[e];
                text(ren, L, y + 4, v ? C_VALUE : C_TEXT, E->name);
                b = button(ren, V, y, 20, "<", HOVER(((Box){V, y, 20, 16})), v > 0);
                if (CLICKED(b) && v > 0) s->enh[e] = --v;
                button(ren, V + 24, y, 64, E->value[v], 0, 1);
                b = button(ren, V + 92, y, 20, ">", HOVER(((Box){V + 92, y, 20, 16})), v < E->count - 1);
                if (CLICKED(b) && v < E->count - 1) s->enh[e] = ++v;
                text(ren, V + 124, y + 4, C_DIM, E->help[v]);
                if (E->keys) text(ren, 516, y + 4, C_DIM, E->keys);
                y += 16;
            }
            y += 8;
        }


        /* PLAY */
        Box play = {(LW - 360) / 2, LH - 44, 360, 26};
        frame(ren, play, HOVER(play) && ok ? C_HOVER : C_PANEL, ok ? C_GOLD : C_DIM);
        SDL_SetRenderScale(ren, 1.5f, 1.5f);
        static const char pl[] = "PLAY";
        text(ren, (LW / 2.0f - (float)(sizeof pl - 1) * CH * 0.75f) / 1.5f, (play.y + 8) / 1.5f, ok ? C_VALUE : C_DIM, pl);
        SDL_SetRenderScale(ren, 1, 1);
        if (ok && ((click == 1 && inside(play, mx, my)) || click == 2)) result = 1;
        static const char hint[] = "CLICK TO CAPTURE THE MOUSE, F12 FREES IT, CMD+Q QUITS";
        text(ren, (LW - (float)(sizeof hint - 1) * CH) / 2, LH - 12, C_DIM, hint);
#undef HOVER
#undef CLICKED
        const char *shot = SDL_getenv("CF_LAUNCHER_SHOT");   /* tests */
        static int frames;
        if (shot && ++frames == 10) {
            SDL_Surface *sf = SDL_RenderReadPixels(ren, NULL);
            if (sf) { SDL_SaveBMP(sf, shot); SDL_DestroySurface(sf); }
            result = SDL_getenv("CF_LAUNCHER_PLAY") && ok ? 1 : 0;
        }
        SDL_RenderPresent(ren);
        SDL_Delay(16);
    }
    if (!(SDL_GetWindowFlags(win) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED)))
        SDL_GetWindowSize(win, &s->win_w, &s->win_h);
    return result;
}
