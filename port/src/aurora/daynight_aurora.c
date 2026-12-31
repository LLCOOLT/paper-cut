/* Day and night (port/include/port/daynight.h), the game's side: which rooms take the time of day, the hour, and
 * the look for it, eased, handed to the pass (port/settings/features/daynight.cpp) each frame the scene's passes run
 * (dispdrv.c: after Remaster's, before bloom, so lamps still glow; before a fade on the 3D camera when the pass reads
 * the depth, so a white-out stays white).
 *
 * The look is a day of keys (kKeys below), each the sun's colour and strength, the tint of the dark parts, the sky's
 * light into the darkest parts, saturation, the low sun's glow at the horizon, the sky's colour, the haze on far
 * things, how much of a lit window, lamp or fire is kept, and the stars; the hour between two keys is a smooth mix
 * of them. Between nine and four the keys are the game's own picture and nothing is drawn. Night is a moonlit blue,
 * not a wash: the darks keep their shape (the sky's light lifts them), the colours go quiet (as the eye's do), the
 * sky turns deep blue with stars, far things fade into it, and the warm lit things keep their light, as Twilight
 * Town's lamps do in its dusk. Dusk warms the light and the horizon, the shadows go violet.
 *
 * Which rooms: a list (kOutdoor) of the field's outdoor rooms. A room not on it (houses, shops, castles, caves,
 * the Pit, Paper Cut's modes' rooms) is the game's own. Places whose story fixes the hour are held at it (kHeld,
 * ahead of everything; the on-screen time steps aside there): Twilight Town and its trail, Creepy Steeple (always
 * twilight), Riverside Station (dusk), the Excess Express (its own morning, dusk and night cars,
 * port/src/common/express_dusk_pc.c), the Moon and the X-Naut Fortress (space) and the Palace of Shadow. In a listed
 * room the look eases out while the game's scripts colour the map (its blend colours, mapdrv.c's
 * mapSetBlend/mapSetBlend2/the colour stage: a house's cut-away blacks out the street, scenes darken or flash the
 * room; a script's fog, as Hooktail's dark entrance), and back in when they let go.
 * Inside (GitHub #158) the hour goes on, softer (softer(): part of the hour's light, no sky, haze or stars, the lamps
 * kept): in a house of a listed room (the door blacks out the street, ROOM_HOUSE), in the rooms with windows or shafts
 * of sun and Poshley Heights' Sanctum (ROOM_INDOOR). A battle has the hour of the room it is fought from (a
 * little lighter than the field's, for the fight to read).
 * The title and menus' own screens draw nothing. Everything eases by the game's frames (gp->retraceCount), so
 * in-between and replayed frames draw as their game frame did. Through a map change the room left keeps its look
 * until the game's fade has covered it, and the room entered has its own set at once behind that fade, so both fades
 * show the hour; a battle's curtain closes over the room's look, the stage's comes with the stage.
 *
 * The hour: Real time, the computer's clock; Cycle, a day every Day length of the computer's clock (so it goes on
 * across starts, and two players on one Cycle see the same hour until one of them sleeps: a night's sleep moves
 * the cycle on eight hours, port/src/common/daynight_sleep_pc.c). A change of the hour by more than the frame's
 * share (a setting changed, the clock moved) eases over about two seconds. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <dolphin/gx.h>
#include <dolphin/mtx.h>
#include "driver/animdrv.h"
#include "driver/camdrv.h"
#include "driver/fadedrv.h"
#include "driver/mapdrv.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "mario/mariost.h"
#include "port/daynight.h"
#include "port/platform.h"
#include "port/remake_3d.h"
#include "port/remake_theatre.h"
#include "win/win_main.h"
#include "port/safe_graphics.h"
#include "port/settings.h"
#include "port/split_screen.h"
#include "port/stereo.h"

/* ---- the rooms ---- */

enum {
    ROOM_NONE,
    ROOM_OUTDOOR,
    ROOM_WINDOWS,
    ROOM_SHAFTS, /* the sun's shafts of light fade, the room as indoors */
    ROOM_INDOOR, /* no sky to be seen: the indoor look alone */
    ROOM_HOUSE   /* (never in the list) a house of an outdoor room, its street blacked out */
};

/* The field's outdoor rooms (ROOM_OUTDOOR: the whole picture), and the indoor ones whose windows, gaps or open
 * ends show the sky (ROOM_WINDOWS: the far layer seen through them, the room itself the softer indoor look). Each checked
 * against a capture of the room at noon, sunset and night (every room of these areas was looked at). */
typedef struct Room {
    const char* map;
    int kind;
} Room;
static const Room kRooms[] = {
    /* Rogueport: the harbour, the plaza, the east and west sides, the station (not its sewers, houses or shops) */
    {"gor_00", ROOM_OUTDOOR}, {"gor_01", ROOM_OUTDOOR}, {"gor_02", ROOM_OUTDOOR}, {"gor_03", ROOM_OUTDOOR},
    {"gor_04", ROOM_OUTDOOR},
    /* Petal Meadows, Petalburg and the road east (not Shhwonk Fortress's halls and courts: hei_03, hei_05,
       hei_07 to hei_12) */
    {"hei_00", ROOM_OUTDOOR}, {"hei_13", ROOM_OUTDOOR}, {"hei_01", ROOM_OUTDOOR}, {"nok_00", ROOM_OUTDOOR},
    {"nok_01", ROOM_OUTDOOR}, {"hei_02", ROOM_OUTDOOR}, {"hei_04", ROOM_OUTDOOR}, {"hei_06", ROOM_OUTDOOR},
    /* Hooktail Castle: the moat outside its wall and the tower's rampart (gon_10) outdoors; the windows of the
       entrance hall, the long halls (gon_02, gon_09), the stair rooms (gon_04, gon_05), the armoury (gon_12) and
       the tower top's hall (gon_11), the cells (gon_03, gon_06, their barred windows). Its pit, crushers and the rooms with no window keep the game's
       (gon_07, gon_08, gon_13); Hooktail's battle its own. */
    {"gon_01", ROOM_OUTDOOR}, {"gon_10", ROOM_OUTDOOR}, {"gon_00", ROOM_WINDOWS}, {"gon_02", ROOM_WINDOWS},
    {"gon_04", ROOM_WINDOWS}, {"gon_05", ROOM_WINDOWS}, {"gon_09", ROOM_WINDOWS}, {"gon_11", ROOM_WINDOWS},
    {"gon_12", ROOM_WINDOWS}, {"gon_03", ROOM_WINDOWS}, {"gon_06", ROOM_WINDOWS},
    /* Shhwonk Fortress's halls with a shaft of sun from a window out of the picture (hei_03, hei_05, hei_07) */
    {"hei_03", ROOM_SHAFTS}, {"hei_05", ROOM_SHAFTS}, {"hei_07", ROOM_SHAFTS},
    /* the Great Tree (open to the sky between its trunks: the whole room takes the hour, inGreatTree) */
    {"mri_01", ROOM_WINDOWS}, {"mri_02", ROOM_WINDOWS}, {"mri_03", ROOM_WINDOWS},
    {"mri_04", ROOM_WINDOWS}, {"mri_05", ROOM_WINDOWS}, {"mri_06", ROOM_WINDOWS}, {"mri_07", ROOM_WINDOWS},
    {"mri_08", ROOM_WINDOWS}, {"mri_09", ROOM_WINDOWS}, {"mri_10", ROOM_WINDOWS}, {"mri_11", ROOM_WINDOWS},
    {"mri_12", ROOM_WINDOWS}, {"mri_13", ROOM_WINDOWS}, {"mri_14", ROOM_WINDOWS}, {"mri_15", ROOM_WINDOWS},
    {"mri_16", ROOM_WINDOWS}, {"mri_17", ROOM_WINDOWS}, {"mri_18", ROOM_WINDOWS}, {"mri_19", ROOM_WINDOWS},
    {"mri_20", ROOM_WINDOWS},
    /* Boggly Woods and the Great Tree's outside; Flurrie's house (win_04, win_05) has the sky in its windows */
    {"win_00", ROOM_OUTDOOR}, {"win_01", ROOM_OUTDOOR}, {"win_02", ROOM_OUTDOOR}, {"win_03", ROOM_OUTDOOR},
    {"win_06", ROOM_OUTDOOR}, {"mri_00", ROOM_OUTDOOR}, {"win_04", ROOM_WINDOWS}, {"win_05", ROOM_WINDOWS},
    /* the blimp's flight and Glitzville's plaza */
    {"tou_00", ROOM_OUTDOOR}, {"tou_01", ROOM_OUTDOOR},
    /* Keelhaul Key's shore, jungle and bridge; the grotto's mouth onto the sea */
    {"muj_00", ROOM_OUTDOOR}, {"muj_01", ROOM_OUTDOOR}, {"muj_02", ROOM_OUTDOOR}, {"muj_03", ROOM_OUTDOOR},
    {"muj_04", ROOM_OUTDOOR}, {"muj_05", ROOM_OUTDOOR}, {"muj_10", ROOM_WINDOWS},
    /* Mario Bros.' house, outside and in (its prologue and epilogue scenes keep the story's own time: kSceneHeld) */
    {"aaa_00", ROOM_OUTDOOR},
    /* Poshley Heights, the Sanctum indoors */
    {"pik_00", ROOM_OUTDOOR}, {"pik_01", ROOM_OUTDOOR}, {"pik_04", ROOM_OUTDOOR}, {"pik_02", ROOM_INDOOR},
    {"pik_03", ROOM_INDOOR},
    /* Fahr Outpost and its fields */
    {"bom_00", ROOM_OUTDOOR}, {"bom_01", ROOM_OUTDOOR}, {"bom_02", ROOM_OUTDOOR}, {"bom_03", ROOM_OUTDOOR},
    {"bom_04", ROOM_OUTDOOR},
};

/* The places whose story fixes the time of day, held at it whatever the hour (a playtester's ask): no look is
 * drawn and the on-screen time steps aside there (daynight_clock_aurora.c), the place being at its own hour. Held
 * ahead of everything, the tests' every-room switch too. By area (the map's prefix), each checked at noon and
 * midnight on the clock. The rest of the field's areas are the clock's (kRooms) or indoors, the game's own picture
 * (and the clock shown: indoors keeps the day's hour). */
typedef struct Held {
    const char* prefix;
    const char* what; /* for the log */
} Held;
static const Held kHeld[] = {
    {"usu_", "Twilight Town's twilight"},
    {"gra_", "Twilight Trail's twilight"},
    {"jin_", "Creepy Steeple's twilight"},
    {"hom_", "Riverside Station's dusk"},
    {"eki_", "Riverside Station's dusk"},
    {"rsh_", "the Excess Express's own cars"},
    {"moo_", "the Moon: space"},
    {"aji_", "the X-Naut Fortress: space"},
    {"las_", "the Palace of Shadow's dark"},
    {"end_", "the ending's staff roll"},
    {"jon_", "the Pit of 100 Trials: no sky"},
    {"gor_11", "Rogueport's sea approach: the story's dusk"},
    {"gor_12", "Rogueport's sea approach: the story's sunset"},
};

/* Places that keep their own time only while the story has a scene there (free visits follow the clock): the
 * prologue and the epilogue in Mario Bros.' house (the story's progress then, STORY_STG0_00 to STG0_02 and
 * STG8_END_AFTER_THE_BATTLE to STG9_00) */
typedef struct SceneHeld {
    const char* map;
    int lo, hi; /* the story progress, inclusive */
    const char* what;
} SceneHeld;
static const SceneHeld kSceneHeld[] = {
    {"aaa_00", STORY_STG0_00_PROLOGUE, STORY_STG0_02_MARIOS_HOUSE, "the prologue's own morning"},
    {"aaa_00", STORY_STG8_END_AFTER_THE_BATTLE, STORY_STG9_00_EPILOGUE, "the epilogue's own time"},
};

static const char* heldWhat(const char* map) {
    size_t i;
    if (map == NULL) {
        return NULL;
    }
    for (i = 0; i < sizeof(kHeld) / sizeof(kHeld[0]); i++) {
        if (strncmp(map, kHeld[i].prefix, strlen(kHeld[i].prefix)) == 0) {
            return kHeld[i].what;
        }
    }
    for (i = 0; i < sizeof(kSceneHeld) / sizeof(kSceneHeld[0]); i++) {
        if (strcmp(map, kSceneHeld[i].map) == 0) {
            const int story = swByteGet(GSW_STORY_PROGRESS);
            if (story >= kSceneHeld[i].lo && story <= kSceneHeld[i].hi) {
                return kSceneHeld[i].what;
            }
        }
    }
    return NULL;
}

const char* portDayNightHeldHere(void) {
    return gp != NULL ? heldWhat(gp->currentMapName) : NULL;
}

static int roomKind(const char* map) {
    size_t i;
    if (map == NULL || map[0] == '\0' || heldWhat(map) != NULL) {
        return ROOM_NONE;
    }
    {
        /* tests: $TTYD_DAYNIGHT_ROOMS=all takes every field room as outdoor, =windows as its windows only (the
           classification's captures) */
        static int sAll = -1;
        if (sAll < 0) {
            const char* e = getenv("TTYD_DAYNIGHT_ROOMS");
            sAll = e == NULL ? 0 : strcmp(e, "all") == 0 ? ROOM_OUTDOOR : strcmp(e, "windows") == 0 ? ROOM_WINDOWS : 0;
        }
        if (sAll) {
            return sAll;
        }
    }
    for (i = 0; i < sizeof(kRooms) / sizeof(kRooms[0]); i++) {
        if (strcmp(map, kRooms[i].map) == 0) {
            return kRooms[i].kind;
        }
    }
    return ROOM_NONE;
}

/* ---- the day ---- */

typedef struct Key {
    float hour;
    float light[3], shadow[3], lift[3];
    float saturation;
    float glow[3], glowAmount;
    float sky[3], skyAmount;
    float haze, keep, stars;
} Key;

#define NIGHT                                                                                                     \
    {0.40f, 0.47f, 0.70f}, {0.86f, 0.90f, 1.16f}, {0.014f, 0.020f, 0.042f}, 0.62f, {0.0f, 0.0f, 0.0f}, 0.0f,       \
        {0.045f, 0.070f, 0.170f}, 0.86f, 0.38f, 0.55f, 1.0f
#define DAY                                                                                                       \
    {1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, 1.0f, {0.0f, 0.0f, 0.0f}, 0.0f,                   \
        {0.80f, 0.84f, 0.95f}, 0.0f, 0.0f, 0.0f, 0.0f

static const Key kKeys[] = {
    {0.0f, NIGHT},
    {4.5f, NIGHT},
    /* dawn: a low rose light, the horizon glowing, the last stars */
    {5.75f, {0.86f, 0.76f, 0.78f}, {0.90f, 0.88f, 1.10f}, {0.016f, 0.012f, 0.026f}, 0.90f, {1.0f, 0.62f, 0.55f},
     0.45f, {0.62f, 0.52f, 0.66f}, 0.32f, 0.30f, 0.30f, 0.06f},
    /* morning: a touch of gold and mist */
    {7.0f, {1.02f, 0.99f, 0.94f}, {0.98f, 0.98f, 1.03f}, {0.0f, 0.0f, 0.0f}, 1.02f, {1.0f, 0.86f, 0.70f}, 0.12f,
     {0.86f, 0.88f, 0.95f}, 0.0f, 0.12f, 0.0f, 0.0f},
    {9.0f, DAY},
    {16.0f, DAY},
    /* the golden hour */
    {17.5f, {1.05f, 0.96f, 0.84f}, {0.96f, 0.94f, 1.04f}, {0.0f, 0.0f, 0.0f}, 1.08f, {1.0f, 0.75f, 0.45f}, 0.25f,
     {0.86f, 0.78f, 0.72f}, 0.12f, 0.10f, 0.0f, 0.0f},
    /* sunset: orange light, violet shadows, the horizon aflame */
    {18.75f, {0.92f, 0.68f, 0.50f}, {0.80f, 0.74f, 1.12f}, {0.010f, 0.005f, 0.020f}, 0.95f, {1.0f, 0.55f, 0.28f},
     0.55f, {0.98f, 0.56f, 0.42f}, 0.62f, 0.25f, 0.25f, 0.0f},
    /* the blue hour: the sun gone, the lamps coming on, the first stars */
    {19.75f, {0.56f, 0.58f, 0.78f}, {0.90f, 0.88f, 1.12f}, {0.018f, 0.018f, 0.040f}, 0.76f, {0.85f, 0.45f, 0.45f},
     0.22f, {0.15f, 0.17f, 0.37f}, 0.60f, 0.30f, 0.45f, 0.30f},
    {21.0f, NIGHT},
    {24.0f, NIGHT},
};

static float smooth01(float t) {
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    return t * t * (3.0f - 2.0f * t);
}

/* the look at an hour (0-24) as a flat list of the key's numbers (Key minus its hour): light 0-2, shadow 3-5,
 * lift 6-8, saturation 9, glow 10-12, its amount 13, sky 14-16, its amount 17, haze 18, keep 19, stars 20 */
#define LOOK_N 21
typedef char KeyIsFlat[sizeof(Key) == sizeof(float) * (LOOK_N + 1) ? 1 : -1];
static void lookAt(float hour, float* out) {
    size_t i;
    hour = fmodf(hour, 24.0f);
    if (hour < 0.0f) {
        hour += 24.0f;
    }
    for (i = 0; i + 1 < sizeof(kKeys) / sizeof(kKeys[0]); i++) {
        const Key* a = &kKeys[i];
        const Key* b = &kKeys[i + 1];
        if (hour >= a->hour && hour <= b->hour) {
            const float t = smooth01((hour - a->hour) / (b->hour - a->hour));
            const float* fa = &a->light[0];
            const float* fb = &b->light[0];
            int k;
            for (k = 0; k < LOOK_N; k++) {
                out[k] = fa[k] + (fb[k] - fa[k]) * t;
            }
            return;
        }
    }
    memcpy(out, &kKeys[0].light[0], sizeof(float) * LOOK_N);
}

/* ---- the settings and the hour ---- */

static int *sMode, *sTestHour;

static void declare(void) {
    if (sMode != NULL) {
        return;
    }
    sMode = portSettingsDeclare("daynight", 0, 0, 2);
    sTestHour = portSettingsDeclare("daynight_test_hour", 0, 0, 97);
}

/* the hour now, 0-24 */
static float hourNow(void) {
    static int sEnvRead;
    static float sEnvHour = -1.0f;
    if (!sEnvRead) {
        const char* e = getenv("TTYD_DAYNIGHT_HOUR");
        sEnvRead = 1;
        if (e != NULL && e[0] != '\0') {
            sEnvHour = (float)atof(e);
        }
    }
    if (*sTestHour > 0) {
        return (float)(*sTestHour - 1) / 4.0f;
    }
    if (sEnvHour >= 0.0f) {
        return fmodf(sEnvHour, 24.0f);
    }
    if (*sMode == 1) {
        const time_t t = time(NULL);
        struct tm lt;
#ifdef _WIN32
        localtime_s(&lt, &t);
#else
        localtime_r(&t, &lt);
#endif
        return (float)lt.tm_hour + (float)lt.tm_min / 60.0f + (float)lt.tm_sec / 3600.0f;
    }
    /* Cycle stands still while the game is paused or a menu is up (Start menu, items, map...) */
    portDayNightCycleHold(portIsPaused() || (gp != NULL && winCheck()));
    /* Cycle: the clock's share of its day, moved on by a night's sleep (port/src/common/daynight_sleep_pc.c) */
    return portDayNightCycleHour();
}

float portDayNightHour(void) {
    declare();
    return hourNow();
}

/* ---- each game frame ---- */

static struct {
    u32 frame; /* the game frame last stepped (gp->retraceCount) */
    int started;
    char map[16];
    float look[LOOK_N]; /* eased toward the hour's */
    float weight;       /* the room's share, eased */
    int lastTest;       /* for the log: daynight_test_hour */
    int lastIn;
    int scripted;
    int objsTest;       /* for the log: daynight_test_hour when the room's objects were last listed */
    int kind;          /* the room's (ROOM_OUTDOOR, ROOM_WINDOWS) */
    float house;       /* how far inside a house Mario is, eased (0 the street's look, 1 the indoor one) */
    int battle;        /* a battle's stage is drawn */
    int seq;           /* the sequence of the frame last stepped */
    int unloaded;      /* a map change with the old room gone: nothing to draw on until the field runs */
    char focusTold[16]; /* for the log: the room the camera's distance was told for */
} sState;

/* the street of an outdoor room blacked out by a house's door (evt_door.c: evt_dark, door_dark and the rooms' own
 * copies end at black, alpha 0; on the way there and back a grey, while a door is under way) */
extern s32 DoorFLAG;
static int houseShown(const MapWork* mw, int kind) {
    const GXColor c = mw->entries[0].blend;
    if (kind != ROOM_OUTDOOR || !(mw->entries[0].flags & MAPENT_FLAG_BLEND) || (mw->entries[0].flags & MAPENT_FLAG_COLOR) ||
        c.r != c.g || c.r != c.b) {
        return 0;
    }
    return (c.r == 0 && c.a == 0) || (DoorFLAG != 0 && c.a == 0xFF);
}

/* the room's kind if it takes the time of day now, else ROOM_NONE */
static int roomTakesIt(int* scripted, int battle) {
    const MapWork* mw;
    int kind;
    const int seq = seqGetSeq();
    *scripted = 0;
    /* (SEQ_BATTLE with no stage yet: the field under the closing curtain) */
    if (gp == NULL || (seq != SEQ_GAME && seq != SEQ_MAP_CHANGE && seq != SEQ_BATTLE)) {
        return ROOM_NONE;
    }
    kind = roomKind(gp->currentMapName);
    if (kind == ROOM_NONE) {
        return ROOM_NONE;
    }
    if (battle) {
        return kind; /* (the stage is the fight's own: nothing of the room's map is asked) */
    }
    mw = mapGetWork();
    if (mw != NULL && houseShown(mw, kind)) {
        return ROOM_HOUSE;
    }
    if (mw != NULL && (mw->entries[0].flags & (MAPENT_FLAG_BLEND | MAPENT_FLAG_BLEND2 | MAPENT_FLAG_COLOR)) &&
        /* (the Great Tree's prison fades a cell's near wall away by a white blend's alpha, always on there: no colour) */
        !(strncmp(gp->currentMapName, "mri_", 4) == 0 &&
          !(mw->entries[0].flags & (MAPENT_FLAG_BLEND2 | MAPENT_FLAG_COLOR)) && mw->entries[0].blend.r == 0xFF &&
          mw->entries[0].blend.g == 0xFF && mw->entries[0].blend.b == 0xFF)) {
        *scripted = 1;
        return ROOM_NONE;
    }
    /* a script's fog: on where the map has none, or in a colour of the script's (Hooktail's dark entrance in her
       tower top's hall, gon_11); a map's own fog, and a script moving only its distances, stay the clock's */
    if (mw != NULL && (mw->entries[0].flags & MAPENT_FLAG_FOG)) {
        const MapFileFog* t = mw->entries[0].fogTable;
        const GXColor c = mw->entries[0].fogColor;
        if (t == NULL || !t->enable || c.r != t->color.r || c.g != t->color.g || c.b != t->color.b) {
            *scripted = 1;
            return ROOM_NONE;
        }
    }
    return kind;
}

/* the room left (a door, a fall, a Game Over) under the game's fade out, not covered yet */
static int fadingOut(int seq) {
    return (seq == SEQ_MAP_CHANGE || seq == SEQ_GAME_OVER) && !fadeIsFinish();
}

static void step(void) {
    float want[LOOK_N];
    const u32 frame = gp != NULL ? gp->retraceCount : 0;
    int frames, i, in, scripted, newRoom, snap;
    const int seq = seqGetSeq();
    const int battle = seq == SEQ_BATTLE && gp != NULL && gp->inBattle;
    float hour;
    if (sState.started && frame == sState.frame) {
        return;
    }
    frames = sState.started ? (int)(frame - sState.frame) : 0;
    frames = frames < 0 || frames > 120 ? 120 : frames;
    hour = hourNow();
    lookAt(hour, want);
    if (seq != SEQ_MAP_CHANGE) {
        sState.unloaded = 0;
    } else if (mapGetWork() == NULL || mapGetWork()->entries[0].objects == NULL) {
        sState.unloaded = 1;
    }
    if (sState.started && fadingOut(seq)) {
        /* the room's share as it was (gp may name another room already: a loaded file's) */
        sState.seq = seq;
        sState.frame = frame;
        return;
    }
    in = roomTakesIt(&scripted, battle);
    /* (into and out of a battle as into another room: behind the game's wipe; the whole of a map change once it is
       covered, and the field's first frame after it: the new room's scripts have coloured it by then) */
    newRoom = gp != NULL && (strncmp(sState.map, gp->currentMapName, sizeof(sState.map)) != 0 || battle != sState.battle);
    snap = !sState.started || newRoom || seq == SEQ_MAP_CHANGE || seq == SEQ_GAME_OVER || sState.seq == SEQ_MAP_CHANGE;
    sState.seq = seq;
    sState.battle = battle;
    if (!sState.started) {
        memcpy(sState.look, want, sizeof(want));
    } else {
        /* about two seconds to a new hour's look; the clock's own pace is far slower than this */
        const float k = 1.0f - powf(1.0f - 0.04f, (float)frames);
        for (i = 0; i < LOOK_N; i++) {
            sState.look[i] += (want[i] - sState.look[i]) * k;
        }
    }
    if (in != ROOM_NONE) {
        sState.kind = in; /* (kept while it eases out) */
    }
    if (snap) {
        sState.weight = in ? 1.0f : 0.0f;
        sState.house = in == ROOM_HOUSE ? 1.0f : 0.0f;
    } else {
        /* (the game's own colouring fades over about half a second: this follows it) */
        const float d = 0.06f * (float)frames;
        if (in != ROOM_NONE) {
            sState.house += in == ROOM_HOUSE ? d : -d;
            sState.house = sState.house < 0.0f ? 0.0f : sState.house > 1.0f ? 1.0f : sState.house;
        }
        sState.weight = in ? sState.weight + d : sState.weight - d;
        sState.weight = sState.weight < 0.0f ? 0.0f : sState.weight > 1.0f ? 1.0f : sState.weight;
    }
    if (gp != NULL) {
        strncpy(sState.map, gp->currentMapName, sizeof(sState.map) - 1);
        sState.map[sizeof(sState.map) - 1] = '\0';
    }
    {
        const int test = *sTestHour;
        if (!sState.started || newRoom || test != sState.lastTest || in != sState.lastIn ||
            scripted != sState.scripted) {
            const char* held = heldWhat(sState.map);
            if (held != NULL) {
                printf("[daynight] %02d:%02d in %s: held at its own time (%s)\n", (int)hour,
                       (int)((hour - (int)hour) * 60.0f), sState.map, held);
            } else {
                printf("[daynight] %02d:%02d in %s: %s\n", (int)hour, (int)((hour - (int)hour) * 60.0f),
                       sState.map[0] ? sState.map : "-",
                       battle && in        ? "a battle, at the hour of the room it is fought from"
                       : in == ROOM_HOUSE  ? "in a house, the indoor look of the hour"
                       : in == ROOM_INDOOR ? "indoors, the indoor look of the hour"
                       : in == ROOM_OUTDOOR ? "outdoors, the time of day"
                       : in == ROOM_WINDOWS ? "indoors, the time of day in its windows"
                       : in == ROOM_SHAFTS  ? "indoors, the sun's shafts of light follow the time of day"
                       : scripted           ? "the game's own colours (a script's)"
                                            : "the game's own");
            }
            fflush(stdout);
        }
        sState.lastTest = test;
        sState.lastIn = in;
        sState.scripted = scripted;
    }
    if ((newRoom || *sTestHour != sState.objsTest) && getenv("TTYD_DAYNIGHT_OBJS") != NULL) {
        /* tests: the map's objects, for finding the painted light (shafts, glows); again at each new
           daynight_test_hour, as the room's scripts have them by then */
        const MapWork* mw = mapGetWork();
        if (mw != NULL && mw->entries[0].objects != NULL) {
            int k;
            for (k = 0; k < mw->entries[0].numJoints; k++) {
                const MapObject* o = &mw->entries[0].objects[k];
                const MapFileJoint* j = o->joints;
                const MapMaterial* m = j != NULL && j->partCount > 0 ? j->parts[0].material : NULL;
                const char* tn = m != NULL && m->samplerCount > 0 && m->samplers[0] != NULL &&
                                         m->samplers[0]->tex != NULL && m->samplers[0]->tex->name != NULL
                                     ? m->samplers[0]->tex->name
                                     : "-";
                printf("[dnobj] %s %d: %s flags=%x blend=%d col=%02x%02x%02x%02x mat=%s tex=%s\n", sState.map, k,
                       j != NULL && j->name != NULL ? j->name : "?", (unsigned)o->flags, (int)o->blendMode,
                       o->color.r, o->color.g, o->color.b, o->color.a, m != NULL && m->name != NULL ? m->name : "-",
                       tn);
            }
            fflush(stdout);
        }
    }
    sState.objsTest = *sTestHour;
    sState.frame = frame;
    sState.started = 1;
}

/* the eased look is the game's own picture */
static int lookIsDay(void) {
    float day[LOOK_N];
    int i;
    lookAt(12.0f, day);
    for (i = 0; i < LOOK_N; i++) {
        /* (the sky's colour counts only with its amount, and the haze's) */
        if (i >= 14 && i <= 16) {
            continue;
        }
        if (fabsf(sState.look[i] - day[i]) > 0.004f) {
            return 0;
        }
    }
    return 1;
}

/* a look (lookAt's numbers) share of the way from the day's to itself, with share of its light into the darks; the
 * sky, the haze, the low sun and the stars left out when sky is 0 */
static void softer(float* look, float share, float lift, float sky) {
    float day[LOOK_N];
    int i;
    lookAt(12.0f, day);
    for (i = 0; i <= 9; i++) {
        look[i] = i >= 6 && i <= 8 ? look[i] * lift : day[i] + (look[i] - day[i]) * share;
    }
    look[13] *= sky;
    look[17] *= sky;
    look[18] *= sky;
    look[20] *= sky;
}
#define INDOOR_SHARE 0.60f /* the hour's light inside: lamps are lit, the night is at the windows */
#define BATTLE_SHARE 0.80f
/* (a room in the remake look is painted darker than the GameCube's: the full share left its floors and stairs unread) */
static float indoorShare(void) {
    return portRemake3dRoomActive() ? 0.38f : INDOOR_SHARE;
}

static int sReadsDepth;
static float sBakeSun = 1.0f, sBakeDusk = 0.0f;
static float sGlass[4];

void portDayNightGlass(float rgba[4]) {
    memcpy(rgba, sGlass, sizeof(sGlass));
}

float portDayNightBakeDusk(void) {
    return sBakeDusk;
}

float portDayNightBakeSun(void) {
    return sBakeSun;
}

int portDayNightReadsDepth(void) {
    return sReadsDepth;
}

/* the characters and things this frame drew in the Great Tree, in the world: x, y, z of the middle, radius. Kept until
 * the next frame draws its first (a replayed frame runs the pass again with no draws of its own) */
static float sModels[PORT_DAYNIGHT_MODELS][4];
static int sModelCount, sModelsUsed;

static int inGreatTree(void) {
    return !sState.battle && sState.kind == ROOM_WINDOWS && strncmp(sState.map, "mri_", 4) == 0;
}

/* the Great Tree's own things painted as blue as its sky, by their texture: the prison's bars and the other cage, the
 * tins and bottles of the storeroom, the pond's switch. Their boxes in the world, now (a cell's door swings) */
static int treeBoxes(float (*out)[4]) {
    static const char* const kBlue[] = {"mri_ori_01", "mri_dot_01", "nok_kabe_01", "aji_door_01", "mri_souti_01"};
    const MapWork* mw = mapGetWork();
    int n = 0, k, i;
    if (mw == NULL || mw->entries[0].objects == NULL) {
        return 0;
    }
    for (k = 0; k < mw->entries[0].numJoints && n < PORT_DAYNIGHT_BOXES; k++) {
        MapObject* o = &mw->entries[0].objects[k];
        const MapFileJoint* j = o->joints;
        const MapMaterial* m = j != NULL && j->partCount > 0 ? j->parts[0].material : NULL;
        const char* tex = m != NULL && m->samplerCount > 0 && m->samplers[0] != NULL && m->samplers[0]->tex != NULL
                              ? m->samplers[0]->tex->name
                              : NULL;
        float *lo = out[n * 2], *hi = out[n * 2 + 1];
        for (i = 0; tex != NULL && i < (int)(sizeof(kBlue) / sizeof(kBlue[0])); i++) {
            if (strcmp(tex, kBlue[i]) == 0) {
                break;
            }
        }
        if (tex == NULL || i == (int)(sizeof(kBlue) / sizeof(kBlue[0]))) {
            continue;
        }
        for (i = 0; i < 8; i++) {
            Vec c, w;
            c.x = i & 1 ? j->bboxMax.x : j->bboxMin.x;
            c.y = i & 2 ? j->bboxMax.y : j->bboxMin.y;
            c.z = i & 4 ? j->bboxMax.z : j->bboxMin.z;
            PSMTXMultVec(o->modelWorldMtx, &c, &w);
            lo[0] = i == 0 || w.x - 3.0f < lo[0] ? w.x - 3.0f : lo[0];
            lo[1] = i == 0 || w.y - 3.0f < lo[1] ? w.y - 3.0f : lo[1];
            lo[2] = i == 0 || w.z - 3.0f < lo[2] ? w.z - 3.0f : lo[2];
            hi[0] = i == 0 || w.x + 3.0f > hi[0] ? w.x + 3.0f : hi[0];
            hi[1] = i == 0 || w.y + 3.0f > hi[1] ? w.y + 3.0f : hi[1];
            hi[2] = i == 0 || w.z + 3.0f > hi[2] ? w.z + 3.0f : hi[2];
        }
        /* (a cell's lattice: all that is seen through it too, as its bars are drawn with no depth of their own) */
        lo[3] = strcmp(tex, "mri_dot_01") == 0 ? 1.0f : 0.0f;
        hi[3] = 0.0f;
        n++;
    }
    return n;
}

int portDayNightSignsOver(void) {
    return sReadsDepth && inGreatTree();
}

void portDayNightThing(float x, float y, float z, float radius) {
    int i;
    if (sMode == NULL || *sMode <= 0 || !inGreatTree() || camGetCurPtr() != camGetPtr(CAMERA_3D)) {
        return;
    }
    if (sModelsUsed) {
        sModelsUsed = 0;
        sModelCount = 0;
    }
    for (i = 0; i < sModelCount; i++) { /* (a pose is drawn in up to three stages, others between them: once in the list) */
        const float* m = sModels[i];
        if (m[0] == x && m[1] == y && m[2] == z && m[3] == radius) {
            return;
        }
    }
    if (sModelCount < PORT_DAYNIGHT_MODELS) {
        float* m = sModels[sModelCount++];
        m[0] = x;
        m[1] = y;
        m[2] = z;
        m[3] = radius;
    }
}

void portDayNightPose(int poseId, float (*matrix)[4], float scale) {
    Vec mid, at;
    float h, r;
    if (sMode == NULL || *sMode <= 0 || !inGreatTree()) {
        return;
    }
    h = animPoseGetHeight(poseId);
    r = animPoseGetRadius(poseId);
    /* (its size in the world: the matrix's own scale and the draw's) */
    scale *= sqrtf(matrix[0][1] * matrix[0][1] + matrix[1][1] * matrix[1][1] + matrix[2][1] * matrix[2][1]);
    if (h == 10.0f && r == 10.0f) {
        h = r = 40.0f; /* (a file that names no size, the characters' and some blocks': a person's or a block's) */
        scale = 1.0f;
    }
    mid.x = 0.0f;
    mid.y = h * 0.5f * scale;
    mid.z = 0.0f;
    PSMTXMultVec(matrix, &mid, &at);
    if (strcmp(animPoseGetAnimBaseDataPtr(poseId)->fileName, "MOBJ_BlueSwitch") == 0) {
        r = -h * 0.5f * scale; /* (see-through, so no depth of its own: by its box, portDayNightApply) */
    } else {
        r = sqrtf(h * h + r * r) * 0.575f * scale + 4.0f; /* (to the corners: a block is as deep as wide) */
    }
    portDayNightThing(at.x, at.y, at.z, r > 150.0f ? 150.0f : r);
}

void portDayNightApply(void) {
    PortDayNightParams p;
    CameraEntry* cam;
    float look[LOOK_N], near;
    static float sSeen[PORT_DAYNIGHT_MODELS][4], sBoxes[PORT_DAYNIGHT_BOXES * 2][4];
    sReadsDepth = 0;
    sModelsUsed = 1;
    declare();
    portDayNightClockInit(); /* (the on-screen time's frame hook, once: the game runs by now) */
    if (*sMode <= 0 || portSafeGraphicsAtStart() || !portDayNightAvailable()) {
        sState.started = 0;
        sBakeSun = 1.0f;
        sBakeDusk = 0.0f;
        sGlass[3] = 0.0f;
        portDayNightShafts(0.0f, 0.0f);
        return;
    }
    step();
    {
        float fade = 0.0f, dusk = 0.0f;
        if (sState.weight > 0.001f && !lookIsDay() && !sState.battle) {
            fade = sState.look[17] / 0.86f;
            fade = sState.weight * (fade < 0.0f ? 0.0f : fade > 1.0f ? 1.0f : fade);
            dusk = sState.look[13] / 0.55f;
            dusk = dusk < 0.0f ? 0.0f : dusk > 1.0f ? 1.0f : dusk;
        }
        portDayNightShafts(fade, dusk);
        {
            /* the sun a room's bake holds is daylight only in the rooms checked by eye: Hooktail Castle's and
             * Shhwonk Fortress's. Elsewhere it can be the room's own light (Flurrie's house: the chandelier's), in the
             * same channel of the same map, so those rooms keep their bake at every hour */
            const int daylit = (sState.kind == ROOM_WINDOWS || sState.kind == ROOM_SHAFTS) &&
                               (strncmp(sState.map, "gon_", 4) == 0 || strncmp(sState.map, "hei_", 4) == 0);
            sBakeSun = daylit ? 1.0f - fade : 1.0f;
            sBakeDusk = daylit ? dusk * sState.weight : 0.0f;
        }
        {
            int i;
            for (i = 0; i < 3; i++) {
                const float v = sState.look[14 + i] * 1.4f; /* (as the far sky's: the sky's colour over white) */
                sGlass[i] = v > 1.0f ? 1.0f : v;
            }
            /* (not the Great Tree: its whole far layer takes the sky already, and its lamp is named as glass) */
            sGlass[3] = !sState.battle && sState.kind == ROOM_WINDOWS && !inGreatTree() && !lookIsDay()
                            ? sState.weight * sState.look[17]
                            : 0.0f;
        }
    }
    if (sState.weight <= 0.001f || lookIsDay() || sState.unloaded) {
        return;
    }
    /* one view only: split screen's two and stereoscopic 3D's eyes are left the game's */
    if (portSplitScreenShown() || portStereoMode() != PORT_STEREO_OFF) {
        return;
    }
    cam = camGetPtr(CAMERA_3D);
    if (cam == NULL || (cam->flags & CAM_FLAG_HIDDEN) || cam->projType != GX_PERSPECTIVE) {
        return;
    }
    memset(&p, 0, sizeof(p));
    memcpy(look, sState.look, sizeof(look));
    near = 1.0f;
    if (sState.battle) {
        softer(look, sState.kind == ROOM_OUTDOOR || sState.kind == ROOM_HOUSE ? BATTLE_SHARE : indoorShare(), 0.5f, 0.0f);
    } else if (sState.kind == ROOM_SHAFTS || sState.kind == ROOM_INDOOR) {
        softer(look, indoorShare(), 0.4f, 0.0f);
    } else if (sState.kind == ROOM_WINDOWS) {
        near = indoorShare(); /* (what is seen through the windows takes the whole hour) */
    } else if (sState.house > 0.0f) {
        /* (the blacked-out street stays black: no sky's light into it) */
        float in[LOOK_N];
        int i;
        memcpy(in, look, sizeof(in));
        softer(in, indoorShare(), 0.0f, 0.0f);
        for (i = 0; i < LOOK_N; i++) {
            look[i] += (in[i] - look[i]) * sState.house;
        }
    }
    memcpy(p.light, &look[0], sizeof(p.light));
    memcpy(p.shadow, &look[3], sizeof(p.shadow));
    memcpy(p.lift, &look[6], sizeof(p.lift));
    p.saturation = look[9];
    memcpy(p.glow, &look[10], sizeof(p.glow));
    p.glowAmount = look[13];
    memcpy(p.sky, &look[14], sizeof(p.sky));
    p.skyAmount = look[17];
    p.haze = look[18];
    p.keep = look[19];
    p.stars = strncmp(sState.map, "bom_", 4) == 0 ? 0.0f : look[20]; /* (Fahr Outpost's sky is overcast: no stars) */
    p.weight = sState.weight;
    if (p.stars <= 0.0f && look[20] > 0.3f) {
        static char sNoStars[16];
        if (strncmp(sNoStars, sState.map, sizeof(sNoStars)) != 0) { /* (once a room) */
            memcpy(sNoStars, sState.map, sizeof(sNoStars));
            printf("[daynight] no stars in %s: its sky is overcast\n", sState.map);
            fflush(stdout);
        }
    }
    p.nearShare = near;
    p.panes = 0.0f;
    if (inGreatTree()) {
        /* the Great Tree: its sky is the blue between the trunks, its light the day's, so all of the room takes the
           hour evenly, the people in it too. (Only its blue and white parts did before: the bushes turned blue but for
           their feet, and Mario's gloves, Goombella's eyes and his overalls with them, all else in daylight) */
        int i;
        p.panes = 2.0f;
        p.boxCount = treeBoxes(sBoxes);
        p.boxes = sBoxes;
        p.nearShare = 0.88f; /* (a little of its own light: it is a dim place already) */
        for (i = 0; i < sModelCount; i++) {
            Vec w, v;
            w.x = sModels[i][0];
            w.y = sModels[i][1];
            w.z = sModels[i][2];
            if (sModels[i][3] < 0.0f) { /* (a see-through block: its box, and what is seen through it) */
                if (p.boxCount < PORT_DAYNIGHT_BOXES) {
                    float *lo = sBoxes[p.boxCount * 2], *hi = sBoxes[p.boxCount * 2 + 1];
                    int k;
                    for (k = 0; k < 3; k++) {
                        lo[k] = sModels[i][k] + sModels[i][3];
                        hi[k] = sModels[i][k] - sModels[i][3];
                    }
                    lo[3] = 1.0f;
                    hi[3] = 0.0f;
                    p.boxCount++;
                }
                continue;
            }
            PSMTXMultVec(cam->view, &w, &v);
            if (-v.z + sModels[i][3] < 1.0f) {
                continue; /* (behind the camera) */
            }
            sSeen[p.modelCount][0] = v.x;
            sSeen[p.modelCount][1] = v.y;
            sSeen[p.modelCount][2] = v.z;
            sSeen[p.modelCount++][3] = sModels[i][3];
        }
        p.models = sSeen;
        for (i = 0; i < 3; i++) {
            p.eye[i] = -(cam->view[0][i] * cam->view[0][3] + cam->view[1][i] * cam->view[1][3] +
                         cam->view[2][i] * cam->view[2][3]);
        }
    }
    {
        int r, c;
        for (r = 0; r < 3; r++) {
            for (c = 0; c < 3; c++) {
                p.rot[r * 3 + c] = cam->view[r][c];
            }
        }
    }
    {
        Vec at;
        PSMTXMultVec(cam->view, &cam->cameraAt, &at);
        p.focus = -at.z > 50.0f ? -at.z : 50.0f;
        if (strncmp(sState.focusTold, sState.map, sizeof(sState.map)) != 0) { /* (once a room) */
            memcpy(sState.focusTold, sState.map, sizeof(sState.map));
            printf("[daynight] the camera's target %.0f away\n", p.focus);
            fflush(stdout);
        }
    }
    GXSetViewport(cam->viewport[0], cam->viewport[1], cam->viewport[2], cam->viewport[3], cam->viewport[4],
                  cam->viewport[5]);
    GXSetProjection(cam->projection, GX_PERSPECTIVE);
    sReadsDepth = 1;
    portDayNightDraw(&p);
}
