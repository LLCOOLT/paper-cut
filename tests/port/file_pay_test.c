/* A one-time reward is the file's once a save has it, and until then offered again to a file that never got it
 * (port/include/port/file_pay.h; the raid's week and the Playbill's gifts, in the file's own flags). The modes' own code
 * pays here: file_pay_career.c, file_pay_tower.c, file_pay_raid.c and playbill_aurora.c, over a small game of a pouch
 * and flags. */
#include "port/file_pay.h"
#include "port/playbill.h"
#include "data/item_data.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "manager/evtmgr_cmd.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void payCareerLeave(int coins);
void payCareerStart(void);
void payCareerFrame(void);
void payCareerOver(void);
void payCareerNew(void);
int payCareerOffers(void);
void payTowerClimb(void);
void payTowerAct(int act);
void payTowerFell(int floor);
void payTowerStart(void);
void payTowerFrame(void);
void payRaidWin(int week);

/* --- the game --- */

static GlobalWork sGame;
GlobalWork* gp = &sGame;
static PouchData sPouch;
static const char* sFileId = "one"; /* the file played, "" the title's own */
static int sRoom;                     /* 1 a guest in another player's adventure, 2 that room taken over */

typedef struct Save {
    u32 flags[256];
    u8 bytes[sizeof(((GlobalWork*)0)->gsw)];
    PouchData pouch;
    const char* id;
} Save;

PouchData* pouchGetPtr(void) { return &sPouch; }
BOOL pouchGetItem(ItemType item) {
    if (item == ITEM_STAR_PIECE) {
        sPouch.starPieceCount++;
    } else if (item == ITEM_SHINE_SPRITE) {
        sPouch.shineSpriteCount++;
    } else {
        int i;
        for (i = 0; i < MAX_BADGES; i++) {
            if (sPouch.badges[i] == 0) {
                sPouch.badges[i] = (s16)item;
                return TRUE;
            }
        }
        return FALSE;
    }
    return TRUE;
}
s32 pouchAddCoin(s32 n) { return sPouch.coins = (s16)(sPouch.coins + n); }
s16 pouchAddStarPiece(s16 n) { return sPouch.starPieceCount = (s16)(sPouch.starPieceCount + n); }
BOOL swGet(s32 f) { return (sGame.gswf[f / 32] >> (f % 32)) & 1; }
void swSet(s32 f) { sGame.gswf[f / 32] |= 1u << (f % 32); }
void swClear(s32 f) { sGame.gswf[f / 32] &= ~(1u << (f % 32)); }
BOOL marioChkKey(void) { return TRUE; }
s32 swByteGet(s32 i) { return sGame.gsw[i]; }
void swByteSet(s32 i, s32 v) { sGame.gsw[i] = (u8)v; }
SequenceType seqGetSeq(void) { return SEQ_GAME; }
int portFileInPlay(void) { return sFileId[0] != '\0'; }
int portFileSlot(void) { return 0; }
int portStateSyncCopyHeld(void) { return sRoom != 0; }
int portStateSyncCopyKept(void) { return sRoom == 2; }
EvtWord evtGetValue(EventEntry* event, EvtWord index) { /* (an act's battle: won) */
    (void)event;
    (void)index;
    return 1;
}
int portCardSlotId(int slot, char* out, int size) {
    (void)slot;
    return snprintf(out, (size_t)size, "%s", sFileId);
}
const char* portSettingsUserPath(void) { return "."; }
FILE* portFopen(const char* path, const char* mode) { return fopen(path, mode); }
static const char* sHeld = ""; /* the file another program has open */
static int sWasAsked;
static int sRace; /* a race against a recording's ghost: its game, not the player's */
static int sFull; /* the disk */
FILE* portKeptOpen(const char* path, const char* mode, int* read) {
    *read = strcmp(path, sHeld) != 0;
    sWasAsked |= !*read;
    return *read ? fopen(path, mode) : NULL;
}
int portKeptHeld(const char* path) { return strcmp(path, sHeld) == 0 && sWasAsked; }
FILE* portFileWriteOpen(const char* path, const char* mode) { /* (never over one that couldn't be read) */
    return sFull || portKeptHeld(path) ? NULL : fopen(path, mode);
}
/* (what couldn't be written, asked again each second and as the program is closed: record_file_pc.c) */
static void (*sOwedAgain[8])(void);
static int sOwedCount;
void portRecordOwedDevice(void (*again)(void)) {
    int i;
    for (i = 0; i < sOwedCount && sOwedAgain[i] != again; i++) {
    }
    if (i == sOwedCount && i < 8) {
        sOwedAgain[sOwedCount++] = again;
    }
}
static void owedAsk(void) {
    void (*all[8])(void);
    const int n = sOwedCount;
    memcpy(all, sOwedAgain, sizeof(all));
    sOwedCount = 0;
    for (int i = 0; i < n; i++) {
        all[i]();
    }
}
int portReplayApart(void) { return sRace; }
int portFileWriteClose(FILE* f, const char* path) {
    (void)path;
    return fclose(f) == 0;
}
int portFileWriteAll(const char* path, const void* data, size_t size) {
    FILE* f = fopen(path, "wb");
    const int ok = f != NULL && fwrite(data, 1, size, f) == size;
    return f != NULL && fclose(f) == 0 && ok;
}
/* (the achievements' counters: on the disk as they are raised) */
static struct {
    const char* key;
    int value;
} sCounter[64];
int portAchievementCounter(const char* key) {
    int i;
    for (i = 0; i < 64 && sCounter[i].key != NULL; i++) {
        if (strcmp(sCounter[i].key, key) == 0) {
            return sCounter[i].value;
        }
    }
    return 0;
}
void portAchievementCounterMax(const char* key, int value) {
    int i;
    for (i = 0; i < 64 && sCounter[i].key != NULL && strcmp(sCounter[i].key, key) != 0; i++) {
    }
    if (i < 64 && value > sCounter[i].value) {
        sCounter[i].key = key;
        sCounter[i].value = value;
    }
}

static void frame(void) {
    payCareerFrame();
    payTowerFrame();
}

static Save save(int onCard) {
    static Save s;
    memcpy(s.flags, sGame.gswf, sizeof(s.flags));
    memcpy(s.bytes, sGame.gsw, sizeof(s.bytes));
    s.pouch = sPouch;
    s.id = sFileId;
    if (onCard) {
        portFilePaySaving();
        portFilePaySaved();
        frame();
    }
    return s;
}

static void load(const Save* s) {
    memcpy(sGame.gswf, s->flags, sizeof(s->flags));
    memcpy(sGame.gsw, s->bytes, sizeof(s->bytes));
    sPouch = s->pouch;
    sFileId = s->id;
    frame();
}

/* the program closed and started again */
static void restart(void) {
    payCareerStart();
    payTowerStart();
}

static void clean(void) {
    static const char* const kFiles[] = {"glitz_career.bin", "paper_tower2.txt", "paper_tower.txt", "playbill.txt",
                                         "glitz_record.bin"};
    unsigned i;
    for (i = 0; i < sizeof(kFiles) / sizeof(kFiles[0]); i++) {
        remove(kFiles[i]);
    }
    memset(&sGame, 0, sizeof(sGame));
    memset(&sPouch, 0, sizeof(sPouch));
    memset(sCounter, 0, sizeof(sCounter));
    snprintf((char*)sGame.playerName, sizeof(sGame.playerName), "Mario");
    sFileId = "one";
    sRoom = 0;
    restart();
}

/* into a room's adventure (1 its guest, 2 this game has taken it over) and back into the player's own file */
static Save room(int how) {
    const Save own = save(0);
    memset(&sGame.gsw, 0, sizeof(sGame.gsw)); /* (the host's words: his marks aren't this player's) */
    memset(&sPouch, 0, sizeof(sPouch));
    sRoom = how;
    frame();
    return own;
}
static void roomLeft(const Save* own) {
    sRoom = 0;
    load(own);
}

/* --- the tests --- */

static int sFailed;

static void check(int ok, const char* what) {
    if (!ok) {
        printf("file_pay_test: FAILED: %s\n", what);
        sFailed++;
    }
}

static int hasBadge(int item) {
    int i, n = 0;
    for (i = 0; i < MAX_BADGES; i++) {
        n += sPouch.badges[i] == item;
    }
    return n;
}

static void career(void) {
    Save old, paid, own;
    clean();
    frame();
    old = save(1);
    payCareerLeave(120);
    check(sPouch.coins == 120 && hasBadge(ITEM_SUPER_APPEAL) == 1 && payCareerOffers() == 0, "career: paid on leaving");
    load(&old);
    check(payCareerOffers() == 1120, "career: a Game Over after leaving, and the savings and the badge are lost");
    payCareerLeave(0);
    check(sPouch.coins == 120 && hasBadge(ITEM_SUPER_APPEAL) == 1, "career: paid again to the file that never got it");
    paid = save(1);
    load(&old);
    check(payCareerOffers() == 0, "career: saved, then an older save loaded: not twice");
    load(&paid);
    /* twice before a save, the program closed, and the file from before both */
    payCareerLeave(30);
    payCareerLeave(40);
    restart();
    load(&paid);
    check(payCareerOffers() == 70, "career: two payments no save had, both the career's again after a new start");
    /* quick resume's save has them: Continue, then a save */
    payCareerLeave(0);
    old = save(0);
    restart();
    load(&old);
    check(payCareerOffers() == 0, "career: Continue has the payment, so it isn't offered again");
    (void)save(1);
    restart();
    load(&paid);
    check(payCareerOffers() == 0, "career: settled by the save after Continue");
    /* another file loaded instead */
    payCareerLeave(50);
    paid.id = "two";
    load(&paid);
    check(payCareerOffers() == 50, "career: another file played, and the first never saved its coins");
    /* the title's own file */
    clean();
    frame();
    sFileId = "";
    payCareerLeave(80);
    check(payCareerOffers() == 1080, "career: nothing sent into the title's own file");
    /* a career over can't be left again: the same file has it at once */
    clean();
    frame();
    old = save(1);
    payCareerOver();
    payCareerLeave(60);
    load(&old);
    frame();
    check(sPouch.coins == 60 && hasBadge(ITEM_SUPER_APPEAL) == 1 && payCareerOffers() == 0,
          "career: over, and what no save had goes into the same file again");
    /* ... but another file is played, and a new career begun: sent home as that one is left */
    clean();
    frame();
    paid = save(1);
    payCareerOver();
    payCareerLeave(60);
    paid.id = "two";
    load(&paid);
    check(sPouch.coins == 0 && payCareerOffers() == 1060, "career: over, its file gone without a save, another played");
    payCareerNew();
    check(payCareerOffers() == 1060, "career: a new one still has what the last one sent home and no save got");
    payCareerLeave(0);
    check(sPouch.coins == 160 && hasBadge(ITEM_SUPER_APPEAL) == 1,
          "career: it goes with the new one's own prizes (the second badge as its 100 coins)");
    load(&paid);
    check(payCareerOffers() == 1060, "career: that too is only given once a save has it");
    /* a new career while the last one's payment waits for a save, and then it is lost */
    clean();
    frame();
    old = save(1);
    payCareerOver();
    payCareerLeave(60);
    payCareerNew();
    load(&old);
    check(payCareerOffers() == 1060, "career: a new one gives back what the last one's file never got");
    /* a career left into a room's adventure taken over: the own file's payment still waits */
    clean();
    frame();
    old = save(1);
    payCareerLeave(60);
    own = room(2);
    payCareerLeave(30);
    check(sPouch.coins == 30 && hasBadge(ITEM_SUPER_APPEAL) == 0, "career: into the adventure kept here");
    roomLeft(&own);
    load(&old);
    check(payCareerOffers() == 1060, "career: a room meanwhile doesn't settle the own file's payment");
}

static void tower(void) {
    Save old, paid, own;
    clean();
    frame();
    old = save(1);
    payTowerClimb();
    check(sPouch.shineSpriteCount == 1, "tower: the first whole climb's Shine Sprite");
    load(&old);
    payTowerClimb();
    check(sPouch.shineSpriteCount == 1, "tower: no save had the Shine Sprite: the next climb gives it");
    paid = save(1);
    payTowerClimb();
    check(sPouch.shineSpriteCount == 1, "tower: once");
    restart();
    load(&paid);
    payTowerClimb();
    check(sPouch.shineSpriteCount == 1, "tower: once, after a new start too");
    load(&old);
    payTowerClimb();
    check(sPouch.shineSpriteCount == 0, "tower: once a device, a save had it");
    clean();
    frame();
    old = save(1);
    payTowerClimb();
    restart();
    load(&old);
    payTowerClimb();
    check(sPouch.shineSpriteCount == 1, "tower: the program closed without a save: the next climb gives it");
    /* a guest climbs with the host: his pouch is the host's, so nothing is given, and this device still has it all */
    clean();
    frame();
    own = room(1);
    payTowerAct(1);
    payTowerClimb();
    check(sPouch.starPieceCount == 0 && sPouch.shineSpriteCount == 0, "tower: nothing into a pouch that is the host's");
    roomLeft(&own);
    payTowerAct(1);
    payTowerClimb();
    check(sPouch.starPieceCount == 1 && sPouch.shineSpriteCount == 1, "tower: a guest's own file still wins them");
    /* a reward no save has yet, then another one in a room taken over */
    clean();
    frame();
    old = save(1);
    payTowerAct(1);
    check(sPouch.starPieceCount == 1, "tower: an act's Star Piece");
    own = room(2);
    payTowerAct(2);
    check(sPouch.starPieceCount == 1, "tower: another act's, into the adventure kept here");
    roomLeft(&own);
    load(&old);
    payTowerAct(1);
    check(sPouch.starPieceCount == 1, "tower: a room meanwhile, and the first act's is still to be won again");
    payTowerAct(2);
    check(sPouch.starPieceCount == 1, "tower: the room's was given for good");
}

/* the file of what was given before held by another program (a cloud folder's, a virus scanner) */
static void towerHeld(void) {
    Save paid;
    clean();
    frame();
    payTowerAct(1);
    payTowerClimb();
    paid = save(1);
    restart();
    sHeld = "./paper_tower2.txt";
    load(&paid);
    payTowerAct(1);
    payTowerAct(2);
    payTowerClimb();
    check(sPouch.starPieceCount == 1 && sPouch.shineSpriteCount == 1, "tower: nothing twice while what was given can't be read");
    sHeld = "";
    sWasAsked = 0;
    frame();
    check(sPouch.starPieceCount == 2 && sPouch.shineSpriteCount == 1, "tower: ... the act won meanwhile once it can be, once");
    paid = save(1);
    restart();
    load(&paid);
    payTowerAct(2);
    check(sPouch.starPieceCount == 2, "tower: ... and that is kept");
}

/* a ghost race begins from the recording's save, whose words have no mark of the player's */
static void race(void) {
    Save own;
    clean();
    frame();
    save(1);
    payTowerAct(1);
    payTowerClimb();
    payCareerLeave(120);
    own = save(0); /* (quick resume's, with them in it) */
    restart();
    sRace = 1;
    memset(&sGame.gsw, 0, sizeof(sGame.gsw));
    memset(&sPouch, 0, sizeof(sPouch));
    frame();
    payTowerAct(2);
    check(sPouch.starPieceCount == 0, "race: no one-time reward into its pouch");
    sRace = 0;
    restart();
    load(&own);
    payTowerAct(1);
    payTowerClimb();
    check(sPouch.starPieceCount == 1 && sPouch.shineSpriteCount == 1, "race: the tower's rewards are the file's still, not given twice");
    check(payCareerOffers() == 0, "race: the career's too");
}

static int inFile(const char* path, const char* text) {
    char all[4096];
    FILE* f = fopen(path, "r");
    const size_t n = f != NULL ? fread(all, 1, sizeof(all) - 1, f) : 0;
    all[n] = '\0';
    if (f != NULL) {
        fclose(f);
    }
    return strstr(all, text) != NULL;
}

/* a climb's results, not written for a full disk or a file held, and a race begun (or a replay watched) before they are */
static void owedInRace(void) {
    clean();
    frame();
    save(1);
    sFull = 1;
    payTowerFell(12);
    payTowerAct(1);
    sRace = 1;
    frame();
    payTowerFell(20); /* (the race's own) */
    owedAsk();
    sFull = 0;
    owedAsk(); /* (the program closed during it, too) */
    check(inFile("paper_tower.txt", "floor 12 "), "tower: a best that waited is written in a race too, and never the race's");
    check(inFile("paper_tower2.txt", "given 1\n"), "tower: ... and what was given");
    sRace = 0;
    restart();
    payTowerFell(3);
    check(inFile("paper_tower.txt", "floor 12 "), "tower: ... and is there after a new start");
}

static void raid(void) {
    Save old;
    clean();
    old = save(1);
    payRaidWin(2921);
    payRaidWin(2921);
    check(sPouch.starPieceCount == 1, "raid: one Star Piece a week");
    load(&old);
    payRaidWin(2921);
    check(sPouch.starPieceCount == 1, "raid: the week's Star Piece again for a file that never got it");
    payRaidWin(2922);
    check(sPouch.starPieceCount == 2, "raid: the next week's");
    payRaidWin(2921);
    check(sPouch.starPieceCount == 2, "raid: none for a week gone by");
    clean();
    portAchievementCounterMax("raid_v2_week", 2922);
    payRaidWin(2921);
    check(sPouch.starPieceCount == 0, "raid: a week given in 0.7.1 stays given");
    clean();
    old = room(1);
    payRaidWin(2921);
    check(sPouch.starPieceCount == 0, "raid: nothing one-time into a pouch that is the host's");
    roomLeft(&old);
    payRaidWin(2921);
    check(sPouch.starPieceCount == 1, "raid: a guest's own file still has the week's");
}

static void gifts(void) {
    Save old, paid;
    const char* why = NULL;
    clean();
    old = save(1);
    portFileWriteAll("./playbill.txt", "own=gift.life\n", 14); /* (bought: read at the first look at it) */
    check(portUnlockClaim("gift.life", &why) && hasBadge(ITEM_LIFE_SHROOM) == 1, "gift: claimed");
    check(!portUnlockClaim("gift.life", &why), "gift: once a file");
    paid = save(1);
    load(&old);
    check(portUnlockClaim("gift.life", &why) && hasBadge(ITEM_LIFE_SHROOM) == 1,
          "gift: a file that never got it (a Game Over, a new game of that name) claims it");
    load(&paid);
    check(!portUnlockClaim("gift.life", &why), "gift: the file that has it, not again");
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    career();
    tower();
    towerHeld();
    race();
    owedInRace();
    raid();
    gifts();
    clean();
    printf(sFailed ? "file_pay_test: %d FAILED\n" : "file_pay_test: ok\n", sFailed);
    return sFailed != 0;
}
