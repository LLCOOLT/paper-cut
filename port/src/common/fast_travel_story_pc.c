/* Fast travel and the story's walk home (port/include/port/fast_travel_story.h; GitHub #149). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "port/area_maps.h"
#include "port/fast_travel.h"
#include "port/fast_travel_story.h"
#include "port/open_world.h"
#include "port/resume.h" /* (portGlitzGuardComing) */
#include "port/special_places.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "mario/mariost.h"

/* The steps the walk out of a place passes, by the story value that waits on each (include/evt/evt_story.h), the
 * room whose init plays it and the way in the trip takes (the scene's own spot already reached through it), and the
 * places a trip can go to without passing it (prefixes of map names: the place itself, the rooms beyond it).
 * Each was read from the room's own script; the steps the game moves Mario through itself (the Peach and Bowser
 * interludes and the rooms they hand Mario back in: the Punies' thanks in mri_00, Rawk Hawk in tou_02, the mayor in
 * usu_00; Koops's goodbye by nok_01's "nokotarou" way, chapter 5's sail home to gor_00 and its homecoming, chapter 6's
 * train into gor_04) have no row: no trip can be asked for in them. */
static const struct {
    int story;
    const char* map;
    const char* hit;
    const char* keep[12];
    const char* what;
} kStops[] = {
    /* chapter 1: Koops has left Petalburg; Peach's mail comes as Mario walks west of x = 200 in hei_01 on his way to
       Rogueport (hei_01.c peach_mail, spawned by the init at STORY_STG1_20_KOOPS_LEAVES). Its west way is past that
       spot. Petalburg and the meadows east of it are this side of it; not Hooktail Castle, whose way out is the
       pipe to hei_00 (past the spot: on to the sewers' pipe there), nor hei_13 (between hei_01 and hei_00) */
    {STORY_STG1_20_KOOPS_LEAVES,
     "hei_01",
     "w_bero",
     {"nok", "hei_02", "hei_03", "hei_04", "hei_05", "hei_06", "hei_07", "hei_08", "hei_09", "hei_10", "hei_11",
      "hei_12"},
     "chapter 1: Peach's mail in Petal Meadows"},
    /* chapter 2: the Punies have thanked Mario (mri_00.c mario_see_you); Peach's mail comes as he walks to the front
       of win_01's path, left or right of its middle (win_01.c peach_mail, at STORY_STG2_26_PRAISE_FROM_THE_PUNI). Its
       east way is there. The Great Tree is this side of it */
    {STORY_STG2_26_PRAISE_FROM_THE_PUNI, "win_01", "e_bero", {"mri", NULL}, "chapter 2: Peach's mail in Boggly Woods"},
    /* chapter 3: back from Glitzville by the blimp (gor_04); Peach's mail comes as Mario walks south of z = -300 in
       gor_03 (gor_03.c peach_mail, at STORY_STG3_34_RETURN_TO_ROGUEPORT), its south way past it */
    {STORY_STG3_34_RETURN_TO_ROGUEPORT, "gor_03", "s_bero", {"tou", "gor_04", NULL}, "chapter 3: Peach's mail in Rogueport"},
    /* chapter 4: the mayor has said goodbye; Peach's mail comes as Mario comes into tik_07 from Twilight Town's pipe
       (tik_07.c peach_mail, at STORY_STG4_16_LEAVING_TWILIGHT_TOWN, any way in) */
    {STORY_STG4_16_LEAVING_TWILIGHT_TOWN, "tik_07", "n_bero", {"usu", "gra", "jin", "tik_08", NULL},
     "chapter 4: Peach's mail in the sewers"},
    /* chapter 5: home from Keelhaul Key on Cortez's ship (the game's own: muj_00 to gor_00, the homecoming at
       STORY_STG5_58_FAIR_WINDS); Peach's mail comes as Mario walks onto the dock (z <= 250, x <= -120: gor_00.c
       peach_mail, at STORY_STG5_59_ROGUEPORT_DOCK). No way into gor_00 is there (its only one is the plaza's, n_bero),
       so a trip from gor_00 is refused until he has walked there, and one from elsewhere ends at n_bero saying so.
       Keelhaul Key is this side of it (Cortez sails both ways from STORY_STG5_58_FAIR_WINDS) */
    {STORY_STG5_59_ROGUEPORT_DOCK, "gor_00", "n_bero", {"muj", "dou", NULL}, "chapter 5: Peach's mail on the dock"},
    /* chapter 6: off the train at Rogueport Station; Peach's mail comes as Mario walks east of x = -275 in gor_04
       (gor_04.c peach_mail, at STORY_STG6_56_ROGUEPORT_STATION), its south way past it */
    {STORY_STG6_56_ROGUEPORT_STATION, "gor_04", "s_bero", {NULL}, "chapter 6: Peach's mail at the station"},
    /* chapter 7: Lord Crump beaten and Bowser's interlude over, Mario back in the fortress; coming into TEC's room
       plays TEC's farewell and the last mail (aji_17.c aji_17_init_evt, evt_last, at
       STORY_STG7_25_00_1_BOWSER_POSHLEY_SANCTUM, any way in) */
    {STORY_STG7_25_00_1_BOWSER_POSHLEY_SANCTUM, "aji_17", "w_bero", {NULL}, "chapter 7: TEC's farewell"},
    /* chapter 7: the last mail read; the teleporter in aji_07 goes to moo_04 then, whose init plays the hideout's
       explosion and sets STORY_STG7_26_THE_HIDEOUT_EXPLODES, then takes Mario to the sewers' teleporter (aji_07.c
       tensou_ride, moo_04.c moo_04_init_evt): the trip goes as that ride (moo_04 is a scene map, no way in) */
    {STORY_STG7_25_THE_LAST_MAIL, "moo_04", "", {NULL}, "chapter 7: the hideout explodes"},
};
#define STOP_ROWS ((int)(sizeof(kStops) / sizeof(kStops[0])))

static int sWaits = -1; /* the story value the last stop asked waits on */

/* Mid-chapter steps: a room whose init plays a scene on coming in at exactly one story value, and that value moves
 * on only there (rels/<area>/src/<room>.c, each room's init: the sweep of every init that starts a story-setting
 * event under IF_INT_EQUAL on the story; the interludes' rooms left out, no trip is asked in them; the Palace's
 * late rooms are refused anyway; Hooktail Castle's falling ceiling, gon_06, a trap that holds Mario's keys, is left to
 * the walk). A trip in the same area (the rooms around the step) while the story waits there
 * stops in the step's room first, through the first way Mario knows into it, so the scene plays, then goes on;
 * a trip to another area doesn't (the step stays ahead, as on foot). Where the scene waits for a way in or a walk,
 * the trip ends in the room (stopFrame), never past it. */
static const struct {
    int story;
    const char* map;
    const char* what;
} kMid[] = {
    {STORY_STG1_31_FRANKLYS_HOUSE, "tik_04", "chapter 2: the Puni's second glimpse"},
    {STORY_STG1_32_PUNI_ENCOUNTER_2, "tik_03", "chapter 2: the Puni's plea"},
    {STORY_STG1_END_TO_STAGE_2, "win_06", "chapter 2: Boggly Woods"},
    {STORY_STG2_02_TO_THE_GREAT_TREE, "mri_00", "chapter 2: the Great Tree"},
    {STORY_STG2_03_02_SEALED_ENTRANCE_2, "win_05", "chapter 2: Flurrie's cloud"},
    {STORY_STG2_03_03_FLURRIE_INTRO, "win_03", "chapter 2: Flurrie's lost item"},
    {STORY_STG2_03_05_TO_FLURRIES_PLACE, "win_03", "chapter 2: Flurrie's house"},
    {STORY_STG2_04_PLANE_PANEL, "win_04", "chapter 2: meeting Flurrie"},
    {STORY_STG2_05_A_SHY_FLURRIE, "win_04", "chapter 2: a shy Flurrie"},
    {STORY_STG2_05_02_FLURRIE_REQUEST, "win_00", "chapter 2: the Shadow Sirens' picture"},
    {STORY_STG2_06_THE_SKETCH, "win_00", "chapter 2: the Shadow Sirens"},
    {STORY_STG2_07_MARIO_VS_SHADOW_SIRENS, "win_00", "chapter 2: the Shadow Sirens beaten"},
    {STORY_STG2_10_SECRET_ENTRANCE_REVEALED, "mri_01", "chapter 2: the X-Nauts in the tree"},
    {STORY_STG2_11_X_NAUT_BATTLE, "mri_01", "chapter 2: the rival"},
    {STORY_STG2_12_RIVAL_ARRIVAL, "mri_04", "chapter 2: a dark figure"},
    {STORY_STG2_12_01_A_DARK_FIGURE, "mri_03", "chapter 2: the Puni Elder imprisoned"},
    {STORY_STG2_12_02_PUNI_ELDER_IMPRISONED, "mri_04", "chapter 2: Ms. Mowz"},
    {STORY_STG2_14_PUNI_ELDER_FREED, "mri_01", "chapter 2: the Punies join"},
    {STORY_STG2_16_PUNI_ELDER_POWERS, "mri_06", "chapter 2: the bubbles"},
    {STORY_STG2_18_JABBLE, "mri_03", "chapter 2: the blue cell"},
    {STORY_STG2_19_INSIDE_THE_BLUE_CELL, "mri_03", "chapter 2: Punio and Petuni"},
    {STORY_STG2_21_06_WATER_SWITCH, "mri_14", "chapter 2: Lord Crump"},
    {STORY_STG2_23_TIME_BOMB_ACTIVATED, "mri_15", "chapter 2: the X-Nauts' fight"},
    {STORY_STG2_23_01_X_NAUT_BATTLE, "mri_01", "chapter 2: the boss"},
    {STORY_STG2_24_BOSS_BATTLE, "mri_01", "chapter 2: the boss beaten"},
    {STORY_STG2_41_FRANKLYS_HOUSE, "gor_03", "chapter 3: Don Pianta"},
    {STORY_STG3_20_05_MAJORS_4TH_PL, "tou_04", "chapter 3: Rawk Hawk's warning"},
    {STORY_STG4_11_02_WAITING_DOOPLISS, "usu_00", "chapter 4: Vivian"},
    {STORY_STG4_15_03_THE_RUBY_STAR, "usu_00", "chapter 4: the Shadow Sirens and Doopliss"},
    {STORY_STG5_19_01_ENTERING_THE_GROTTO, "dou_01", "chapter 5: Cortez's call"},
    {STORY_STG5_29_WAVE_DODGING, "dou_11", "chapter 5: the shipwrecked sailors"},
    {STORY_STG5_30_SHIPWRECKED_SAILORS, "muj_10", "chapter 5: Four Eyes"},
    {STORY_STG5_31_FOUR_EYES, "muj_11", "chapter 5: Cortez's warning"},
    {STORY_STG5_32_CORTEZS_WARNING, "muj_12", "chapter 5: Cortez and the treasure"},
    {STORY_STG5_40_TRUE_IDENTITY, "muj_12", "chapter 5: the true identity"},
    {STORY_STG5_41_RETURN_TO_THE_GROTTO, "muj_10", "chapter 5: all aboard"},
};
#define MID_ROWS ((int)(sizeof(kMid) / sizeof(kMid[0])))

static char sMidHit[32];

static int rulesOn(void);

/* the mid-chapter step a trip to map stops for now (its way in in sMidHit), or -1 */
static int midFor(const char* map) {
    const int s = swByteGet(GSW_STORY_PROGRESS);
    int i, k, room, way;
    if (map == NULL || map[0] == '\0' || gp == NULL || !rulesOn() || portOpenOn() || portSpecialVisiting() >= 0) {
        return -1;
    }
    for (i = 0; i < MID_ROWS; i++) {
        if (kMid[i].story != s) {
            continue;
        }
        if (strncmp(map, kMid[i].map, 3) != 0 || strncmp(map, kMid[i].map, 6) == 0 ||
            strncmp(gp->currentMapName, kMid[i].map, 6) == 0) {
            return -1; /* (another area; the room itself; Mario in it: the scene is his to walk to) */
        }
        room = portAreaRoomFind(kMid[i].map);
        way = -1;
        for (k = 0; room >= 0 && k < portAreaExitCount && way < 0; k++) {
            if (portAreaExits[k].room == room && portAreaExits[k].hit != NULL && portTravelWayKnown(k)) {
                way = k;
            }
        }
        if (way < 0) {
            return -1; /* (a room Mario has never been in: the walk there is still ahead of him) */
        }
        snprintf(sMidHit, sizeof(sMidHit), "%s", portAreaExits[way].hit != NULL ? portAreaExits[way].hit : "");
        return i;
    }
    return -1;
}

/* $TTYD_TRAVEL_NO_RULES=1 (the sweeps): no stops either */
static int rulesOn(void) {
    const char* v = getenv("TTYD_TRAVEL_NO_RULES");
    return v == NULL || atoi(v) == 0;
}

static int inKeep(int row, const char* map) {
    int i;
    for (i = 0; i < 12 && kStops[row].keep[i] != NULL; i++) {
        if (strncmp(map, kStops[row].keep[i], strlen(kStops[row].keep[i])) == 0) {
            return 1;
        }
    }
    return 0;
}

/* the row whose step a trip to map would pass now, or -1 */
static int rowFor(const char* map) {
    const int s = swByteGet(GSW_STORY_PROGRESS);
    int i;
    if (map == NULL || map[0] == '\0' || gp == NULL || !rulesOn() || portOpenOn() || portSpecialVisiting() >= 0) {
        return -1;
    }
    for (i = 0; i < STOP_ROWS; i++) {
        if (kStops[i].story == s) {
            /* (the room itself: the scene plays as Mario comes in or walks on; the places this side of it) */
            return strncmp(map, kStops[i].map, 6) == 0 || inKeep(i, map) ? -1 : i;
        }
    }
    return -1;
}

static int inStopRoom(int row) {
    return gp != NULL && strncmp(gp->currentMapName, kStops[row].map, 6) == 0;
}

/* the row a trip to map stops for now, or -1: not when Mario is in its room already (portTravelStoryArriveRefusal) */
static int stopFor(const char* map) {
    const int row = rowFor(map);
    return row >= 0 && !inStopRoom(row) ? row : -1;
}

static const char kWalkOn[] = "Not yet: a story scene waits in this room. Walk on first.";

const char* portTravelStoryArriveRefusal(int room) {
    const int row = room >= 0 && room < portAreaRoomCount ? rowFor(portAreaRooms[room].map) : -1;
    return row >= 0 && inStopRoom(row) ? kWalkOn : NULL;
}

const char* portTravelStoryWalkOn(void) {
    return kWalkOn;
}

int portTravelStoryStop(const char* map, char* stopMap, int stopMapSize, char* stopHit, int stopHitSize) {
    const int row = stopFor(map);
    if (row < 0) {
        const int m = rowFor(map) < 0 ? midFor(map) : -1;
        if (m < 0) {
            return 0;
        }
        snprintf(stopMap, (size_t)stopMapSize, "%s", kMid[m].map);
        snprintf(stopHit, (size_t)stopHitSize, "%s", sMidHit);
        sWaits = kMid[m].story;
        printf("[travel] story stop: %s %s first (%s, story %d), then %s\n", kMid[m].map, sMidHit[0] ? sMidHit : "-",
               kMid[m].what, kMid[m].story, map);
        fflush(stdout);
        return 1;
    }
    snprintf(stopMap, (size_t)stopMapSize, "%s", kStops[row].map);
    snprintf(stopHit, (size_t)stopHitSize, "%s", kStops[row].hit);
    sWaits = kStops[row].story;
    printf("[travel] story stop: %s %s first (%s, story %d), then %s\n", kStops[row].map,
           kStops[row].hit[0] ? kStops[row].hit : "-", kStops[row].what, kStops[row].story, map);
    fflush(stdout);
    return 1;
}

int portTravelStoryStopWaits(void) {
    return sWaits;
}

const char* portTravelStoryStopHint(int room) {
    if (room < 0 || room >= portAreaRoomCount ||
        (stopFor(portAreaRooms[room].map) < 0 &&
         (rowFor(portAreaRooms[room].map) >= 0 || midFor(portAreaRooms[room].map) < 0))) {
        return NULL;
    }
    return "Story scene on the way";
}

const char* portTravelGuardComing(void) {
    /* chapter 3 and after: a match booked at a locker room's terminal, and Security fetches Mario (tou.c and tou_10.c
       evt_gardman, spawned by the terminal alone). A trip left the guard behind and kept the booking: the terminal
       only repeated it, nobody came, and at the first match the door was shut too */
    return portGlitzGuardComing() ? "Not yet: a match is booked. Go with the guard." : NULL;
}

const char* portTravelStoryHeld(void) {
    if (rulesOn() && portTravelGuardComing() != NULL) {
        return portTravelGuardComing();
    }
    /* chapter 7: back from the Moon, in the sewers' teleporter house; Professor Frankly's scene plays as its door
       closes behind Mario on his way out (tik_00.c evt_door_04_close at STORY_STG7_26_THE_HIDEOUT_EXPLODES), and no
       way in stands in for that door. Until then the pedestal by the Thousand-Year Door waits */
    if (gp != NULL && rulesOn() && !portOpenOn() && swByteGet(GSW_STORY_PROGRESS) == STORY_STG7_26_THE_HIDEOUT_EXPLODES &&
        strncmp(gp->currentMapName, "tik_00", 6) == 0) {
        return "Not yet: walk out through the door first.";
    }
    return NULL;
}

void portTravelStoryLeaving(const char* map) {
    const char* from = gp != NULL ? gp->currentMapName : NULL;
    const int s = swByteGet(GSW_STORY_PROGRESS);
    if (from == NULL || map == NULL || !rulesOn()) {
        return;
    }
    /* out of the Great Tree after its boss: the pipe home's exit script (mri_00.c out_dokan_1) marks the tree left,
       so the Punies go back inside (mri_00's and mri_01's inits), and lets Jabbi's mushroom and Petuni's quiz egg be
       had again */
    if (strncmp(from, "mri", 3) == 0 && strncmp(map, "mri", 3) != 0 && s >= STORY_STG2_25_AFTER_THE_BOSS_BATTLE) {
        if (!swGet(GSWF_MRI_LEFT_TREE_AFTER_STG2)) {
            printf("[travel] story: out of the Great Tree after chapter 2 (the pipe home's flags)\n");
            fflush(stdout);
        }
        swSet(GSWF_MRI_LEFT_TREE_AFTER_STG2);
        swClear(GSWF_MRI04_JABBI_MUSHROOM_GIVEN);
        swClear(GSWF_MRI01_PETUNI_QUIZ_EGG_GIVEN);
    }
    /* out of mri_15 after the X-Nauts' fight: its pipe's exit script (mri_15.c evt_dokan) marks Lord Crump gone */
    if (strncmp(from, "mri_15", 6) == 0 && s >= STORY_STG2_24_BOSS_BATTLE && !swGet(GSWF_MRI15_CRUMP_GONE)) {
        swSet(GSWF_MRI15_CRUMP_GONE);
        printf("[travel] story: out of mri_15 (its pipe's flag: Lord Crump gone)\n");
        fflush(stdout);
    }
    /* out of Grubba's office, or the air duct to it (tou_13, from the champion's room), and not to the other: the
       office's north door's exit script (tou_05.c n_bero_match_reset) calls off a match signed up for and not fought.
       Not chapter 3's title match on its way to the ring (its opening not seen yet): the ring needs it, and the walk
       never passes the office then */
    if ((strncmp(from, "tou_05", 6) == 0 || strncmp(from, "tou_13", 6) == 0) && strncmp(map, "tou_05", 6) != 0 &&
        strncmp(map, "tou_13", 6) != 0 && swGet(GSWF_TOU_MATCH_RESERVED) && !swGet(GSWF_TOU_TITLE_MATCH_RESERVED) &&
        (s != STORY_STG3_21_1ST_MATCH_WITH_RAWK_HAWK || swGet(GSWF_TOU_CHAMP_OPENING_SEEN))) {
        swClear(GSWF_TOU_MATCH_RESERVED);
        printf("[travel] story: out of Grubba's %s (the match signed up for is called off)\n",
               strncmp(from, "tou_13", 6) == 0 ? "duct" : "office");
        fflush(stdout);
    }
}

void portTravelStoryTestFrame(void) {
    static int frames, done, after;
    static const char* to;
    int room, way = -1, k;
    if (done) {
        return;
    }
    if (frames == 0) {
        const char* a = getenv("TTYD_TRAVEL_TO_AFTER");
        to = getenv("TTYD_TRAVEL_TO");
        after = a != NULL ? atoi(a) : 600;
        if (to == NULL || to[0] == '\0') {
            done = 1;
            return;
        }
        frames = 1;
    }
    if (seqGetSeq() != SEQ_GAME || ++frames < after) {
        return; /* (frames in the field: the warp's map loaded) */
    }
    done = 1;
    room = portAreaRoomFind(to);
    for (k = 0; room >= 0 && k < portAreaExitCount && way < 0; k++) {
        if (portAreaExits[k].room == room && portTravelWayKnown(k)) {
            way = k;
        }
    }
    printf("[travel] test: a trip to %s\n", to);
    fflush(stdout);
    portTravelRequest(way >= 0 ? way : portTravelFirstWay(room));
}
