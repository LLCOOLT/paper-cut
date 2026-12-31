/* The Multiplayer page's party games online, without a game: port/src/aurora/together_aurora.c itself (PART 1), what the
 * room plays after each party game, and which card a Bingo is; and port/src/aurora/bingo_aurora.c (PART 2), whose squares
 * are the file's own doing, never a mode's lent loadout's; a race room (PART 3, race_room_pc.c): a runner who comes back
 * into the race; its time trial (PART 4, courses_aurora.c) in a game that can't start it; and the host's raid in a
 * guest's game (PART 5, raid_aurora.c): from where they are taken along, and where they are after it; and Trick practice's
 * warp (PART 6, tricks_aurora.c), which moves the story: never in a room.
 * tests/port/online_files_check.py builds and runs all six */
#include "port/statesync.h"
#include "port/modes.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "driver/seqdrv.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int PADGetIndexForPort(unsigned port);
const char* PADGetNameForControllerIndex(unsigned index);
#include TREE_SOURCE

static int sFailed, sChecks;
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
SequenceType seqGetSeq(void) {
    return SEQ_GAME;
}

#if PART == 1

int gPortCompanionMenu; /* (not on the second screen) */
static int sOnline = 1;
static int sHost, sPick, sPickA, sPickB, sRunning, sOwed, sTeam, sLockout, sNotices;
static unsigned sVersion;
static char sRoomSeen[16], sSeedSeen[40];
static PortModeStatus sStatus;
int portStateSyncOn(void) {
    return sOnline;
}
int portStateSyncPhase(void) {
    return PORT_SYNC_OFF + 1;
}
int ssNetIsHost(void) {
    return sHost;
}
static const char* sCode = "7K3Q-RXYM";
const char* portStateSyncCode(void) {
    return sCode;
}
static int sWatch;
int portStateSyncWatcher(void) {
    return sWatch;
}
int portStateSyncPick(int* a, int* b, unsigned* version) {
    if (a != NULL) {
        *a = sPickA;
    }
    if (b != NULL) {
        *b = sPickB;
    }
    if (version != NULL) {
        *version = sVersion;
    }
    return sPick;
}
static int sBingoB; /* what the last Bingo's pick said of its room */
void portStateSyncPickSet(int pick, int a, int b) {
    sBingoB = pick == PORT_PICK_BINGO ? b : sBingoB;
    sPick = pick;
    sPickA = a;
    sPickB = b;
    sVersion++;
}
static int sRounds = 1; /* every game in the room is 1.0's (0: a 0.7.1 one is among them) */
int portStateSyncRoundRooms(void) {
    return sRounds;
}
const char* portBingoSeed(void) {
    return sSeedSeen;
}
static int sSetting; /* (the one this source keeps) */
int* portSettingsDeclare(const char* key, int def, int min, int max) {
    (void)key;
    (void)def;
    (void)min;
    (void)max;
    return &sSetting;
}
static int sBusy; /* (no free field: a load, a battle) */
int portPartyFieldReady(void) {
    return !sBusy;
}
int portModeOn(const char* key) {
    (void)key;
    return 1;
}
const PortModeStatus* portModeStatus(void) {
    return &sStatus;
}
int portModeStart(int mode, int loadout, const char** why) {
    (void)loadout;
    *why = NULL;
    memset(&sStatus, 0, sizeof(sStatus));
    sStatus.mode = mode;
    return 1;
}
static int begun(const char** why) {
    *why = NULL;
    sRunning = 1;
    return 1;
}
int portQuizStart(const char** why) {
    return begun(why);
}
int portCardsDuel(int what, const char** why) {
    (void)what;
    return begun(why);
}
int portRaidStart(const char** why) {
    return begun(why);
}
int portStateSyncVersus(const char** why) {
    return begun(why);
}
int portQuizActive(void) {
    return sRunning;
}
void portTogetherGuestOwedSet(int where) {
    sOwed = where;
}
int portTogetherGuestOwed(void) {
    return sOwed;
}
int portTitleScope(void) {
    return 0;
}
const char* portOnlineMenuName(void) {
    return "Mario";
}
void portCoopNotice(const char* english) {
    (void)english;
    sNotices++;
}
void portBingoJoinOnline(const char* room, const char* name, const char* seed) {
    (void)name;
    sLockout++;
    snprintf(sRoomSeen, sizeof(sRoomSeen), "%s", room);
    snprintf(sSeedSeen, sizeof(sSeedSeen), "%s", seed);
}
void portBingoTeam(const char* seed, int team) {
    sTeam += team ? 1 : 100;
    snprintf(sSeedSeen, sizeof(sSeedSeen), "%s", seed);
}

static void frames(int n) {
    while (n-- > 0) {
        portTogetherFrame();
    }
}

/* the host picks one and it is played to its end: what the room plays then */
static int after(int from, int pick) {
    const char* why = NULL;
    int i;
    sHost = 1;
    portStateSyncPickSet(from, 0, 0);
    frames(3);
    sNotices = 0;
    if (!portTogetherChoose(pick, 0, &why)) {
        return -99;
    }
    frames(30);
    if (pick != PORT_PICK_BINGO) {
        CHECK(sPick == pick, "pick %d: the room is on %d while it runs", pick, sPick);
    }
    sRunning = 0;
    sStatus.mode = PORT_MODE_NONE;
    for (i = 0; i < 200; i++) {
        frames(1);
    }
    return sPick;
}

int main(void) {
    static const int kApart[] = {PORT_PICK_VERSUS, PORT_PICK_RAID, PORT_PICK_QUIZ, PORT_PICK_CARDS, PORT_PICK_BINGO};
    static const int kOnHosts[] = {PORT_PICK_BOSS_RUSH, PORT_PICK_DM};
    char room[16], seed[40];
    int i, got;
    memset(&sGame, 0, sizeof(sGame));
    strcpy(gp->currentMapName, "gor_01");
    for (i = 0; i < 5; i++) {
        got = after(-1, kApart[i]);
        CHECK(got == -1, "each in their own game, then pick %d: the room plays %d after it", kApart[i], got);
        CHECK(sNotices == 0, "pick %d says something", kApart[i]);
        got = after(1, kApart[i]);
        CHECK(got == 1, "the adventure, then pick %d: the room plays %d after it", kApart[i], got);
    }
    for (i = 0; i < 2; i++) { /* (played on the host's file by everyone: they end the room of own games, and say so) */
        got = after(-1, kOnHosts[i]);
        CHECK(got == 1 && sNotices == 1, "each in their own game, then pick %d: %d after it, said %d times", kOnHosts[i],
              got, sNotices);
        got = after(1, kOnHosts[i]);
        CHECK(got == 1 && sNotices == 0, "the adventure, then pick %d: %d after it, said %d times", kOnHosts[i], got,
              sNotices);
    }
    {
        const char* why = NULL; /* (one party game picked while another's pick stands: what stood before the first) */
        portStateSyncPickSet(-1, 0, 0);
        frames(2);
        portTogetherChoose(PORT_PICK_CARDS, 0, &why);
        portTogetherChoose(PORT_PICK_QUIZ, 0, &why);
        frames(30);
        sRunning = 0;
        frames(5);
        CHECK(sPick == -1, "two party games picked one after the other: the room plays %d after them", sPick);
    }
    /* Bingo: one card for the team in the host's adventure; the lockout room where each plays their own game */
    sTeam = sLockout = 0;
    after(1, PORT_PICK_BINGO);
    CHECK(sTeam == 1 && sLockout == 0, "Bingo in the adventure: %d team cards, %d lockout rooms", sTeam, sLockout);
    sTeam = sLockout = 0;
    after(-1, PORT_PICK_BINGO);
    CHECK(sTeam == 0 && sLockout == 1, "Bingo in own games: %d team cards, %d lockout rooms", sTeam, sLockout);
    CHECK(strlen(sRoomSeen) >= 4 && strlen(sRoomSeen) <= 8 && strspn(sRoomSeen, "0123456789ABCDEFGHJKLMNPQRSTUVWXYZ") ==
          strlen(sRoomSeen), "the lockout room's code '%s' isn't one the relay takes", sRoomSeen);
    CHECK(sBingoB == 1, "the pick says %d of the round's room (1: its own)", sBingoB);
    strcpy(room, sRoomSeen);
    strcpy(seed, sSeedSeen);
    /* a 0.7.1 player in the room knows one lockout room alone, the room's code without its dash, and as the host says
       nothing of it: everyone goes there */
    sRounds = 0;
    sLockout = 0;
    after(-1, PORT_PICK_BINGO);
    CHECK(sLockout == 1 && !strcmp(sRoomSeen, "7K3QRXYM"), "with a 0.7.1 friend: the host's lockout room is %s", sRoomSeen);
    CHECK(sBingoB == 2, "with a 0.7.1 friend: the pick says %d (2: the room a 0.7.1 game goes to)", sBingoB);
    sHost = 0;
    for (i = 0; i < 2; i++) {
        portStateSyncPickSet(i ? -1 : 1, 0, 0);
        portTogetherFrame();
        sLockout = sTeam = 0;
        portStateSyncPickSet(PORT_PICK_BINGO, 77 + i, 0);
        follow();
        CHECK(sOwed == (i ? 1 : 2), "a 0.7.1 host: a guest on the title is owed %d", sOwed);
        portTogetherFrame();
        CHECK(sLockout == 1 && !strcmp(sRoomSeen, "7K3QRXYM"), "a 0.7.1 host: this guest has %d lockout rooms, %d team cards, %s",
              sLockout, sTeam, sRoomSeen);
    }
    sRounds = 1; /* (a 1.0 host with a 0.7.1 friend in the room) */
    portStateSyncPickSet(PORT_PICK_BINGO, 79, 2);
    follow();
    CHECK(sOwed == 1, "the host says the 0.7.1 room: a guest on the title is owed %d", sOwed);
    portTogetherFrame();
    CHECK(!strcmp(sRoomSeen, "7K3QRXYM"), "the host says the 0.7.1 room: this guest is in %s", sRoomSeen);
    strcpy(sRoomSeen, room);
    strcpy(sSeedSeen, seed);
    /* (a card that isn't a room's team's: a room by address has no code for a lockout room; everyone at one computer) */
    sTeam = sLockout = 0;
    sCode = "";
    after(-1, PORT_PICK_BINGO);
    CHECK(sTeam == 100 && sLockout == 0, "Bingo in own games by address: the card is the team's (%d), %d lockout rooms", sTeam,
          sLockout);
    sTeam = 0;
    sOnline = 0;
    frames(2);
    after(PORT_PICK_NONE, PORT_PICK_BINGO);
    CHECK(sTeam == 100, "Bingo at one computer: the card is an online team's (%d)", sTeam);
    sOnline = 1;
    sCode = "7K3Q-RXYM";
    strcpy(sRoomSeen, room);
    strcpy(sSeedSeen, seed);
    /* a guest: the same card and room from the host's word, though the room is back to own games in the next moment */
    strcpy(room, sRoomSeen);
    strcpy(seed, sSeedSeen);
    {
        unsigned arg = 0;
        sscanf(seed, "PARTY-%X", &arg);
        sHost = 0;
        sLockout = 0;
        portStateSyncPickSet(PORT_PICK_BINGO, (int)arg, 1);
        portTogetherFrame();
        CHECK(sLockout == 1 && !strcmp(room, sRoomSeen) && !strcmp(seed, sSeedSeen), "the guest's card: %d, %s in %s for %s "
              "in %s", sLockout, sSeedSeen, sRoomSeen, seed, room);
        portStateSyncPickSet(PORT_PICK_BINGO, (int)arg + 1, 1);
        portTogetherFrame();
        CHECK(strcmp(room, sRoomSeen), "the evening's second card has the first one's room %s", sRoomSeen);
        /* in a battle or a room change as the word comes, the room's own pick right after it: the card still starts */
        sPending = PORT_PICK_NONE;
        sLockout = 0;
        portStateSyncPickSet(PORT_PICK_BINGO, (int)arg + 2, 1);
        follow();
        portStateSyncPickSet(-1, 0, 0);
        follow();
        CHECK(sPending == PORT_PICK_BINGO, "the card is lost as the room goes back to own games");
        CHECK(sOwed == 1, "own games: a guest on the title is owed %d (1: the files)", sOwed);
        portStateSyncPickSet(PORT_PICK_QUIZ, 0, 0);
        follow();
        CHECK(sOwed == 2, "a quiz: a guest on the title is owed %d (2: the no-save file)", sOwed);
        CHECK(sPending == PORT_PICK_BINGO, "the card is lost as a quiz begins, which the host has beside it");
        portStateSyncPickSet(PORT_PICK_BINGO, (int)arg, 0);
        follow();
        CHECK(sOwed == 2, "Bingo in the adventure: a guest on the title is owed %d (2: into the host's game)", sOwed);
        portStateSyncPickSet(PORT_PICK_BINGO, (int)arg, 1);
        follow();
        CHECK(sOwed == 1, "Bingo in own games: a guest on the title is owed %d (1: the files)", sOwed);
        sWatch = 1;
        for (i = 0; i < 2; i++) {
            portStateSyncPickSet(i ? PORT_PICK_OWN : PORT_PICK_BINGO, (int)arg, 1);
            follow();
            CHECK(sOwed == 2, "own games: a watcher on the title is owed %d (2: they play no file)", sOwed);
        }
        sWatch = 0;
#ifdef PORT_PICK_LATE
        /* who comes in after the Bingo began, a quiz on by now and this game still loading: the card starts, the room's pick
           stays */
        for (i = 0; i < 3; i++) {
            static const char* const kNow[] = {"a new player", "one with that card, in again", "one who put it away"};
            sOnline = 0;
            frames(1);
            sOnline = sBusy = 1;
            sLockout = 0;
            strcpy(sSeedSeen, i == 1 ? seed : "MYCARD");
            portStateSyncPickSet(PORT_PICK_QUIZ, 0, 0);
            frames(1);
            sPick = PORT_PICK_BINGO; /* (as the queue gives it) */
            sPickA = (int)arg;
            sPickB = 1 | PORT_PICK_LATE;
            sSetting = i == 0 ? 0 : cardNumber((int)arg);
            follow();
            sPick = PORT_PICK_QUIZ;
            sPickA = sPickB = 0;
            CHECK(sPicked == PORT_PICK_QUIZ, "%s: the room's pick is %d here", kNow[i], sPicked);
            sBusy = 0;
            frames(3);
            CHECK(sLockout == (i < 2) && !strcmp(sSeedSeen, i < 2 ? seed : "MYCARD"), "%s: %d cards given, %s in play",
                  kNow[i], sLockout, sSeedSeen);
            CHECK(sSetting == cardNumber((int)arg), "%s: the card isn't kept in mind", kNow[i]);
        }
#endif
    }
    printf("online_party_test: %d checks, %d failed\n", sChecks, sFailed);
    return sFailed != 0;
}

#elif PART == 2

static PouchData sPouch;
static int sLending, sTitleFile, sKit = -1;
/* the session: this game's part in it, and what the room plays */
enum { ALONE, HOST, GUEST, WATCHER };
static int sRole, sOwnGames, sWorld;
int portStateSyncOn(void) {
    return sRole != ALONE;
}
int ssNetIsHost(void) {
    return sRole == HOST;
}
int portStateSyncWatcher(void) {
    return sRole == WATCHER;
}
int portStateSyncCoopGuest(void) {
    return sRole == GUEST && !sOwnGames;
}
int portStateSyncHostWorld(void) {
    return sWorld;
}
/* its file, <user>/bingo.txt */
static char sFile[512];
static char sScratch[512];
static FILE* scratch(void) {
    const char* d = getenv("TEMP") != NULL ? getenv("TEMP") : getenv("TMPDIR") != NULL ? getenv("TMPDIR") : "/tmp";
    snprintf(sScratch, sizeof(sScratch), "%s/online_party_test_%p.txt", d, (void*)sFile);
    return fopen(sScratch, "w+");
}
const char* portSettingsUserPath(void) {
    return ".";
}
FILE* portFileWriteOpen(const char* path, const char* mode) {
    (void)path;
    (void)mode;
    return scratch();
}
static int sHeldFile; /* the file is there, and another program holds it: it can't be read, and nothing is written over it */
int portFileWriteClose(FILE* f, const char* path) {
    size_t n;
    (void)path;
    if (sHeldFile) {
        fclose(f);
        remove(sScratch);
        return 0;
    }
    fseek(f, 0, SEEK_SET);
    n = fread(sFile, 1, sizeof(sFile) - 1, f);
    sFile[n] = '\0';
    fclose(f);
    remove(sScratch);
    return 1;
}
FILE* portFopen(const char* path, const char* mode) {
    FILE* f = scratch();
    (void)path;
    (void)mode;
    if (f != NULL) {
        fputs(sFile, f);
        fseek(f, 0, SEEK_SET);
    }
    return f;
}
FILE* portKeptOpen(const char* path, const char* mode, int* read) { /* (a kept file's way to be opened, where there is one) */
    if (sHeldFile) {
        *read = 0;
        return NULL;
    }
    return portFopen(path, mode);
}
PouchData* pouchGetPtr(void) {
    return &sPouch;
}
int portModeLending(void) {
    return sLending;
}
int portTitleTempFile(void) {
    return sTitleFile;
}
int portChapterV2Active(int* kit, unsigned* frames) {
    if (sKit < 0) {
        return 0;
    }
    *kit = sKit;
    *frames = 1;
    return 1;
}
int portJournal(PortJournal* j) {
    memset(j, 0, sizeof(*j));
    return 1;
}
ItemData itemDataTable[1024];
const char* portTr(const char* english) {
    return english;
}
const char* portTrGame(const char* english) {
    return english;
}
const char* msgSearch(const char* tag) {
    (void)tag;
    return "a thing";
}
unsigned long long portPartyHash(const char* text) {
    unsigned long long h = 0xCBF29CE484222325ull;
    while (*text != '\0') {
        h = (h ^ (unsigned char)*text++) * 0x100000001B3ull;
    }
    return h;
}
int portPartyBelow(PortPartyRand* r, int n) {
    r->s = r->s * 6364136223846793005ull + 1442695040888963407ull;
    return n > 0 ? (int)((r->s >> 33) % (unsigned)n) : 0;
}

void portCompanionUtf8(const char* game, char* out, int size, int lines) {
    (void)lines;
    snprintf(out, (size_t)size, "%s", game);
}

/* the raid's loadout, as raid_aurora.c lends it (every partner, level 30, the last gear) */
static void rich(void) {
    int i;
    memset(&sPouch, 0, sizeof(sPouch));
    sPouch.level = 30;
    sPouch.baseMaxHP = sPouch.maximumHP = 60;
    sPouch.maximumBP = 51;
    sPouch.jumpLevel = sPouch.hammerLevel = 3;
    sPouch.coins = 999;
    sPouch.starPieceCount = 100;
    sPouch.shineSpriteCount = 42;
    for (i = 1; i < 8; i++) {
        sPouch.partyData[i].flags = POUCH_PARTY_FLAG_JOINED;
        sPouch.partyData[i].attackLevel = 2;
    }
}

/* the game started again: the card is what its file says */
static void again(void) {
    sSeed[0] = '\0';
    sDone = 0;
    sTeam = sLockout = sRead = 0;
    readSaved();
}

enum { OWN_CARD, TEAM_CARD, LOCKOUT_CARD, TEAM_CARD_AGAIN };
static int markedOnline(int card, int role, int ownGames, int world, int title) {
    int i;
    sWorld = 0;
    portBingoSetLockout(0);
    portBingoNew("PARTY-0123ABCD");
    if (card == TEAM_CARD || card == TEAM_CARD_AGAIN) {
        portBingoSetTeam();
    }
    if (card == TEAM_CARD_AGAIN) {
        again();
        remove(sScratch);
        CHECK(!strcmp(portBingoSeed(), "PARTY-0123ABCD"), "the card from the file is '%s'", portBingoSeed());
    }
    if (card == LOCKOUT_CARD) {
        portBingoSetTeam(); /* (one that was a team's, taken into a room) */
        portBingoSetLockout(1);
    }
    rich();
    sLending = 0;
    sKit = -1;
    sRole = role;
    sOwnGames = ownGames;
    sWorld = world;
    sTitleFile = title;
    for (i = 0; i < 120; i++) {
        portBingoFrame();
    }
    sRole = ALONE;
    sWorld = sTitleFile = 0;
    return __builtin_popcount(sDone);
}

static int marked(int lending, int title, int kit) {
    int i;
    portBingoNew("PARTY-0123ABCD");
    rich();
    sLending = lending;
    sTitleFile = title;
    sKit = kit;
    for (i = 0; i < 120; i++) {
        portBingoFrame();
    }
    return portBingoCount();
}

static int squares(void) {
    int i, n = 0;
    for (i = 0; i < PORT_BINGO_CELLS; i++) {
        n += sCell[i] >= 0;
    }
    return n;
}

/* a Bingo begun, or put away, while bingo.txt with an older card can't be read: the one in play stays, and is written once
   the file is free */
static void held(void) {
    int team;
    for (team = 0; team <= 1; team++) {
        portBingoNew("OLDCARD");
        sHeldFile = 1;
        again(); /* (the game started, the file held at its first read) */
        portBingoNew("PARTY-0123ABCD");
        if (team) {
            portBingoSetTeam();
        }
        (void)portBingoSeed();
        CHECK(squares() == PORT_BINGO_CELLS, "%d of the new card's 25 squares are left while the file is held", squares());
        sHeldFile = 0;
        CHECK(!strcmp(portBingoSeed(), "PARTY-0123ABCD") && sTeam == team, "the file free again: card %s, a team's %d", sSeed,
              sTeam);
        again();
        remove(sScratch);
        CHECK(!strcmp(portBingoSeed(), "PARTY-0123ABCD") && sTeam == team, "started again: card %s, a team's %d", sSeed, sTeam);
    }
    sHeldFile = 1;
    again();
    portBingoClear();
    sHeldFile = 0;
    CHECK(portBingoSeed()[0] == '\0', "a card put away comes back: %s", sSeed);
    /* (held, and no card made meanwhile: the file's own) */
    portBingoNew("OLDCARD");
    sHeldFile = 1;
    again();
    sHeldFile = 0;
    CHECK(!strcmp(portBingoSeed(), "OLDCARD") && squares() == PORT_BINGO_CELLS, "the file's own card is %s", sSeed);
}

int main(void) {
    const int own = marked(0, 0, -1);
    held();
    CHECK(own >= 3, "the file's own level, partners and gear mark %d squares", own);
    CHECK(marked(PORT_LEND_POUCH | PORT_LEND_MAP, 0, -1) == 0, "a raid's or boss rush's loadout marks squares");
    CHECK(marked(PORT_LEND_WORDS, 0, -1) == 0, "a versus fight's words mark squares");
    CHECK(marked(0, 1, -1) == 0, "the title's no-save file marks squares");
    CHECK(marked(0, 0, 1) == 0, "a chapter's fixed kit marks squares");
    CHECK(marked(0, 0, 0) == own, "a chapter again with the file's own Mario marks none");
    CHECK(marked(PORT_LEND_MAP, 0, -1) == own, "a room of a mode's, the file's own pouch: none marked");
    {
        /* whose doing marks which card online. own: in a room where each plays their own game; world: the host's world is
           in memory; title: in the title's no-save file (a guest who came in from the title) */
        static const struct {
            const char* what;
            int card, role, own, world, title, marks;
        } kCases[] = {
            {"the host's own adventure, the team's card", TEAM_CARD, HOST, 0, 0, 0, 1},
            {"the host's own adventure, the host's own card", OWN_CARD, HOST, 0, 0, 0, 1},
            {"a guest from the title, the team's card", TEAM_CARD, GUEST, 0, 1, 1, 1},
            {"a guest with a file loaded, the team's card", TEAM_CARD, GUEST, 0, 1, 0, 1},
            {"a guest's game started again, the team's card", TEAM_CARD_AGAIN, GUEST, 0, 1, 1, 1},
            {"a watcher from the title, the team's card", TEAM_CARD, WATCHER, 0, 1, 1, 1},
            {"a guest from the title, the host's world not there yet", TEAM_CARD, GUEST, 0, 0, 1, 0},
            {"a guest's own file, the host's world not there yet", TEAM_CARD, GUEST, 0, 0, 0, 0},
            {"a guest's own card, the host's adventure", OWN_CARD, GUEST, 0, 1, 0, 0},
            {"a guest's own card, the host's adventure from the title", OWN_CARD, GUEST, 0, 1, 1, 0},
            {"a guest's own card, their game started again there", OWN_CARD, GUEST, 0, 1, 1, 0},
            {"own games, a guest's own file, the lockout card", LOCKOUT_CARD, GUEST, 1, 0, 0, 1},
            {"own games, a guest's own file, a card of their own", OWN_CARD, GUEST, 1, 0, 0, 1},
            {"own games, a guest who plays on from the host's world, the lockout card", LOCKOUT_CARD, GUEST, 1, 1, 1, 1},
            {"own games, the title's file, the lockout card", LOCKOUT_CARD, GUEST, 1, 0, 1, 0},
            {"the lockout card still in play in the host's adventure", LOCKOUT_CARD, GUEST, 0, 1, 1, 0},
            {"the lockout card, a watcher", LOCKOUT_CARD, WATCHER, 1, 1, 1, 0},
            {"the session over, the host's world still in memory, a card of their own", OWN_CARD, ALONE, 0, 1, 1, 0},
            {"alone, the title's file, a card that was a team's", TEAM_CARD, ALONE, 0, 0, 1, 0},
            {"alone, their own file, a card that was a team's", TEAM_CARD, ALONE, 0, 0, 0, 1},
        };
        size_t i;
        for (i = 0; i < sizeof(kCases) / sizeof(kCases[0]); i++) {
            const int n = markedOnline(kCases[i].card, kCases[i].role, kCases[i].own, kCases[i].world, kCases[i].title);
            CHECK(n == (kCases[i].marks ? own : 0), "%s: %d squares of %d", kCases[i].what, n, kCases[i].marks ? own : 0);
        }
    }
    printf("online_party_test (Bingo): %d checks, %d failed\n", sChecks, sFailed);
    return sFailed != 0;
}

#elif PART == 3

#include "port/online_labs.h"

#ifdef BEFORE_RULE
static void portRaceCourseRefused(int refused) {
    (void)refused;
}
#endif

#ifdef BEFORE_HELD
static void portRaceHeld(void) {
}
#endif

static unsigned long long sMs = 1000;
static int sChapter = 1;
static unsigned sAsked; /* the connection served (asked how it is) */
int portWsState(void) {
    sAsked++;
    return PORT_WS_OPEN;
}
static unsigned char sWire[4096];
static size_t sWireLen;
unsigned long long ssNetMs(void) {
    return sMs;
}
int portRaceChapterNow(void) {
    return sChapter;
}
const char* portStateSyncTitleOwn(void) {
    return "";
}
void portWsSend(const void* data, size_t len) {
    if (sWireLen + len <= sizeof(sWire)) {
        memcpy(sWire + sWireLen, data, len);
        sWireLen += len;
    }
}

/* the host's game and a runner's, one at a time in race_room_pc.c's own state */
typedef struct Game {
    unsigned char r[sizeof(R)];
    PortRaceRunner own;
    int chapter;
} Game;
static Game sGames[4];
static int sAt;
/* each game's kept number (a device's own settings); without the system's randomness none is made: an older game */
static int sKept[4], sOlder = 1;
int* portSettingsDeclare(const char* key, int def, int min, int max) {
    (void)key;
    (void)def;
    (void)min;
    (void)max;
    return &sKept[sAt];
}
int ssNetRandom(void* out, size_t n) {
    static unsigned sNext = 0x51F0A3C7u;
    unsigned char* b = out;
    size_t i;
    for (i = 0; i < n; i++) {
        sNext = sNext * 1103515245u + 12345u;
        b[i] = (unsigned char)(sNext >> 16);
    }
    return !sOlder;
}
static void game(int i) {
    memcpy(sGames[sAt].r, &R, sizeof(R));
    sGames[sAt].own = sOwn;
    sGames[sAt].chapter = sChapter;
    sAt = i;
    memcpy(&R, sGames[i].r, sizeof(R));
    sOwn = sGames[i].own;
    sChapter = sGames[i].chapter;
}

/* a runner's messages to the host, at its place */
static void toHost(int from, int place) {
    size_t at = 0, len;
    static unsigned char w[4096];
    const size_t n = sWireLen;
    memcpy(w, sWire, n);
    sWireLen = 0;
    game(0);
    while (at + 5 <= n) {
        len = get32(w + at);
        hostMessage(place, w[at + 4], w + at + 5, len - 1);
        at += 4 + len;
    }
    (void)from;
}

/* the host's board to the runner at place (the last one sent it) */
static void toRunner(int to, int place) {
    size_t at = 0, len, head;
    static unsigned char w[4096];
    size_t n;
    game(0);
    sWireLen = 0;
    sendBoard();
    n = sWireLen;
    memcpy(w, sWire, n);
    sWireLen = 0;
    game(to);
    while (at + 5 <= n) {
        int p = 1;
        head = 0;
        if (w[at] == TO_PEER) {
            p = w[at + 3] + 2;
            head = 4;
        }
        len = 4 + get32(w + at + head);
        if (p == place) {
            memcpy(R.rx, w + at + head, len);
            R.rxLen = len;
            runnerStream();
        }
        at += head + len;
    }
}

static void join(int i, int place, const char* name, int chapter) {
    game(i);
    begin(0, "7K3QRXYM", name);
    R.state = PORT_RACE_IN;
    R.open = 1;
    sChapter = chapter;
    sWireLen = 0;
    sendHello();
    sendSplit(); /* (its chapter, before it has heard the race) */
    toHost(i, place);
    toRunner(i, place);
}

static void leave(int i, int place) {
    game(i);
    sWireLen = 0;
    sendTo(0, K_BYE, NULL, 0);
    toHost(i, place);
}

static void split(int i, int place, int chapter) {
    game(i);
    sChapter = chapter;
    ownFrame();
    sWireLen = 0;
    sendSplit();
    toHost(i, place);
}

static const PortRaceRunner* row(const char* name, int* rows) {
    static PortRaceRunner list[PORT_RACE_RUNNERS];
    const PortRaceRunner* r = NULL;
    int i, n;
    game(0);
    n = portRaceRunners(list, PORT_RACE_RUNNERS);
    *rows = 0;
    for (i = 0; i < n; i++) {
        if (!strcmp(list[i].name, name)) {
            (*rows)++;
            r = &list[i];
        }
    }
    return r;
}

static void host(int course1) {
    const char* why;
    game(0);
    begin(1, "7K3QRXYM", "Mario");
    R.state = PORT_RACE_IN;
    R.open = 1;
    R.course1 = course1;
    sChapter = 1;
    join(1, 1, "Luigi", 1);
    join(2, 2, "Peach", 1);
    game(0);
    portRaceStart(&why);
    toRunner(1, 1);
    toRunner(2, 2);
}

int main(void) {
    const PortRaceRunner* r;
    int rows, i;
    const unsigned hour = 60 * 60 * 60;
    /* a story race: an hour in, Luigi's game is closed by the phone and started again: his clock and his splits */
    host(0);
    game(1);
    CHECK(R.frames == 0, "the start: a runner's clock at %u", R.frames);
    split(1, 1, 2);
    split(1, 1, 3);
    r = row("Luigi", &rows);
    CHECK(r != NULL && r->splits == 2, "two chapters: %d splits on the board", r != NULL ? r->splits : -1);
    sMs += 60 * 60 * 1000;
    leave(1, 1);
    join(1, 1, "Luigi", PORT_RACE_CHAPTER_NONE); /* (the title: no file yet) */
    r = row("Luigi", &rows);
    CHECK(r != NULL && r->splits == 2 && rows == 1, "back in his place: %d splits, %d rows", r->splits, rows);
    split(1, 1, 3); /* (his file loaded: the chapter he had) */
    game(1);
    CHECK(sOwn.splits == 2, "the chapter he had again: %d splits", sOwn.splits);
    split(1, 1, 4);
    r = row("Luigi", &rows);
    CHECK(r->splits == 3 && r->splitArg == 4 && r->frames >= hour && r->frames < hour + 600,
          "chapter 4 an hour in: split %d, chapter %d at %u", r->splits, r->splitArg, r->frames);
    /* the other place, someone else in his: still his, by his name; and not one who has his place now */
    leave(1, 1);
    join(3, 1, "Yoshi", 1);
    r = row("Yoshi", &rows);
    CHECK(r->splits == 0, "another runner in his place has his %d splits", r->splits);
    game(3);
    CHECK(R.frames >= hour, "a runner new to the race: its clock at %u", R.frames);
    leave(2, 2);
    join(1, 2, "Luigi", 4);
    r = row("Luigi", &rows);
    CHECK(r->splits == 3 && rows == 1, "back in another place: %d splits, %d rows", r->splits, rows);
    join(2, 3, "Luigi", 1); /* (a second one by that name, the first still here) */
    game(0);
    CHECK(R.runners[3].r.splits == 0 && R.runners[2].r.splits == 3, "a namesake: %d splits, his %d", R.runners[3].r.splits,
          R.runners[2].r.splits);
    /* a 0.7.1 runner back: it counts from nothing: the board keeps what it has */
    game(1);
    sOwn.splits = 0;
    sOwn.frames = 0;
    split(1, 2, 4);
    r = row("Luigi", &rows);
    game(0);
    CHECK(R.runners[2].r.splits == 3, "an older game's fewer splits: %d on the board", R.runners[2].r.splits);
    /* the host finished: its own clock stands, the race's doesn't */
    game(0);
    R.runners[0].r.finished = 1;
    sMs += 60 * 60 * 1000;
    join(3, 1, "Toad", 1);
    game(3);
    CHECK(R.frames >= 2 * hour, "the host at its end: a new runner's clock at %u", R.frames);
    /* started again: nothing of the race before */
    {
        const char* why;
        game(0);
        portRaceStart(&why);
        toRunner(1, 2);
        game(1);
        CHECK(R.frames < 60 && sOwn.splits == 0, "a new race: clock %u, %d splits", R.frames, sOwn.splits);
    }
    /* a time trial: the course's own clock, from its start, whenever that is; and the course that can't start */
    host(1);
    sMs += 60 * 60 * 1000;
    leave(1, 1);
    join(1, 1, "Luigi", 1);
    game(1);
    CHECK(R.frames == 0 && sOwn.splits == 0, "a time trial: clock %u, %d splits", R.frames, sOwn.splits);
    for (i = 1; i >= 0; i--) {
        game(1);
        R.splitDirty = 0;
        portRaceCourseRefused(i);
        CHECK(R.splitDirty, "refused %d: not sent", i);
        sWireLen = 0;
        sendSplit();
        toHost(1, 1);
        r = row("Luigi", &rows);
        CHECK(r->splitKind == (i ? 6 : 0) && r->splits == 0, "refused %d: kind %d, %d splits on the board", i, r->splitKind,
              r->splits);
    }
    game(1);
    portRaceCourseSplit(1, 300, 0);
    portRaceCourseRefused(1);
    CHECK(sOwn.splits == 1 && sOwn.splitKind == PORT_RACE_SPLIT_COURSE, "refused after a checkpoint: kind %d",
          sOwn.splitKind);
    /* the picture held for a minute (an iPhone behind Control Centre): the room's connection is served and the room told
       what is due, the host's board and a runner's split; the race clock stands */
    host(0);
    for (i = 1; i >= 0; i--) {
        unsigned served = 0, told = 0, frames;
        int k;
        game(i);
        frames = R.frames;
        for (k = 0; k < 240; k++) {
            sMs += 250;
            sAsked = 0;
            sWireLen = 0;
            portRaceHeld();
            served += sAsked != 0;
            told += sWireLen != 0;
        }
        CHECK(served == 240 && told >= 3, "%s's room, the picture held: served %u times of 240, told %u times",
              i ? "a runner" : "the host", served, told);
        CHECK(R.state == PORT_RACE_IN && R.frames == frames, "%s's room, the picture held: state %d, the clock %u -> %u",
              i ? "a runner" : "the host", R.state, frames, R.frames);
    }
    sWireLen = 0;
    /* whose race it was: someone else under the departed runner's name has none of it. "Runner" is whoever gave no name */
    for (i = 0; i <= 2; i++) {
        static const char* const kWho[] = {"two older games without a name", "two devices without a name",
                                           "two devices, one name"};
        const char* name = i == 2 ? "Yoshi" : "";
        const char* shown = i == 2 ? "Yoshi" : "Runner";
        memset(sKept, 0, sizeof(sKept));
        sOlder = i == 0;
        host(0);
        leave(1, 1);
        join(3, 1, name, 1);
        split(3, 1, 2);
        split(3, 1, 3);
        leave(3, 1);
        join(1, 1, name, 1);
        game(0);
        CHECK(R.runners[1].r.splits == 0, "%s: who comes in has the other's %d splits", kWho[i], R.runners[1].r.splits);
        leave(1, 1);
        join(3, 1, name, 4); /* (and he himself again, his number in his settings) */
        r = row(shown, &rows);
        game(0);
        CHECK(R.runners[1].r.splits == (i == 0 ? 0 : 2), "%s: he himself comes back to %d splits", kWho[i],
              R.runners[1].r.splits);
    }
    /* back within seconds, the relay still counting his old place: his race so far as that place goes, and he counts on */
    for (i = 0; i <= 1; i++) {
        memset(sKept, 0, sizeof(sKept));
        sOlder = i == 0;
        host(0);
        split(1, 1, 2);
        split(1, 1, 3);
        game(0);
        join(1, 3, "Luigi", 3);
        game(0);
        placeGone(1);
        CHECK(R.runners[3].r.splits == 2, "%s game back before its old place went: %d splits", i ? "a 1.0" : "an older",
              R.runners[3].r.splits);
        r = row("Luigi", &rows);
        CHECK(rows == 1, "... on %d rows", rows);
        toRunner(1, 3);
        split(1, 3, 4);
        game(0);
        CHECK(R.runners[3].r.splits == 3 && R.runners[3].r.splitArg == 4, "... then chapter 4: %d splits, chapter %d",
              R.runners[3].r.splits, R.runners[3].r.splitArg);
    }
    /* two older games under one chosen name, both racing: the one who leaves takes nothing of the other's place, nor gives it
       his race, by his own word or the relay's */
    for (i = 0; i <= 1; i++) {
        memset(sKept, 0, sizeof(sKept));
        sOlder = 1;
        host(0);
        sMs += 60 * 1000;
        join(3, 3, "Luigi", 1);
        sMs += 60 * 1000;
        split(3, 3, 2);
        split(1, 1, 2);
        split(1, 1, 3);
        split(1, 1, 4);
        sMs += 15 * 1000;
        if (i == 0) {
            leave(1, 1);
        } else {
            game(0);
            placeGone(1);
        }
        r = row("Luigi", &rows);
        game(0);
        CHECK(R.runners[3].r.splits == 1 && R.runners[1].r.splits == 3 && rows == 2,
              "a namesake left (%s): %d splits, his %d, %d rows", i ? "dropped" : "said so", R.runners[3].r.splits,
              R.runners[1].r.splits, rows);
        split(3, 3, 3);
        game(0);
        CHECK(R.runners[3].r.splits == 2 && R.runners[3].r.splitArg == 3, "... then his own chapter 3: %d splits, chapter %d",
              R.runners[3].r.splits, R.runners[3].r.splitArg);
    }
    printf("online_party_test (race room): %d checks, %d failed\n", sChecks, sFailed);
    return sFailed != 0;
}

#elif PART == 4

static int sRaceId, sMode, sHard, sStory = 1, sRefused = -1, sNotices;
static const char* sSaid;
int portRaceRunning(void) {
    return sRaceId != 0;
}
unsigned portRaceId(void) {
    return (unsigned)sRaceId;
}
int portRaceCourse(void) {
    return 0;
}
void portRaceCourseRefused(int refused) {
    sRefused = refused;
}
int portSaveStateSupported(void) {
    return 1;
}
int portHardcoreActive(void) {
    return sHard;
}
const char* portPracticeModeRefusal(void) {
    return sMode ? "Not in a mode." : NULL;
}
int portStoryPast(int story) {
    (void)story;
    return sStory;
}
void portCoopNotice(const char* english) {
    sSaid = english;
    sNotices++;
}

static void frames(int n) {
    while (n-- > 0) {
        raceRoomFrame();
    }
}

static void race(int id, int mode, int hard, int story) {
    memset(&S, 0, sizeof(S));
    S.course = -1;
    sRaceId = id;
    sMode = mode;
    sHard = hard;
    sStory = story;
    sRefused = -1;
    sNotices = 0;
    sSaid = "";
    frames(30);
}

int main(void) {
    int i;
    memset(&sGame, 0, sizeof(sGame));
    for (i = 0; i < COURSES; i++) { /* (the rooms aren't walked here) */
        sRoutes[i].ready = 1;
        sRoutes[i].count = 2;
    }
    race(1, 0, 0, 1);
    CHECK(S.state == PORT_COURSE_STARTING && sNotices == 0 && sRefused != 1, "a free runner: state %d, said %d times", S.state,
          sNotices);
    race(2, 0, 0, 0);
    CHECK(S.state == PORT_COURSE_OFF && sNotices == 1 && !strcmp(sSaid, "This course opens later in the story."),
          "the story isn't that far: said '%s', %d times", sSaid, sNotices);
    CHECK(sRefused == 1, "the story isn't that far: the board isn't told");
    race(3, 0, 1, 1);
    CHECK(S.state == PORT_COURSE_OFF && sNotices == 1 && !strcmp(sSaid, "Not on a hardcore file."),
          "a hardcore file: said '%s', %d times", sSaid, sNotices);
    race(4, 1, 0, 1);
    CHECK(S.state == PORT_COURSE_OFF && sNotices == 1 && sRefused == 1, "a runner in a mode: said %d times, the board %d",
          sNotices, sRefused);
    sMode = 0;
    frames(1);
    CHECK(S.state == PORT_COURSE_STARTING && sNotices == 2 && sRefused == 0,
          "the mode left: state %d, said %d times, the board %d", S.state, sNotices, sRefused);
    frames(30);
    CHECK(sNotices == 2, "said again: %d times", sNotices);
    race(5, 1, 0, 1);
    sRaceId = 0; /* (the race stopped meanwhile) */
    sMode = 0;
    frames(30);
    CHECK(S.state == PORT_COURSE_OFF, "the race over as the mode is left: the course starts");
    race(6, 0, 0, 1);
    S.raceId = 0; /* (an earlier course still sets up as the race starts) */
    S.state = PORT_COURSE_LEAVING;
    frames(5);
    CHECK(S.raceId == 0 && sNotices == 0, "an earlier course ends: the race marked as done");
    S.state = PORT_COURSE_OFF;
    frames(1);
    CHECK(S.state == PORT_COURSE_STARTING, "an earlier course over: state %d", S.state);
    printf("online_party_test (time trial): %d checks, %d failed\n", sChecks, sFailed);
    return sFailed != 0;
}

#elif PART == 5

#include "pmario_sound.h" /* PSND_FLAG_MUTE_DOOR_SFX */

/* the game around the raid: where the guest stands, whether they are free there, what the room is */
static MarioWork sMario;
static PouchData sPouch;
static int sCtrl = 1, sInside, sCoop, sWorld, sPending, sAskedFree, sHostThere = 1;
static const char* sRefusal;
static SsPeer sHostSees;
static char sTo[16], sBy[16];
static Vec sRespawn;
MarioWork* marioGetPtr(void) {
    return &sMario;
}
PouchData* pouchGetPtr(void) {
    return &sPouch;
}
s32 psndGetFlag(void) {
    return sInside ? PSND_FLAG_MUTE_DOOR_SFX : 0;
}
int portPartyFieldReady(void) {
    return sCtrl;
}
const char* portModeStartRefusal(void) {
    return sInside ? "Step outside first." : sRefusal;
}
const PortModeStatus* portModeStatus(void) {
    static PortModeStatus s;
    return &s;
}
int portStateSyncCoopGuest(void) {
    return sCoop;
}
int portStateSyncHostWorld(void) {
    return sWorld;
}
static int sWatch; /* they only watch */
int portStateSyncWatcher(void) {
    return sWatch;
}
int portStateSyncPartyRole(void) {
    return sHostThere ? 2 : 0;
}
static int sKeysGiven;
void ssKeysGive(void) { /* (statesync_party_pc.inc: the guest's keys, which the sync holds in the host's adventure) */
    sKeysGiven++;
}
static int sShared; /* the battle here is one with the host's (statesync_battle_pc.c) */
int portStateSyncSharedBattle(void) {
    return sShared;
}
BattleWork* _battleWorkPointer;
static int sSaidPieces, sSaidCoins; /* what the raid says it paid this player alone */
#ifdef BEFORE_PAID_COINS
void portStateSyncPaid(int starPieces) {
    sSaidPieces += starPieces;
}
#else
#ifdef BEFORE_PAID_WEEK
void portStateSyncPaid(int starPieces, int coins) {
#else
void portStateSyncPaid(int starPieces, int week, int coins) {
    (void)week;
#endif
    sSaidPieces += starPieces;
    sSaidCoins += coins;
}
#endif
s32 pouchAddCoin(s32 coins) {
    sPouch.coins = (s16)(sPouch.coins + coins > 999 ? 999 : sPouch.coins + coins);
    return sPouch.coins;
}
static EvtWord sOut;
EvtWord evtSetValue(EventEntry* e, EvtWord v, EvtWord value) {
    (void)e;
    (void)v;
    sOut = value;
    return value;
}
const char* portStateSyncPlayerName(int p) {
    (void)p;
    return "";
}
const char* portStateSyncCode(void) {
    return "7K3Q-RXYM";
}
const SsPeer* ssPeerOf(int p) {
    (void)p;
    return &sHostSees;
}
int ssMapNameOk(const char* s, size_t cap) {
    (void)cap;
    return s[0] != '\0';
}
/* the boss's room: map changes asked, scripts begun in it, its enemy; what a raid's end pays and shows */
static int sFades, sScripts, sFoe, sPlayed, sCards, sCardFlags, sCardSays, sShowdown;
/* the link's own state, and the time */
static int sLink;
static unsigned long long sMs;
int portStateSyncPhase(void) {
    return sLink;
}
unsigned long long ssNetMs(void) {
    return sMs;
}
int portLabOn(const char* id) {
    return sShowdown && !strcmp(id, "raid_v2");
}
void portModeFadeToMap(const char* map) {
    (void)map;
    sFades++;
}
EventEntry* evtEntry(void* code, u8 priority, u8 flags) {
    (void)priority;
    (void)flags;
    sScripts += code == (void*)raid_fight_evt;
    return NULL;
}
NpcEntry* npcNameToPtr_NoAssert(const char* name) {
    static NpcEntry sNpc;
    return sFoe && !strcmp(name, "raid_foe") ? &sNpc : NULL;
}
int portModePlayed(const char* mode) {
    (void)mode;
    return ++sPlayed;
}
void portResultsBegin(const char* key, const char* title, int outcome, int flags) {
    (void)key;
    (void)title;
    sCardSays = outcome;
    sCardFlags = flags;
}
void portResultsShow(int when) {
    (void)when;
    sCards++;
}
int portStateSyncRaidTake(int isFree, int* week, int* players) {
    if (!sPending) {
        return 0;
    }
    sAskedFree = isFree;
    if (!isFree) {
        return 0;
    }
    sPending = 0;
    *week = 41;
    *players = 2;
    return 1;
}
const char* portRoomFirstWay(const char* map) {
    (void)map;
    return "w_bero";
}
void seqSetSeq(SequenceType seq, const char* map, const char* bero) {
    (void)seq;
    snprintf(sTo, sizeof(sTo), "%s", map);
    snprintf(sBy, sizeof(sBy), "%s", bero != NULL ? bero : "");
}
BOOL seqCheckSeq(void) {
    return sTo[0] != '\0' && strcmp(sGame.currentMapName, sTo) != 0; /* (on the way there) */
}
BOOL marioChkCtrl(void) {
    return sCtrl;
}
void N_marioSetBottomlessRespawnPos(f32 x, f32 y, f32 z) {
    sRespawn = (Vec){x, y, z};
}
EvtWord evtGetValue(EventEntry* e, EvtWord v) {
    (void)e;
    return v;
}
const char* portTr(const char* s) {
    return s;
}

static void frames(int n) {
    while (n-- > 0) {
        frameHook();
    }
}

/* the host starts a raid while the guest stands there: 1 they are in it */
static int raid(int inside, int ctrl, const char* refusal, int coop, int world) {
    if (sSt.active) {
        finish(2);
    }
    strcpy(gp->currentMapName, "aaa_00");
    sMario.position = (Vec){100.0f, 5.0f, -40.0f};
    sInside = inside;
    sCtrl = ctrl;
    sRefusal = refusal;
    sCoop = coop;
    sWorld = world;
    sHostThere = 1;
    sTo[0] = sBy[0] = '\0';
    sReturnPosAsked = 0;
    sPending = 1;
    sAskedFree = -1;
    memset(&sHostSees, 0, sizeof(sHostSees));
    frames(3);
    return sSt.active;
}

/* the raid's room, then its end: how 0 the fight's script (won), 1 the host's game is back in its own room, 2 the host is
   gone. Then this game where it was sent, Mario where that room put him */
static void ends(int how) {
    EventEntry e;
    EvtWord args[1] = {1};
    int i;
    strcpy(gp->currentMapName, kBosses[sSt.boss].map);
    sInside = 0;
    sHostSees.valid = 1;
    sHostSees.seq = SEQ_GAME;
    strcpy(sHostSees.map, kBosses[sSt.boss].map);
    frames(3);
    if (how == 0) {
        memset(&e, 0, sizeof(e));
        e.args = args;
        evt_raid_battle_end(&e, 1);
    } else {
        strcpy(sHostSees.map, "gor_01");
        sHostThere = how == 1;
        frames(HOST_AWAY_FRAMES + 10);
        sHostThere = 1;
    }
    CHECK(!sSt.active, "the raid's end %d: it goes on", how);
    if (sTo[0] != '\0') {
        strcpy(gp->currentMapName, sTo);
    }
    sMario.position = (Vec){0.0f, 0.0f, 0.0f};
    for (i = 0; i < 3; i++) {
        sCtrl = i > 0;
        frames(1);
    }
}

/* the room's script comes to its fight: 1 it finds the raid's, and makes its enemy */
static int asks(void) {
    EventEntry e;
    EvtWord args[1] = {0};
    memset(&e, 0, sizeof(e));
    e.args = args;
    sOut = -1;
    evt_raid_battle(&e, 1);
    sFoe |= sOut != -1;
    return sOut != -1;
}

/* the boss's room loads: its own script, up to the fight's, which it starts */
static void roomLoads(void) {
    const EvtWord* w = raid_map_init;
    EventEntry e;
    int i;
    memset(&e, 0, sizeof(e));
    sFoe = 0;
    for (i = 0; i < (int)(sizeof(raid_map_init) / sizeof(EvtWord)) - 1; i++) {
        if (w[i] == (EvtWord)EVT_CMD(1, OPCODE_USER_FUNC)) {
            ((s32(*)(EventEntry*, BOOL))w[i + 1])(&e, 1);
        }
    }
}

/* the shared fight's end as the sync has it (statesync_battle_pc.c): with a pad read in the field, no other room asked for,
   it gives back the pouch from before the fight, which is the raid's loadout. The raid's script comes to its end in the
   field's first frame, before that */
static void fightOver(int result, PouchData* before) {
    EventEntry e;
    EvtWord args[1];
    int i;
    s32 done = EVT_RETURN_BLOCK;
    args[0] = result;
    memset(&e, 0, sizeof(e));
    e.args = args;
    strcpy(gp->currentMapName, kBosses[sSt.boss].map);
    sTo[0] = '\0';
    for (i = 0; i < 200; i++) {
        if (sShared && i > 0 && !seqCheckSeq()) {
            sShared = 0;
            sPouch = *before;
        }
        if (done == EVT_RETURN_BLOCK) {
            done = evt_raid_battle_end(&e, i == 0);
        }
        if (i == 60 && sTo[0] != '\0') {
            strcpy(gp->currentMapName, sTo); /* (there) */
        }
        frames(1);
    }
    CHECK(!sSt.active && !sShared, "the fight over (%d): the raid %s", result, sSt.active ? "goes on" : "over");
}

int main(void) {
    int how;
    sPouch.level = 7;
    /* each in their own game: taken along only where a raid of their own could start */
    CHECK(!raid(1, 1, NULL, 0, 0) && sAskedFree == 0 && sPending, "in a house, own games: taken");
    sInside = 0;
    frames(1);
    CHECK(sSt.active && !sPending, "out of the house: not taken");
    CHECK(!raid(0, 0, NULL, 0, 0) && sPending, "in a scene, own games: taken");
    sCtrl = 1;
    frames(1);
    CHECK(sSt.active, "the scene over: not taken");
    CHECK(!raid(0, 1, "Another mode is running: finish it first.", 0, 0) && sPending, "in a mode, own games: taken");
    /* in the host's adventure along with the host's game, wherever their character stands */
    CHECK(raid(1, 0, NULL, 1, 1), "together, in a scene in a house: not taken");
    CHECK(raid(1, 1, NULL, 0, 1), "the host's world held, the link just down: not taken");
    /* the way back: their own room and spot, whatever ended it, and the ground they fall back to */
    for (how = 0; how < 3; how++) {
        CHECK(raid(0, 1, NULL, 0, 0) && sPouch.level == 30, "end %d: not taken, or no loadout lent", how);
        ends(how);
        CHECK(!strcmp(sTo, "aaa_00") && sBy[0] == '\0', "own games, end %d: to '%s' by '%s'", how, sTo, sBy);
        CHECK(sMario.position.x == 100.0f && sMario.position.z == -40.0f && sRespawn.x == 100.0f,
              "own games, end %d: Mario at %.0f %.0f", how, sMario.position.x, sMario.position.z);
        CHECK(sPouch.level == 7, "end %d: level %d, the lent one", how, sPouch.level);
    }
    /* what a win pays: the fight that everyone shares pays each game the same, and is nobody's gain; one this guest fought
       without the host is its own: never asked in (1), its start never shared here, too slow at the gate (2), left out of
       it on the way (3) */
    for (how = 0; how < 4; how++) {
        EventEntry e;
        EvtWord args[1] = {0};
        int i;
        CHECK(raid(0, 1, NULL, 0, 0), "the raid for its coins: not taken");
        sSavedPouch.coins = how != 1 ? 40 : 980;
        memset(&e, 0, sizeof(e));
        e.args = args;
        sOut = -1;
        if (how != 1) { /* (the host's invitation taken: its battle here, through the gate, to its end) */
            strcpy(gp->currentMapName, kBosses[sSt.boss].map);
            sTo[0] = '\0';
            unitSetupPre(NULL, NULL);
            gp->inBattle = 1;
            for (i = 0; i < 20; i++) {
                sShared = how == 0 || (how == 3 && i < 10);
                frames(1);
            }
            gp->inBattle = 0; /* (back in the field: sharing ends only there) */
            frames(1);
            sShared = 0;
            frames(1);
        }
        for (i = 0; i <= RAID_JOIN_FRAMES && sOut < 0; i++) {
            evt_raid_join_host(&e, i == 0);
        }
        CHECK(sOut == (how != 1), "how %d: the fight is %d", how, (int)sOut);
        sSaidPieces = sSaidCoins = 0;
        ends(0);
        CHECK(sPouch.coins == (how != 1 ? 90 : 999), "how %d: %d coins", how, sPouch.coins);
        CHECK(sSaidCoins == (how == 0 ? 0 : how == 1 ? 19 : 50) && sSaidPieces == 0, "how %d: said as its own gain: %d coins", how,
              sSaidCoins);
    }
    /* who only watches: along with the host's game without keys of their own, never in a fight of their own, paid nothing,
       and out of it a few seconds after a host who was never seen in the boss's room */
    sWatch = 1;
    CHECK(raid(1, 0, NULL, 0, 0), "watching, just come in: not taken");
    sSavedPouch.coins = 40;
    {
        EventEntry e;
        EvtWord args[1] = {0};
        int i;
        memset(&e, 0, sizeof(e));
        e.args = args;
        sOut = -1;
        for (i = 0; i <= RAID_JOIN_FRAMES + 60 && sOut < 0; i++) {
            evt_raid_join_host(&e, i == 0);
        }
        CHECK(sOut == -1, "watching, the host's fight not come into: a fight of their own begins");
    }
    ends(0);
    CHECK(sPouch.coins == 40, "watching, the raid won: %d coins", sPouch.coins);
    CHECK(raid(0, 0, NULL, 0, 0), "watching again: not taken");
    sHostSees.valid = 1;
    sHostSees.seq = SEQ_GAME;
    strcpy(sHostSees.map, "gor_01");
    frames(HOST_AWAY_FRAMES + 10);
    CHECK(!sSt.active, "watching, the raid over before they were in it: it goes on here");
    /* told of it in the boss's room: their game went there after the host's before the word came. Its script asks for the
       fight once, wherever it is then, and again where the room is loaded again, but never after the fight */
    sShowdown = 1;
    for (how = 0; how < 2; how++) { /* (1: the room's script was still to come to it as the word came) */
        const char* there = kBosses[portRaidOfWeek(41, NULL, NULL)].map;
        int n;
        CHECK(raid(0, 0, NULL, 0, 0), "watching, a raid before: not taken");
        ends(2);
        strcpy(gp->currentMapName, there);
        sTo[0] = '\0';
        roomLoads();
        CHECK(how == 1 || !asks(), "no raid, and its fight is asked for");
        sHostThere = 1;
        memset(&sHostSees, 0, sizeof(sHostSees));
        sPending = 1;
        sFades = sScripts = sCards = sPlayed = 0;
        frames(3);
        CHECK(sSt.active, "watching, told in the boss's room: not taken");
        if (sFades != 0) { /* (the room's old script wakes before the change it is taken out by) */
            (void)(how == 1 && asks());
            roomLoads();
            sScripts++;
        }
        n = how == 1 && sFades == 0 ? asks() : 0;
        while (sScripts-- > 0) {
            n += asks();
        }
        CHECK(n == 1 && sFoe, "told in the boss's room (%d): the fight is asked for %d times, its enemy %s", how, n,
              sFoe ? "there" : "gone");
        roomLoads();
        CHECK(asks(), "the room loaded again before the fight (%d): it isn't asked for", how);
        if (how == 0) { /* the host gone before they saw any of it: out of a room with no way out */
            ends(2);
            CHECK(!strcmp(sTo, "gor_01"), "told in the boss's room, the host gone: to '%s'", sTo);
            CHECK(sCards == 0, "a raid whose fight they never saw shows a result");
        } else { /* the fight, the host's game gone in it (they are no watcher then): fought to its end, and won */
            const PortRaidResult last = *portRaidLast();
            sSavedPouch.coins = 40;
            unitSetupPre(NULL, NULL);
            sWatch = 0;
            roomLoads();
            CHECK(!asks(), "after the fight it is asked for again");
            ends(0);
            CHECK(sPouch.coins == 40, "watched, the host gone, won: %d coins", sPouch.coins);
            CHECK(!memcmp(&last, portRaidLast(), sizeof(last)), "a raid only watched is their last raid");
            CHECK(sCards == 0 || (sCardFlags & PORT_RESULTS_NO_RECORDS), "a raid only watched makes a best");
            sWatch = 1;
        }
        CHECK(sPlayed == 0, "a raid only watched counts as played");
    }
    sShowdown = 0;
    /* out of the host's room in the field: no watcher any more, and still nothing played */
    sPlayed = 0;
    CHECK(raid(0, 0, NULL, 0, 0), "watching once more: not taken");
    sWatch = 0;
    ends(2);
    CHECK(sPlayed == 0, "out of the room while watching: it counts as played");
    /* playing along, told of it in the boss's room, where their game went after the host's: their keys are theirs, as after
       a change of room, or their game never asks to come into the host's fight (lateFrame). A watcher's stay the sync's */
    for (how = 0; how < 2; how++) {
        CHECK(raid(0, 0, NULL, 1, 1), "together, a raid before: not taken");
        ends(2);
        strcpy(gp->currentMapName, kBosses[portRaidOfWeek(41, NULL, NULL)].map);
        sTo[0] = '\0';
        roomLoads();
        sWatch = how;
        sKeysGiven = 0;
        sPending = 1;
        frames(3);
        CHECK(sSt.active && sKeysGiven == !how, "%s, told in the boss's room: their keys given %d times",
              how ? "watching" : "together", sKeysGiven);
        ends(2);
        sWatch = 0;
    }
    /* together, where they stood in a house: in by the room's first way, never put on a floor that is off */
    for (how = 0; how < 3; how += 2) {
        sRespawn.x = 0.0f;
        CHECK(raid(1, 1, NULL, 1, 1), "together, in a house: not taken");
        ends(how);
        CHECK(!strcmp(sTo, "aaa_00") && !strcmp(sBy, "w_bero"), "in a house, end %d: to '%s' by '%s'", how, sTo, sBy);
        CHECK(sMario.position.x == 0.0f && sRespawn.x == 0.0f, "in a house, end %d: Mario put back at %.0f", how,
              sMario.position.x);
    }
    /* ... and with the host back in the field: where the host is */
    CHECK(raid(0, 1, NULL, 1, 1), "together: not taken");
    ends(1);
    CHECK(!strcmp(sTo, "gor_01"), "together, the host back in gor_01: to '%s'", sTo);
    /* the file is the player's own after a fight shared with the host: never the lent loadout, which the battle had kept */
    sWatch = 0;
    for (how = 0; how < 2; how++) {
        PouchData lent;
        sPouch.level = 7;
        sPouch.coins = 40;
        CHECK(raid(0, 1, NULL, 0, 0) && sPouch.level == 30, "the raid for its loadout: not taken");
        lent = sPouch;
        strcpy(gp->currentMapName, kBosses[sSt.boss].map);
        unitSetupPre(NULL, NULL);
        sShared = 1;
        fightOver(how == 0 ? 1 : 3, &lent);
        CHECK(sPouch.level == 7 && sPouch.coins == (how == 0 ? 90 : 40), "a shared fight %s: the file has level %d, %d coins",
              how == 0 ? "won" : "lost", sPouch.level, sPouch.coins);
    }
    /* what the card says: a fight that ended here as run away, or a host's raid over with no fight's end here, came out
       nobody here knows how. Who only watched has no card then */
    sShowdown = 1;
    for (how = 0; how < 8; how++) {
        static const char* const kHow[] = {"lost", "cut short", "the host back", "the host gone"};
        const int k = how & 3;
        PouchData lent;
        sWatch = how >> 2;
        CHECK(raid(0, 1, NULL, 0, 0), "the raid for its card: not taken");
        lent = sPouch;
        strcpy(gp->currentMapName, kBosses[sSt.boss].map);
        unitSetupPre(NULL, NULL);
        sCards = 0;
        if (k < 2) {
            fightOver(k == 0 ? 3 : 4, &lent);
        } else {
            ends(k - 1);
        }
        CHECK(sCards == (k == 0 || !sWatch), "%s, %s: %d cards", sWatch ? "watched" : "fought", kHow[k], sCards);
        CHECK(sCards == 0 || sCardSays == (k == 0 ? PORT_RESULTS_LOST : PORT_RESULTS_LEFT), "fought, %s: the card says %d",
              kHow[k], sCardSays);
    }
    sShowdown = 0;
    sWatch = 0;
    /* the link gone before the fight and made again (a phone from Wi-Fi to mobile data): waited for, ten seconds; failed
       for good: two */
    for (how = 0; how < 3; how++) {
        static const int kMs[] = {6000, 11000, 3000};
        int i;
        CHECK(raid(0, 1, NULL, 0, 0), "the raid for its link: not taken");
        strcpy(gp->currentMapName, kBosses[sSt.boss].map);
        sTo[0] = '\0';
        sHostThere = 0;
        sLink = how == 2 ? PORT_SYNC_FAILED : PORT_SYNC_WAITING;
        for (i = 0; i < kMs[how]; i += 16) {
            sMs += 16;
            frames(1);
        }
        CHECK(sSt.active == (how == 0), "the link gone %d ms (%d): the raid %s", kMs[how], sLink, sSt.active ? "goes on" : "over");
        sHostThere = 1;
        sLink = PORT_SYNC_LINKED;
    }
    /* a slow host: a minute in the boss's room before its fight. The guest waits for it, and 25 seconds more once it is in a
       fight this guest wasn't asked into */
    CHECK(raid(0, 1, NULL, 0, 0), "the raid of a slow host: not taken");
    {
        EventEntry e;
        EvtWord args[1] = {0};
        int i;
        memset(&e, 0, sizeof(e));
        e.args = args;
        sHostSees.valid = 1;
        sHostSees.seq = SEQ_GAME;
        strcpy(sHostSees.map, kBosses[sSt.boss].map);
        sOut = -1;
        for (i = 0; i < 50 * 60; i++) {
            evt_raid_join_host(&e, i == 0);
        }
        CHECK(sOut == -1, "the host there for 50 seconds, its fight to come: a fight of their own begins");
        sHostSees.inBattle = 1;
        for (i = 0; i <= RAID_JOIN_FRAMES && sOut < 0; i++) {
            evt_raid_join_host(&e, 0);
        }
        CHECK(sOut == 0, "the host in its fight for 25 seconds: still waited for");
    }
    printf("online_party_test (raid): %d checks, %d failed\n", sChecks, sFailed);
    return sFailed != 0;
}
#elif PART == 6
static const char* sNo; /* portRoomWarpRefusal's */
const char* portRoomWarpRefusal(void) {
    return sNo;
}
static PortModeStatus sStatus;
const PortModeStatus* portModeStatus(void) {
    return &sStatus;
}
static int sStory;
void swByteSet(s32 index, s32 value) {
    if (index == 0) {
        sStory = value;
    }
}
static int sChanges;
void seqSetSeq(SequenceType seq, const char* map, const char* beroName) {
    (void)map;
    (void)beroName;
    sChanges += seq == SEQ_MAP_CHANGE;
}
int main(void) {
    const char* why = NULL;
    sNo = "Not while playing online.";
    CHECK(!portTrickWarp(0, &why) && why == sNo, "in a room the warp begins (said: %s)", why != NULL ? why : "nothing");
    portTricksFrame();
    CHECK(sStory == 0 && sChanges == 0, "in a room it moves the story to %d", sStory);
    CHECK(portTrickSaveHere("here", &why), "in a room a spot can't be kept: %s", why);
    sNo = NULL;
    CHECK(portTrickWarp(0, &why), "alone it is refused: %s", why != NULL ? why : "");
    sNo = "Not while playing online."; /* (the room begins before the warp does) */
    portTricksFrame();
    CHECK(sStory == 0 && sChanges == 0, "a room begun meanwhile: it moves the story to %d", sStory);
    portTricksFrame();
    sNo = NULL;
    portTricksFrame();
    CHECK(sStory == 0 && sChanges == 0, "it goes on by itself after the room");
    CHECK(portTrickWarp(0, &why), "alone it is refused after a room: %s", why != NULL ? why : "");
    portTricksFrame();
    CHECK(sStory == STORY_STG1_01_THE_FLIP_BRIDGE && sChanges == 1, "alone: the story %d, %d map changes", sStory, sChanges);
    printf("online_party_test (Trick practice): %d checks, %d failed\n", sChecks, sFailed);
    return sFailed != 0;
}
#endif
