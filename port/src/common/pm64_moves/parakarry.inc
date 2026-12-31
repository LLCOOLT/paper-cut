/* Parakarry's battle moves (pm64_partner_pc.c includes this): the hit of Air Lift; what he does is in the file below. */

/* parakarryGrab(unit): before Air Lift's hit on the unit, its turn as it is (Gale Force's reaction turns it) and
 * no damage code yet (parakarryCarried reads the one the hit leaves) */
static Vec  sParakarryHeldRot PORT_STATE_DATA;
static USER_FUNC(parakarryGrab) {
    BattleUnit* unit = evtUnit(event, event->args[0]);
    if (unit != NULL) {
        sParakarryHeldRot = unit->rotation;
        unit->damageCode = 0;
    }
    return EVT_RETURN_DONE;
}

/* parakarryCarried(unit, out): out := 1 when Air Lift's hit blew the unit away (TTYD's Gale Force landed). Then
 * TTYD's blow-away reaction (subsetevt_blow_dead or the unit's own event 58: it spins and drifts off by itself) is
 * stopped, the unit turned back, and Parakarry carries it off himself. A foe with a blow-away event of its own keeps it
 * (out 0): that event also settles what depends on the foe (Cortez's list of weapons, read again when he falls; a
 * Magikoopa's clones) and pays its coins and Star Points, so he lets go and it is blown off as at Gale Force. */
static USER_FUNC(parakarryCarried) {
    BattleUnit* unit = evtUnit(event, event->args[0]);
    int held = 0;
    if (unit != NULL && (unit->damageCode & DAMAGE_HIT_MASK) == DAMAGE_HIT_GALE_FORCE && BtlUnit_CheckData(unit, 58)) {
        printf("[pm64] Air Lift: unit kind %d is blown away by its own event\n", (int)unit->currentKind);
        fflush(stdout);
    } else if (unit != NULL && (unit->damageCode & DAMAGE_HIT_MASK) == DAMAGE_HIT_GALE_FORCE) {
        if (unit->damageEventId != 0) {
            evtDeleteID(unit->damageEventId);
            unit->damageEventId = 0;
        }
        unit->rotation = sParakarryHeldRot;
        held = 1;
    }
    evtSetValue(event, event->args[1], held);
    return EVT_RETURN_DONE;
}

#include "parakarry_moves.inc" /* his four scripts */
