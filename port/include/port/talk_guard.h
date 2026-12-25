#ifndef PORT_TALK_GUARD_H
#define PORT_TALK_GUARD_H
/* One conversation at a time (the field's A on a person): Mario stays locked from the A that starts it until its
 * event has truly ended, a talk lost its lock (anything else's key-on) is re-locked, and the A that closes the last
 * line cannot start another talk at once (a short cooldown, as the game's own text window's close). */
#ifdef __cplusplus
extern "C" {
#endif
void portTalkTick(void);              /* once a frame in the field's talk check (mode 1) */
int portTalkCooling(void);            /* 1: a talk ended a moment ago, no new one starts yet */
void portTalkStarted(const char* who); /* a talk's first frame (its lock taken) */
void portTalkInBattle(void);          /* each frame a battle started from the talk runs (the talk waits) */
void portTalkRunning(void);           /* each frame the talk's event runs: the lock held */
void portTalkEnded(void);             /* the talk's event is over (its lock given back) */
#ifdef __cplusplus
}
#endif
#endif
