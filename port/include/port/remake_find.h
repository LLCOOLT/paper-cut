#ifndef PORT_REMAKE_FIND_H
#define PORT_REMAKE_FIND_H

/* The remake's extracted files left where Paper Cut finds them by itself, with no folder picked
 * (port/src/common/remake_find_pc.c). Plain C, no game types: tests/port/ios_pick_test.c checks it on made-up folders.
 *
 * On iPhone and iPad the player copies the dump into Paper Cut's folder in the Files app (the app's Documents, beside
 * the disc images; issue 143): Documents/romfs, Documents/<any name> holding the romfs, or a romfs under any other
 * name, all work. remake_music_pc.c looks there when nothing is picked, after <user>/remake_music. */

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 1: dir is the remake's romfs root: data/data_ui.elf.zst in it (a file every copy has, the base game's and the
 * 1.0.1 update merged in alike), or its sound, ui, character and map folders all four */
int portRemakeIsRomfs(const char* dir);

/* The romfs in dir's own folders, one level down: a folder that is the romfs (Documents/romfs, or a romfs renamed),
 * else one holding it (Documents/<name>/romfs); the first by name when there are several. Never deeper, never dir
 * itself (Documents is no romfs). 1 with its path in out; 0 none. */
int portRemakeFindIn(const char* dir, char* out, size_t size);

#ifdef __cplusplus
}
#endif

#endif
