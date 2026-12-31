/* Native test: a move that goes round its foes (ko_at0_pc.c's portNextStandingTarget, portFirstTargetAgain): a foe that
 * fell is passed over, falling or gone, the list is never read past its end, and none left ends the move. */
#include "../../port/src/common/ko_at0_pc.c"

#include <string.h>

static BattleWork sWork;
BattleWork* _battleWorkPointer = &sWork;
static BattleUnit sUnit[8];
static EvtWord sVar[2];
static int sBad, sReadOutside;

BattleUnit* BattleGetUnitPtr(BattleWork* wp, s32 id) {
    if (id < 0 || id >= 8) {
        sReadOutside = 1;
        return NULL;
    }
    return wp->units[id];
}
BattleUnitPart* BtlUnit_GetPartsPtr(BattleUnit* unit, s32 part) { return (void)unit, (void)part, NULL; }
BOOL BtlUnit_CheckStatus(BattleUnit* unit, StatusEffectType type) {
    return type == STATUS_INSTANT_KILL && unit->instantKillStrength != 0;
}
void BattleDamageDirect(s32 unitId, BattleUnit* target, BattleUnitPart* part, s32 damage, s32 fpDamage, u32 result, u32 pattern, s32 flag) {
    (void)unitId, (void)target, (void)part, (void)damage, (void)fpDamage, (void)result, (void)pattern, (void)flag;
}
s32 BattleTransID(EventEntry* event, s32 id) { return (void)event, id; }
EvtWord evtGetValue(EventEntry* event, EvtWord v) { return (void)event, v; }
EvtWord evtSetValue(EventEntry* event, EvtWord var, EvtWord v) { return (void)event, sVar[var] = v; }

/* n foes, units 1 to n; what an older, longer list left behind them: unit 7, long gone */
static void foes(int n) {
    int i;
    memset(&sWork, 0, sizeof(sWork));
    memset(sUnit, 0, sizeof(sUnit));
    for (i = 0; i < 74; i++) {
        sWork.weaponTargets.targetIndices[i] = (s8)(i < n ? n - 1 - i : 73); /* (any order of the list's own) */
        sWork.weaponTargets.targets[i].unitIdx = 7;
    }
    for (i = 0; i < n; i++) {
        sWork.weaponTargets.targets[n - 1 - i].unitIdx = (s8)(i + 1);
        sWork.weaponTargets.targets[n - 1 - i].partIdx = (s8)(i + 11);
        sWork.units[i + 1] = &sUnit[i + 1];
        sUnit[i + 1].currentHp = 10;
    }
    sWork.weaponTargets.numTargets = (s8)n;
}

static int ask(int (*f)(EventEntry*, BOOL)) {
    static EvtWord args[2] = {0, 1};
    EventEntry e;
    memset(&e, 0, sizeof(e));
    e.args = args;
    sVar[0] = sVar[1] = 99;
    if (f(&e, TRUE) != EVT_RETURN_DONE) {
        sBad = 1;
    }
    return (int)sVar[0];
}

static void want(const char* what, int got, int unit) {
    const int part = unit > 0 ? unit + 10 : 0;
    if (got != unit || (int)sVar[1] != part || sReadOutside) {
        printf("FAIL: %s: unit %d part %d, not unit %d part %d%s\n", what, got, (int)sVar[1], unit, part,
               sReadOutside ? " (a unit that was never there asked for)" : "");
        sBad = 1;
    }
    sReadOutside = 0;
}

int main(void) {
    int i;
    /* three foes, all up: round and round */
    foes(3);
    for (i = 0; i < 7; i++) {
        want("round", ask(portNextStandingTarget), (i + 1) % 3 + 1);
    }
    /* the front one of two felled by the first ring: falling (in its place, 0 HP), then gone */
    foes(2);
    sUnit[1].currentHp = 0;
    want("the first felled", ask(portNextStandingTarget), 2);
    want("falling", ask(portNextStandingTarget), 2);
    sWork.units[1] = NULL;
    want("gone", ask(portNextStandingTarget), 2);
    want("gone, again", ask(portNextStandingTarget), 2);
    want("the rating, the first gone", ask(portFirstTargetAgain), 2);
    sUnit[2].currentHp = 0;
    want("all felled", ask(portNextStandingTarget), -1);
    want("the rating, falling", ask(portFirstTargetAgain), 2);
    sWork.units[2] = NULL;
    want("the rating, nobody", ask(portFirstTargetAgain), -1);
    /* one foe */
    foes(1);
    want("one foe", ask(portNextStandingTarget), 1);
    sUnit[1].instantKillStrength = 1; /* (on its way out with HP left: a KO hit) */
    want("one foe on its way out", ask(portNextStandingTarget), -1);
    sUnit[1].instantKillStrength = 0;
    sUnit[1].flags = UNIT_FLAG_DELETE_PENDING;
    want("one foe being deleted", ask(portNextStandingTarget), -1);
    /* after the game's own GetSelectNextEnemy went past the end */
    foes(3);
    sWork.weaponTargets.currentTarget = 3;
    want("the rating, the list at its end", ask(portFirstTargetAgain), 1);
    foes(0);
    want("no foe", ask(portNextStandingTarget), -1);
    printf("move_targets_test: %s\n", sBad ? "FAIL" : "ok");
    return sBad;
}
