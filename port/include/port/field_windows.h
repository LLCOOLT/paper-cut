#ifndef PORT_FIELD_WINDOWS_H
#define PORT_FIELD_WINDOWS_H

/* The port's own windows that make the field wait: a paper note, an options card, the recap, a quiz. Each takes the
 * game's lock (marioStSystemLevel, marioKeyOff, the NPCs stopped, the HUD out of the way) and notes "I hold it" in a
 * static of its own, which no state keeps (CMakeLists.txt, TTYD_SNAPSHOT_SECTION). A state taken meanwhile brought the
 * lock back with nobody to give it back: the field stood still for good.
 *
 * So the player's states (a save state, a quick state, the practice library's, rewind's) are not made while one is up
 * (savestate_aurora.c), and the retry point waits for its end. One table (port/src/aurora/field_windows_aurora.c).
 * A new window that takes a lock: a row there, or its file in the state's sections. tools/port/field_windows_lint.py
 * (ctest field_windows_lint) finds one without. Aurora builds only: the states are. */

#ifdef __cplusplus
extern "C" {
#endif

int portFieldWindowHolds(void);

/* --- each window's own word: it holds the field now --- */
int portAskCardHolds(void);
int portNotesHolds(void);
int portStoryRecapHolds(void);
int portResultsHolds(void);
int portPouHolds(void);
int portCurtainCardHolds(void);
int portCardsHolds(void);
int portQuizHolds(void);
int portQuizShowHolds(void);
int portWhatsNewHolds(void);
int portOnlineEndHolds(void);
int portOnlineJoinHolds(void);
int portMapEditsHolds(void);

#ifdef __cplusplus
}
#endif

#endif
