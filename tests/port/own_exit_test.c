/* Native test: a foe that settles something as it's blown away (its data event 58) is left to do it by the partners'
 * moves that take a foe out of the fight, Parakarry's Air Lift and Thoreau's Big Fling. A split Magikoopa's clones go
 * with it, so the fight can end; Cortez's sword is struck off his list, which his last fall goes through. The moves and
 * the foes' own scripts (unit_kamec.c, unit_boss_cortez_sword.c) are played for real by the game's event manager, on
 * units without a model; the damage's outcome is given, and what's only seen, heard or pressed is left out. */
#include "evt/evt_cmd.h"

/* (the moves' own calls for what's seen, heard and pressed) */
#define btlevtcmd_WeaponAftereffect noShow
#define btlevtcmd_AttackDeclare noShow
#define btlevtcmd_WaitGuardMove noShow
#define btlevtcmd_CommandPayWeaponCost noShow
#define btlevtcmd_CommandGetWeaponActionLv noShow
#define btlevtcmd_AcSetDifficulty noShow
#define btlevtcmd_AcGetDifficulty noShow
#define btlevtcmd_AcSetParamAll noShow
#define btlevtcmd_AcSetGaugeParam noShow
#define btlevtcmd_AcSetFlag noShow
#define btlevtcmd_SetupAC noShow
#define btlevtcmd_StartAC noShow
#define btlevtcmd_StopAC noShow
#define btlevtcmd_ResultAC noShow
#define btlevtcmd_ACSuccessEffect noShow
#define btlevtcmd_AudienceDeclareACResult noShow
#define btlevtcmd_InviteApInfoReport noShow
#define btlevtcmd_GetResultPrizeLv noShow
#define btlevtcmd_AcGetOutputParam pressedAll
#define btlevtcmd_GetResultAC pressedWell
#define kAnims kThoreauAnims
#include "../../port/src/common/pixl_thoreau_pc.c"
#undef kAnims
#include "../../port/src/common/pm64_partner_pc.c"

#include "battle/battle_unit_event.h"

extern BattleUnitKind unit_kamec, unit_kamec_bunsin, unit_boss_cortez_sword;

static BattleWork sWork;
static FieldBattleInfo sInfo;
static BattleUnit sUnits[6];
static BattleUnitPart sParts[6];
static BattleWeapon* sWeapon;
static int sBad, sHitCode;

/* --- what the damage comes to: its own reaction, as battle_damage.c starts it */
s32 BattleCheckDamage(BattleUnit* attacker, BattleUnit* target, BattleUnitPart* part, BattleWeapon* weapon, s32 flags) {
    (void)attacker, (void)part, (void)weapon, (void)flags;
    if (sHitCode & DAMAGE_FLAG_DEFEATED) {
        target->currentHp = 0;
    }
    BattleRunHitEvent(target, DAMAGE_FLAG_LAST_HIT | sHitCode);
    return 1;
}
s32 BattlePreCheckDamage(BattleUnit* a, BattleUnit* t, BattleUnitPart* p, BattleWeapon* w, u32 f) {
    return (void)a, (void)t, (void)p, (void)w, (void)f, 1;
}
BattleWeapon* BattleGetSelectWeapon(BattleWork* wp) { return (void)wp, sWeapon; }

/* --- what's only seen or heard */
USER_FUNC(noShow) { return (void)event, (void)isFirstCall, EVT_RETURN_DONE; }
USER_FUNC(pressedAll) { return evtSetValue(event, event->args[1], 100), EVT_RETURN_DONE; }
USER_FUNC(pressedWell) { return evtSetValue(event, event->args[0], 2), EVT_RETURN_DONE; }
#define NO_SHOW(name) \
    USER_FUNC(name) { return EVT_RETURN_DONE; }
NO_SHOW(pixlBtlLog)
NO_SHOW(pixlBtlAnim)
NO_SHOW(pixlBtlAnimWait)
NO_SHOW(pixlBtlFx)
NO_SHOW(pixlBtlSfx)
NO_SHOW(pixlBtlReleaseHeld)

static BattleUnit* put(int slot, BattleUnitKind* kind, int alliance, float x) {
    BattleUnit* u = &sUnits[slot];
    BattleUnitPart* p = &sParts[slot];
    memset(u, 0, sizeof(*u)), memset(p, 0, sizeof(*p));
    u->unitId = slot, u->alliance = (s8)alliance, u->faceDirection = alliance ? -1 : 1;
    u->position.x = u->homePosition.x = x;
    u->sizeMultiplier = 1.0f, u->maxHp = u->currentHp = 7;
    u->parts = p, p->owner = u, p->poseId = -1;
    sWork.units[slot] = u;
    if (kind != NULL) {
        u->kindParams = kind, u->currentKind = kind->unitType, u->dataTable = kind->dataTable;
        evtEntry(kind->initEventCode, 10, 0)->unitId = slot;
    }
    return u;
}

/* a fight of the partner in slot 0 and the foe (its own scripts started) in slot 1 */
static void fight(BattleUnitKind* foe) {
    evtmgrReInit();
    memset(&sWork, 0, sizeof(sWork));
    sWork.fbatInfo = &sInfo, sWork.stage.stageSizeX = 200.0f;
    put(0, NULL, 0, -80.0f)->currentKind = UNIT_YOSHI;
    put(1, foe, 1, 60.0f);
    evtmgrMain(), evtmgrMain();
}

static void splitMagikoopa(void) {
    int i;
    fight(&unit_kamec);
    for (i = 2; i <= 4; i++) {
        put(i, &unit_kamec_bunsin, 1, 60.0f + 40.0f * (float)(i - 1));
    }
    evtmgrMain(), evtmgrMain();
    for (i = 2; i <= 4; i++) {
        sUnits[i].work[1] = 1; /* (a clone: spawn_event) */
    }
}

/* the partner's move at the foe in slot 1, with its hit's outcome: how many foes are left in the fight */
static int play(BattleWeapon* weapon, void* script, int hitCode) {
    EventEntry* e;
    int i, f, left = 0;
    sWork.weaponTargets.numTargets = 1, sWork.weaponTargets.targets[0].unitIdx = 1, sWork.weaponTargets.targets[0].partIdx = 1;
    sHitCode = hitCode, sWeapon = weapon;
    e = evtEntry(script, 10, 0);
    e->unitId = 0, sUnits[0].attackEventId = e->eventId;
    for (f = 0; f < 3000; f++) {
        gp->renderTime += OSMillisecondsToTicks(17);
        evtmgrMain();
        for (i = 0; i < 6; i++) { /* (BattleCheckUnitBroken, BtlUnit_Delete) */
            BattleUnit* u = sWork.units[i];
            if (u != NULL && (u->flags & UNIT_FLAG_DELETE_PENDING)) {
                evtDeleteID(u->waitEventId), evtDeleteID(u->damageEventId);
                sWork.units[i] = NULL;
            }
        }
    }
    for (i = 1; i < 6; i++) {
        left += sWork.units[i] != NULL;
    }
    return evtCheckID(sUnits[0].attackEventId) ? -1 : left; /* (-1: the move never ends) */
}

static void want(const char* what, int got, int foes) {
    printf("  %s: %d foes left%s\n", what, got, got == foes ? "" : ": FAIL");
    fflush(stdout);
    sBad |= got != foes;
}

int main(void) {
    static BattleDataEntry sPlain[] = {{0, NULL}};
    static BattleWeapon sLift;
    BattleWeapon* fling = gPixl_thoreau.moves[3].weapon;
    const int beaten = DAMAGE_HIT_NORMAL | DAMAGE_FLAG_KO | DAMAGE_FLAG_DEFEATED;
    gp->inBattle = 1, gp->framerate = 60;
    evtmgrInit();
    _battleWorkPointer = &sWork;
    splitMagikoopa();
    want("Air Lift takes a split Magikoopa", play(&sLift, sAirLiftEvt, DAMAGE_HIT_GALE_FORCE), 0);
    splitMagikoopa();
    want("Big Fling at a split Magikoopa, its landing the end of it", play(fling, fling->attackEvtScript, beaten), 0);
    splitMagikoopa();
    want("Big Fling at a split Magikoopa that stands it: its clones gone", play(fling, fling->attackEvtScript, DAMAGE_HIT_NORMAL), 1);
    /* one with no such event: carried and flung out by the move itself, as ever */
    fight(&unit_kamec);
    sUnits[1].dataTable = sPlain;
    want("Air Lift takes an ordinary foe", play(&sLift, sAirLiftEvt, DAMAGE_HIT_GALE_FORCE), 0);
    fight(&unit_kamec);
    sUnits[1].dataTable = sPlain;
    want("Big Fling at an ordinary foe", play(fling, fling->attackEvtScript, DAMAGE_HIT_NORMAL), 0);
    /* Cortez (slot 2, his list alone) and his sword */
    fight(&unit_boss_cortez_sword);
    put(2, NULL, 1, 100.0f)->work[1] = 1;
    sUnits[1].work[0] = 2;
    want("Air Lift takes Cortez's sword", play(&sLift, sAirLiftEvt, DAMAGE_HIT_GALE_FORCE), 1);
    printf("  the sword on Cortez's list: %d%s\n", (int)sUnits[2].work[1], sUnits[2].work[1] == -1 ? "" : ": FAIL");
    sBad |= sUnits[2].work[1] != -1;
    printf("own_exit_test: %s\n", sBad ? "FAIL" : "ok");
    return sBad;
}
