/* Whose progress crosses online, without a game: port/src/common/statesync_pc.c itself, one player's side, with the other
 * player's messages played to it and its own caught. Every pick a room can have, against what each of the two games has
 * in memory: a file of the player's own, the host's world, the title's no-save file (a 0.7.1 game's too, which sends it as
 * any other's), a chapter played again. A whole progress and then a change of it go each way. The table below is written
 * by hand, not worked out by the rule (port/include/port/progress_share.h). tests/port/online_files_check.py */
#include TREE_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int sFailed, sChecks, sVerbose;
static const char* sCell = "";
#define CHECK(c, ...)                                                    \
    do {                                                                 \
        sChecks++;                                                       \
        if (!(c)) {                                                      \
            if (sFailed++ < 60) {                                        \
                printf("FAIL %s: ", sCell);                              \
                printf(__VA_ARGS__);                                     \
                printf("\n");                                            \
            }                                                            \
        }                                                                \
    } while (0)

/* ---- the game, as much of it as the merge reads (every other function: online_files_check.py's stub, 0) ---- */

static GlobalWork sSt;
GlobalWork* gp = &sSt;
static PouchData sPouch;
PouchData* pouchGetPtr(void) {
    return &sPouch;
}
ItemData itemDataTable[1024];
SequenceType seqGetSeq(void) {
    return SEQ_GAME;
}
BOOL pouchGetItem(ItemType id) {
    int i;
    for (i = 0; i < MAX_HELD_ITEMS; i++) {
        if (sPouch.heldItems[i] == 0) {
            sPouch.heldItems[i] = (s16)id;
            return 1;
        }
    }
    return 0;
}
int portBadgeComboIs(int id) {
    (void)id;
    return -1;
}
int portCoinCap(void) {
    return 999;
}

/* ---- the link: this side's messages caught ---- */

static int sMe, sPeer, sGone; /* (sGone: the other player's link is down) */
static unsigned sOut[256]; /* this game's messages to the other, by type */
static unsigned sOutAll;
int ssNetIsHost(void) {
    return sMe == 1;
}
int ssNetMe(void) {
    return sMe;
}
static int sSim; /* so many players, each a side of their own (weekPieces) */
int ssNetLinked(int p) {
    return sSim != 0 ? p >= 1 && p <= sSim && p != sMe && (sMe == 1 || p == 1) : p == sPeer && !sGone;
}
int ssNetConnected(void) {
    return !sGone;
}
const char* ssNetCode(void) {
    return "7K3Q-RXYM";
}
const char* ssNetNote(void) {
    return "";
}
static uint64_t sRun = 0xA1; /* the other player's game, this run of it */
uint64_t ssNetSessionOf(int p) {
    return p == sPeer ? sRun : 0;
}
static unsigned long long sNow = 1000;
unsigned long long ssNetMs(void) {
    return sNow;
}
/* the battles' and scenes' part (statesync_battle_pc.c): a scene's start is a message whose first byte is 20 */
int ssSceneStarts(const uint8_t* p, size_t n) {
    return n > 0 && p[0] == 20;
}
static unsigned sBattleRels;
void ssBattleRel(int from, int type, const uint8_t* p, size_t n) {
    (void)from;
    (void)type;
    (void)p;
    (void)n;
    sBattleRels++;
}
static unsigned sPumps; /* the connection served */
static void simPump(void);
void ssNetPump(unsigned frame) {
    (void)frame;
    sPumps++;
    if (sSim != 0) {
        simPump();
    }
}
static int sNotices;
void portCoopNotice(const char* english) {
    (void)english;
    sNotices++;
}
int ssNetRelAcked(int p, unsigned mark) {
    (void)p;
    (void)mark;
    return 1;
}
static int16_t sCounts[3]; /* the last change of the counts sent */
static CoopMsg sPicks[8]; /* the picks said to the other */
static int sPicksN;
static int sPiecesThere = -1; /* the other's Star Pieces as this game's messages make them, in the order they go; -1 not followed */
static uint8_t sSent[1 << 16]; /* the last whole progress sent, as it goes */
static size_t sSentN;
static void simSend(int to, int type, const void* p, size_t n);
void ssNetSendRelTo(int to, int type, const void* p, size_t n) {
    if (sSim != 0) {
        simSend(to, type, p, n);
        return;
    }
    if (to == SS_ALL || to == sPeer) {
        if (type == SS_R_SNAPSHOT && n <= sizeof(sSent)) {
            memcpy(sSent, p, n);
            sSentN = n;
            if (sPiecesThere >= 0) { /* (two files made one: the larger, as progressMerge does) */
                const int have = ((const Progress*)sSent)->starPieces;
                sPiecesThere = have > sPiecesThere ? have : sPiecesThere;
            }
        } else if (type == SS_R_COOP && n == sizeof(CoopMsg) && *(const uint8_t*)p == C_PICK && sPicksN < 8) {
            memcpy(&sPicks[sPicksN++], p, n);
        } else if (type == SS_R_COUNTS && n >= sizeof(sCounts)) {
            memcpy(sCounts, p, sizeof(sCounts)); /* (after them the week of a raid's piece) */
            sPiecesThere += sPiecesThere >= 0 ? sCounts[1] : 0;
        }
        sOut[type & 0xFF]++;
        sOutAll++;
    }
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

/* what is under way here (PORT_MODE_HOLDS_TEST): a raid, a versus fight, a Lua party mode with each in their own game */
static int sRaidOn, sVersusOn, sLuaOn;
int portRaidActive(void) {
    return sRaidOn;
}
int portVersusBusy(void) {
    return sVersusOn;
}
int portLuaPartyHolds(void) {
    return sLuaOn;
}
int portModeLending(void) {
    return sRaidOn || sVersusOn ? PORT_LEND_POUCH : 0;
}
s32 marioChkKey(void) {
    return 1;
}
static char sWentTo[32]; /* the room this game was sent to */
void seqSetSeq(SequenceType seq, const char* map, const char* beroName) {
    (void)beroName;
    if (seq == SEQ_MAP_CHANGE && map != NULL) {
        snprintf(sWentTo, sizeof(sWentTo), "%s", map);
    }
}
MapData* mapDataPtr(const char* name) {
    static MapData sMap;
    return name[0] != '\0' ? &sMap : NULL;
}
unsigned portLockstepDayOverride;
static int sEndWhy; /* "where now" asked, and why */
void portOnlineEnd(int why, const char* host, int ownSlot) {
    (void)host;
    (void)ownSlot;
    sEndWhy = sEndWhy != 0 ? sEndWhy : why; /* (the first reason stands: online_end_pc.c) */
}
static unsigned sWaits; /* frames the wait for the host was said */
void portOnlineWait(int kind, const char* host, int secondsLeft) {
    (void)kind;
    (void)host;
    (void)secondsLeft;
    sWaits++;
}

static int sTitleFile, sChapter;
int portTitleTempFile(void) {
    return sTitleFile;
}
int portChapterActive(void) {
    return sChapter;
}

/* ---- the cells ---- */

/* what a game has in memory */
enum {
    G_FILE,   /* a file of the player's own (the host's: the room's world as well) */
    G_WORLD,  /* a guest's: the host's world */
    G_OTHER,  /* a guest's: the world of another room's host, still in memory */
    G_TITLE,  /* the title's no-save file */
    G_REPLAY, /* a chapter played again on the player's own file */
};
static const char* const kGames[] = {"own file", "the host's world", "another room's world", "the title's file",
                                     "a chapter played again"};

/* the room's picks */
enum { TOGETHER, OWN, PARTY };
static const struct {
    int pick, kind;
    const char* name;
} kPicks[] = {
    {0, TOGETHER, "nothing picked yet"}, {1, TOGETHER, "the adventure"},   {12, TOGETHER, "boss rush"},
    {16, TOGETHER, "dungeon master"},    {-1, OWN, "each their own game"}, {10, PARTY, "versus"},
    {11, PARTY, "raid"},                 {13, PARTY, "quiz"},              {14, PARTY, "cards"},
    {15, PARTY, "bingo"},
};

/* by hand: the guest's game, the host's game, and whether anything of a file's progress may go between the two, sent by
 * the one and taken by the other, when each plays their own game (own) and in a party game (party). Together it is the
 * world's rules, checked apart */
static const struct {
    int guest, host, own, party;
} kCells[] = {
    {G_FILE, G_FILE, 1, 0},   /* two adventures: only where the room says that they are shared */
    {G_WORLD, G_FILE, 1, 1},  /* the host's world in both: it goes on being one world */
    {G_OTHER, G_FILE, 0, 0},  /* nobody's here */
    {G_TITLE, G_FILE, 0, 0},  /* the finished story of the title's file is nobody's */
    {G_REPLAY, G_FILE, 0, 0}, /* its story is put back at the end */
    {G_FILE, G_TITLE, 0, 0},  {G_TITLE, G_TITLE, 0, 0}, {G_FILE, G_REPLAY, 0, 0}, {G_WORLD, G_REPLAY, 0, 0},
};

#define STORY_MINE 60
#define STORY_THEIRS 200
#define STORY_WARP 45
#define FLAG_THEIRS 1000 /* (a story flag of chapter 1's) */
#define FLAG_CHANGE 1001
#define FLAG_MINE 1002

static void file(int game, int story) {
    int i;
    memset(&sSt, 0, sizeof(sSt));
    memset(&sPouch, 0, sizeof(sPouch));
    strcpy(gp->currentMapName, "gor_01");
    gp->gsw0 = story;
    sPouch.level = 3;
    sPouch.baseMaxHP = sPouch.maximumHP = sPouch.currentHP = 15;
    sPouch.baseMaxFP = 5;
    sPouch.maximumBP = 6;
    sTitleFile = game == G_TITLE;
    sChapter = game == G_REPLAY ? 2 : 0;
    if (game == G_TITLE) { /* (title_menu_aurora.c tempPrepare) */
        gp->gsw0 = STORY_STG9_END_ROGUEPORT;
        sPouch.level = 15;
        sPouch.baseMaxHP = 30;
        sPouch.baseMaxFP = 25;
        sPouch.maximumBP = 21;
        sPouch.starPowersObtained = 0x0F;
        for (i = 1; i < 8; i++) {
            sPouch.partyData[i].flags = POUCH_PARTY_FLAG_JOINED;
        }
        for (i = 1; i < 0xD8; i++) { /* (every one the Journal lists: here all of them) */
            gp->gswf[(GSWF_TATTLE_BASE + i) / 32] |= 1u << ((GSWF_TATTLE_BASE + i) % 32);
        }
    }
}

/* the other player's whole progress, as their game would send it */
static Progress sTheirs;
static void theirs(int game, int story) {
    static GlobalWork st;
    static PouchData pouch;
    const int title = sTitleFile, chapter = sChapter;
    st = sSt;
    pouch = sPouch;
    file(game, story);
    gp->gswf[FLAG_THEIRS / 32] |= 1u << (FLAG_THEIRS % 32);
    readProgress(&sTheirs);
    sSt = st;
    sPouch = pouch;
    sTitleFile = title;
    sChapter = chapter;
}

static int flag(int f) {
    return (gp->gswf[f / 32] >> (f % 32)) & 1;
}

/* a room with two in it, the session just begun; me: 1 the host, 2 the guest */
static void room(int me, int pick, int guest, int host, int story) {
    sMe = me;
    sPeer = 3 - me;
    memset(&G, 0, sizeof(G));
    memset(&C, 0, sizeof(C));
    memset(&W, 0, sizeof(W));
    memset(&K, 0, sizeof(K));
    G.on = G.checked = 1;
    G.logEvery = 1000000;
    G.frame = 5001;
    sRaidOn = sVersusOn = sLuaOn = sGone = 0;
    sEndWhy = 0;
    sWaits = 0;
    sWentTo[0] = '\0';
    deferClear();
    G.seq = SEQ_GAME;
    G.baseline = 1;
    G.pl[sPeer].caps = -1;
    G.pl[sPeer].info.valid = 1;
    G.pl[sPeer].info.seq = SEQ_GAME;
    C.pick = pick;
    C.pickVersion = 1;
    sResumeMerge = 0;
    sHostWorld = 0;
    sRelFrom = 0;
    file(me == 1 ? host : guest, story);
    if (me == 2 && (guest == G_WORLD || guest == G_OTHER)) {
        sHostWorld = 1;
        C.took = guest == G_WORLD;
    }
    W.session = 77;
#ifndef BEFORE_RULE
    snprintf(sWorldRoom, sizeof(sWorldRoom), "%s", guest == G_WORLD ? "7K3Q-RXYM" : "AAAA-AAAA");
#endif
    readProgress(&G.shadow);
    memset(sOut, 0, sizeof(sOut));
    sOutAll = 0;
    if (me == 1 && guest == G_WORLD) { /* (that guest's game says what it holds: worldHello) */
        uint8_t m[16];
        const uint32_t rev = 5, session = W.session;
        memset(m, 0, sizeof(m));
        memcpy(m, &rev, 4);
        memcpy(m + 12, &session, 4);
        ssOnRel(sPeer, SS_R_WHAVE, m, sizeof(m));
        memset(sOut, 0, sizeof(sOut));
    }
}

static unsigned progressOuts(void) {
    unsigned n = 0;
    int t;
    for (t = SS_R_SNAPSHOT; t <= SS_R_COUNTS_ABS; t++) {
        n += sOut[t];
    }
    return n;
}

static void change(int type, int f) {
    uint8_t m[10];
    const uint32_t set = 1u << (f % 32), clr = 0;
    memset(m, 0, sizeof(m));
    m[0] = (uint8_t)(f / 32);
    memcpy(m + 2, &set, 4);
    memcpy(m + 6, &clr, 4);
    ssOnRel(sPeer, type, m, sizeof(m));
}

/* this side sends: at the session's start, a change made here, the counts. 1 it does, 0 nothing of it */
static int out(int me, int pick, int guest, int host) {
    int whole, part;
    room(me, pick, guest, host, STORY_MINE);
    sendSnapshot(sPeer);
    whole = sOut[SS_R_SNAPSHOT] != 0;
    memset(sOut, 0, sizeof(sOut));
    gp->gswf[FLAG_MINE / 32] |= 1u << (FLAG_MINE % 32);
    sPouch.coins = 40;
    sendDiffs();
    sCountsAbs = 1;
    sendCountsAbs();
    part = progressOuts() != 0;
    CHECK(whole == part, "its whole progress %s, a change made in it %s", whole ? "is sent" : "isn't", part ? "is" : "isn't");
    return whole || part;
}

/* this side takes: the other's whole progress, then a change of theirs. 1 it does, 0 nothing is changed here */
static int in(int me, int pick, int guest, int host) {
    int story, level, whole, part;
    room(me, pick, guest, host, STORY_MINE);
    story = gp->gsw0;
    level = sPouch.level;
    theirs(me == 1 ? guest : host, STORY_THEIRS);
    ssOnRel(sPeer, SS_R_SNAPSHOT, (const uint8_t*)&sTheirs, sizeof(sTheirs));
    whole = flag(FLAG_THEIRS);
    change(SS_R_GSWF, FLAG_CHANGE);
    part = flag(FLAG_CHANGE);
    CHECK(whole == part, "their whole progress %s, a change of theirs %s", whole ? "is taken" : "isn't", part ? "is" : "isn't");
    if (!whole) {
        CHECK(gp->gsw0 == story && sPouch.level == level, "story %d -> %d, level %d -> %d", story, gp->gsw0, level,
              sPouch.level);
        CHECK(sOut[SS_R_GSWF] == 0, "their change is said back or passed on");
    }
    return whole || part;
}

static void cells(void) {
    static char name[256];
    size_t p, c;
    for (p = 0; p < sizeof(kPicks) / sizeof(kPicks[0]); p++) {
        for (c = 0; c < sizeof(kCells) / sizeof(kCells[0]); c++) {
            const int g = kCells[c].guest, h = kCells[c].host;
            const int want = kPicks[p].kind == OWN ? kCells[c].own : kCells[c].party;
            int me;
            for (me = 1; me <= 2; me++) {
                snprintf(name, sizeof(name), "%s, the host in %s, the guest in %s, the %s's game", kPicks[p].name,
                         kGames[h], kGames[g], me == 1 ? "host" : "guest");
                sCell = name;
                if (sVerbose) {
                    printf("%s\n", name);
                }
                if (kPicks[p].kind != TOGETHER) {
                    const int pick = kPicks[p].pick, sent = out(me, pick, g, h), taken = in(me, pick, g, h);
                    const int title = me == 1 ? g == G_TITLE : h == G_TITLE;
                    CHECK((sent && in(3 - me, pick, g, h)) == want, "its progress %s the other's file",
                          want ? "doesn't come into" : "comes into");
                    /* (a 0.7.1 game asks nothing, neither as it sends nor as it takes: a 1.0 one keeps both files right
                       alone in a party game, and its own from the title's file. Not known here: a 0.7.1 host that plays
                       a chapter again in the world a guest has a copy of) */
                    if (!want && !(g == G_WORLD && h == G_REPLAY)) {
                        CHECK((kPicks[p].kind == OWN && !title) || !taken, "it takes what a 0.7.1 game sends");
                        CHECK(kPicks[p].kind == OWN || !sent, "it sends into a 0.7.1 game's file");
                    }
                } else if (me == 1) {
                    /* (the host's world: a guest's progress is never in it) */
                    CHECK(!in(me, kPicks[p].pick, g, h), "a guest's progress is taken into the host's world");
                } else {
                    room(me, kPicks[p].pick, g, h, STORY_MINE);
                    if (g == G_WORLD) {
                        W.have = 1;
                        sendSnapshot(1);
                        gp->gswf[FLAG_MINE / 32] |= 1u << (FLAG_MINE % 32);
                        sendDiffs();
                        CHECK(progressOuts() == 0, "a guest's progress is sent");
                        W.have = 0;
                    }
                    /* (the host's world is taken: the game never saved over the guest's file from then on) */
                    theirs(h, STORY_THEIRS);
                    ssOnRel(1, SS_R_SNAPSHOT, (const uint8_t*)&sTheirs, sizeof(sTheirs));
                    CHECK(flag(FLAG_THEIRS) && sHostWorld, "the host's world isn't taken, or is still this player's own");
                }
            }
        }
    }
}

/* ---- what the picks do as they change ---- */

static void heard(int pick, int version) {
    CoopMsg m;
    memset(&m, 0, sizeof(m));
    m.kind = C_PICK;
    m.v[0] = pick;
    m.v[3] = version;
    ssOnRel(1, SS_R_COOP, (const uint8_t*)&m, sizeof(m));
}

static void changes(void) {
    int f;
    /* a party game over in a room where each plays their own game: the files, apart meanwhile, made one again */
    sCell = "own games, a quiz, own games again (the host)";
    room(1, -1, G_FILE, G_FILE, STORY_MINE);
    portStateSyncPickSet(13, 0, 0);
    CHECK(progressOuts() == 0, "the quiz's pick sends the host's progress");
    portStateSyncPickSet(-1, 0, 0);
    resumeMergeFrame();
    CHECK(sOut[SS_R_SNAPSHOT] == 1, "the host's whole progress isn't sent after the quiz (%u)", sOut[SS_R_SNAPSHOT]);
    sCell = "own games, a quiz, own games again (a guest)";
    room(2, -1, G_FILE, G_FILE, STORY_MINE);
    heard(13, 2);
    heard(-1, 3);
    resumeMergeFrame();
    CHECK(sOut[SS_R_SNAPSHOT] == 1, "the guest's whole progress isn't sent after the quiz (%u)", sOut[SS_R_SNAPSHOT]);
    /* the adventure over and a quiz begun: a guest that had not taken the world yet keeps its file */
    sCell = "the adventure, then a quiz (the host)";
    room(1, 1, G_FILE, G_FILE, STORY_MINE);
    portStateSyncPickSet(13, 0, 0);
    CHECK(progressOuts() == 0, "the host's progress is sent to a guest in its own file");
#ifndef BEFORE_RULE
    /* a guest just in the room waits for the word of what is played */
    for (f = 0; f < 3; f++) {
        static const int kPick[] = {13, -1, 1};
        sCell = f == 0 ? "a guest comes in during a quiz" : f == 1 ? "a guest comes into own games" : "into the adventure";
        room(2, 0, G_FILE, G_FILE, STORY_MINE);
        C.pickVersion = 0;
        ssOnSession(1, 1);
        CHECK(progressOuts() == 0, "its progress goes before it knows what the room plays");
        heard(kPick[f], 1);
        joinProgressFrame();
        CHECK(f == 2 || sOut[SS_R_SNAPSHOT] == (f == 1), "its whole progress is sent %u times", sOut[SS_R_SNAPSHOT]);
    }
    /* that guest's game ended and came again: what it held says nothing any more */
    sCell = "the guest with the host's world starts its game again in a quiz";
    room(1, 13, G_WORLD, G_FILE, STORY_MINE);
    CHECK(progressCrosses(2), "the host's world isn't shared with who holds it");
    ssOnSession(2, 1);
    CHECK(!progressCrosses(2), "its own file is taken for the host's world");
    sCell = "the guest with the host's world goes to its files in a quiz";
    room(1, 13, G_WORLD, G_FILE, STORY_MINE);
    G.pl[2].info.seq = SEQ_LOAD;
    worldHoldsFrame();
    CHECK(!progressCrosses(2), "its next file is taken for the host's world");
#endif
    /* a watcher's own file: never written over, whatever is watched */
    sCell = "a watcher in its own file, a quiz";
    room(2, 13, G_FILE, G_FILE, STORY_MINE);
    G.watch = 1;
    theirs(G_FILE, STORY_THEIRS);
    ssOnRel(1, SS_R_SNAPSHOT, (const uint8_t*)&sTheirs, sizeof(sTheirs));
    CHECK(!flag(FLAG_THEIRS), "the host's progress is in it");
    sCell = "a watcher in its own file, each their own game";
    room(2, -1, G_FILE, G_FILE, STORY_MINE);
    G.watch = 1;
    ssOnRel(1, SS_R_SNAPSHOT, (const uint8_t*)&sTheirs, sizeof(sTheirs));
    CHECK(flag(FLAG_THEIRS) && sHostWorld, "what it shows of the host's isn't a copy (taken %d, a copy %d)",
          flag(FLAG_THEIRS), sHostWorld);
    /* a chapter played again never goes online */
    sCell = "a chapter played again";
    room(1, -1, G_FILE, G_REPLAY, STORY_MINE);
    CHECK(portStateSyncSoloOnly() != NULL, "the room takes it");
}

#ifndef BEFORE_RULE
/* a 0.7.1 friend from the title in a room where each plays their own game: what they play is the title's file for as long
   as they play it, however it looks by then. n: the bytes sent of it (an older game's has no word of whose file it is) */
static uint8_t sWire[sizeof(Progress) + sizeof(OwnTail) + 4];
static void whole(size_t n) {
    memcpy(sWire, &sTheirs, sizeof(sTheirs));
    memcpy(sWire + sizeof(sTheirs), "OWN1", 4);
    memcpy(sWire + sizeof(Progress) + sizeof(OwnTail), "FILE", 4);
    ssOnRel(sPeer, SS_R_SNAPSHOT, sWire, n);
}
#define OLD_WHOLE (sizeof(Progress) + sizeof(OwnTail))

/* nothing of theirs is in this file, nor goes to them, whole or changed */
static void apart(const char* when, int story, int level, unsigned powers) {
    const int had = flag(FLAG_CHANGE);
    change(SS_R_GSWF, FLAG_CHANGE);
    CHECK(gp->gsw0 == story && sPouch.level == level && sPouch.starPowersObtained == powers && !flag(FLAG_THEIRS) &&
              flag(FLAG_CHANGE) == had, "%s: story %d, level %d, Star Powers %02x, their flags %d %d", when, gp->gsw0,
          sPouch.level, sPouch.starPowersObtained, flag(FLAG_THEIRS), flag(FLAG_CHANGE));
    CHECK(!progressCrosses(sPeer), "%s: progress crosses", when);
}

static void at(int seq) {
    G.pl[sPeer].info.seq = seq;
    worldHoldsFrame();
}

/* the Crystal Stars whose Star Powers those are, among their key items */
static void stars(unsigned powers) {
    int i;
    for (i = 1; i <= 7; i++) {
        sTheirs.count[L_KEY][ITEM_DIAMOND_STAR + i - 1] = (uint8_t)(powers >> i & 1);
    }
}

static void older(void) {
    static const struct {
        const char* host;
        int story, level, powers;
    } kHosts[] = {{"early", 200, 3, 0x03}, {"level 18, five Star Powers", 330, 18, 0x1F},
                  {"in the last chapter, all of them", 398, 24, 0xFF}};
    static char name[160];
    size_t h;
    int k;
    for (h = 0; h < sizeof(kHosts) / sizeof(kHosts[0]); h++) {
        const int story = kHosts[h].story, level = kHosts[h].level, powers = kHosts[h].powers;
        for (k = 0; k < 6; k++) {
            /* what their link did, and whether their first whole progress already had the host's in it */
            static const char* const kLink[] = {"resumed", "numbered anew", "resumed, a chapter played again in it",
                                                "never seen without the host's progress in it",
                                                "resumed, Trick practice's warp to the first dragon in it",
                                                "resumed, a warp before the host's progress came"};
            snprintf(name, sizeof(name), "a 0.7.1 friend from the title, the host's file %s, the link %s", kHosts[h].host,
                     kLink[k]);
            sCell = name;
            room(1, -1, G_TITLE, G_FILE, story);
            sPouch.level = (s16)level;
            sPouch.starPowersObtained = (u16)powers;
            readProgress(&G.shadow);
            theirs(G_TITLE, 0);
            if (k != 3) {
                whole(OLD_WHOLE);
                apart("the title's file as it begins", story, level, (unsigned)powers);
                ssOnSession(2, k == 1);
            }
            sTheirs.stats.level = (int16_t)(level > 15 ? level : 16); /* (played on, the host's made one with it) */
            sTheirs.stats.baseMaxHP = 35;
            sTheirs.stats.starPowers |= (uint16_t)powers;
            if (k == 2) {
                sTheirs.gswf[5668 / 32] |= 1u << (5668 % 32); /* (chapter 2 again, as 0.7.1 marks it: 5667-5670) */
                sTheirs.gsw0 = 60;
                sTheirs.stats.starPowers = 0x01;
                sTheirs.stats.level = 4;
            }
            if (k == 4) { /* (0.7.1's: the story's word alone, no mark of it) */
                sTheirs.gsw0 = STORY_WARP;
                stars((unsigned)powers);
            }
            if (k == 5) {
                theirs(G_TITLE, 0);
                sTheirs.gsw0 = STORY_WARP;
            }
            whole(OLD_WHOLE);
            apart("played on", story, level, (unsigned)powers);
            sResumeMerge = 0;
        }
    }
    /* off to their own file: by their title, whatever comes first of the two words; or their game started again */
    sCell = "a 0.7.1 friend, the title's file, then their own";
    room(1, -1, G_TITLE, G_FILE, STORY_MINE);
    theirs(G_TITLE, 0);
    whole(OLD_WHOLE);
    at(SEQ_TITLE); /* (the word of it later than the progress: they are in the title's file by now) */
    apart("a late word of their title", STORY_MINE, 3, 0);
    at(SEQ_GAME);
    theirs(G_FILE, STORY_THEIRS);
    whole(OLD_WHOLE);
    CHECK(flag(FLAG_THEIRS) && progressCrosses(2), "their own file isn't shared after the title's");
    sCell = "a 0.7.1 friend, the title's file, then their own while the link was down";
    room(1, -1, G_TITLE, G_FILE, STORY_MINE);
    theirs(G_TITLE, 0);
    whole(OLD_WHOLE);
    ssOnSession(2, 0);
    theirs(G_FILE, STORY_THEIRS);
    whole(OLD_WHOLE);
    CHECK(flag(FLAG_THEIRS) && progressCrosses(2), "their own file isn't shared after the title's");
    /* ... a finished one with everything in it, the whole Tattle Log too */
    sCell = "a 0.7.1 friend, the title's file, then their own of 100% while the link was down";
    room(1, -1, G_TITLE, G_FILE, STORY_MINE);
    theirs(G_TITLE, 0);
    whole(OLD_WHOLE);
    ssOnSession(2, 0);
    sTheirs.gsw0 = STORY_STG9_02_RETURN_TO_ROGUEPORT;
    sTheirs.stats.starPowers = 0xFF;
    stars(0xFF);
    whole(OLD_WHOLE);
    CHECK(flag(FLAG_THEIRS) && progressCrosses(2), "their own file isn't shared after the title's");
    /* the title's file warped before it was ever seen here, or begun anew from the title and warped */
    for (k = 0; k < 2; k++) {
        sCell = k == 0 ? "a 0.7.1 friend who comes in after a warp in the title's file"
                       : "a 0.7.1 friend, the title's file twice, the second warped";
        room(1, -1, G_TITLE, G_FILE, STORY_MINE);
        theirs(G_TITLE, 0);
        if (k == 1) {
            whole(OLD_WHOLE);
            at(SEQ_TITLE);
            at(SEQ_GAME);
            ssOnSession(2, 0);
        }
        sTheirs.gsw0 = STORY_WARP;
        whole(OLD_WHOLE);
        apart("its first whole progress", STORY_MINE, 3, 0);
        sTheirs.count[L_KEY][ITEM_DIAMOND_STAR] = 1; /* (played on from there) */
        sTheirs.gsw0 = STORY_WARP + 4;
        whole(OLD_WHOLE);
        apart("played on", STORY_MINE, 3, 0);
    }
    /* a player's own New Game+, the Tattle Log kept: every partner by now, the Star Powers of the stars it has */
    sCell = "a 0.7.1 friend's New Game+ with the whole Tattle Log";
    room(1, -1, G_FILE, G_FILE, STORY_MINE);
    theirs(G_TITLE, 0);
    sTheirs.gsw0 = 330;
    sTheirs.stats.level = 25;
    sTheirs.stats.starPowers = 0x1F;
    stars(0x1F);
    whole(OLD_WHOLE);
    CHECK(flag(FLAG_THEIRS) && progressCrosses(2), "it isn't shared");
    sCell = "a 0.7.1 friend, the title's file, their game started again, their own";
    room(1, -1, G_TITLE, G_FILE, STORY_MINE);
    theirs(G_TITLE, 0);
    whole(OLD_WHOLE);
    sRun++;
    ssOnSession(2, 1);
    CHECK(sOut[SS_R_SNAPSHOT] == 1, "the host's progress isn't sent to the new game");
    theirs(G_FILE, STORY_THEIRS);
    whole(OLD_WHOLE);
    CHECK(flag(FLAG_THEIRS) && progressCrosses(2), "their own file isn't shared");
    /* their own file's progress comes in the host's battle and waits, the title's file after it is the one they play */
    sCell = "a 0.7.1 friend's own file while the host fights, then the title's";
    room(1, -1, G_FILE, G_FILE, STORY_MINE);
    gp->inBattle = 1;
    theirs(G_FILE, STORY_THEIRS);
    whole(OLD_WHOLE);
    at(SEQ_TITLE);
    at(SEQ_GAME);
    theirs(G_TITLE, 0);
    whole(OLD_WHOLE);
    gp->inBattle = 0;
    flushDeferred();
    CHECK(!progressCrosses(2) && gp->gsw0 != STORY_STG9_END_ROGUEPORT, "after the battle progress crosses, story %d", gp->gsw0);
    /* the host's world taken over it: that is what they hold now, in every room after */
    sCell = "a 0.7.1 friend from the title while a raid runs, then the adventure, then each their own game";
    room(1, 11, G_TITLE, G_FILE, STORY_MINE);
    theirs(G_TITLE, 0);
    whole(OLD_WHOLE);
    apart("the raid", STORY_MINE, 3, 0);
    portStateSyncPickSet(1, 0, 0);
    worldSnapshot(2);
    portStateSyncPickSet(-1, 0, 0);
    CHECK(progressCrosses(2), "nothing is shared with a friend who holds the host's world");
    /* a 1.0 game says whose file it is: one that was put at the story table's last step is a player's own */
    sCell = "a 1.0 friend's own file at the story's last step";
    room(1, -1, G_FILE, G_FILE, STORY_MINE);
    theirs(G_FILE, STORY_STG9_END_ROGUEPORT);
    whole(sizeof(sWire));
    CHECK(flag(FLAG_THEIRS) && progressCrosses(2), "it isn't shared");
    /* (and what this game sends says so, in the place an older one doesn't read) */
    sCell = "this game's whole progress";
    room(1, -1, G_FILE, G_FILE, STORY_MINE);
    sSentN = 0;
    sendSnapshot(2);
    CHECK(sSentN == sizeof(sWire) && !memcmp(sSent + OLD_WHOLE, "FILE", 4), "%u bytes, no word on whose file it is",
          (unsigned)sSentN);
    /* a watcher who came in from the title: what it watches is shown in the title's file */
    sCell = "a watcher in the title's file, each their own game";
    room(2, -1, G_TITLE, G_FILE, STORY_MINE);
    G.watch = 1;
    theirs(G_FILE, STORY_THEIRS);
    whole(OLD_WHOLE);
    change(SS_R_GSWF, FLAG_CHANGE);
    CHECK(flag(FLAG_THEIRS) && flag(FLAG_CHANGE) && sHostWorld, "the host's progress isn't in it (%d %d, a copy %d)",
          flag(FLAG_THEIRS), flag(FLAG_CHANGE), sHostWorld);
    sendDiffs();
    CHECK(progressOuts() == 0, "a watcher sends progress");
}
#endif

/* The evening's Bingo is over as a pick in the moment it begins: a player who comes in later is told of its card, once,
   and the room's pick stays; one there from the start isn't told again, and a 0.7.1 game, for which it would be the room's
   pick, never */
#ifndef BEFORE_RULE
static void bingoLate(void) {
    static CoopMsg said[8];
    int a = 0, b = 0, k, n;
    unsigned version = 0;
    for (k = 0; k < 3; k++) {
        static const char* const kWho[] = {"a player there as it began", "a player who comes in later",
                                           "a 0.7.1 player who comes in later"};
        sCell = kWho[k];
        room(1, -1, G_FILE, G_FILE, STORY_MINE);
        G.pl[2].caps = k == 2 ? PLAYER_CAP_LIGHT | PLAYER_CAP_DR | PLAYER_CAP_RANKS | PLAYER_CAP_ARENAS : -1;
        sGone = k != 0;
        portStateSyncPickSet(PORT_PICK_BINGO, 1234, 1);
        portStateSyncPickSet(-1, 0, 0);
        sGone = sPicksN = 0;
        if (k != 0) {
            ssOnSession(2, 1);
        }
        for (n = 0; n < 5; n++) {
            coopSeatsFrame();
        }
        for (n = a = 0; n < sPicksN; n++) {
            a += sPicks[n].v[0] == PORT_PICK_BINGO;
        }
        CHECK(a == (k == 1), "the card is told %d times", a);
        if (k == 1) {
            memcpy(said, sPicks, sizeof(said));
            b = sPicksN;
        }
    }
    sCell = "the player who came in later";
    room(2, 0, G_FILE, G_FILE, STORY_MINE);
    C.pickVersion = 0;
    C.pickQN = 0;
    for (n = 0; n < b; n++) {
        ssOnRel(1, SS_R_COOP, (const uint8_t*)&said[n], sizeof(said[n]));
    }
    CHECK(C.pick == -1, "the room's pick is %d here", C.pick);
    for (n = k = 0; n < 6; n++) {
        const int pick = portStateSyncPick(&a, &b, &version);
        k += pick == PORT_PICK_BINGO && a == 1234 && b == (1 | PORT_PICK_LATE);
        a = pick;
    }
    CHECK(k == 1 && a == -1, "%d cards to follow, then pick %d", k, a);
}
#endif

/* A 0.7.1 friend, each in their own game: what the two tables of what is shared don't agree on. By hand, not by the
   table: the words and flags of a file that 0.7.1 doesn't know (what the file was given, once), which it would take from
   this file for its own. None is sent; and those its own file has, from when 1.0 played it, are in its digests */
#ifndef BEFORE_RULE
static const struct {
    int from, to;
} kNewWords[] = {{150, 288}, {310, 448}, {1697, 1699}}, kNewFlags[] = {{6485, 6499}, {6586, 6599}, {8132, 8147}};

static int newOf(const Progress* r) {
    unsigned i;
    int k, n = 0;
    for (i = 0; i < sizeof(kNewWords) / sizeof(kNewWords[0]); i++) {
        for (k = kNewWords[i].from; k <= kNewWords[i].to; k++) {
            n += r->gsw[k] != 0;
        }
    }
    for (i = 0; i < sizeof(kNewFlags) / sizeof(kNewFlags[0]); i++) {
        for (k = kNewFlags[i].from; k <= kNewFlags[i].to; k++) {
            n += r->gswf[k / 32] >> (k % 32) & 1;
        }
    }
    return n;
}

/* a whole progress's story hash as 0.7.1 makes it: with its own of those in it (statesync_pc.c digest) */
static unsigned long long hash071(const Progress* r) {
    static Progress t;
    unsigned i;
    int k;
    t = *r;
    for (k = 0; k < 0x800; k++) {
        int known = 1;
        for (i = 0; i < sizeof(kNewWords) / sizeof(kNewWords[0]); i++) {
            known &= k < kNewWords[i].from || k > kNewWords[i].to;
        }
        t.gsw[k] = known && ownWord(k) ? 0 : t.gsw[k];
    }
    for (k = 0; k < 0x2000; k++) {
        int known = 1;
        for (i = 0; i < sizeof(kNewFlags) / sizeof(kNewFlags[0]); i++) {
            known &= k < kNewFlags[i].from || k > kNewFlags[i].to;
        }
        if (known && !(sharedFlagBits(k / 32) >> (k % 32) & 1)) {
            t.gswf[k / 32] &= ~(1u << (k % 32));
        }
    }
    return fnv(t.gsw, sizeof(t.gsw), fnv(t.gswf, sizeof(t.gswf), fnv(&t.gsw0, 4, 0xCBF29CE484222325ull)));
}

static void given(Progress* r) {
    r->gsw[1697] = 3;
    r->gsw[1699] = 1;
    r->gsw[200] = 1;
    r->gswf[6590 / 32] |= 1u << (6590 % 32);
    r->gswf[8133 / 32] |= 1u << (8133 % 32);
}

static void newMarks(void) {
    static Progress t;
    DigestMsg d;
    sCell = "a file that was given things, to a 0.7.1 friend";
    room(1, -1, G_FILE, G_FILE, STORY_MINE);
    readProgress(&t);
    given(&t);
    memcpy(gp->gsw, t.gsw, sizeof(t.gsw));
    memcpy(gp->gswf, t.gswf, sizeof(t.gswf));
    CHECK(newOf(&t) == 5, "%d there", newOf(&t));
    sendSnapshot(2);
    CHECK(newOf((const Progress*)sSent) == 0, "%d of them are sent: the friend's file counts as given", newOf((const Progress*)sSent));
    readProgress(&t);
    CHECK(newOf(&t) == 5, "%d left in this file after it", newOf(&t));
    /* the friend's own file has some, from when 1.0 played it */
    sCell = "a 0.7.1 friend whose file was given things in 1.0";
    theirs(G_FILE, STORY_THEIRS);
    given(&sTheirs);
    sTheirs.gsw[1697] = 7;
    whole(OLD_WHOLE);
    readProgress(&t);
    CHECK(t.gsw[1697] == 3 && newOf(&t) == 5, "this file has theirs");
    memcpy(t.gsw + 1697, sTheirs.gsw + 1697, 3); /* (the two made one, but for those) */
    digestAll(&G.scratch, &d, 0);
    readProgress(&G.scratch);
    digestAll(&G.scratch, &d, 2);
    CHECK(d.story == hash071(&t), "the two digests never agree: made one again every ten seconds");
}

/* A 0.7.1 friend's Chapter select, which its game says nothing of: the chapter's flags cleared, its story back at the
   chapter's start, other items: changes as any. Then the finished file put back. (Its order: flags, words, story, items) */
static int sThird; /* (it is another guest's, which the host passes on) */
static void old(int type, const void* p, size_t n) {
    static uint8_t m[2 + sizeof(sWire)];
    if (sThird) {
        m[0] = 3;
        m[1] = (uint8_t)type;
        memcpy(m + 2, p, n);
        ssOnRel(1, SS_R_FWD, m, n + 2);
        return;
    }
    sPeer == 1 || sPeer == 2 ? ssOnRel(sPeer, type, (const uint8_t*)p, n) : (void)0;
}

static void chapterFlags(int set) {
    uint8_t m[14 * 10];
    int w, n = 0;
    for (w = 47; w < 60; w++, n += 10) { /* (within chapter 1's: 1475 to 1924) */
        const uint16_t at = (uint16_t)w;
        const uint32_t all = 0xFFFFFFFFu, none = 0;
        memcpy(m + n, &at, 2);
        memcpy(m + n + 2, set ? &all : &none, 4);
        memcpy(m + n + 6, set ? &none : &all, 4);
    }
    old(SS_R_GSWF, m, (size_t)n);
}

static int chapterHas(void) {
    int w, n = 0;
    for (w = 47; w < 60; w++) {
        n += gp->gswf[w] == 0xFFFFFFFFu;
    }
    return n;
}

static void oldReplay(void) {
    static char name[128];
    static const uint8_t kThree[4] = {L_HELD, 0x80, 0, 3}; /* (three more of item 128) */
    int me, k;
    for (me = 1; me <= 2; me++) {
        for (k = 0; k < 2; k++) {
            int32_t story = 60;
            int w, i, items = 0;
            snprintf(name, sizeof(name), "a 0.7.1 %s plays chapter 1 again%s", me == 1 ? "guest" : "host",
                     k ? ", begun before this game came" : "");
            sCell = name;
            room(me, -1, G_FILE, G_FILE, STORY_STG9_02_RETURN_TO_ROGUEPORT);
            for (w = 47; w < 60; w++) {
                gp->gswf[w] = 0xFFFFFFFFu;
            }
            readProgress(&G.shadow);
            theirs(G_FILE, k ? story : STORY_STG9_02_RETURN_TO_ROGUEPORT);
            for (w = 47; w < 60 && !k; w++) {
                sTheirs.gswf[w] = 0xFFFFFFFFu;
            }
            if (k) {
                sTheirs.gswf[5667 / 32] |= 1u << (5667 % 32); /* (chapter 1, its mark in the save) */
            }
            whole(OLD_WHOLE);
            CHECK(flag(FLAG_THEIRS) == !k, "their whole progress is %staken", k ? "" : "not ");
            if (!k) {
                chapterFlags(0);
                old(SS_R_GSW0, &story, 4);
            }
            CHECK(chapterHas() == 13, "%d of 13 words of this player's own chapter 1 are left", chapterHas());
            CHECK(!progressCrosses(sPeer), "progress goes on crossing");
            change(SS_R_GSWF, FLAG_CHANGE);
            old(SS_R_ITEMS, kThree, sizeof(kThree));
            CHECK(!flag(FLAG_CHANGE), "a change made in it is taken");
            /* its end */
            chapterFlags(1);
            story = STORY_STG9_02_RETURN_TO_ROGUEPORT;
            old(SS_R_GSW0, &story, 4);
            old(SS_R_ITEMS, kThree, sizeof(kThree)); /* (their own items put back, which this file has already) */
            for (i = 0; i < MAX_HELD_ITEMS; i++) {
                items += sPouch.heldItems[i] == 128;
            }
            CHECK(items == 0, "%d items out of nothing", items);
            {
                DigestMsg d;
                memset(&d, 0, sizeof(d));
                old(SS_R_DIGEST, &d, sizeof(d));
            }
            CHECK(progressCrosses(sPeer), "over, and nothing is shared");
            CHECK(sResumeMerge >> sPeer & 1, "the two files aren't made one again");
            change(SS_R_GSWF, FLAG_CHANGE);
            CHECK(flag(FLAG_CHANGE), "over, and a change isn't taken");
        }
    }
    /* another guest's, whose digests stay with the host: shared again some seconds after its end */
    sCell = "a 0.7.1 player plays chapter 1 again, seen by another guest";
    {
        int32_t story = 60;
        const uint32_t bit[2] = {1u << (FLAG_CHANGE % 32), 0};
        const uint16_t word = FLAG_CHANGE / 32;
        uint8_t m[10];
        int w;
        memcpy(m, &word, 2);
        memcpy(m + 2, bit, 8);
        room(2, -1, G_FILE, G_FILE, STORY_STG9_02_RETURN_TO_ROGUEPORT);
        G.pl[3].caps = -1;
        G.pl[3].info.valid = G.pl[3].rosterIn = 1;
        for (w = 47; w < 60; w++) {
            gp->gswf[w] = 0xFFFFFFFFu;
        }
        theirs(G_FILE, STORY_STG9_02_RETURN_TO_ROGUEPORT);
        sThird = 1;
        memcpy(sWire, &sTheirs, sizeof(sTheirs));
        old(SS_R_SNAPSHOT, sWire, OLD_WHOLE);
        CHECK(flag(FLAG_THEIRS), "their whole progress isn't taken");
        chapterFlags(0);
        old(SS_R_GSW0, &story, 4);
        chapterFlags(1);
        story = STORY_STG9_02_RETURN_TO_ROGUEPORT;
        old(SS_R_GSW0, &story, 4);
        old(SS_R_GSWF, m, sizeof(m));
        CHECK(!flag(FLAG_CHANGE) && chapterHas() == 13, "what is put back is taken (%d)", chapterHas());
        sNow += 10000;
        old(SS_R_GSWF, m, sizeof(m));
        CHECK(flag(FLAG_CHANGE), "ten seconds later a change isn't taken");
        sThird = 0;
    }
    sResumeMerge = 0;
    /* a 1.0 friend says when it plays one again: its changes are taken as they are */
    sCell = "a 1.0 friend's many flags";
    room(1, -1, G_FILE, G_FILE, STORY_MINE);
    theirs(G_FILE, STORY_THEIRS);
    whole(sizeof(sWire));
    chapterFlags(1);
    chapterFlags(0);
    CHECK(progressCrosses(2) && chapterHas() == 0, "they aren't taken");
}
#endif

/* the host's raid in a room where each plays their own game: it takes a guest from where they are only once they are free
   for it (raid_aurora.c asks as any mode's start does), for 20 seconds */
#ifndef BEFORE_RULE
static void raid(void) {
    const int32_t m[2] = {41, 2};
    int week = 0, players = 0, i, took = 0;
    sCell = "the host's raid, the guest in a house";
    room(2, -1, G_FILE, G_FILE, STORY_MINE);
    sNotices = 0;
    ssOnRel(1, M_RAID_START, (const uint8_t*)m, sizeof(m));
    for (i = 0; i < 60 * 25; i++) { /* (a frame each) */
        sNow += 16;
        took |= portStateSyncRaidTake(0, &week, &players);
    }
    CHECK(!took && sNotices == 1, "it is taken there (%d), or told %d times", took, sNotices);
    CHECK(!portStateSyncRaidTake(1, &week, &players), "it is taken 25 seconds later");
    sCell = "the host's raid, the guest out of the house after 5 seconds";
    ssOnRel(1, M_RAID_START, (const uint8_t*)m, sizeof(m));
    for (i = 0; i < 60 * 5; i++) {
        sNow += 16;
        took |= portStateSyncRaidTake(0, &week, &players);
    }
    CHECK(!took && portStateSyncRaidTake(1, &week, &players) && week == 41 && players == 2, "it isn't taken then");
    CHECK(!portStateSyncRaidTake(1, &week, &players), "it is taken twice");
}
#endif

static void frames(int n);
#if !defined(BEFORE_KINDS) && !defined(BEFORE_RAID_TOLD)
/* a raid already on as somebody comes into the room: who watches is told of it, once, so that their game has the raid's
   rules and its boss, and so is who plays along in the host's adventure (their game goes where the host's is), come in
   since, with a link that was gone before the fight or with a game that closed in it. So too where the host began it alone
   in its room. Not a player in their own game (they stay there), nor a watcher who heard it as it began, nor after it, nor
   a 0.7.1 watcher (their game loads the boss's room again for it, and loses the boss); and nobody while the host's fight
   isn't shared: they'd wait for its invitation in vain and fight one of their own */
static int sShared; /* this game's battle is a shared one */
int portStateSyncSharedBattle(void) {
    return sShared;
}
static void raidWatched(void) {
    enum { WATCH = 1, COOP = 2, THERE = 4, ALONE = 8, FOUGHT = 16, AGAIN = 32, OVER = 64, OLD = 128, FIGHT = 256, OPEN = 512, LOADS = 1024 };
    static const struct {
        const char* who;
        int how, told;
    } kRow[] = {
        {"a watcher comes into the host's raid", WATCH, 1},
        {"a friend comes into the host's raid", 0, 0},
        {"a watcher there as the raid began", WATCH | THERE, 0},
        {"a watcher comes in after the raid", WATCH | OVER, 0},
        {"a 0.7.1 watcher comes into the host's raid", WATCH | OLD, 0},
        {"a friend comes in to play along", COOP, 1},
        {"a friend playing along, whose link was gone before the fight", COOP | AGAIN, 1},
        {"a friend playing along, whose link was gone in the fight", COOP | AGAIN | FOUGHT, 0},
        {"a friend comes in to play along, the host alone as it began", COOP | ALONE, 1},
        {"a watcher comes in, the host alone as it began", WATCH | ALONE, 1},
        {"a friend playing along, whose game closed in the fight", COOP | FOUGHT, 1},
        {"a friend playing along, whose game closed in the fight and loads for half a minute", COOP | FOUGHT | LOADS, 1},
        {"a friend comes in to play along, the host in its shared fight", COOP | FIGHT | OPEN, 1},
        {"a friend comes in to play along, the host in a fight of its own", COOP | FIGHT, 0},
    };
    unsigned k;
    for (k = 0; k < sizeof(kRow) / sizeof(kRow[0]); k++) {
        const int how = kRow[k].how, said = !(how & ALONE);
        sCell = kRow[k].who;
        room(1, 1, G_FILE, G_FILE, STORY_MINE);
        memset(&sRaidOut, 0, sizeof(sRaidOut));
        G.pl[2].count = 1;
        G.pl[2].lastAt = sNow;
        G.sessEpoch[2] = 1; /* (in the room before) */
        G.pl[2].info.watch = (how & THERE) != 0;
        sGone = (how & ALONE) != 0;
        sRaidOn = 1;
        portStateSyncRaidSend(41, 2);
        CHECK((int)sOut[M_RAID_START & 0xFF] == said, "said %u times as it begins (test out of date?)", sOut[M_RAID_START & 0xFF]);
        frames(5);
        sGone = 0;
        sRaidOn = !(how & OVER);
        gp->inBattle = (how & FIGHT) != 0;
        sShared = (how & OPEN) != 0;
        if (!(how & THERE)) {
            if (how & FOUGHT) {
                G.pl[2].info.inBattle = 1;
                frames(1);
            }
            ssOnSession(2, !(how & AGAIN));
            frames(how & FOUGHT ? 3 : 0); /* (their first word comes later; the last is from the fight) */
            G.pl[2].count = 1;
            G.pl[2].info.watch = (how & WATCH) != 0;
            G.pl[2].info.coop = (how & COOP) != 0;
            G.pl[2].info.inBattle = 0;
            G.pl[2].caps = how & OLD ? PLAYER_CAP_RANKS : -1;
        }
        if (how & LOADS) {
            int i;
            G.pl[2].info.seq = SEQ_LOAD;
            for (i = 0; i < 1900; i++) {
                G.pl[2].lastAt = sNow;
                frames(1);
            }
            CHECK((int)sOut[M_RAID_START & 0xFF] == said, "the raid is said while it loads: their game keeps it for 20 s");
            G.pl[2].info.seq = SEQ_GAME;
        }
        G.pl[2].lastAt = sNow;
        frames(60);
        CHECK((int)sOut[M_RAID_START & 0xFF] == said + kRow[k].told, "the raid is said %u times", sOut[M_RAID_START & 0xFF]);
        gp->inBattle = 0;
        sShared = 0;
    }
}

/* the host's raid begins its fight once nobody is still on the way: a guest whose game loads the boss's room and says
   nothing for a while is on the way too. Not one whose link is gone or who stepped away, nor who only watches */
static void raidWaitsFor(void) {
    int k;
    for (k = 0; k < 7; k++) {
        static const char* const kWho[] = {"free in the room", "in another room", "without their keys yet",
                                           "loading a room, silent for 5 seconds", "their link gone", "watching, in another room",
                                           "their phone's app put away, their link kept"};
        static const int kAway[] = {0, 1, 1, 1, 0, 0, 0};
        sCell = kWho[k];
        room(1, 11, G_FILE, G_FILE, STORY_MINE);
        G.pl[2].count = 1;
        G.pl[2].lastAt = sNow - (k == 3 || k == 4 || k == 6 ? 5000 : 0);
        K.awayUntil[2] = k == 6 ? sNow + 600000 : 0;
        strcpy(G.pl[2].info.map, k == 1 || k == 5 ? "aaa_00" : gp->currentMapName);
        G.pl[2].info.keysOff = k == 2;
        G.pl[2].info.watch = k == 5;
        sGone = k == 4;
        CHECK(portStateSyncOthersAway() == kAway[k], "%d waited for", portStateSyncOthersAway());
    }
    sGone = 0;
}
#endif

/* ---- what is held while a mode runs, and the frame it is over ---- */

/* frames of this game's, as the game's loop runs them (src/driver/system.c) */
static void frames(int n) {
    while (n-- > 0) {
        sNow += 16;
        portStateSyncGameFrame();
        portStateSyncFrameEnd();
    }
}

/* a friend with a file of their own comes into the room while the fight or the raid is on. In the frame after it the
   room's pick is still the party game's: neither file gets the other's then, nor when the room goes back to the host's
   adventure, whose guest takes a copy; back to each in their own game the two are made one */
static void comesDuring(void) {
    static char name[128];
    int k;
    for (k = 0; k < 4; k++) {
        const int raid = k & 1, own = k >> 1;
        int story;
        snprintf(name, sizeof(name), "a friend comes in during the party's %s, back to %s", raid ? "raid" : "versus fight",
                 own ? "each their own game" : "the adventure");
        sCell = name;
        room(1, raid ? 11 : 10, G_FILE, G_FILE, STORY_MINE);
        story = gp->gsw0;
        theirs(G_FILE, STORY_THEIRS);
        *(raid ? &sRaidOn : &sVersusOn) = 1;
        frames(2);
        ssOnSession(2, 1);
        ssOnRel(2, SS_R_SNAPSHOT, (const uint8_t*)&sTheirs, sizeof(sTheirs));
        change(SS_R_GSWF, FLAG_CHANGE);
        frames(2);
        CHECK(progressOuts() == 0 && !flag(FLAG_THEIRS), "progress goes while it runs");
        sRaidOn = sVersusOn = 0;
        frames(1);
        CHECK(progressOuts() == 0, "the host's progress goes to their own file in the frame after (%u)", progressOuts());
        CHECK(gp->gsw0 == story && !flag(FLAG_THEIRS) && !flag(FLAG_CHANGE), "theirs is in the host's: story %d", gp->gsw0);
        portStateSyncPickSet(own ? -1 : 1, 0, 0);
        frames(3);
        CHECK((sOut[SS_R_SNAPSHOT] != 0) == own, "then the host's progress %s sent as a file's",
              sOut[SS_R_SNAPSHOT] ? "is" : "isn't");
        CHECK(gp->gsw0 == story && !flag(FLAG_THEIRS), "theirs, sent during the fight, is taken then: story %d", gp->gsw0);
    }
}

#define WEEK 2973
#ifdef BEFORE_PAID_COINS
#define PAID(pieces, coins) portStateSyncPaid(pieces)
#elif defined(BEFORE_PAID_WEEK)
#define PAID(pieces, coins) portStateSyncPaid(pieces, coins)
#else
#define PAID(pieces, coins) portStateSyncPaid(pieces, WEEK, coins)
#endif
static int sWeekTaken;
void portRaidWeekTaken(int week) { /* (raid_aurora.c: this file's piece of that week, then) */
    sWeekTaken = week == WEEK;
}

/* the week's Star Piece in a room where each plays their own game: a gain of this player's, for all. The others' counts
   come right after, as the host sends them */
static void paid(void) {
    int me;
    for (me = 1; me <= 2; me++) {
        static const int16_t kPay[3] = {0, 1, 0};
        int16_t abs[5] = {40, 10, 0};
        sCell = me == 1 ? "the raid won, the host's week open" : "the raid won, the guest's week open";
        room(me, -1, G_FILE, G_FILE, STORY_MINE);
        sPouch.coins = 40;
        sPouch.starPieceCount = 10;
        readProgress(&G.shadow);
        sRaidOn = 1;
        frames(2);
        sPouch.coins = 100; /* (raid_aurora.c finish: every player's game pays the coins) */
        sPouch.starPieceCount = 11;
#ifndef BEFORE_KINDS
        PAID(1, 0);
#endif
        sRaidOn = 0;
        memset(sOut, 0, sizeof(sOut));
        frames(1);
        CHECK(sOut[SS_R_COUNTS] == 1, "the piece is told %u times", sOut[SS_R_COUNTS]);
        CHECK(sOut[SS_R_COUNTS] == 0 || !memcmp(sCounts, kPay, sizeof(kPay)), "told as coins %+d, pieces %+d, Shines %+d",
              sCounts[0], sCounts[1], sCounts[2]);
        frames(5);
        CHECK(sOut[SS_R_COUNTS] <= 1, "it is told again and again (%u)", sOut[SS_R_COUNTS]);
        CHECK(sPouch.starPieceCount == 11 && sPouch.coins == 100, "%d pieces, %d coins here", sPouch.starPieceCount,
              sPouch.coins);
        if (me == 2) { /* (the host has it now: its counts say so) */
            const uint32_t seq = sAbsSeq + 1;
            abs[0] = 100;
            abs[1] = (int16_t)(10 + (sOut[SS_R_COUNTS] != 0));
            memcpy(abs + 3, &seq, 4);
            ssOnRel(1, SS_R_COUNTS_ABS, (const uint8_t*)abs, sizeof(abs));
            CHECK(sPouch.starPieceCount == 11, "the host's counts take it again: %d", sPouch.starPieceCount);
        }
    }
#ifndef BEFORE_KINDS
    {
        /* the host's fight never came and this guest won one of its own, while the host's was lost: the coins are paid here
           alone (raid_aurora.c: sOwnFight). A gain of this player's as well, and the host's counts have it */
        static const int16_t kPay[3] = {60, 0, 0};
        int16_t abs[5] = {40, 10, 0};
        uint32_t seq;
        sCell = "the raid fought apart, won by the guest alone";
        room(2, -1, G_FILE, G_FILE, STORY_MINE);
        sPouch.coins = 40;
        sPouch.starPieceCount = 10;
        readProgress(&G.shadow);
        sRaidOn = 1;
        frames(2);
        sPouch.coins = 100;
        PAID(0, 60);
        sRaidOn = 0;
        memset(sOut, 0, sizeof(sOut));
        frames(5);
        CHECK(sOut[SS_R_COUNTS] == 1 && !memcmp(sCounts, kPay, sizeof(kPay)), "told %u times, coins %+d, pieces %+d",
              sOut[SS_R_COUNTS], sCounts[0], sCounts[1]);
        abs[0] = (int16_t)(40 + (sOut[SS_R_COUNTS] != 0 ? sCounts[0] : 0));
        seq = sAbsSeq + 1;
        memcpy(abs + 3, &seq, 4);
        ssOnRel(1, SS_R_COUNTS_ABS, (const uint8_t*)abs, sizeof(abs));
        CHECK(sPouch.coins == 100, "the host's counts take them again: %d coins", sPouch.coins);
    }
    /* the link numbered anew in the raid: the whole progress owed since goes in the frame after it too, and has the piece
       in it; the piece itself first, or it is counted twice there */
    for (me = 1; me <= 2; me++) {
        sCell = me == 1 ? "the raid won, a new session in it, the host" : "the raid won, a new session in it, the guest";
        room(me, -1, G_FILE, G_FILE, STORY_MINE);
        sPouch.starPieceCount = 5;
        readProgress(&G.shadow);
        sPiecesThere = 5;
        sRaidOn = 1;
        frames(2);
        ssOnSession(sPeer, 1);
        G.baseline = 1; /* (theirs came too) */
        frames(2);
        sPouch.starPieceCount = 6;
        PAID(1, 0);
        sRaidOn = 0;
        memset(sOut, 0, sizeof(sOut));
        frames(120);
        CHECK(sOut[SS_R_SNAPSHOT] >= 1, "the whole progress isn't sent after it (test out of date?)");
        CHECK(sPiecesThere == 6, "the other has %d Star Pieces, not 6", sPiecesThere);
        sPiecesThere = -1;
    }
#endif
#ifndef BEFORE_KINDS
    /* in the host's adventure it is the host's file alone that is paid: a guest's copy of it was as well, and the host's
       world puts that right */
    for (me = 1; me <= 2; me++) {
        static uint8_t w[16 + sizeof(Progress)];
        sCell = me == 1 ? "the raid won in the adventure, the host" : "the raid won in the adventure, a guest";
        room(me, 1, me == 1 ? G_FILE : G_WORLD, G_FILE, STORY_MINE);
        sPouch.starPieceCount = 10;
        readProgress(&G.shadow);
        sRaidOn = 1;
        frames(2);
        sPouch.starPieceCount = 11;
        PAID(1, 0);
        sRaidOn = 0;
        memset(sOut, 0, sizeof(sOut));
        frames(5);
        if (me == 1) { /* (and what a guest's game says before it has the host's world again) */
            static const int16_t kPay[4] = {0, 1, 0, WEEK - 1};
            ssOnRel(2, SS_R_COUNTS, (const uint8_t*)kPay, sizeof(kPay));
            frames(3);
        }
        if (me == 2) {
            theirs(G_FILE, STORY_THEIRS);
            sTheirs.starPieces = 11;
            memcpy(w + 16, &sTheirs, sizeof(sTheirs));
            ssOnRel(1, SS_R_WSNAP, w, sizeof(w));
            frames(3);
        }
        CHECK(sPouch.starPieceCount == 11, "%d Star Pieces in the host's world", sPouch.starPieceCount);
    }
#endif
    /* a Lua party mode with each apart: what was found in the field in it isn't lost to the host's counts */
    sCell = "each their own game, a Lua party mode over";
    room(2, -1, G_FILE, G_FILE, STORY_MINE);
    sLuaOn = 1;
    frames(2);
    sPouch.starPieceCount = 1;
    gp->gswf[FLAG_MINE / 32] |= 1u << (FLAG_MINE % 32);
    sLuaOn = 0;
    memset(sOut, 0, sizeof(sOut));
    frames(1);
    CHECK(sOut[SS_R_SNAPSHOT] == 1, "the file isn't made one with the host's after it (%u)", sOut[SS_R_SNAPSHOT]);
}

#ifndef BEFORE_KINDS
/* ---- the week's Star Piece, two to four players ----
 * Each player's game is this source itself with a state of its own, what they say going from one to the other; a 0.7.1
 * player's is played by hand (it is given its piece as well and says nothing, adds what is said, and as the host says its
 * counts as they are). Every file has one piece more in the end if any game that can say it was given one, never two. */
#define SIM_MAX 4
typedef struct Side {
    __typeof__(G) g;
    __typeof__(C) c;
    __typeof__(W) w;
    GlobalWork st;
    PouchData pouch;
    Deferred *head, *tail;
    size_t bytes;
    unsigned merge, hostGen, absGen;
    int countsAbs, absAny, raid, taken;
    uint32_t absOut, absSeq;
    /* a 0.7.1 player's */
    int old, pieces, waitN;
    struct SimMsg* wait[64];
} Side;
typedef struct SimMsg {
    int from, to, type, at, gone;
    size_t n;
    uint8_t data[24];
} SimMsg;
static Side sSide[SIM_MAX + 2]; /* (0: nobody's, for the source's own words between two players' frames) */
static SimMsg sMsg[1024];
static int sMsgN, sSimFrame, sLate, sHeldLast;

static void simSay(int from, int to, int type, const void* p, size_t n) {
    if (sMsgN < 1024 && n <= sizeof(sMsg[0].data)) {
        SimMsg* m = &sMsg[sMsgN++];
        memset(m, 0, sizeof(*m));
        m->from = from;
        m->to = to;
        m->type = type;
        m->at = sSimFrame + sLate;
        m->n = n;
        memcpy(m->data, p, n);
    }
}

static void simSend(int to, int type, const void* p, size_t n) {
    int q;
    if (type != SS_R_COUNTS && type != SS_R_COUNTS_ABS && !(type == SS_R_FWD && ((const uint8_t*)p)[1] == SS_R_COUNTS)) {
        return;
    }
    for (q = 1; q <= sSim; q++) {
        if (ssNetLinked(q) && (to == SS_ALL || to == q)) {
            simSay(sMe, q, type, p, n);
        }
    }
}

static void simPump(void) {
    int i;
    for (i = 0; i < sMsgN; i++) {
        if (sMsg[i].to == sMe && !sMsg[i].gone && sMsg[i].at <= sSimFrame) {
            sMsg[i].gone = 1;
            ssOnRel(sMsg[i].from, sMsg[i].type, sMsg[i].data, sMsg[i].n);
        }
    }
}

static void simPut(Side* s) {
    memcpy(&s->g, &G, sizeof(G));
    memcpy(&s->c, &C, sizeof(C));
    memcpy(&s->w, &W, sizeof(W));
    s->st = sSt;
    s->pouch = sPouch;
    s->head = sDeferHead, s->tail = sDeferTail, s->bytes = sDeferBytes;
    s->merge = sResumeMerge, s->hostGen = sHostGen, s->absGen = sAbsGen;
    s->countsAbs = sCountsAbs, s->absAny = sAbsAny, s->absOut = sAbsOut, s->absSeq = sAbsSeq;
    s->taken = sWeekTaken;
}

static void simGet(const Side* s) {
    memcpy(&G, &s->g, sizeof(G));
    memcpy(&C, &s->c, sizeof(C));
    memcpy(&W, &s->w, sizeof(W));
    sSt = s->st;
    sPouch = s->pouch;
    sDeferHead = s->head, sDeferTail = s->tail, sDeferBytes = s->bytes;
    sResumeMerge = s->merge, sHostGen = s->hostGen, sAbsGen = s->absGen;
    sCountsAbs = s->countsAbs, sAbsAny = s->absAny, sAbsOut = s->absOut, sAbsSeq = s->absSeq;
    sWeekTaken = s->taken;
}

/* a frame of one game with the raid on or off (the source's word of the last frame's raid is one for all of them: set
   right by a game that is nobody's) */
static void simRun(int k, int raid) {
    const int was = sSide[k].raid;
    if (sHeldLast != was) {
        simGet(&sSide[0]);
        sMe = 0;
        sRaidOn = was;
        portStateSyncGameFrame();
        simPut(&sSide[0]);
    }
    simGet(&sSide[k]);
    sMe = k;
    sRaidOn = sHeldLast = sSide[k].raid = raid;
    portStateSyncGameFrame();
    portStateSyncFrameEnd();
    simPut(&sSide[k]);
}

static void oldTake(int k, const SimMsg* m) {
    Side* s = &sSide[k];
    const uint8_t* p = m->type == SS_R_FWD ? m->data + 2 : m->data;
    if (m->type == SS_R_COUNTS_ABS) {
        s->pieces = rd16(p + 2);
        return;
    }
    s->pieces += rd16(p + 2);
    if (k == 1) {
        uint8_t f[24];
        int q;
        f[0] = (uint8_t)m->from;
        f[1] = SS_R_COUNTS;
        memcpy(f + 2, m->data, m->n);
        for (q = 2; q <= sSim; q++) {
            if (q != m->from) {
                simSay(1, q, SS_R_FWD, f, m->n + 2);
            }
        }
        s->countsAbs = 1;
    }
}

static void oldRun(int k, int raid) {
    Side* s = &sSide[k];
    int i;
    s->raid = raid;
    for (i = 0; !raid && i < s->waitN; i++) {
        oldTake(k, s->wait[i]);
    }
    s->waitN = raid ? s->waitN : 0;
    for (i = 0; i < sMsgN; i++) {
        SimMsg* m = &sMsg[i];
        if (m->to == k && !m->gone && m->at <= sSimFrame) {
            m->gone = 1;
            if (raid && s->waitN < 64) {
                s->wait[s->waitN++] = m;
            } else {
                oldTake(k, m);
            }
        }
    }
    if (k == 1 && !raid && (s->countsAbs || sSimFrame % 300 == 0)) {
        uint8_t a[10] = {40, 0};
        s->absOut++;
        a[2] = (uint8_t)s->pieces;
        memcpy(a + 6, &s->absOut, 4);
        for (i = 2; i <= sSim; i++) {
            simSay(1, i, SS_R_COUNTS_ABS, a, sizeof(a));
        }
        s->countsAbs = 0;
    }
}

/* n players: open: whose week is open, old: whose game is 0.7.1 (bit k - 1: player k); ends: the frame each one's raid is
   over; twice: another raid in the same week, by whoever's week is open still */
static void weekRoom(int n, unsigned open, unsigned old, const int* ends, int late, int twice) {
    static char name[200];
    int k, round, want = 10;
    snprintf(name, sizeof(name), "the week's piece, %d players, open 0x%x, 0.7.1 0x%x, over at %d %d %d %d, %d frames away%s", n, open,
             old, ends[0], ends[1], ends[2], ends[3], late, twice ? ", twice" : "");
    sCell = name;
    sLate = late;
    sMsgN = 0;
    for (k = 0; k <= n; k++) {
        int p;
        room(k == 1 ? 1 : 2, -1, G_FILE, G_FILE, STORY_MINE);
        sMe = k;
        for (p = 1; p <= n; p++) {
            G.pl[p].caps = old >> (p - 1) & 1 ? PLAYER_CAP_RANKS : -1;
            G.pl[p].info.valid = p != k;
            G.pl[p].info.seq = SEQ_GAME;
        }
        G.frame = 5000;
        sPouch.coins = 40;
        sPouch.starPieceCount = 10;
        readProgress(&G.shadow);
        sCountsAbs = sWeekTaken = 0;
        sAbsAny = 0;
        sAbsOut = 0;
        memset(&sSide[k], 0, sizeof(sSide[k]));
        simPut(&sSide[k]);
        sSide[k].old = k >= 1 && (old >> (k - 1) & 1);
        sSide[k].pieces = 10;
        if (k >= 1 && (open >> (k - 1) & 1) && !(sSide[k].old && k > 1)) {
            want = 11; /* (a 0.7.1 guest says nothing of its own, and the host's counts are everyone's, as with 0.7.1) */
        }
    }
    sSim = n;
    sSimFrame = 5000;
    for (round = 0; round < 1 + twice; round++) {
        const int from = sSimFrame;
        int f;
        for (f = 0; f < 90 + 4 * 50; f++) {
            sSimFrame++;
            sNow += 16;
            if (f >= 90 && (f - 90) % 50 == 0) { /* (the quiet in between left out: on to the host's next counts) */
                sSimFrame += 300 - sSimFrame % 300 - 5;
            }
            for (k = 1; k <= n; k++) {
                Side* s = &sSide[k];
                const int raid = sSimFrame - from <= ends[k - 1];
                if (s->old) {
                    if (s->raid && !raid && (open >> (k - 1) & 1)) {
                        s->pieces++;
                        open &= ~(1u << (k - 1));
                    }
                    oldRun(k, raid);
                    continue;
                }
                if (s->raid && !raid && (open >> (k - 1) & 1)) { /* (raid_aurora.c finish, before the sync's frame) */
                    simGet(s);
                    sMe = k;
                    sRaidOn = 1;
                    sPouch.starPieceCount++;
                    PAID(1, 0);
                    open &= ~(1u << (k - 1));
                    simPut(s);
                }
                s->g.frame = (unsigned)sSimFrame - 1;
                simRun(k, raid);
                open &= sSide[k].taken ? ~(1u << (k - 1)) : ~0u;
            }
        }
        for (k = 1; k <= n; k++) {
            const int have = sSide[k].old ? sSide[k].pieces : sSide[k].pouch.starPieceCount;
            CHECK(have == want, "player %d has %d Star Pieces, not %d%s", k, have, want, round ? " after the second raid" : "");
        }
    }
    sSim = 0;
    for (k = 0; k <= n; k++) {
        simGet(&sSide[k]);
        deferClear();
        simPut(&sSide[k]);
    }
    if (sHeldLast) {
        simGet(&sSide[0]);
        sRaidOn = 0;
        portStateSyncGameFrame();
        sHeldLast = 0;
    }
}

static void weekPieces(void) {
    static const int kEnds[][4] = {{5, 5, 5, 5}, {5, 12, 25, 40}, {40, 12, 25, 5}, {12, 5, 40, 40}};
    static const int kLate[] = {1, 20};
    int n, e;
    for (n = 2; n <= 4; n++) {
        unsigned open, old;
        for (old = 0; old < 1u << n; old++) {
            for (open = 0; open < 1u << n; open++) {
                /* (two players: every order of the ends, near and far; more of them: one or two of these each) */
                for (e = 0; e < 8; e++) {
                    if (n == 2 || e == (int)((open + old) % 8) || (old < 2 && e == (int)((open + old + 5) % 8))) {
                        weekRoom(n, open, old, kEnds[e % 4], kLate[e / 4], e == 0);
                    }
                }
            }
        }
    }
}
#endif

/* ---- whose game reaches into whose (port/progress_share.h, PortShareKind) ---- */

/* two in the Pit of 100 Trials, each on a floor of their own */
static void floors(void) {
    static const struct {
        int pick, follows;
        const char* name;
    } kIn[] = {{-1, 0, "each their own game, both in the Pit"}, {13, 0, "a quiz, both in the Pit"},
               /* (the host is never taken to a guest's floor: a 0.7.1 guest's is their own file's, wherever they play. The
                  guests come along by the room, statesync_coop_pc.inc: online_floors_test.c) */
               {1, 0, "the adventure, both in the Pit"}};
    size_t i;
    for (i = 0; i < sizeof(kIn) / sizeof(kIn[0]); i++) {
        sCell = kIn[i].name;
        room(1, kIn[i].pick, G_FILE, G_FILE, STORY_MINE);
        strcpy(gp->currentMapName, "jon_00");
        G.pitFloor = 3;
        G.pl[2].lastAt = sNow;
        strcpy(G.pl[2].info.map, "jon_01");
        G.pl[2].info.modeFloor = 1000 + 11;
        modesFrame();
        CHECK((sWentTo[0] != '\0') == kIn[i].follows, "the other's floor 11 %s this player along from floor 4",
              sWentTo[0] ? "takes" : "doesn't take");
        CHECK(kIn[i].follows || G.pitFloor == 3, "this player's floor is %d", G.pitFloor + 1);
    }
}

/* a run started for everyone in own games: its floors are gone down together, and it is over once this player is out of
   the Pit: two later visits, each on their own, don't take each other along */
static void together(void) {
    static const struct {
        const char* map;
        int floor, follows;
        const char* name;
    } kWalk[] = {{"gor_01", 0, 0, "the start, still in the square"}, {"jon_00", 4, 1, "in the Pit"},
                 {"jon_01", 10, 1, "in the Pit, further down"}, {"tik_12", 0, 0, "out of the Pit"},
                 {"jon_00", 4, 0, "in the Pit again, alone"}};
    size_t i;
    room(1, -1, G_FILE, G_FILE, STORY_MINE);
    sTogether.begun = 1;
    for (i = 0; i < sizeof(kWalk) / sizeof(kWalk[0]); i++) {
        sCell = kWalk[i].name;
        strcpy(gp->currentMapName, kWalk[i].map);
        G.pitFloor = kWalk[i].floor - 1;
        G.frame += 100;
        G.pl[2].lastAt = sNow;
        strcpy(G.pl[2].info.map, "jon_01");
        G.pl[2].info.modeFloor = 1000 + 11;
        sWentTo[0] = '\0';
        modesFrame();
        modesFrame();
        CHECK((sWentTo[0] != '\0') == kWalk[i].follows, "the other's floor 11 %s this player along",
              sWentTo[0] ? "takes" : "doesn't take");
    }
    memset(&sTogether, 0, sizeof(sTogether));
}

#ifndef BEFORE_KINDS
/* a mode of its own runs on in this game (a raid, a versus fight, a Lua mode), in a room that plays the host's adventure,
   and the host is out of it first: what the host's world sends meanwhile waits for the mode's end here */
static void hostOutFirst(void) {
    static const char* const kMode[] = {"a Lua mode", "a raid", "a versus fight"};
    static uint8_t w[16 + sizeof(Progress)];
    static char name[96];
    int k;
    for (k = 0; k < 3; k++) {
        int* on = k == 0 ? &sLuaOn : k == 1 ? &sRaidOn : &sVersusOn;
        snprintf(name, sizeof(name), "the adventure, %s, the host out of it first", kMode[k]);
        sCell = name;
        room(2, 1, G_WORLD, G_FILE, STORY_MINE);
        *on = 1;
        frames(2);
        theirs(G_FILE, STORY_THEIRS);
        memcpy(w + 16, &sTheirs, sizeof(sTheirs));
        ssOnRel(1, SS_R_WSNAP, w, sizeof(w));
        frames(2);
        CHECK(!flag(FLAG_THEIRS), "the host's world is taken in it");
        *on = 0;
        frames(3);
        CHECK(flag(FLAG_THEIRS), "the host's world, sent while it ran here, is lost");
    }
    /* (what a guest does in the host's room isn't kept for later: refused in the host's own mode, as ever) */
    sCell = "the adventure, a Lua mode still on at the host's";
    room(1, 1, G_WORLD, G_FILE, STORY_MINE);
    sLuaOn = 1;
    CHECK(!relCrosses(2, SS_R_COOP_ACT, w, 8) && relCrosses(2, SS_R_GSWF, w, 10), "a guest's act is done in it, or its word lost");
    sLuaOn = 0;
}
#endif

/* a watcher whose host is gone for good: told whom it waits for, then why it is over */
static void watcher(void) {
    int own;
    /* (own 2: the host's world hasn't come yet) */
    for (own = 0; own < 3; own++) {
        sCell = own == 2   ? "a watcher just in the room, the host gone"
                : own == 1 ? "a watcher, each their own game, the host gone"
                           : "a watcher, the adventure, the host gone";
        room(2, own ? -1 : 1, G_FILE, G_FILE, STORY_MINE);
        G.watch = 1;
        frames(2);
        theirs(G_FILE, STORY_THEIRS);
        if (own == 1) {
            ssOnRel(1, SS_R_SNAPSHOT, (const uint8_t*)&sTheirs, sizeof(sTheirs));
        } else if (own == 0) {
            static uint8_t w[16 + sizeof(Progress)];
            memcpy(w + 16, &sTheirs, sizeof(sTheirs));
            ssOnRel(1, SS_R_WSNAP, w, sizeof(w));
        }
        CHECK(sHostWorld == (own != 2), "it doesn't show the host's world");
        sNotices = 0;
        sGone = 1;
        frames(60);
        sNow += 10000;
        frames(60);
        CHECK(sWaits > 0 && sEndWhy == 0, "no word that the host is waited for (%u), an end %d", sWaits, sEndWhy);
        sNow += 130000;
        frames(2);
        if (own == 2) { /* (its own game goes on) */
            CHECK(sNotices == 1 && !G.on && sEndWhy == 0, "after the wait it is told %d times, in the room %d, an end %d",
                  sNotices, G.on, sEndWhy);
        } else {
            CHECK(sEndWhy == PORT_END_HOST_LEFT, "after the wait its end says %d, not that the host is gone", sEndWhy);
        }
    }
    /* a guest takes the room over during the wait: it is the host's player number that answers again, a new session, and
       its world. The watcher watches on */
    sCell = "a watcher, the host gone, a guest takes the room over";
    room(2, 1, G_FILE, G_FILE, STORY_MINE);
    G.watch = 1;
    frames(2);
    {
        static uint8_t w[16 + sizeof(Progress)];
        theirs(G_FILE, 100);
        memcpy(w + 16, &sTheirs, sizeof(sTheirs));
        ssOnRel(1, SS_R_WSNAP, w, sizeof(w));
        sGone = 1;
        frames(60);
        sNow += 10000;
        frames(60);
        CHECK(sWaits > 0, "no word that the host is waited for");
        sGone = 0;
        sRun++;
        ssOnSession(1, 1);
        frames(2);
        sWaits = 0;
        theirs(G_FILE, STORY_THEIRS);
        memcpy(w + 16, &sTheirs, sizeof(sTheirs));
        ssOnRel(1, SS_R_WSNAP, w, sizeof(w));
        sNow += 130000;
        frames(60);
        CHECK(sEndWhy == 0 && sWaits == 0 && G.on, "it is told the host is gone (%d), waits on (%u), in the room %d", sEndWhy,
              sWaits, G.on);
        CHECK(gp->gsw0 == STORY_THEIRS, "it shows the world of before, story %d", gp->gsw0);
    }
    sGone = 0;
    G.watch = 0;
}

#ifndef BEFORE_KINDS
/* the window's loop goes round and no game frame runs (an iPhone behind Control Centre, a system alert): the connection is
   served all along, the others are told after a few seconds, and told when it is over */
static void held(void) {
    int me;
    for (me = 1; me <= 2; me++) {
        const char* who = me == 1 ? "the host" : "a guest";
        int i, served = 0;
        sCell = "nothing drawn, the app in front";
        room(me, 1, G_FILE, G_FILE, STORY_MINE);
        portStateSyncHeld(0);
        for (i = 0; i < 16; i++) { /* 4 s */
            sNow += 250;
            sPumps = 0;
            served += portStateSyncHeld(1) && sPumps != 0;
        }
        CHECK(served == 16, "%s's connection is served %d times of 16", who, served);
        CHECK(sOut[SS_R_COOP] == 0, "%s's few seconds are told of", who);
        for (i = 0; i < 40; i++) { /* and 10 s more */
            sNow += 250;
            portStateSyncHeld(1);
        }
        CHECK(sOut[SS_R_COOP] == 1 && K.awaySelf, "%s's long absence is told %u times", who, sOut[SS_R_COOP]);
        CHECK(H.phase == HO_IDLE, "the room is handed on for it");
        portStateSyncHeld(0);
        CHECK(sOut[SS_R_COOP] == 2 && !K.awaySelf, "%s's coming back is told %u times", who, sOut[SS_R_COOP] - 1);
        /* put away for good behind it, and in front again a moment before it draws: not away once more */
        for (i = 0; i < 40; i++) {
            sNow += 250;
            portStateSyncHeld(1);
        }
        portStateSyncBackground(PORT_SYNC_APP_SUSPEND);
        sNow += 60000;
        portStateSyncBackground(PORT_SYNC_APP_BACK);
        CHECK(!K.awaySelf, "%s is away though the app is in front again", who);
        sNow += 250;
        portStateSyncHeld(1);
        CHECK(!K.awaySelf, "%s is told away once more as the picture comes", who);
        portStateSyncHeld(0);
        CHECK(sOut[SS_R_COOP] == 4, "%s: %u words of it in all, not 4", who, sOut[SS_R_COOP]);
    }
    G.on = 0;
    CHECK(!portStateSyncHeld(1), "a game of its own is kept running with its window minimised");
}

/* every reliable message, by hand: what comes from another player's game while each is in their own (own games, a party
   game). Playing together all of them do. One that isn't here is refused there: a new kind is judged before it goes */
static void kinds(void) {
    static const struct {
        int first, last, taken;
    } kBy[] = {
        {0, 0, 0},     {1, 11, 1},                /* a file's progress: asked again by whose file it is (above) */
        {12, 13, 0},                              /* the host's world */
        {14, 14, 1},                              /* what a guest holds of it */
        {15, 19, 0},   {20, 24, 1},               /* a place both stand in: beaten, taken, broken */
        {25, 26, 0},                              /* a guest's room made as the host's */
        {27, 29, 0},   {30, 31, 1},               /* a battle both are in */
        {32, 34, 0},   {35, 36, 1},               /* the room's seats and pick; the copy of the host's save */
        {37, 37, 0},                              /* a guest's act in the host's game */
        {38, 39, 1},                              /* the players, a ping */
        {40, 40, 0},                              /* a scene's start (its end below) */
        {41, 44, 1},   {45, 45, 0}, {46, 47, 1},  /* the link's pieces; splitting up; calls */
        {48, 49, 0},   {50, 50, 1}, {51, 59, 0},  /* passed on: by what is in it */
        {60, 70, 1},   {71, 89, 0},               /* the party modes' words, friends */
        {90, 90, 1},   {91, 255, 0},
    };
    static const uint8_t start[40] = {20}, end[8] = {21};
    size_t p, i;
    int t;
    for (p = 0; p < sizeof(kPicks) / sizeof(kPicks[0]); p++) {
        sCell = kPicks[p].name;
        room(1, kPicks[p].pick, G_FILE, G_FILE, STORY_MINE);
        for (i = 0; i < sizeof(kBy) / sizeof(kBy[0]); i++) {
            for (t = kBy[i].first; t <= kBy[i].last; t++) {
                const int want = kPicks[p].kind == TOGETHER || kBy[i].taken;
                CHECK(relCrosses(2, t, start, sizeof(start)) == want, "a message of type %d %s", t,
                      want ? "isn't taken" : "is taken");
            }
        }
        CHECK(i > 0 && t == 256, "the table ends at %d", t);
        CHECK(relCrosses(2, SS_R_SCENE, end, sizeof(end)), "a scene's end isn't taken: this game would be held on");
        CHECK(ssHostsCross() == (kPicks[p].kind == TOGETHER), "a scene here takes the others along: %d", ssHostsCross());
        /* inside a message passed on it is asked the same, on the host as at a guest's */
        for (t = 1; t <= 2; t++) {
            uint8_t fwd[2 + sizeof(start)] = {0};
            room(t, kPicks[p].pick, G_FILE, G_FILE, STORY_MINE);
            fwd[0] = t == 1 ? 0x80 | 1 : 3;
            fwd[1] = SS_R_SCENE;
            memcpy(fwd + 2, start, sizeof(start));
            sBattleRels = 0;
            ssOnRel(sPeer, SS_R_FWD, fwd, sizeof(fwd));
            CHECK((sBattleRels != 0) == (kPicks[p].kind == TOGETHER), "a scene passed on %s", sBattleRels ? "is taken" : "isn't");
        }
    }
}
#endif

/* Start is each game's own menu, but where a name is typed it goes to Done: a guest plays Mario, and presses it */
static int sLetters;
int portNameEntryOpen(void) {
    return sLetters;
}

static void nameTyped(void) {
    int i;
    for (i = 0; i < 4; i++) {
        const int there = i & 1, here = i >> 1; /* (the letters on the guest's screen, on the host's) */
        PADStatus pads[4];
        PadRec r;
        sCell = there ? here ? "a name typed" : "the name just done" : here ? "a name just begun" : "no name";
        room(2, 0, G_WORLD, G_FILE, 100);
        sLetters = there;
        memset(pads, 0, sizeof(pads));
        pads[0].button = PAD_BUTTON_START | PAD_BUTTON_A;
        coopApplyPad(pads);
        r = C.hist[0];
        CHECK(r.button == (there ? PAD_BUTTON_START | PAD_BUTTON_A : PAD_BUTTON_A), "the guest's buttons go as %04x",
              r.button);
        room(1, 0, G_WORLD, G_FILE, 100);
        sLetters = here;
        C.seat[1] = 2;
        G.pl[2].info.coop = 1;
        C.in[2].any = 1;
        C.in[2].at = ssNetMs();
        C.in[2].q[0] = r;
        C.in[2].count = 1;
        memset(pads, 0, sizeof(pads));
        coopApplyPad(pads);
        CHECK(pads[0].button == (there && here ? PAD_BUTTON_START | PAD_BUTTON_A : PAD_BUTTON_A),
              "the host's game has them as %04x", pads[0].button);
    }
    sLetters = 0;
}

#ifndef BEFORE_KINDS
/* a partner who comes into the party through the other player's progress: one new to this Mario has his place to himself
   (a Pixl found before him leaves it, port/include/port/spm.h), one who only comes back from a scene keeps the pick.
   (Together a guest has the host's world, and its looks) */
#define KOOPS 2 /* (he joins at story 33) */
static int sGiven, sGivenLate;
void portSpmPixlPlaceGiven(int host) {
    sGiven += host == KOOPS;
    sGivenLate += (sPouch.partyData[host].flags & POUCH_PARTY_FLAG_JOINED) != 0; /* (asked too late: nobody leaves then) */
}
int portOpenPartyBack(int partner) {
    return partner == KOOPS && gp->gsw0 > 33;
}

static void partnerJoins(void) {
    static char name[64];
    int way, away;
    for (way = 0; way < 2; way++) {
        for (away = 0; away <= 1; away++) {
            snprintf(name, sizeof(name), "Koops %s through %s", away ? "back" : "new",
                     way == 0 ? "a whole progress" : "a change");
            sCell = name;
            room(1, -1, G_FILE, G_FILE, away ? STORY_MINE : 33);
            theirs(G_FILE, STORY_THEIRS);
            sGiven = sGivenLate = 0;
            if (way != 0) {
                ssOnRel(sPeer, SS_R_STATS, (const uint8_t*)&sTheirs.stats, sizeof(Stats)); /* (as they were without him) */
            }
            sTheirs.stats.partyFlags[KOOPS] |= POUCH_PARTY_FLAG_JOINED;
            if (way == 0) {
                ssOnRel(sPeer, SS_R_SNAPSHOT, (const uint8_t*)&sTheirs, sizeof(sTheirs));
            } else {
                ssOnRel(sPeer, SS_R_STATS, (const uint8_t*)&sTheirs.stats, sizeof(Stats));
            }
            CHECK(sPouch.partyData[KOOPS].flags & POUCH_PARTY_FLAG_JOINED, "he hasn't joined");
            CHECK(sGiven == !away && sGivenLate == 0, "his place is made free %d times, %d of them after he joined", sGiven,
                  sGivenLate);
        }
    }
}
#endif

int main(int argc, char** argv) {
    sVerbose = argc > 1 && !strcmp(argv[1], "-v");
    setvbuf(stdout, NULL, _IONBF, 0);
    cells();
    changes();
    comesDuring();
    paid();
#ifndef BEFORE_KINDS
    weekPieces();
#ifndef BEFORE_RAID_TOLD
    raidWatched();
    raidWaitsFor();
#endif
#endif
    floors();
    together();
    watcher();
    nameTyped();
#ifndef BEFORE_KINDS
    held();
    partnerJoins();
    kinds();
    hostOutFirst();
#endif
#ifndef BEFORE_RULE
    older();
    bingoLate();
    newMarks();
    oldReplay();
    raid();
#endif
    printf("online_files_test: %d checks, %d failed\n", sChecks, sFailed);
    return sFailed != 0;
}
