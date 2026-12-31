/* Native test: a co-op room whose host is in a mode, a chapter played again or a special place's visit (statesync_pc.c with
 * its parts, the real code). What the host's game has in memory isn't the adventure then, so: no copy of it goes to a
 * guest, the room can't be passed on, a Leave ends it, and every guest is told that nobody comes after the host, one who
 * came while the mode was on too. Then the same words at the guest, as the relay's day ends: his copy of the adventure is
 * made from his game after a record, and never after "nobody". With the mode over all of it is as before, at once. */
#define TTYD_BACKEND_AURORA 1 /* (the build with the modes; its controllers have more buttons: none is pressed here) */
#define PADGetIndexForPort(port) (port)
#define extButton button
#include "../../port/src/common/statesync_pc.c"

static GlobalWork sGp;
GlobalWork* gp = &sGp;
static PouchData sPouch;
static BadgeShopWork sShops;
BadgeShopWork* bdsw = &sShops;
static PiantaParlorWork sParlor;
PiantaParlorWork* yuwp = &sParlor;

static int sHost, sLinked, sModeOn, sVisitOn, sChapterOn, sDayOver;
static int sWords, sCopies, sImages, sKept; /* sent: the hand-off's words, the copies; asked for: live images; written: a copy */
static uint8_t sWord[SUCC_LEN];
static int sFailed;

PouchData* pouchGetPtr(void) { return &sPouch; }
SequenceType seqGetSeq(void) { return SEQ_GAME; }
BOOL seqCheckSeq(void) { return 0; }
int portModeLending(void) { return sModeOn ? PORT_LEND_MAP : 0; }
int portSpecialLending(void) { return sVisitOn; }
int portChapterActive(void) { return sChapterOn; }
int portTitleTempFile(void) { return 0; }
int portRaidActive(void) { return 0; }
int portVersusBusy(void) { return 0; }
int portLuaPartyHolds(void) { return 0; }
int portRogueNetApart(void) { return 0; }
int portRogueNetModeFloor(void) { return 0; }
int portLabOn(const char* lab) { (void)lab; return 1; }
int portLuigiChallengeRealBp(int bp, const u8* words) { (void)words; return bp; }
int portCardLiveImage(uint8_t* image) { memset(image, 1, PORT_CARD_SLOT_SIZE); sImages++; return 1; }
int portCoopCopyWriteAs(const char* owner, const char* room, const unsigned char* image, size_t n, uint64_t session,
                        int own, int played) {
    (void)owner, (void)room, (void)image, (void)n, (void)session, (void)own, (void)played;
    sKept++;
    return 1;
}
int portCardSlotFromImage(const u8* image, void* slot) { (void)image, (void)slot; return 0; }
void ssLog(const char* format, ...) { (void)format; }
int ssNetMe(void) { return sHost ? 1 : 2; }
int ssNetIsHost(void) { return sHost; }
int ssNetConnected(void) { return 1; }
int ssNetRoom(void) { return 1; }
int ssNetSelfDown(void) { return 0; }
int ssNetDayOver(void) { return sDayOver; }
int ssNetLinked(int p) { return sHost ? p == 2 && sLinked : p == 1; }
unsigned ssNetHostN(void) { return 1; }
unsigned long long ssNetMs(void) { return 100000; }
uint64_t ssNetSessionOf(int p) { return (uint64_t)p; }
uint64_t ssNetSessionOwn(void) { return 9; }
const char* ssNetCode(void) { return "ABCDEFGH"; }
const char* ssNetListName(void) { return ""; }
void ssNetSuccessor(int named, int soonest, int longest) { (void)named, (void)soonest, (void)longest; }
void ssNetHostSucc(const uint8_t* order, int n) { (void)order, (void)n; }
void ssNetHostPass(int to) { (void)to; }
int ssNetResumeInfo(SsNetResume* r) {
    memset(r, 0, sizeof(*r));
    r->host = r->room = 1;
    snprintf(r->where, sizeof(r->where), "ABCDEFGH");
    return 1;
}
void ssNetSendRelTo(int player, int type, const void* p, size_t n) {
    if (player != 2 && player != SS_ALL) {
        return;
    }
    if (type == SS_R_COOP_SAVE) {
        sCopies++;
    } else if (type == SS_R_HANDOFF_WORD && n >= SUCC_LEN) {
        memcpy(sWord, p, SUCC_LEN);
        sWords++;
    }
}
int ssBattleBusy(void) { return 0; }
int portOnl(int which) { (void)which; return 1; }
int portCoinCap(void) { return 999; }
int portPm64GswOwn(int gswIndex) { (void)gswIndex; return 0; }
int portBadgeComboGswOwn(int i) { (void)i; return 0; }
void portCoopNotice(const char* english) { (void)english; }
void pouchReviseMarioParam(void) {}
void pouchRevisePartyParam(void) {}
int ssBattleHeld(void) { return 0; }
int ssScenePulled(void) { return 0; }

static void want(const char* when, const char* what, int got, int wanted) {
    if (got != wanted) {
        printf("mode_lent_test: FAILED: %s: %s: %d, not %d\n", when, what, got, wanted);
        sFailed++;
    }
}

/* some seconds of the host's game (what it does each frame for its guests' copies and for who comes after it) */
static void hostPlays(int frames) {
    sWords = sCopies = sImages = 0;
    while (frames-- > 0) {
        G.frame++;
        coopSaveFrame();
        succHostFrame();
    }
}

static void room(void) {
    memset(&G, 0, sizeof(G));
    memset(&C, 0, sizeof(C));
    memset(&SC, 0, sizeof(SC));
    memset(&H, 0, sizeof(H));
    memset(&sSaveOut, 0, sizeof(sSaveOut));
    sHost = sLinked = 1;
    sModeOn = sVisitOn = sChapterOn = 0;
    G.on = G.checked = G.baseline = 1;
    G.seq = SEQ_GAME;
    G.pl[2].info.valid = 1;
    G.pl[2].info.coop = 1;
    G.pl[2].info.seq = SEQ_GAME;
    G.pl[2].lastAt = ssNetMs();
    C.pick = PICK_TOGETHER;
    C.seat[2] = 2;
    H.can[2] = 1;
    snprintf(gp->currentMapName, sizeof(gp->currentMapName), "gor_01");
}

/* the last word sent, at a guest whose host's link goes with the relay's day: 1 he makes a copy from his game */
static int guestAtDayEnd(int heard) {
    memset(&SC, 0, sizeof(SC));
    memset(&H, 0, sizeof(H));
    sHost = sDayOver = 0;
    dayOverFrame();
    C.was = 1;
    W.have = 1;
    if (heard) {
        succRel(1, sWord, sizeof(sWord));
    }
    sKept = 0;
    sDayOver = 1;
    dayOverFrame();
    sDayOver = 0;
    W.have = 0;
    return sKept;
}

static void lent(const char* when, int* on) {
    const char* why = NULL;
    /* a guest who knows who comes after the host, as the mode begins */
    room();
    hostPlays(60);
    want(when, "before it, a copy", sCopies, 1);
    want(when, "before it, who comes after the host", sWord[HO_HEAD], 2);
    want(when, "before it, the room can be passed on", hoCheck(2, 0) == NULL, 1);
    want(when, "before it, a Leave passes the room on", portStateSyncSuccessionCan(0), 1);
    want("a record", "a copy from the guest's game", guestAtDayEnd(1), 1);
    room();
    hostPlays(60);
    *on = 1;
    sSaveOut.lastAt = 0; /* (a copy due) */
    hostPlays(60 * 60 * 4);
    want(when, "copies", sCopies + sImages, 0);
    want(when, "told that nobody comes after the host", sWords > 0 && sWord[HO_HEAD] == 0, 1);
    why = hoCheck(2, 0);
    want(when, "the room is not passed on", why != NULL && strcmp(why, "Not while another mode runs.") == 0, 1);
    want(when, "a Leave passes the room on", portStateSyncSuccessionCan(0), 0);
    want(when, "a copy from the guest's game", guestAtDayEnd(1), 0);
    /* the mode over */
    room();
    *on = 1;
    hostPlays(60);
    *on = 0;
    hostPlays(31);
    want(when, "after it, a copy at once", sCopies, 1);
    want(when, "after it, who comes after the host", sWord[HO_HEAD], 2);
    /* one who comes while it is on */
    room();
    *on = 1;
    sLinked = 0;
    hostPlays(60);
    want(when, "words with nobody there", sWords, 0);
    sLinked = 1;
    memset(sWord, 0xFF, sizeof(sWord));
    hostPlays(60);
    want(when, "a guest who came meanwhile is told", sWords == 1 && sWord[0] == HO_SUCC && sWord[HO_HEAD] == 0, 1);
    want(when, "... and makes no copy from his game", guestAtDayEnd(1), 0);
    *on = 0;
}

int main(void) {
    lent("a mode's map", &sModeOn);
    lent("a visit", &sVisitOn);
    lent("a chapter played again", &sChapterOn);
    want("a guest who heard nothing (a host from before 0.7.1)", "a copy from his game", guestAtDayEnd(0), 1);
    printf(sFailed ? "mode_lent_test: %d FAILED\n" : "mode_lent_test: ok\n", sFailed);
    return sFailed != 0;
}
