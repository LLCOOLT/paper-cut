/* A fighter's status looks on the remake's models, the game's side (port/remake_unit_look.h): what is true of him now,
 * read from the battle each frame and never written back */
#include "port/remake_unit_look.h"
#include "port/remake_unit_look_math.h"
#include "port/remake_3d.h"
#include "port/remake_charmove.h"
#include "port/unit_grey.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "battle/battle.h"
#include "battle/battle_unit.h"
#include "driver/animdrv.h"
#include "manager/evtmgr.h"
#include "mario/mariost.h"
#include "system.h"

/* the GameCube's own times, as frames: how long its hurt script holds a burnt pose (battle_event_subset.c) and how
 * often its Dodgy wobble starts again (battle_disp.c) */
#define BURN_MS 1000
#define DODGY_MS 2200

typedef struct UnitSlot {
    const BattleUnit* unit;
    s32 kind;
    unsigned seen;
    int level, goal, since; /* his brightness, where it goes, frames since that changed */
    unsigned said, told;    /* (the log's) */
} UnitSlot;
typedef struct PartSlot {
    const BattleUnitPart* part;
    unsigned seen;
    int black;
    RulBurn burn;
} PartSlot;

static UnitSlot sUnits[BATTLE_UNIT_MAX];
static PartSlot sBurns[64];
static unsigned sTick;

static struct {
    int on;
    const BattleUnitPart* part;
    unsigned char mixed[4];
    unsigned char plain[4];
    unsigned bits;
    int fighter;
} sNow;

static int lookOn(void) {
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("TTYD_REMAKE_UNITLOOK");
        on = e == NULL || e[0] != '0';
    }
    return on;
}
static int lookLog(void) {
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("TTYD_REMAKE_UNITLOOK_LOG");
        on = e != NULL && e[0] != '\0' && e[0] != '0';
    }
    return on;
}

/* Mario or a partner, whichever side he is on */
static int isFighter(const BattleUnit* unit) {
    return unit->currentKind == UNIT_MARIO || (unit->currentKind >= UNIT_GOOMBELLA && unit->currentKind < UNIT_MAX);
}

static UnitSlot* unitSlot(const BattleUnit* unit) {
    int i;
    for (i = 0; i < BATTLE_UNIT_MAX; i++) {
        if (sUnits[i].unit == unit) {
            return &sUnits[i];
        }
    }
    return NULL;
}
static PartSlot* partSlot(const BattleUnitPart* part) {
    int i;
    for (i = 0; i < 64; i++) {
        if (sBurns[i].part == part) {
            return &sBurns[i];
        }
    }
    return NULL;
}

void portRemakeUnitLookFrame(void) {
    int i;
    for (i = 0; i < BATTLE_UNIT_MAX; i++) {
        if (sUnits[i].unit != NULL && sUnits[i].seen != sTick) {
            sUnits[i].unit = NULL; /* (gone since the last frame) */
        }
    }
    for (i = 0; i < 64; i++) {
        if (sBurns[i].part != NULL && sBurns[i].seen != sTick) {
            sBurns[i].part = NULL;
        }
    }
    sTick++;
}

void portRemakeUnitLookUnit(const BattleUnit* unit) {
    UnitSlot* s = unitSlot(unit);
    if (s == NULL || s->kind != unit->currentKind) {
        if (s == NULL && (s = unitSlot(NULL)) == NULL) {
            return;
        }
        /* (new here, a partner changed for another too: where the one before him was going) */
        s->unit = unit;
        s->kind = unit->currentKind;
        s->level = s->goal = unit->moveColorLv;
        s->since = 0;
        s->said = 0;
    }
    s->seen = sTick;
    if (s->goal != unit->moveColorLv) {
        s->goal = unit->moveColorLv;
        s->since = 0;
    }
    if (s->level != s->goal) {
        s->level = rulLevel(s->level, s->goal);
    }
    s->since++;
}

void portRemakeUnitLookPart(const BattleUnitPart* part) {
    const int flag = (part->animFlags & PART_ANIM_BLACKEN) != 0;
    PartSlot* s = partSlot(part);
    if (s == NULL) {
        if (!flag || (s = partSlot(NULL)) == NULL) {
            return;
        }
        memset(s, 0, sizeof(*s));
        s->part = part;
    }
    s->black = rulBurn(&s->burn, flag, sysMsec2Frame(BURN_MS));
    if (!s->black && !flag) {
        s->part = NULL;
        return;
    }
    s->seen = sTick;
}

void portRemakeUnitLookBegin(const BattleUnitPart* part, unsigned char color[4]) {
    BattleUnit* unit = part->owner;
    const UnitSlot* s;
    const PartSlot* b;
    int k, shadow = 0;
    sNow.on = 0;
    if (!lookOn() || !portRemakeModelsOn() || unit == NULL) {
        return;
    }
    s = unitSlot(unit);
    b = partSlot(part);
    sNow.on = 1;
    sNow.part = part;
    sNow.bits = 0;
    sNow.fighter = isFighter(unit);
    sNow.plain[0] = part->dispColor.r;
    sNow.plain[1] = part->dispColor.g;
    sNow.plain[2] = part->dispColor.b;
    sNow.plain[3] = part->dispColor.a;
    if (sNow.plain[0] == 0xFF && sNow.plain[1] == 0xFF && sNow.plain[2] == 0xFF) {
        /* (a part a script coloured keeps that colour alone, as the game's mix leaves it) */
        if (BtlUnit_CheckStatus(unit, STATUS_POISON)) {
            sNow.plain[0] = (unsigned char)(sNow.plain[0] * 160 / 255); /* the game's own green */
            sNow.plain[2] = (unsigned char)(sNow.plain[0] * 160 / 255);
            sNow.bits |= PORT_LOOK_POISON;
        }
    }
    if (BtlUnit_CheckStatus(unit, STATUS_CHARGE)) {
        sNow.bits |= PORT_LOOK_SHINE;
    }
    if (part->poseType == 4 && BtlUnit_CheckStatus(unit, STATUS_DODGY) && !BtlUnit_CheckStatus(unit, STATUS_SLEEP) &&
        !BtlUnit_CheckStatus(unit, STATUS_DIZZY) && !BtlUnit_CheckStatus(unit, STATUS_STOP) &&
        !BtlUnit_CheckStatus(unit, STATUS_FREEZE)) {
        sNow.bits |= PORT_LOOK_DODGY; /* (poseType 4: a pose he took by himself, battle_disp.c) */
    }
    if ((b != NULL && b->black) || (part->animFlags & PART_ANIM_BLACKEN_EVT)) {
        sNow.bits |= PORT_LOOK_BLACK;
    }
    if (sNow.fighter && portRemakePoseInShadow(part->poseId)) {
        /* (the Shadow look is one flat colour, nothing left of it in grey: the GameCube's darkening, as drawn without
           the remake) */
        shadow = 1;
        for (k = 0; k < 3; k++) {
            if (sNow.bits & PORT_LOOK_BLACK) {
                color[k] = 0;
            }
            sNow.plain[k] = color[k];
        }
    } else if (sNow.fighter) {
        sNow.bits |= PORT_LOOK_SOON;
        if (s != NULL && s->level <= RUL_DONE && !(sNow.bits & PORT_LOOK_BLACK) &&
            !(unit->actEndEventId != 0 && evtCheckID(unit->actEndEventId))) {
            sNow.bits |= PORT_LOOK_GREY;
        }
        /* (his pose's too, whoever's model he is drawn with: without the GameCube's darkening) */
        for (k = 0; k < 3; k++) {
            color[k] = (sNow.bits & PORT_LOOK_BLACK) ? 0 : sNow.plain[k];
        }
    }
    memcpy(sNow.mixed, color, 4);
    if (lookLog() && sNow.fighter && s != NULL && (part->attributes & PART_ATTR_MAIN)) {
        /* (whatever model draws him: a linked partner's is no remake model, portRemakeUnitLookOf never sees it) */
        UnitSlot* t = unitSlot(unit);
        const int dark = shadow && unit->moveColorLvDisp <= RUL_DONE;
        const unsigned say = (sNow.bits & (unsigned)PORT_LOOK_GREY) | 0x100 | (dark ? 0x200 : 0);
        if (t->told != say) {
            t->told = say;
            printf("[unitlook] fighter %d kind %d: %s, level %d, goal %d, his own %d, end script %d\n", (int)unit->unitId,
                   (int)unit->currentKind,
                   (sNow.bits & PORT_LOOK_GREY) ? "grey" : dark ? "in shadow, darker" : "in colour", s->level, s->goal,
                   (int)unit->moveColorLv, unit->actEndEventId != 0 && evtCheckID(unit->actEndEventId) ? 1 : 0);
            fflush(stdout);
        }
    }
}

void portRemakeUnitLookEnd(void) { sNow.on = 0; }

unsigned portRemakeUnitLookOf(const AnimationPose* pose, const char* file, const char* anim, unsigned char tint[4]) {
    unsigned bits;
    int k;
    /* (the pose's colour is still the one the battle gave it: a part's own callback, or a stand-in's, may have put
       another there; a solid boss has none of these) */
    if (!sNow.on || !(pose->materialFlag & ANIM_MATERIAL_FLAG_EVT_COLOR) || pose->materialColor.r != sNow.mixed[0] ||
        pose->materialColor.g != sNow.mixed[1] || pose->materialColor.b != sNow.mixed[2] ||
        pose->materialColor.a != sNow.mixed[3] || portRemake3dCharKind(file, anim) != 1) {
        return 0;
    }
    bits = sNow.bits;
    for (k = 0; k < 3; k++) {
        tint[k] = (bits & PORT_LOOK_BLACK) ? 0 : sNow.plain[k];
    }
    if (bits & PORT_LOOK_DODGY) {
        tint[3] = (unsigned char)((float)tint[3] * rulShimmer((double)gp->renderTime * 60.0 / (double)OS_TIMER_CLOCK,
                                                              (double)sysMsec2Frame(DODGY_MS)));
    }
    if (bits & PORT_LOOK_BLACK) {
        bits &= ~(unsigned)PORT_LOOK_SHINE; /* (a flat shape) */
    }
    if (lookLog() && (sNow.part->attributes & PART_ATTR_MAIN)) {
        UnitSlot* s = unitSlot(sNow.part->owner);
        const unsigned say = (bits & ~(unsigned)PORT_LOOK_SOON) | 0x100;
        if (s != NULL && s->said != say) {
            s->said = say;
            printf("[unitlook] unit %d kind %d %s:%s%s%s%s%s%s, level %d, %d frames after it last changed\n",
                   (int)s->unit->unitId, (int)s->kind, file, (bits & PORT_LOOK_POISON) ? " poison" : "",
                   (bits & PORT_LOOK_SHINE) ? " shine" : "", (bits & PORT_LOOK_DODGY) ? " dodgy" : "",
                   (bits & PORT_LOOK_GREY) ? " grey" : "", (bits & PORT_LOOK_BLACK) ? " black" : "",
                   say == 0x100 ? " plain" : "", s->level, s->since);
            fflush(stdout);
        }
    }
    return bits;
}

int portRemakeUnitLookGrey(void) { return sNow.on && (sNow.bits & PORT_LOOK_GREY) != 0; }

void portRemakeUnitLookField(void) {
    if (sTick != 0) { /* (a fight has been) */
        memset(sUnits, 0, sizeof(sUnits));
        memset(sBurns, 0, sizeof(sBurns));
        sTick = 0;
        portUnitGreyForget();
    }
}
