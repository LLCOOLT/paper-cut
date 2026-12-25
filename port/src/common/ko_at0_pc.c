/* The knock-out a multi-hit move owes a foe an earlier hit took to 0 HP (port/include/port/ko_at0.h).
 *
 * BattleDamageDirect knocks a unit out only on a hit with DAMAGE_FLAG_LAST_HIT. The game's own multi-hit moves
 * always end in one; Screamy's Swarm and Patty's Spin Hop stopped once the foe was at 0 HP, and a Pixl's last pass
 * could miss it, so the foe stood there at 0 HP and went on attacking (jin_10's Spike Tops: two still attacked
 * after one had fallen). No hit of its own here: no damage, no accuracy roll, no counter. */
#include "port/ko_at0.h"
#include "battle/battle.h"
#include "battle/battle_damage.h"
#include "battle/battle_sub.h"
#include "battle/battle_unit.h"
#include "manager/evtmgr_cmd.h"

#include <stdio.h>

static void koAt0(BattleUnit* self, BattleUnit* unit, s32 partId) {
    BattleUnitPart* part;
    if (unit == NULL || unit->currentHp > 0 || !(unit->tokenFlags & TOKEN_FLAG_WAS_HIT) ||
        (unit->damageCode & DAMAGE_FLAG_KO) || BtlUnit_CheckStatus(unit, STATUS_INSTANT_KILL)) {
        return;
    }
    part = BtlUnit_GetPartsPtr(unit, partId);
    if (part == NULL) {
        return;
    }
    printf("[ko at 0] unit kind %d, at 0 HP from a hit that wasn't the move's last: knocked out\n",
           (int)unit->currentKind);
    fflush(stdout);
    BattleDamageDirect(self != NULL ? self->unitId : -5, unit, part, 0, 0, DAMAGE_FLAG_LAST_HIT | DAMAGE_HIT_STATUS_ONLY,
                       0, 0);
}

USER_FUNC(portKoAt0) {
    BattleWork* wp = _battleWorkPointer;
    (void)isFirstCall;
    koAt0(BattleGetUnitPtr(wp, BattleTransID(event, BTL_UNIT_SELF)),
          BattleGetUnitPtr(wp, BattleTransID(event, evtGetValue(event, event->args[0]))),
          evtGetValue(event, event->args[1]));
    return EVT_RETURN_DONE;
}

void portKoAt0TargetsNow(BattleUnit* attacker) {
    BattleWork* wp = _battleWorkPointer;
    const BattleWorkWeaponTargets* targets = &wp->weaponTargets;
    int i;
    for (i = 0; i < targets->numTargets; i++) {
        const BattleWorkTarget* t = &targets->targets[targets->targetIndices[i]];
        koAt0(attacker, BattleGetUnitPtr(wp, t->unitIdx), t->partIdx);
    }
}

USER_FUNC(portKoAt0Targets) {
    (void)isFirstCall;
    portKoAt0TargetsNow(BattleGetUnitPtr(_battleWorkPointer, BattleTransID(event, BTL_UNIT_SELF)));
    return EVT_RETURN_DONE;
}
