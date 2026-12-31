#ifndef PORT_REMAKE_FX_BREAK_H
#define PORT_REMAKE_FX_BREAK_H
/* Remake menus and windows: the bingo banner (src/effect/eff_break.c, the battle's break slot: BINGO!) in the remake's
 * own motion (its battle layout, read at run time): each letter a piece of its own there too, shown whole, dropped by
 * the layout's BINGO bone in its in animation (its fall and bounce) when the game's letter drops, one after another,
 * and lifted away by its out animation; where the game slides each letter's picture
 * into its own box one after another. The letters are the remake set's; the banner's times stay the game's.
 * port/src/common/remake_fx_break_pc.c. Only with the remake's menus and windows on and the layout there;
 * TTYD_REMAKE_GC_BINGO (anything but "0") keeps the game's motion. */

#ifdef __cplusplus
extern "C" {
#endif

/* each frame, for letter i (from 1) after the game's own step: its state into *mark (the work's unread counter) */
void portRemakeFxBreakTick(int i, int state, int* mark);
/* a letter as the remake moves it, its mark: its picture's offset in its box (0 all
 * of it shown) and its drop (*dy, 2D units, added to its place); 0 the game's */
int portRemakeFxBreakLetter(int mark, float scale, float* offsetY, float* dy);
/* the action command's hint box (src/battle/battle_ac_help.c) as the remake's help balloon comes and goes, frame frames
 * after it came (out 0) or left (out 1): its size (*scale) and its words' (*text 0-1); 0 over, or the game's way */
int portRemakeHelpPop(int out, int frame, float* scale, float* text);

#ifdef __cplusplus
}
#endif

#endif
