/* Two players on different floors of the Pit of 100 Trials, whose rooms are all of a few maps (floors 1 to 9 and four more
 * tens of them are jon_00, their one enemy always of one name), without a game: port/src/common/statesync_pc.c, with the
 * room's part (statesync_room_pc.c) and the battles' (statesync_battle_pc.c) themselves linked to it. What is beaten, taken
 * or broken on one floor is not on another, and a fight there takes nobody from here. tests/port/online_files_check.py */
/* the Paper Tower's climb here (the picture's build has it: paper_tower_aurora.c) */
static int sTower; /* its floor, 0 none */
static unsigned sTowerSeed;
#define towerOn() (sTower != 0)
#define towerFloor() sTower
#define towerSeed() sTowerSeed
#define PORT_TOWER_FLOORS 30
#include TREE_SOURCE

#include "driver/itemdrv.h"
#include "driver/mobjdrv.h"
#include "driver/npcdrv.h"

#include <stdio.h>
#include <string.h>

static int sFailed, sChecks, sVerbose;
static const char* sCell = "";
#define CHECK(c, ...)                    \
    do {                                 \
        sChecks++;                       \
        if (!(c)) {                      \
            sFailed++;                   \
            printf("FAIL %s: ", sCell);  \
            printf(__VA_ARGS__);         \
            printf("\n");                \
        }                                \
    } while (0)

/* ---- the game: a room with one enemy, one item and one object in it ---- */

#define ENEMY "enemy"
static GlobalWork sSt;
GlobalWork* gp = &sSt;
static PouchData sPouch;
PouchData* pouchGetPtr(void) {
    return &sPouch;
}
static MarioWork sMario;
MarioWork* marioGetPtr(void) {
    memset(sMario.paperAnimGroupId, -1, sizeof(sMario.paperAnimGroupId)); /* (no model) */
    return &sMario;
}
static int sKeysOff; /* (a new room gives them back) */
s32 marioChkKey(void) {
    return sKeysOff == 0;
}
s32 marioKeyOff(void) {
    return ++sKeysOff;
}
s32 marioKeyOn(void) {
    return sKeysOff > 0 ? --sKeysOff : 0;
}
s32 marioChkCtrl(void) {
    return 1;
}
static SequenceType sSeq = SEQ_GAME;
SequenceType seqGetSeq(void) {
    return sSeq;
}
s32 swByteGet(s32 index) {
    return gp->gsw[index];
}
void swByteSet(s32 index, s32 value) {
    gp->gsw[index] = (u8)value;
}
const char* portTrGame(const char* english) {
    return english;
}
int portSpectateFollowed(void) {
    return 1; /* (who watches looks at the host) */
}
static char sTo[16]; /* the room this game goes to, and how often it went to one */
static int sWent;
void seqSetSeq(SequenceType seq, const char* map, const char* bero) {
    (void)bero;
    sSeq = seq;
    strncpy(sTo, map != NULL ? map : "", sizeof(sTo) - 1);
    sWent++;
}
MapData* mapDataPtr(const char* name) {
    static MapData sMap;
    return name[0] != '\0' ? &sMap : NULL;
}
static FieldBattleData sField;
FieldBattleData* fbatGetPointer(void) {
    return &sField;
}
static NpcEntry sNpc;
static NpcWork sNpcs;
NpcWork* npcGetWorkPtr(void) {
    sNpcs.count = sNpcs.total = 1;
    sNpcs.entries = &sNpc;
    return &sNpcs;
}
NpcEntry* npcNameToPtr_NoAssert(const char* name) {
    return !strcmp(name, sNpc.description) ? &sNpc : NULL;
}
void npcGroupDead(NpcEntry* npc, u16 reason) {
    (void)reason;
    npc->jumpFlags |= NPC_STATUS_DEAD; /* (the bit the Pit's script opens its pipe for) */
}
static ItemEntry sItem;
static ItemWork sItems = {1, &sItem};
ItemWork* portItemGetWork(void) {
    return &sItems;
}
void itemDelete(const char* name) {
    (void)name;
    sItem.flags = 0;
}
static MapObjectEntry sBox;
static MapObjectWork sBoxes;
MapObjectWork* portMobjGetWork(void) {
    sBoxes.count = 1;
    sBoxes.entries = &sBox;
    return &sBoxes;
}
MapObjectEntry* mobjNameToPtrNoAssert(const char* name) {
    return (sBox.flags & MOBJ_FLAG_USED) && !strcmp(name, sBox.name) ? &sBox : NULL;
}
void mobjDelete(const char* name) {
    (void)name;
    sBox.flags = 0;
}

/* ---- the link ---- */

static int sMe;
int ssNetIsHost(void) {
    return sMe == 1;
}
int ssNetMe(void) {
    return sMe;
}
int ssNetLinked(int p) {
    return p != sMe && p >= 1 && p <= 3 && (sMe == 1 || p == 1);
}
int ssNetConnected(void) {
    return 1;
}
const char* ssNetCode(void) {
    return "7K3Q-RXYM";
}
const char* ssNetNote(void) {
    return "";
}
static unsigned long long sNow = 1000;
unsigned long long ssNetMs(void) {
    return sNow;
}
static int sAsksToJoin;
void ssNetSendRelTo(int to, int type, const void* p, size_t n) {
    const uint8_t* m = p;
    (void)to;
    if (type == SS_R_FWD && n >= 2) {
        type = m[1];
        m += 2;
        n -= 2;
    }
    sAsksToJoin += type == SS_R_BATTLE && n > 0 && m[0] == 12; /* (B_LATE: may this game join that battle) */
}
void ssNetSendRel(int type, const void* p, size_t n) {
    ssNetSendRelTo(SS_ALL, type, p, n);
}
void ssLog(const char* f, ...) {
    va_list a;
    if (!sVerbose) {
        return;
    }
    va_start(a, f);
    printf("    ");
    vprintf(f, a);
    printf("\n");
    va_end(a);
}

/* ---- the walk ---- */

/* player p's last word: on that floor of the Pit (0: in the field, gor_01) */
static void stands(int p, int floor) {
    G.pl[p].info.valid = 1;
    G.pl[p].info.seq = SEQ_GAME;
    strcpy(G.pl[p].info.map, floor != 0 ? "jon_00" : "gor_01");
    G.pl[p].info.modeFloor = floor != 0 ? 1000 + floor : 0;
}

static void frames(int n) {
    while (n-- > 0) {
        int p;
        sNow += 16;
        for (p = 1; p <= 3; p++) {
            G.pl[p].lastAt = G.pl[p].info.valid ? sNow : 0;
        }
        portStateSyncGameFrame();
        portStateSyncFrameEnd();
    }
}

/* this game's room made: everything in it stands */
static void made(int floor) {
    memset(&sNpc, 0, sizeof(sNpc));
    strcpy(sNpc.description, ENEMY);
    sNpc.flags = NPC_FLAG_USED | NPC_FLAG_ACTIVE | NPC_FLAG_ENEMY;
    sNpc.poseId = -1;
    memset(&sItem, 0, sizeof(sItem));
    strcpy(sItem.name, "item");
    sItem.itemId = 5;
    sItem.flags = ITEM_FLAG_USED;
    memset(&sBox, 0, sizeof(sBox));
    strcpy(sBox.name, "box");
    sBox.flags = MOBJ_FLAG_USED;
    sBox.poseId = -1;
    strcpy(gp->currentMapName, floor != 0 ? "jon_00" : "gor_01");
    gp->gsw[GSW_JON_FLOOR] = (u8)(floor != 0 ? floor - 1 : 0);
}

static void game(int me, int pick, int floor) {
    sSeq = SEQ_GAME;
    ssRoomStop();
    memset(&sSt, 0, sizeof(sSt));
    memset(&sPouch, 0, sizeof(sPouch));
    sKeysOff = 0;
    sPouch.level = 3;
    sPouch.baseMaxHP = sPouch.maximumHP = sPouch.currentHP = 15;
    sMe = me;
    memset(&G, 0, sizeof(G));
    memset(&C, 0, sizeof(C));
    memset(&W, 0, sizeof(W));
    G.on = G.checked = 1;
    G.logEvery = 1000000;
    G.frame = 5001;
    G.baseline = 1;
    C.pick = pick;
    C.pickVersion = 1;
    deferClear();
    sHostWorld = 0;
    sAsksToJoin = 0;
    made(floor);
    readProgress(&G.shadow);
}

/* the news of what went in another player's room, map jon_00 or gor_01 */
static void news(int from, int origin, int floor) {
    const char* map = floor != 0 ? "jon_00" : "gor_01";
    struct {
        char map[16], name[32];
        int32_t mask;
    } dead;
    struct {
        char map[16], name[32];
        int32_t id;
        float x, y, z;
    } gone;
    const struct {
        int type;
        const void* p;
        size_t n;
    } kNews[] = {{SS_R_NPC_DEAD, &dead, sizeof(dead)}, {SS_R_ITEM_GONE, &gone, sizeof(gone)},
                 {SS_R_MOBJ_GONE, &gone, sizeof(gone)}};
    size_t i;
    memset(&dead, 0, sizeof(dead));
    strcpy(dead.map, map);
    strcpy(dead.name, ENEMY);
    for (i = 0; i < 3; i++) {
        uint8_t m[2 + 64];
        memset(&gone, 0, sizeof(gone));
        strcpy(gone.map, map);
        strcpy(gone.name, i == 1 ? "item" : "box");
        gone.id = i == 1 ? 5 : 0;
        if (origin == from) {
            ssOnRel(from, kNews[i].type, kNews[i].p, kNews[i].n);
        } else { /* (another guest's, passed on by the host) */
            m[0] = (uint8_t)origin;
            m[1] = (uint8_t)kNews[i].type;
            memcpy(m + 2, kNews[i].p, kNews[i].n);
            ssOnRel(from, SS_R_FWD, m, 2 + kNews[i].n);
        }
    }
}

static int alive(void) {
    return !(sNpc.jumpFlags & NPC_STATUS_DEAD);
}

static void check(int apart) {
    CHECK(alive() == apart, "the enemy here is %s", alive() ? "still up" : "gone, its pipe open, no fight");
    CHECK((sItem.flags != 0) == apart, "the item here is %s", sItem.flags ? "still there" : "gone");
    CHECK((sBox.flags != 0) == apart, "the object here is %s", sBox.flags ? "still there" : "gone");
}

/* the host's own room in the Pit, as its game says it: on that floor, loading (its next room, the floor not said yet) */
static void hostIn(const char* map, int floor, int loading) {
    Other* h = &G.pl[1];
    stands(1, floor);
    strcpy(h->info.map, map);
    h->info.seq = loading ? SEQ_MAP_CHANGE : SEQ_GAME;
    h->count = 1;
    strcpy(h->s[(h->head + SAMPLES - 1) % SAMPLES].map, map);
    h->s[(h->head + SAMPLES - 1) % SAMPLES].seq = h->info.seq;
}

/* frames in which this game's room changes are made: loaded for three of them, its room's script run (a rest floor's number
   where no rest floor is set right, gameplus_pc.c portEvtPitFloorMend) */
static void walk(int n) {
    static int sLoading;
    while (n-- > 0) {
        frames(1);
        sLoading = sSeq == SEQ_MAP_CHANGE ? sLoading + 1 : 0;
        if (sLoading == 3) {
            strcpy(gp->currentMapName, sTo);
            sKeysOff = 0;
            if (!strcmp(sTo, "jon_00") && gp->gsw[GSW_JON_FLOOR] % 10 == 9) {
                gp->gsw[GSW_JON_FLOOR] = 0;
            }
            sSeq = SEQ_GAME;
        }
    }
}

/* Who is in the host's world is on the host's floor: the floor in their own file is 1, or where its own run once stopped */
static void along(void) {
    int watch;
    for (watch = 0; watch <= 1; watch++) {
        static char name[96];
        const char* who = watch ? "watching the host" : "the adventure";
        int k;
        snprintf(name, sizeof(name), "%s, who is on floor 5", who);
        sCell = name;
        game(2, watch ? -1 : 1, 0);
        G.watch = watch;
        sHostWorld = C.took = 1;
        gp->gsw[GSW_JON_FLOOR] = 11;
        sWent = sKeysOff = 0;
        hostIn("gor_01", 0, 0);
        walk(5);
        CHECK(sWent == 0, "gone to %s", sTo);
        hostIn("jon_00", 5, 0);
        walk(30);
        CHECK(sWent == 1 && !strcmp(gp->currentMapName, "jon_00") && G.pitFloor == 4, "in %s, floor %d, after %d loads",
              gp->currentMapName, G.pitFloor + 1, sWent);
        for (k = 6; k <= 8; k++) { /* (one map after another of the same name; the last without the word that it loaded) */
            snprintf(name, sizeof(name), "%s, who goes down to floor %d", who, k);
            sWent = 0;
            hostIn("jon_00", k - 1, 1);
            walk(5);
            CHECK(sWent == 0, "gone while the host's room loads");
            G.pl[1].reloads += k < 8;
            hostIn("jon_00", k, 0);
            walk(400);
            CHECK(sWent == 1 && G.pitFloor == k - 1, "on floor %d after %d loads", G.pitFloor + 1, sWent);
        }
        snprintf(name, sizeof(name), "%s, who goes to the tenth floor's room", who);
        sWent = 0;
        hostIn("jon_03", 9, 1); /* (its next room by name, still the floor it leaves) */
        walk(5);
        CHECK(sWent == 0, "gone there with floor %d", gp->gsw[GSW_JON_FLOOR] + 1);
        hostIn("jon_03", 10, 0);
        walk(400);
        CHECK(sWent == 1 && !strcmp(gp->currentMapName, "jon_03") && G.pitFloor == 9, "in %s, floor %d, after %d loads",
              gp->currentMapName, G.pitFloor + 1, sWent);
        /* a 0.7.1 host in a room with a floor's number that isn't its own: never the same, and no load after load */
        snprintf(name, sizeof(name), "%s, whose room says another floor's number", who);
        sWent = 0;
        hostIn("jon_00", 20, 0);
        walk(600);
        CHECK(sWent == 1, "%d loads", sWent);
    }
    /* never a player's own file's word */
    sCell = "own games, the host on floor 5, this game's own run on 12";
    game(2, -1, 12);
    sWent = 0;
    hostIn("jon_00", 5, 0);
    walk(300);
    CHECK(sWent == 0 && gp->gsw[GSW_JON_FLOOR] == 11, "taken to floor %d", gp->gsw[GSW_JON_FLOOR] + 1);
    sCell = "watching, this player's own file still in memory";
    game(2, -1, 0);
    G.watch = 1;
    gp->gsw[GSW_JON_FLOOR] = 11;
    hostIn("jon_00", 5, 0);
    walk(30);
    CHECK(gp->gsw[GSW_JON_FLOOR] == 11, "its floor is %d now", gp->gsw[GSW_JON_FLOOR] + 1);
}

/* two players in the Paper Tower, each a climb of their own: one floor number is one place only on one seed. A 0.7.1 game
   says the floor alone, and is told no more. world: the guest came in as they played together, the host then picked each in
   their own game: the copy of its world is still in memory, the climb is the guest's own */
static void tower(int world) {
    static const struct {
        const char* name;
        unsigned mine, theirs;
        int older, floor, apart;
    } kClimbs[] = {
        {"two climbs of one seed, both on floor 5", 20261226, 20261226, 0, 5, 0},
        {"two climbs of one seed, floors 5 and 6", 20261226, 20261226, 0, 6, 1},
        {"two climbs of two days' seeds, both on floor 5", 20261226, 20261227, 0, 5, 1},
        {"a 0.7.1 friend's climb, both on floor 5", 20261226, 20261226, 1, 5, 0},
    };
    size_t i;
    for (i = 0; i < sizeof(kClimbs) / sizeof(kClimbs[0]); i++) {
        static char name[128];
        int theirs;
        snprintf(name, sizeof(name), "%s%s", kClimbs[i].name, world ? ", the host's world in memory" : "");
        sCell = name;
        game(2, -1, 0);
        sHostWorld = C.took = world;
        G.pl[1].info.valid = 1;
        G.pl[1].caps = kClimbs[i].older ? PLAYER_CAP_RANKS : -1;
        sTower = kClimbs[i].floor;
        sTowerSeed = kClimbs[i].theirs;
        theirs = myModeFloor();
        sTower = 5;
        sTowerSeed = kClimbs[i].mine;
        stands(1, 0);
        G.pl[1].info.modeFloor = theirs;
        CHECK(!kClimbs[i].older || theirs == 2000 + kClimbs[i].floor, "a 0.7.1 game is told floor %d", theirs);
        frames(3);
        news(1, 1, 0);
        frames(3);
        check(kClimbs[i].apart);
        CHECK(peerFloorOk(&G.pl[1].info), "their floor isn't one to follow");
    }
    sTower = 0;
}

/* a room of three, each in their own game, in the tower: what one of them says of their floor as their own game sees the
   room (a guest is linked to the host alone, and hears of the other guest through it), and what another makes of it */
static void towerRoom(void) {
    static const struct {
        const char* name;
        int old;      /* the player on 0.7.1, 0 none */
        int unheard;  /* the player whose first word hasn't come yet, 0 none */
        unsigned seed[4];
        int floor[4];
        int seeded; /* the floors are said with their seed */
    } kRooms[] = {
        {"three on 1.0 in one climb", 0, 0, {0, 7, 7, 7}, {0, 5, 5, 5}, 1},
        {"three on 1.0, player 3 on another seed", 0, 0, {0, 7, 7, 8}, {0, 5, 5, 5}, 1},
        {"player 3 on 0.7.1, one climb", 3, 0, {0, 7, 7, 7}, {0, 5, 5, 5}, 0},
        {"player 3 on 0.7.1, one of the others a floor up", 3, 0, {0, 7, 7, 7}, {0, 5, 6, 5}, 0},
        {"the host on 0.7.1, one climb", 1, 0, {0, 7, 7, 7}, {0, 5, 5, 5}, 0},
        {"player 3 on 1.0, just linked", 0, 3, {0, 7, 7, 7}, {0, 5, 5, 5}, 1},
    };
    static char name[128];
    size_t i;
    for (i = 0; i < sizeof(kRooms) / sizeof(kRooms[0]); i++) {
        int says[4], me, p;
        for (me = 1; me <= 3; me++) {
            game(me, -1, 0);
            for (p = 1; p <= 3; p++) {
                G.pl[p].info.valid = p != me && p != kRooms[i].unheard;
                G.pl[p].rosterIn = 1;
                G.pl[p].caps = p == kRooms[i].unheard ? 0 : p == kRooms[i].old ? PLAYER_CAP_RANKS : -1;
            }
            sTower = kRooms[i].floor[me];
            sTowerSeed = kRooms[i].seed[me];
            says[me] = me == kRooms[i].old ? 2000 + sTower : myModeFloor();
            snprintf(name, sizeof(name), "%s: player %d's word", kRooms[i].name, me);
            sCell = name;
            CHECK((says[me] >= FLOOR_SEEDED) == kRooms[i].seeded, "%08x", says[me]);
        }
        for (me = 1; me <= 3; me++) {
            for (p = 1; p <= 3; p++) {
                const int one = kRooms[i].seed[me] == kRooms[i].seed[p] && kRooms[i].floor[me] == kRooms[i].floor[p];
                int q;
                if (p == me || p == kRooms[i].unheard) {
                    continue;
                }
                snprintf(name, sizeof(name), "%s: player %d as player %d's game has it", kRooms[i].name, p, me);
                sCell = name;
                if (me == kRooms[i].old) { /* (0.7.1 asks for one number) */
                    CHECK((says[p] == says[me]) == one, "%08x and %08x", says[p], says[me]);
                    continue;
                }
                game(me, -1, 0);
                for (q = 1; q <= 3; q++) {
                    if (q != me && q != kRooms[i].unheard) {
                        stands(q, 0);
                        G.pl[q].info.modeFloor = says[q];
                    }
                    G.pl[q].rosterIn = 1;
                    G.pl[q].caps = q == kRooms[i].unheard ? 0 : q == kRooms[i].old ? PLAYER_CAP_RANKS : -1;
                }
                sTower = kRooms[i].floor[me];
                sTowerSeed = kRooms[i].seed[me];
                frames(3);
                CHECK(hereIn(p) == one, "they are %s", hereIn(p) ? "here" : "not here");
                q = 6 - me - p;
                if (p != kRooms[i].unheard && q != kRooms[i].unheard) {
                    CHECK(bothIn(p, q) ==
                              (kRooms[i].seed[p] == kRooms[i].seed[q] && kRooms[i].floor[p] == kRooms[i].floor[q]),
                          "players %d and %d are %s", p, q, bothIn(p, q) ? "together" : "apart");
                }
                news(me == 1 ? p : 1, p, 0);
                frames(3);
                check(!one);
            }
        }
    }
    /* a 0.7.1 player just in: the host has heard of them, this game not yet. The word it has of the host is the old one */
    sCell = "the host's word without a seed, this game's with one";
    game(2, -1, 0);
    sTower = 5;
    sTowerSeed = 7;
    stands(1, 0);
    G.pl[1].caps = -1;
    G.pl[1].info.modeFloor = 2005;
    frames(3);
    CHECK(myModeFloor() >= FLOOR_SEEDED && hereIn(1), "the host is not here");
    news(1, 1, 0);
    frames(3);
    check(0);
    sCell = "the host's word without a seed, another floor";
    game(2, -1, 0);
    stands(1, 0);
    G.pl[1].caps = -1;
    G.pl[1].info.modeFloor = 2006;
    frames(3);
    news(1, 1, 0);
    frames(3);
    check(1);
    sTower = 0;
}

/* the host climbs the tower in the adventure: who is in its world, or watches it, has no climb of their own. They are where
   the host is, floor by floor (each another room, the battles all in "jon_tw"), and the host is there for them. older: the
   host is on 0.7.1, or a guest is, and the floor comes without its seed (and a battle's as a room of the Pit's) */
static void towerAlong(void) {
    static const struct {
        const char* map;
        int floor;
    } kClimb[] = {{"hei_w02", 1}, {"gon_w05", 4}, {"jon_tw", 5}, {"nok_w04", 6}, {"jon_tw", 10}, {"gor_01", 0}};
    int watch, older;
    size_t k;
    for (watch = 0; watch <= 1; watch++) {
        for (older = 0; older <= 1; older++) {
            static char name[128];
            game(2, watch ? -1 : 1, 0);
            G.watch = watch;
            sHostWorld = C.took = 1;
            gp->gsw[GSW_JON_FLOOR] = 11;
            hostIn("gor_01", 0, 0);
            walk(5);
            for (k = 0; k < sizeof(kClimb) / sizeof(kClimb[0]); k++) {
                const int floor = kClimb[k].floor, fight = !strcmp(kClimb[k].map, "jon_tw");
                snprintf(name, sizeof(name), "%s%s, the host on floor %d of the tower", watch ? "watching the host" : "the adventure",
                         older ? " (0.7.1's word)" : "", floor);
                sCell = name;
                sWent = 0;
                hostIn(kClimb[k].map, 0, 0);
                G.pl[1].caps = older ? PLAYER_CAP_RANKS : -1;
                G.pl[1].info.modeFloor = floor == 0             ? 0
                                         : !older               ? FLOOR_SEEDED | 77 << 8 | floor
                                         : fight                ? 1000 + 31
                                                                : 2000 + floor;
                walk(400);
                CHECK(sWent == 1 && !strcmp(gp->currentMapName, kClimb[k].map), "in %s after %d loads", gp->currentMapName,
                      sWent);
                CHECK(hereIn(1), "the host isn't here: its word %08x, this game's %08x", G.pl[1].info.modeFloor, myModeFloor());
            }
        }
    }
    sCell = "a party game of the adventure's room, the host in the tower, this player's own game in the field";
    game(2, -1, 0);
    hostIn("gor_01", 0, 0);
    G.pl[1].info.modeFloor = FLOOR_SEEDED | 77 << 8 | 3;
    frames(3);
    CHECK(myModeFloor() == 0 && !hereIn(1), "on the host's floor %08x", myModeFloor());
}

/* two climbs, each in their own game, on a battle's floor: one room of one name for all of them, and what the Pit's floor in
   a file says is no floor of it. world: as for tower() */
static void towerFights(int world) {
    static const struct {
        const char* name;
        unsigned theirs;
        int floor, one;
    } kFights[] = {
        {"one climb, both in floor 5's battle", 7, 5, 1},
        {"one climb, the battles of floors 5 and 10", 7, 10, 0},
        {"two seeds' climbs, both in floor 5's battle", 8, 5, 0},
    };
    size_t i;
    for (i = 0; i < sizeof(kFights) / sizeof(kFights[0]); i++) {
        static char name[128];
        int theirs;
        snprintf(name, sizeof(name), "%s%s", kFights[i].name, world ? ", the host's world in memory" : "");
        sCell = name;
        game(2, -1, 0);
        sHostWorld = C.took = world;
        strcpy(gp->currentMapName, "jon_tw");
        stands(1, 0);
        strcpy(G.pl[1].info.map, "jon_tw");
        G.pl[1].caps = -1;
        sTower = kFights[i].floor;
        sTowerSeed = kFights[i].theirs;
        theirs = myModeFloor();
        sTower = 5;
        sTowerSeed = 7;
        gp->gsw[GSW_JON_FLOOR] = 11; /* (where this player's own Pit once stopped) */
        G.pitFloor = 11;
        G.pl[1].info.modeFloor = theirs;
        frames(3);
        CHECK(hereIn(1) == kFights[i].one, "they are %s (%08x, %08x)", hereIn(1) ? "here" : "not here", theirs, myModeFloor());
        CHECK(ssFloorApart(theirs) == !kFights[i].one, "their fight is %s", ssFloorApart(theirs) ? "another floor's" : "this one");
    }
    /* playing together, a climb of this player's own still on as the host's world came: they are where the host is */
    sCell = "the adventure, the host in the tower, this player's own climb still on";
    game(2, 1, 0);
    sHostWorld = C.took = 1;
    strcpy(gp->currentMapName, "jon_tw");
    hostIn("jon_tw", 0, 0);
    G.pl[1].caps = -1;
    G.pl[1].info.modeFloor = FLOOR_SEEDED | 77 << 8 | 10;
    frames(3);
    CHECK(hereIn(1), "the host isn't here: %08x, this game's %08x", G.pl[1].info.modeFloor, myModeFloor());
    /* a run for everyone with a 0.7.1 friend in it: their Pit's floor is nothing to go to */
    sCell = "a climb for everyone, a 0.7.1 friend's battle said as floor 32 of the Pit";
    game(2, -1, 0);
    strcpy(gp->currentMapName, "jon_tw");
    stands(1, 0);
    strcpy(G.pl[1].info.map, "jon_tw");
    gp->gsw[GSW_JON_FLOOR] = 11;
    G.pitFloor = 11;
    sWent = 0;
    sTogether.begun = 2;
    G.pl[1].caps = PLAYER_CAP_RANKS;
    G.pl[1].info.modeFloor = 1032;
    frames(200);
    CHECK(sWent == 0 && gp->gsw[GSW_JON_FLOOR] == 11, "gone to %s, the Pit's floor in this file %d", sTo,
          gp->gsw[GSW_JON_FLOOR] + 1);
    sTower = 0;
}

/* playing together in the Pit, the host's game: a 0.7.1 guest says the floor in their own file, and so does one just coming
   in. The host stays on its own */
static void hostStays(void) {
    static const int kPicks[] = {0, 1};
    size_t i;
    for (i = 0; i < sizeof(kPicks) / sizeof(kPicks[0]); i++) {
        sCell = kPicks[i] ? "the adventure, the host on floor 5, a guest's file on 58" : "no pick yet, the same";
        game(1, kPicks[i], 5);
        G.pitFloor = 4;
        sWent = 0;
        stands(2, 58);
        G.pl[2].info.coop = 1;
        G.pl[2].caps = PLAYER_CAP_RANKS;
        walk(300);
        CHECK(sWent == 0 && gp->gsw[GSW_JON_FLOOR] == 4, "the host was taken to %s, floor %d", sTo, gp->gsw[GSW_JON_FLOOR] + 1);
    }
}

int main(int argc, char** argv) {
    static const struct {
        int me, other, pick, watch, mine, theirs, apart;
        const char* name;
    } kWalks[] = {
        {1, 2, -1, 0, 12, 5, 1, "own games, the host on floor 12, a guest on 5"},
        {2, 1, -1, 0, 12, 5, 1, "own games, a guest on floor 12, the host on 5"},
        {2, 3, -1, 0, 12, 5, 1, "own games, a guest on floor 12, another guest on 5"},
        {2, 1, 13, 0, 48, 2, 1, "a quiz, floors 48 and 2"},
        {2, 1, -1, 0, 5, 5, 0, "own games, both on floor 5"},
        {2, 3, -1, 0, 5, 5, 0, "own games, two guests on floor 5"},
        {2, 1, -1, 0, 0, 0, 0, "own games, both in the field"},
        /* (the host's world: the floor in a guest's own file, or a watcher's, isn't where they are) */
        {2, 1, 1, 0, 1, 5, 0, "the adventure, the host on floor 5"},
        {2, 1, -1, 1, 1, 5, 0, "own games, watching the host on floor 5"},
    };
    size_t i;
    sVerbose = argc > 1 && !strcmp(argv[1], "-v");
    setvbuf(stdout, NULL, _IONBF, 0);
    for (i = 0; i < sizeof(kWalks) / sizeof(kWalks[0]); i++) {
        const int other = kWalks[i].other;
        sCell = kWalks[i].name;
        if (sVerbose) {
            printf("%s\n", sCell);
        }
        game(kWalks[i].me, kWalks[i].pick, kWalks[i].mine);
        G.watch = kWalks[i].watch;
        if (other == 3) {
            stands(kWalks[i].me == 2 ? 1 : 2, kWalks[i].mine != 0 ? 12 : 0); /* (who passes it on is somewhere else) */
        }
        stands(other, kWalks[i].theirs);
        frames(3);
        news(kWalks[i].me == 1 ? other : 1, other, kWalks[i].theirs);
        frames(3);
        check(kWalks[i].apart);
        /* the other in a fight there: this game asks to join it, by itself, only in the same room */
        made(kWalks[i].mine);
        sAsksToJoin = 0;
        G.pl[other].info.inBattle = 1;
        G.pl[other].info.battleId = 100 + (unsigned)i;
        frames(200);
        CHECK((sAsksToJoin != 0) == !kWalks[i].apart, "this game asked %d times to join the other's fight", sAsksToJoin);
    }

    /* the news waits for this player's own fight's end, the other gone on to this floor meanwhile: it's still floor 5's */
    sCell = "own games, floor 5 beaten while this player fights on 12, then the other comes to 12";
    game(2, -1, 12);
    stands(1, 5);
    frames(3);
    gp->inBattle = 1;
    news(1, 1, 5);
    frames(3);
    stands(1, 12);
    frames(3);
    gp->inBattle = 0;
    frames(3);
    check(1);
    /* and on the way there: kept a few seconds for the room this game may be going to */
    sCell = "own games, floor 5 beaten while this player goes down to 12";
    game(2, -1, 11);
    stands(1, 5);
    frames(3);
    sSeq = SEQ_MAP_CHANGE;
    frames(2);
    news(1, 1, 5);
    made(12);
    frames(2);
    sSeq = SEQ_GAME;
    frames(3);
    check(1);
    sCell = "own games, floor 12's item and object gone while this player goes down to it";
    game(2, -1, 11);
    stands(1, 12);
    frames(3);
    sSeq = SEQ_MAP_CHANGE;
    frames(2);
    news(1, 1, 12);
    made(12);
    frames(2);
    sSeq = SEQ_GAME;
    frames(3);
    CHECK(sItem.flags == 0 && sBox.flags == 0, "still here (item %d, object %d)", sItem.flags != 0, sBox.flags != 0);
    along();
    tower(0);
    tower(1);
    towerRoom();
    towerAlong();
    towerFights(0);
    towerFights(1);
    hostStays();
    printf("online_floors_test: %d checks, %d failed\n", sChecks, sFailed);
    return sFailed != 0;
}
