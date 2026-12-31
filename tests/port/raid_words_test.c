/* Native test: a raid fought in a shared online battle (raid_aurora.c, the real code). Two games play the same fight, each
 * at its own pace: the same hits, Superguards and Stylish moves, but other frames between them, and now and then an
 * outcome that came too late for one of them. At every step gate, and for the damage of every hit, both must have the
 * same act, cue, applause and ovation, by player 1's words (port/raid.h PortRaidWords), which come as they do in play:
 * in the step's own message, behind its units (raid_words_wire.c). Without the words (a 0.7.1 player 1, whose message
 * ends with the units) the two go apart: the test says so too, or it would prove nothing. */
#include "../../port/src/aurora/raid_aurora.c"

static GlobalWork sGp;
GlobalWork* gp = &sGp;
static PouchData sPouch;
static BattleWork sWork;
BattleWork* _battleWorkPointer = &sWork;
static BattleUnit sMario, sBoss;

void raidWireSide(int a, unsigned step); /* raid_words_wire.c: player 1's game, or the other */
size_t raidWireOut(void* work, unsigned step, uint8_t* to, size_t cap);
int raidWireIn(void* work, unsigned step, const uint8_t* p, size_t n, int words);

/* the game being played now */
static int sStylishN, sSuperN, sGuardN, sDuo, sGuardNow, sShrooms, sAp;

void portBattlexStyleCounts(int* a, int* b, int* c) { *a = sStylishN, *b = sSuperN, *c = sGuardN; }
int portDuoActive(void) { return sDuo; }
int portDuoEnabled(void) { return 0; }
PouchData* pouchGetPtr(void) { return &sPouch; }
void pouchAddAP(s32 n) { sAp += n; }
s32 pouchCheckItem(u32 id) { (void)id; return sShrooms; }
BOOL pouchGetItem(ItemType id) { (void)id; sShrooms++; return 1; }
void BattleAudienceSoundCheer(s32 a, s32 b) { (void)a, (void)b; }
void BattleAudienceSoundWhistle(void) {}
void BattleAudienceSoundBooing(void) {}
void portModeHoldBlackAfterBattle(void) {}
void portTattlesPlusRaid(int a, int b, int c, int d, int e) { (void)a, (void)b, (void)c, (void)d, (void)e; }
s32 BattleActionCommandGetDefenceResult(void) { return sGuardNow; }
int portModeRunRaidGuard(int r) { (void)r; return 0; }
BOOL BtlUnit_GetACPossibility(BattleUnit* u) { (void)u; return 1; }

static unsigned sRng;
static int upto(int n) {
    sRng = sRng * 1103515245u + 12345u;
    return (int)((sRng >> 12) % (unsigned)n);
}

/* --- the fight: what happens in it, the same in both games --- */
enum { E_TURN, E_HIT, E_BOSS_HIT, E_GATE };
typedef struct {
    int kind, damage, stylish, superguard, duo;
    int late; /* an outcome one game missed (the other's stands: player 1's) */
} Event;
#define EVENTS 900
static Event sFight[EVENTS];
static int sFightN;

static void put(int kind, int damage, int stylish, int superguard, int duo) {
    if (sFightN < EVENTS) {
        Event e = {kind, damage, stylish, superguard, duo, upto(12) == 0};
        sFight[sFightN++] = e;
    }
}

static void makeFight(void) {
    int t, a, h;
    sFightN = 0;
    for (t = 1; t <= 22; t++) {
        put(E_TURN, 0, 0, 0, 0);
        put(E_GATE, 0, 0, 0, 0);
        for (a = 0; a < 3; a++) {
            const int hits = 1 + upto(4), duo = upto(5) == 0;
            put(E_GATE, 0, 0, 0, 0);
            for (h = 0; h < hits; h++) {
                if (a < 2) {
                    put(E_HIT, 1 + upto(4), upto(3) == 0, 0, duo);
                } else {
                    put(E_BOSS_HIT, 1 + upto(8), 0, upto(3) == 0, 0);
                }
            }
            put(E_GATE, 0, 0, 0, 0);
        }
    }
}

/* --- one game's play of it --- */
typedef struct {
    int phase, cue, applause, ovation, ovations, stylish, superguards, restless, guards, shell, hp, damage, shrooms, ap;
} Seen;
static Seen sSeen[2][EVENTS];
static uint8_t sSent[EVENTS][1024];
static size_t sSentN[EVENTS];
static int sLost; /* messages not made, or not taken */

static void frames(int n) {
    while (n-- > 0) {
        if (sSt.v2) {
            frameV2();
        }
        snapshot();
    }
}

static void play(int game, int v2, int words, unsigned pace) {
    int i;
    BattleUnit* boss = &sBoss;
    sRng = pace;
    raidWireSide(game == 0, 0);
    memset(&sSt, 0, sizeof(sSt));
    memset(&sWork, 0, sizeof(sWork));
    memset(&sMario, 0, sizeof(sMario));
    memset(&sBoss, 0, sizeof(sBoss));
    sStylishN = sSuperN = sGuardN = sDuo = sGuardNow = sShrooms = sAp = 0;
    sSt.active = 1;
    sSt.week = 6;
    sSt.boss = portRaidOfWeek(sSt.week, &sSt.borrowA, &sSt.borrowB);
    sSt.players = 2;
    sSt.v2 = v2;
    sSt.par = V2_PAR;
    sSt.shellNeeded = SHELL_HITS;
    sSt.applauseNeed = V2_APPLAUSE_SOLO + V2_APPLAUSE_PER;
    snprintf(sGp.currentMapName, sizeof(sGp.currentMapName), "%s", kBosses[sSt.boss].map);
    sGp.inBattle = 1;
    unitSetupPre(NULL, NULL);
    sMario.currentKind = UNIT_MARIO;
    sMario.currentHp = 60;
    sMario.unitId = 1;
    sBoss.alliance = 1;
    sBoss.unitId = 2;
    sBoss.initialKind = sBoss.currentKind = kBosses[sSt.boss].unit;
    sWork.units[1] = &sMario;
    sWork.units[2] = &sBoss;
    entryPost(&boss, NULL);
    sBoss.currentHp = sBoss.maxHp = 400;
    for (i = 0; i < sFightN; i++) {
        const Event* e = &sFight[i];
        Seen* s = &sSeen[game][i];
        frames(1 + upto(6));
        memset(s, 0, sizeof(*s));
        sDuo = e->duo;
        if (e->kind == E_TURN) {
            sWork.turnCount++;
        } else if (e->kind == E_HIT || e->kind == E_BOSS_HIT) {
            BattleUnit* from = e->kind == E_HIT ? &sMario : &sBoss;
            BattleUnit* to = e->kind == E_HIT ? &sBoss : &sMario;
            BattleUnitPart* part = NULL;
            static BattleWeapon weapon;
            BattleWeapon* w = &weapon;
            s32 damage = e->damage, flags = 0, none = 0;
            sGuardNow = e->superguard ? 5 : 0;
            checkDamagePre(&none, &from, &to, &part, &w, &flags);
            damagePost(&damage, from, to, NULL, w, NULL, 0);
            s->damage = damage;
            if (to == &sBoss) {
                sBoss.currentHp = (s16)(sBoss.currentHp - damage < 1 ? 1 : sBoss.currentHp - damage);
            }
            frames(upto(4)); /* (the press judged a moment later) */
            if (!(e->late && game == 1)) {
                sStylishN += e->stylish;
                sSuperN += e->superguard;
            }
        } else if (game == 0) {
            sSentN[i] = raidWireOut(&sWork, (unsigned)i, sSent[i], sizeof(sSent[i]));
            sLost += sSentN[i] == 0;
        } else {
            sLost += raidWireIn(&sWork, (unsigned)i, sSent[i], sSentN[i], words) != 5;
            sShrooms = sSeen[0][i].shrooms; /* (the bag's, counted here) */
        }
        if (e->kind == E_GATE) {
            snapshot();
            s->phase = sSt.phase, s->cue = sSt.cue, s->applause = sSt.applause, s->ovation = sSt.ovation;
            s->ovations = sSt.ovations, s->stylish = sSt.stylish, s->superguards = sSt.superguards;
            s->restless = sSt.restless, s->guards = sGuardTotal * 4 + sStaggered * 2 + sShellBroken;
            s->shell = sSt.shellHits;
            s->hp = sBoss.currentHp, s->shrooms = sShrooms, s->ap = sAp;
        }
    }
}

int main(void) {
    int seed, v2, i, bad = 0, apart = 0, ovations = 0, told = 0;
    freopen(
#ifdef _WIN32
        "NUL",
#else
        "/dev/null",
#endif
        "w", stdout); /* (the raid's own log) */
    for (seed = 1; seed <= 300; seed++) {
        for (v2 = 0; v2 < 2; v2++) {
            sRng = (unsigned)seed * 2654435761u;
            makeFight();
            play(0, v2, 1, (unsigned)seed * 77u + 1u);
            ovations += v2 ? sSt.ovations : 0;
            play(1, v2, 1, (unsigned)seed * 991u + 5u);
            for (i = 0; i < sFightN; i++) {
                if (memcmp(&sSeen[0][i], &sSeen[1][i], sizeof(Seen)) != 0) {
                    const Seen *a = &sSeen[0][i], *b = &sSeen[1][i];
                    bad++;
                    if (told++ < 8) {
                        fprintf(stderr,
                                "FAILED fight %d %s, event %d (%d): act %d/%d cue %d/%d applause %d/%d ovation %d/%d "
                                "(%d/%d) damage %d/%d hp %d/%d shrooms %d/%d sp %d/%d\n",
                                seed, v2 ? "Showdown" : "raid", i, sFight[i].kind, a->phase, b->phase, a->cue, b->cue,
                                a->applause, b->applause, a->ovation, b->ovation, a->ovations, b->ovations, a->damage,
                                b->damage, a->hp, b->hp, a->shrooms, b->shrooms, a->ap, b->ap);
                    }
                    break;
                }
            }
            play(1, v2, 0, (unsigned)seed * 991u + 5u);
            for (i = 0; i < sFightN && v2; i++) {
                if (memcmp(&sSeen[0][i], &sSeen[1][i], sizeof(Seen)) != 0) {
                    apart++;
                    break;
                }
            }
        }
    }
    if (sLost > 0) {
        fprintf(stderr, "FAILED: %d step messages not made, or not taken\n", sLost);
        bad++;
    }
    if (apart < 200 || ovations < 300) {
        fprintf(stderr, "FAILED: %d of 300 fights apart without the words, %d ovations: not the fight this is for\n", apart,
                ovations);
        bad++;
    }
    fprintf(stderr, "raid_words_test: %s (600 fights, %d ovations; %d of 300 Showdowns apart without the words)\n",
            bad == 0 ? "ok" : "FAILED", ovations, apart);
    return bad != 0;
}
