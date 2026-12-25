#ifndef PORT_CALM_H
#define PORT_CALM_H

/* Calm menus: Less flashing (less_flashing, Settings > Accessibility > Seeing; its effect dimming is in rules_pc.c). The
 * launcher then opens at once (no curtains, nothing popping up), its pages change with no sheet turning, and its stage
 * stands still; the Start menu's pages and tabs change in one frame, and no menu's, list's or map's marks blink.
 * The system's own switch for less motion (Android's Remove animations, iOS's and macOS's Reduce Motion, Windows'
 * Animation effects) stills the launcher's stage alone (launcher_stage.cpp's launcherStageStill), as before there was
 * this: only a player who asked for it here has the menus changed. */

#ifdef __cplusplus
extern "C" {
#endif

/* rules_pc.c: 1 while the menus are calm */
int portCalm(void);

#ifdef __cplusplus
}
#endif

#endif
