#ifndef PORT_ONLINE_SWITCH_H
#define PORT_ONLINE_SWITCH_H

/* 0.7.1's online work, one switch a part (online_switch_pc.c's table): a hidden setting (onl_<name>), over it
 * $TTYD_ONL_<NAME>=0|1 and, for every part at once, $TTYD_ONL_ALL=0|1 (tests). A part that is off is as if it
 * weren't there: this game doesn't offer its abilities to the others (port/statesync.h SS_ABIL_*), so both ends of a
 * link go the way they did without it. A part's default is 0 until its code is in and its rows pass. */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum PortOnlPart {
    PORT_ONL_NET,     /* the line itself: pieces, resends, newest places only */
    PORT_ONL_ROUTE,   /* the hidden UDP route (TURN) */
    PORT_ONL_NPC,     /* enemies and townsfolk drawn smoothly, their lists in parts */
    PORT_ONL_HOLD,    /* no throw-backs, calm short drops */
    PORT_ONL_PACE,    /* each guest at the pace of their own link */
    PORT_ONL_BATTLE,  /* battles that don't race */
    PORT_ONL_SEE,     /* the recorder */
    PORT_ONL_FRIEND,  /* friends */
    PORT_ONL_APART,   /* splitting up */
    PORT_ONL_CALL,    /* "Come to me", "Call everyone" */
    PORT_ONL_MARIO,   /* a guest playing Mario moves without the wait */
    PORT_ONL_PAGES,   /* the Multiplayer page in short pages, none of them scrolled */
    PORT_ONL_COUNT
} PortOnlPart;

/* that part is on in this game now */
int portOnl(PortOnlPart part);
/* the abilities (SS_ABIL_*) of the parts that are on: what a session begun now offers (statesync_net_pc.c takes it
   once, as the session begins: a switch moved later counts from the next one) */
uint32_t portOnlAbil(void);
/* $TTYD_ONL_MARIO_GROUPS=<bits>: which groups of moves a guest's Mario leads in (tests), else def */
unsigned portOnlMarioGroups(unsigned def);

#ifdef __cplusplus
}
#endif

#endif
