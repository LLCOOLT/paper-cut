#ifndef PORT_MODE_HOLDS_H
#define PORT_MODE_HOLDS_H

/* Everything that can hold the game: that lends or replaces the file's pouch, its story or its flags, or keeps a run
 * of its own the game's memory knows nothing of. One table (port/src/aurora/mode_holds_aurora.c), read by
 *
 * - portModeLending (port/mode_lending.h): nothing of the file is saved while something is lent;
 * - the states: a save state, a retry point, rewind (port/play_mark.h has the rule). A holder whose own notes are
 *   outside the state (the mode's, in port/src/aurora) lets none be made in it, but the kinds its row names, and none
 *   made before it be loaded into it; one whose notes are in the state (a special place's visit) needs no rule;
 * - the ends: whatever still holds at the title, at a Game Over, or as another file is loaded over the field, is
 *   ended here, the way its own end does it.
 *
 * A new mode that keeps a pouch, words or flags aside: a row here. tools/port/mode_holds_lint.py (ctest
 * mode_holds_lint) finds one without. Aurora builds only: the modes are. */
#include "port/mode_lending.h"
#include "port/play_mark.h"

#ifdef __cplusplus
extern "C" {
#endif

/* A state of this kind (PORT_STATE_*) may be made or put back now; why (English, a constant) when not. */
int portModeHoldsMay(int kind, const char** why);
/* Something holds the game now whose notes no state has. */
int portModeHeld(void);
/* The mark for a state made now. */
PortPlayMark portModeMark(void);
/* Each frame, after the modes' own (modes_aurora.c's frame hook). */
void portModeHoldsFrame(void);
/* A file is about to be loaded over the game (seq_load.c portContinueGame): what holds it ends first, so it can't put
 * the old file's things into the new one later. */
void portModeHoldsFileGoes(void);

/* --- the holders' ends (the file they held is gone, or about to be): their notes let go, no way back walked. Each is
 * nothing when that holder doesn't hold. --- */
int portBossModesLending(void); /* modes_aurora.c: the boss rush, the endless Glitz Pit, a refight */
void portBossModesFileGone(void);
void portRaidFileGone(void);
void portDojoFileGone(void);
void portPuzzleFileGone(void);
void portVersusFileGone(void);
void portRogueFileGone(void);
void portPit1000FileGone(void);
void portGlitzCareerFileGone(void);
void portLevelFileGone(void);
void portCourseFileGone(void);
void portFieldTrialFileGone(void);
void portTowerFileGone(void);
void portPitCoopFileGone(void);
void portRemixDraftGone(void);
void portExhibitionFileGone(void);
void portFieldStudyFileGone(void);

#ifdef __cplusplus
}
#endif

#endif
