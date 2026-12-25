#ifndef PORT_REMAKE_SND_ENV_H
#define PORT_REMAKE_SND_ENV_H

/* The remake's environment silences on its music (remake_snd_env_pc.c): what the remake's sound library does to the
   music while Mario is stopped for a talk or an event, while he is inside a house, while the pause menu or the
   partner wheel is up, and while he is rolled up. Its volumes and fades are the remake's own named values, read from
   the player's files; nothing happens without them. The remake's music only: the game's own music is untouched. */

#ifdef __cplusplus
extern "C" {
#endif

/* once a game frame (the sound's frame, game thread): the silences move on */
void portRemakeSndEnvFrame(void);

/* (any thread) the gain a remake music file plays at now, by its environment flags (its own voices' settings:
   remake_sound_tables.h rsMusicEnvFlags): the silences it takes, 1 none */
float portRemakeSndEnvMusicGain(unsigned flags);

/* The room's music that goes on through a fight (port/remake_fight_music.h): to volume over fadeMs (game thread); 1
   once it is back at 1; and (any thread) the gain such a file plays at now, over 1 too */
void portRemakeSndEnvFight(float volume, float fadeMs);
int portRemakeSndEnvFightDone(void);
/* (any thread) the gains of the remake's sounds now, 1 none: the ambience's; a sound's that takes part in talks and
   scenes (its row's option 12); the sounds a menu holds where they are (*held 1 while it is up, then the way back);
   an ambience of a house's inside (outside 0) or of the street (1) */
float portRemakeSndEnvAmbGain(void);
float portRemakeSndEnvSeGain(void);
float portRemakeSndEnvHeldGain(int* held);
float portRemakeSndEnvHouseGain(int outside);
/* (any thread) Mario's paper moves on the room's music: how far it is dulled and narrowed (remake_paper_music.h), and on
   the ambience's own low-pass; 0 none */
void portRemakeSndEnvPaper(float* low, float* narrow);
float portRemakeSndEnvAmbLow(void);
/* a bounty's notice comes up (1) or goes (0): the room's music down and back. Its caller is the bounties' own */
void portRemakeSndEnvBounty(int on);
float portRemakeSndEnvFieldGain(unsigned flags);

#ifdef __cplusplus
}
#endif

#endif
