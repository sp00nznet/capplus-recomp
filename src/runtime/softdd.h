/* softdd: a software DirectDraw (softdd.c has the why). */
#ifndef SOFTDD_H
#define SOFTDD_H
#include <stdint.h>

extern int         softdd_headless;      /* show nothing: --shot only */
extern int         softdd_presenter;     /* the window is pcrecomp's presenter's */
extern volatile long softdd_frames;

/* DirectDrawCreate's body: one IDirectDraw per process. */
long softdd_create(void** out);

/* --shot: the game's screen surface now, to path (.bmp). */
void softdd_shot(const char* path);

/* What was drawn since the last call, shown in the window. On its thread. 1 if shown. */
int softdd_flush(void);
/* A 640-pixel surface gets this many columns more, and softdd_width says how
 * wide the picture shown is now (NULL: 640). */
#define SOFTDD_SPARE_W 192
extern int (*softdd_width)(void);

#endif
