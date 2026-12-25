/* What holds the game's thread still while it plays (port/src/common/game_wait_pc.c): a file synced to the disk
 * there, the game's memory copied for a save state or put back. On a phone each can be a freeze the player sees
 * (playtest 2: 0.3 s at every battle's start and end). One of 100 ms or more is logged as it happens; with
 * $TTYD_WAIT_LOG=1 each one is, and as the sequence changes (the field, a battle, a room change) what the last one
 * had: "[wait] sequence 4 -> 2: 0 flushes and 0 of new files (0 ms), 1 states held (longest 9 ms)", for tests/port/testpass/battle_no_hitch.json.
 * $TTYD_SLOW_FLUSH=<ms>: in the field and in battle every sync takes that much longer, on any thread, as a slow card's would: one on the game's
 * thread then shows on a PC too. */
#ifndef PORT_GAME_WAIT_H
#define PORT_GAME_WAIT_H

#ifdef __cplusplus
extern "C" {
#endif

/* (FLUSH_NEW: a file that wasn't there yet, a record's first write with its backup: once a file) */
enum { PORT_WAIT_FLUSH, PORT_WAIT_FLUSH_NEW, PORT_WAIT_STATE_SAVE, PORT_WAIT_STATE_LOAD };

/* around the wait, on any thread (only the game's is counted); what: a file's path or a few words */
unsigned long long portGameWaitBegin(void);
void portGameWaitEnd(unsigned long long begun, int kind, const char* what);
/* each frame (portTraceFrame) */
void portGameWaitFrame(void);

#ifdef __cplusplus
}
#endif

#endif
