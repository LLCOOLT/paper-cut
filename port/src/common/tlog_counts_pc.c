/* Defeat counts (port/include/port/tlog_ledger.h): how many of each Tattle Log foe this save file has defeated, kept
 * beside the memory card as the stats are (<user>/TattleCounts/<game id>/file<n>.txt; port/include/port/
 * record_file.h). Counting only: the pages draw the counts (port/src/aurora/tlog_gold_aurora.c). Not in the
 * save-state section (a state loaded doesn't take counts back, as the stats). */
#include "port/file_in_play.h"
#include "port/tlog_ledger.h"
#include "port/enemy_variant.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/pm64_enemy.h"
#include "port/practice.h"
#include "port/record_file.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/spm_foes.h"
#include "port/stats.h"
#include "port/statesync.h"
#include "port/turn_replay.h"
#include "battle/battle.h"
#include "battle/battle_unit.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "mario/mariost.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef TTYD_BACKEND_AURORA
int portSpmBossTattleCardIs(int kind); /* spm_bosses_aurora.c */
int portSsBossTattleCardIs(int kind);  /* ss_bosses_aurora.c */
#endif

#define KEY_LEN 72
#define ENTRIES 1024

typedef struct {
    char key[KEY_LEN];
    int count;
} Count;

static Count sCounts[ENTRIES];
static int sCountN;
static char sPath[1024]; /* this file's record, "" none */
static char sName[20];
static int sDirty, sTestTried;

int portTlogCountsOn(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("tattle_counts", 1, 0, 1);
    }
    return sOn == NULL || *sOn != 0;
}

static Count* find(const char* key, int make) {
    int i;
    for (i = 0; i < sCountN; i++) {
        if (strcmp(sCounts[i].key, key) == 0) {
            return &sCounts[i];
        }
    }
    if (!make || sCountN >= ENTRIES || strlen(key) >= KEY_LEN) {
        return NULL;
    }
    snprintf(sCounts[sCountN].key, KEY_LEN, "%s", key);
    sCounts[sCountN].count = 0;
    return &sCounts[sCountN++];
}

/* --- the record --- */

static void writeOut(void) {
    FILE* f;
    int i;
    if (!sDirty || sPath[0] == '\0') {
        return;
    }
    portPracticeGameDir("TattleCounts");
    if ((f = portRecordWriteOpen(sPath)) == NULL) {
        portRecordOwed(writeOut);
        return;
    }
    fprintf(f, "name=%s\n", sName);
    for (i = 0; i < sCountN; i++) {
        if (sCounts[i].count > 0) {
            fprintf(f, "%s %d\n", sCounts[i].key, sCounts[i].count);
        }
    }
    if (portRecordWriteClose(f, sPath, 1)) { /* (with its backup, not synced: it is written as the game plays, port/record_file.h) */
        sDirty = 0;
    } else {
        portRecordOwed(writeOut);
    }
}

void portTlogCountsFlush(void) {
    writeOut();
}

void portTlogCountsFileDone(void) {
    sDirty = 0;
}

static void readIn(FILE* f) {
    char line[160];
    while (fgets(line, sizeof(line), f) != NULL) {
        char* sp;
        Count* c;
        int n;
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '\0' || line[0] == '#' || strncmp(line, "name=", 5) == 0) {
            continue;
        }
        /* "<key> <count>": the key may hold spaces (an English name), the count is the last word */
        if ((sp = strrchr(line, ' ')) == NULL || (n = atoi(sp + 1)) <= 0) {
            continue;
        }
        *sp = '\0';
        if ((c = find(line, 1)) != NULL) {
            c->count += n; /* (0 before, but for a record read late: fileAgain) */
        }
    }
}

static void pathFor(int slot) {
    snprintf(sName, sizeof(sName), "%.16s", (const char*)gp->playerName);
    snprintf(sPath, sizeof(sPath), "%s/TattleCounts/%s/file%d.txt", portPracticeUserDir(), PORT_GAME_ID, slot + 1);
}

/* this file's record couldn't be read as it was loaded, and can be now */
static void fileAgain(FILE* f, const char* path) {
    if (strcmp(path, sPath) == 0) {
        readIn(f);
        sDirty = 1;
        portRecordOwed(writeOut);
    }
}

void portTlogCountsFileLoaded(void) {
    FILE* f;
    sCountN = 0;
    sPath[0] = '\0';
    sDirty = 0;
    if (gp == NULL || gp->lastSlot < 0 || gp->lastSlot > 3 || portReplayApart()) {
        return; /* (a replay's start, maybe another player's: no file's record meanwhile) */
    }
    pathFor((int)gp->lastSlot);
    if (portFileNewGame()) {
        portRecordSetAside(sPath, "tattle counts"); /* a new game: counts of its own, the old ones set aside */
        return;
    }
    /* (whatever the name in it: a file's record is never started over, port/record_file.h) */
    if ((f = portRecordOpen(sPath, sName, "tattle counts", NULL, 0, fileAgain)) != NULL) {
        readIn(f);
        fclose(f);
    }
    printf("[tlog] file %d: %d foes' counts\n", (int)gp->lastSlot + 1, sCountN);
    fflush(stdout);
}

/* tests: $TTYD_ACHIEVEMENT_FILE=<1-4> counts a game booted into a map (no file loaded) as that file, as the stats
   do; $TTYD_TLOG_SEED="<key>=<n>,..." starts it with those counts ("t1=99": a Goomba from gold) */
static void testFile(void) {
    const char* file;
    const char* seed;
    char buf[512];
    char* tok;
    if (sTestTried || sPath[0] != '\0' || gp == NULL) {
        return;
    }
    sTestTried = 1;
    file = getenv("TTYD_ACHIEVEMENT_FILE");
    if (file == NULL || atoi(file) < 1 || atoi(file) > 4) {
        return;
    }
    pathFor(atoi(file) - 1);
    seed = getenv("TTYD_TLOG_SEED");
    snprintf(buf, sizeof(buf), "%s", seed != NULL ? seed : "");
    for (tok = strtok(buf, ","); tok != NULL; tok = strtok(NULL, ",")) {
        char* eq = strrchr(tok, '=');
        Count* c;
        if (eq != NULL) {
            *eq = '\0';
            if ((c = find(tok, 1)) != NULL) {
                c->count = atoi(eq + 1);
            }
        }
    }
    sDirty = 1;
    printf("[tlog] test file %d: counted as loaded%s\n", atoi(file), seed != NULL ? ", seeded" : "");
    fflush(stdout);
}

/* --- counting --- */

int portTlogUnitKey(const struct BattleUnit* unit, char* key, int size) {
    const PortEnemyVariant* v;
    int kind, r;
    if (unit == NULL || key == NULL || size <= 0) {
        return 0;
    }
    key[0] = '\0';
    kind = (int)unit->currentKind;
#ifdef TTYD_BACKEND_AURORA
    {
        const char* k = NULL;
        const char* prefix = "";
        if (portSpmBossTattleCardIs(kind)) {
            k = portSpmBossFightKey();
            prefix = "sb:";
        } else if (portSsBossTattleCardIs(kind)) {
            k = portSsBossFightKey();
            prefix = "xb:";
        }
        if (k != NULL) {
            snprintf(key, (size_t)size, "%s%s", prefix, k);
            return 1;
        }
    }
    if ((r = portPm64BossDefeatKey(unit, key, size)) != 0) {
        return r;
    }
#else
    (void)r;
#endif
    if ((v = portEnemyVariantOf(unit)) != NULL) {
        if (v->pm64 > 0) {
            const Pm64EnemyInfo* e = portPm64EnemyInfo(v->pm64 - 1);
            if (e == NULL) {
                return 2;
            }
            snprintf(key, (size_t)size, "p:%s", e->english);
            return 1;
        }
        if (v->spm > 0) {
            const char* e = portSpmFoeEnglish(v->spm - 1);
            if (e == NULL || e[0] == '\0') {
                return 2;
            }
            snprintf(key, (size_t)size, "s:%s", e);
            return 1;
        }
    }
    if (kind >= UNIT_GOOMBA && kind < UNIT_UNUSED_TREE) {
        snprintf(key, (size_t)size, "t%d", kind);
        return 1;
    }
    return 0;
}

static int counting(void) {
    if (!portFileInPlay() || portReplayActive() || portReplayApart() || portTurnReplayPlaying() || portStateSyncCopyHeld() ||
        (gPortStatsSkip != NULL && gPortStatsSkip())) {
        return 0; /* (a replay, a turn played back, a puzzle, a co-op guest in the host's world: not this file's) */
    }
    testFile();
    return sPath[0] != '\0';
}

static void add(const char* key) {
    Count* c;
    if (!counting() || (c = find(key, 1)) == NULL) {
        return;
    }
    c->count++;
    sDirty = 1;
    printf("[tlog] defeated %s: %d%s\n", key, c->count, c->count == PORT_TLOG_GOLD ? " gold" : "");
    fflush(stdout);
}

void portTlogDefeated(const struct BattleUnit* unit) {
    char key[KEY_LEN];
    if (unit == NULL) {
        return;
    }
#ifdef TTYD_BACKEND_AURORA
    if (portSpmBossTattleCardIs((int)unit->currentKind) || portSsBossTattleCardIs((int)unit->currentKind)) {
        return; /* (a Star Haven boss counts once its fight is won: portTlogCountKey) */
    }
#endif
    if (portTlogUnitKey(unit, key, (int)sizeof(key)) == 1) {
        add(key);
    }
}

void portTlogCountKey(const char* prefix, const char* key) {
    char k[KEY_LEN];
    if (key == NULL || key[0] == '\0') {
        return;
    }
    snprintf(k, sizeof(k), "%s%s", prefix != NULL ? prefix : "", key);
    add(k);
    writeOut(); /* (the fight's over: kept now) */
}

int portTlogCount(const char* key) {
    const Count* c;
    if (key == NULL) {
        return 0;
    }
    testFile();
    c = find(key, 0);
    return c != NULL ? c->count : 0;
}

int portTlogCountKind(int kind) {
    char key[16];
    snprintf(key, sizeof(key), "t%d", kind);
    return portTlogCount(key);
}
