#ifndef PORT_SAVE_CONVERT_H
#define PORT_SAVE_CONVERT_H
/* A save file (.gci, the GameCube card image: port/include/port/cardsave_pc.h)
 * of one release in another's layout (port/src/common/save_convert_pc.c), for
 * the settings page's "Saves" tab. US and PAL saves are the same but for the
 * game code; JP's Pianta Parlor records are four rows, not eight (0x120 bytes
 * less), and its slots say version "009", not "010". */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The release a .gci is from ('J', 'E' or 'P', its game code's last letter),
 * or 0 when it isn't a save of this game (that includes any size but the
 * game's own, 0x40 + 0x2000 + 8 * 0x4000 bytes: 17 blocks). */
char portSaveRelease(const uint8_t* gci, size_t size);

/* Writes gci as a save of release to ('J', 'E' or 'P') into out (size bytes,
 * not gci itself). Slots that don't verify stay unreadable. Paper Cut's block
 * (cardsave_pc.h) goes with each, but for its id (the copy is a file of its
 * own), its run and its relay. A file with a randomizer is left out, its slot
 * empty: the seed's places are its own release's, and without the seed the
 * things it moved are nowhere. Returns the number of files converted (0 to 4, a
 * file and its backup being one; empty ones don't count), -1 when gci isn't a
 * save of this game. */
int portSaveConvert(const uint8_t* gci, size_t size, char to, uint8_t* out);
/* The files (bit 0-3) of gci played with a randomizer: the built-in one, Paper Cut's open world, Archipelago's. */
int portSaveRandomized(const uint8_t* gci, size_t size);

/* File k (0-3) of gci, its slot or its backup: a save, none (an empty or erased file, which the game writes with a mark, a
 * version and checksums of its own, or one never written; no save file at all), or one neither copy of which verifies. */
enum { PORT_SAVE_FILE_EMPTY, PORT_SAVE_FILE_THERE, PORT_SAVE_FILE_DAMAGED };
int portSaveFileKind(const uint8_t* gci, size_t size, int k);

/* The .gci's name for a release: "01-G8MJ-mariost_save_file.gci". */
void portSaveFileName(char release, char* out, size_t cap);

/* A copy for Dolphin or a GameCube: the GameCube game reads Paper Cut's own
 * items (the badge set's, the badge maker's, Zess T.'s new dishes: ids past
 * its item table, port/include/port/battlex.h) past the end of its table. In
 * gci (size bytes, changed in place) every slot that verifies has them sold
 * at the price a shop pays, the coins added (up to 999); a worn one taken off
 * and the HP, FP and BP worked out again as the game does. Returns how many
 * were sold (coins, when not NULL: what they paid), -1 when gci isn't a save
 * of this game. */
int portSaveDolphinSafe(uint8_t* gci, size_t size, int* coins);
/* 1 when a slot of gci holds one of Paper Cut's own items, or HP, FP or BP past the GameCube's caps (Higher
 * stat caps: held at 200, 200 and 99 in the copy, worn badges past the BP taken off). */
int portSaveHasPortItems(const uint8_t* gci, size_t size);

#ifdef __cplusplus
}
#endif
#endif
