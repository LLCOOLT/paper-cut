/* Native test: the Iron Clefts' scene at the first hurt of theirs (unit_iron_sinemon.c's own events, played by the
 * game's event manager). An added partner's move with several last hits starts the hurt over with each, and the scene
 * waits for its end: both lines once. In the game's own attack it starts at the hit, as in the game. */
#define evt_msg_print sceneSays
#define evt_btl_camera_set_moveto noScene
#define evt_btl_camera_set_prilimit noScene
#define btlevtcmd_StatusWindowOnOff noScene
#include "../../rels/tou2/src/unit/unit_iron_sinemon.c"
#undef evt_msg_print

#include "battle/battle_unit_event.h"
#include "mario/mariost.h"
#include "port/bros_attacks.h"
#include <stdio.h>
#include <string.h>

static BattleWork sWork;
static FieldBattleInfo sInfo;
static BattleUnit sUnits[4];
static BattleUnitPart sParts[4];
static int sMember, sFrame, sSaid[2], sSaidAt, sSeen, sUp, sBad;

BOOL swGet(s32 no) { return no == GSWF_TOU_IRON_CLEFTS_WEAKNESS_SEEN ? sSeen : 1; }
void swSet(s32 no) { sSeen |= no == GSWF_TOU_IRON_CLEFTS_WEAKNESS_SEEN; }
int portMemberOfUnit(int host, const void* kind) { return (void)host, (void)kind, sMember; }
int portBrosAttacksActive(void) { return 0; }

int portOpenDropKept(int gswf) { return (void)gswf, 0; }
USER_FUNC(noScene) { return (void)event, (void)isFirstCall, EVT_RETURN_DONE; }
/* (a line stays up for 60 frames) */
USER_FUNC(sceneSays) {
    if (isFirstCall) {
        const char* tag = (const char*)evtGetValue(event, event->args[1]);
        sSaid[strcmp(tag, "stg3_tou_273") == 0]++;
        sSaidAt = sSaidAt == 0 ? sFrame : sSaidAt;
        sUp = 60;
    }
    return sUp-- > 0 ? EVT_RETURN_BLOCK : EVT_RETURN_DONE;
}
USER_FUNC(hit) {
    (void)event, (void)isFirstCall;
    sUnits[1].totalHpDamageTaken += 2, sUnits[1].currentHp -= 2;
    BattleRunHitEvent(&sUnits[1], DAMAGE_FLAG_LAST_HIT | DAMAGE_HIT_NORMAL);
    return EVT_RETURN_DONE;
}
static EVT_BEGIN(twoLastHits)
    WAIT_FRAMES(10)
    CALL(hit)
    WAIT_FRAMES(110)
    CALL(hit)
    WAIT_FRAMES(50)
    RETURN
EVT_END()
static EVT_BEGIN(oneHit)
    WAIT_FRAMES(10)
    CALL(hit)
    WAIT_FRAMES(120)
    RETURN
EVT_END()

static BattleUnit* put(int slot, int alliance, float x) {
    BattleUnit* u = &sUnits[slot];
    BattleUnitPart* p = &sParts[slot];
    memset(u, 0, sizeof(*u)), memset(p, 0, sizeof(*p));
    u->unitId = slot, u->alliance = (s8)alliance, u->faceDirection = alliance ? -1 : 1;
    u->position.x = u->homePosition.x = x;
    u->sizeMultiplier = 1.0f, u->maxHp = u->currentHp = 6;
    u->parts = p, p->owner = u, p->poseId = -1;
    sWork.units[slot] = u;
    return u;
}

/* the first Iron Cleft hurt by member's attack: when its first line came, and how often each */
static void scene(const char* what, int member, void* attack, int from, int to) {
    EventEntry* e;
    evtmgrReInit();
    memset(&sWork, 0, sizeof(sWork));
    sWork.fbatInfo = &sInfo, sWork.stage.stageSizeX = 200.0f;
    put(0, 0, -80.0f)->currentKind = UNIT_YOSHI;
    put(1, 1, 60.0f)->dataTable = data_table, sUnits[1].damageEventCode = damage_event;
    put(2, 1, 100.0f), sUnits[1].work[1] = 2;
    sMember = member, sFrame = sSaid[0] = sSaid[1] = sSaidAt = sSeen = 0;
    e = evtEntry(attack, 10, 0);
    e->unitId = 0, sUnits[0].attackEventId = e->eventId;
    for (sFrame = 1; sFrame < 900; sFrame++) {
        gp->renderTime += OSMillisecondsToTicks(17);
        evtmgrMain();
    }
    {
        const int ok = sSaid[0] == 1 && sSaid[1] == 1 && sSeen && sSaidAt >= from && sSaidAt <= to;
        printf("  %s: its line %d times, the other's %d, from frame %d on%s\n", what, sSaid[0], sSaid[1], sSaidAt,
               ok ? "" : ": FAIL");
        fflush(stdout);
        sBad |= !ok;
    }
}

int main(void) {
    gp->inBattle = 1, gp->framerate = 60;
    evtmgrInit();
    _battleWorkPointer = &sWork;
    scene("the game's own attack", PARTNER_YOSHI, oneHit, 30, 130);
    scene("an added partner's, two last hits", PORT_MEMBER_PM64_FIRST, twoLastHits, 171, 400);
    printf("clefts_scene_test: %s\n", sBad ? "FAIL" : "ok");
    return sBad;
}
