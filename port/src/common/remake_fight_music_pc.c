/* Fights the room's music plays on through (port/remake_fight_music.h).
 *
 * The volume, the fades and whether the player's copy has such fights at all are read from its own sound data on the
 * device; the sounds are named by keys (port/remake_names.h). A number marked "ours" stands where the copy has no
 * named value for it, or where it can't be read. */
#include "port/remake_fight_music.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port/bg_write.h"
#include "port/gameplus.h" /* (portBgmName) */
#include "port/great_tree_music.h"
#include "port/mode_lending.h"
#include "port/music.h"
#include "port/remake_elf.h"
#include "port/remake_music.h"
#include "port/remake_names.h"
#include "port/remake_sfx.h"
#include "port/remake_snd_env.h"
#include "port/rules.h"
#include "port/speech.h"

#include "battle/battle.h"
#include "countdown.h"
#include "driver/npcdrv.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "mario/mariost.h"
#include "pmario_sound.h"

#include "remake_sound_tables.h"

/* the Palace's fights: the room's music's volume in them, the way there and the way back */
#define K_LAS_VOLUME "#h08e5a1a7abf30209"
#define K_LAS_IN "#hd466a8e9488f9967"
#define K_LAS_OUT "#h4e4fdf68f3abef6a"
/* the field's music back after a fight; a lost fight's */
#define K_FIGHT_OUT "#h101c06bea71362ed"
#define K_SLOW "#h750096947ed5c259"
/* the sounds: a Palace fight's start and its win */
#define K_LAS_START "#h5529b60cd44768f7"
#define K_LAS_END "#h4d3ba7754bd15172"
/* the countdown's: the crossfade between its two pieces, its music's end when the time runs out; a fight's start, its
   win, the time up */
#define K_NORMAL "#hd20fe4ba21589bcf"
#define K_VERY_SLOW "#hb158280af66321a0"
#define K_MRI_START "#ha1f42bd7583ae275"
#define K_MRI_END "#h4f0584e94abffb4c"
#define K_MRI_TIME_UP "#h0fb875d8e589e928"

/* through a door: the music, the sounds and the ambience out (between two rooms of an area), the ambience in */
#define K_DOOR "#hc262559634131362"
#define K_DOOR_SE "#hc27cb68306be1abb"
#define K_DOOR_AREA "#hfb13bd45ccd442d2"
#define K_DOOR_IN "#hc267cf8306abe92c"
#define K_FIGHT_IN "#h6026f9a4a19cd5e8"

#define OWN_WIN_MS 250 /* (ours: a fight's music out under its fanfare) */
#define OWN_BLACK_MS 300 /* (ours: a fight's sounds out as it goes black) */
#define DOOR_FRAMES 30 /* (ours: a new room's scripts ask for its music in its first frames) */
#define OWN_PAUSE_MS 150 /* (ours: the room's music out before the level-up's piece) */

#define BATTLES "sound/data/data_sndBattle.elf.zst"
#define K_BATTLE_ROWS "#h834b34536306d3c0"
#define BATTLE_ROW 0x68
#define BATTLE_GOES_ON 0x0c

/* 1 when the player's copy has fights its field's music goes on through. Read once a linked folder */
static int copyHasThem(void) {
    static char sFolder[1024] = "?";
    static int sHas;
    const char* folder = portRemakeMusicFolder();
    RtElf* e;
    const RtSym* t;
    uint64_t o;
    if (folder == NULL) {
        folder = "";
    }
    if (strncmp(sFolder, folder, sizeof(sFolder) - 1) == 0) {
        return sHas;
    }
    snprintf(sFolder, sizeof(sFolder), "%s", folder);
    sHas = 0;
    if (folder[0] == '\0') {
        return 0;
    }
    e = rtElfLoad(BATTLES);
    t = e != NULL ? rtElfSym(e, K_BATTLE_ROWS) : NULL;
    for (o = 0; t != NULL && !sHas && o + BATTLE_ROW <= t->size; o += BATTLE_ROW) {
        const uint8_t* p = rtElfData(e, t, o + BATTLE_GOES_ON, 1);
        sHas = p != NULL && *p == 1;
    }
    rtElfFree(e);
    printf("[fight music] the linked copy %s\n",
           t == NULL ? "has no battle music table: the game's fights" : sHas ? "has fights with the room's music on"
                                                                            : "has no fight with the room's music on");
    portLogFlushSoon();
    return sHas;
}

static int storyKeeps(void) {
    const int story = swByteGet(GSW_STORY_PROGRESS);
    return story >= STORY_STG2_23_TIME_BOMB_ACTIVATED && story < STORY_STG2_24_BOSS_BATTLE ? PORT_FIELD_COUNTDOWN
           : story == STORY_STG8_END_AFTER_THE_BATTLE                                      ? PORT_FIELD_STORY
                                                                                           : PORT_FIELD_STOPS;
}

/* tests: TTYD_REMAKE_PALACE_FIGHTS=0 the fights as before */
static int palaceOn(void) {
    static int s = -1;
    if (s < 0) {
        const char* e = getenv("TTYD_REMAKE_PALACE_FIGHTS");
        s = e == NULL || e[0] != '0';
    }
    return s;
}

/* the countdown's fight has the remake's part in it: its music is the one playing, and not the player's own pick.
   Tests: TTYD_REMAKE_COUNTDOWN_FIGHTS=0 as before */
static int sCountdown;  /* (this fight's) */
static u32 sTimeUp;     /* the track the time ran out on in a fight, silent till another starts; 0 none */

static int countdownFight(void) {
    static int s = -1;
    if (s < 0) {
        const char* e = getenv("TTYD_REMAKE_COUNTDOWN_FIGHTS");
        s = e == NULL || e[0] != '0';
    }
    return s && portMusicChannelIsRemake(0) && !portMusicPlayersOwn((int)psbgm[0].listId);
}

/* ---- The fades ---- */

/* tests: TTYD_REMAKE_SOUND_FADES=0 the game's times */
static int fadesOn(void) {
    static int s = -1;
    if (s < 0) {
        const char* e = getenv("TTYD_REMAKE_SOUND_FADES");
        s = e == NULL || e[0] != '0';
    }
    return s;
}

static unsigned fadeOf(int kind, unsigned ms) {
    static const char* const kKey[] = {K_FIGHT_IN, K_FIGHT_OUT, K_SLOW,      K_DOOR,
                                       K_DOOR_SE,  K_DOOR_SE,   K_DOOR_AREA, K_DOOR_IN};
    const float v = rsDefineKey(kKey[kind], -1.f);
    /* (at least two frames: the game divides by its fades' lengths) */
    return v < 0.f || v > 20000.f ? ms : v < 34.f ? 34u : (unsigned)v;
}

static int sSinceDoor = DOOR_FRAMES; /* (frames in the room) */

int portMusicDoorNow(void) {
    return seqGetSeq() == SEQ_MAP_CHANGE || (seqGetSeq() == SEQ_GAME && sSinceDoor < DOOR_FRAMES);
}

unsigned portMusicFadeMs(int kind, int chan, unsigned ms) {
    return fadesOn() && portMusicChannelIsRemake(chan) ? fadeOf(kind, ms) : ms;
}

unsigned portSoundFadeMs(int kind, unsigned ms) {
    return fadesOn() && portRemakeSfxActive() ? fadeOf(kind, ms) : ms;
}

unsigned portMusicSwapMs(int chan, const char* name, unsigned ms) {
    if (chan == 0 && portMusicDoorNow()) {
        return portMusicFadeMs(PORT_FADE_DOOR, chan, ms);
    }
    if (chan == 1 && name != NULL && !SFX_NAME_IS_ID(name) && strncmp(name, "BGM_BATTLE_WIN", 14) == 0 && fadesOn() &&
        portMusicChannelIsRemake(chan)) {
        return OWN_WIN_MS;
    }
    return ms;
}

void portFightSoundsOut(void) {
    if (fadesOn() && portRemakeSfxActive()) {
        portRemakeSfxFightOut(OWN_BLACK_MS);
    }
}

int portFightSpeech(void) {
    const BattleWork* wp = _battleWorkPointer;
    return fadesOn() && seqGetSeq() == SEQ_BATTLE && wp != NULL && portSpeechWindowUp() &&
           !(wp->statusWindowEventOn && wp->statusWindowSystemOn);
}

static int inPalace(void) {
    return strncmp(gp->currentMapName, "las", 3) == 0;
}

/* the courtyard and the tower have a fight theme of their own (remake_tracks_pc.c's rows for them) */
static int themeRoom(void) {
    return strcmp(gp->currentMapName, "las_09") == 0 || strcmp(gp->currentMapName, "las_17") == 0;
}

static int palaceFight(const char* bgmName) {
    int id;
    if (!palaceOn() || !inPalace() || themeRoom() || bgmName == NULL || portModeLending() != 0 ||
        !portRemakeMusicPlaysIn(gp->currentMapName)) {
        return 0;
    }
    id = portPsndBgmIndex(bgmName);
    if (id <= 0 || strcmp(portBgmName(id), "BGM_ZAKO_BATTLE1") != 0 || portMusicPlayersOwn(id)) {
        return 0;
    }
    /* (the room's own music: the remake's, or none. None is right too: such a fight is silent) */
    if (psbgm[0].listId != 0xFFFFFFFFu && (!portMusicChannelIsRemake(0) || portMusicPlayersOwn((int)psbgm[0].listId))) {
        return 0;
    }
    return rsTablesReady() && copyHasThem();
}

/* a fight out of a script, or a mode's: its theme is part of it */
#define SCRIPTED (NPC_BATTLE_NO_ESCAPE | NPC_BATTLE_LOSS_OK | NPC_BATTLE_NO_PLAYER_ENTRY)

/* the same fights without the remake's music: the disc's own room music goes on, with Remake rules' switch for the
   music of its places on. Only where both the room's track and the fight's would be the disc's */
static int sDiscFight; /* (this fight's, for the log) */

static int palaceDiscFight(const char* bgmName) {
    const NpcEntry* npc = fbatGetPointer()->target;
    const int on = portGreatTreeMusic();
    int id;
    if (!inPalace() || themeRoom() || bgmName == NULL || portModeLending() != 0 || npc == NULL ||
        (npc->battleInfo.battleFlags & SCRIPTED) != 0 || portRemakeMusicPlaysIn(gp->currentMapName)) {
        return 0;
    }
    id = portPsndBgmIndex(bgmName);
    if (id <= 0 || strcmp(portBgmName(id), "BGM_ZAKO_BATTLE1") != 0 || !portMusicChannelIsDisc(0) ||
        !portMusicFromDisc(id) || portMusicPlayersOwn((int)psbgm[0].listId)) {
        return 0;
    }
    portRuleTrace(portGreatTreeMusicKey(), on, "%s: an ordinary fight %s", gp->currentMapName,
                  on ? "keeps the room's music" : "starts the battle theme");
    return on;
}

/* one of the remake's sounds with nothing in its place when the copy hasn't it. As loud as the curtain that sounds at
   the same moment (ours: the game has no sound of its own to match it to) */
static int soundOf(const char* key) {
    const char* name = rtNameOf(key);
    const int like = searchPSSFXList("SFX_OFF_BTL_START_CURTAIN_UP1");
    return !rtNameHasKey(name) && like > 0 ? portRemakeSfxOwn(name, NULL, like, 127) : -1;
}

int portMusicBattleFieldGoesOn(void) {
    return seqGetSeq() == SEQ_BATTLE || seqGetNextSeq() == SEQ_BATTLE ? gPortMusicFieldGoesOn : PORT_FIELD_STOPS;
}

int portFightMusicStart(const char* bgmName) {
    const int kept = storyKeeps();
    sDiscFight = kept == PORT_FIELD_STOPS && palaceDiscFight(bgmName);
    gPortMusicFieldGoesOn = kept != PORT_FIELD_STOPS                ? kept
                            : sDiscFight || palaceFight(bgmName) ? PORT_FIELD_PALACE
                                                                 : PORT_FIELD_STOPS;
    sCountdown = kept == PORT_FIELD_COUNTDOWN && countdownFight();
    if (sCountdown) {
        const float ms = rsDefineKey(K_NORMAL, 1500.f /* ours */);
        const int s = soundOf(K_MRI_START);
        portRemakeMusicCountdown(1, ms);
        printf("[fight music] the countdown's fight: to its other piece over %.0f ms; its start sound %s\n", (double)ms,
               s >= 0 ? "played" : "not in the copy, or the remake's sounds are off");
        portLogFlushSoon();
    }
    if (sDiscFight) { /* (at its own level: the disc has these tracks louder than its battle theme) */
        printf("[fight music] %s: the room's own music goes on (%s), from the disc\n", gp->currentMapName,
               portBgmName((int)psbgm[0].listId));
        portLogFlushSoon();
    } else if (gPortMusicFieldGoesOn == PORT_FIELD_PALACE) {
        const float volume = rsDefineKey(K_LAS_VOLUME, 1.f), ms = rsDefineKey(K_LAS_IN, 500.f /* ours */);
        const int s = soundOf(K_LAS_START);
        portRemakeSndEnvFight(volume > 0.f && volume <= 2.f ? volume : 1.f, ms);
        printf("[fight music] %s: the room's music goes on (%s), to %.2f over %.0f ms; its start sound %s\n",
               gp->currentMapName, psbgm[0].listId != 0xFFFFFFFFu ? portBgmName((int)psbgm[0].listId) : "none here",
               (double)volume, (double)ms, s >= 0 ? "played" : "not in the copy, or the remake's sounds are off");
        portLogFlushSoon();
    }
    return gPortMusicFieldGoesOn;
}

int portFightMusicWon(int starPoints) {
    const int kind = portMusicBattleFieldGoesOn();
    int s;
    if (kind != PORT_FIELD_PALACE && !(kind == PORT_FIELD_COUNTDOWN && sCountdown)) {
        return 0;
    }
    s = starPoints > 0 && sTimeUp == 0 && !(kind == PORT_FIELD_PALACE && sDiscFight) ? soundOf(kind == PORT_FIELD_PALACE ? K_LAS_END : K_MRI_END) : -1;
    printf("[fight music] won with %d Star Points: %s\n", starPoints,
           starPoints <= 0 ? "no end sound" : s >= 0 ? "the end sound" : "no end sound to play");
    portLogFlushSoon();
    return 1;
}

int portFightMusicLevelUp(void) {
    if (portMusicBattleFieldGoesOn() != PORT_FIELD_PALACE) {
        return 0;
    }
    psndBGMOff_f_d(PSND_FADE_HOLD, OWN_PAUSE_MS, FALSE); /* (held to the fight's end: portFightMusicOver) */
    return 1;
}

void portFightMusicLost(void) {
    if (portMusicBattleFieldGoesOn() == PORT_FIELD_PALACE) {
        psndBGMOff_f_d(PSND_FADE_OUT, portMusicFadeMs(PORT_FADE_LOST, 0, 1000), FALSE);
    }
}

int portFightMusicOver(void) {
    const int was = gPortMusicFieldGoesOn;
    gPortMusicFieldGoesOn = PORT_FIELD_STOPS;
    sDiscFight = 0;
    if (sCountdown) {
        sCountdown = 0;
        portRemakeMusicCountdown(0, rsDefineKey(K_NORMAL, 1500.f /* ours */));
    }
    if (was != PORT_FIELD_PALACE) {
        return 0;
    }
    portRemakeSndEnvFight(1.f, rsDefineKey(K_LAS_OUT, 500.f /* ours */));
    if (seqGetNextSeq() == SEQ_GAME_OVER) {
        return 1;
    }
    if (psbgm[0].listId != 0xFFFFFFFFu && psbgm[0].fade.state == 4) { /* (paused by a level-up) */
        psndBGMOn_f(PSND_FADE_RESUME | PSND_FADE_IN, NULL, portMusicFadeMs(PORT_FADE_FIGHT_OUT, 0, 1000), 1);
    }
    printf("[fight music] over: the room's music back to 1\n");
    portLogFlushSoon();
    return 1;
}

void portFightMusicFrame(void) {
    static int sMarked;
    int on;
    if (seqGetSeq() == SEQ_MAP_CHANGE) {
        sSinceDoor = 0;
    } else if (sSinceDoor < DOOR_FRAMES) {
        sSinceDoor++;
    }
    /* (the remake pauses the room's music for a fight: it comes back where it was. The game's own only goes silent) */
    portMusicFieldPause(fadesOn() && seqGetSeq() == SEQ_BATTLE && psbgm[0].listId != 0xFFFFFFFFu &&
                        psbgm[0].fade.state == 4 && psbgm[0].fade.timeMax <= 0);
    if (sCountdown && gPortMusicFieldGoesOn == PORT_FIELD_COUNTDOWN && sTimeUp == 0 && seqGetSeq() == SEQ_BATTLE &&
        countDownGetStatus() == 1) {
        /* (the fight itself goes on to its end, as the game's: only its music has gone) */
        const float ms = rsDefineKey(K_VERY_SLOW, 2500.f /* ours */);
        sTimeUp = psbgm[0].listId;
        soundOf(K_MRI_TIME_UP);
        portRemakeSndEnvFight(0.f, ms);
        printf("[fight music] the time is up in a fight: its music out over %.0f ms\n", (double)ms);
        portLogFlushSoon();
    }
    if (sTimeUp != 0 && psbgm[0].listId != sTimeUp) {
        sTimeUp = 0;
        portRemakeSndEnvFight(1.f, 0.f);
    }
    if (gPortMusicFieldGoesOn != PORT_FIELD_COUNTDOWN) {
        sCountdown = 0; /* (a save state loaded from outside such a fight) */
        portRemakeMusicCountdown(0, 0.f);
    }
    /* (in any fight: a talk, a house or a scene it began in lets the room's music go over a while, not at once) */
    on = seqGetSeq() == SEQ_BATTLE || portMusicBattleFieldGoesOn() != PORT_FIELD_STOPS || !portRemakeSndEnvFightDone();
    if (inPalace() && seqGetSeq() == SEQ_MAP_CHANGE && portRemakeMusicOn()) {
        copyHasThem(); /* (the file read behind the door's fade, not as a fight starts) */
    }
    if (on || sMarked) {
        portMusicFieldFight(on); /* (each frame: a soundtrack changed in the fight starts the track again) */
        sMarked = on;
    }
}
