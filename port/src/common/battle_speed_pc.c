/* Faster battles (port/include/port/battle_speed.h). The decision is made
 * once per battle frame from the battle's own state, so it is the same for
 * the same run (the guard windows it widens are game logic); the backend's
 * frame pacing then follows it (speed_aurora.c; headless has no pacing).
 *
 * The player acts while:
 * - an action command is set up or running (actionCommands.maincb: from
 *   BattleActionCommandSetup until its main callback finishes);
 * - a Stylish move's window is being checked (BattleAcrobatMain);
 * - the command menu is open (BATTLE_FLAG_COMMAND_INPUT), so the cursor and
 *   the menus keep their pace;
 * - a Star Special (a move costing Star Power) is under way: its minigames
 *   read the pad themselves.
 * - an enemy's attack on Mario or his partner is under way, with Real-time
 *   guards on (battle_speed_guard): from its declaration (btlevtcmd_
 *   AttackDeclare, AttackDeclareAll) until GUARD_TAIL frames after its last
 *   guard was judged, so the attack's wind-up and its hits are seen at 1x and
 *   a guard or Superguard is timed as in the original (GitHub suggestion).
 *   It ends early when another unit acts, and after GUARD_GIVEUP frames with
 *   no guard judged (an attack that missed, or never reached a guard).
 * 1x then, and for HOLD frames after, so back-to-back commands (a Power
 * Bounce's, a Stylish after a jump) don't flicker between speeds.
 *
 * All of it is counted in battle frames from the battle's own events, so it
 * is the same for the same run; online co-op's shared battles stay at 1x
 * throughout (portStateSyncSharedBattle), as before.
 *
 * $TTYD_BATTLE_SPEED_LOG (tests): each change of speed and each guard's
 * window logged. */
#include "battle/battle.h"
#include "battle/battle_database_common.h"
#include "battle/battle_unit.h"
#include "driver/seqdrv.h"
#include "port/battle_speed.h"
#include "port/settings.h"
#include "port/statesync.h"
#include <dolphin/vi.h>
#include <stdio.h>
#include <stdlib.h>

#define HOLD 20          /* frames at 1x after the player last acted */
#define GUARD_TAIL 45    /* frames at 1x after a guard is judged: a many-hit attack's next hit */
#define GUARD_GIVEUP 600 /* frames at 1x after an attack's declaration with no guard judged */

static const int kPct[3] = {100, 150, 200};
static int* sSetting;
static int sMarked;
static int sCalm; /* frames since the player last acted */
static int sPct = 100;
static int sLog = -1;
static int* sGuardSetting;
static int sGuarding;    /* an enemy's attack on the player's side under way (Real-time guards) */
static int sGuardLeft;   /* battle frames it stays so: GUARD_GIVEUP from its declaration, GUARD_TAIL from a guard */
static s32 sGuardActive; /* the acting unit's id as it was declared: another unit acting ends it */
static const BattleWork* sGuardBattle;

static int setting(void) {
    if (sSetting == NULL) {
        sSetting = portSettingsDeclare("battle_speed", 0, 0, 2);
    }
    return *sSetting;
}

static int logging(void) {
    if (sLog < 0) {
        sLog = getenv("TTYD_BATTLE_SPEED_LOG") != NULL;
    }
    return sLog;
}

static int guardSetting(void) {
    if (sGuardSetting == NULL) {
        sGuardSetting = portSettingsDeclare("battle_speed_guard", 1, 0, 1);
    }
    return *sGuardSetting;
}

void portBattleSpeedMark(void) {
    sMarked = 1;
}

static int playerSide(BattleWork* wp, const BattleUnit* u) {
    return u != NULL && (u == BattleGetMarioPtr(wp) || u == BattleGetPartyPtr(wp));
}

static void guardStart(BattleWork* wp, const BattleUnit* attacker, const BattleUnit* target, const char* what) {
    if (setting() <= 0 || !guardSetting()) {
        return;
    }
    if (logging() && !sGuarding) {
        printf("[battlespeed] retrace %u: %s by unit %d (kind %d) on unit %d declared: 1x until its guard\n",
               (unsigned)VIGetRetraceCount(), what, (int)attacker->unitId, (int)attacker->currentKind,
               (int)target->unitId);
        fflush(stdout);
    }
    sGuarding = 1;
    sGuardLeft = GUARD_GIVEUP;
    sGuardActive = wp->activeUnitId;
    sGuardBattle = wp;
}

void portBattleSpeedAttack(void* attacker, void* target) {
    BattleWork* wp = _battleWorkPointer;
    const BattleUnit* a = (const BattleUnit*)attacker;
    const BattleUnit* t = (const BattleUnit*)target;
    if (wp == NULL || a == NULL || a->alliance == 0 || !playerSide(wp, t)) {
        return; /* only a foe's (or a stage object's) attack on Mario or his partner */
    }
    guardStart(wp, a, t, "an attack");
}

void portBattleSpeedAttackAll(void* attacker) {
    BattleWork* wp = _battleWorkPointer;
    const BattleUnit* a = (const BattleUnit*)attacker;
    const BattleWorkWeaponTargets* wt;
    int i;
    if (wp == NULL || a == NULL || a->alliance == 0) {
        return;
    }
    wt = &wp->weaponTargets;
    for (i = 0; i < wt->numTargets; i++) {
        const BattleUnit* t = BattleGetUnitPtr(wp, wt->targets[wt->targetIndices[i]].unitIdx);
        if (playerSide(wp, t)) {
            guardStart(wp, a, t, "an attack on everyone");
            return;
        }
    }
}

void portBattleSpeedGuardJudged(void) {
    if (sGuarding) {
        sGuardLeft = GUARD_TAIL; /* (a many-hit attack's next hit is declared once: 1x a moment more) */
    } else if (setting() > 0 && guardSetting() && _battleWorkPointer != NULL) {
        /* a guard judged with no attack declared before it (a script that hits without declaring): its next
         * hits at 1x */
        sGuarding = 1;
        sGuardLeft = GUARD_TAIL;
        sGuardActive = _battleWorkPointer->activeUnitId;
        sGuardBattle = _battleWorkPointer;
    }
    if (logging()) {
        printf("[battlespeed] retrace %u: a guard judged at %d%%\n", (unsigned)VIGetRetraceCount(), sPct);
        fflush(stdout);
    }
}

/* this frame: whether an enemy's attack keeps the battle at 1x (and the frames it has left counted down) */
static int guarding(BattleWork* wp) {
    if (!sGuarding) {
        return 0;
    }
    if (wp != sGuardBattle || wp->activeUnitId != sGuardActive || setting() <= 0 || !guardSetting() ||
        --sGuardLeft <= 0) {
        if (logging()) {
            printf("[battlespeed] retrace %u: the attack's 1x ends (%s)\n", (unsigned)VIGetRetraceCount(),
                   sGuardLeft <= 0 ? "its time is up" : "another unit acts, or a new battle");
            fflush(stdout);
        }
        sGuarding = 0;
        return 0;
    }
    return 1;
}

const BattleWeapon* portBattleWeaponUsed(const BattleWork* wp) {
    /* (the weapon the targets were last picked for stays there when the player goes back and picks an action with none:
       Appeal, Defend, Run Away, Change Partner, Charge. The action running is the weapon's only by its own script) */
    const BattleWeapon* w = wp != NULL ? wp->weaponTargets.weapon : NULL;
    const BattleUnit* u = w != NULL ? BattleGetUnitPtr((BattleWork*)wp, wp->activeUnitId) : NULL;
    return u != NULL && w->attackEvtScript != NULL && (const void*)u->attackEventCode == (const void*)w->attackEvtScript ? w : NULL;
}

void portBattleSpeedUpdate(BattleWork* wp) {
    const BattleWeapon* w = portBattleWeaponUsed(wp);
    const int guard = guarding(wp);
    const int acting = wp->actionCommands.maincb != NULL || sMarked || (wp->flags & BATTLE_FLAG_COMMAND_INPUT) ||
                       ((wp->flags & BATTLE_FLAG_ACT_DECIDED) && w != NULL && w->baseSpCost > 0) || guard;
    const int s = setting();
    int pct;
    sMarked = 0;
    sCalm = acting ? 0 : sCalm < HOLD ? sCalm + 1 : HOLD;
    pct = s > 0 && s < 3 && sCalm >= HOLD && !portStateSyncSharedBattle() ? kPct[s] : 100;
    if (pct != sPct && logging()) {
        printf("[battlespeed] retrace %u: %d%%%s\n", (unsigned)VIGetRetraceCount(), pct,
               pct == 100 ? (guard ? " (an enemy attacks: guard at 1x)" : acting ? " (the player acts)" : "") : "");
        fflush(stdout);
    }
    sPct = pct;
}

int portBattleSpeedPct(void) {
    return seqGetSeq() == SEQ_BATTLE ? sPct : 100;
}

int portBattleSpeedOn(void) {
    return seqGetSeq() == SEQ_BATTLE && setting() > 0 && !portStateSyncSharedBattle();
}

int portBattleSpeedFrames(int frames) {
    const int pct = portBattleSpeedPct();
    int n;
    if (pct <= 100) {
        return frames;
    }
    n = (frames * pct + 50) / 100;
    if (n > 30) {
        n = 30;
    }
    if (logging()) {
        printf("[battlespeed] retrace %u: a guard window of %d frames is %d at %d%%\n", (unsigned)VIGetRetraceCount(),
               frames, n, pct);
        fflush(stdout);
    }
    return n;
}
