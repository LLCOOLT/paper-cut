#ifndef PORT_GOLD_LOOK_H
#define PORT_GOLD_LOOK_H

/* Gold (GitHub discussion #15; port/src/common/gold_look_pc.c, port/settings/features/gold_look.cpp): the Switch
 * remake's gold look as a reward for completing the Journal. The remake gives a gold emblem badge for the three
 * Journal lists complete; worn,
 * Mario's paper turns gold. Here the same condition is the Gold Medal (port/include/port/postgame_extra.h's
 * portGoldMedal: every Tattle, every badge and every recipe on the file in play), and the look is the Wardrobe's
 * "Gold" row: whoever is played (Mario, or the Play as pick) in metallic gold paper, his own textures from the disc
 * repainted as they load (no pixels in the repository), in the field, in battle, in the paper forms, on the status
 * bar's face and on the Wardrobe's stage; and on the remake's model when the remake look draws him (the same
 * recipe on the remake's own textures). Only how things look: nothing the game reads changes. Online, the other
 * players see it on the character this player plays (an entry of the Wardrobe colours' message). */

#ifdef __cplusplus
extern "C" {
#endif

/* The Wardrobe's colour slot the look travels in (an index past every real slot, PORT_COSMETIC_*): its value is
 * the Play as pick (0 Mario .. 3 Bowser) who wears gold, -1 none. The remake's tint reads it from the same slot. */
#define PORT_GOLD_SLOT 63

/* Unlocked on the file in play (the Gold Medal); the setting "gold_look" (the device's, as the costumes are; worn
 * only on a file that has unlocked it); worn now (both); and set (saved). */
int portGoldLookUnlocked(void);
int portGoldLookChosen(void);
int portGoldLookOn(void);
void portGoldLookSet(int on);
/* Each game frame (portLooksFrame): the unlock said over the picture once ("Gold unlocked..."), and the tests'
 * $TTYD_GOLD_GRANT=1: every Tattle, badge and recipe set on the file once it is in play (achievements_pc.c's
 * portJournalGrantAll), so the condition turns true as a player's would. */
void portGoldLookFrame(void);
void portJournalGrantAll(void);
/* portGoldPaint below on a C caller's RGBA rows (the plane's and boat's paper, port/paper_sheets.h) */
void portGoldPaintRows(unsigned char* rgba, int w, int h);

#ifdef __cplusplus
}

#include <cstdint>
#include <vector>

/* The recipe (gold_look.cpp): an RGBA8 picture (w x h rows) repainted as metallic gold paper, its alpha kept: each
 * texel's lightness through a gold ramp, the ink lines a deep bronze, the paper's edges bevelled and lit from the top
 * left with a glint on the brightest; the drawing's detail (folds, the cap's M, the eyes) kept as shading. */
void portGoldPaint(std::vector<uint8_t>& rgba, int w, int h);
#endif

#endif
