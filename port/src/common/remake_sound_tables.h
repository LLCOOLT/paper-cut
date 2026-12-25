/* The remake's sound tables, read at run time from the player's own remake files (remake_sound_tables_pc.c): the
   room-effect presets' names (sound/data/data_sndSystem.elf), the preset each room plays (the room table), the
   music's tables and the voice names (sound/data/voice/data_sound_*.elf). Nothing of them ships. */
#ifndef PORT_REMAKE_REVERB_DATA_H
#define PORT_REMAKE_REVERB_DATA_H

#include <stdint.h>

/* One effect of a room-effect preset as the player's data_sndSystem.elf lays it out (the effect list's 0x28-byte
   entries): its kind (the remake's effect kinds: 1 reverb, 2 I3DL2 reverb, 3 delay, 6 CPU I3DL2 reverb, 7 CPU reverb,
   8 CPU delay; others make no room sound), the aux bus it sits on (the entry's channel: 0 aux A, 1 aux B), its level
   (the entry's gain x rate) and its parameter block's first 12 words as stored (floats or ints by kind) */
#define RV_PRESET_FX 4
typedef struct RvFx {
    int type, aux;
    float level;
    uint32_t word[12];
} RvFx;

/* Reads the tables once (from the cache in the user folder when the files haven't changed, else from the remake's
   files, then writes the cache). 1 when there are tables, 0 none (no remake files, or no Zstandard in this build).
   Game thread. */
int rvDataLoad(void);
/* 1 while they are being made (the names first, then the tables, on their own threads): tests wait for them
   (music_pc.c's tour), so a file's table volume and stems don't come in partway through a judged track */
int rvDataBusy(void);
/* 1 once they were tried and can't be made (the folder has no sound data: a stream folder alone) */
int rvDataFailed(void);

/* (after rvDataLoad) the preset playing in a room, by its map name, or the preset named name; -1 none */
int rvDataRoomPreset(const char* room);
int rvDataPresetNamed(const char* name);
/* a preset's name ("" none) */
const char* rvDataPresetName(int preset);
/* (after rvDataLoad) a preset's effects: how many (0 none), and the i-th */
int rvDataPresetFxCount(int preset);
const RvFx* rvDataPresetFx(int preset, int i);
/* (after rvDataLoad) the preset a committed key ("#h...", port/remake_names.h) stands for, -1 none */
int rvDataPresetKeyed(const char* key);

/* (after rvDataLoad) a sound's own sends to aux A and aux B, as every remake voice that plays it gives them (its
   voice rows, +0x13c and +0x140); -1 for a bus whose voices leave it to their slot or disagree (not settled) */
void rsSoundSends(const char* sound, float* sendA, float* sendB);

/* (after rvDataLoad) how a remake voice plays its wave, by the voice's name: how far from its own pitch, in octaves
   (base, and a random part from low to high drawn each time; its sequence's added), and its filters' amounts, 0 none
   to 1 (remake_sfx_pc.c has what they mean). 0 when it has none of them (all 0) */
typedef struct RsVoice {
    float base, low, high;
    float muffle, highPass, bandPass;
} RsVoice;
int rsVoiceOf(const char* name, RsVoice* out);

/* (after rvDataLoad) how the remake's environment silences (talk, cinema, house; port/remake_snd_env.h) treat a
   music file: bit 0 its voices opt in to them (the voice's option 12, +0x1e0, set on every music voice that plays
   it), bit 1 the pause's lowering reaches it (a voice of it outside the special music slot), bit 2 a voice of it plays
   through the music slot itself (the paper modes' volume); 0 none or no tables */
unsigned rsMusicEnvFlags(const char* file);
/* (after rvDataLoad) whose voice text has: RS_SPEAKER_NPC an NPC tribe's (its Japanese name, UTF-8), _PARTY a partner's
   (the same), _UNIT a battle unit's (its kind's name), and _TEXT who a text belongs to (its label: the name in the
   player's text project, for a text that isn't the system's). The i-th row: its name and voice ("" none), its kind;
   0 past the end */
enum { RS_SPEAKER_NPC = 'n', RS_SPEAKER_PARTY = 'p', RS_SPEAKER_UNIT = 'u', RS_SPEAKER_TEXT = 't' };
int rsSpeakerRow(int i, const char** name, const char** voice);
/* the row of that kind and name: its voice, NULL no such row */
const char* rsSpeakerVoice(int kind, const char* name);

/* 1 once the tables are read (any thread) */
int rsTablesReady(void);

/* The music's (remake_music_pc.c), read with the rest: the stems a file plays with (i < rsStemCount(): the file,
   the member and its volume over the file's; by file), a file's own volume over the remake's usual one (1 none), and
   the ducking: a file's duck (0 none; its kind, volume, fade and the way back's fade), the kinds a sound fires, how
   many kinds there are */
int rsStemCount(void);
const char* rsStem(int i, const char** member, float* volume);
float rsFileVolume(const char* file);
int rsDuckMusic(const char* file, int* kind, float* volume, float* fadeMs, float* backMs);
unsigned rsDuckKindsFor(const char* sound);
int rsDuckKinds(void);

/* (after rvDataLoad) a named value of the remake's sound (data_sndSystem.elf's named values), fallback when the
   tables lack it */
float rsDefine(const char* name, float fallback);
/* the same by its committed key ("#h...": any of the named values), fallback when the tables
   lack it or aren't read */
float rsDefineKey(const char* key, float fallback);

/* (after rvDataLoad) the sound a remake voice name plays when the archive files it under another name (the voice
   files' s_voiceData: name +0x08, sound +0x38; a list voice's, s_seqVoiceData, its first member's that isn't a
   rumble), NULL none. One step: the sound may be another voice's name, so callers follow it until the archive has
   the name. */
const char* rsVoiceSound(const char* name);

#endif
