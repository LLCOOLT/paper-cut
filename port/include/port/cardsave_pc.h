#ifndef PORT_CARDSAVE_PC_H
#define PORT_CARDSAVE_PC_H
/* Memory card saves on PC (src/manager/cardmgr.c). See docs/TECHNICAL.md,
 * "Card saves".
 *
 * Policy: the card file ("mariost_save_file", written by Aurora's CARD as a
 * Dolphin-compatible .gci) keeps the GameCube byte image: big-endian scalars,
 * the GameCube GlobalWork layout (0x13D8 bytes, 32-bit pointer slots written
 * as 0) and GameCube checksums (byte sums over the GameCube image). Saves can
 * be moved between Dolphin/GameCube and the PC port in both directions.
 *
 * The game keeps working on native CardSaveSlot/CardMetadata structs. cardmgr's
 * memcard_read/memcard_write go through a staging buffer:
 *   write: portCardWriteImage converts the native region to the card image;
 *   read:  portCardReadBegin hands out the staging buffer, portCardReadEnd
 *          (from readCallback) converts it into the caller's native buffer.
 * A slot whose GameCube checksums/size do not verify is converted with
 * checksums that fail the game's dataCheck, so corrupt saves stay rejected;
 * a valid one gets native checksums (byte sum over the native data) so
 * dataCheck accepts it unchanged.
 *
 * Regions are identified by card offset: [0, 0x2000) metadata, then 0x4000-byte
 * slots (4 main + 4 backup). Anything else is copied raw. */
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_CARD_META_SIZE 0x2000u
#define PORT_CARD_SLOT_SIZE 0x4000u
/* sizeof(CardSaveSlot.data) on GameCube */
#ifdef VERSION_G8ME01
#define PORT_CARD_GC_DATA_SIZE 0x2260u
#else
#define PORT_CARD_GC_DATA_SIZE 0x2140u
#endif

/* Native slot (CardSaveSlot) <-> card image (PORT_CARD_SLOT_SIZE bytes).
 * Return nonzero when the source checksums verified. */
int portCardSlotToImage(const void* nativeSlot, uint8_t* image);
int portCardSlotFromImage(const uint8_t* image, void* nativeSlot);
/* A slot whose checksum is right but whose numbers point past the game's tables (a save another player's game or a
 * replay's file brought): items, badges, partners, ranks, letters and shop badges out of range taken out or put in
 * range, in place. The number put right, 0 for every save the game or Paper Cut writes; -1 when the map's name can't
 * be one (the slot is then refused). portCardSlotFromImage calls it on every save read in. */
int portCardSlotMend(void* nativeSlot);
/* Native CardMetadata <-> card image (PORT_CARD_META_SIZE bytes). The layout
 * is the same; only the u16 options and the checksums swap. */
void portCardMetaToImage(const void* nativeMeta, uint8_t* image);
void portCardMetaFromImage(const uint8_t* image, void* nativeMeta);

/* cardmgr glue: returns the buffer to pass to CARDWriteAsync. */
void* portCardWriteImage(const void* native, int32_t length, int32_t offset);
/* Called before each of the game's card writes, when set (the save backups:
 * port/settings/features/saves.cpp). */
extern void (*gPortCardWillWrite)(void);
/* cardmgr glue: returns the buffer to pass to CARDReadAsync; the conversion
 * into 'native' happens in portCardReadEnd (call it from the read callback
 * with the CARD result). */
void* portCardReadBegin(void* native, int32_t length, int32_t offset);
void portCardReadEnd(int32_t result);
/* cardmgr glue, before each read: 1 when it only checks a slot's copies
 * (into the read buffer), so the slot's Paper Cut block isn't taken from it */
void portCardReadCheckOnly(int check);

/* Paper Cut's own block in each slot: text ("key=value" lines, NUL-ended) in
 * the part of the 0x4000-byte slot the game never fills nor checksums
 * (PORT_CARD_EXTRA_AT..+PORT_CARD_EXTRA_SIZE, after the GameCube data), so the
 * .gci stays the GameCube's and Dolphin's: they ignore it (a save written
 * there has none). It goes wherever the card file goes (online's setup
 * exchange, save transfer, backups): the save file's id and its own settings
 * (port/settings/features/save_files.cpp). Kept per slot here as the card is
 * read and written; slot 0-3. */
#define PORT_CARD_EXTRA_AT 0x3800u
#define PORT_CARD_EXTRA_SIZE 0x7F0u
#define PORT_CARD_EXTRA_MAGIC "pcx1\n"
const char* portCardSlotExtra(int slot); /* "" when none */
void portCardSlotExtraSet(int slot, const char* text);
/* The slot's save file id (the block's "id=" line) into out; "" (0) when it has none: an empty slot, a new
 * game not saved yet, a save from elsewhere not saved here yet, or no save files side (headless). A copy gets
 * an id of its own; a save keeps its file's. Returns its length. */
int portCardSlotId(int slot, char* out, int size);
/* the same of a block's text (NULL: none) */
int portCardBlockId(const char* block, char* out, int size);
/* The block from a slot image (NULL when it has none). */
const char* portCardImageExtra(const uint8_t* image);
/* The block kept for slot put into a slot image made from the game (portCardSnapshot: quick resume's and the
 * crash-safe snapshots), as a save's image has it: a Continue from one keeps the file's id and settings. */
void portCardImagePutExtra(int slot, uint8_t* image);
/* A slot image's block taken out (online: the host hand-off's save, which another player's game loads; the block
 * is this player's own, its file id, per-file settings, mod notes and relay names, never another game's) */
void portCardImageDropExtra(uint8_t* image);
/* cardmgr's calls: a save into slot (cardWrite), a copy (cardCopy), an erase,
 * a slot loaded into the game (cardCopy2Main) and a slot put in place
 * without the card (portCardLoadSlotImage: quick resume, warps, whose load
 * keeps the settings as they are). */
void portCardExtraSave(int slot);
/* that save is on the card whole, both copies (cardmgr.c): what its block has needn't be noted elsewhere any more */
void portCardExtraSaved(int slot);
extern void (*gPortCardExtraSaved)(int slot);
void portCardExtraCopy(int from, int to);
void portCardExtraErase(int slot);
void portCardExtraLoaded(int slot);
void portCardExtraKeepNext(int slot);
/* the next load of slot is quick resume's Continue: gPortCardExtraContinue's, not gPortCardExtraPlaying's */
void portCardExtraContinueNext(int slot);
/* The save files' side (save_files.cpp), each NULL until set: the block for
 * a save (old: the slot's block so far) or a copy into out; a slot's block as
 * its save is loaded; a main slot's image just before it is written. */
extern void (*gPortCardExtraForSave)(int slot, const char* old, int copy, char* out, int cap);
extern void (*gPortCardExtraApply)(int slot, const char* text);
/* a slot's block as its save is loaded with the settings kept as they are (quick resume's Continue, a warp):
 * which file is being played */
extern void (*gPortCardExtraPlaying)(int slot, const char* text);
/* ...as Continue loads it: the settings kept only while they are that file's */
extern void (*gPortCardExtraContinue)(int slot, const char* text);
/* The randomizer's side (ttyd_rando.cpp; NULL without it): the plan the file's seed names ("Plan your own") put after
 * everything else in a save's or a copy's block, whole or not at all, and kept on this device as a file is loaded.
 * Without it the file's places were all the disc's own on another device. from: the card's slot a copy was made of, -1
 * not one on the card */
extern void (*gPortCardPlanSave)(char* block, int cap, const char* old, int copy, int from);
extern void (*gPortCardPlanLoaded)(const char* block);
extern void (*gPortCardSlotWritten)(int slot, const uint8_t* image);
/* ...and the same for quick resume (resume_aurora.c: a real save of the file being played is Continue's newest
 * point until a snapshot comes after it); NULL in builds without it */
extern void (*gPortCardSlotSaved)(int slot, const uint8_t* image);
/* a game that was played as slot, kept in memory alone until now (coop_save_pc.c: left to play online), into the library
 * as a file of its own, its records with it; 1 it is there. NULL without the library (headless) */
extern int (*gPortCardKeepGame)(int slot, const uint8_t* image);

#ifdef __cplusplus
}
#endif
#endif
