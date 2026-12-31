/* Enhancements, the second batch (port/include/port/gameplus.h): badge
 * loadouts, storage at every Save Block, the walk-speed boost, coin and EXP
 * multipliers, the Star Piece and Shine Sprite tracker, faster text outside
 * battle, the jukebox and the shops' junk-item helper. Every one off by
 * default. What a file keeps of them (loadouts, tracks heard) is in a text
 * file beside the save, never in it. */
#include "port/port_text.h"
#include "port/file_in_play.h"
#include "port/run_rules.h"
#include "port/ap_native.h"
#include "port/file_pc.h"
#include "port/chapter_goods.h"
#include "port/coop_partners.h"
#include "port/discover.h"
#include "port/labs.h"
#include "port/open_world.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "port/file_write.h"
#include "port/gameplus.h"
#include "port/player_menu.h"
#include "port/postgame_extra.h"
#include "port/ui_kit.h"
#include "port/hud.h"
#include "port/cosmetics.h" /* PortTexInfo, portIconTexture */
#include "driver/icondrv.h"
#include "driver/dispdrv.h"
#include "port/qol.h"
#include "port/hint_log.h"
#include "port/record_file.h"
#include "port/replay.h"
#include "port/rules.h"
#include "port/statesync.h"
#include "port/settings.h"
#include "port/practice.h"
#include "port/tr.h"
#include "port/troubles_more.h"
#include "version.h"
#include "system.h"
#include "pmario_sound.h"
#include "driver/seqdrv.h"
#include "evt/evt_story.h"
#include "driver/swdrv.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "data/item_data.h"
#include "manager/evtmgr.h"
#include "manager/evtmgr_cmd.h"
#include "evt/evt_cmd.h"

/* the second batch's settings: key, default, range */
static const struct {
    const char* key;
    int def, min, max;
} kSettings2[] = {
    {"badge_loadouts", 0, 0, 1},
    {"coop_own_badges", 0, 0, 1}, /* co-op players 2-4's own badge sets (portCoopPartnerBadges) */
    {"storage_anywhere", 0, 0, 1},
    {"walk_boost", 1, 0, 1}, /* Sprint: on by default (0.6.0; only while its control is held) */
    {"walk_boost_speed", 150, 110, 200},
    {"walk_boost_key", 0, 0, 3},
    {"walk_boost_pad", 0, 0, 3},
    {"coin_multiplier", 0, 0, 4},
    {"exp_multiplier", 0, 0, 4},
    {"collectible_tracker", 0, 0, 4},
    {"collectible_tracker_scope", 0, 0, 2}, /* PORT_COLLECT_ROOM... */
    {"side_bar_counters", 3, 0, 3},         /* 0 off, else PORT_COLLECT_ROOM... + 1 (side_bars.cpp) */
    {"fast_field_text", 0, 0, 1},
    {"jukebox", 0, 0, 1},
    {"sell_helper", 0, 0, 1},
};

void portGameplus2Declare(void) {
    static int declared;
    size_t i;
    if (declared) {
        return;
    }
    declared = 1;
    for (i = 0; i < sizeof(kSettings2) / sizeof(kSettings2[0]); i++) {
        portSettingsDeclare(kSettings2[i].key, kSettings2[i].def, kSettings2[i].min, kSettings2[i].max);
    }
}

/* a game is being played (its pouch and flags are the file's) */
static int playing(void) {
    const s32 seq = (s32)seqGetSeq();
    return (seq == SEQ_GAME || seq == SEQ_BATTLE || seq == SEQ_MAP_CHANGE) && pouchGetPtr() != NULL &&
           !portGameOpening();
}

/* --- What a file keeps beside its save --- */

#define BGM_WORDS ((0x106 + 31) / 32)
#define LOADOUT_MAX 64
#define ART_WORDS 8 /* (our own room for 256 pictures; one past it counts as looked at) */

typedef struct Loadout {
    char name[PORT_LOADOUT_NAME];
    int count;
    s16 badges[LOADOUT_MAX];
} Loadout;

static struct {
    int slot; /* the save slot loaded, -1 none */
    u32 heard[BGM_WORDS];
    Loadout loadouts[PORT_LOADOUT_COUNT];
    u32 seen[2]; /* the scenes seen on this file (portSceneSeen, qol_pc.c) */
    u32 inn[2];  /* the partner chats at inns heard on this file (portInnChatHeard, inn_chats_pc.c) */
    char fortunes[PORT_FORTUNE_COUNT][24]; /* Merluvlee's last readings, newest first (portFortuneRecord) */
    int stock; /* the shop stock last told of by the restock notice (portFileStock, qol_pc.c) */
    int tattles; /* Goombella's field Tattles heard on this file: their messages' hashes (portTattleHeard) */
    u32 tattle[PORT_TATTLE_MAX];
    int coopSet[3]; /* co-op players 2-4's badge sets: 1 + a loadout, 0 Mario's (portCoopBadgeSetOf) */
    int hadKnown; /* what it had when the chapters began to open its pictures and tracks (port/chapter_goods.h): */
    int hadPieces, hadSprites; /* its Star Pieces and Shine Sprites, and the chapters whose pictures were open (bits) */
    u32 hadChapters;
    u32 art[ART_WORDS]; /* the Art page's pictures looked at (portArtSeen) */
    u8 troubleHint[31]; /* each Trouble's hint bought: its step, 0 none (portTroubleHintKept, troubles_more_pc.c) */
} sFile = {-1};

static void filePath(char* out, size_t size, int slot) {
#if VERSION == VERSION_JP
    const char* v = "jp";
#elif VERSION == VERSION_EU
    const char* v = "eu";
#else
    const char* v = "us";
#endif
    snprintf(out, size, "%s/gameplus_%s_file%d.txt", portPracticeUserDir(), v, slot + 1);
}

static int sNewIn = -1; /* the slot a new game was begun in, while what it has there hasn't been looked at */

static void fileWrite(void) {
    char path[512];
    FILE* f;
    int i, j;
    if (sFile.slot < 0 || portReplayApart()) {
        return; /* (a replay watched, a ghost raced: that game's file isn't the player's in the slot) */
    }
    filePath(path, sizeof(path), sFile.slot);
    f = portFileWriteOpen(path, "w");
    if (f == NULL) {
        portRecordOwed(fileWrite);
        return;
    }
    fprintf(f, "heard=");
    for (i = 0; i < BGM_WORDS; i++) {
        fprintf(f, "%s%08x", i ? "," : "", (unsigned)sFile.heard[i]);
    }
    fprintf(f, "\n");
    fprintf(f, "seen=%08x,%08x\n", (unsigned)sFile.seen[0], (unsigned)sFile.seen[1]);
    if (sFile.inn[0] != 0 || sFile.inn[1] != 0) {
        fprintf(f, "inn=%08x,%08x\n", (unsigned)sFile.inn[0], (unsigned)sFile.inn[1]);
    }
    fprintf(f, "stock=%d\n", sFile.stock);
    fprintf(f, "tattle=");
    for (i = 0; i < sFile.tattles; i++) {
        fprintf(f, "%s%08x", i ? "," : "", (unsigned)sFile.tattle[i]);
    }
    fprintf(f, "\n");
    for (i = 0; i < PORT_FORTUNE_COUNT; i++) {
        if (sFile.fortunes[i][0] != '\0') {
            fprintf(f, "fortune%d=%s\n", i, sFile.fortunes[i]);
        }
    }
    for (i = 0; i < PORT_LOADOUT_COUNT; i++) {
        const Loadout* l = &sFile.loadouts[i];
        fprintf(f, "loadout%d=%s\nbadges%d=", i, l->name, i);
        for (j = 0; j < l->count; j++) {
            fprintf(f, "%s%d", j ? "," : "", l->badges[j]);
        }
        fprintf(f, "\n");
    }
    for (i = 0; i < 3; i++) {
        if (sFile.coopSet[i] > 0) {
            fprintf(f, "coopset%d=%d\n", i + 2, sFile.coopSet[i]);
        }
    }
    if (sFile.hadKnown) {
        fprintf(f, "had=%d,%d,%x\n", sFile.hadPieces, sFile.hadSprites, (unsigned)sFile.hadChapters);
    }
    for (i = 0; i < ART_WORDS && sFile.art[i] == 0; i++) {
    }
    if (i < ART_WORDS) {
        fprintf(f, "art=");
        for (i = 0; i < ART_WORDS; i++) {
            fprintf(f, "%s%08x", i > 0 ? "," : "", (unsigned)sFile.art[i]);
        }
        fprintf(f, "\n");
    }
    for (i = 1; i <= 30 && sFile.troubleHint[i] == 0; i++) {
    }
    if (i <= 30) {
        fprintf(f, "hints=");
        for (i = 1; i <= 30; i++) {
            fprintf(f, "%s%d", i > 1 ? "," : "", sFile.troubleHint[i]);
        }
        fprintf(f, "\n");
    }
    if (!portFileWriteClose(f, path)) {
        portRecordOwed(fileWrite);
    }
}

static void fileEmpty(void);

/* reads what slot's file keeps (nothing when there is no file yet) */
static void fileRead(int slot) {
    char path[512], line[PORT_TATTLE_MAX * 9 + 64];
    int read;
    FILE* f;
    memset(&sFile, 0, sizeof(sFile));
    sFile.slot = slot;
    filePath(path, sizeof(path), slot);
    f = portKeptOpen(path, "r", &read);
    if (!read) {
        sFile.slot = -1; /* (there, but it can't be read now: asked for again, never written over) */
    } else if (f == NULL) {
        sNewIn = -1;
    }
    if (f == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        char* eq = strchr(line, '=');
        char* v;
        int i;
        line[strcspn(line, "\r\n")] = '\0';
        if (eq == NULL) {
            continue;
        }
        *eq = '\0';
        v = eq + 1;
        if (!strcmp(line, "heard")) {
            for (i = 0; i < BGM_WORDS && *v != '\0'; i++) {
                sFile.heard[i] = (u32)strtoul(v, &v, 16);
                v += *v == ',';
            }
        } else if (!strcmp(line, "seen")) {
            for (i = 0; i < 2 && *v != '\0'; i++) {
                sFile.seen[i] = (u32)strtoul(v, &v, 16);
                v += *v == ',';
            }
        } else if (!strcmp(line, "inn")) {
            for (i = 0; i < 2 && *v != '\0'; i++) {
                sFile.inn[i] = (u32)strtoul(v, &v, 16);
                v += *v == ',';
            }
        } else if (!strcmp(line, "had")) {
            unsigned chapters = 0;
            sFile.hadKnown = sscanf(v, "%d,%d,%x", &sFile.hadPieces, &sFile.hadSprites, &chapters) == 3;
            sFile.hadChapters = chapters;
        } else if (!strcmp(line, "hints")) {
            for (i = 1; i <= 30 && *v != '\0'; i++) {
                const long step = strtol(v, &v, 10);
                sFile.troubleHint[i] = step > 0 && step < 10 ? (u8)step : 0;
                v += *v == ',';
            }
        } else if (!strcmp(line, "art")) {
            for (i = 0; i < ART_WORDS && *v != '\0'; i++) {
                sFile.art[i] = (u32)strtoul(v, &v, 16);
                v += *v == ',';
            }
        } else if (!strcmp(line, "stock")) {
            sFile.stock = atoi(v);
        } else if (!strcmp(line, "tattle")) {
            while (*v != '\0' && sFile.tattles < PORT_TATTLE_MAX) {
                char* end;
                const u32 t = (u32)strtoul(v, &end, 16);
                if (end == v) {
                    v++; /* (not a number: skipped, not kept as a 0) */
                    continue;
                }
                v = end;
                sFile.tattle[sFile.tattles++] = t;
                v += *v == ',';
            }
        } else if (!strncmp(line, "coopset", 7)) {
            i = atoi(line + 7) - 2;
            if (i >= 0 && i < 3 && atoi(v) >= 0 && atoi(v) <= PORT_LOADOUT_COUNT) {
                sFile.coopSet[i] = atoi(v);
            }
        } else if (!strncmp(line, "fortune", 7)) {
            i = atoi(line + 7);
            if (i >= 0 && i < PORT_FORTUNE_COUNT) {
                snprintf(sFile.fortunes[i], sizeof(sFile.fortunes[i]), "%s", v);
            }
        } else if (!strncmp(line, "loadout", 7)) {
            i = atoi(line + 7);
            if (i >= 0 && i < PORT_LOADOUT_COUNT) {
                snprintf(sFile.loadouts[i].name, PORT_LOADOUT_NAME, "%s", v);
            }
        } else if (!strncmp(line, "badges", 6)) {
            Loadout* l;
            i = atoi(line + 6);
            if (i < 0 || i >= PORT_LOADOUT_COUNT) {
                continue;
            }
            l = &sFile.loadouts[i];
            while (*v != '\0' && l->count < LOADOUT_MAX) {
                char* end;
                const long id = strtol(v, &end, 10);
                if (end == v) {
                    v++; /* (not a number: a space, a stray letter in a hand-edited file) skipped */
                    continue;
                }
                v = end;
                if (id >= BADGE_MIN && id < BADGE_MAX) {
                    l->badges[l->count++] = (s16)id;
                }
                v += *v == ',';
            }
        }
    }
    fclose(f);
    if (sNewIn == slot) {
        fileEmpty();
    }
}

static void hadNote(void);

/* the file in the slot being played, read once per slot; FALSE when no game runs */
static int fileLoad(void) {
    if (!playing()) {
        return 0;
    }
    if (sFile.slot != gp->saveSlot) {
        fileRead(gp->saveSlot);
        if (sFile.slot < 0) {
            return 0;
        }
    }
    if (!sFile.hadKnown && portFileOwn()) {
        hadNote(); /* (a file from before 0.7.1, or a new one, played for the first time) */
    }
    return 1;
}

/* a file loaded: what its slot keeps read again (the slot's records may be another save's now: file_in_play.h) */
static int sHadDue; /* a file loaded, not yet asked what it had */

void portGameplus2FileLoaded(void) {
    if (!portFileNewGame()) {
        sNewIn = -1; /* (another save in the slot since, maybe with a list of its own) */
    }
    sFile.slot = -1;
    sHadDue = 1;
}

/* What the file had before the chapters counted is noted as it begins to play, not as the Art page or the Jukebox is
 * first opened: pieces found in between would count as had, open by the old share and never be New */
static void hadFrame(void) {
    if (sHadDue && playing() && !portReplayActive() && !portStateSyncCopyHeld()) {
        sHadDue = !fileLoad();
    }
}

/* what the slot's last game had done isn't the new one's */
static void fileEmpty(void) {
    sNewIn = -1;
    memset(sFile.heard, 0, sizeof(sFile.heard)); /* the loadouts and the badge sets of co-op stay: they are the player's */
    memset(sFile.seen, 0, sizeof(sFile.seen));
    memset(sFile.inn, 0, sizeof(sFile.inn));
    memset(sFile.art, 0, sizeof(sFile.art));
    memset(sFile.troubleHint, 0, sizeof(sFile.troubleHint));
    memset(sFile.fortunes, 0, sizeof(sFile.fortunes));
    sFile.stock = 0;
    sFile.tattles = 0;
    sFile.hadKnown = 1; /* (a new game had nothing open before) */
    sFile.hadPieces = sFile.hadSprites = 0;
    sFile.hadChapters = 0;
    fileWrite();
}

/* Emptied at the first look that can read it, once the new game is loaded: until then the slot may have the last file's
 * own yet, on its way into Save files with that file (a record of it held by another program) */
void portGameplus2NewFile(void) {
    sFile.slot = -1;
    sNewIn = gp->saveSlot;
}

/* --- Partner chats at inns heard on this file (inn_chats_pc.c) --- */

int portInnChatHeard(int id, int mark) {
    int was;
    if (id < 0 || id >= 64 || !fileLoad()) {
        return 1;
    }
    was = (sFile.inn[id / 32] >> (id % 32)) & 1;
    if (mark && !was) {
        sFile.inn[id / 32] |= 1u << (id % 32);
        fileWrite();
    }
    return was;
}

/* --- Scenes seen on this file (Skip repeated scenes, qol_pc.c) --- */

int portSceneSeen(int id, int mark) {
    int was;
    if (id < 0 || id >= 64) {
        return 0;
    }
    if (mark) {
        portSceneSeenEver(id, 1); /* (every mark also counts for the whole device) */
    }
    if (!fileLoad()) {
        return 0;
    }
    was = (sFile.seen[id / 32] >> (id % 32)) & 1;
    if (mark && !was) {
        sFile.seen[id / 32] |= 1u << (id % 32);
        fileWrite();
    }
    return was;
}

/* --- Merluvlee's readings on this file (Notes, qol_pc.c) --- */

void portFortuneRecord(const char* label) {
    int i;
    if (label == NULL || label[0] == '\0' || strlen(label) >= sizeof(sFile.fortunes[0]) || !fileLoad()) {
        return;
    }
    for (i = 0; i < PORT_FORTUNE_COUNT - 1 && strcmp(sFile.fortunes[i], label) != 0; i++) {
    }
    memmove(sFile.fortunes[1], sFile.fortunes[0], (size_t)i * sizeof(sFile.fortunes[0]));
    snprintf(sFile.fortunes[0], sizeof(sFile.fortunes[0]), "%s", label);
    fileWrite();
}

/* --- A Trouble's hint bought on this file (port/include/port/troubles_more.h) --- */

int portTroubleHintKept(int id, int set, int step) {
    if (id < 1 || id > 30 || !fileLoad()) {
        return 0;
    }
    if (set && sFile.troubleHint[id] != step) {
        sFile.troubleHint[id] = (u8)step;
        fileWrite();
    }
    return sFile.troubleHint[id];
}

int portTattleHeard(const char* tag, int mark) {
    u32 h = 2166136261u;
    const char* p;
    int i;
    if (tag == NULL || tag[0] == '\0' || !fileLoad()) {
        return 1;
    }
    for (p = tag; *p != '\0'; p++) {
        h = (h ^ (u8)*p) * 16777619u; /* FNV-1a */
    }
    for (i = 0; i < sFile.tattles; i++) {
        if (sFile.tattle[i] == h) {
            return 1;
        }
    }
    if (mark && sFile.tattles < PORT_TATTLE_MAX) {
        sFile.tattle[sFile.tattles++] = h;
        fileWrite();
    }
    return 0;
}

/* whether msgSearch has the tag, not logging it as missing (driver/msgdrv.h) */
int portMsgHas(const char* tag);

const char* (*gPortTattleTagHook)(const char* name);

const char* portTattleTag(const char* name) {
    const char* own = gPortTattleTagHook != NULL && name != NULL ? gPortTattleTagHook(name) : NULL;
    if (own != NULL && portMsgHas(own)) {
        return own;
    }
    if (name == NULL || name[0] == 0 || !portMsgHas(name)) {
        return "pc_tattle_npc";
    }
    return name;
}

const char* (*gPortTattleMapHook)(const char* tag);

const char* portTattleMapTag(const char* tag) {
    const char* own = gPortTattleMapHook != NULL ? gPortTattleMapHook(tag) : NULL;
    return own != NULL && portMsgHas(own) ? own : tag;
}

int portFileStock(int set, int value) {
    if (!fileLoad()) {
        return -1;
    }
    if (set && sFile.stock != value) {
        sFile.stock = value;
        fileWrite();
    }
    return sFile.stock;
}

int portFortuneGet(int i, char* label, int size) {
    if (i < 0 || i >= PORT_FORTUNE_COUNT || size <= 0 || !fileLoad() || sFile.fortunes[i][0] == '\0') {
        return 0;
    }
    snprintf(label, (size_t)size, "%s", sFile.fortunes[i]);
    return 1;
}

/* the scenes seen on any file of this device (a replay's story scenes), read once */
static u32 sEver[2];
static int sEverRead;

static void everPath(char* out, size_t size) {
#if VERSION == VERSION_JP
    const char* v = "jp";
#elif VERSION == VERSION_EU
    const char* v = "eu";
#else
    const char* v = "us";
#endif
    snprintf(out, size, "%s/gameplus_%s_seen.txt", portPracticeUserDir(), v);
}

/* what the list has, with what was seen before it could be read (another program held it) */
static void everRead(void) {
    char path[512];
    unsigned a = 0, b = 0;
    FILE* f;
    if (sEverRead) {
        return;
    }
    everPath(path, sizeof(path));
    f = portKeptOpen(path, "r", &sEverRead);
    if (f != NULL) {
        if (fscanf(f, "seen=%x,%x", &a, &b) >= 1) {
            sEver[0] |= a;
            sEver[1] |= b;
        }
        fclose(f);
    }
}

/* (not over one that couldn't be read yet, and again when a full disk took none: a scene is seen once) */
static void everWrite(void) {
    char path[512];
    FILE* f;
    everRead();
    everPath(path, sizeof(path));
    f = sEverRead ? portFileWriteOpen(path, "w") : NULL;
    if (f != NULL) {
        fprintf(f, "seen=%08x,%08x\n", (unsigned)sEver[0], (unsigned)sEver[1]);
    }
    if (f == NULL || !portFileWriteClose(f, path)) {
        portRecordOwedDevice(everWrite);
    }
}

int portSceneSeenEver(int id, int mark) {
    int was;
    if (id < 0 || id >= 64) {
        return 0;
    }
    everRead();
    was = (sEver[id / 32] >> (id % 32)) & 1;
    if (mark && !was && !portReplayApart()) {
        sEver[id / 32] |= 1u << (id % 32);
        everWrite();
    }
    return was;
}

/* --- Badge loadouts --- */

int portLoadoutGet(int i, char* name, int nameSize) {
    if (i < 0 || i >= PORT_LOADOUT_COUNT || !fileLoad()) {
        return -1;
    }
    if (name != NULL) {
        snprintf(name, nameSize, "%s", sFile.loadouts[i].name);
    }
    return sFile.loadouts[i].count;
}

void portLoadoutRename(int i, const char* name) {
    char* n;
    if (i < 0 || i >= PORT_LOADOUT_COUNT || !fileLoad()) {
        return;
    }
    n = sFile.loadouts[i].name;
    snprintf(n, PORT_LOADOUT_NAME, "%s", name);
    n[strcspn(n, "\r\n")] = '\0';
    fileWrite();
}

int portLoadoutStore(int i) {
    PouchData* pouch = pouchGetPtr();
    Loadout* l;
    int k;
    if (i < 0 || i >= PORT_LOADOUT_COUNT || !fileLoad()) {
        return 0;
    }
    l = &sFile.loadouts[i];
    l->count = 0;
    for (k = 0; k < MAX_BADGES && l->count < LOADOUT_MAX; k++) {
        if (pouch->equippedBadges[k] != 0) {
            l->badges[l->count++] = pouch->equippedBadges[k];
        }
    }
    if (l->name[0] == '\0') {
        snprintf(l->name, PORT_LOADOUT_NAME, "Loadout %d", i + 1);
    }
    fileWrite();
    printf("[gameplus] loadout %d stored: %d badges\n", i + 1, l->count);
    fflush(stdout);
    return l->count;
}

int portLoadoutBadges(int i, short* out, int max) {
    int k;
    if (i < 0 || i >= PORT_LOADOUT_COUNT || !fileLoad()) {
        return -1;
    }
    for (k = 0; k < sFile.loadouts[i].count && k < max; k++) {
        out[k] = sFile.loadouts[i].badges[k];
    }
    return k;
}

int portLoadoutPut(int i, const char* name, const short* ids, int count) {
    Loadout* l;
    int k;
    if (i < 0 || i >= PORT_LOADOUT_COUNT || !fileLoad()) {
        return -1;
    }
    l = &sFile.loadouts[i];
    l->count = 0;
    for (k = 0; k < count && l->count < LOADOUT_MAX; k++) {
        if (ids[k] != 0) {
            l->badges[l->count++] = ids[k];
        }
    }
    if (name != NULL && name[0] != '\0') {
        snprintf(l->name, PORT_LOADOUT_NAME, "%s", name);
        l->name[strcspn(l->name, "\r\n")] = '\0';
    } else if (l->name[0] == '\0') {
        snprintf(l->name, PORT_LOADOUT_NAME, "Loadout %d", i + 1);
    }
    fileWrite();
    printf("[gameplus] loadout %d put from a code: %d badges\n", i + 1, l->count);
    fflush(stdout);
    return l->count;
}

static int sWearPending = -1; /* a loadout asked for in the Start menu, worn once it is closed */

void portSaveStateNotice(const char* text); /* a notice over the picture (savestate_aurora.c) */

int portLoadoutWear(int i, char* msg, int msgSize);

void portLoadoutFrame(void) {
    char msg[128];
    const int i = sWearPending;
    hadFrame();
    if (i < 0) {
        return;
    }
    if (seqGetSeq() != SEQ_GAME) {
        sWearPending = -1; /* (a battle or the title came first: dropped) */
        return;
    }
    if (marioStGetSystemLevel() != 0) {
        return;
    }
    sWearPending = -1;
    portLoadoutWear(i, msg, sizeof(msg));
    portSaveStateNotice(msg);
}

/* each badge of list takes the first copy in the bag not taken yet (and not worn in skip, by bag slot, when
 * skip isn't NULL): worn by bag slot (zeroed first), *cost their BP; how many were found */
static int takeCopies(const s16* list, int count, const s16* skip, s16* worn, int* cost) {
    PouchData* pouch = pouchGetPtr();
    int j, k, found = 0;
    memset(worn, 0, sizeof(s16) * MAX_BADGES);
    *cost = 0;
    for (j = 0; j < count; j++) {
        for (k = 0; k < MAX_BADGES; k++) {
            if (pouch->badges[k] == list[j] && worn[k] == 0 && (skip == NULL || skip[k] == 0)) {
                worn[k] = pouch->badges[k];
                *cost += itemDataTable[worn[k]].bp_cost;
                found++;
                break;
            }
        }
    }
    return found;
}

int portLoadoutCost(int i, int* found) {
    s16 worn[MAX_BADGES];
    int cost, n;
    if (i < 0 || i >= PORT_LOADOUT_COUNT || !fileLoad()) {
        return -1;
    }
    n = takeCopies(sFile.loadouts[i].badges, sFile.loadouts[i].count, NULL, worn, &cost);
    if (found != NULL) {
        *found = n;
    }
    return cost;
}

int portLoadoutWearNow(int i, int* cost, int* found) {
    PouchData* pouch = pouchGetPtr();
    s16 worn[MAX_BADGES];
    const Loadout* l;
    if (i < 0 || i >= PORT_LOADOUT_COUNT || !fileLoad() || pouch == NULL) {
        return PORT_LOADOUT_NO_GAME;
    }
    l = &sFile.loadouts[i];
    if (l->count == 0) {
        return PORT_LOADOUT_EMPTY;
    }
    *found = takeCopies(l->badges, l->count, NULL, worn, cost);
    if (*cost > pouch->maximumBP) {
        return PORT_LOADOUT_TOO_MANY_BP;
    }
    memcpy(pouch->equippedBadges, worn, sizeof(worn));
    pouchReviseMarioParam();
    pouchRevisePartyParam();
    printf("[gameplus] loadout %d worn from the Badges page: %d of %d badges, %d BP\n", i + 1, *found, l->count,
           *cost);
    fflush(stdout);
    return PORT_LOADOUT_WORN;
}

int portLoadoutWear(int i, char* msg, int msgSize) {
    PouchData* pouch = pouchGetPtr();
    s16 worn[MAX_BADGES];
    const Loadout* l;
    int k, j, cost = 0, found = 0;
    if (i < 0 || i >= PORT_LOADOUT_COUNT || !fileLoad()) {
        snprintf(msg, msgSize, "No game is being played.");
        return 0;
    }
    if (seqGetSeq() == SEQ_GAME && marioStGetSystemLevel() != 0 && sFile.loadouts[i].count > 0) {
        /* the Start menu is open (or a scene runs): worn once the game is free again (portLoadoutFrame) */
        sWearPending = i;
        snprintf(msg, msgSize, "Worn once the menu is closed.");
        return 1;
    }
    if (seqGetSeq() != SEQ_GAME || marioStGetSystemLevel() != 0) {
        snprintf(msg, msgSize, "In the field only, with the game's menus closed.");
        return 0;
    }
    l = &sFile.loadouts[i];
    if (l->count == 0) {
        snprintf(msg, msgSize, "This loadout is empty: store the badges worn now first.");
        return 0;
    }
    (void)k;
    (void)j;
    found = takeCopies(l->badges, l->count, NULL, worn, &cost);
    if (cost > pouch->maximumBP) {
        snprintf(msg, msgSize, "Needs %d BP; Mario has %d. Nothing changed.", cost, pouch->maximumBP);
        return 0;
    }
    memcpy(pouch->equippedBadges, worn, sizeof(worn));
    pouchReviseMarioParam();
    pouchRevisePartyParam();
    if (found < l->count) {
        snprintf(msg, msgSize, "Wearing %d of %d (%d not in the bag), %d BP.", found, l->count, l->count - found, cost);
    } else {
        snprintf(msg, msgSize, "Wearing %s: %d badges, %d BP.", l->name, found, cost);
    }
    printf("[gameplus] loadout %d worn: %d badges, %d BP\n", i + 1, found, cost);
    fflush(stdout);
    return 1;
}

/* --- Co-op players' own badges ("coop_own_badges") --- */

int portCoopBadgesOn(void) {
    /* (on one screen only: online the host's world would need each guest's choice in its state, and a
       replay's recording hasn't the device's loadouts) */
    return portGameplus("coop_own_badges") && portLabOn("coop_badges") && !portReplayActive() && !portStateSyncOn();
}

int portCoopBadgeSetOf(int player) {
    if (player < 2 || player > 4 || !fileLoad()) {
        return -1;
    }
    return sFile.coopSet[player - 2] - 1;
}

void portCoopBadgeSetStep(int player, int dir) {
    int* s;
    int k;
    if (player < 2 || player > 4 || !fileLoad()) {
        return;
    }
    /* Mario's (0), then each loadout that has badges */
    s = &sFile.coopSet[player - 2];
    for (k = 0; k <= PORT_LOADOUT_COUNT; k++) {
        *s = ((*s + dir) % (PORT_LOADOUT_COUNT + 1) + PORT_LOADOUT_COUNT + 1) % (PORT_LOADOUT_COUNT + 1);
        if (*s == 0 || sFile.loadouts[*s - 1].count > 0) {
            break;
        }
    }
    fileWrite();
}

/* the set's badges as they'd be worn: copies Mario isn't wearing, and their BP; how many were found */
static int coopCopies(int set, s16* worn, int* cost) {
    PouchData* pouch = pouchGetPtr();
    if (set < 0 || set >= PORT_LOADOUT_COUNT || pouch == NULL) {
        *cost = 0;
        return 0;
    }
    return takeCopies(sFile.loadouts[set].badges, sFile.loadouts[set].count, pouch->equippedBadges, worn, cost);
}

int portCoopBadgeSetState(int player, int* cost, int* freeBp) {
    PouchData* pouch = pouchGetPtr();
    s16 worn[MAX_BADGES];
    const int set = portCoopBadgeSetOf(player);
    const int ownBp = portCoopPartnersBp(player); /* (co-op's own partners: the player's own BP, port/coop_partners.h) */
    *cost = 0;
    *freeBp = ownBp >= 0 ? ownBp : pouch != NULL ? pouch->availableBP : 0;
    if (set < 0) {
        return PORT_COOP_BADGES_MARIOS;
    }
    coopCopies(set, worn, cost);
    return *cost <= *freeBp ? PORT_COOP_BADGES_OWN : PORT_COOP_BADGES_TOO_MANY_BP;
}

int portCoopPartnerBadges(int member, s16* out, int max) {
    s16 worn[MAX_BADGES];
    int player, set, cost, k, n = 0;
    PouchData* pouch = pouchGetPtr();
    if (!portCoopBadgesOn() || member < 1 || member > 7 || pouch == NULL) {
        return -1;
    }
    player = portCoopPartnerPlayer(member);
    set = portCoopBadgeSetOf(player);
    if (set < 0) {
        return -1;
    }
    coopCopies(set, worn, &cost);
    if (cost > (portCoopPartnersBp(player) >= 0 ? portCoopPartnersBp(player) : pouch->availableBP)) {
        return -1; /* (more than Mario leaves free, or than the player's own BP: Mario's, as the card says) */
    }
    for (k = 0; k < MAX_BADGES && n < max; k++) {
        if (worn[k] != 0) {
            out[n++] = worn[k];
        }
    }
    printf("[gameplus] partner %d wears player %d's badges: loadout %d, %d badges, %d BP\n", member, player,
           set + 1, n, cost);
    fflush(stdout);
    return n;
}

/* --- Storage at every Save Block --- */

int portEvtStorageOn(struct EventEntry* event, int isFirstCall) {
    (void)isFirstCall;
    event->lwData[0] = portGameplus("storage_anywhere");
    portRuleTrace("storage_anywhere", portGameplus("storage_anywhere"), "a Save Block: %s",
                  portGameplus("storage_anywhere") ? "storage offered" : "no storage");
    return EVT_RETURN_DONE;
}

int portEvtStorageCounts(struct EventEntry* event, int isFirstCall) {
    (void)isFirstCall;
    event->lwData[0] = pouchGetHaveItemCnt();
    event->lwData[1] = pouchGetEmptyKeepItemCnt();
    event->lwData[2] = pouchGetKeepItemCnt();
    event->lwData[3] = pouchGetEmptyHaveItemCnt();
    return EVT_RETURN_DONE;
}

int portEvtStorageText(struct EventEntry* event, int isFirstCall) {
    /* the English (the key in port/assets/lang/<code>/save-block-storage.txt) and the tag after it */
    static const char* const kText[][2] = {
        {"What would you like to do?", "\n<o>"}, {"You have no items to store.", "<k>"},
        {"The storage is full.", "<k>"},       {"Nothing is stored.", "<k>"},
        {"Your bag is full.", "<k>"},
        {"Sell from your bag\nor from storage?", "\n<o>"}, /* (5: PORT_STORAGE_TEXT_SELL_ASK) */
    };
    static char sLine[sizeof(kText) / sizeof(kText[0])][256];
    static char sSelect[512];
    const EvtWord* args = event->args;
    const int which = (int)evtGetValue(event, args[0]);
    size_t n;
    (void)isFirstCall;
#define APPEND_SEL(buf, n, fmt, ...)                                                                                   \
    do {                                                                                                               \
        if ((n) < sizeof(buf)) {                                                                                       \
            int w_ = snprintf((buf) + (n), sizeof(buf) - (n), fmt, __VA_ARGS__);                                       \
            if (w_ > 0) {                                                                                              \
                (n) = (size_t)w_ >= sizeof(buf) - (n) ? sizeof(buf) - 1 : (n) + (size_t)w_;                            \
            }                                                                                                          \
        }                                                                                                              \
    } while (0)
    if (which == PORT_STORAGE_TEXT_SELECT) {
        n = 0;
        APPEND_SEL(sSelect, n, "<select 0 3 260 999>\n%s", portTrGame("Save"));
        APPEND_SEL(sSelect, n, "\n%s", portTrGame("Store items"));
        APPEND_SEL(sSelect, n, "\n%s", portTrGame("Take out items"));
        APPEND_SEL(sSelect, n, "\n%s", portTrGame("Leave"));
        evtSetValue(event, args[1], (EvtWord)portTextOwn(sSelect));
    } else if (which == PORT_STORAGE_TEXT_SELECT_SHOP) { /* the Howz of Badges' box (gor_01.c) */
        n = 0;
        APPEND_SEL(sSelect, n, "<select 0 3 260 999>\n%s", portTrGame("Shop"));
        APPEND_SEL(sSelect, n, "\n%s", portTrGame("Store items"));
        APPEND_SEL(sSelect, n, "\n%s", portTrGame("Take out items"));
        APPEND_SEL(sSelect, n, "\n%s", portTrGame("Leave"));
        evtSetValue(event, args[1], (EvtWord)portTextOwn(sSelect));
    } else if (which == PORT_STORAGE_TEXT_SELL_FROM) { /* a shop's selling (evt_shop.c) */
        n = 0;
        APPEND_SEL(sSelect, n, "<select 0 2 260 999>\n%s", portTrGame("From the bag"));
        APPEND_SEL(sSelect, n, "\n%s", portTrGame("From storage"));
        APPEND_SEL(sSelect, n, "\n%s", portTrGame("Leave"));
        evtSetValue(event, args[1], (EvtWord)portTextOwn(sSelect));
#undef APPEND_SEL
    } else if (which >= 0 && which < (int)(sizeof(kText) / sizeof(kText[0]))) {
        /* (the selling question after the shopkeeper's "What can I do for you?": a page of its own, as the game's
           lines after a choice; its line ended before the stop, or the shopkeeper's next line went on behind it) */
        snprintf(sLine[which], sizeof(sLine[which]), "%s%s%s", which == PORT_STORAGE_TEXT_SELL_ASK ? "<p>\n" : "",
                 portTrGame(kText[which][0]), kText[which][1]);
        evtSetValue(event, args[1], (EvtWord)portTextOwn(sLine[which]));
    }
    return EVT_RETURN_DONE;
}

/* --- Walk-speed boost --- */

int (*gPortWalkBoostHeld)(int port);

/* the boost's control held by player PORT: the settings' binding (gPortWalkBoostHeld, Aurora builds); a build
   without it (headless) takes only the tests' $TTYD_WALK_BOOST_HELD (players held all the time, as "1" or "12") */
static int walkBoostHeld(int port) {
    static const char* sTest;
    static int sRead;
    if (gPortWalkBoostHeld != NULL) {
        return gPortWalkBoostHeld(port);
    }
    if (!sRead) {
        sRead = 1;
        sTest = getenv("TTYD_WALK_BOOST_HELD");
    }
    return sTest != NULL && port >= 0 && port < 4 && strchr(sTest, '1' + port) != NULL;
}

/* each player's own boost: before, anyone's control sped Mario and nobody's sped their own partner */
float portWalkBoostFor(int port) {
    static int sPairTold; /* the hold refused while this countdown runs: logged */
    if (portPairTimerCounting()) {
        /* a timer switch pair counting: its other switch is the partner's to hit, not a sprinting Mario's */
        if (!sPairTold && portGameplus("walk_boost") && walkBoostHeld(port)) {
            sPairTold = 1;
            printf("[gameplus] walk boost: off while a timer switch pair counts (player %d)\n", port + 1);
            fflush(stdout);
        }
        return 1.0f;
    }
    sPairTold = 0;
    if (!portGameplus("walk_boost") || !walkBoostHeld(port)) {
        if (portRuleTracing() && walkBoostHeld(port)) {
            portRuleTrace("walk_boost", 0, "the boost held: 100%% speed (player %d)", port + 1);
        }
        return 1.0f;
    }
    portRuleTrace("walk_boost", 1, "the boost held: %d%% speed (player %d)", portGameplus("walk_boost_speed"), port + 1);
    {
        static int sTold[4]; /* once a player: the boost first used */
        if (port >= 0 && port < 4 && !sTold[port]) {
            sTold[port] = 1;
            printf("[gameplus] walk boost: %d%% speed (player %d)\n", portGameplus("walk_boost_speed"), port + 1);
            portDiscoverUsed("sprint"); /* (it leaves Things to try) */
        }
    }
    return portGameplus("walk_boost_speed") / 100.0f;
}

float portWalkBoost(void) {
    return portWalkBoostFor(0);
}

/* --- Coin and EXP multipliers --- */

/* x1, x1.5, x2, x2.5, x3 */
static int multiplied(int v, const char* key) {
    const int half = portGameplus(key) + 2; /* in halves */
    return half == 2 || v <= 0 ? v : (v * half + 1) / 2;
}

int portBattleCoins(int coins) {
    const int r = multiplied(coins, "coin_multiplier");
    portRuleTrace("coin_multiplier", portGameplus("coin_multiplier") != 0, "a battle's coins %d -> %d", coins, r);
    if (r != coins) {
        printf("[gameplus] coins: %d -> %d\n", coins, r);
        fflush(stdout);
    }
    return r;
}

int portBattleExp(int exp) {
    int r = multiplied(exp, "exp_multiplier");
    /* an Archipelago seed's Experience Multiplier (the apworld's experience_multiplier, a percent: 0 to 1000) */
    const int percent = portApNativeOption(PORT_AP_OPT_EXP_PERCENT);
    if (percent != 100 && percent >= 0) {
        r = r * percent / 100;
    }
    if (portRunRulesNoStarPoints() && r > 0) {
        r = 0; /* the run rule No level-ups (port/run_rules.h): Star Points don't count */
        printf("[runrules] no level-ups: a battle's %d Star Points not given\n", exp);
    }
    portRuleTrace("exp_multiplier", portGameplus("exp_multiplier") != 0, "a battle's Star Points %d -> %d", exp, r);
    if (r != exp) {
        printf("[gameplus] star points: %d -> %d\n", exp, r);
        fflush(stdout);
    }
    return r;
}

/* --- Star Pieces and Shine Sprites by map, from their flags (evt_story.h) --- */

static const struct {
    char map[8];
    int flag;
    int sprite; /* 0 a Star Piece, 1 a Shine Sprite */
} kCollectibles[] = {
    {"aji_03", GSWF_AJI03_STAR_PIECE_PRIZE, 0}, {"aji_08", GSWF_AJI08_STAR_PIECE, 0}, {"bom_00", GSWF_BOM00_STAR_PIECE_PANEL, 0},
    {"bom_01", GSWF_BOM01_STAR_PIECE, 0}, {"bom_02", GSWF_BOM02_SHINE_SPRITE, 1}, {"bom_02", GSWF_BOM02_STAR_PIECE, 0},
    {"bom_02", GSWF_BOM02_STAR_PIECE_PANEL, 0}, {"bom_03", GSWF_BOM03_SHINE_SPRITE, 1}, {"bom_03", GSWF_BOM03_STAR_PIECE, 0},
    {"bom_04", GSWF_BOM04_STAR_PIECE, 0}, {"dou_02", GSWF_DOU02_SHINE_SPRITE, 1}, {"dou_02", GSWF_DOU02_STAR_PIECE, 0},
    {"dou_03", GSWF_DOU03_STAR_PIECE_PANEL, 0}, {"dou_04", GSWF_DOU04_SHINE_SPRITE, 1}, {"dou_04", GSWF_DOU04_STAR_PIECE, 0},
    {"dou_05", GSWF_DOU05_SHINE_SPRITE, 1}, {"dou_06", GSWF_DOU06_STAR_PIECE_PANEL, 0}, {"dou_09", GSWF_DOU09_SHINE_SPRITE, 1},
    {"dou_10", GSWF_DOU10_SHINE_SPRITE, 1}, {"eki_02", GSWF_EKI02_STAR_PIECE, 0}, {"eki_03", GSWF_EKI03_SHINE_SPRITE, 1},
    {"eki_06", GSWF_EKI06_SHINE_SPRITE, 1}, {"gon_03", GSWF_GON03_STAR_PIECE_PANEL, 0}, {"gon_04", GSWF_GON04_SHINE_SPRITE, 1},
    {"gon_04", GSWF_GON04_STAR_PIECE_1, 0}, {"gon_04", GSWF_GON04_STAR_PIECE_2, 0}, {"gon_05", GSWF_GON05_SHINE_SPRITE, 1},
    {"gon_05", GSWF_GON05_STAR_PIECE, 0}, {"gon_09", GSWF_GON09_STAR_PIECE, 0}, {"gon_12", GSWF_GON12_SHINE_SPRITE, 1},
    {"gor_00", GSWF_GOR00_STAR_PIECE, 0}, {"gor_00", GSWF_GOR00_STAR_PIECE_PANEL, 0}, {"gor_01", GSWF_GOR01_STAR_PIECE_1, 0},
    {"gor_01", GSWF_GOR01_STAR_PIECE_2, 0}, {"gor_01", GSWF_GOR01_STAR_PIECE_3, 0}, {"gor_01", GSWF_GOR01_STAR_PIECE_PANEL_1, 0},
    {"gor_01", GSWF_GOR01_STAR_PIECE_PANEL_2, 0}, {"gor_02", GSWF_GOR02_SHINE_SPRITE_1, 1}, {"gor_02", GSWF_GOR02_SHINE_SPRITE_2, 1},
    {"gor_02", GSWF_GOR02_SHINE_SPRITE_3, 1}, {"gor_02", GSWF_GOR02_STAR_PIECE_1, 0}, {"gor_02", GSWF_GOR02_STAR_PIECE_2, 0},
    {"gor_02", GSWF_GOR02_STAR_PIECE_3, 0}, {"gor_02", GSWF_GOR02_STAR_PIECE_PANEL_1, 0}, {"gor_02", GSWF_GOR02_STAR_PIECE_PANEL_2, 0},
    {"gor_03", GSWF_GOR03_SHINE_SPRITE_1, 1}, {"gor_03", GSWF_GOR03_SHINE_SPRITE_2, 1}, {"gor_03", GSWF_GOR03_STAR_PIECE_1, 0},
    {"gor_03", GSWF_GOR03_STAR_PIECE_2, 0}, {"gor_03", GSWF_GOR03_STAR_PIECE_3, 0}, {"gor_03", GSWF_GOR03_STAR_PIECE_PANEL, 0},
    {"gor_04", GSWF_GOR04_STAR_PIECE, 0}, {"gor_04", GSWF_GOR04_STAR_PIECE_PANEL, 0}, {"gra_02", GSWF_GRA02_STAR_PIECE_1, 0},
    {"gra_02", GSWF_GRA02_STAR_PIECE_2, 0}, {"gra_05", GSWF_GRA05_SHINE_SPRITE, 1}, {"gra_06", GSWF_GRA06_STAR_PIECE, 0},
    {"hei_00", GSWF_HEI00_STAR_PIECE_TREE, 0}, {"hei_01", GSWF_HEI01_STAR_PIECE, 0}, {"hei_02", GSWF_HEI02_STAR_PIECE_BUSH, 0},
    {"jin_03", GSWF_JIN03_STAR_PIECE_PANEL, 0}, {"jin_05", GSWF_JIN05_SHINE_SPRITE, 1}, {"jin_05", GSWF_JIN05_STAR_PIECE, 0},
    {"jin_07", GSWF_JIN07_STAR_PIECE, 0}, {"jin_08", GSWF_JIN08_STAR_PIECE_PANEL, 0}, {"jin_09", GSWF_JIN09_SHINE_SPRITE, 1},
    {"jin_11", GSWF_JIN11_SHINE_SPRITE, 1}, {"moo_02", GSWF_MOO02_STAR_PIECE, 0}, {"mri_02", GSWF_MRI02_STAR_PIECE_PANEL, 0},
    {"mri_03", GSWF_MRI03_STAR_PIECE_PANEL, 0}, {"mri_05", GSWF_MRI05_SHINE_SPRITE, 1}, {"mri_06", GSWF_MRI06_STAR_PIECE_PLANTER, 0},
    {"mri_09", GSWF_MRI09_SHINE_SPRITE, 1}, {"mri_12", GSWF_MRI12_STAR_PIECE, 0}, {"mri_15", GSWF_MRI15_STAR_PIECE_PLANTER, 0},
    {"mri_16", GSWF_MRI16_SHINE_SPRITE, 1}, {"mri_17", GSWF_MRI17_STAR_PIECE, 0}, {"mri_19", GSWF_MRI19_SHINE_SPRITE, 1},
    {"muj_00", GSWF_MUJ00_STAR_PIECE_PANEL, 0}, {"muj_01", GSWF_MUJ01_STAR_PIECE_1, 0}, {"muj_01", GSWF_MUJ01_STAR_PIECE_2, 0},
    {"muj_02", GSWF_MUJ02_STAR_PIECE_BUSH, 0}, {"muj_03", GSWF_MUJ03_SHINE_SPRITE, 1}, {"muj_03", GSWF_MUJ03_STAR_PIECE, 0},
    {"muj_04", GSWF_MUJ04_SHINE_SPRITE, 1}, {"muj_05", GSWF_MUJ05_STAR_PIECE, 0}, {"nok_00", GSWF_NOK00_STAR_PIECE_PANEL, 0},
    {"nok_01", GSWF_NOK01_STAR_PIECE_PANEL, 0}, {"pik_00", GSWF_PIK00_STAR_PIECE_1, 0}, {"pik_00", GSWF_PIK00_STAR_PIECE_2, 0},
    {"pik_00", GSWF_PIK00_STAR_PIECE_PANEL, 0}, {"pik_01", GSWF_PIK01_SHINE_SPRITE, 1}, {"pik_03", GSWF_PIK03_SHINE_SPRITE, 1},
    {"pik_04", GSWF_PIK04_STAR_PIECE, 0}, {"rsh_00", GSWF_RSH00_STAR_PIECE_PANEL, 0}, {"rsh_02", GSWF_RSH02_SHINE_SPRITE, 1},
    {"rsh_02", GSWF_RSH02_STAR_PIECE_PANEL, 0}, {"rsh_03", GSWF_RSH03_STAR_PIECE_GALLEY_POT, 0},
    {"rsh_03", GSWF_RSH03_STAR_PIECE_WAITRESS, 0}, {"rsh_04", GSWF_RSH04_SHINE_SPRITE_AUTOGRAPH, 1},
    {"rsh_04", GSWF_RSH04_STAR_PIECE_SHELF, 0}, {"tik_00", GSWF_TIK00_SHINE_SPRITE, 1}, {"tik_00", GSWF_TIK00_STAR_PIECE_1, 0},
    {"tik_00", GSWF_TIK00_STAR_PIECE_2, 0}, {"tik_00", GSWF_TIK00_STAR_PIECE_3, 0}, {"tik_00", GSWF_TIK00_STAR_PIECE_PANEL, 0},
    {"tik_01", GSWF_TIK01_STAR_PIECE_PANEL, 0}, {"tik_02", GSWF_TIK02_SHINE_SPRITE, 1}, {"tik_03", GSWF_TIK03_STAR_PIECE_PANEL, 0},
    {"tik_04", GSWF_TIK04_STAR_PIECE, 0}, {"tik_05", GSWF_TIK05_SHINE_SPRITE, 1}, {"tik_05", GSWF_TIK05_STAR_PIECE_PANEL, 0},
    {"tik_06", GSWF_TIK06_STAR_PIECE, 0}, {"tik_07", GSWF_TIK07_SHINE_SPRITE, 1}, {"tik_07", GSWF_TIK07_STAR_PIECE_1, 0},
    {"tik_07", GSWF_TIK07_STAR_PIECE_2, 0}, {"tik_13", GSWF_TIK13_STAR_PIECE, 0}, {"tik_16", GSWF_TIK16_SHINE_SPRITE, 1},
    {"tik_19", GSWF_TIK19_STAR_PIECE_PANEL, 0}, {"tik_20", GSWF_TIK20_SHINE_SPRITE_1, 1}, {"tik_20", GSWF_TIK20_SHINE_SPRITE_2, 1},
    {"tik_20", GSWF_TIK20_SHINE_SPRITE_3, 1}, {"tou_01", GSWF_TOU01_SHINE_SPRITE, 1}, {"tou_01", GSWF_TOU01_STAR_PIECE_1, 0},
    {"tou_01", GSWF_TOU01_STAR_PIECE_2, 0}, {"tou_01", GSWF_TOU01_STAR_PIECE_3, 0}, {"tou_01", GSWF_TOU01_STAR_PIECE_4, 0},
    {"tou_01", GSWF_TOU01_STAR_PIECE_PANEL, 0}, {"tou_02", GSWF_TOU02_STAR_PIECE_PANEL, 0}, {"tou_05", GSWF_TOU05_STAR_PIECE, 0},
    {"tou_05", GSWF_TOU05_STAR_PIECE_DRAWER, 0}, {"tou_06", GSWF_TOU06_SHINE_SPRITE, 1}, {"tou_06", GSWF_TOU06_STAR_PIECE_PANEL, 0},
    {"tou_12", GSWF_TOU12_STAR_PIECE, 0}, {"usu_00", GSWF_USU00_STAR_PIECE, 0}, {"usu_00", GSWF_USU00_STAR_PIECE_BUSH, 0},
    {"usu_01", GSWF_USU01_STAR_PIECE, 0}, {"win_02", GSWF_WIN02_SHINE_SPRITE, 1}, {"win_02", GSWF_WIN02_STAR_PIECE, 0},
    {"win_03", GSWF_WIN03_STAR_PIECE, 0}, {"win_03", GSWF_WIN03_STAR_PIECE_TREE, 0}, {"win_05", GSWF_WIN05_STAR_PIECE_PANEL, 0},
};

int portCollectiblesForMap(const char* map, int* pieces, int* piecesTotal, int* sprites, int* spritesTotal) {
    size_t i;
    *pieces = *piecesTotal = *sprites = *spritesTotal = 0;
    if (map == NULL || pouchGetPtr() == NULL) {
        return 0;
    }
    for (i = 0; i < sizeof(kCollectibles) / sizeof(kCollectibles[0]); i++) {
        /* the map's name without a variant's suffix (rsh_03_a) */
        if (strncmp(map, kCollectibles[i].map, 6) != 0) {
            continue;
        }
        if (kCollectibles[i].sprite) {
            (*spritesTotal)++;
            *sprites += swGet(kCollectibles[i].flag) != 0;
        } else {
            (*piecesTotal)++;
            *pieces += swGet(kCollectibles[i].flag) != 0;
        }
    }
    return *piecesTotal + *spritesTotal > 0;
}

int portCollected(int scope, int kind, int* found, int* total) {
    *found = *total = 0;
    if (gp == NULL || pouchGetPtr() == NULL) {
        return 0;
    }
    if (kind == PORT_COLLECT_PIECES || kind == PORT_COLLECT_SPRITES) {
        /* (the room's name without a variant's suffix, the area's its first three letters) */
        const size_t letters = scope == PORT_COLLECT_ROOM ? 6 : scope == PORT_COLLECT_AREA ? 3 : 0;
        size_t i;
        for (i = 0; i < sizeof(kCollectibles) / sizeof(kCollectibles[0]); i++) {
            if (kCollectibles[i].sprite == (kind == PORT_COLLECT_SPRITES) &&
                strncmp(gp->currentMapName, kCollectibles[i].map, letters) == 0) {
                (*total)++;
                *found += swGet(kCollectibles[i].flag) != 0;
            }
        }
    } else if (scope == PORT_COLLECT_GAME) {
        int n[6], k; /* (the Journal's own counts) */
        portJournalCounts(&n[0], &n[1], &n[2], &n[3], &n[4], &n[5]);
        if (kind == PORT_COLLECT_RECIPES && !swGet(GSWF_RECIPE_LOG_UNLOCKED)) {
            return 0;
        }
        k = kind == PORT_COLLECT_TATTLES ? 0 : kind == PORT_COLLECT_BADGES ? 2 : 4;
        *found = n[k];
        *total = n[k + 1];
    }
    return *total > 0;
}

int portCollectInField(void) {
    return seqGetSeq() == SEQ_GAME && pouchGetPtr() != NULL;
}

int portCollectIcon(int kind) {
    static const short kItem[PORT_COLLECT_KINDS] = {ITEM_STAR_PIECE, ITEM_SHINE_SPRITE, BADGE_MIN, -1, ITEM_COOKBOOK};
    return kind >= 0 && kind < PORT_COLLECT_KINDS && kItem[kind] >= 0 ? (int)itemDataTable[kItem[kind]].icon_id : -1;
}

int portCollectBanner(int kind) {
    static const int kBanner[PORT_COLLECT_KINDS] = {PORT_UI_HUD_FP, PORT_UI_HUD_GREEN, PORT_UI_HUD_BLUE, PORT_UI_HUD_HP,
                                                    PORT_UI_HUD_GREEN};
    return kind >= 0 && kind < PORT_COLLECT_KINDS ? kBanner[kind] : PORT_UI_HUD_FP;
}

/* The corner tracker: rows of the status bar's own look, out only while the bar is */
#ifdef TTYD_BACKEND_AURORA
int portSettingsIsOpen(void); /* settings_ui.cpp */
int portIconFontSize(int iconId, int* width, int* height); /* icondrv.c */
static struct {
    int corner, scope;
} sTracker;

/* an icon, its foot's middle at (x, y), as the game stands one */
static void trackerIconFoot(f32 x, f32 y, f32 zx, f32 z, int icon, GXColor tint) {
    Mtx m, s;
    if (icon < 0) {
        return;
    }
    MTXScale(s, zx, z, z);
    MTXTrans(m, x, y, 0.0f);
    MTXConcat(m, s, m);
    iconDispGxCol(m, 0x10, (u16)icon, tint);
}

/* a count as a row of the status bar (statuswindow.c's alwaysDt and numDisp: the banner's middle 70 right of the
 * face's, the big digits 20 apart up to 4 left of it, the slash 16 right, the small ones 16 apart up to 62; all from
 * the row's foot), the banner's middle at x */
static void trackerRow(f32 x, f32 foot, f32 z, int kind, int found, int total) {
    const GXColor white = {0xFF, 0xFF, 0xFF, 0xFF};
    const GXColor tint = found >= total ? (GXColor){0xFF, 0xE0, 0x50, 0xFF} : white;
    const int icon = portCollectIcon(kind) >= 0 ? portCollectIcon(kind) : portUiHudPartnerIcon(1);
    const f32 mid = foot + 20.0f * z;
    PortTexInfo banner = {0}, hp = {0};
    int w = 0, h = 0, n;
    f32 at;
    /* (the blue and green banners are longer: every row's as long as the HP's) */
    if (portIconTexture(portUiHudIcon(portCollectBanner(kind)), &banner) && portIconTexture(portUiHudIcon(PORT_UI_HUD_HP), &hp) &&
        banner.width > 0) {
        trackerIconFoot(x, foot, z * (f32)hp.width / (f32)banner.width, z, portUiHudIcon(portCollectBanner(kind)), white);
    }
    if (portIconFontSize(icon, &w, &h)) {
        const f32 k = z * (h > 40 ? 40.0f / (f32)h : 1.0f);
        trackerIconFoot(x - 70.0f * z, mid - 0.5f * k * (f32)h, k, k, icon, white);
    }
    for (n = found, at = -4.0f;; n /= 10, at -= 20.0f) {
        trackerIconFoot(x + at * z, foot + 4.0f * z, z, z, portUiHudIcon(PORT_UI_HUD_DIGIT + n % 10), tint);
        if (n < 10) {
            break;
        }
    }
    trackerIconFoot(x + 16.0f * z, foot + 6.0f * z, z, z, portUiHudIcon(PORT_UI_HUD_SLASH), white);
    for (n = total, at = 62.0f;; n /= 10, at -= 16.0f) {
        trackerIconFoot(x + at * z, foot + 5.0f * z, z, z, portUiHudIcon(PORT_UI_HUD_DIGIT_SMALL + n % 10), tint);
        if (n < 10) {
            break;
        }
    }
}

/* the rows in their corner under the status bar's (over the picture's foot in a low corner), sliding with the bar */
static void trackerDisp(CameraId camera, void* param) {
    static const int kKinds[4] = {PORT_COLLECT_PIECES, PORT_COLLECT_SPRITES, PORT_COLLECT_BADGES, PORT_COLLECT_TATTLES};
    const f32 z = gPortHudStatusScale, line = 40.0f * z, away = portHudStatusBarAway();
    const int left = sTracker.corner == 1 || sTracker.corner == 3, top = sTracker.corner <= 2;
    int found[4], total[4], kinds[4], n = 0, i;
    f32 x, y;
    (void)camera;
    (void)param;
    if (away < 0.0f) {
        return;
    }
    for (i = 0; i < 4; i++) {
        if (portCollected(sTracker.scope, kKinds[i], &found[n], &total[n]) && total[n] > 0) {
            kinds[n++] = kKinds[i];
        }
    }
    /* (the face's end 90 left of the banner's middle, the banner's 78 right of it) */
    x = left ? -portUiSafeHalfWidth() + 14.0f + 90.0f * z : portUiSafeHalfWidth() - 14.0f - 78.0f * z;
    if (top) {
        const f32 rows = 240.0f - portHudStatusRowsBottomOpen() * 480.0f, clear = portUiTopClearCorner(left, 0.0f);
        y = (rows < clear ? rows : clear) - line + away;
    } else {
        f32 right = 0.0f, hints = 0.0f, foot = portUiSafeBottom() + 10.0f;
        if (left && portHudMenuHints(&right, &hints) && hints + 6.0f > foot) {
            foot = hints + 6.0f; /* (over the D-pad's menu hints, out with the bar) */
        }
        y = foot + line * (f32)(n - 1) - away;
    }
    for (i = 0; i < n; i++) {
        trackerRow(x, y - line * (f32)i, z, kinds[i], found[i], total[i]);
    }
}

void portCollectTrackerFrame(void) {
    sTracker.corner = portGameplus("collectible_tracker");
    if (sTracker.corner == 0 || !portCollectInField() || portSettingsIsOpen()) {
        return;
    }
    sTracker.scope = portGameplus("collectible_tracker_scope");
    dispEntry(CAMERA_2D, 900.0f, 1, trackerDisp, NULL); /* (over the picture as the status bar, under the windows) */
}
#else
void portCollectTrackerFrame(void) {
}
#endif

int portCollectibleAt(int i, const char** map, int* sprite, int* found) {
    if (i < 0 || i >= (int)(sizeof(kCollectibles) / sizeof(kCollectibles[0])) || pouchGetPtr() == NULL) {
        return 0;
    }
    *map = kCollectibles[i].map;
    *sprite = kCollectibles[i].sprite;
    *found = swGet(kCollectibles[i].flag) != 0;
    return 1;
}

/* --- The chapters' pictures and tracks (port/include/port/chapter_goods.h) --- */

/* each group's areas and the story from which its chapter is done: the ones the Gold Medal counts a chapter by
 * (gold_medal_aurora.c kChapters), the last two waiting for the end */
static const struct {
    const char* areas;
    int story;
} kChapterGoods[PORT_CHAPTER_GOODS] = {
    {"gor tik", STORY_STG1_00_PETAL_MEADOWS},
    {"hei nok gon", STORY_STG2_00_BOGGLY_WOODS},
    {"win mri", STORY_STG3_00_WELCOME_TO_GLITZVILLE},
    {"tou", STORY_STG4_00_WELCOME_TO_STAGE_4},
    {"usu gra jin", STORY_STG5_00_LOGBOOK},
    {"muj dou", STORY_STG6_00_START},
    {"rsh eki pik hom", STORY_STG7_00_START},
    {"bom moo aji", STORY_STG8_00_START},
    {"", STORY_STG8_END_AFTER_THE_BATTLE},
    {"", STORY_STG8_END_AFTER_THE_BATTLE},
};

int portChapterGoodsOpen(int group, int sprites, int* found, int* total) {
    int have = 0, all = 0;
    size_t i;
    if (found != NULL) {
        *found = 0;
    }
    if (total != NULL) {
        *total = 0;
    }
    if (group < 0 || group >= PORT_CHAPTER_GOODS || gp == NULL || pouchGetPtr() == NULL) {
        return 0;
    }
    for (i = 0; i < sizeof(kCollectibles) / sizeof(kCollectibles[0]); i++) {
        char area[4];
        if (kCollectibles[i].sprite != (sprites != 0)) {
            continue;
        }
        memcpy(area, kCollectibles[i].map, 3);
        area[3] = '\0';
        if (strstr(kChapterGoods[group].areas, area) != NULL) {
            all++;
            have += swGet(kCollectibles[i].flag) != 0;
        }
    }
    if (found != NULL) {
        *found = have;
    }
    if (total != NULL) {
        *total = all;
    }
    return have >= all && (portStoryReached(kChapterGoods[group].story) ||
                           portStoryReached(STORY_STG8_END_AFTER_THE_BATTLE));
}

int portStarPiecesFound(int* total) {
    int i, n = 0, all = 0;
    for (i = 0; i < portGswfNamesCount; i++) {
        const PortNamedValue* v = &portGswfNames[i];
        if (strstr(v->name, "STAR_PIECE") == NULL || strncmp(v->name, "GSWF_", 5) != 0) {
            continue;
        }
        all++;
        n += gp != NULL && swGet(v->value) ? 1 : 0;
    }
    /* (the world has 100 Star Pieces; the flags count a panel more) */
    if (all > 100) {
        all = 100;
    }
    if (total != NULL) {
        *total = all;
    }
    return n < all ? n : all;
}

/* the file being played, seen by this rule for the first time: what it had, kept for good */
static void hadNote(void) {
    size_t i;
    int g;
    sFile.hadKnown = 1;
    sFile.hadPieces = portStarPiecesFound(NULL);
    sFile.hadSprites = 0;
    if (portQol("jukebox_unlock") == 1) { /* (a share for each Shine Sprite opened tracks only with that choice) */
        for (i = 0; i < sizeof(kCollectibles) / sizeof(kCollectibles[0]); i++) {
            sFile.hadSprites += kCollectibles[i].sprite && swGet(kCollectibles[i].flag) != 0;
        }
    }
    sFile.hadChapters = 0;
    for (g = 0; g < PORT_CHAPTER_GOODS; g++) {
        sFile.hadChapters |= portChapterGoodsOpen(g, 0, NULL, NULL) ? 1u << g : 0u;
    }
    printf("[gameplus] file %d had %d Star Pieces and %d Shine Sprites as its chapters begin to open pictures and "
           "tracks\n", sFile.slot + 1, sFile.hadPieces, sFile.hadSprites);
    fflush(stdout);
    fileWrite();
}

int portFileHadPieces(void) {
    return fileLoad() ? sFile.hadPieces : 0;
}

int portFileHadSprites(void) {
    return fileLoad() ? sFile.hadSprites : 0;
}

int portFileHadChapter(int group) {
    return group >= 0 && group < PORT_CHAPTER_GOODS && fileLoad() && ((sFile.hadChapters >> group) & 1);
}

int portArtSeen(int piece, int mark) {
    int was;
    if (piece < 0 || piece >= ART_WORDS * 32 || !fileLoad()) {
        return 1;
    }
    was = (sFile.art[piece / 32] >> (piece % 32)) & 1;
    if (mark && !was) {
        sFile.art[piece / 32] |= 1u << (piece % 32);
        fileWrite();
    }
    return was;
}

/* (port/include/port/hint_log.h: a Merluvlee hint's room) */
int portCollectibleMapOf(int flag, const char** map) {
    size_t i;
    for (i = 0; i < sizeof(kCollectibles) / sizeof(kCollectibles[0]); i++) {
        if (kCollectibles[i].flag == flag) {
            *map = kCollectibles[i].map;
            return 1;
        }
    }
    return 0;
}

int portCollectiblesHere(int* pieces, int* piecesTotal, int* sprites, int* spritesTotal) {
    if (seqGetSeq() != SEQ_GAME || pouchGetPtr() == NULL) {
        *pieces = *piecesTotal = *sprites = *spritesTotal = 0;
        return 0;
    }
    return portCollectiblesForMap(gp->currentMapName, pieces, piecesTotal, sprites, spritesTotal);
}

/* --- Faster text outside battle --- */

int portFieldTextScale(void) {
    if (seqGetSeq() != SEQ_BATTLE) {
        portRuleTrace("fast_field_text", portGameplus("fast_field_text"), "field text at x%d",
                      portGameplus("fast_field_text") ? 3 : 1);
    }
    return portGameplus("fast_field_text") && seqGetSeq() != SEQ_BATTLE ? 3 : 1;
}

/* --- Jukebox --- */

static int sMapBgm = -1;   /* what the game last asked for on the field channel */
static int sJukebox = -1;  /* what the jukebox plays, -1 none */
static int sJukeboxCall;   /* the jukebox's own psndBGMOn is running */

void portJukeboxHeard(int id, int ch) {
    if (sJukeboxCall || id <= 0 || id >= portBgmCount()) {
        return;
    }
    if (ch == 0) {
        sMapBgm = id;
        sJukebox = -1;
    }
    if (portGameplus("jukebox") && fileLoad() && !(sFile.heard[id / 32] & (1u << (id % 32)))) {
        sFile.heard[id / 32] |= 1u << (id % 32);
        fileWrite();
    }
}

int portJukeboxKnown(int id) {
    if (id <= 0 || id >= portBgmCount() || !portBgmOnDisc(id)) {
        return 0; /* (a nameless slot of the BGM table, or a name with no stream: listed, it played nothing) */
    }
    if (portJukeboxUnlocked(id)) { /* the Jukebox's rules (qol_pc.c) */
        return 1;
    }
    return fileLoad() && (sFile.heard[id / 32] & (1u << (id % 32))) != 0;
}

void portJukeboxPlay(int id) {
    const int play = id < 0 ? sMapBgm : id;
    if (play <= 0 || play >= portBgmCount() || !playing()) {
        return;
    }
    sJukeboxCall = 1;
    printf("[jukebox] plays %s\n", portBgmName(play));
    psndBGMOn(PSND_FADE_RESTART, (char*)portBgmName(play));
    sJukeboxCall = 0;
    sJukebox = id < 0 ? -1 : id;
}

int portJukeboxCalling(void) {
    return sJukeboxCall;
}

int portJukeboxPlaying(void) {
    return sJukebox;
}
