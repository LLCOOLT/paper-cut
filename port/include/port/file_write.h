/* A player's file written whole or not at all (port/src/common/file_write_pc.c). A file rewritten in place
 * (truncated, then written line by line) is left empty or cut short when the process dies half way: a phone's
 * OS killing the app in the background, a flat battery, a crash on another thread. These write to
 * <path>.tmp and rename it over <path> once it is all there, so the old file stays until the new one is
 * whole, synced to the disk first (the C side of port/settings/file_util.h portfile::writeAll). Paths are
 * UTF-8 on every system (port/file_pc.h's calls):
 *
 *     FILE* f = portFileWriteOpen(path, "w");
 *     if (f != NULL) {
 *         fprintf(f, ...);
 *         portFileWriteClose(f, path);
 *     }
 */
#pragma once

#include <stdio.h>

struct SDL_IOStream;

#ifdef __cplusplus
extern "C" {
#endif

/* <path>.tmp opened for writing (mode "w" or "wb"); NULL when it can't be */
FILE* portFileWriteOpen(const char* path, const char* mode);

/* f (from portFileWriteOpen(path, ...)) closed and put in place over path: 1; 0 when a write, the close or
   the rename failed (the old file then stays as it was, and the .tmp is removed) */
int portFileWriteClose(FILE* f, const char* path);

/* the same, not synced to the disk: for small records written often on the game thread (the stats, every
   ten seconds of play), where a physical flush each time would hitch the frame on a slow disk or a phone's
   flash. The rename still keeps the file whole against a crash; only a power cut can lose the last write. */
int portFileWriteCloseQuick(FILE* f, const char* path);

/* the same as portFileWriteClose, its sync and rename left to the writer thread (port/bg_write.h): for small records
   made while the game plays (a battle's notes), never read back from the disk in the same run. The old file stays
   until the new one is on the disk. 1: handed over */
int portFileWriteCloseLater(FILE* f, const char* path);

/* A file the game reads whole once and writes back whole from what it then has in memory (a record, a profile, the bests),
   opened to be read (mode "r" or "rb"). *read becomes 1, and NULL then means that there is none. One that is there but
   can't be read now (another program holds it: a backup, a virus scanner; a cloud folder's file that isn't on this
   device) is not an empty one: NULL and *read 0. It is asked for again when it is next wanted (once a second at most
   goes to the disk), and until it has been read none of the calls above puts anything over it (they answer 0). A file read
   by a plain call and written back whole is refused by tools/port/whole_file_lint.py (ctest). */
FILE* portKeptOpen(const char* path, const char* mode, int* read);
/* path is such a file: there, and not read yet */
int portKeptHeld(const char* path);
/* ... no more: moved away on purpose, a new one begins */
void portKeptForget(const char* path);
/* f (from portFileWriteOpen(path, ...)) dropped, path as it was */
void portFileWriteDrop(FILE* f, const char* path);

/* the whole of data written to path the same way: 1 when it is there */
int portFileWriteAll(const char* path, const void* data, size_t size);

/* the same through SDL's file calls, for a path SDL_LoadFile reads back (UTF-8 on Windows too): the
   Aurora backend's (port/src/aurora/file_write_aurora.c) */
int portFileWriteAllSdl(const char* path, const void* data, size_t size);

/* the same, not synced to the disk: only for a file the program can make again AND whose reader tells a damaged one
   (a power cut may leave it cut short, or its whole length with zeros in it), as the art cache's
   (port/src/aurora/art_recipes_aurora.c): a first start writes hundreds of those before its first frame. Never a
   player's own file */
int portFileWriteAllSdlQuick(const char* path, const void* data, size_t size);

/* what was written to io (SDL_IOFromFile) on the disk itself, before its close and the rename over a player's file:
   without it a power cut just after the rename can leave an empty file there. 1 done, or nothing to sync */
int portFileSyncSdl(struct SDL_IOStream* io);

/* from copied over to whole or not at all, through SDL's file calls: to <to>.tmp (SDL_CopyFile, its size checked
   against from's), then renamed over to. 1 done; 0 and to as it was (SDL_CopyFile alone writes to in place: a full
   disk left it cut short). The Aurora backend's (port/src/aurora/file_write_aurora.c) */
int portFileCopyWholeSdl(const char* from, const char* to);

#ifdef __cplusplus
}
#endif
