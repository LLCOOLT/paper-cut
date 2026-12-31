/* Something queued to be drawn this frame is freed before the frame is drawn: dispdrv.c drops its draws. The game frees a
 * partner in its scripts' turn, before he's queued; ours also leave between two of the game's frames (Luigi's friends, a
 * mode's start, an open-world file's Professor Frankly), and the draw then read the freed entry. An effect the same
 * (effdrv.c's effDelete). */
#ifndef PORT_DISP_FORGET_H
#define PORT_DISP_FORGET_H

#ifdef __cplusplus
extern "C" {
#endif

void portDispForget(const void* param);

#ifdef __cplusplus
}
#endif

#endif
