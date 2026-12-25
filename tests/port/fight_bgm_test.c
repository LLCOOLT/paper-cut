/* A fight's theme and win piece with the remake's music (port/fight_bgm.h, port/src/common/remake_tracks_pc.c), over
 * every fight in the game's battle tables:
 *  - the rule for the tracks the game leaves out is the GameCube's own as long as the remake has no piece;
 *  - each fight's theme has a remake file, and a boss's win isn't left out when that file has a win piece;
 *  - with the tester's own copy ($PAPERCUT_REMAKE_DIR, the RomFS folder) each of those files and win pieces is there.
 *    Without one that part is skipped and says so.
 * argv[1]: the source tree (its battle tables and track list are read as text). */
#include "port/fight_bgm.h"
#include "port/remake_tracks.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#else
#include <dirent.h>
#endif

static int sChecks, sFailures;
#define CHECK(c, ...)                       \
    do {                                    \
        sChecks++;                          \
        if (!(c)) {                         \
            sFailures++;                    \
            printf("FAIL %s: ", #c);        \
            printf(__VA_ARGS__);            \
            printf("\n");                   \
        }                                   \
    } while (0)

#define BGMS 0x106
static char sBgm[BGMS][48];

static int bgmId(const char* name) {
    int i;
    for (i = 1; i < BGMS; i++) {
        if (strcmp(sBgm[i], name) == 0) {
            return i;
        }
    }
    return 0;
}

/* psbgmlist's names, the list the released versions have (the file's last) */
static void readList(const char* tree) {
    char path[600], line[1024];
    int n = -1;
    FILE* f;
    snprintf(path, sizeof(path), "%s/src/pmario_sound.c", tree);
    f = fopen(path, "rb");
    CHECK(f != NULL, "%s", path);
    while (f != NULL && fgets(line, sizeof(line), f) != NULL) {
        const char* q;
        if (strstr(line, "psbgmlist[") != NULL && strstr(line, "= {") != NULL) {
            n = 0;
            continue;
        }
        if (n < 0 || n >= BGMS) {
            continue;
        }
        if (strncmp(line, "};", 2) == 0) {
            n = -1;
        } else if ((q = strstr(line, "{ \"")) != NULL) {
            const size_t len = strcspn(q + 3, "\"");
            snprintf(sBgm[n++], sizeof(sBgm[0]), "%.*s", (int)len, q + 3);
        }
    }
    if (f != NULL) {
        fclose(f);
    }
    CHECK(strcmp(sBgm[PORT_BGM_BOSS_FIRST], "BGM_BOSS_STG1_GONBABA1") == 0, "%s", sBgm[PORT_BGM_BOSS_FIRST]);
    CHECK(strcmp(sBgm[PORT_BGM_BOSS_BOWSER], "BGM_BOSS_STG8_KOOPA") == 0, "%s", sBgm[PORT_BGM_BOSS_BOWSER]);
    CHECK(strcmp(sBgm[PORT_BGM_BOSS_LAST], "BGM_BOSS_STG8_LAST_BOSS2") == 0, "%s", sBgm[PORT_BGM_BOSS_LAST]);
    CHECK(strcmp(sBgm[PORT_BGM_WIN1], "BGM_BATTLE_WIN1") == 0, "%s", sBgm[PORT_BGM_WIN1]);
    CHECK(strcmp(sBgm[PORT_BGM_WIN2], "BGM_BATTLE_WIN2") == 0, "%s", sBgm[PORT_BGM_WIN2]);
    CHECK(strcmp(sBgm[PORT_BGM_COUNTDOWN], "BGM_EVT_DANGER4") == 0, "%s", sBgm[PORT_BGM_COUNTDOWN]);
    CHECK(strcmp(sBgm[PORT_BGM_BOWSER_SCENE], "BGM_EVT_KUPPA2") == 0, "%s", sBgm[PORT_BGM_BOWSER_SCENE]);
}

/* the GameCube's tests in psndBGMOn_f_d, one after the other, for a win's ids and Bowser's */
static int gameRefuses(int id, int field, int fight, int story) {
    const unsigned old = (unsigned)fight;
    if (story >= STORY_STG2_23_TIME_BOMB_ACTIVATED && story < STORY_STG2_24_BOSS_BATTLE) {
        if ((id == 0x90 || id == 0x91) && field == 0xA4) {
            return 1;
        }
    }
    if (story >= STORY_STG3_00_WELCOME_TO_GLITZVILLE && story < STORY_STG4_00_WELCOME_TO_STAGE_4) {
        if (id == 0x8C) {
            return 1;
        }
        if ((id == 0x90 || id == 0x91) && field == 0xC3) {
            return 1;
        }
    }
    return (id == 0x90 || id == 0x91) && (old == 0x80 || old - 0x81 <= 0xB || old == 0x8E || old == 0x8D);
}

static void testRule(void) {
    static const int kIds[] = {0x7B, 0x80, 0x8B, 0x8C, 0x8D, 0x90, 0x91, 0x92};
    static const int kFields[] = {-1, 0x50, 0xA4, 0xC3};
    size_t i, k;
    int story, fight, bad = 0, own = 0;
    for (i = 0; i < sizeof(kIds) / sizeof(kIds[0]); i++) {
        for (k = 0; k < sizeof(kFields) / sizeof(kFields[0]); k++) {
            for (story = 0; story < 256; story++) {
                for (fight = -1; fight < BGMS; fight++) {
                    bad += portFightBgmRefused(kIds[i], kFields[k], fight, story, 0) !=
                           gameRefuses(kIds[i], kFields[k], fight, story);
                    own += portFightBgmRefused(kIds[i], kFields[k], fight, story, 1);
                }
            }
        }
    }
    CHECK(bad == 0, "%d cases not the game's", bad);
    CHECK(own == 0, "%d cases left out with a piece of the remake's", own);
    CHECK(portFightBgmStops(1, 0x8C) && portFightBgmStops(1, 0x90) && !portFightBgmStops(0, 0x8C) &&
          !portFightBgmStops(1, 0x92) && !portFightBgmStops(0, 0xC3), "what stops");
}

/* ---- The tester's own copy ---- */
#define KEYS 4096
static char sHave[KEYS][20];
static int sHaveCount;

static void haveFile(const char* leaf) {
    uint64_t h = 0xCBF29CE484222325ull;
    const char* dot = strrchr(leaf, '.');
    const char* p;
    if (dot == NULL || sHaveCount >= KEYS) {
        return;
    }
    for (p = leaf; p < dot; p++) {
        h = (h ^ (unsigned char)*p) * 0x100000001B3ull;
    }
    snprintf(sHave[sHaveCount++], sizeof(sHave[0]), "#h%016llx", (unsigned long long)h);
}

static void readCopy(void) {
    const char* dir = getenv("PAPERCUT_REMAKE_DIR");
    char path[600];
    if (dir == NULL || dir[0] == '\0') {
        printf("skipped: no copy of the remake's ($PAPERCUT_REMAKE_DIR)\n");
        return;
    }
#ifdef _WIN32
    {
        struct _finddata_t fd;
        intptr_t h;
        snprintf(path, sizeof(path), "%s/sound/stream/*.opus", dir);
        h = _findfirst(path, &fd);
        if (h != -1) {
            do {
                haveFile(fd.name);
            } while (_findnext(h, &fd) == 0);
            _findclose(h);
        }
    }
#else
    {
        DIR* d;
        struct dirent* e;
        snprintf(path, sizeof(path), "%s/sound/stream", dir);
        d = opendir(path);
        while (d != NULL && (e = readdir(d)) != NULL) {
            haveFile(e->d_name);
        }
        if (d != NULL) {
            closedir(d);
        }
    }
#endif
    CHECK(sHaveCount > 0, "no music in %s", dir);
}

static int have(const char* file, const char* tail) {
    char key[20];
    int i;
    portRemakeFileKeyTail(file, tail, key);
    for (i = 0; i < sHaveCount; i++) {
        if (strcmp(sHave[i], key) == 0) {
            return 1;
        }
    }
    return 0;
}

/* ---- The fights ---- */
static int sFights, sBosses, sNoTheme;

static void fight(const char* bgm, const char* map) {
    const int id = bgmId(bgm);
    const int boss = id >= PORT_BGM_BOSS_FIRST && id <= PORT_BGM_BOSS_LAST;
    /* (the Shadow Queen's three: the remake has no win piece either, the music goes on) */
    const int queen = strcmp(bgm, "BGM_BOSS_STG8_WITCH") == 0 || strncmp(bgm, "BGM_BOSS_STG8_LAST_BOSS", 23) == 0;
    const PortRemakeTrack* e = portRemakeEntryFor(bgm, map, 1);
    int win;
    if (e == NULL) {
        e = portRemakeEntryFor(bgm, map, 0);
    }
    sFights++;
    sBosses += boss;
    CHECK(id > 0, "%s (%s) isn't in the track list", bgm, map);
    if (e == NULL || e->file == NULL) {
        sNoTheme++;
        CHECK(strcmp(bgm, "BGM_ZAKO_BATTLE1") == 0, "%s (%s): no theme of the remake's", bgm, map);
        return;
    }
    win = sHaveCount > 0 ? have(e->file, "_Win_opus") : !queen;
    if (sHaveCount > 0) {
        CHECK(have(e->file, "_opus"), "%s (%s): its theme isn't in the copy", bgm, map);
        CHECK(win == !queen, "%s (%s): its win piece", bgm, map);
    }
    /* as the fight is won: its theme on channel 1, the scene's music under Bowser's at the Glitz Pit */
    {
        const int glitz = strncmp(map, "tou", 3) == 0;
        const int story = glitz ? STORY_STG3_00_WELCOME_TO_GLITZVILLE + 1 : 250;
        const int field = glitz && id == PORT_BGM_BOSS_BOWSER ? PORT_BGM_BOWSER_SCENE : -1;
        CHECK(!portFightBgmRefused(id, field, -1, story, id == PORT_BGM_BOSS_BOWSER), "%s (%s) left out", bgm, map);
        CHECK(portFightBgmRefused(PORT_BGM_WIN1, field, id, story, win) == (boss && !win), "%s (%s): its win", bgm, map);
        CHECK(portFightBgmRefused(PORT_BGM_WIN2, field, id, story, win) == (boss && !win), "%s (%s): its win", bgm, map);
        CHECK(portFightBgmRefused(PORT_BGM_WIN1, field, id, story, 0) == boss, "%s (%s): the game's own", bgm, map);
    }
}

/* the string in line, before its comment note ("BGM_X", // bgmName) */
static int noted(const char* line, const char* note, char* out, size_t size) {
    const char* q = strchr(line, '"');
    if (q == NULL || strstr(line, note) == NULL) {
        return 0;
    }
    snprintf(out, size, "%.*s", (int)strcspn(q + 1, "\""), q + 1);
    return 1;
}

static void testFights(const char* tree) {
    static const char* const kTables[] = {
        "aji/src/data/battle/battle_database_aji", "bom/src/data/battle/battle_database_bom",
        "dou/src/data/battle/battle_database_dou", "eki/src/data/battle/battle_database_eki",
        "gon/src/data/battle/battle_database_gon", "gor/src/data/battle/battle_database_gor",
        "gra/src/data/battle/battle_database_gra", "hei/src/data/battle/battle_database_hei",
        "jin/src/data/battle/battle_database_jin", "jon/src/data/battle/battle_database_jon",
        "las/src/data/battle/battle_database_las", "moo/src/data/battle/battle_database_moo",
        "mri/src/data/battle/battle_database_mri", "muj/src/data/battle/battle_database_muj",
        "nok/src/battle_database_nok",             "pik/src/battle_database_pik",
        "rsh/src/data/battle/battle_database_rsh", "tik/src/data/battle/battle_database_tik",
        "tou2/src/data/battle/battle_database_tou", "win/src/data/battle/battle_database_win",
    };
    size_t i;
    for (i = 0; i < sizeof(kTables) / sizeof(kTables[0]); i++) {
        char path[600], line[1024], area[8], map[32], bgm[48];
        FILE* f;
        snprintf(path, sizeof(path), "%s/rels/%s.c", tree, kTables[i]);
        snprintf(area, sizeof(area), "%s", strrchr(kTables[i], '_') + 1);
        snprintf(map, sizeof(map), "%s_00", area);
        f = fopen(path, "rb");
        CHECK(f != NULL, "%s", path);
        while (f != NULL && fgets(line, sizeof(line), f) != NULL) {
            char name[32];
            if (noted(line, "// mapName", name, sizeof(name))) {
                /* (a table's other rooms keep the area's: the fight is found by the table of the area it is in) */
                snprintf(map, sizeof(map), strncmp(name, area, 3) == 0 ? "%s" : "%.3s_00",
                         strncmp(name, area, 3) == 0 ? name : area);
            } else if (noted(line, "// bgmName", bgm, sizeof(bgm)) && strncmp(bgm, "BGM_", 4) == 0) {
                fight(bgm, map);
            }
        }
        if (f != NULL) {
            fclose(f);
        }
    }
    fight("BGM_BOSS_STG8_LAST_BOSS1", "las_28"); /* (started by her own script: unit_boss_black_peach.c) */
    CHECK(sBosses >= 20, "only %d boss fights found", sBosses);
}

int main(int argc, char** argv) {
    const char* tree = argc > 1 ? argv[1] : ".";
    readList(tree);
    testRule();
    readCopy();
    testFights(tree);
    printf("fight_bgm_test: %d fights (%d with a boss's theme, %d with the game's own music), %d checks, %d failed\n",
           sFights, sBosses, sNoTheme, sChecks, sFailures);
    return sFailures != 0;
}
