/* A partner hit in the middle of its own move (port/include/port/members.h, portPartnerMoveCut).
 *
 * BattleRunHitEventDirect deletes the unit's attack event, so whatever the move's script would have put back at its
 * end stays as it was in that frame. The game's own partners' hurt event turns them upright and no more: their moves
 * swell, lift and fade them where nothing can hit them. The port's partners' moves (Paper Mario 64's, the Pixls',
 * Luigi's partners') can be cut anywhere, so everything a move may change on its unit goes back here, in one place for
 * all of them, and on the others it moved (a foe turned over, sunk or shaken, Mario in the air), with each kind's own
 * leftovers (a PM64 row and held effects, a Pixl's look and the foe it holds). What
 * lies under a move is left be: the unit's own turn and size (baseRotation, baseScale), its place (the hurt walks it
 * home) and its statuses. */
#include "port/bros_attacks.h"
#include "port/members.h"
#include "port/pixl.h"
#include "port/pm64.h"
#include "battle/battle.h"
#include "battle/battle_event_cmd.h"
#include "battle/battle_unit.h"
#include "evt/evt_cmd.h"
#include "manager/evtmgr.h"
#include "mario/mario_party.h"
#include <math.h>

extern EvtWord christine_dictionary_event[]; /* unit_party_christine.c: the tattle card, run beside the move */

/* a tattle cut short (Goombario's Tattle, Tippi's and Tiptron's Scan, Blooey's Read): its card is an event of its own
 * that stays up until the move's script tells it to go, by the unit's work word 0 (unit_party_christine.c's
 * _dictionary: 1 open, 2 and 3 shown, 4 close, 5 closing, 6 done). Told here. Left up, the next tattle's word opened
 * the old card's foe, by then gone: a crash */
static void tattleCardClose(BattleUnit* unit) {
    const EventWork* ew = evtGetWork();
    int i;
    for (i = 0; ew != NULL && i < ew->count; i++) {
        const EventEntry* e = &ew->entries[i];
        if ((e->flags & EVENT_ACTIVE) && e->unitId == unit->unitId && e->restartFrom == (void*)christine_dictionary_event) {
            if (unit->work[0] == 2 || unit->work[0] == 3) {
                unit->work[0] = 4;
            } else if (unit->work[0] < 2) {
                unit->work[0] = 6; /* (not up yet) */
            }
            return;
        }
    }
}

/* a move's inline events (a fade, a shake, a spin beside it) are no part of its script: the game deletes the script and
 * they'd run on over the hurt, a fade out to its end with nothing to fade back in. Every event of the unit's begun since
 * the move began goes, but the tattle card (told to close above) and those that wait for another or go with one */
static void moveEventsEnd(const BattleUnit* unit) {
    const EventWork* ew = evtGetWork();
    int i;
    for (i = 0; ew != NULL && i < ew->count; i++) {
        EventEntry* e = &ew->entries[i];
        if ((e->flags & EVENT_ACTIVE) && e->unitId == unit->unitId && e->eventId > unit->attackEventId &&
            e->waitingEvent == NULL && e->brotherEvent == NULL && e->eventId != unit->damageEventId &&
            e->eventId != unit->waitEventId && e->eventId != unit->phaseEventId &&
            e->restartFrom != (void*)christine_dictionary_event) {
            evtDelete(e);
        }
    }
}

/* how each other unit stood as the move began */
static struct {
    BattleUnit* unit; /* NULL: none */
    BattleUnitType kind;
    Vec rotation, rotationOffset, scale, displayOffset;
} sStood[BATTLE_UNIT_MAX];
static const BattleUnit* sStoodFor;

static int portPartner(const BattleUnit* unit) {
    const int host = BattleTransPartyId((BattleUnitType)unit->currentKind);
    return host >= 1 && host <= 7 && portMemberOfUnit(host, unit->kindParams) >= PORT_MEMBER_PM64_FIRST;
}

USER_FUNC(portAddedAttackWait) {
    const BattleUnit* unit = BattleGetUnitPtr(_battleWorkPointer, _battleWorkPointer->activeUnitId);
    if (unit == NULL || !(portPartner(unit) || portBrosAttacksActive())) {
        return EVT_RETURN_DONE;
    }
    return btlevtcmd_WaitAttackEnd(event, isFirstCall);
}

void portPartnerMoveBegin(BattleUnit* unit) {
    BattleWork* wp = _battleWorkPointer;
    int i;
    sStoodFor = NULL;
    if (unit == NULL || wp == NULL || !portPartner(unit)) {
        return;
    }
    sStoodFor = unit;
    for (i = 0; i < BATTLE_UNIT_MAX; i++) {
        BattleUnit* u = wp->units[i];
        sStood[i].unit = u != unit ? u : NULL;
        if (sStood[i].unit != NULL) {
            sStood[i].kind = u->currentKind;
            sStood[i].rotation = u->rotation;
            sStood[i].rotationOffset = u->rotationOffset;
            sStood[i].scale = u->scale;
            sStood[i].displayOffset = u->displayOffset;
        }
    }
}

/* Mario let go in the air (Cloud Nine, Turbo Charge): down to his place, standing. LW(10) him */
static EVT_BEGIN(sDownEvt)
    CALL(btlevtcmd_GetHomePos, LW(10), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_SetFallAccel, LW(10), FLOAT(0.3f))
    CALL(btlevtcmd_JumpPosition, LW(10), LW(0), LW(1), LW(2), 20, -1)
    CALL(btlevtcmd_AnimeChangePoseType, LW(10), 1, BTL_POSE_STAY)
    CALL(btlevtcmd_StartWaitEvent, LW(10))
    RETURN
EVT_END()

static void othersBack(const BattleUnit* unit) {
    BattleWork* wp = _battleWorkPointer;
    int i;
    for (i = 0; sStoodFor == unit && i < BATTLE_UNIT_MAX; i++) {
        BattleUnit* u = sStood[i].unit;
        if (u == NULL || wp->units[i] != u || u->currentKind != sStood[i].kind) {
            continue; /* (gone since, or another in its place) */
        }
        u->rotation = sStood[i].rotation;
        u->rotationOffset = sStood[i].rotationOffset;
        u->scale = sStood[i].scale;
        u->displayOffset = sStood[i].displayOffset;
        if (u->currentKind == UNIT_MARIO && u->currentHp > 0 &&
            fabsf(u->position.x - u->homePosition.x) + fabsf(u->position.y - u->homePosition.y) +
                    fabsf(u->position.z - u->homePosition.z) > 1.0f &&
            !(u->damageEventId != 0 && evtCheckID(u->damageEventId))) {
            EventEntry* e = evtEntry(sDownEvt, 10, 0);
            if (e != NULL) {
                e->unitId = u->unitId;
                e->lwData[10] = u->unitId;
            }
        }
    }
    sStoodFor = NULL;
}

void portPartnerMoveCut(BattleUnit* unit) {
    BattleUnitPart* part;
    if (unit == NULL || _battleWorkPointer == NULL || !portPartner(unit)) {
        return;
    }
    tattleCardClose(unit);
    moveEventsEnd(unit);
    othersBack(unit);
    portPm64MoveCut(unit);
    pixlBtlMoveCut(unit);
    BtlUnit_SetDispOffset(unit, 0.0f, 0.0f, 0.0f);
    BtlUnit_SetRotate(unit, 0.0f, 0.0f, 0.0f);
    BtlUnit_SetRotateOffset(unit, 0.0f, 0.0f, 0.0f);
    BtlUnit_SetScale(unit, 1.0f, 1.0f, 1.0f);
    part = BtlUnit_GetPartsPtr(unit, 1);
    if (part != NULL) {
        part->color.a = 255;
    }
}
