#ifndef PORT_CALLS_H
#define PORT_CALLS_H
/* "Come to me", "Call everyone" and "Go to" in the host's adventure (port/src/common/statesync_call_pc.inc). The one called
 * says yes or not now on a small card (port/field_ask.h) and lands beside the caller at the next calm moment, in the same
 * room only; the host's game places them. Its switch: PORT_ONL_CALL (port/online_switch.h). */
#ifdef __cplusplus
extern "C" {
#endif

enum { PORT_CALL_COME = 1, PORT_CALL_EVERYONE, PORT_CALL_GO_TO };

int portCallTakes(int player); /* that player's game takes calls (this game's own: the switch) */
int portCallOn(void); /* the switch, and a room playing one adventure together */
/* can this player do it now (player: whom; 0 for everyone)? 1; 0 and why (English), NULL when there's nothing to offer */
int portCallCan(int kind, int player, const char** why);
int portCallSend(int kind, int player, const char** why);

#ifdef __cplusplus
}
#endif
#endif
