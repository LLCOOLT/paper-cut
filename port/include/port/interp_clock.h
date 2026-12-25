#ifndef PORT_INTERP_CLOCK_H
#define PORT_INTERP_CLOCK_H
/* A draw that moves by the game's frame count (a texture's scroll, a turn, a bob, a menu pose's loop): the count as
 * an in-between frame (120 fps and up) t of the way to the next game frame sees it, so the draw moves between game
 * frames too (port/platform.h portInterpRetraceF; the count itself in the game's own frame, at 60 Hz and with
 * $TTYD_INTERP_SMOOTH_FIX=0). Included by the draw code that uses it, under TARGET_PC; elsewhere PORT_RETRACE_F()
 * is the count. */
#include "port/platform.h"
/* (portInterpRetraceFDraw: portInterpRetraceF, the value kept for the smooth log, $TTYD_SMOOTH_DRAWCLOCK) */
f32 portInterpRetraceFDraw(void);
#define PORT_RETRACE_F() portInterpRetraceFDraw()
#endif
