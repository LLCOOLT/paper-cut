#ifndef PORT_PM64_FX_PLAYER_H
#define PORT_PM64_FX_PLAYER_H

/* Paper Mario 64's sound effects: between our half (which sound, on which place, how loud, the samples, the mixer)
 * and the player that reads the effects' scripts. As pm64_player.h, whose types it uses. */

#include "port/pm64_player.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PM64_FX_PLACES 16 /* one script and one voice each */
#define PM64_FX_PARTS 8

typedef struct Pm64FxFiles {
    const uint8_t* effects; /* the effects' file, from its first byte */
    uint32_t effectsSize;
    const Pm64Tone* (*tone)(void* archive, int bank, int patch, Pm64Shape* shape); /* as Pm64SongFiles' */
    void* archive;
} Pm64FxFiles;

/* What a sound's number stands for: scripts that start together, each on a place of its own. */
typedef struct Pm64FxSound {
    int parts;                    /* 0: there is no such sound */
    int many;                     /* it is of the kind with several parts (even if only one is there) */
    int priority;                 /* 0..3 */
    uint32_t script[PM64_FX_PARTS]; /* where in the file */
} Pm64FxSound;
void pm64FxFind(const Pm64FxFiles* files, unsigned sound, Pm64FxSound* found);

typedef struct Pm64Fx Pm64Fx;

/* All places empty. tick: the count its random values begin from (0 in the game). Allocates; files is copied. */
Pm64Fx* pm64FxOpen(const Pm64FxFiles* files, uint32_t tick);
void pm64FxClose(Pm64Fx* fx);
/* One audio frame on; heard: PM64_FX_PLACES of them, kept by the caller between calls (zeroed before the first). */
void pm64FxFrame(Pm64Fx* fx, Pm64Heard* heard);
/* The mixer, after a frame: the place's sample ran out in it. */
void pm64FxSampleOver(Pm64Fx* fx, int place);

/* Between frames (another thread may call these; our half's lock keeps them apart from pm64FxFrame): */
/* The script at `script` starts on place; what was there is silent from the next frame on. */
void pm64FxStart(Pm64Fx* fx, int place, uint32_t script);
/* The place's script ends; its voice is let go: its release plays (one that is in its release already goes on in it; one
 * whose note hasn't started to sound yet is let go in the frame it starts). */
void pm64FxLetGo(Pm64Fx* fx, int place);
/* The place's script ends and its voice is silent from the next frame on. */
void pm64FxCut(Pm64Fx* fx, int place);
enum {
    PM64_FX_SCRIPT = 1,   /* a script runs */
    PM64_FX_VOICE = 2,    /* a voice belongs to it: from its note until it is silent (a cut one: until the next frame) */
    PM64_FX_RELEASING = 4 /* and is in its release */
};
int pm64FxDoing(const Pm64Fx* fx, int place);

#ifdef __cplusplus
}
#endif

#endif
