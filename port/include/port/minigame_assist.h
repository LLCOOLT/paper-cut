#ifndef PORT_MINIGAME_ASSIST_H
#define PORT_MINIGAME_ASSIST_H

/* Minigame assists (port/src/common/minigame_assist_pc.c; the rows: port/settings/features/minigame_assists.cpp):
 * the button-heavy minigames slowed, each with its own choice (100% off, 90% .. 50%), as the
 * Accessibility tab's Game speed slows the whole game (speed_aurora.c: the game's clock and its frames both, so
 * a minigame plays exactly as at full speed, only later, its own timers too):
 *   - "minigame_parlor_speed": the Pianta Parlor's four games (yuu_00 .. yuu_03: Plane, Boat, Tube, Paper);
 *   - "minigame_dance_speed": Peach's dance with TEC's hologram (aji_17: from the dance's start, before its first
 *     prompt, to its last step; TEC's results and talk at the game's speed, a retry slowed again);
 *   - "minigame_bowser_speed": Bowser's side-scrolling stages (kpa_02 .. kpa_06, their pause screen and a retry
 *     too; not the castle's rooms or the scene after stage 3).
 * Game speed's slower pick wins where both apply. Never online (both games keep one pace) nor in a Paper Cut
 * mode (portModeLending: their boards and records are kept at the game's own speed). The Pianta Parlor's own
 * record board is kept as ever: the games' rules and counts are the same. Tests: "[minigame] <which> at <n>%",
 * "[minigame] back to full speed". */

#ifdef __cplusplus
extern "C" {
#endif

enum {
    PORT_MINIGAME_NONE = 0,
    PORT_MINIGAME_PARLOR = 1,
    PORT_MINIGAME_DANCE = 2,
    PORT_MINIGAME_BOWSER = 3,
};

/* speed_aurora.c, each frame: the speed (percent, 100: none) the minigame running now asks for */
int portMinigameSpeedPct(void);
/* a minigame's own code: it starts (aji_17.c's port_dance_cue: Peach's dance, each try) and is over (its last
   step, before TEC's results) */
void portMinigameMark(int which);
void portMinigameEnd(int which);

#ifdef __cplusplus
}
#endif

#endif
