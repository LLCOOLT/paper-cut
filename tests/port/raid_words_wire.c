/* raid_words_test's way between its two games: the step message itself (statesync_battle_pc.c battleStep, the real code):
 * player 1's game makes it at a gate, its raid's words behind the snapshot's units; the other takes it as it came. */
#ifndef TTYD_BACKEND_AURORA
#define TTYD_BACKEND_AURORA 1 /* (raids are the windowed build's; the code is the same) */
#endif
#include "../../port/src/common/statesync_battle_pc.c"

static uint8_t sOut[sizeof(Step)];
static size_t sOutN;

void ssBattleSendTo(unsigned mask, int type, const void* p, size_t n) {
    (void)mask, (void)type;
    if (n >= sizeof(Hdr) && ((const Hdr*)p)->kind == B_STEP && n <= sizeof(sOut)) {
        memcpy(sOut, p, n);
        sOutN = n;
    }
}
void ssLog(const char* f, ...) { (void)f; }
int ssNetMe(void) { return B.mySlot + 1; }
int ssNetIsHost(void) { return B.iAmA; }
int ssNetLinked(int p) { (void)p; return 1; }
unsigned long long ssNetMs(void) { return 1000; }
int ssCorruptDue(const char* kind, unsigned when, char* arg, size_t cap) { (void)kind, (void)when, (void)arg, (void)cap; return 0; }
unsigned portRandState(void) { return 7; }
void portRandSetState(unsigned s) { (void)s; }
unsigned portMembersGamesWorn(void) { return 0; }
int portBrothersOn(void) { return 0; }
int portCoopExtraUnit(const void* u) { (void)u; return 0; }
void portNetFaultsBattleStep(unsigned s) { (void)s; }
void ssLifecycleBattleStep(unsigned s) { (void)s; }

/* this game is player 1's (a), or the other, in the shared battle at that step */
void raidWireSide(int a, unsigned step) {
    storeClear();
    memset(&B, 0, sizeof(B));
    B.id = 9;
    B.iAmA = a;
    B.mySlot = a ? 0 : 1;
    B.state = ST_SHARED;
    B.parts = 2;
    B.slotPlayer[0] = 1;
    B.slotPlayer[1] = 2;
    B.present = 3;
    B.step = step;
}

/* player 1's game at a step's gate: the message it sends */
size_t raidWireOut(void* work, unsigned step, uint8_t* to, size_t cap) {
    raidWireSide(1, step);
    sOutN = 0;
    (void)portStateSyncBattleStep(work, 1, 5);
    if (sOutN > cap) {
        return 0;
    }
    memcpy(to, sOut, sOutN);
    return sOutN;
}

/* the other game at the same gate with that message; words 0: as 0.7.1 sends it, the units alone. Its verdict (player
   1's, 5), -1 when it wasn't taken */
int raidWireIn(void* work, unsigned step, const uint8_t* p, size_t n, int words) {
    Step m;
    raidWireSide(0, step);
    memcpy(&m, p, offsetof(Step, u));
    if (!words) {
        n = offsetof(Step, u) + (size_t)m.nUnits * sizeof(SnapUnit);
    }
    ssBattleRel(1, SS_R_BATTLE, p, n);
    return portStateSyncBattleStep(work, 1, -1);
}
