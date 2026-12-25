#ifndef PORT_MUSIC_NAMES_H
#define PORT_MUSIC_NAMES_H

/* Readable names for the game's music tracks (port/src/common/music_names_pc.c): a file in the music folder or a
 * mod's music/ folder may be named petalburg.ogg instead of BGM_STG1_NOK1.ogg. Paper Cut's own names, plain words
 * for where a track plays, kept as they are once published (renaming one renames the player's file);
 * docs/MUSIC_TRACKS.md lists them beside the game's names (tools/port/gen_music_tracks.py writes it from this table
 * and the game's own track list). Pure C, no game state. */

#ifdef __cplusplus
extern "C" {
#endif

/* The game's track name (BGM_STG1_NOK1) a readable name is for (any case, '-', '_' and ' ' alike), or NULL */
const char* portMusicNameTrack(const char* readable);
/* A track's readable name ("petalburg"), or NULL: it has none */
const char* portMusicNameOf(const char* track);
/* The track a file's name (without its extension) is for: the game's own name as it is, or a readable name's;
 * NULL none. For a mod's list of what it replaces. */
const char* portMusicTrackOfFile(const char* name);

#ifdef __cplusplus
}
#endif

#endif
