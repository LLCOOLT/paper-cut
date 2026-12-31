#ifndef PORT_MUSIC_H
#define PORT_MUSIC_H

/* Music shuffle and the player's own music (Audio > Soundtrack, one choice
 * that sets the three settings below; port/src/common/music_pc.c,
 * port/settings/features/music.cpp). Both are
 * only what is heard: the game's own track still plays on its stream channel
 * (silenced while the player's file plays in its place), psbgm keeps the
 * track the game asked for, and the shuffle's choices come from a random
 * source of its own, never ttyd_rand, so two games in lockstep stay the same
 * whatever each player hears.
 *
 * Music shuffle ("music_shuffle"): a room's field music is played as another
 * field track, its battle music as another battle track, chosen once per room;
 * event music, jingles and fanfares are left alone.
 * Your music ("custom_music", on by default): a file in the music folder in
 * the user folder named after a track (BGM_STG1_NOK1.ogg, or its readable name,
 * petalburg.ogg: port/include/port/music_names.h; music/tracks.txt and
 * docs/MUSIC_TRACKS.md list the names) plays in place of it, looped (at a
 * <name>.loop file's LOOPSTART/LOOPLENGTH or LOOPEND lines, else its own
 * LOOPSTART/LOOPLENGTH or LOOPEND tags, or a WAV's sampler loop, else the whole
 * file), at the music volume. WAV and Ogg Opus (.opus) always; OGG, MP3 and FLAC
 * when their decoders are in libs/audio_decoders (stb_vorbis.c, dr_mp3.h,
 * dr_flac.h; music_pc.c uses each one that is there). Mods' music/ folders are
 * read the same way (portMusicSetModFiles below).
 * "Shuffle includes your music" ("music_shuffle_custom"): the shuffle also
 * picks the music folder's files: ones named after a field or battle track
 * join that track's kind, any others the field tracks (in music/battle/, the
 * battle tracks). */
#ifdef __cplusplus
extern "C" {
#endif

/* pmario_sound.c psndBGMOn_f_d: BGM id is about to start on BGM channel ch;
 * returns the disc track to stream in its place (id itself unless Music
 * shuffle picked another). */
int portMusicPick(int id, int ch);
/* ... and, just before its SoundSSPlayCh, the track it streams: the next
 * stream to start plays the player's file for it when there is one. */
void portMusicNext(int id);
/* sound.c: stream channel chan starts (after any stop of what played there)
 * in mix category cat (port/audio_mix.h); returns the category for its voices:
 * PORT_MIX_SILENT when the player's file plays in its place. */
int portMusicStreamStart(int chan, int cat);
/* The Journal map's music (niceties_pc.c). portMusicPark, as a place's track replaces the room's: the room's file
 * (the one heard) is kept paused where it stops, not closed. portMusicParkTake(1), as the room's track is asked
 * back: the next stream start takes it back where it was when it is the same file (as Music carries on does the
 * game's own streams), and drops it otherwise; portMusicParkTake(0) drops it (a trip leaving with the map). */
void portMusicPark(void);
void portMusicParkTake(int take);
/* sound.c: stream channel chan stopped. */
void portMusicStreamStop(int chan);
/* sound.c, each frame: stream channel chan's volume (0-1) while it plays,
 * or -1 while it is paused (the file waits at its place). */
void portMusicStreamVolume(int chan, float volume);
/* sound.c, each frame once its header is read: whether the game's own stream on chan loops. A file
 * that plays once in place of a looping stream (the remake plays some scenes' music once) loops whole,
 * so the scene the game keeps running never falls silent. */
void portMusicStreamGameLoops(int chan, int loops);
/* sound.c, each frame before the volumes: the files follow a save-state load or
 * rewind. gPortMusicBound (sound.c, in the save-state data) names each channel's
 * binding; one that differs from what is bound now is opened again (from its
 * start) or stopped. What it opens is in gPortMusicBinding, in the state too: a
 * state however old brings its own file or song back (a list of recent ones
 * ran out after a few rooms, and the channel went quiet). */
void portMusicSync(void);
extern int gPortMusicBound[3];
typedef struct PortMusicBinding {
    int song;       /* a Paper Mario 64 song, or -1: path */
    int loop;
    char path[512];
    char name[64];
    char think[512]; /* its Think layer's file (the remake's battle music), "" none */
} PortMusicBinding;
extern PortMusicBinding gPortMusicBinding[3];
/* The mixer (portAudioMixExtra, audio thread): the player's files on top of
 * frames stereo frames at 32 kHz. The files above 32 kHz skip it when the
 * output is 48 kHz: hw_pc.c hands them the 48 kHz frames instead (music_pc.c
 * mix48 on salPcMix48Hook, port/audio_mix.h). */
void portMusicMix(short* out, unsigned frames);

/* seq_battleInit, after it asked for the battle's track (bgmName, NULL for
 * none): no fight is silent. With neither BGM channel playing (a name the
 * game's list hasn't, none at all), it logs "[music] battle with no music" and
 * plays TTYD's own battle theme on the battle's channel: the boss theme
 * (BGM_CHUBOSS_BATTLE1) for a fight that can't be fled, else the ordinary one
 * (BGM_ZAKO_BATTLE1). The field's music comes back as after any battle.
 * Fights the game keeps the field's music for (the Great Tree's time bomb, the
 * end after the last battle, Glitzville's) pass: that music plays. */
void portMusicBattleCheck(const char* bgmName, int battleFlags);
/* BGM channel ch (0, 1) plays one of the remake's own files now */
int portMusicChannelIsRemake(int ch);
/* 1 when the player's own choice says what game track id plays as in this room: the music shuffle, the Jukebox, a file
 * of theirs or a mod's, a picked battle theme or place, the sound editor, Nostalgic Tunes, another game's soundtrack.
 * What the remake would do with the track then doesn't apply */
int portMusicPlayersOwn(int id);
/* 1 when game track id would play from the disc in this room: nothing of the player's, no other game's soundtrack (the
 * remake's isn't looked at) */
int portMusicFromDisc(int id);
/* BGM channel ch (0, 1) plays the disc's own stream now, heard (not going out, not held) */
int portMusicChannelIsDisc(int ch);
/* the room's file (BGM channel 0) as one that goes on through a fight (port/remake_fight_music.h), or as any */
void portMusicFieldFight(int on);
/* the room's file (BGM channel 0) at a level for each part of its piece (port/remake_music_zones.h: RMZ_TRACKS) */
void portMusicZoneLevels(const float* level);
/* the room's file (BGM channel 0) kept where it is while a fight holds its channel silent, the remake's only */
void portMusicFieldPause(int on);
/* the next stream to start with a remake file begins ms later (the room's music before it still going out); 0 at once */
void portMusicStartAfter(unsigned ms);
/* pmario_sound.c: the BGM table's index of a track's name (or of the id it encodes), 0 none */
int portPsndBgmIndex(const char* name);

/* battle_seq_command.c BattleCommandDisplay, each frame a battle command is being chosen (Mario's, or the partner's:
 * partner 1), from the ring's opening through its lists, the target choice and back. A battle's music with a Think
 * layer (the remake's) turns to it as the remake does: BTL_CMD_CHANGE_TIME_MARIO/_PARTY ms after the player first has
 * a button or a direction that chooses held (chose 1: A, left or right; the mouse's the same), crossfading over
 * BTL_BGM_CROSSFADE_TIME ms, and back over the same crossfade when the command is settled (remake_music.h
 * portRemakeMusicThinkTimes, read from the player's files). Without those values: 2000 ms and 1000 ms, plainly chosen.
 * Someone who isn't there hears no change. Tests: $TTYD_MUSIC_THINK_MS "delay,fade" (ms) over both,
 * $TTYD_MUSIC_THINK_PRESS=0 from the menu's first frame. */
void portMusicBattleMenuUp(int partner, int chose);
/* battle_seq.c btlseqAct, the command settled (here or, online, in its player's game): the music comes back and the
 * next one waits for the player anew. goesOn 1: what was settled leaves the turn's choice to be made (a swap of
 * places, an answer to the audience, a Quick Change): the thinking, or the wait for it, goes on until the menu is
 * back */
void portMusicBattleCommandMade(int goesOn);

/* pmario_sound.c psndMain, each frame: a soundtrack setting changed (Audio > Soundtrack, the area battle themes,
 * Link the remake / Paper Mario 64 / Super Paper Mario, the remake look's hold, the music folder's files), from the
 * settings page, a Start menu form or the launcher: each BGM channel still heard plays its track again from the new
 * source at once (a short fade), instead of at the next room. Fanfares play out; a held or fading one waits until it
 * is back. Sound only, as the rest: the game's track, volume, dip and start time stay. Logs "[music] soundtrack
 * changed: <track> on BGM channel <n> plays again from the new source". */
void portMusicFollowSettings(void);
/* pmario_sound.c: BGM channel idx (0, 1) started again on the track it plays, through psndBGMOn's own path (the
 * source picked anew), keeping its psbgm state but the stream; 1 if it did. */
int portPsndBgmRestart(int idx);
extern int gPortTestStreamsBusy; /* tests (the script's streams_busy): 1, a BGM start finds every stream channel busy */
int portPsndBgmOwed(int idx); /* 1: channel idx is silent, a restart owes it its track (retried by portMusicFollowSettings) */

/* Mods' music (docs/MODDING.md "music/: music packs"): port/mods/mods.cpp hands over the music/ files of the mods
 * on, the higher mod's first (a mod's zip's copied out to the cache folder first), each a file on disk named as the
 * music folder's are (a track's game name or readable name, port/include/port/music_names.h; PM64_..., SPM_..., a
 * remake title), with its mod's name, and battle 1 for music/battle/'s. They come before the music folder's (the
 * higher mod wins, then the folder), and play while their mod is on, whatever Your music is set to; a track no file
 * names plays as it would without them. What plays now follows a change at once. Called again with the same files
 * changes nothing. Tests: $TTYD_MUSIC_MODS="<folder>;<folder>" (a mod's folder each, the first highest) hands over
 * their music/ files as the mods would, for the headless build, which has no mods. */
void portMusicSetModFiles(const char* const* paths, const char* const* mods, const int* battle, int count);
/* how many the mods handed over */
int portMusicModFileCount(void);

/* The settings page: the music folder, and the files in it again (count). */
const char* portMusicFolder(void);
int portMusicRescan(void);
/* How many looks portMusicRescan has made: a page listing the folder itself lists it again when this changes. */
int portMusicRescans(void);
/* The track a file plays for now on a stream channel (its file name), or NULL. */
const char* portMusicPlaying(void);
/* Where the file playing on a stream channel whose name has named in it is: 1 with ms (milliseconds into the part
 * playing) and intro (1 while its intro plays before it), 0 none playing. Any thread. */
int portMusicPlaceMs(const char* named, float* ms, int* intro);
/* Which of OGG, MP3, FLAC, Ogg Opus this build reads (bits 1, 2, 4, 8; WAV always). */
int portMusicFormats(void);
/* The loop finder (port/settings/features/loop_finder.cpp; Experimental: lab "loop_finder"): a whole file decoded
 * (stereo, interleaved, malloc'd: the caller frees *pcm), at most maxFrames, with its own loop tags (0, 0: none):
 * 1, or 0 when it can't be read. Any thread. */
int portMusicDecodeAll(const char* path, short** pcm, unsigned* frames, int* rate, unsigned* loopStart,
                       unsigned* loopEnd, unsigned maxFrames);
/* The loop finder's loop for a file it was kept for (1, in the file's frames), over the file's own tags; NULL:
 * none (set once by the finder). Called as a file opens, on the audio thread. */
extern int (*gPortMusicLoopOverride)(const char* path, unsigned* loopStart, unsigned* loopEnd);

/* Tests: $TTYD_MUSIC_LOG=1 logs ("[music log] ...") every stream channel's bind, stop and volume step (with who set
 * it: pmario_sound.c's BGM mix, an SFX stream) and every file's loop seam with its sample positions;
 * $TTYD_REMAKE_MUSIC_DUMP=<folder> also writes each file's output around its first loop seams (2 s before to 2 s
 * after, at the file's own rate) as <folder>/<track>_seam<N>_<from>_<to>.wav, for tools/port/remake_music_check.py
 * to compare with its own decode of the same file. */
int portMusicLogOn(void);
/* the frame the music log's lines are stamped with ("[music log] frame N: ..."), for other files' log lines */
unsigned portMusicLogFrame(void);
/* sound.c's SoundSSSetVolCh: stream channel chan's volume set from -> to (0-127) by who (the caller's note, or
 * NULL: the last one portMusicLogWho gave) */
void portMusicLogVol(int chan, int from, int to);
void portMusicLogWho(const char* who);
/* Tests: $TTYD_SFX_LOG=1 logs each sound effect the game starts ("[sfx log] frame N: NAME, delay D ms"; the frame is
 * the music log's game frame), for tools/port/audio_oracle.py's onsets */
void portMusicSfxLog(const char* name, int delayMs);

/* A map change the port makes from the field (fast travel, a practice warp, a mode's, a special place's or online's
 * warp: seqdrv.c seqSetSeq, every SEQ_MAP_CHANGE but the game's own doors and falls): a room's music laid over its
 * held track on channel 1 (the Pianta Parlor's, a quiz's) goes out and the held track comes back, as the room's own
 * way out does; else it played on over every room after, the next room's music beside it */
void portMusicPortMapChange(void);
/* Tests ("where bgm"): the BGM channels heard now (a track on them, not fading out or held), their names joined
   into out; returns how many */
int portMusicBgmHeard(char* out, int size);
/* the gain the remake's silences (the menu's, port/remake_snd_env.h) hold BGM channel ch's file at now; 1 none, or
   no remake file */
float portMusicSilenceNow(int ch);
/* 1 when the remake has its own piece for fight track id on BGM channel ch, where the GameCube starts none
   (port/fight_bgm.h): a win, by the fight's music playing now; Bowser's theme at the Glitz Pit */
int portMusicFightOwn(int id, int ch);

#ifdef __cplusplus
}
#endif

#endif
