#ifndef PORT_SAVE_FILES_H
#define PORT_SAVE_FILES_H
/* Unlimited save files (port/settings/features/save_files.cpp): every save
 * the game writes is also kept in a library of named files, beside the
 * memory card's four, each with a thumbnail of where it was saved; any of
 * them goes back into one of the card's files to be played. The card stays
 * the GameCube's (Dolphin's) .gci. What a slot image says about its save
 * (port/src/common/save_info_pc.c), from the GameCube image itself: */
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PortSaveInfo {
    int valid;          /* a save (not empty, not broken) */
    char name[64];      /* the file's player name, UTF-8 */
    char map[16];       /* the map it was saved on ("gor_01") */
    int story;          /* GSW 0 */
    int chapter;        /* 0 the prologue, 1-8, 9 after the end */
    int level;          /* Mario's level */
    int stars;          /* Crystal Stars (star powers) obtained */
    long long seconds;  /* play time */
    long long saveTime; /* OSTime of the save, in seconds since 2000-01-01 */
    int saveCount;
    unsigned partners;  /* bit n: partner n (PartyId) has joined */
    int luigiTalk;      /* Luigi's first talk at the inn done (his stories begun) */
} PortSaveInfo;

/* After each settings.txt write (settings_aurora.c): a setting kept per save file, changed while a loaded file is
 * played, is kept for that file until its next save (a load sets it over the file's own). */
void portSaveFilesSettingsWritten(void);
/* 1 while an upgrade step changes settings.txt's settings (enhancement_presets.cpp), then 0: not a player's change */
void portSaveFilesUpgrading(int on);

/* Settings put in place of the player's for a while, his own kept in a file: a daily seed's (daily.cpp), the original
 * game's (console_accurate.cpp). Which file's those kept are, asked as they are kept (its id, "" not known) */
const char* portSaveFilesSettingsOf(void);
/* ... the ones in place are the day's from here on: no file's (a file saved meanwhile keeps its own). 0: that couldn't be
 * noted (a full disk, the note held by another program): they mustn't be put in place */
int portSaveFilesSettingsDay(void);
/* ... and they are put back: Begin (of: whose they were), then each kept one set, only the ones that are no file's
 * (portSaveFilesPerFile 0) when it says 0: another file is played now, which has its own again. Then portSettingsSave,
 * and End: 1 when settings.txt has them (else the kept ones stay kept). Not a player's change of the file played */
int portSaveFilesPutBackBegin(const char* of, int day);
int portSaveFilesPerFile(const char* key);
int portSaveFilesPutBackEnd(void);

/* The settings kept with each save file, one by one (NULL past the last, or while Settings per save file is off):
 * their rows' notes say so (settings_ui.cpp). */
const char* portSaveFilesPerFileKeyAt(int i);

/* A save file's own run (port/settings/features/save_files.cpp): a file
 * keeps the built-in randomizer's game and the Archipelago seed file it was started with, and loading it in a start
 * that applied others starts the game again for it, through <library>/next_run.txt. At start, before either
 * applies (ttyd_ap.cpp's portApInit): that file read and dropped, this start's randomizer made the file's, and the
 * file asked to load at the title. */
void portSaveFilesRunBoot(void);
/* ...this start's Archipelago seed file for that file ("" none), or NULL: the settings' own */
const char* portSaveFilesRunApSeed(void);
/* The one question (decision 5): 1 while it waits (the randomizer was on at the first start after 0.6.0 and no file
 * from before has been named); answered with the card's file 0-3 (its id: that file keeps the randomizer the
 * switch has, the switch turns off for new files) or -1 (none of them). Answer: 0 when that file has no id. */
int portSaveFilesRandoAsking(void);
int portSaveFilesRandoAnswer(int file);

/* The furthest of the card's four files, from the card file itself (the title, before the game reads the card): the
 * highest GSW 0, the partners any file has had join (bit n: PartyId n) and whether any has begun Luigi's stories.
 * 0 when no file is saved (all set to 0). (save_files.cpp) */
int portSaveFilesFurthest(int* story, unsigned* partners, int* luigiTalk);
/* The card's file saved last (the newest save time), from the card file itself: its slot 0-3 and its info, or -1
 * (out zeroed) when no file is saved. (save_files.cpp; the title's cast, port/src/aurora/title_cast_aurora.c) */
int portSaveFilesLatest(PortSaveInfo* out);

/* Which save a slot's image holds, in a word ("<save time>:<save count>", "0:0" none), and the same of file slot of
 * gameId's memory card, from the card file itself: what quick resume compares (resume_aurora.c); "" when it can't be told:
 * another program holds the card's file, or there was no memory to read it with (never an exception: C calls it).
 * (save_files.cpp) */
#define PORT_SAVE_STAMP_MAX 40
void portSaveStamp(const uint8_t* image, char* out);
void portSaveCardStamp(const char* gameId, int slot, char* out);
/* 0: that slot's file and the quick resume save at resume are known to be two files (their ids differ). */
int portSaveCardSameFile(const char* gameId, int slot, const char* resume);
/* 1: that slot's save is the one the play in the quick resume save at resume was last saved as (its snapshot counts on
 * from it, and is no older), as far as the two tell; or either isn't there */
int portSaveCardBefore(const char* gameId, int slot, const char* resume);
/* this game's card file */
const char* portSaveCardPath(void);
/* this game's card file's slot (0-3), its whole copy, into image (PORT_CARD_SLOT_SIZE bytes): 1 a save, 0 none, -1 the
 * card file can't be read */
int portSaveCardImage(int slot, uint8_t* image);
/* the record of that name each save in Save files has kept there (its slot/ folder), until look says 1; 1 when it did */
int portSaveKeptRecords(const char* name, int (*look)(void* me, const char* path), void* me);

/* The items in the storage of the save Save files has under that id: this device's own last save of the file (its count).
 * -1: none under it, no save of it was made here. -2: not known (Keep every save file off, an id that is none) */
int portSaveKeptStored(const char* id, short* ids, int max);
/* ... that save's slot image (PORT_CARD_SLOT_SIZE bytes): 1, or 0 when there is none or it isn't known */
int portSaveKeptImage(const char* id, uint8_t* image);
/* ... of a slot's GameCube image; -1: no save */
int portSaveImageStored(const uint8_t* image, short* ids, int max);
/* ... and its first saved flags (GSWF, 32 a word); 0: no save */
int portSaveImageFlags(const uint8_t* image, uint32_t* words, int count);

/* a whole backup's library goes into this one (save_manager.cpp): 1 before, 0 after (its lists are read again) */
void portSaveFilesMerging(int on);

/* Reads a slot's GameCube image (PORT_CARD_SLOT_SIZE bytes); returns info->valid. */
int portSaveImageInfo(const uint8_t* image, PortSaveInfo* info);

#ifdef __cplusplus
}
#endif
#endif
