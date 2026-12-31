#ifndef PORT_DISC_FILE_CHECK_H
#define PORT_DISC_FILE_CHECK_H

/* Can the game read this file? A model, texture or map file of a mod is decoded once on a copy, with the game's own
 * decoders, before the game is given it (port/mods/mods.cpp, portModsPathAlias): one they would stop the game for (cut
 * short, empty, or not such a file at all) is left out, and the disc's own is read. What they mend and go on with is
 * good here too, as it was. */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 1 when the file at this disc path is of a kind that is checked: a/ (models, and their textures "-"; not a name with a
 * dot, as the tables a/ag2tg.bin and a/vivian.bin have), *.tpl, and a map's d, t and c. Any case, with or without "/" or
 * "./" before it. */
int portDiscFileChecked(const char* path);
/* 1 when the game gets over an empty file there: its texts (msg/) and sounds (sound/). Everything else it reads whole and
 * looks into at once, its tables too (an empty a/ag2tg.bin ended it at the first model). */
int portDiscFileMayBeEmpty(const char* path);
/* 1 when the game can read it (and for any other kind); 0 with the reason in why. bytes isn't changed. */
int portDiscFileCheck(const char* path, const void* bytes, uint32_t size, char* why, size_t whySize);

#ifdef __cplusplus
}
#endif

#endif
