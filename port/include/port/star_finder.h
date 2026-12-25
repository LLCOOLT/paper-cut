#ifndef PORT_STAR_FINDER_H
#define PORT_STAR_FINDER_H

/* Star Finder (port/src/common/star_finder_pc.c): a badge that chimes when Mario is near a Star Piece or Shine Sprite
 * of the room he hasn't found yet, the chime coming faster the closer he gets, as Paper Mario 64's finder badges
 * tell what is near. Worn (1 BP), in the field, with Mario's controls his: the nearest one not found within
 * RANGE (star_finder_pc.c) plays the game's own star twinkle (SFX_EVT_STARSTONE_SHINE1, louder as it nears) and
 * lights a small Star Piece or Shine Sprite picture over Mario's head with the game's glow, once a chime. Found,
 * it is silent at once.
 *
 * Which ones and where: the collectible tracker's list (gameplus2_pc.c kCollectibles, by each one's GSWF flag),
 * placed by tools/port/gen_star_finder_spots.py from the rooms' own scripts (star_finder_spots.inc: the item on
 * the ground, in a bush or tree, under a spin panel; a Shine Sprite's block). Six are a scene's gift (a prize, a
 * shelf, a drawer, the Excess Express's waitress, galley pot and autograph) with no place of their own: those never
 * chime. In the randomizer and an Archipelago seed the flags are the places' own, so it chimes at the real
 * locations whatever they now hold, until each one is checked.
 *
 * Where it comes from: Dazzle in Rogueport's underground gives it free, one a file (his 15 badges take every Star
 * Piece the game has: a price would leave one of them out of reach; his list needs a Star Piece in Mario's pocket
 * to open, as for all he has), in an Archipelago seed beside his next reward. Its switch: "star_finder"
 * (Extras > New badges and dishes, on by default): off, Dazzle doesn't offer it and a badge worn is silent. Not
 * offered online or in a replay (the badge is a Paper Cut item: it never crosses), but one worn chimes there too:
 * the chime and picture are this game's own, never its state.
 *
 * Tests: $TTYD_STAR_FINDER=wear puts one on (the file's first field frame); logs "[star finder] ...". */

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_BADGE_STAR_FINDER 0x16D /* after Nostalgic Tunes (port/nostalgic.h), before the badge maker's */

/* the switch is on (Extras > New badges and dishes, "Star Finder") */
int portStarFinderOn(void);
/* the badge is worn now, with its switch on */
int portStarFinderWorn(void);
/* Dazzle offers it now: the switch on, not owned yet, not online or in a replay */
int portStarFinderOffered(void);
/* its name and description (English: battlex_pc.c portItemName / portItemDescription) */
const char* portStarFinderName(void);
const char* portStarFinderDescription(void);
/* its item table entry (battlex_pc.c portItemsInit) */
void portStarFinderFill(void);
/* once a game frame: $TTYD_STAR_FINDER's test, the chime and its picture */
void portStarFinderFrame(void);
/* Its icon of its own, PORT_ICON_STAR_FINDER: Heart Finder's frame (portStarFinderIconBin: that badge's icon id; any
 * other id as it is), its picture Heart Finder's with its colours turned to a Star Piece's gold (portStarFinderIcon,
 * from the game's own texture of it, gameTex fmt w x h: a w x h GX RGBA8 texture; NULL another id or a format it
 * can't read) */
#define PORT_ICON_STAR_FINDER 0x7E71
unsigned portStarFinderIconBin(unsigned iconId);
const void* portStarFinderIcon(unsigned iconId, const void* gameTex, int gameFmt, int gameW, int gameH, int* w, int* h);

#ifdef __cplusplus
}
#endif

#endif
