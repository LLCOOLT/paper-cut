#ifndef PORT_GOLD_BUMP_H
#define PORT_GOLD_BUMP_H

/* The golden Whacka Bump: beating Whacka at the bottom of the Pit of 100 Trials (port/src/aurora/pit_whacka_aurora.c)
 * once, as in the remake, where it is a key item that does nothing: a keepsake.
 *
 * With the player's own remake linked, the first win hands it over in the game's "You got ...!" window and it stands
 * in the Important Things from then on, with the remake's picture, name and description, read on the device in the
 * game's text language. With none linked nothing goes in the bag. Either way the win's trophy in Mario's house, on the
 * table before the shelf (trophy_shelf_aurora.c), is a golden one: the remake's picture, or the disc's own Whacka Bump turned gold.
 *
 * It is never in the pouch or the save. PORT_GSWF_PG_WHACKA_BEATEN, the win itself, says the file has it, and the
 * Important Things' page draws one entry more (win_item.c winMakeSkipList). So a file that won before this gets it, one
 * opened with the remake unlinked, in an older Paper Cut or on a GameCube has nothing to misread, linking again
 * brings it back, and nothing that counts key items sees it. The id below is only its row in itemDataTable (the
 * window and the page draw from it); mario_pouch.c pouchGetItem takes it and stores nothing.
 *
 * Logs "[gold bump] ...". */

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_ITEM_GOLD_BUMP 0x16E /* after Star Finder (port/star_finder.h), before the badge maker's */
#define PORT_ICON_GOLD_BUMP 0x7E72

/* its row in the item table (portItemsInit); the disc's Whacka Bump's words until the remake's are read */
void portGoldBumpFill(void);
/* the linked remake's words for it are read, the messages of these tags (gold_bump_aurora.c): it can be given and
 * shown; NULLs: not linked */
void portGoldBumpSetLinked(const char* nameTag, const char* descTag);
void portGoldBumpKeep(void); /* each frame: a save state from before the link takes them out of its row */
int portGoldBumpLinked(void);
/* this file has it to show: Whacka beaten in the Pit, the remake linked */
int portGoldBumpOwned(void);

/* Its icon: the disc's Whacka Bump's frame (portGoldBumpIconBin: that icon's id; any other id as it is), its picture
 * the remake's, else the frame's own texture in gold (portGoldBumpIcon, gold_bump_aurora.c: GX RGBA8 tiles, w x h;
 * NULL for any other id) */
unsigned portGoldBumpIconBin(unsigned iconId);
const void* portGoldBumpIcon(unsigned iconId, const void* gameTex, int gameFmt, int gameW, int gameH, int* w, int* h);

/* each frame (gold_bump_aurora.c) */
void portGoldBumpFrame(void);
/* port/settings/features/gold_bump.cpp: the linked remake's picture read and kept (1; 0 none can be read: the gold one
 * is drawn), and that picture placed as the game's icon is (game: RGBA rows, gw x gh) into out (RGBA rows, at most
 * outMax bytes), its size in w and h; 0 when there is none */
int portGoldBumpReadPicture(void);
int portGoldBumpFitPicture(const unsigned char* game, int gw, int gh, unsigned char* out, int outMax, int* w, int* h);

#ifdef __cplusplus
}
#endif

#endif
