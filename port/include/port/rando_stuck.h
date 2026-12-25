/* Stuck on purpose (docs/TESTING.md, "Stuck on purpose"; tools/port/rando_stuck.py): the input script's
 * `rstuck ...` step. Test builds only (port/src/test/rando_stuck.c sets gPortRandoStuck; NULL elsewhere, where the
 * step says so and the run fails). Mario walks with the real playthrough's feet (port/rando_walk.h).
 *   rstuck to ROOM[,ROOM...] [SECONDS]  on foot, by the doors, to one of the rooms (a name's start is enough,
 *                       "gor_"; the ones to head for are the full names among them); [rstuck] OUT or STUCK,
 *                       and with STUCK what else a player could do (fast travel, a save)
 *   rstuck see          where Mario is, every story, what he holds
 *   rstuck travel ROOM  fast travel there, as the menu asks for it; [rstuck] TRAVELLED or REFUSED */
#ifndef PORT_RANDO_STUCK_H
#define PORT_RANDO_STUCK_H
#ifdef __cplusplus
extern "C" {
#endif
typedef struct PortRandoStuck {
    /* each frame of the step (frame 0 its first): 1 done, 2 the steps of leg() next, then this step on */
    int (*step)(const char* args, int frame);
    unsigned (*pad)(signed char* x, signed char* y);
    const char* (*leg)(void);
} PortRandoStuck;
extern const PortRandoStuck* gPortRandoStuck;
#ifdef __cplusplus
}
#endif
#endif
