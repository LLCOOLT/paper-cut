/* Native test: a Paper Mario 64 boss that gives way to its next form does so whole, however many last hits the attack
 * has: five in a row (Patty's Layer Toss), each of them starting its reaction anew. Every hand-off there is, its own
 * scripts (pm64_bosses_aurora.c) played for real by the game's event manager on units without a model; what's only
 * seen or heard is left out. Then the numbers: who hits hard has an attack in its Tattle, and a move of many small hits
 * has the post-game's + 2 once. */
#include "../../port/src/aurora/pm64_bosses_aurora.c"

#include "battle/battle_unit_event.h"

static BattleWork sWork;
static FieldBattleInfo sBattleInfo;
static int sBad;

float portPm64Size(void) { return 1.0f; }
int portBossShadowSize(float width) { return (int)width; }
unsigned portPm64TouchCounters(int touch) { return (void)touch, 0; }
int portPm64SfxPlayName(const char* name, int volume) { return (void)name, (void)volume, 0; }
int portBossFxCheckOn(void) { return 0; }

/* a last hit: the boss leaves with it (bossDamagePre's mark, its HP kept at 1), and its reaction starts anew */
static void hit(void) {
    BattleUnit* boss = BattleGetUnitPtr(_battleWorkPointer, 1);
    if (boss != NULL) {
        if (boss->work[UW_GONE] == 0) {
            boss->work[UW_GONE] = 1, boss->currentHp = 1;
        }
        BattleRunHitEvent(boss, DAMAGE_FLAG_LAST_HIT | DAMAGE_HIT_NORMAL);
    }
}
static USER_FUNC(ringHits) { return (void)event, (void)isFirstCall, hit(), EVT_RETURN_DONE; }

/* five of them, LW(0) frames apart */
static EVT_BEGIN(fiveRings)
    LOOP(5)
        CALL(ringHits)
        WAIT_FRAMES(LW(0))
    END_LOOP
    WAIT_FRAMES(40)
    RETURN
EVT_END()

static void frames(int n) {
    int i;
    while (n-- > 0) {
        gp->renderTime += OSMillisecondsToTicks(17);
        evtmgrMain();
        for (i = 0; i < BATTLE_UNIT_MAX; i++) { /* (BattleCheckUnitBroken) */
            BattleUnit* u = sWork.units[i];
            if (u != NULL && (u->flags & UNIT_FLAG_DELETE_PENDING)) {
                BtlUnit_Delete(u);
            }
        }
    }
}

/* boss b's hand-off under rings gap frames apart (late: and more hits while the next form comes in): that one in on
   stage, it gone */
static int handsOff(int b, int gap, int late) {
    const int next = kBosses[b].spawn1 - 1;
    static BattleUnit sPartner;
    EventEntry* e;
    const int hitsLate = late;
    int i, in = 0, old;
    evtmgrReInit();
    memset(&sWork, 0, sizeof(sWork)), memset(&sPartner, 0, sizeof(sPartner));
    sWork.fbatInfo = &sBattleInfo, sWork.stage.stageSizeX = 200.0f;
    sWork.alliances[0].attackDirection = 1, sWork.alliances[1].attackDirection = -1;
    sWork.units[0] = &sPartner, sPartner.currentKind = UNIT_YOSHI;
    BtlUnit_Entry(&sSpawn[b]);
    BtlUnit_SetPos(sWork.units[1], 90.0f, 0.0f, 0.0f), BtlUnit_SetHomePos(sWork.units[1], 90.0f, 0.0f, 0.0f);
    frames(10);
    e = evtEntry(fiveRings, 10, 0);
    e->unitId = 0, e->lwData[0] = gap, sPartner.attackEventId = e->eventId;
    while (evtCheckID(sPartner.attackEventId)) {
        frames(1);
    }
    while (late-- > 0) {
        frames(40), hit();
    }
    frames(2400);
    old = sWork.units[1] != NULL && bossOfUnit(sWork.units[1]) == b;
    for (i = 0; i < BATTLE_UNIT_MAX; i++) {
        const BattleUnit* u = sWork.units[i];
        in += u != NULL && u != &sPartner && bossOfUnit(u) == next && !(u->attributeFlags & UNIT_ATTR_HIDDEN) &&
              u->currentHp > 0 && u->position.x < 200.0f && u->homePosition.x < 200.0f;
    }
    printf("  %s -> %s, rings %d frames apart%s: %d in, the old one %s%s\n", kBosses[b].english, kBosses[next].english, gap,
           hitsLate ? ", more hits after" : "", in, old ? "still there" : "gone", in == 0 || old ? ": FAIL" : "");
    fflush(stdout);
    return in > 0 && !old;
}

/* unit 1's next move, hit by hit, on unit 0 */
static int sTotal, sHits;
static USER_FUNC(hitCounted) {
    const BattleUnit* u = sWork.units[1];
    (void)event, (void)isFirstCall;
    sHits++, sTotal += sWeapons[bossOfUnit(u)][rtOf(u)->move].hpDamageWork[0];
    return EVT_RETURN_DONE;
}
static EVT_BEGIN(oneTurn)
    CALL(evt_pm64boss_pick, BTL_UNIT_SELF, LW(10), LW(11), LW(12), LW(13), LW(14), LW(15), LW(9), LW(8))
    SET_VALUE(LW(3), 0)
    CALL(evt_pm64boss_mateshits, BTL_UNIT_SELF, LW(2))
    LOOP(0) /* (one by one those that join in: pm64boss_mates, pm64boss_hits) */
        CALL(evt_pm64boss_nextmate, BTL_UNIT_SELF, LW(6))
        IF_INT_NOT_EQUAL(LW(2), 0)
            IF_INT_EQUAL(LW(6), -1)
                BREAK_LOOP
            END_IF
            CALL(evt_pm64boss_matehits, BTL_UNIT_SELF)
        END_IF
        LOOP(0)
            CALL(hitCounted)
            CALL(evt_pm64boss_morehits, BTL_UNIT_SELF, LW(3), LW(0))
            IF_INT_EQUAL(LW(0), 0)
                BREAK_LOOP
            END_IF
        END_LOOP
        IF_INT_EQUAL(LW(2), 0)
            BREAK_LOOP
        END_IF
    END_LOOP
    RETURN
EVT_END()

/* what that boss's turn takes in all with part (%) of its HP left (scale: a fight scaled to Mario's level, %; 0 the post-game's) */
static int turnTakes(const char* name, int part, int scale, int count) {
    static BattleUnit sMario;
    EventEntry* e;
    int b;
    for (b = 0; b < BOSSES && strcmp(kBosses[b].english, name) != 0; b++) {
    }
    evtmgrReInit();
    memset(&sWork, 0, sizeof(sWork)), memset(&sMario, 0, sizeof(sMario));
    sWork.fbatInfo = &sBattleInfo, sWork.stage.stageSizeX = 200.0f;
    sWork.alliances[0].attackDirection = 1, sWork.alliances[1].attackDirection = -1;
    sWork.units[0] = &sMario, sMario.currentKind = UNIT_MARIO, sMario.currentHp = sMario.maxHp = 200;
    for (; count > 0; count--) {
        BtlUnit_Entry(&sSpawn[b]);
    }
    frames(2);
    sWork.units[1]->currentHp = (s16)(sWork.units[1]->maxHp * part / 100);
    sScale = scale;
    sTotal = sHits = 0;
    e = evtEntry(oneTurn, 10, 0);
    e->unitId = 1;
    frames(5);
    sScale = 0;
    printf("  %s with %d%% of its HP%s: %d hits, %d in all\n", name, part, scale ? ", scaled" : "", sHits, sTotal);
    return sTotal;
}

static int numbers(void) {
    int u, i, bad = 0;
    for (u = 0; u < BOSSES; u++) {
        int hp, attack, most = 0;
        for (i = 0; i < BOSS_MOVES && !moveEnd(&kBosses[u].moves[i]); i++) {
            most = kBosses[u].moves[i].kind < MV_HEAL && kBosses[u].moves[i].power > most ? kBosses[u].moves[i].power : most;
        }
        tattleKindNumbers(u, &hp, &attack);
        if ((attack > 0) != (most > 0) || (tableAttack(u) > 0) != (most > 0)) {
            printf("  %s: its Tattle says attack %d (the Log's %d), it hits for %d: FAIL\n", kBosses[u].english, attack,
                   tableAttack(u), most);
            bad = 1;
        }
    }
    bad |= turnTakes("Shy Squad", 100, 0, 1) != 17 || sHits != 15;
    bad |= turnTakes("Shy Squad", 40, 0, 1) != 8 || sHits != 6;
    bad |= turnTakes("Shy Squad", 100, 100, 1) != 15;
    bad |= turnTakes("Tuff Puff", 100, 0, 4) != 6 || sHits != 4;
    bad |= turnTakes("Stilt Guy", 100, 0, 1) != 6 || sHits != 1;
    return bad;
}

int main(void) {
    static const int kGaps[] = {20, 60, 100, 150};
    int b, i, played = 0;
    gp->inBattle = 1, gp->framerate = 60;
    evtmgrInit();
    buildKinds();
    _battleWorkPointer = &sWork;
    for (b = 0; b < BOSSES; b++) {
        for (i = 0; i < 5 && kBosses[b].spawn1 > 0; i++, played++) {
            sBad |= !handsOff(b, kGaps[i % 4], i == 4 ? 8 : 0);
        }
    }
    sBad |= played < 5 * 5;
    sBad |= numbers();
    printf("boss_handoff_test: %d hand-offs, %s\n", played, sBad ? "FAIL" : "ok");
    return sBad;
}
