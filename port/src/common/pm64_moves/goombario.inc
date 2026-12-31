/* Goombario's battle moves (pm64_partner_pc.c includes this): his charge, tattle and roll; what he does is in the file
 * included at the end. */
#include "battle/battle_mario.h"
#include "battle/battle_monosiri.h"
#include "evt/evt_msg.h"

/* Tattle's help weapon (its row's help): no action command, so no help text (acHelpMsg NULL) */
static BattleWeapon sGoombarioNoHelp;
#include "goombario_leap.inc" /* his leap, the fall and how long the way back takes */

/* goombarioChargeWeapon(weapon): weapon := a copy of it charging +2, PM64's every time (Charge adds 2 to his next
 * attack, at every rank, and adds up) */
static USER_FUNC(goombarioChargeWeapon) {
    static BattleWeapon sCopy;
    const BattleWeapon* src = (const BattleWeapon*)evtGetValue(event, event->args[0]);
    if (src == NULL) {
        return EVT_RETURN_DONE;
    }
    if (src != &sCopy) {
        memcpy(&sCopy, src, sizeof(sCopy));
    }
    sCopy.chargeStrength = 2;
    evtSetValue(event, event->args[0], (EvtWord)&sCopy);
    return EVT_RETURN_DONE;
}

/* goombarioChargeNow(weapon): the weapon's charge on himself, with its sparkle and message. Not a CheckDamage: a hit on
 * the acting unit, even one that only brings a status, plays its hurt event in place of the move's script (the game's
 * own Charge ends on it), and his hop never came */
static USER_FUNC(goombarioChargeNow) {
    BattleUnit* self = evtUnit(event, BTL_UNIT_SELF);
    BattleWeapon* w = (BattleWeapon*)evtGetValue(event, event->args[0]);
    (void)isFirstCall;
    if (self != NULL && w != NULL) {
        BattleSetStatusDamageFromWeapon(self, self, BtlUnit_GetPartsPtr(self, BtlUnit_GetBodyPartsId(self)), w,
                                        DAMAGE_FLAG_LAST_HIT);
    }
    return EVT_RETURN_DONE;
}

/* goombarioTattle(unit, out): out := the unit's tattle line (TTYD's, as Goombella's Tattle reads it); the unit's
 * kind is marked tattled (its HP shows from now on, its log entry opens) */
static USER_FUNC(goombarioTattle) {
    const BattleUnit* unit =
        BattleGetUnitPtr(_battleWorkPointer, BattleTransID(event, evtGetValue(event, event->args[0])));
    const TattleEntry* entry;
    if (unit == NULL || (entry = battleGetUnitMonosiriPtr(unit->currentKind)) == NULL) {
        evtSetValue(event, event->args[1], 0);
        return EVT_RETURN_DONE;
    }
    evtSetValue(event, event->args[1], (EvtWord)entry->tattleBtlTag);
    battleSetUnitMonosiriFlag(unit->currentKind);
    return EVT_RETURN_DONE;
}


#define ROLL_WAIT 8            /* so many frames he flies as he is before the roll */
#define ROLL_HALF_TURN 6       /* frames for each half turn */
#define ROLL_STEP 30.0f        /* degrees a frame */
#define ROLL_CENTRE 12.0f      /* while he rolls he turns about his middle, not his feet */

/* (slow frames of the leap, more than one half turn 0/1): the roll in the air. He snaps upside down and rolls back on to his
 * feet; with more half turns, as many as the leap has time for, he comes round again. Runs beside the leap. */
static USER_FUNC(goombarioRoll) {
    BattleUnit* unit = evtUnit(event, BTL_UNIT_SELF);
    s32 halfTurns = 1;
    s32 frame;

    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    if (isFirstCall) {
        event->userdata[0] = 0;
        /* a turn left over from a bounce: he faces the right way at once, but leans until he rolls */
        BtlUnit_SetRotate(unit, unit->rotation.x, 0.0f, unit->rotation.z);
    }
    if (evtGetValue(event, event->args[1]) != 0) {
        halfTurns = ((s32)evtGetValue(event, event->args[0]) - 4) / 3;
        if (halfTurns % 2 == 0) {
            halfTurns--; /* an even number would leave him on his head */
        }
        if (halfTurns < 1) {
            halfTurns = 1;
        }
    }
    frame = (s32)++event->userdata[0] - ROLL_WAIT;
    if (frame >= halfTurns * ROLL_HALF_TURN) {
        BtlUnit_SetRotate(unit, 0.0f, 0.0f, 0.0f); /* on his feet again */
        BtlUnit_SetRotateOffset(unit, 0.0f, 0.0f, 0.0f);
        return EVT_RETURN_DONE;
    }
    if (frame > 0) {
        const f32 facing = unit->faceDirection < 0 ? -1.0f : 1.0f;

        BtlUnit_SetRotate(unit, 0.0f, 0.0f, (180.0f + ROLL_STEP * (f32)frame) * facing);
        BtlUnit_SetRotateOffset(unit, 0.0f, ROLL_CENTRE, 0.0f);
    }
    return EVT_RETURN_BLOCK;
}

#undef ROLL_WAIT
#undef ROLL_HALF_TURN
#undef ROLL_STEP
#undef ROLL_CENTRE

#include "goombario_moves.inc" /* his four scripts and the ways back */
