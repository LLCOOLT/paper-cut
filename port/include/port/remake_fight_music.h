#ifndef PORT_REMAKE_FIGHT_MUSIC_H
#define PORT_REMAKE_FIGHT_MUSIC_H

/* Fights the room's music plays on through (port/src/common/remake_fight_music_pc.c). The GameCube has two: the Great
 * Tree's countdown and the scene just after the last battle. With the remake's music a third: an ordinary fight in the
 * Palace of Shadow (not its courtyard or its tower, which keep a fight theme) starts no theme and stops no music; the
 * room's own goes on, a little louder, with a sound at the start and one at the win in place of the fanfare.
 * Without the remake's music the same fights go on under the disc's own room music, at its own level, while Remake
 * rules' music in Maps and places is on (port/great_tree_music.h): no sounds of their own, no fanfare.
 *
 * Decided once, as the fight starts, and kept until the field is back. Neither of the two, or the player's own choice for the fight or the room (the music shuffle, the Jukebox, a file of theirs, a picked battle
 * theme, another game's soundtrack): the game's fights as they are. Heard only: nothing the game reads changes. */

#ifdef __cplusplus
extern "C" {
#endif

enum {
    PORT_FIELD_STOPS = 0, /* the usual fight: the field's music held, the fight's own on channel 1 */
    PORT_FIELD_PALACE,    /* the Palace of Shadow's */
    PORT_FIELD_COUNTDOWN, /* the Great Tree's countdown (the game's own rule) */
    PORT_FIELD_STORY,     /* just after the last battle (the game's own rule) */
};

/* (pmario_sound.c, in the save-state data) PORT_FIELD_* of the fight on now */
extern int gPortMusicFieldGoesOn;

/* seq_battleInit, before it touches the music: what this fight's music does (PORT_FIELD_*) */
int portFightMusicStart(const char* bgmName);
/* PORT_FIELD_* of the fight on now, 0 out of one */
int portMusicBattleFieldGoesOn(void);
/* the results begin: 1 when they have no fanfare (the end sound played here if Star Points were won) */
int portFightMusicWon(int starPoints);
/* the level-up's piece comes: 1 when the room's music was paused for it here */
int portFightMusicLevelUp(void);
/* a lost fight goes black (not one the story lets Mario lose) */
void portFightMusicLost(void);
/* battle_exit, the field back: 1 when its music needs no resuming */
int portFightMusicOver(void);
/* The remake's fade times at doors and around fights. Each answers ms, the game's own time, unless the remake's music
 * (portMusicFadeMs: and the one on BGM channel chan is its file) or its sounds (portSoundFadeMs) play and the copy has
 * the time. The screen's fades and everything the game waits for keep the game's lengths */
enum {
    PORT_FADE_FIGHT_IN,  /* the field's sound out of a fight's way */
    PORT_FADE_FIGHT_OUT, /* and back */
    PORT_FADE_LOST,      /* a lost fight's music */
    PORT_FADE_DOOR,      /* the room's music, going through a door */
    PORT_FADE_DOOR_SFX,  /* its sounds */
    PORT_FADE_DOOR_ENV,  /* its ambience */
    PORT_FADE_DOOR_AREA, /* the same, into another room of the area */
    PORT_FADE_DOOR_IN,   /* the new room's ambience */
};
unsigned portMusicFadeMs(int kind, int chan, unsigned ms);
unsigned portSoundFadeMs(int kind, unsigned ms);
/* a room is being left or has just been come into */
int portMusicDoorNow(void);
/* psndBGMOn's own fade of the track before (name's to come on BGM channel chan): a door's, a win's, else ms */
unsigned portMusicSwapMs(int chan, const char* name, unsigned ms);
/* a fight's screen goes black: its sounds go with it (the remake's) */
void portFightSoundsOut(void);
/* a message is up in a fight with its status bars away: its music is turned down */
int portFightSpeech(void);
/* once a game frame */
void portFightMusicFrame(void);

#ifdef __cplusplus
}
#endif

#endif
