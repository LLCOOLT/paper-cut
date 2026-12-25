/* The remake's music that changes as Mario walks (port/remake_music_zones.h has the maths): which of the player's own
 * zone sets the room has now, where he stands in the remake's units, and the levels handed to the music that plays.
 *
 * The sets, their places, levels and fades are read from the player's copy (remake_sound_tables_pc.c); here is only when
 * the story puts a room's other set in its place. The levels are a factor of their own beside the soundtrack's others
 * (Rogueport's house doors and roads among them). Off, unlinked, a game's own track or the player's own pick: nothing.
 * Tests: TTYD_REMAKE_MUSIC_ZONES=0 as before; TTYD_MUSIC_LOG=1 logs each set and mark. */
#include "port/remake_music_zones.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port/bg_write.h"
#include "port/gameplus.h"
#include "port/music.h"
#include "port/remake_bridge.h"
#include "port/remake_music.h"
#include "port/remake_music_walk.h"
#include "port/remake_sfx.h"

#include "driver/seqdrv.h"
#include "mario/mario.h"
#include "mario/mariost.h"
#include "pmario_sound.h"
#include "win/win_main.h"

#include "remake_sound_play.h"
#include "remake_sound_tables.h"

#define FRAME_MS (1000.f / 60.f)
#define ENTRY_FRAMES 30     /* (ours: a room's scripts ask for its music in its first frames) */
#define VOICE_STEP (1.f / 6.f) /* (ours: a placed voice in or out over 100 ms) */
#define VOICES 2

static RmZones sZones;
static char sSet[24];   /* (the set that holds now, "" none) */
static int sSinceEntry; /* (frames in the room) */
static u32 sMusic;      /* (the track the levels are for) */
static struct {
    int zone; /* (its place in the set and one more, 0 none) */
    int handle;
    float volume;
} sVoice[VOICES];

static int zonesOn(void) {
    static int s = -1;
    if (s < 0) {
        const char* e = getenv("TTYD_REMAKE_MUSIC_ZONES");
        s = e == NULL || e[0] != '0';
    }
    return s;
}

static void voicesOff(void) {
    int i;
    for (i = 0; i < VOICES; i++) {
        portRemakeSfxOwnStop(sVoice[i].handle);
        sVoice[i].handle = 0;
        sVoice[i].volume = 0.f;
    }
}

/* the room's placed voices (they are in the sound tables by their zones' names) */
static void voicesOf(const RspZone* zones, int count) {
    int i, n = 0;
    voicesOff();
    sVoice[0].zone = sVoice[1].zone = 0;
    for (i = 0; i < count && n < VOICES; i++) {
        if (zones[i].kind == 1) {
            sVoice[n++].zone = i + 1;
        }
    }
}

static void voicesStep(const float* pos) {
    int i;
    for (i = 0; i < VOICES; i++) {
        const RspZone* zone;
        float want;
        if (sVoice[i].zone < 1 || sVoice[i].zone > sZones.count) {
            continue;
        }
        zone = &sZones.zones[sVoice[i].zone - 1];
        want = rmzVoice(zone, pos);
        sVoice[i].volume = want > sVoice[i].volume + VOICE_STEP   ? sVoice[i].volume + VOICE_STEP
                           : want < sVoice[i].volume - VOICE_STEP ? sVoice[i].volume - VOICE_STEP
                                                                  : want;
        if (want > 0.f && !portRemakeSfxOwnPlays(sVoice[i].handle) && portRemakeSfxActive()) {
            const int like = searchPSSFXList("SFX_AMB_LAS1"); /* (as loud as an ambience of the game's) */
            sVoice[i].handle = like > 0 ? portRemakeSfxOwnAmbience(rspZoneName(zone), like, 1) : -1;
            if (sVoice[i].handle <= 0) {
                sVoice[i].zone = 0; /* (not in the copy, or no slot free: not tried again in this room) */
                continue;
            }
        }
        portRemakeSfxOwnVolume(sVoice[i].handle, (int)(sVoice[i].volume * 127.f + 0.5f));
    }
}

static void say(const char* what) {
    if (portMusicLogOn()) {
        printf("[music zones] frame %u: %s: %s; levels %.2f %.2f %.2f %.2f\n", portMusicLogFrame(),
               sSet[0] ? sSet : "no set", what, (double)sZones.target[0], (double)sZones.target[1],
               (double)sZones.target[2], (double)sZones.target[3]);
        portLogFlushSoon();
    }
}

void portRemakeMusicWalkFrame(void) {
    static int sReady;
    static char sMap[16];
    static int sOwn, sOwnAge;
    static u32 sOwnFor;
    const MarioWork* mario;
    const char *suffix, *room = NULL;
    char set[24] = "";
    float pos[3], gc[3];
    int again, known, entry, newMusic;
    if (!sReady) {
        sReady = 1;
        sMusic = sOwnFor = 0xFFFFFFFFu;
        rmzReset(&sZones);
    }
    if (!zonesOn() || gp == NULL || !portRemakeMusicOn() || !rsTablesReady()) {
        if (sMap[0] != '\0') { /* (turned off under way: every track whole again) */
            sSet[0] = sMap[0] = '\0';
            rmzReset(&sZones);
            voicesOf(NULL, 0);
            portMusicZoneLevels(sZones.level);
        }
        return;
    }
    if (seqGetSeq() != SEQ_GAME) {
        if (seqGetSeq() == SEQ_MAP_CHANGE) {
            sSinceEntry = 0;
            sMap[0] = '\0';
        }
        voicesOff();
        return; /* (a fight, a menu of its own: every level stays) */
    }
    mario = marioGetPtr();
    if (mario == NULL || winCheck() || gPortPartnerWheelOpen) {
        return;
    }
    entry = strncmp(sMap, gp->currentMapName, sizeof(sMap) - 1) != 0;
    if (entry) {
        snprintf(sMap, sizeof(sMap), "%s", gp->currentMapName);
        sSinceEntry = 0;
    } else if (sSinceEntry < ENTRY_FRAMES) {
        sSinceEntry++;
    }
    gc[0] = mario->position.x;
    gc[1] = mario->position.y;
    gc[2] = mario->position.z;
    known = portRemakeBridgeRoomToRemake(sMap, gc, pos, &room);
    newMusic = psbgm[0].listId != sMusic;
    sMusic = psbgm[0].listId;
    if (sMusic != sOwnFor || ++sOwnAge >= 60) { /* (the player's own choice of music: looked at once a second) */
        sOwnFor = sMusic;
        sOwnAge = 0;
        sOwn = sMusic != 0xFFFFFFFFu && portMusicPlayersOwn((int)sMusic);
    }
    suffix = portRemakeMusicStorySet(sMap, &again);
    if (known && room != NULL && suffix != NULL && !sOwn) {
        snprintf(set, sizeof(set), "%s%s", room, suffix);
    }
    sZones.zones = sSet[0] != '\0' ? rspZoneSet(sSet, &sZones.count) : NULL; /* (the tables may have been read again) */
    sZones.count = sZones.zones != NULL ? sZones.count : 0;
    sZones.current = sZones.current < sZones.count ? sZones.current : -1;
    if (newMusic) {
        rmzNewMusic(&sZones, sSinceEntry < ENTRY_FRAMES && !entry);
    }
    if (entry || strcmp(set, sSet) != 0) {
        int count = 0;
        const RspZone* zones = set[0] != '\0' ? rspZoneSet(set, &count) : NULL;
        const int had = sZones.count;
        snprintf(sSet, sizeof(sSet), "%s", set);
        rmzSet(&sZones, zones, count, entry || again || sSinceEntry < ENTRY_FRAMES);
        voicesOf(zones, sZones.count);
        if (zones != NULL || had > 0) {
            say(entry ? "come in" : again ? "another set, as coming in" : "another set");
        }
    }
    if (sZones.count > 0) {
        if (rmzStep(&sZones, pos, FRAME_MS)) {
            char what[48];
            snprintf(what, sizeof(what), "mark %d", sZones.current);
            say(what);
        } else if (sZones.far) {
            sZones.far = 0;
            say("too far from every zone: left as it is");
        }
    }
    voicesStep(pos);
    portMusicZoneLevels(sZones.level);
}
