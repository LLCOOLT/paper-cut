#ifndef PORT_GREAT_TREE_MUSIC_H
#define PORT_GREAT_TREE_MUSIC_H
/* The Great Tree's music after chapter 2, as the remake plays it (Settings > Remake rules > Maps and places,
 * "remake_great_tree_music", off by default; port/src/common/great_tree_music_pc.c).
 *
 * The GameCube game: psndBGMOn (src/pmario_sound.c) plays the Punis' theme (BGM_STG2_MRI2) wherever the
 * Great Tree's field music (BGM_STG2_MRI1) is asked for, in every room but its entrance (mri_00), from Punio
 * and Petuni's reunion (STORY_STG2_20) on, for good (but STG2_21 to STG2_21_04, Mario away from the Punis).
 * mri_03 asks for a Punis' track the disc doesn't have (BGM_EVT_STG2_PUNI2: nothing starts, the music goes on)
 * and stops its ambience.
 * The remake: the same window, but it ends
 * at Praise from the Puni (STG2_26); from then on every Great Tree room plays the Great Tree's own music.
 * With the setting on, from STG2_26 the swap is not made, and mri_03's ask is the Great Tree's music (its
 * ambience stays off, as the GameCube game has it).
 * The same setting keeps the Palace of Shadow's own music on through its ordinary fights, as the remake does, when the
 * remake's music isn't the one playing (port/remake_fight_music.h). */
#ifdef __cplusplus
extern "C" {
#endif

/* the setting (0 off) and its key */
int portGreatTreeMusic(void);
const char* portGreatTreeMusicKey(void);

/* psndBGMOn, BGM_STG2_MRI1 asked for in a Great Tree room while the game would play the Punis' theme in its
 * place: 1 keeps the Great Tree's music (the setting on and chapter 2 over). Logs "[great tree music] ...". */
int portGreatTreeMusicKeep(void);

/* psndBGMOn, a track asked for by name (index: its psbgmlist entry, 0 when not on the disc): mri_03's
 * BGM_EVT_STG2_PUNI2 (not on the disc: nothing starts, the room before's music goes on) becomes the Great Tree's
 * BGM_STG2_MRI1 when the setting is on and chapter 2 over; any other, index as it was. Logs its decisions. */
int portGreatTreeMusicAsked(const char* name, int index);

#ifdef __cplusplus
}
#endif

#endif
