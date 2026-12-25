#ifndef PORT_NET_FEEL_H
#define PORT_NET_FEEL_H

/* The recorder of how online play feels, the game's side (net_feel_pc.c): its file, and when it runs. What is told to
 * it: port/net_feel_core.h's calls with portNetFeel(), from the game's thread only (statesync_feel_pc.inc does nearly
 * all of it). The file holds numbers; no name, code, address or text can come in (no call takes one).
 *
 * On in playtest builds ("playtest" in the version), off in a release until the player turns it on (Multiplayer >
 * Online recording, the setting "onl_see"; $TTYD_ONL_SEE=0|1 over it, tests). A file a session,
 * <user folder>/online_recordings/<day>-<time>-p<number>.txt, the newest ten kept, at most 2 MB each. The game
 * sends it nowhere: the player finds it there and hands it on (tools/port/net_feel.py reads both players'). */

#include "port/net_feel_core.h"

#ifdef __cplusplus
extern "C" {
#endif

/* the recording under way; NULL none (the core's calls take NULL as "not recording") */
PortNetFeel* portNetFeel(void);
/* a frame online: begins a file when there is none (self: this game's player number, 0 not known yet: none begun; a
   new number or a new host is a new file); the recording, NULL none */
PortNetFeel* portNetFeelGo(int self, int host);
/* the frame's last call */
void portNetFeelDone(void);
/* the session left, or the game ends: the file closed whole */
void portNetFeelEnd(void);
/* the setting's default in this build */
int portNetFeelDefault(void);
/* where the files are (made if missing); the newest one's path, "" none */
const char* portNetFeelFolder(void);
const char* portNetFeelNewest(void); /* (looks through the folder, what is still unwritten put there first: for a click) */
int portNetFeelAny(void);            /* there is one: for a page that asks each frame */

#ifdef __cplusplus
}
#endif

#endif
