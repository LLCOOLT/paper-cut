/* The rule of the story's one-way stretches (port/include/port/story_line_rule.h). */
#include <stdio.h>
#include <string.h>
#include "port/story_line.h"
#include "port/story_line_rule.h"
#include "evt/evt_story.h"

#define AT_RIVERSIDE(s) ((s) >= STORY_STG6_27_RIVERSIDE_STATION && (s) <= STORY_STG6_42_DRAWBRIDGE_DOWN)

static int in(const char* map, const char* area) {
    return map != NULL && strncmp(map, area, strlen(area)) == 0;
}

/* The cars the story's own scripts move Mario through, by the story value (src/event.c's rows, and the changes in
 * rels/rsh and rels/hom that set the next value): day 1's morning, afternoon and night, day 2's morning, Riverside
 * Station with the afternoon's cars beside its platform (hom_00.c's doors), its night, day 3's morning. */
char portStoryLineCar(int s) {
    static const struct {
        int from;
        char part;
    } kCars[] = {
        {STORY_STG6_00_START, 'a'},
        {STORY_STG6_07_SYLVIA, 'b'},
        {STORY_STG6_13_TALK_TO_THE_CONDUCTOR, 'c'},
        {STORY_STG6_21_DAY_2, 'a'},
        {STORY_STG6_27_RIVERSIDE_STATION, 'b'},
        {STORY_STG6_43_CONDUCTOR_APPEARS, 'c'},
        {STORY_STG6_45_DAY_3_STARTS, 'a'},
        {STORY_STG6_54_WELCOME_BACK, 0}, /* (from here the line runs both ways: roomPart's own rule) */
    };
    char part = 0;
    int i;
    for (i = 0; i < (int)(sizeof(kCars) / sizeof(kCars[0])) && s >= kCars[i].from; i++) {
        part = kCars[i].part;
    }
    return part;
}

void portStoryRuleTrain(int s, char* map, int size, const char** bero) {
    if (AT_RIVERSIDE(s)) {
        snprintf(map, (size_t)size, "hom_00");
        *bero = "n_bero_1";
    } else if (s >= STORY_STG6_49_POSHLEY_HEIGHTS) {
        snprintf(map, (size_t)size, "pik_00");
        *bero = "n_bero";
    } else {
        snprintf(map, (size_t)size, "rsh_02_%c", portStoryLineCar(s));
        *bero = "w_bero";
    }
}

static const PortStoryStretch kStretches[] = {
    /* chapter 5: Cortez's ship goes back and forth only from STORY_STG5_58_FAIR_WINDS (gor_00.c, muj_00.c); the
       sewers' pipe (muj_02.c) goes at any time once it is open */
    {STORY_STG5_11_DESERTED_ISLAND, STORY_STG5_58_FAIR_WINDS, {"muj", "dou", NULL}, "muj_00", "e_bero",
     "The story is waiting on Keelhaul Key, and no ship sails there yet. Go back now?"},
    /* chapter 6: from the first ride to the Garnet Star. Once the train is there, Poshley Heights has its own pipe to
       the sewers too (pik_01.c) */
    {STORY_STG6_01_THE_CONDUCTOR, STORY_STG6_54_WELCOME_BACK, {"rsh", "hom", "eki", "pik", NULL}, NULL, NULL,
     "The story is waiting on the Excess Express. Go back now?"},
    /* chapter 7: the cannon fires once; the X-Naut Fortress's teleporter goes home and back as often as Mario likes,
       from the day he finds it until the Last Mail (aji_07.c, tik_00.c) */
    {STORY_STG7_06_TO_THE_MOON, STORY_STG7_26_THE_HIDEOUT_EXPLODES, {"moo", "aji", NULL}, "moo_00", "e_bero",
     "The story is waiting on the Moon, and the cannon won't fire again. Go back now?"},
};

/* the file has a way of the game's own between the stretch and Rogueport, and Mario may be on it */
static int hasWay(const PortStoryStretch* t, int s, const char* map, const PortStoryWays* ways) {
    switch (t->from) {
        case STORY_STG5_11_DESERTED_ISLAND:
            return ways->keelhaulPipe;
        case STORY_STG6_01_THE_CONDUCTOR:
            return ways->poshleyPipe && s >= STORY_STG6_48_01_ARRIVING_AT_POSHLEY;
        default:
            /* (home by the teleporter but not out of its house: its door is shut from outside until he has been
               through it, so elsewhere he came another way) */
            return ways->moonDoor || (ways->moonHome && in(map, "tik_00"));
    }
}

int portStoryRule(int s, const char* map, const PortStoryWays* ways, const PortStoryStretch** stretch) {
    int i, k;
    *stretch = NULL;
    for (i = 0; i < (int)(sizeof(kStretches) / sizeof(kStretches[0])); i++) {
        const PortStoryStretch* t = &kStretches[i];
        if (s < t->from || s >= t->to) {
            continue;
        }
        if (t->from == STORY_STG6_01_THE_CONDUCTOR && s < STORY_STG6_48_01_ARRIVING_AT_POSHLEY && in(map, "pik")) {
            *stretch = t; /* (a door of another hour's car: nothing there is Mario's to do yet) */
            return PORT_STORY_THROW;
        }
        for (k = 0; t->in[k] != NULL; k++) {
            if (in(map, t->in[k])) {
                return PORT_STORY_LEAVE;
            }
        }
        if ((!in(map, "gor") && !in(map, "tik") && !in(map, "bom")) || hasWay(t, s, map, ways)) {
            return PORT_STORY_LEAVE;
        }
        *stretch = t;
        return PORT_STORY_ASK;
    }
    return PORT_STORY_LEAVE;
}

int portStoryRuleChange(int s, const char* from, const char* to, const char* bero, const PortStoryWays* ways) {
    const PortStoryStretch* t;
    if (portStoryLineCar(s) == 0) {
        return PORT_STORY_CHANGE_NONE;
    }
    if (in(from, "gor_04") && in(to, "rsh_02") && bero != NULL && strcmp(bero, "nidome_start") == 0) {
        /* boarding at Rogueport: the attendant always sends Mario to the first ride's morning cars; the story waits in
           others, which no door leads to from there (only its scenes change the cars). Not for a Mario who came by
           Poshley Heights' pipe: the train standing there is the one he left */
        return portStoryRule(s, from, ways, &t) == PORT_STORY_ASK ? PORT_STORY_CHANGE_TRAIN : PORT_STORY_CHANGE_NONE;
    }
    if (in(to, "rsh_05") || in(to, "rsh_06") || in(to, "rsh_08")) {
        return PORT_STORY_CHANGE_NONE; /* (the baggage car, the roof, the engine's side: one room at every hour) */
    }
    if (AT_RIVERSIDE(s) && in(to, "rsh_") && strlen(to) == 8 && to[7] != 'b') {
        return PORT_STORY_CHANGE_CAR_B; /* (another hour's car: its south door is Poshley Heights') */
    }
    if (AT_RIVERSIDE(s) && in(to, "pik_") && !in(from, "pik_")) {
        return PORT_STORY_CHANGE_TRAIN;
    }
    return PORT_STORY_CHANGE_NONE;
}

/* the steps that must go down: scenes that wait for exactly the step before them, so the story plays on from there (the
   open world's list, open_world_pc.c kMayGoDown, without Bobbery's tree: a replay's floodgate has no other way open) */
static const struct {
    const char* area;
    int to, below;
} kGoDown[] = {
    /* the Great Tree's cells, chests and floor, until the chapter's boss is beaten */
    {"mri", STORY_STG2_14_PUNI_ELDER_FREED, STORY_STG2_26_PRAISE_FROM_THE_PUNI},
    {"mri", STORY_STG2_18_JABBLE, STORY_STG2_26_PRAISE_FROM_THE_PUNI},
    {"mri", STORY_STG2_20_PUNIO_AND_PETUNI, STORY_STG2_26_PRAISE_FROM_THE_PUNI},
    {"mri", STORY_STG2_21_03_SUPER_BOOTS, STORY_STG2_26_PRAISE_FROM_THE_PUNI},
    {"mri", STORY_STG2_21_04_ESCAPE, STORY_STG2_26_PRAISE_FROM_THE_PUNI},
    /* the Glitz Pit's ranks: the promotion and Mr. X's mails come with the rank */
    {"tou", STORY_STG3_20_MAJORS_10TH, STORY_STG3_30_NEW_CHAMPION},
    {"tou", STORY_STG3_20_00_MAJORS_8TH_PLACE, STORY_STG3_30_NEW_CHAMPION},
    {"tou", STORY_STG3_20_05_MAJORS_4TH_PL, STORY_STG3_30_NEW_CHAMPION},
    {"tou", STORY_STG3_20_13_MAJORS_1ST_PL, STORY_STG3_30_NEW_CHAMPION},
};

int portStoryRuleReplayKeeps(int now, int to, const char* map) {
    size_t i;
    if (to >= now || map == NULL) {
        return 0;
    }
    if (now == STORY_STG4_00_WELCOME_TO_STAGE_4 && in(map, "tou_03")) {
        return 0; /* (Bowser's match: its music fades with the story there for one call, then it is put back) */
    }
    for (i = 0; i < sizeof(kGoDown) / sizeof(kGoDown[0]); i++) {
        if (kGoDown[i].to == to && now < kGoDown[i].below && in(map, kGoDown[i].area)) {
            return 0;
        }
    }
    return 1;
}
