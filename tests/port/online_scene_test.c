/* One player's scene in another player's game (port/src/common/statesync_battle_pc.c itself), without a game: who is
 * taken into the room of a scene, and what is in their pouch after it. tests/port/online_files_check.py builds and runs it */
#include TREE_SOURCE
#include <stdio.h>

static int sFailed, sChecks, sVerbose;
#define CHECK(c, ...)                         \
    do {                                      \
        sChecks++;                            \
        if (!(c)) {                           \
            sFailed++;                        \
            printf("FAIL ");                  \
            printf(__VA_ARGS__);              \
            printf("\n");                     \
        }                                     \
    } while (0)

static GlobalWork sGame;
GlobalWork* gp = &sGame;
static PouchData sPouch;
PouchData* pouchGetPtr(void) {
    return &sPouch;
}
static MarioWork sMario;
MarioWork* marioGetPtr(void) {
    return &sMario;
}
static int sKeys = 1; /* (this game's keys: on while its player is free) */
s32 marioChkKey(void) {
    return sKeys;
}
s32 marioKeyOff(void) {
    return sKeys = 0;
}
s32 marioKeyOn(void) {
    return sKeys = 1;
}
SequenceType seqGetSeq(void) {
    return SEQ_GAME;
}
static char sTo[16];
void seqSetSeq(SequenceType seq, const char* map, const char* beroName) {
    (void)seq;
    (void)beroName;
    snprintf(sTo, sizeof(sTo), "%s", map);
}
static CameraEntry sCamera;
CameraEntry* camGetPtr(CameraId id) {
    (void)id;
    return &sCamera;
}

static int sTogether; /* the room plays the host's adventure (port/progress_share.h), not each their own */
static int sMode; /* a mode of this game's own runs on here (a raid, a Lua mode), in a room that plays together */
int ssHostsCross(void) {
    return sTogether && !sMode;
}
int ssHostsRoom(void) {
    return sTogether;
}
static int sCoop, sWatch; /* this game plays along in the host's world, or watches it */
int portStateSyncCoopGuest(void) {
    return sCoop;
}
int portStateSyncWatcher(void) {
    return sWatch;
}
static FieldBattleData sField;
FieldBattleData* fbatGetPointer(void) {
    return &sField;
}
/* the room's one NPC, once it is made */
static NpcEntry sNpc;
static int sLoaded; /* the times its model was asked for: there at the second */
NpcEntry* npcNameToPtr_NoAssert(const char* name) {
    return sNpc.flags != 0 && !strcmp(name, sNpc.description) ? &sNpc : NULL;
}
BOOL animGroupBaseAsync(const char* name, s32 group, void* callback) {
    (void)name, (void)group, (void)callback;
    return ++sLoaded > 1;
}
s32 npcEntry(const char* name, const char* animName) {
    (void)animName;
    memset(&sNpc, 0, sizeof(sNpc));
    snprintf(sNpc.description, sizeof(sNpc.description), "%s", name);
    sNpc.flags = NPC_FLAG_USED | NPC_FLAG_ACTIVE;
    return 0;
}
/* the floors two stand on in the Pit, whose rooms are one map; the same in any other room */
static int sFloorOf[SS_PLAYERS + 1];
int ssFloorOf(int p) {
    return sFloorOf[p];
}
int ssFloorApart(int floor) {
    return floor != sFloorOf[ssNetMe()];
}
static SsPeer sPeers[SS_PLAYERS + 1];
const SsPeer* ssPeerOf(int p) {
    return &sPeers[p];
}
static int sMe = 1;
int ssNetMe(void) {
    return sMe;
}
int ssNetIsHost(void) {
    return sMe == 1;
}
int ssNetLinked(int p) {
    return p == 1 || p == 2;
}
int ssNetConnected(void) {
    return 1;
}
unsigned long long ssNetMs(void) {
    return 100000;
}
int ssMapNameOk(const char* map, size_t size) {
    return memchr(map, '\0', size) != NULL && map[0] != '\0';
}
static int sPulls;
void ssNetSendRelTo(int to, int type, const void* p, size_t n) {
    (void)to;
    sPulls += type == SS_R_SCENE && n > 0 && *(const uint8_t*)p == S_PULL;
}
static char sSaid[512]; /* the last line of the log */
void ssLog(const char* f, ...) {
    va_list a;
    va_start(a, f);
    vsnprintf(sSaid, sizeof(sSaid), f, a);
    va_end(a);
    va_start(a, f);
    if (sVerbose) {
        printf("    ");
        vprintf(f, a);
        printf("\n");
    }
    va_end(a);
}

static void game(int me, int together, const char* map) {
    int p;
    memset(&B, 0, sizeof(B));
    memset(&sPouch, 0, sizeof(sPouch));
    memset(sPeers, 0, sizeof(sPeers));
    sMe = me;
    sTogether = together;
    sKeys = 1;
    sPulls = 0;
    sMode = 0;
    sCoop = sWatch = sLoaded = 0;
    memset(&sNpc, 0, sizeof(sNpc));
    memset(sFloorOf, 0, sizeof(sFloorOf));
    sTo[0] = '\0';
    snprintf(gp->currentMapName, sizeof(gp->currentMapName), "%s", map);
    for (p = 1; p <= 2; p++) {
        sPeers[p].valid = 1;
        sPeers[p].seq = SEQ_GAME;
        strcpy(sPeers[p].map, p == me ? map : me == 1 ? "gor_02" : "gor_01");
    }
}

static void pull(int from, const char* map) {
    Pull m;
    memset(&m, 0, sizeof(m));
    m.kind = S_PULL;
    m.id = 7;
    snprintf(m.map, sizeof(m.map), "%s", map);
    ssBattleRel(from, SS_R_SCENE, (const uint8_t*)&m, sizeof(m));
}

/* the settings (settings_extra.c): so many rules of the room, this player's own all off */
#define RULES 700
static int sMine[RULES], sKept[RULES], sForced;
static int ruleNo(const char* key) {
    return strncmp(key, "remake_t", 8) == 0 ? atoi(key + 8) : -1;
}
int portSettingsExtraRaw(const char* key, int* value) {
    const int n = ruleNo(key);
    *value = n >= 0 && n < RULES ? sMine[n] : 0;
    return n >= 0 && n < RULES;
}
void portSettingsExtraForce(const char* key, const char* value) {
    const int n = ruleNo(key);
    if (n >= 0 && n < RULES) {
        sMine[n] = atoi(value);
        sForced++;
    }
}
void portSettingsExtraSaveAs(const char* key, int on, int value) {
    const int n = ruleNo(key);
    if (n >= 0 && n < RULES) {
        sKept[n] = on ? value + 1 : 0;
    }
}

/* a guest on Classic in a room on the remake's rules: every one of the host's is played, and the player's own come back */
static void roomRules(void) {
    static char all[RULES * 24];
    int i, off = 0, theirs = 0, own = 0, kept = 0;
    for (i = 0; i < RULES; i++) {
        off += snprintf(all + off, sizeof(all) - (size_t)off, "remake_t%d=1\n", i);
    }
    sHostSet = all;
    rulesTake();
    for (i = 0; i < RULES; i++) {
        theirs += sMine[i];
        kept += sKept[i] == 1; /* (settings.txt keeps the player's own 0) */
    }
    CHECK(theirs == RULES, "a room with %d other rules: %d of them played", RULES, theirs);
    CHECK(kept == RULES, "a room with %d other rules: %d of the player's own kept in settings.txt", RULES, kept);
    rulesBack("the test's end");
    for (i = 0; i < RULES; i++) {
        own += sMine[i] == 0 && sKept[i] == 0;
    }
    CHECK(own == RULES && sForced == RULES * 2, "after the room: %d of %d of the player's own back", own, RULES);
    sHostSet = NULL;
}

int main(int argc, char** argv) {
    int together, i;
    sVerbose = argc > 1 && !strcmp(argv[1], "-v");
    for (together = 0; together < 2; together++) {
        const char* room = together ? "playing together" : "each their own game";
        /* this player's item, chest, sign or talk: its keys are off for a while */
        game(1, together, "gor_01");
        sKeys = 0;
        for (i = 0; i < 90; i++) {
            sceneFrame();
        }
        CHECK((scenePullable() != 0) == together, "%s: the other, in another room, %s", room,
              together ? "isn't taken along" : "is taken out of it");
        /* taken along, and the room's pick changes: free at once */
        game(2, 1, "gor_01");
        pull(1, "gor_01");
        sceneFrame();
        CHECK(B.pulled && !sKeys, "%s: not held for the host's scene (test out of date?)", room);
        sTogether = together;
        pullWatch();
        CHECK(B.pulled == together && sKeys == !together, "%s now: %s for the scene of before", room,
              together ? "not held on" : "held on");
    }

    /* what the others sent on the way there is in the pouch after the scene; what the scene's copy here gave isn't */
    game(2, 1, "gor_02");
    sPouch.coins = 40;
    sPouch.starPieceCount = 3;
    pull(1, "gor_01");
    sceneFrame();
    CHECK(!strcmp(sTo, "gor_01") && B.warpWait, "not on the way to the scene's room (test out of date?)");
    sPouch.starPieceCount = 4; /* (their Star Piece and a thing, taken as they come: ssOnRel, while the room loads) */
    sPouch.keyItems[0] = 5;
    CHECK(!ssBattleBusy(), "messages wait on the way (test out of date?)");
    strcpy(gp->currentMapName, "gor_01");
    sceneFrame();
    CHECK(B.pulled && ssBattleBusy(), "not held in the scene's room (test out of date?)");
    sPouch.coins = 90; /* (this copy of the scene pays too) */
    sceneDone(7);
    CHECK(sPouch.starPieceCount == 4 && sPouch.keyItems[0] == 5, "what came on the way is gone: %d Star Pieces, thing %d",
          sPouch.starPieceCount, sPouch.keyItems[0]);
    CHECK(sPouch.coins == 40, "the scene's copy pays here as well: %d coins", sPouch.coins);

    /* on the way there and the room's pick changes: it arrives free, held for nothing, and isn't sent back (to a place in
       its old room by no door: a fall, in a house) */
    game(2, 1, "gor_02");
    pull(1, "gor_01");
    sceneFrame();
    sTogether = 0;
    pullWatch();
    CHECK(!B.warpWait && !B.pullWant && !B.backWant, "still on its way for a scene of before (%d, %d), or sent back by no door (%d)",
          B.warpWait, B.pullWant, B.backWant);
    strcpy(gp->currentMapName, "gor_01");
    sceneFrame();
    CHECK(!B.pulled && sKeys, "held in that scene's room after it");

    /* the host out of the room's Lua mode first, its next scene comes while this game is still in the mode: it waits */
    game(2, 1, "gor_01");
    sMode = 1;
    pull(1, "gor_01");
    for (i = 0; i < 30; i++) {
        sceneFrame();
        pullWatch();
    }
    CHECK(!B.pulled && sKeys, "taken out of its own mode for the host's scene");
    sMode = 0;
    sceneFrame();
    pullWatch();
    CHECK(B.pulled && !sKeys, "the host's scene is lost: not held for it as the mode ends");

    /* a fight on one floor of the Pit: another floor's rooms have the same map and the same one enemy. A game that asks
       to join from there (0.7.1's does) isn't let in, and one invited there doesn't come */
    for (i = 0; i < 2; i++) {
        Invite v;
        game(1, 0, "jon_00");
        sFloorOf[1] = 1012;
        sFloorOf[2] = i ? 1012 : 1005;
        strcpy(sPeers[2].map, "jon_00");
        B.iAmA = 1;
        B.state = ST_SHARED;
        B.id = 9;
        takeLate(2, 9, 0, 0);
        CHECK((B.watchers != 0) == i, "a player on %s floor is %s", i ? "this" : "another", B.watchers ? "let in" : "not let in");
        B.watchers = 0;
        sLateWait[2].id = 9;
        lateAtGate();
        CHECK((B.watchers != 0) == i, "a player who waited, on %s floor by now, is %s", i ? "this" : "another",
              B.watchers ? "let in" : "not let in");
        sLateWait[2].id = 0;
        memset(&v, 0, sizeof(v));
        strcpy(v.map, "jon_00");
        strcpy(v.npc, "enemy");
        v.pouch.level = 1;
        game(1, 0, "jon_00");
        sFloorOf[1] = 1012;
        sFloorOf[2] = i ? 1012 : 1005;
        sSaid[0] = '\0';
        takeInvite(2, &v);
        CHECK((strstr(sSaid, "in another room") == NULL) == i,
              "the fight of a player on %s floor %s this room's: %s", i ? "this" : "another", i ? "isn't" : "is", sSaid);
    }
    /* a battle of the host's climb in the Paper Tower: its enemy is made by the climb's own script, which who plays along in
       the host's world, or watches it, has none of. It is stood in for them; nobody else's, and no other enemy, ever is */
    for (i = 0; i < 5; i++) {
        static const struct {
            const char *who, *map, *npc;
            int coop, watch, made;
        } kIn[] = {{"playing along", "jon_tw", "tower_foe", 1, 0, 1},
                   {"watching", "jon_tw", "tower_foe", 0, 1, 1},
                   {"in their own game", "jon_tw", "tower_foe", 0, 0, 0},
                   {"playing along, another enemy", "jon_tw", "enemy", 1, 0, 0},
                   {"playing along, another room", "gor_01", "tower_foe", 1, 0, 0}};
        Invite v;
        int k;
        memset(&v, 0, sizeof(v));
        v.kind = B_INVITE;
        v.id = 9;
        v.route = 1;
        strcpy(v.map, kIn[i].map);
        strcpy(v.npc, kIn[i].npc);
        v.pouch.level = 1;
        game(2, kIn[i].coop, kIn[i].map);
        strcpy(sPeers[1].map, kIn[i].map);
        sCoop = kIn[i].coop;
        sWatch = kIn[i].watch;
        sSaid[0] = '\0';
        for (k = 0; k < 3 && B.state == ST_NONE; k++) { /* (kept and tried again, or asked for again; its stage is none of the
                                                          test's, so past the enemy is as far as it comes) */
            takeInvite(1, &v);
        }
        CHECK((strstr(sSaid, "that enemy isn't here") == NULL) == kIn[i].made && (sNpc.flags != 0) == kIn[i].made,
              "%s: the host's fight with %s: %s", kIn[i].who, kIn[i].npc, sSaid);
        CHECK(!kIn[i].made || ((sNpc.flags & NPC_FLAG_HIDDEN) && (sNpc.flags & NPC_FLAG_INTANGIBLE) && sNpc.position.y < -900.0f),
              "%s: the stand-in is seen or met", kIn[i].who);
    }
    roomRules();
    printf("online_scene_test: %d checks, %d failed\n", sChecks, sFailed);
    return sFailed != 0;
}
