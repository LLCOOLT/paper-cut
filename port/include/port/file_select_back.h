#ifndef PORT_FILE_SELECT_BACK_H
#define PORT_FILE_SELECT_BACK_H

/* Back to file select (port/src/aurora/file_select_back_aurora.c): from a game under way to the file select,
 * without the launcher (whose way back starts the program again). The Start menu's Quit tab has it
 * (pause_quit_aurora.c), with the same question and notes as Back to the launcher.
 *
 * The way there is Back to the launcher's (port/include/port/launcher_back.h), in this process: online play left
 * first (its "where now" window dropped), a replay's recording saved, then the game back to its title the
 * console's reset way (port/include/port/soft_reset.h: a battle's exit puts the field back, a mode ends as at a
 * Game Over and gives back what it lent, the map unloaded and every manager set up again). At the title, once the
 * memory card is idle and nothing is lent, the title goes on to the file select by itself, as its Play does
 * (title_menu_aurora.c), its wait before the buttons skipped. The window, the sound driver, the disc and every
 * cache (the remake look's, the models') stay as they are, so nothing loads again but the title and the files.
 *
 * Tests: $TTYD_FILE_SELECT_BACK_AT=<frame> asks at that retrace, as the Start menu's confirmed row does. */

#ifdef __cplusplus
extern "C" {
#endif

/* Asks for it (the Start menu, once confirmed); 1 also while one is under way. Refused (0, why in English) during
 * a replay's playback, on the second screen's copy of the Start menu, or while Back to the launcher is under way. */
int portFileSelectBackRequest(const char** why);
/* One is under way (the menu shows it). */
int portFileSelectBackBusy(void);
/* Between two of the game's frames (vi_aurora.c, beside portLauncherBackFrame): the steps. */
void portFileSelectBackFrame(void);
/* The title (title_menu_aurora.c, at "Press Start"): 1 once, when the files are owed; it goes on to them as Play. */
int portFileSelectBackTake(void);

#ifdef __cplusplus
}
#endif

#endif
