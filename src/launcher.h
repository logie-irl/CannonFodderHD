/* CannonFodderHD - the launcher: the options window shown first, drawn with
 * SDL's 8x8 text font. Settings are kept in cannonfodder.cfg in the settings
 * folder (~/Library/Application Support/CannonFodderHD/CannonFodderHD/). */
#ifndef LAUNCHER_H
#define LAUNCHER_H

#include <SDL3/SDL.h>

#define APP_TITLE "CannonFodderHD"

/* ---- enhancements ----
 * Each is a row in the launcher's ENHANCEMENTS panel with a few values to step
 * through; its value is saved as enh_<key>= in the settings. To add one: a new
 * ENH_ name here, an entry in ENHANCEMENTS[] (launcher.c), then use
 * set.enh[ENH_...] where it takes effect. Value 0 is always the original game.
 * The trainer's options are rows of the same kind (trainer = 1), in their own panel. */
enum { ENH_LANGUAGE, ENH_CPU, ENH_MOUSE, ENH_STEREO,
       TR_INVINCIBLE, TR_RECRUITS, TR_SQUAD,          /* the trainer's rows */
       ENH_COUNT };
#define ENH_MAX 32                  /* room in the settings */
#define ENH_VALUES 6

typedef struct Enhancement {
    int trainer;                    /* 1: in the TRAINER panel */
    const char *key;                /* in the settings file */
    const char *name;               /* the row's label */
    int count;                      /* how many values */
    const char *value[ENH_VALUES];  /* their names (0: the original game) */
    const char *help[ENH_VALUES];   /* a line about each */
    const char *keys;               /* its key in the game, or NULL */
} Enhancement;
extern const Enhancement ENHANCEMENTS[ENH_COUNT];

/* ENH_CPU's speeds: times the Amiga 500's 7.09 MHz */
extern const int CPU_MULT[];

typedef struct Settings {
    char disk[3][1024];     /* your disk images (IPF) */
    int  scale;             /* window size: scale x 320 by scale x 256 */
    int  fullscreen;
    int  display;           /* 0 PIXEL, 1 SMOOTH, 2 4:3 (Cmd+D in the game) */
    int  scanlines;         /* Cmd+L in the game */
    int  filter;            /* 0 none, 1 smooth edges, 2 CRT (Cmd+G in the game) */
    int  enh[ENH_MAX];      /* the enhancements' values */
    int  bundled;           /* the disks are inside the app (not saved) */
    int  win_w, win_h;      /* the launcher window's size */
} Settings;

void settings_defaults(Settings *s);
void settings_load(Settings *s, const char *path);
int  settings_save(const Settings *s, const char *path);

/* 1 = PLAY, 0 = the window was closed. `base` is the settings folder. */
int  launcher_run(SDL_Window *win, SDL_Renderer *ren, Settings *s, const char *base);

#endif
