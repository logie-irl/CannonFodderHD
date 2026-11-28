/* CannonFodderHD trainer (trainer.c) */
#ifndef TRAINER_H
#define TRAINER_H
#include <stdint.h>

extern int tr_invincible;        /* your troops cannot be killed */
extern int tr_recruits;          /* recruits never run low */
extern int tr_squad;             /* 0 the map's, 1-3: at least 4, 6, 8 troops a phase */

void trainer_pc(uint32_t pc);    /* from the instruction hook */
void trainer_frame(void);        /* once a frame */
void trainer_mortal(void);       /* invincibility switched off: take it away now */
int  trainer_add_recruits(int n);   /* the new count, or -1 (the game is not there yet) */

#endif
