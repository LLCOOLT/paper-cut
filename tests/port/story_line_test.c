/* Host unit test for the story's one-way stretches (port/include/port/story_line_rule.h): Keelhaul Key, the Excess
 * Express, the Moon. A Mario taken out of one by Paper Cut's own trips is asked back to it; one the game itself took
 * out never is. The game's ways out are read from its own rooms (rels/ and src/ under STORY_LINE_ROOT): every one must have a line
 * in kWays, with the story steps and the flags it goes with, and then every step it is open at is walked. */
#include "port/story_line.h"
#include "port/story_line_rule.h"
#include "evt/evt_story.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int sFailures, sChecks;
#define FAIL(...)                         \
    do {                                  \
        if (++sFailures <= 40) {          \
            fprintf(stderr, __VA_ARGS__); \
            fputc('\n', stderr);          \
        }                                 \
    } while (0)

#define KEEL_FROM STORY_STG5_11_DESERTED_ISLAND
#define KEEL_TO STORY_STG5_58_FAIR_WINDS
#define TRAIN_FROM STORY_STG6_01_THE_CONDUCTOR
#define TRAIN_THERE STORY_STG6_48_01_ARRIVING_AT_POSHLEY
#define TRAIN_TO STORY_STG6_54_WELCOME_BACK
#define MOON_FROM STORY_STG7_06_TO_THE_MOON
#define MOON_TO STORY_STG7_26_THE_HIDEOUT_EXPLODES
#define FIRST 0
#define LAST STORY_STG9_END_ROGUEPORT

/* the flags a way goes with */
enum { F_NONE, F_KEEL_PIPE, F_PIK_PIPE, F_TELEPORT };

typedef struct Way {
    const char* file; /* the room's source file */
    const char* to;
    const char* bero; /* a script's; NULL: a door (its table's next room) */
    int first, last;  /* the story steps it is open at */
    int flags;
    int other; /* Peach or Bowser plays, not Mario */
} Way;

/* Every way out of the stretches' areas, and every scripted one between the train's rooms */
static const Way kWays[] = {
    /* Keelhaul Key */
    {"muj_02", "tik_17", NULL, FIRST, LAST, F_KEEL_PIPE, 0},
    {"muj_00", "aji_10", "", STORY_STG5_43_X_NAUTS_RETREAT, STORY_STG5_43_X_NAUTS_RETREAT, 0, 1},
    {"muj_00", "gor_00", "", STORY_STG5_58_FAIR_WINDS, LAST, 0, 0},
    {"muj_01", "pik_01", "sekai_yami2", STORY_STG8_15_GRODUS, STORY_STG8_16_SHADOW_QUEEN, 0, 1},
    {"muj_01", "pik_01", "minnnanokoe", STORY_STG8_15_GRODUS, STORY_STG8_16_SHADOW_QUEEN, 0, 1},
    {"muj_01", "gor_01", "", STORY_STG8_END_AFTER_THE_BATTLE, STORY_STG9_00_EPILOGUE, 0, 1},
    {"muj_01", "pik_04", "", STORY_STG8_END_AFTER_THE_BATTLE, STORY_STG9_00_EPILOGUE, 0, 1},
    {"muj_20", "kpa_03", "", STORY_STG4_15_06_BOWSER_BLIMP, STORY_STG4_15_06_BOWSER_BLIMP, 0, 1},
    {"muj_20", "gor_00", "", STORY_STG5_58_FAIR_WINDS, LAST, 0, 0}, /* (the ship, asked for on the beach) */
    {"muj_20", "sys_01", "prologue", FIRST, FIRST, 0, 0},
    {"muj_21", "gor_12", "", STORY_STG8_END_AFTER_THE_BATTLE, STORY_STG9_00_EPILOGUE, 0, 1},
    /* the Excess Express and Riverside Station: the story's rides */
    {"rsh_01", "pik_00", NULL, TRAIN_THERE, TRAIN_TO - 1, 0, 0},
    {"rsh_01", "pik_00", "resha", TRAIN_THERE, TRAIN_THERE, 0, 0},
    {"rsh_02", "rsh_02_a", "e_bero", STORY_STG6_20_END_OF_DAY_1, STORY_STG6_20_END_OF_DAY_1, 0, 0},
    {"rsh_02", "rsh_02_a", "e_bero", STORY_STG6_44_END_OF_DAY_2, STORY_STG6_44_END_OF_DAY_2, 0, 0},
    {"rsh_02", "rsh_02_b", "w_bero", STORY_STG6_26_ZIP_TOAD_CAUGHT, STORY_STG6_26_ZIP_TOAD_CAUGHT, 0, 0},
    {"rsh_02", "hom_00", "hom_touchaku", STORY_STG6_26_ZIP_TOAD_CAUGHT, STORY_STG6_26_ZIP_TOAD_CAUGHT, 0, 0},
    {"hom_00", "rsh_02_b", "hom_touchaku", STORY_STG6_27_RIVERSIDE_STATION, STORY_STG6_27_RIVERSIDE_STATION, 0, 0},
    {"hom_00", "eki_00", "s_bero", STORY_STG6_42_DRAWBRIDGE_DOWN, STORY_STG6_42_DRAWBRIDGE_DOWN, 0, 0},
    {"eki_00", "hom_00", "n_bero_2", STORY_STG6_42_DRAWBRIDGE_DOWN, STORY_STG6_42_DRAWBRIDGE_DOWN, 0, 0},
    {"hom_00", "rsh_02_c", "hom_hassya", STORY_STG6_43_CONDUCTOR_APPEARS, STORY_STG6_43_CONDUCTOR_APPEARS, 0, 0},
    {"rsh_06", "rsh_01_a", "w_bero", STORY_STG6_48_SMORG_MIASMA, STORY_STG6_48_SMORG_MIASMA, 0, 0},
    {"pik_00", "rsh_02_a", "0", TRAIN_THERE, TRAIN_THERE, 0, 0},
    {"pik_00", "rsh_01_a", "w_bero", STORY_STG6_49_POSHLEY_HEIGHTS, TRAIN_TO - 1, 0, 0},
    {"pik_00", "rsh_01_a", NULL, STORY_STG6_49_POSHLEY_HEIGHTS, TRAIN_TO - 1, 0, 0},
    /* home by Poshley Heights' pipe, he may take the train standing at Rogueport */
    {"gor_04", "rsh_02_a", "nidome_start", TRAIN_THERE, TRAIN_TO - 1, F_PIK_PIPE, 0},
    /* the line's later rides */
    {"rsh_01", "gor_04", NULL, TRAIN_TO, LAST, 0, 0},
    {"rsh", "rsh_04_b", "e_bero", FIRST, LAST, 0, 0}, /* (a car's own part at the story's hour: checked below) */
    {"rsh", "rsh_04_c", "e_bero", FIRST, LAST, 0, 0},
    {"rsh_02", "pik_00", "resha", TRAIN_TO, LAST, 0, 0},
    {"rsh_02", "gor_04", "resha_return", TRAIN_TO, LAST, 0, 0},
    {"rsh_02", "hom_00", "nidome", TRAIN_TO, LAST, 0, 0},
    {"rsh_02", "hom_00", "n_bero_1", TRAIN_TO, LAST, 0, 0},
    {"rsh_02", "hom_10", "0", TRAIN_TO, LAST, 0, 0},
    {"rsh_02", "hom_11", "0", TRAIN_TO, LAST, 0, 0},
    {"rsh_02", "hom_12", "0", TRAIN_TO, LAST, 0, 0},
    {"rsh_06", "rsh_02_a", "nidome", TRAIN_TO, LAST, 0, 0},
    {"hom_00", "rsh_02_c", "nidome_start", TRAIN_TO, LAST, 0, 0},
    {"hom_10", "pik_00", "resha", TRAIN_TO, LAST, 0, 0},
    {"hom_10", "gor_04", "resha_return", TRAIN_TO, LAST, 0, 0},
    {"hom_10", "rsh_02_a", "nidome", TRAIN_TO, LAST, 0, 0},
    {"hom_11", "rsh_02_b", "nidome", TRAIN_TO, LAST, 0, 0},
    {"hom_12", "rsh_02_a", "nidome", TRAIN_TO, LAST, 0, 0},
    {"pik_00", "rsh_02_a", "nidome", TRAIN_TO, LAST, 0, 0},
    {"pik_00", "rsh_02_a", "nidome_start", TRAIN_TO, LAST, 0, 0},
    {"pik_00", "rsh_02_a", "pik_touchaku", TRAIN_TO, LAST, 0, 0},
    {"gor_04", "rsh_02_a", "nidome", TRAIN_TO, LAST, 0, 0},
    {"gor_04", "rsh_01_a", NULL, TRAIN_TO, LAST, 0, 0},
    {"gor_04", "sys_01", "stg_6", FIRST, STORY_STG6_00_START - 1, 0, 0},
    /* Poshley Heights */
    {"pik_01", "tik_17", NULL, TRAIN_THERE, LAST, F_PIK_PIPE, 0},
    {"pik_01", "bom_02", "sekai_yami2", STORY_STG8_15_GRODUS, STORY_STG8_16_SHADOW_QUEEN, 0, 1},
    {"pik_01", "bom_02", "minnnanokoe", STORY_STG8_15_GRODUS, STORY_STG8_16_SHADOW_QUEEN, 0, 1},
    {"pik_02", "aji_10", NULL, TRAIN_TO, TRAIN_TO, 0, 1},
    {"pik_02", "aji_18", "e_bero", STORY_STG7_25_00_1_BOWSER_POSHLEY_SANCTUM,
     STORY_STG7_25_00_1_BOWSER_POSHLEY_SANCTUM, 0, 1},
    {"pik_04", "tik_00", "", STORY_STG8_END_AFTER_THE_BATTLE, STORY_STG9_00_EPILOGUE, 0, 1},
    /* the Moon and the X-Naut Fortress */
    {"aji_07", "tik_00", "0", STORY_STG7_06_TO_THE_MOON, LAST, F_TELEPORT, 0},
    {"moo_04", "tik_00", "0", STORY_STG7_26_THE_HIDEOUT_EXPLODES, STORY_STG7_26_THE_HIDEOUT_EXPLODES, F_TELEPORT, 0},
    {"moo_04", "gor_00", "epilogue2", STORY_STG8_END_AFTER_THE_BATTLE, STORY_STG9_00_EPILOGUE, 0, 1},
    {"aji_17", "kpa_00", "", STORY_STG1_19_PEACH_TEC, STORY_STG1_19_PEACH_TEC, 0, 1},
    {"aji_17", "hei_00", "", STORY_STG2_25_02_PEACH_SHALL_WE_DANCE, STORY_STG2_25_02_PEACH_SHALL_WE_DANCE, 0, 1},
    {"aji_17", "mri_01", "", STORY_STG2_25_02_PEACH_SHALL_WE_DANCE, STORY_STG3_33_04_PEACH_BACK_TO_TEC, 0, 1},
    {"aji_17", "gor_04", "0", STORY_STG4_15_05_PEACH_X_NAUT_PHD_REPORT, STORY_STG4_15_05_PEACH_X_NAUT_PHD_REPORT, 0, 1},
    {"aji_17", "usu_00", "", STORY_STG5_47_PEACH_TEC_TALK, STORY_STG5_47_PEACH_TEC_TALK, 0, 1},
    {"aji_17", "gor_01", "", STORY_STG6_55_01_PEACH_TEC_DELETED, STORY_STG6_55_01_PEACH_TEC_DELETED, 0, 1},
    /* the Crystal Stars' scene (evt_sub.c), and a file saved at a chapter's end loaded again (seq_load.c) */
    {"evt_sub", "aji_10", "0", FIRST, STORY_STG4_00_WELCOME_TO_STAGE_4, 0, 1},
    {"evt_sub", "muj_12", "0", STORY_STG5_32_CORTEZS_WARNING, STORY_STG5_33_CORTEZ_AND_THE_TREASURE, 0, 0},
    {"evt_sub", "pik_03", "next", STORY_STG6_52_THE_HIDDEN_PIPE, STORY_STG6_53_THE_REAL_GARNET_STAR, 0, 0},
    {"evt_sub", "pik_01", "0", STORY_STG7_20_LORD_CRUMP_DEFEATED, STORY_STG7_20_LORD_CRUMP_DEFEATED, 0, 1},
    {"seq_load", "aji_10", "0", STORY_STG5_43_X_NAUTS_RETREAT, STORY_STG5_43_X_NAUTS_RETREAT, 0, 1},
    {"seq_load", "gor_04", "0", STORY_STG4_15_05_PEACH_X_NAUT_PHD_REPORT, STORY_STG4_15_05_PEACH_X_NAUT_PHD_REPORT, 0, 1},
    {"seq_load", "muj_12", "0", STORY_STG5_32_CORTEZS_WARNING, STORY_STG5_33_CORTEZ_AND_THE_TREASURE, 0, 0},
    {"seq_load", "muj_00", "0", STORY_STG5_49_BOWSER_TWILIGHT_TOWN_2, STORY_STG5_49_BOWSER_TWILIGHT_TOWN_2, 0, 0},
    {"seq_load", "pik_03", "next", STORY_STG6_52_THE_HIDDEN_PIPE, STORY_STG6_53_THE_REAL_GARNET_STAR, 0, 0},
    {"seq_load", "gor_01", "0", STORY_STG6_55_01_PEACH_TEC_DELETED, STORY_STG6_55_01_PEACH_TEC_DELETED, 0, 1},
    {"seq_load", "gor_04", "resha_return", STORY_STG6_55_04_BOWSER_RAWK_HAWK, STORY_STG6_55_04_BOWSER_RAWK_HAWK, 0, 0},
    {"seq_load", "pik_01", "0", STORY_STG7_20_LORD_CRUMP_DEFEATED, STORY_STG7_20_LORD_CRUMP_DEFEATED, 0, 1},
    {"seq_load", "aji_18", "e_bero", STORY_STG7_25_00_1_BOWSER_POSHLEY_SANCTUM,
     STORY_STG7_25_00_1_BOWSER_POSHLEY_SANCTUM, 0, 0},
    {"seq_load", "gor_00", "0", STORY_STG9_01_END_CREDITS, LAST, 0, 0},
};
#define WAYS ((int)(sizeof(kWays) / sizeof(kWays[0])))
static int sSeen[WAYS];

typedef struct Exit {
    char file[16];
    char to[16];
    char bero[32];
    int door;
    char part;     /* a train door's: 'a' to 'c' by its table's name, 0 none */
    int laterRide; /* a table of the line's later rides */
    int line;
} Exit;
static Exit sExits[2048];
static int sExitCount;

static int isIn(const char* map, const char* area) {
    return strncmp(map, area, 3) == 0;
}

/* the text of the n-th "..." of a line */
static int quoted(const char* line, int n, char* out, int size) {
    const char* a = line;
    const char* b;
    for (;;) {
        a = strchr(a, '"');
        b = a != NULL ? strchr(a + 1, '"') : NULL;
        if (b == NULL) {
            return 0;
        }
        if (n-- == 0) {
            snprintf(out, (size_t)size, "%.*s", (int)(b - a - 1), a + 1);
            return 1;
        }
        a = b + 1;
    }
}

static void readFile(const char* folder, const char* name) {
    char path[512], line[1024], table[64] = "";
    FILE* f;
    int n = 0;
    snprintf(path, sizeof(path), "%s/%s/%s.c", STORY_LINE_ROOT, folder, name);
    f = fopen(path, "rb");
    if (f == NULL) {
        return;
    }
    while (fgets(line, (int)sizeof(line), f) != NULL) {
        Exit* e = &sExits[sExitCount];
        const char* p = strstr(line, "BeroEntry ");
        n++;
        if (p != NULL && strstr(line, "[]") != NULL) {
            snprintf(table, sizeof(table), "%.60s", p + 10);
        }
        memset(e, 0, sizeof(*e));
        if ((p = strstr(line, "// nextMapName")) != NULL && line[0] == ' ') {
            if (!quoted(line, 0, e->to, (int)sizeof(e->to))) {
                continue; /* (a pipe inside the room) */
            }
            e->door = 1;
            e->laterRide =
                strstr(table, "return") != NULL || strstr(table, "nidome") != NULL || strncmp(table, "gor_", 4) == 0;
            if (strncmp(table, "bero_data_", 10) == 0) {
                e->part = table[10];
            }
        } else if (strstr(line, "CALL(evt_bero_mapchange,") != NULL ||
                   (strstr(line, "seqSetSeq(SEQ_MAP_CHANGE, \"") != NULL && strcmp(name, "seq_load") == 0)) {
            if (!quoted(line, 0, e->to, (int)sizeof(e->to))) {
                FAIL("%s:%d: a room change to a place this test can't read", path, n);
                continue;
            }
            if (!quoted(line, 1, e->bero, (int)sizeof(e->bero))) {
                snprintf(e->bero, sizeof(e->bero), "0");
            }
        } else {
            continue;
        }
        e->line = n;
        snprintf(e->file, sizeof(e->file), "%s", name);
        if (++sExitCount >= (int)(sizeof(sExits) / sizeof(sExits[0]))) {
            FAIL("too many exits");
            sExitCount--;
        }
    }
    fclose(f);
}

static const char* const kInside[] = {"muj", "dou", "rsh", "hom", "eki", "pik", "moo", "aji"};
#define INSIDE ((int)(sizeof(kInside) / sizeof(kInside[0])))

static void readRooms(void) {
    int i, k;
    char name[16], folder[32];
    for (i = 0; i < INSIDE; i++) {
        snprintf(folder, sizeof(folder), "rels/%s/src", kInside[i]);
        readFile(folder, kInside[i]);
        for (k = 0; k < 100; k++) {
            snprintf(name, sizeof(name), "%s_%02d", kInside[i], k);
            readFile(folder, name);
        }
    }
    readFile("rels/gor/src", "gor_04");
    readFile("src/event", "evt_sub");
    readFile("src/sequence", "seq_load");
    if (sExitCount < 150) {
        FAIL("only %d exits read from %s", sExitCount, STORY_LINE_ROOT);
    }
}

/* the areas one stretch joins, or 0 */
static int group(const char* map) {
    if (isIn(map, "muj") || isIn(map, "dou")) {
        return 1;
    }
    if (isIn(map, "rsh") || isIn(map, "hom") || isIn(map, "eki") || isIn(map, "pik")) {
        return 2;
    }
    return isIn(map, "moo") || isIn(map, "aji") ? 3 : 0;
}

/* an exit that needs its line in kWays: out of its stretch, or a scripted one between the train's rooms */
static int needsWay(const Exit* e) {
    if (isIn(e->file, "gor")) {
        return isIn(e->to, "rsh") || (isIn(e->to, "sys") && strcmp(e->bero, "stg_6") == 0);
    }
    if (group(e->file) == 0) {
        return group(e->to) != 0 || isIn(e->to, "gor"); /* (the shared scenes and the loading) */
    }
    if (group(e->file) != group(e->to)) {
        return 1;
    }
    if (group(e->file) != 2) {
        return 0;
    }
    if (e->door) {
        return isIn(e->file, "pik") != isIn(e->to, "pik") && !e->laterRide;
    }
    return !(isIn(e->file, "pik") && isIn(e->to, "pik"));
}

static void everyWayListed(void) {
    int i, k;
    for (i = 0; i < sExitCount; i++) {
        const Exit* e = &sExits[i];
        int found = 0;
        if (!needsWay(e)) {
            continue;
        }
        for (k = 0; k < WAYS; k++) {
            const Way* w = &kWays[k];
            if (strcmp(w->file, e->file) == 0 && strcmp(w->to, e->to) == 0 && (w->bero == NULL) == (e->door != 0) &&
                (e->door || strcmp(w->bero, e->bero) == 0)) {
                sSeen[k] = found = 1;
            }
        }
        sChecks++;
        if (!found) {
            FAIL("%s.c:%d: a way to %s (%s) that kWays doesn't have", e->file, e->line, e->to,
                 e->door ? "a door" : e->bero);
        }
    }
    for (k = 0; k < WAYS; k++) {
        sChecks++;
        if (!sSeen[k]) {
            FAIL("kWays: %s to %s (%s): the rooms have no such way", kWays[k].file, kWays[k].to,
                 kWays[k].bero != NULL ? kWays[k].bero : "a door");
        }
    }
}

static int rule(int story, const char* map, const PortStoryWays* ways) {
    const PortStoryStretch* t = NULL;
    const int r = portStoryRule(story, map, ways, &t);
    sChecks++;
    if ((r != PORT_STORY_LEAVE) != (t != NULL)) {
        FAIL("story %d in %s: answer %d without its stretch", story, map, r);
    }
    return r;
}

static const char* const kNames[] = {"left alone", "asked back", "thrown back"};

static void left(int story, const char* map, const PortStoryWays* ways, const char* why) {
    const int r = rule(story, map, ways);
    if (r != PORT_STORY_LEAVE) {
        FAIL("story %d in %s, %s: %s", story, map, why, kNames[r]);
    }
}

/* the last step (exclusive) a Mario outside at that story can stay at: the story waits inside the stretch */
static int stretchEnd(int story) {
    if (story >= KEEL_FROM && story < KEEL_TO) {
        return KEEL_TO;
    }
    if (story >= TRAIN_FROM && story < TRAIN_TO) {
        return TRAIN_TO;
    }
    if (story >= MOON_FROM && story < MOON_TO) {
        return MOON_TO;
    }
    return story + 1;
}

/* the stretch the story waits in: 1 Keelhaul Key, 2 the train, 3 the Moon, 0 none */
static int waitsIn(int s) {
    return s >= KEEL_FROM && s < KEEL_TO     ? 1
           : s >= TRAIN_FROM && s < TRAIN_TO ? 2
           : s >= MOON_FROM && s < MOON_TO   ? 3
                                             : 0;
}

static const char* const kAreas[] = {"gor", "tik", "bom", "pik", "nok", "gon", "win", "mri", "tou", "usu", "gra",
                                     "jin", "las", "kpa", "hei", "jon", "yuu", "end", "sys", "aaa", "bti"};

/* every room of the world outside, at every step he can be out at */
static void leftEverywhere(int story, const PortStoryWays* ways, const char* why) {
    const int end = stretchEnd(story);
    int i, k, s;
    char map[16];
    for (s = story; s < end; s++) {
        for (i = 0; i < (int)(sizeof(kAreas) / sizeof(kAreas[0])); i++) {
            for (k = 0; k < 30; k++) {
                snprintf(map, sizeof(map), "%s_%02d", kAreas[i], k);
                left(s, map, ways, why);
            }
        }
    }
}

static void flagsOf(int flags, PortStoryWays* ways) {
    memset(ways, 0, sizeof(*ways));
    ways->keelhaulPipe = flags == F_KEEL_PIPE;
    ways->poshleyPipe = flags == F_PIK_PIPE;
}

static void walkWays(void) {
    int k, s;
    char why[96];
    PortStoryWays ways;
    for (k = 0; k < WAYS; k++) {
        const Way* w = &kWays[k];
        const char* from = strlen(w->file) == 3 ? "rsh_04_a" : w->file;
        snprintf(why, sizeof(why), "from %s by %s", w->file, w->bero == NULL ? "a door" : w->bero);
        flagsOf(w->flags, &ways);
        for (s = w->first; s <= w->last; s++) {
            const int car = isIn(w->file, "rsh") && strlen(w->file) == 3;
            sChecks++;
            if (!(car && portStoryLineCar(s) != w->to[7]) &&
                portStoryRuleChange(s, from, w->to, w->bero, &ways) != PORT_STORY_CHANGE_NONE) {
                FAIL("story %d, %s: his way to %s is changed", s, why, w->to);
            }
            if (car || isIn(w->file, "gor") || (waitsIn(s) != 0 && group(w->file) != 0 && waitsIn(s) != group(w->file))) {
                continue; /* (with the story in another stretch he is here by that one's way, walked with its flags) */
            }
            if (w->flags == F_TELEPORT) {
                /* arriving, then in the house, its door not opened yet: only that room is open to him */
                ways.moonHome = 1;
                ways.moonDoor = 0;
                left(s, w->to, &ways, why);
                ways.moonDoor = 1; /* (evt_door_stg7_close: set as he goes out by it) */
                leftEverywhere(s, &ways, why);
            } else {
                left(s, w->to, &ways, why);
                if (!w->other && group(w->to) == 0) {
                    leftEverywhere(s, &ways, why);
                }
            }
        }
    }
}

/* the train's own doors, at every hour, in the cars that hour has */
static void walkTrainDoors(void) {
    int i, s;
    PortStoryWays ways;
    char from[16];
    memset(&ways, 0, sizeof(ways));
    for (i = 0; i < sExitCount; i++) {
        const Exit* e = &sExits[i];
        if (!e->door || e->laterRide || (!isIn(e->file, "rsh") && !isIn(e->file, "hom") && !isIn(e->file, "eki"))) {
            continue;
        }
        for (s = STORY_STG6_00_START; s < TRAIN_TO; s++) {
            if (isIn(e->file, "rsh")) {
                if (e->part != portStoryLineCar(s) || (isIn(e->to, "pik") && s < TRAIN_THERE)) {
                    continue; /* (its south door is locked until then: rsh_01_init_evt) */
                }
                snprintf(from, sizeof(from), "%s_%c", e->file, e->part);
            } else {
                if (s < STORY_STG6_27_RIVERSIDE_STATION || s > STORY_STG6_42_DRAWBRIDGE_DOWN) {
                    continue;
                }
                snprintf(from, sizeof(from), "%s", e->file);
            }
            sChecks++;
            if (portStoryRuleChange(s, from, e->to, "w_bero", &ways) != PORT_STORY_CHANGE_NONE) {
                FAIL("story %d: the door from %s to %s (%s.c:%d) is changed", s, from, e->to, e->file, e->line);
            }
        }
    }
}

/* no stretch: nothing is ever asked, whatever the file has; inside its stretch neither */
static void walkSteps(void) {
    static const char* const kIn[3][5] = {
        {"muj_00", "muj_20", "dou_05", "dou_11", "muj_12"},
        {"rsh_00_a", "rsh_05_a", "hom_00", "eki_05", "rsh_02_c"},
        {"moo_00", "moo_04", "aji_07", "aji_18", "aji_00"},
    };
    int s, m, i, k;
    PortStoryWays ways;
    for (s = FIRST; s <= LAST; s++) {
        const int g = waitsIn(s);
        for (m = 0; m < 16; m++) {
            ways.keelhaulPipe = m & 1;
            ways.poshleyPipe = (m >> 1) & 1;
            ways.moonDoor = (m >> 2) & 1;
            ways.moonHome = (m >> 3) & 1;
            if (g == 0) {
                leftEverywhere(s, &ways, "with the story in no stretch");
            }
            for (i = 0; i < 3; i++) {
                for (k = 0; k < 5; k++) {
                    if (g == 0 || g == i + 1) {
                        left(s, kIn[i][k], &ways, "where the story is");
                    }
                }
            }
            if (g == 2 && s >= TRAIN_THERE) {
                left(s, "pik_00", &ways, "where the story is");
                left(s, "pik_03", &ways, "where the story is");
            }
        }
    }
}

static void must(int story, const char* map, const PortStoryWays* ways, int want, const char* why) {
    const int r = rule(story, map, ways);
    if (r != want) {
        FAIL("story %d in %s, %s: %s, not %s", story, map, why, kNames[r], kNames[want]);
    }
}

/* and the files the rule is for: out of a stretch with no way of the game's own */
static void stranded(void) {
    static const char* const kOut[] = {"gor_00", "gor_01", "gor_04", "tik_00", "tik_17", "bom_01"};
    int s, i;
    PortStoryWays none, ways;
    char map[16];
    const char* bero;
    memset(&none, 0, sizeof(none));
    for (i = 0; i < (int)(sizeof(kOut) / sizeof(kOut[0])); i++) {
        for (s = KEEL_FROM; s < KEEL_TO; s++) {
            must(s, kOut[i], &none, PORT_STORY_ASK, "taken off Keelhaul Key");
        }
        for (s = TRAIN_FROM; s < TRAIN_TO; s++) {
            must(s, kOut[i], &none, PORT_STORY_ASK, "taken off the train");
            flagsOf(F_PIK_PIPE, &ways); /* (Poshley Heights' pipe is no way to a train still on its way) */
            must(s, kOut[i], &ways, s < TRAIN_THERE ? PORT_STORY_ASK : PORT_STORY_LEAVE, "with Poshley's pipe open");
        }
        for (s = MOON_FROM; s < MOON_TO; s++) {
            must(s, kOut[i], &none, PORT_STORY_ASK, "taken off the Moon");
            /* home by the teleporter once and back again without opening its door, then taken off another way */
            ways = none;
            ways.moonHome = 1;
            must(s, kOut[i], &ways, strcmp(kOut[i], "tik_00") == 0 ? PORT_STORY_LEAVE : PORT_STORY_ASK,
                 "taken off the Moon, the teleporter's door shut");
        }
    }
    for (s = TRAIN_FROM; s < TRAIN_THERE; s++) {
        must(s, "pik_00", &none, PORT_STORY_THROW, "before the train is there");
        must(s, "pik_01", &none, PORT_STORY_THROW, "before the train is there");
    }
    for (s = TRAIN_FROM; s < TRAIN_TO; s++) {
        /* where he is sent back to is where the story is, and boarding at Rogueport goes there too */
        portStoryRuleTrain(s, map, (int)sizeof(map), &bero);
        must(s, map, &none, PORT_STORY_LEAVE, "sent back there");
        sChecks++;
        if (portStoryRuleChange(s, "gor_04", "rsh_02_a", "nidome_start", &none) != PORT_STORY_CHANGE_TRAIN) {
            FAIL("story %d: boarding at Rogueport doesn't lead to the story's train", s);
        }
    }
    for (s = STORY_STG6_27_RIVERSIDE_STATION; s <= STORY_STG6_42_DRAWBRIDGE_DOWN; s++) {
        sChecks += 2;
        if (portStoryRuleChange(s, "hom_00", "rsh_01_a", "s_bero", &none) != PORT_STORY_CHANGE_CAR_B ||
            portStoryRuleChange(s, "rsh_01_a", "pik_00", "n_bero", &none) != PORT_STORY_CHANGE_TRAIN) {
            FAIL("story %d: the morning's car at Riverside Station isn't changed", s);
        }
    }
}

/* a chapter played again: late steps don't take it back, the scenes that must do */
static void replayKeeps(void) {
    static const struct {
        int now, to;
        const char* map;
        int keeps;
        const char* what;
    } kCases[] = {
        {STORY_STG5_22_FLOODGATE, STORY_STG5_20_THE_BLUE_BLOCK, "dou_05", 1, "the switch after the floodgate"},
        {STORY_STG5_22_FLOODGATE, STORY_STG5_21_GROTTO_KEY, "dou_07", 1, "the black chest after the floodgate"},
        {STORY_STG5_22_FLOODGATE, STORY_STG5_21_01_BOAT_MOD_OBTAINED, "dou_07", 1, "Boat Mode after the floodgate"},
        {STORY_STG5_22_FLOODGATE, STORY_STG5_15_RUNAWAY_SAILORS, "muj_05", 1, "Bobbery's tree after the floodgate"},
        {STORY_STG1_15_02_LOCK_3, STORY_STG1_13_01_01_PAPER_MAGE_2, "gon_06", 1, "Paper Mode after a lock"},
        {STORY_STG4_09_02_BOO_BOX, STORY_STG4_04_01_PAPER_MAGE_TUBE_MOD, "usu_01", 1, "Tube Mode after the steeple"},
        {STORY_STG8_14_LOCK, STORY_STG8_12_LARGE_STONE_BLOCK, "las_24", 1, "the breaking floor after the lock"},
        {STORY_STG2_20_PUNIO_AND_PETUNI, STORY_STG2_14_PUNI_ELDER_FREED, "mri_03", 0, "the Puni Elder freed late"},
        {STORY_STG2_27_A_MAIL_FROM_PEACH, STORY_STG2_14_PUNI_ELDER_FREED, "mri_03", 1, "the same, the chapter done"},
        {STORY_STG3_20_13_MAJORS_1ST_PL, STORY_STG3_20_MAJORS_10TH, "tou_08", 0, "the promotion"},
        {STORY_STG4_00_WELCOME_TO_STAGE_4, STORY_STG3_20_12_JOLENES_SECRET, "tou_03", 0, "after Bowser's match"},
        {STORY_STG4_00_WELCOME_TO_STAGE_4, STORY_STG3_20_12_JOLENES_SECRET, "tou_02", 1, "not in another room"},
    };
    size_t i;
    int now, to;
    for (i = 0; i < sizeof(kCases) / sizeof(kCases[0]); i++) {
        sChecks++;
        if (portStoryRuleReplayKeeps(kCases[i].now, kCases[i].to, kCases[i].map) != kCases[i].keeps) {
            FAIL("a chapter played again: %s (%d to %d in %s) should %s", kCases[i].what, kCases[i].now, kCases[i].to,
                 kCases[i].map, kCases[i].keeps ? "keep the story" : "take it back");
        }
    }
    for (now = FIRST; now <= LAST; now++) {
        for (to = now; to <= LAST; to++) {
            sChecks++;
            if (portStoryRuleReplayKeeps(now, to, "mri_03")) {
                FAIL("a chapter played again: %d to %d is held back", now, to);
            }
        }
    }
}

int main(void) {
    readRooms();
    everyWayListed();
    walkWays();
    walkTrainDoors();
    walkSteps();
    stranded();
    replayKeeps();
    printf("story_line_test: %d exits, %d ways, %d checks, %d failures\n", sExitCount, WAYS, sChecks, sFailures);
    return sFailures != 0;
}
