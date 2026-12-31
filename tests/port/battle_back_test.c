/* Native test: who plays a dropped player's fighter in a shared battle, step for step, in every game of the room
 * (statesync_battle_pc.c, the real one: presenceFrame, the gates, the choices, the outcomes, the messages). Two to four
 * games play a small battle (menus, actions with a draw, a command and a Stylish, foes with guards) over lines with their
 * own delay on a clock of the test's; one player's line drops at every moment of a step, for a few lengths, once or twice.
 * Player 1's game plays the fighter meanwhile and gives it back. In every step every game must have the same choice, the
 * same numbers and the same outcomes, whoever made them, and nobody may be given up, wait on a game that waits on them,
 * or lose a turn. Further rounds: a player's choices cut short on their way (no healthy line does it: player 1 plays that
 * turn, and the battle goes on), a versus fight, and turns that are duo moves and Star Power minigames.
 *
 *   battle_back_test          the sweep (some seconds)
 *   battle_back_test <n>      the n-th round alone, its log shown */
#include <stdarg.h>

#include "battle/battle.h"
#define TTYD_BACKEND_AURORA 1 /* (who plays a versus fight's units is the drawn game's: its branches, read here too) */
#include "../../port/src/common/statesync_battle_pc.c"

#define GAMES 4
#define STEPS 400
#define TICK 16
#define TURNS 5

/* ---- the games: each its own copy of what the file keeps, its battle and its place in it ---- */

#define KEPT(X)                                                                                                      \
    X(B) X(sGot) X(sGotN) X(sGotCap) X(sLog) X(sLogN) X(sLogCap) X(sLogBytes) X(sLogLost) X(sPend) X(sMirror)        \
    X(sPace) X(sAct) X(sStepRand) X(sStage) X(sDraw) X(sTeam) X(sStagePrevDiff) X(sStagePrevStep) X(sStagePrevId)

#define FIELD(v) __typeof__(v) k_##v;

typedef struct Rec { /* what a game played in a step */
    int used, unit, act, chosenHere; /* act: the choice (who made it, and when) */
    int how;                         /* what it was: PLAIN, DUO, STAR */
    int rand, draw, ac, style, guard[3];
} Rec;

typedef struct Game {
    KEPT(FIELD)
    __typeof__(sSac) sac; /* (with as many presses as are here: enter) */
    GlobalWork gp;
    PouchData pouch;
    BattleWork work;
    BattleUnit unit[6];
    unsigned rand;
    int out; /* not in the battle yet, or done with it */
    /* its battle: a turn is each fighter's act, then two foes' */
    int at, turn, actor, frame, first, menuOpen, guardAt;
    unsigned long long menuAt, thinkMs;
    int slow; /* it plays one frame in so many */
    int chose; /* the choices it made for its own player */
    struct {
        int frame, remote[2], shared[2], judged[2], final[2], result[2];
    } duo; /* duo_pc.c's sDuo: a half each */
    int star, starFrames, score; /* the minigame: 0 not begun, 1 on, 2 its outcome asked for */
    Rec rec[STEPS];
} Game;

static Game sG[GAMES];
static int sN;      /* games in this round */
static int sNow = -1; /* the one running */
static unsigned long long sMs = 100000; /* the clock: on from round to round */
static uint32_t sId; /* the round's battle */
static int sShow, sBad, sRound, sOnl;
static char sWhy[256];
static int sLinked[GAMES], sDelay[GAMES];
static int sDrop;           /* the game whose line drops in this round */
static unsigned long long sDownTo; /* that line was last down then */
static int sAway = -1;           /* the player who stepped away (their game held, its line kept) */
static unsigned sLateMiss, sInTurn, sHalfMiss;
static int sVersus, sSpecial, sShort; /* the round's: a versus fight; duo moves and minigames; choices cut short */
static uint8_t sBack[STEPS]; /* the steps given back in the turn itself */
static unsigned sBackDuo, sBackStar; /* ... whose turn was a duo move, a minigame */
static uint8_t sCut[STEPS]; /* the steps player 1's game took over in, or took a miss in, that line down */

GlobalWork* gp;
BattleWork* _battleWorkPointer;

static void enter(int g) {
    Game* o;
    if (sNow == g) {
        return;
    }
    if (sNow >= 0) {
        o = &sG[sNow];
#define OUT(v) memcpy(&o->k_##v, &v, sizeof(v));
        KEPT(OUT)
        memcpy(&o->sac, &sSac, offsetof(__typeof__(sSac), in) + sSac.inHave * sizeof(sSac.in[0]));
    }
    sNow = g;
    if (g < 0) {
        return;
    }
    o = &sG[g];
#define IN(v) memcpy(&v, &o->k_##v, sizeof(v));
    KEPT(IN)
    memcpy(&sSac, &o->sac, offsetof(__typeof__(sSac), in) + o->sac.inHave * sizeof(sSac.in[0]));
    gp = &o->gp;
    _battleWorkPointer = &o->work;
}

static void wrong(const char* f, ...) {
    va_list a;
    if (sWhy[0] != '\0') {
        return;
    }
    va_start(a, f);
    vsnprintf(sWhy, sizeof(sWhy), f, a);
    va_end(a);
}

/* ---- the lines: each guest's to the host and back, in order, kept while it is down ---- */

typedef struct Msg {
    unsigned long long at;
    unsigned mask;
    int from;
    size_t n;
    uint8_t p[4096];
} Msg;

typedef struct Line {
    Msg** q;
    int n, cap;
} Line;

static Line sUp[GAMES], sDown[GAMES]; /* guest i to the host, the host to guest i */

static void put(Line* l, int guest, int from, unsigned mask, const void* p, size_t n) {
    Msg* m = (Msg*)malloc(offsetof(Msg, p) + n);
    m->at = sMs + (unsigned)sDelay[guest];
    m->mask = mask;
    m->from = from;
    m->n = n;
    memcpy(m->p, p, n);
    if (l->n == l->cap) {
        l->cap = l->cap ? l->cap * 2 : 256;
        l->q = (Msg**)realloc(l->q, (size_t)l->cap * sizeof(*l->q));
    }
    l->q[l->n++] = m;
}

static void pass(int from, unsigned mask, const void* p, size_t n) {
    int g;
    for (g = 1; g < sN; g++) {
        if (g != from && (mask & (1u << g))) {
            put(&sDown[g], g, from, mask, p, n);
        }
    }
}

void ssBattleSendTo(unsigned mask, int type, const void* p, size_t n) {
    (void)type;
    if (sShort && sNow == sDrop && *(const uint8_t*)p == B_CMD) {
        n = 100;
    }
    if (sNow != 0) {
        put(&sUp[sNow], sNow, sNow, mask, p, n);
    } else {
        pass(0, mask, p, n);
    }
}

/* what has come by now to game g (or, for the host, from every guest) */
static void deliver(Line* l, int guest, int to) {
    int i = 0;
    if (!sLinked[guest]) {
        return;
    }
    while (i < l->n && l->q[i]->at <= sMs) {
        Msg* m = l->q[i++];
        if (to != 0) {
            enter(to);
            ssBattleRel(m->from + 1, SS_R_BATTLE, m->p, m->n);
        } else {
            pass(m->from, m->mask, m->p, m->n);
            if (m->mask & 1u) {
                enter(0);
                ssBattleRel(m->from + 1, SS_R_BATTLE, m->p, m->n);
            }
        }
        free(m);
    }
    if (i > 0) {
        l->n -= i;
        memmove(l->q, l->q + i, (size_t)l->n * sizeof(*l->q));
    }
}

static void lineSet(int g, int up) {
    int i;
    sLinked[g] = up;
    if (up) {
        for (i = 0; i < sUp[g].n; i++) {
            sUp[g].q[i]->at = sMs + (unsigned)sDelay[g];
        }
        for (i = 0; i < sDown[g].n; i++) {
            sDown[g].q[i]->at = sMs + (unsigned)sDelay[g];
        }
        enter(g);
        ssBattleSession(1, 0);
        enter(0);
        ssBattleSession(g + 1, 0);
    }
}

/* ---- the program round it ---- */

int ssNetMe(void) { return sNow + 1; }
int ssNetIsHost(void) { return sNow == 0; }
int ssNetLinked(int p) { return sNow == 0 ? p >= 2 && p <= sN && sLinked[p - 1] : sLinked[sNow]; }
int ssNetRttMs(int p) { return sNow == 0 ? (p >= 2 && p <= sN ? 2 * sDelay[p - 1] : 0) : 2 * sDelay[sNow]; }
unsigned long long ssNetMs(void) { return sMs; }
int ssNetAfterStall(void) { return 0; }
int ssPlayerAway(int p) { return sNow != p - 1 && p - 1 == sAway; }
void ssPlayerIdle(void) {}
unsigned long long ssPlayerStillMs(void) { return 0; }
void ssLifecycleBattleStep(unsigned s) { (void)s; }
void portNetFaultsBattleStep(unsigned s) { (void)s; }
PortNetFeel* portNetFeel(void) { return NULL; }
int portOnl(PortOnlPart p) { (void)p; return sOnl; }
const SsPeer* ssPeerOf(int p) {
    static SsPeer s;
    memset(&s, 0, sizeof(s));
    s.valid = s.inBattle = 1;
    s.battleId = sId;
    s.seq = SEQ_BATTLE;
    (void)p;
    return &s;
}
int ssCorruptDue(const char* kind, unsigned when, char* arg, size_t cap) {
    (void)kind, (void)when, (void)arg, (void)cap;
    return 0;
}
void ssLog(const char* f, ...) {
    char t[512];
    const char* is;
    va_list a;
    va_start(a, f);
    vsnprintf(t, sizeof(t), f, a);
    va_end(a);
    if (sShow) {
        printf("%6llu game %d: %s\n", sMs, sNow + 1, t);
    }
    if (B.iAmA && B.step < STEPS &&
        (strstr(t, "until they're back") != NULL ||
         (sMs < sDownTo + PORT_MISS_LIMIT_MS && strstr(t, "a miss") != NULL))) {
        sCut[B.step] = 1; /* (what that player did meanwhile, unheard, is not what counted) */
        sLateMiss += sMs > sDownTo + 1500 && strstr(t, "a miss") != NULL;
        return;
    }
    if (B.iAmA && B.step < STEPS && (is = strstr(t, "theirs again from step ")) != NULL &&
        (unsigned)atoi(is + 23) == B.step) {
        if ((B.present | 1u) == (1u << B.parts) - 1) {
            sCut[B.step] = 0; /* (given back in its own turn, nothing of it decided yet: all of it counts) */
        }
        sInTurn++;
        sBack[B.step] = 1;
    }
    if (sShort || (sSpecial && sNow == sDrop && !B.iAmA && B.step < STEPS && sCut[B.step])) {
        /* (a choice nobody can use: given up, or played by player 1, and the fight goes on. And a player's own choice
           that crossed player 1's of the same turn: their screen alone runs a minigame nobody else does, to the gate) */
        return;
    }
    if (strstr(t, "given up") != NULL || strstr(t, "never came") != NULL || strstr(t, "heal") != NULL ||
        strstr(t, "alone") != NULL) {
        wrong("game %d: %s", sNow + 1, t);
    }
}
void portStateSyncPlayerNameShown(int p, char* o, size_t n) { (void)p, (void)n, o[0] = '\0'; }
void portCoopNoticeBattle(const char* t, int made) { (void)t, (void)made; }
void portCoopNotice(const char* t) { (void)t; }
s32 seqGetSeq(void) { return SEQ_BATTLE; }
BOOL seqCheckSeq(void) { return 0; }
PouchData* pouchGetPtr(void) { return &sG[sNow].pouch; }
unsigned portRandState(void) { return sG[sNow].rand; }
void portRandSetState(unsigned r) { sG[sNow].rand = r; }
unsigned portMembersGamesWorn(void) { return 0; }
int portBrothersOn(void) { return 0; }
int portCoopExtraUnit(const void* u) { (void)u; return 0; }
int portStateSyncCoopHost(void) { return 0; }
int portStateSyncCoopGuest(void) { return 0; }
int portDmPlayer(void) { return 0; }
int portSecondPlayerPartnerOwner(const void* u) { /* (fighter n: place n's) */
    const int id = ((const BattleUnit*)u)->unitId;
    return id < B.parts ? id : 0;
}
int portVersusPlayerUnit(const void* u) { return u != NULL; }
int portRaidWordsMake(PortRaidWords* w) { return (void)w, 0; }
void dispEntry(CameraId c, f32 o, s32 m, DispCallback cb, void* p) { (void)c, (void)o, (void)m, (void)cb, (void)p; }
WindowEntry* windowGetPointer(s32 id) { static WindowEntry w; return (void)id, &w; }
BreakSlotWork* BattleBreakSlotGetPtr(void) { static BreakSlotWork w; return &w; }
BOOL evtCheckID(s32 id) { return id != 0; }
void evtDeleteID(s32 id) { (void)id; }
void portPartnerMoveCut(BattleUnit* u) { (void)u; }
BattleUnit* BattleGetUnitPtr(BattleWork* w, s32 id) { return id >= 0 && id < BATTLE_UNIT_MAX ? w->units[id] : NULL; }
s32 psndSFXOn(const char* n) { return (void)n, 0; }
void BattleAcHelpSetHelp(const char* t) { (void)t; }
void BattleAcHelpSetDispType(s32 t) { (void)t; }
void portNetFeelWait(void) {}
void portMusicBattleCommandMade(int k) { (void)k; }
s32 portBtlcmdWeaponTableType(void) { return -1; }
s32 portBtlcmdWeaponTable(BattleWork* w, s32 t) { return (void)w, (void)t, 0; }
s32 portBtlcmdMirrorInput(BattleWork* w) { return (void)w, 0; }
s32 portBtlcmdCloseMenus(BattleWork* w) {
    const int was = sG[sNow].menuOpen;
    (void)w;
    sG[sNow].menuOpen = 0;
    return was;
}

enum { AT_PHASE, AT_NEXT, AT_MENU, AT_EXEC, AT_ACTION, AT_END };

s32 BattleGetSeq(BattleWork* w, BattleSequence seq) {
    (void)w;
    if (seq == SEQ_ACT) {
        return sG[sNow].at == AT_MENU ? 0x6000002 : sG[sNow].at == AT_ACTION ? 0x6000007 : 0x6000000;
    }
    return 2;
}

s32 BattleActionCommandCheckDefence(BattleUnit* u, BattleWeapon* w) {
    (void)u, (void)w;
    return _battleWorkPointer->actionCommands.defenseResult = 4 + (int)((sMs / TICK + (unsigned)sNow) & 1);
}
void BtlPad_WorkInit(BattleWorkPad* p) { (void)p; }

/* ---- a game's battle, a frame ---- */

/* the fighters in a turn, by unit: each place's, then two foes; in a versus fight two of each side's */
static int actors(void) { return sVersus ? 4 : B.parts + 2; }
static int played(int unit) { return sVersus || unit < B.parts; }
static int struckBy(int unit) { return sVersus ? (unit + 2) % 4 : (unit + 1) % B.parts; }

enum { PLAIN, DUO, STAR };

/* a duo move's halves (Mario's and the acting partner's), a frame of its bar, as duo_pc.c asks for them: 1 both settled */
static int duoFrame(Game* g, int first) {
    BattleUnit* half[2] = {&g->unit[0], &g->unit[g->work.activeUnitId]};
    int p, all = 1;
    if (first) {
        memset(&g->duo, 0, sizeof(g->duo));
        for (p = 0; p < 2; p++) {
            const int m = portStateSyncBattleDuoMine(half[p]);
            g->duo.remote[p] = m == -2;
            g->duo.shared[p] = m >= 0;
        }
    }
    g->duo.frame++;
    for (p = 0; p < 2; p++) {
        const int due = g->duo.frame - (8 + 6 * p);
        int result = 0, at = -1, count = 0, r;
        if (!g->duo.judged[p] && g->duo.remote[p]) {
            r = portStateSyncBattleDuoTake(half[p], p, &result, &at, &count);
            if (r == 0 && due > 5 && portStateSyncBattleDuoLate(half[p], p)) {
                r = -1;
            }
            g->duo.judged[p] = r != 0;
            g->duo.result[p] = r > 0 ? result : 0;
        } else if (!g->duo.judged[p] && due >= 0) {
            g->duo.judged[p] = 1;
            g->duo.result[p] = sNow + 1;
            portStateSyncBattleDuoPut(p, sNow + 1, due, 1);
        }
        if (g->duo.judged[p] && g->duo.shared[p] && !g->duo.final[p]) {
            r = portStateSyncBattleDuoVerdict(half[p], p, &result, &at, &count);
            g->duo.final[p] = r != 0;
            g->duo.result[p] = r > 0 ? result : g->duo.result[p];
        }
        all &= g->duo.judged[p] && (!g->duo.shared[p] || g->duo.final[p]);
    }
    return all;
}

/* a Star Power's minigame, a frame, as sac_muki.c runs one: 1 over, v its score and whose it is */
static int starFrame(Game* g, int* v) {
    if (g->star == 0) {
        portSacStart(0);
        g->star = 1;
        g->starFrames = g->score = 0;
    }
    if (g->star == 1) {
        if (!portSacCut()) {
            gp->buttonNew[0] = (u32)(sMs / TICK * 7 + (unsigned)sNow) & 0xFF;
            if (portSacBegin(NULL)) {
                return 0;
            }
            g->score += (int)gp->buttonNew[0];
            portSacEnd();
            if (++g->starFrames < 60) {
                return 0;
            }
        }
        g->star = 2;
    }
    v[0] = g->score;
    v[1] = sNow + 1;
    if (!portSacResult(1, v, 2)) {
        return 0;
    }
    g->star = 0;
    return 1;
}

static Rec* recNow(Game* g) {
    Rec* r = &g->rec[B.step < STEPS ? B.step : STEPS - 1];
    r->used = 1;
    return r;
}

static int sComes; /* a watcher to come in under way, at player 1's next gate */

/* a gate; at player 1's, the watcher let in first: the battle so far all at once, the others told (takeLate) */
static int gate(BattleWork* wp, int kind, int ours) {
    if (B.iAmA && sComes != 0) {
        Small w;
        sendLog(sComes + 1);
        B.watchers |= 1u << sComes;
        memset(&w, 0, sizeof(w));
        w.kind = B_WATCHERS;
        w.id = B.id;
        w.data[0] = (uint8_t)B.watchers;
        sendTo(othersMask() & ~(1u << sComes), &w, sizeof(w));
        sG[sComes].out = 0;
        sComes = 0;
    }
    return portStateSyncBattleStep(wp, kind, ours);
}

static int frameOf(Game* g) {
    BattleWork* wp = &g->work;
    int id, end;
    Rec* r;
    switch (g->at) {
        case AT_PHASE:
            if (portStateSyncBattleWait(wp, 3)) {
                return 0;
            }
            gate(wp, 3, 0);
            g->at = AT_NEXT;
            return 0;
        case AT_NEXT:
            if (portStateSyncBattleWait(wp, 0)) {
                return 0;
            }
            id = gate(wp, 0, g->actor);
            wp->activeUnitId = id;
            g->actor = id;
            g->frame = 0;
            g->first = 1;
            g->menuAt = 0;
            g->at = played(id) ? AT_MENU : AT_EXEC;
            return 0;
        case AT_MENU:
            if (++g->frame < 4) {
                return 0; /* (the camera's way) */
            }
            wp->flags |= BATTLE_FLAG_COMMAND_INPUT;
            id = portStateSyncBattleCommand(wp);
            if (id == 0) {
                g->menuAt = 0;
                return 0;
            }
            if (id < 0) {
                if (!g->menuOpen) {
                    g->menuOpen = 1;
                    g->menuAt = sMs;
                    wp->commandMenu.state = 2;
                }
                if (sMs - g->menuAt < g->thinkMs) {
                    portStateSyncBattleCommandView(wp);
                    return 0;
                }
                wp->commandMenu.actType = (sNow * 5 + (int)(sMs / TICK) % 5) % 9;
                wp->commandMenu.prevActType = sNow + 1;
                portStateSyncBattleCommandMade(wp);
                g->menuOpen = 0;
                recNow(g)->chosenHere = 1;
            }
            r = recNow(g);
            r->unit = wp->activeUnitId;
            r->act = wp->commandMenu.actType + 100 * wp->commandMenu.prevActType;
            r->how = !sSpecial ? PLAIN : wp->commandMenu.actType % 3 == 1 && !sVersus && r->unit > 0 ? DUO :
                     wp->commandMenu.actType % 3 == 2 ? STAR : PLAIN;
            wp->flags &= ~BATTLE_FLAG_COMMAND_INPUT;
            g->at = AT_EXEC;
            return 0;
        case AT_EXEC:
            g->rand = g->rand * 1103515245u + 12345u + (unsigned)sNow; /* (the frames' own draws: other in each game) */
            if (portStateSyncBattleExec(wp)) {
                return 0;
            }
            recNow(g)->rand = (int)g->rand;
            g->at = AT_ACTION;
            g->frame = 0;
            g->first = 1;
            g->guardAt = 0;
            return 0;
        case AT_ACTION: {
            BattleUnit* u = &g->unit[wp->activeUnitId];
            r = recNow(g);
            r->unit = wp->activeUnitId;
            if (g->frame == 10) { /* the move's draw */
                int v = (int)(g->rand & 0xFF);
                if (portStateSyncBattleDrawWait(&g->guardAt, wp->activeUnitId, g->first)) {
                    g->first = 0;
                    return 0;
                }
                portStateSyncBattleDrawDone(&g->guardAt, wp->activeUnitId, &v, 0);
                r->draw = v + 1;
                g->first = 1;
            }
            if (played(wp->activeUnitId)) {
                if (r->how == DUO && g->frame >= 12 && g->frame <= 30) {
                    if (!duoFrame(g, g->frame == 12) && g->frame == 30) {
                        return 0; /* (both halves judged before either hits) */
                    }
                    if (g->frame == 30) {
                        r->ac = 2 | g->duo.result[1] << 4;
                        r->guard[1] = 1 + g->duo.result[0];
                    }
                } else if (g->frame == 30 && r->how == STAR) {
                    int v[2];
                    if (!starFrame(g, v)) {
                        return 0;
                    }
                    r->ac = 2 | v[1] << 4;
                    r->guard[1] = v[0];
                } else if (g->frame == 30) { /* its command, judged where its player is */
                    if (g->first) {
                        wp->actionCommands.acUnit = u;
                        wp->actionCommands.result = 2 | (sNow + 1) << 4;
                        g->first = 0;
                    }
                    if (portStateSyncBattleAcResult(wp, 0)) {
                        return 0;
                    }
                    r->ac = wp->actionCommands.result;
                    g->first = 1;
                } else if (g->frame == 45) { /* and its Stylish */
                    int res = 100 + sNow, fr = (int)(sMs / TICK % 9000);
                    wp->stylishUnitId = wp->activeUnitId;
                    if (portStateSyncBattleStylish(&g->guardAt, g->first, &res, &fr)) {
                        g->first = 0;
                        return 0;
                    }
                    r->style = res * 10000 + fr;
                    g->first = 1;
                } else if (g->frame == 55) { /* the foe strikes back, at the next one */
                    if (portStateSyncBattleGuard(&g->guardAt, &g->unit[struckBy(wp->activeUnitId)], NULL, g->first)) {
                        g->first = 0;
                        return 0;
                    }
                    r->guard[0] = 1000 + wp->actionCommands.defenseResult;
                    g->first = 1;
                }
            } else if (g->frame == 20 + 12 * g->guardAt && g->guardAt < 3) {
                /* a foe's three hits: one on each friend, or two on the only one, then on Mario */
                BattleUnit* t = &g->unit[g->guardAt == 2 ? 0 : 1 + (int)((B.step / 2 + g->guardAt) % (B.parts - 1))];
                if (portStateSyncBattleGuard(&g->guardAt, t, NULL, g->first)) {
                    g->first = 0;
                    return 0;
                }
                r->guard[g->guardAt++] = 1000 + wp->actionCommands.defenseResult;
                g->first = 1;
            }
            if (++g->frame > 70) {
                g->at = AT_END;
            }
            return 0;
        }
        case AT_END:
            if (portStateSyncBattleWait(wp, 1)) {
                return 0;
            }
            id = g->actor + 1;
            end = gate(wp, 1, id >= actors() && g->turn + 1 >= TURNS);
            if (id >= actors()) {
                g->turn++;
                g->actor = 0;
                g->at = AT_PHASE;
            } else {
                g->actor = id;
                g->at = AT_NEXT;
            }
            if (end) {
                g->out = 1;
            }
            return 0;
    }
    return 0;
}

/* ---- a round ---- */

typedef struct Round {
    int players, watcher; /* games in the battle, and one more that watches: 1 from the start, else it comes in then (ms) */
    int starter;          /* the game whose battle it is (A) */
    int drop;             /* the game whose line drops */
    int away;             /* ... or, 1, whose player steps away: its game held, its line kept */
    int at, len, at2, len2; /* when and how long (ms; at2 from the first one's end, 0 none) */
    int delay;            /* a line's one way */
    int think, think1;    /* how long the players and player 1 take over a choice */
    int slow;             /* the third game plays one frame in two */
    int onl;
    int versus, special, cut; /* a versus fight; duo moves and minigames; the dropped player's choices come cut short */
} Round;

static void start(const Round* t) {
    Go go;
    int g, i;
    enter(-1);
    for (g = 0; g < GAMES; g++) {
        for (i = 0; i < sUp[g].n; i++) {
            free(sUp[g].q[i]);
        }
        for (i = 0; i < sDown[g].n; i++) {
            free(sDown[g].q[i]);
        }
        sUp[g].n = sDown[g].n = 0;
        for (i = 0; i < sG[g].k_sGotN; i++) {
            free(sG[g].k_sGot[i].p);
        }
        for (i = 0; i < sG[g].k_sLogN; i++) {
            free(sG[g].k_sLog[i].p);
        }
        free(sG[g].k_sGot);
        free(sG[g].k_sLog);
        sLinked[g] = 1;
        sDelay[g] = t->delay;
    }
    memset(sG, 0, sizeof(sG));
    sN = t->players + (t->watcher != 0);
    sOnl = t->onl;
    sVersus = t->versus;
    sSpecial = t->special;
    sShort = t->cut;
    memset(&go, 0, sizeof(go));
    go.id = sId;
    go.parts = t->players;
    go.slotPlayer[0] = t->starter + 1;
    for (g = 0, i = 1; g < t->players; g++) {
        if (g != t->starter) {
            go.slotPlayer[i++] = g + 1;
        }
    }
    go.watchers = t->watcher == 1 ? 1u << t->players : 0;
    for (g = 0; g < sN; g++) {
        Game* o = &sG[g];
        enter(g);
        o->rand = 77;
        o->gp.inBattle = 1;
        o->thinkMs = (unsigned)(g == t->starter ? t->think1 : t->think);
        o->slow = t->slow && g == 2 ? 2 : 1;
        for (i = 0; i < t->players + 2; i++) {
            o->unit[i].unitId = i;
            o->unit[i].alliance = i < t->players ? 0 : 1;
            o->unit[i].currentKind = i == 0 || (t->versus && i == 2)   ? UNIT_MARIO
                                     : i < t->players || t->versus ? TYPE_PARTNER_MIN + i - 1
                                                                   : 1;
            o->unit[i].currentHp = o->unit[i].maxHp = 10;
            o->work.units[i] = &o->unit[i];
        }
        o->work.weaponTargets.currentTarget = -1;
        B.id = sId;
        B.state = ST_SHARED;
        B.iAmA = g == t->starter;
        B.goMsg = go;
        B.versus = t->versus;
        if (g == t->players) {
            go.watchers = 1u << g; /* (what it is told as it comes in) */
            o->out = t->watcher > 1;
        }
        takePlaces(&go);
    }
}


static int slotIn(const Round* t, int g) { /* game g's place */
    return g == t->starter ? 0 : g < t->starter ? g + 1 : g;
}

static int whose(const Round* t, int unit) { /* the place that plays it */
    return t->versus ? unit >= 2 : unit < t->players ? unit : 0;
}

/* 1 the round is right; else sWhy */
static int play(const Round* t) {
    const unsigned long long from = sMs += 100000;
    unsigned long long mutual[GAMES] = {0}, tick = 0;
    const int most = 4 * TURNS * (t->players + 2) * (1600 + t->think + t->think1 + 2000 * (t->special != 0)) +
                     t->len + t->len2 + (t->cut ? 300000 : 0);
    int g, i, s, lost = 0, all = 0;
    sWhy[0] = '\0';
    memset(sCut, 0, sizeof(sCut));
    memset(sBack, 0, sizeof(sBack));
    sDrop = t->drop;
    sDownTo = 0;
    sAway = -1;
    sComes = 0;
    sId++;
    start(t);
    while (!all && sMs - from < (unsigned)most) {
        const int ms = (int)(sMs - from);
        const int down = (ms >= t->at && ms < t->at + t->len) ||
                         (t->len2 > 0 && ms >= t->at + t->len + t->at2 && ms < t->at + t->len + t->at2 + t->len2);
        if (t->away) {
            sAway = down ? t->drop : -1;
        } else if (t->len > 0 && down == sLinked[t->drop]) {
            if (sShow) {
                printf("%6llu ---- game %d's line %s\n", sMs, t->drop + 1, down ? "drops" : "is back");
            }
            lineSet(t->drop, !down);
        }
        if (down) {
            sDownTo = sMs;
        }
        if (t->watcher > 1 && ms >= t->watcher && ms < t->watcher + TICK) {
            sComes = t->players;
        }
        for (g = 1; g < sN; g++) {
            deliver(&sUp[g], g, 0);
            if (g != sAway) {
                deliver(&sDown[g], g, g);
            }
        }
        all = 1;
        for (g = 0; g < sN; g++) {
            PADStatus pads[4];
            Game* o = &sG[g];
            int n;
            if (o->out) {
                continue;
            }
            all = 0;
            if (tick % (unsigned)o->slow != 0 || g == sAway) {
                continue;
            }
            enter(g);
            memset(pads, 0, sizeof(pads));
            ssBattleApplyPad(pads);
            if (B.state != ST_SHARED) {
                wrong("game %d is out of the battle", g + 1);
                return 0;
            }
            for (n = portStateSyncCatchUp(); n > 0 && !o->out; n--) {
                frameOf(o);
                if (n > 1 && B.waitedNow) {
                    break;
                }
            }
        }
        /* nobody waits on a game that waits on them */
        for (g = 0; g < t->players; g++) {
            const Game *a, *o = &sG[g];
            enter(-1);
            a = &sG[t->starter];
            if (g != t->starter && !t->cut && !a->out && !o->out && sLinked[t->drop] && a->k_B.waitSince != 0 &&
                o->k_B.waitSince != 0 && a->k_B.waitOn == slotIn(t, g) && o->k_B.waitOn == 0) {
                mutual[g] += TICK;
                if (mutual[g] > (unsigned)(4 * t->delay + 200)) {
                    wrong("step %u: player 1's game and game %d wait on each other", a->k_B.step, g + 1);
                }
            } else {
                mutual[g] = 0;
            }
        }
        sMs += TICK;
        tick++;
        if (sWhy[0] != '\0' && !sShow) {
            return 0;
        }
    }
    enter(-1);
    if (!all) {
        wrong("stuck: steps %u %u %u %u", sG[0].k_B.step, sG[1].k_B.step, sG[2].k_B.step, sG[3].k_B.step);
    }
    /* a turn is one player's: the choice, its command and its Stylish */
    for (s = 0; s < STEPS; s++) {
        const Rec* x = &sG[t->starter].rec[s];
        sBackDuo += sBack[s] && x->how == DUO && x->act / 100 == t->drop + 1;
        sBackStar += sBack[s] && x->how == STAR && x->act / 100 == t->drop + 1;
        if (t->cut && whose(t, x->unit) == slotIn(t, t->drop)) {
            continue; /* (the turn of a choice nobody could use) */
        }
        if (x->how == DUO && !sCut[s] && x->ac >> 4 == 0) {
            sHalfMiss++; /* (a half that nobody pressed for: a miss in every game) */
            continue;
        }
        if (x->act > 0 && !sCut[s] && (x->act / 100 != x->ac >> 4 || x->act / 100 != x->style / 10000 - 99)) {
            wrong("step %d: half a turn: chosen by game %d, its command game %d's, its Stylish game %d's", s,
                  x->act / 100, x->ac >> 4, x->style / 10000 - 99);
        }
    }
    /* every step the same in every game */
    for (g = 0; g < sN; g++) {
        const Game *a = &sG[t->starter], *o = &sG[g];
        if (g == t->starter) {
            continue;
        }
        for (s = 0; s < STEPS; s++) {
            Rec x = a->rec[s], y = o->rec[s];
            x.chosenHere = y.chosenHere = 0;
            if (memcmp(&x, &y, sizeof(x)) == 0 || (t->cut && whose(t, x.unit) == slotIn(t, t->drop))) {
                continue;
            }
            if (sCut[s] && (g == t->drop || t->drop == t->starter || (t->starter != 0 && g == 0))) {
                /* (player 1's own line down; or the battle a guest's: the host had the outcome in its hands, on its way
                   to a player 1 that decided without it at that moment. The step's gate makes them one again) */
                lost++;
                continue;
            }
            wrong("step %d: game %d played unit %d act %d numbers %d draw %d command %d Stylish %d guards %d %d %d; "
                  "player 1's unit %d act %d numbers %d draw %d command %d Stylish %d guards %d %d %d",
                  s, g + 1, y.unit, y.act, y.rand, y.draw, y.ac, y.style, y.guard[0], y.guard[1], y.guard[2], x.unit,
                  x.act, x.rand, x.draw, x.ac, x.style, x.guard[0], x.guard[1], x.guard[2]);
        }
        if (o->k_B.unmatched > 0 && lost == 0 && !t->cut) {
            wrong("game %d: %u unmatched", g + 1, o->k_B.unmatched);
        }
    }
    if (sG[t->starter].k_B.unmatched > 0 && !t->cut) {
        wrong("player 1's game: %u unmatched", sG[t->starter].k_B.unmatched);
    }
    for (i = 0, g = 0; i < STEPS; i++) {
        g += sG[t->starter].rec[i].used && whose(t, sG[t->starter].rec[i].unit) == slotIn(t, t->drop) &&
             sG[t->drop].rec[i].chosenHere && !sG[t->starter].rec[i].chosenHere;
    }
    if (g == 0 && !t->cut && t->drop != t->starter && t->think < 5000 && t->at + t->len + t->at2 + t->len2 < TURNS * 3000) {
        wrong("the dropped player never chose again");
    }
    return sWhy[0] == '\0';
}

static int sOnly = -1, sPlayed;
static unsigned sTakes;

static void round_(const Round* t) {
    if (sOnly >= 0 && sRound != sOnly) {
        sRound++;
        return;
    }
    sShow = sOnly >= 0;
    if (!play(t)) {
        sBad++;
        if (sBad <= 12 || sShow) {
            printf("FAILED round %d (%d players%s%s%s%s, player %d's battle, player %d's %s at %d ms for %d ms, again after "
                   "%d for %d, %d ms away, thinking %d and %d, %s): %s\n",
                   sRound, t->players, t->watcher ? " and a watcher" : "", t->versus ? ", versus" : "",
                   t->special ? ", duo moves and minigames" : "", t->cut ? ", choices cut short" : "", t->starter + 1,
                   t->drop + 1, t->away ? "stepped away" : "line down", t->at, t->len,
                   t->at2, t->len2, t->delay, t->think, t->think1, t->onl ? "part on" : "part off", sWhy);
        }
    }
    sTakes += sG[t->starter].k_B.takeovers;
    sPlayed++;
    sRound++;
}

int main(int argc, char** argv) {
    static const int kLen[] = {5200, 5600, 6300, 7700, 9400, 12100};
    static const int kThink1[] = {250, 1400, 4000}; /* player 1: at once (a computer player), as people do, slowly */
    static const int kDelay[] = {8, 70, 160};
    int at, i, n = 0;
    const char* e = getenv("BATTLE_BACK_EVERY"); /* (the drop's moments, ms apart: a wider or a finer sweep) */
    const int every = e != NULL && atoi(e) > 0 ? atoi(e) : 230;
    if (argc > 1) {
        sOnly = atoi(argv[1]);
    }
    putenv("TTYD_SYNC_IDLE=6");
    /* no line down at all: every game alike */
    for (i = 0; i < 4; i++) {
        Round t = {2 + i / 2, i & 1, 0, 1, 0, 0, 0, 0, 0, 60, 400, 400, 0, 1};
        round_(&t);
    }
    /* a player lets their turn go by ($TTYD_SYNC_IDLE's 6 s), and chooses as player 1's game takes it over */
    for (i = 0; i < 40; i++) {
        Round t = {2 + i / 2 % 2, 0, 0, 1, 0, 0, 0, 0, 0, i & 1 ? 160 : 70, 5700 + 30 * i, i % 3 ? 4000 : 250, 0, 1};
        round_(&t);
    }
    /* the drop at every moment of a turn */
    for (at = 300; at < 14100; at += every, n++) {
        for (i = 0; i < 6; i++) {
            /* (two players; three; three and a watcher, some come in under way; the third one slow; player 2's battle,
               the host's line the good one; the part off) */
            Round t = {i == 0 || i == 5 ? 2 : 3, i != 2 ? 0 : n % 2 ? 1 : 2000 + 1700 * (n % 11), i == 4 ? 1 : 0, i == 4 ? 1 + n % 2 : 1 + (i == 1 && n % 2), 0,
                       at, kLen[(n + i) % 6], 0, 0, kDelay[(n / 6 + i) % 3], 300 + 500 * (n % 2),
                       kThink1[(n + i / 2) % 3], i == 3, i != 5};
            round_(&t);
            /* and again soon after it came back: while it catches up, as it plays its first turn, later */
            t.at2 = 200 + 900 * ((n + i) % 5);
            t.len2 = kLen[(n + 2 * i + 1) % 6];
            round_(&t);
            /* the same player steps away and is back at once, twice: played for from the first moment on */
            if (t.drop != t.starter) {
                t.away = 1;
                t.len = 150 + 370 * ((n + i) % 7);
                t.at2 = 100 + 430 * ((n + 2 * i) % 5);
                t.len2 = 100 + 610 * ((n + 3 * i) % 4);
                round_(&t);
            }
        }
    }
    /* that player's choices cut short, their line whole or down in that very turn: player 1 plays those turns */
    for (i = 0; i < 16; i++) {
        Round t = {2 + i % 2, 0, i % 8 == 7, i % 8 == 7 ? 2 : 1, 0, 1500 + 550 * i, i < 4 ? 0 : kLen[i % 6], 0, 0,
                   kDelay[i % 3], 400, kThink1[i / 2 % 3], 0, 1};
        t.cut = 1;
        round_(&t);
    }
    /* a guest's battle, the others letting their turns go by: a choice that crosses the takeover, and is given its turn, was
       waited for by the third player's game too, as player 1's */
    for (i = 0; i < 80; i++) {
        Round t = {3, 0, 1 + i % 2, 2 - i % 2, 0, 0, 0, 0, 0, i & 2 ? 160 : 70, 5500 + 15 * i, kThink1[i / 4 % 3], 0, 1};
        round_(&t);
    }
    /* a versus fight (two of the other player's fighters in a row), a watcher in one of two; duo moves and minigames */
    for (at = 300, n = 0; at < 14100; at += 2 * every, n++) {
        for (i = 0; i < 6; i++) {
            Round t = {i < 3 || i == 4 ? 2 : 3, i < 3 ? n % 2 : 0, i == 5, i == 5 ? 1 + n % 2 : 1, i == 2,
                       at + 230 * (i % 2), kLen[(n + i) % 6], 0, 0,
                       kDelay[(n / 3 + i) % 3], 300 + 500 * (n % 2), kThink1[(n + i) % 3], 0, 1};
            t.versus = i < 3;
            t.special = i > 0;
            if (t.away) {
                t.len = 150 + 370 * (n % 7);
            }
            if (i == 1 || i == 4) {
                t.at2 = 200 + 900 * (n % 5);
                t.len2 = kLen[(n + 1) % 6];
            }
            round_(&t);
        }
    }
    printf("battle_back_test: %s (%d of %d rounds wrong, %u takeovers, %u given back in the turn itself "
           "(%u duo moves, %u minigames), %u outcomes missed long after a line was back, %u duo halves missed)\n",
           sBad == 0 ? "ok" : "FAILED", sBad, sPlayed, sTakes, sInTurn, sBackDuo, sBackStar, sLateMiss, sHalfMiss);
    return sBad != 0;
}
