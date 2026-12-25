#ifndef PORT_PRACTICE_EDIT_H
#define PORT_PRACTICE_EDIT_H

/* The Practice tab's Items and Stats, taken further (port/src/common/practice_edit_pc.c; Discord suggestions
 * 0.7.1): the Crystal Star count, and badges and key items taken away again.
 *
 * Crystal Stars: the game keeps no count of its own. Star k (0 Diamond ... 6 the Crystal Star) is the key item
 * ITEM_DIAMOND_STAR + k and bit k+1 of the pouch's starPowersObtained (its Special move: Earth Tremor ... Supernova;
 * bit 0, Sweet Treat, comes with the Magical Map at Frankly's, not with a star), and max Star Power is 100 a Special
 * (pouchGetStarStone, src/event.c's story setup). The battle's Special list, the HUD's gauge, the Mario page's
 * moves and the crowd read those; nothing reads the story (GSW 0) for them, so the story is left as it is.
 * Every change marks the run (portPracticeTaint); none online or in a replay (portPracticeCanEdit). */

#ifdef __cplusplus
extern "C" {
#endif

/* Crystal Stars held, 0-7 (bits 1-7 of the Star Powers) */
int portPracticeCrystalStars(void);
/* Sets the count: going up, the first missing stars in the story's order are added; going down, the last held
 * are taken. Each star's key item and Special follow; with any star the Magical Map's Sweet Treat too; max Star
 * Power 100 a Special, Star Power clamped to it. Logged "[practice] crystal stars N: ..." */
void portPracticeSetCrystalStars(int count);

/* A list the page shows to remove from: kind 1 badges (the bag, slot for slot with the worn ones), 2 key items */
int portPracticeOwnedSlots(int kind);
int portPracticeOwned(int kind, int slot); /* the item there, 0 empty */
int portPracticeBadgeWornAt(int slot);
int portPracticeItemBp(int id);
/* Takes the badge or key item in that slot. A worn badge comes off first: BP back, max HP and FP worked out again
 * (in a battle, Mario's and the partner's counts at once). Boots, hammers and curses: Mario's levels follow the
 * ones left. A Crystal Star: its Special and Star Power go with it. NULL done, else an English refusal. Logged. */
const char* portPracticeRemoveOwned(int kind, int slot);
/* Give's Crystal Stars (Give's own checks made): the star with its Special and Star Power, as the story's own gift
 * brings them, never a second copy; 1 done, -1 not a Crystal Star (given as any item) */
int portPracticeGiveSpecial(int id);

/* The test scripts' practice give ID | practice remove ID (the page's Give and Remove for that item's first copy):
 * 1 done; "[practice] ..." lines */
int portPracticeEditScript(const char* what, const char* arg);

#ifdef __cplusplus
}
#endif

#endif
