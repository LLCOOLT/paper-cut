/* Lakilester's battle moves (pm64_partner_pc.c includes this): his spinies, weapons and commands; what he does is in the
 * two files below. */

/* the TTYD moves whose action-command help fits (Flurrie's Body Slam: line the sight up; Dodgy Fog: press A on
 * each signal) */
extern BattleWeapon partyWeapon_ClaudaNormalAttack, partyWeapon_ClaudaKumogakureAttack;

/* --- the spiny beside him: placed, or in flight. A new place or flight bumps sLakiGen; an older flight sees
 * that and stops. */
static struct {
    float sx, sy, sz, tx, ty, tz, height;
    int frame, frames, hide;
} sLakiFly PORT_STATE_DATA;
static int  sLakiGen PORT_STATE_DATA;

/* his port-script slot, -1 if none is on */
static int lakiSlot(const BattleUnit* unit) {
    const int i = forcedSlot(unit, 0);
    return i >= 0 && sForced[i].anim >= 0 ? i : -1;
}

/* lakilesterAnim(unit, row): he plays row; the spiny beside him stays as it is (pm64SetAnim would clear it) */
static USER_FUNC(lakilesterAnim) {
    const BattleUnit* unit = evtUnit(event, event->args[0]);
    int i;
    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    i = lakiSlot(unit);
    if (i < 0) {
        i = forcedSlot(unit, 1);
        if (i < 0) {
            return EVT_RETURN_DONE;
        }
        sForced[i].overlay = -1;
    }
    sForced[i].anim = (signed char)evtGetValue(event, event->args[1]);
    sForced[i].owner = pm64Owner(event, unit);
    return EVT_RETURN_DONE;
}

/* lakilesterSpinyAt(unit, row, x, y, z): the spiny (row; -1 gone) at the stage place (x, y, z) */
static USER_FUNC(lakilesterSpinyAt) {
    const BattleUnit* unit = evtUnit(event, event->args[0]);
    int i;
    if (unit == NULL || (i = lakiSlot(unit)) < 0) {
        return EVT_RETURN_DONE;
    }
    sLakiGen++;
    sForced[i].overlay = (signed char)evtGetValue(event, event->args[1]);
    sForced[i].ox = (float)evtGetValue(event, event->args[2]) - unit->position.x;
    sForced[i].oy = (float)evtGetValue(event, event->args[3]) - unit->position.y;
    sForced[i].oz = (float)evtGetValue(event, event->args[4]) - unit->position.z;
    return EVT_RETURN_DONE;
}

static void lakiFlyStart(EventEntry* event, const BattleUnit* unit, int i, int row, float x, float y, float z,
                         int frames, float height, int hide) {
    sLakiGen++;
    event->userdata[0] = (EvtWord)sLakiGen;
    if (row >= 0) {
        sForced[i].overlay = (signed char)row;
    }
    sLakiFly.sx = sForced[i].ox;
    sLakiFly.sy = sForced[i].oy;
    sLakiFly.sz = sForced[i].oz;
    sLakiFly.tx = x - unit->position.x;
    sLakiFly.ty = y - unit->position.y;
    sLakiFly.tz = z - unit->position.z;
    sLakiFly.height = height;
    sLakiFly.frame = 0;
    sLakiFly.frames = frames > 0 ? PM64_FRAMES(frames) : 1;
    sLakiFly.hide = hide;
}

static int lakiFlyStep(EventEntry* event, const BattleUnit* unit) {
    const int i = lakiSlot(unit);
    float t;
    if (i < 0 || event->userdata[0] != (EvtWord)sLakiGen) {
        return EVT_RETURN_DONE;
    }
    sLakiFly.frame++;
    t = (float)sLakiFly.frame / (float)sLakiFly.frames;
    sForced[i].ox = sLakiFly.sx + (sLakiFly.tx - sLakiFly.sx) * t;
    sForced[i].oy = sLakiFly.sy + (sLakiFly.ty - sLakiFly.sy) * t + 4.0f * sLakiFly.height * t * (1.0f - t);
    sForced[i].oz = sLakiFly.sz + (sLakiFly.tz - sLakiFly.sz) * t;
    if (sLakiFly.frame >= sLakiFly.frames) {
        if (sLakiFly.hide) {
            sForced[i].overlay = -1;
        }
        return EVT_RETURN_DONE;
    }
    return EVT_RETURN_BLOCK;
}

/* lakilesterSpinyFly(unit, row, x, y, z, frames, height, hide): the spiny (now row; -1 keeps its row) flies from
 * where it is to the stage place (x, y, z) along an arc height high, in PM64 frames (a pull of g a frame
 * over n frames is an arc g*n*n/8 high); hide: gone when it gets there. Blocks. */
static USER_FUNC(lakilesterSpinyFly) {
    const BattleUnit* unit = evtUnit(event, event->args[0]);
    int i;
    if (unit == NULL || (i = lakiSlot(unit)) < 0) {
        return EVT_RETURN_DONE;
    }
    if (isFirstCall) {
        lakiFlyStart(event, unit, i, evtGetValue(event, event->args[1]), (float)evtGetValue(event, event->args[2]),
                     (float)evtGetValue(event, event->args[3]), (float)evtGetValue(event, event->args[4]),
                     evtGetValue(event, event->args[5]), (float)evtGetValue(event, event->args[6]),
                     evtGetValue(event, event->args[7]));
    }
    return lakiFlyStep(event, unit);
}

/* lakilesterSpinyToss(unit): Spiny Surge's throw (looks only). In Paper Mario it starts over him, goes 10-149 and
 * 10-89 at random, and takes 20 frames; here the spiny flies from his hands 1.5 times the first number ahead,
 * down to the floor, along an arc the second number high, in 20 frames, and is gone. Each one flies on its own
 * (lakiSpinyLaunch, pm64_partner_pc.c): the ones thrown before fly on, so quick throws are a stream, as PM64's
 * effect is. The spiny in his hands goes. Doesn't wait. */
static USER_FUNC(lakilesterSpinyToss) {
    const BattleUnit* unit = evtUnit(event, event->args[0]);
    const float face = unit != NULL && unit->faceDirection < 0 ? -1.0f : 1.0f;
    const float ahead = (float)(10 + irand(140)) * 1.5f;
    const float high = (float)(10 + irand(80));
    int i;
    (void)isFirstCall;
    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    if ((i = lakiSlot(unit)) >= 0) {
        sLakiGen++; /* (a flight of the held one stops) */
        sForced[i].overlay = -1;
    }
    /* (from his hands: 3 ahead, 34 up, 5 in front) */
    lakiSpinyLaunch(unit->position.x + face * 3.0f, unit->position.y + 34.0f, unit->position.z + 5.0f,
                    unit->position.x + face * ahead, 0.0f, unit->position.z + 5.0f, PM64_FRAMES(20), high);
    return EVT_RETURN_DONE;
}

/* lakilesterStickLeft(out): out := 1 while the stick is pushed left (Spiny Surge's lift:
 * a spiny in his hands as the stick goes over, thrown as it comes back), or the command is done for the player */
static USER_FUNC(lakilesterStickLeft) {
    BattleWork* wp = _battleWorkPointer;
    (void)isFirstCall;
    evtSetValue(event, event->args[0],
                BattlePadCheckNow(0x40000) || (wp != NULL && wp->actionCommands.acUnit != NULL &&
                                               portAcAttackAuto(wp->actionCommands.acUnit)));
    return EVT_RETURN_DONE;
}

/* lakilesterMissPos(x, y): a missed throw's place, about the aim point (x 20 either way, y 10) */
static USER_FUNC(lakilesterMissPos) {
    evtSetValue(event, event->args[0], evtGetValue(event, event->args[0]) + irand(41) - 20);
    evtSetValue(event, event->args[1], evtGetValue(event, event->args[1]) + irand(21) - 10);
    return EVT_RETURN_DONE;
}

/* lakilesterPlain(weapon, keepGale): weapon := a copy with only PM64's effects: no counter touches it (PM64: his
 * spinies are thrown, never touching; Spiny Flip's slot weapon is Ground Pound, a stomp) and none of the slot
 * weapon's statuses (Mini-Egg's shrink, Ground Pound's, Gale Force's): PM64's Spiny Flip and Spiny Surge give
 * none; keepGale: Hurricane keeps its blow-away chance, nothing else. Take the copy after the damage is set
 * (lakilesterSurgeDamage) and after pm64StatusWeapon. */
static USER_FUNC(lakilesterPlain) {
    static BattleWeapon sCopy;
    const BattleWeapon* src = (const BattleWeapon*)evtGetValue(event, event->args[0]);
    const int keepGale = evtGetValue(event, event->args[1]);
    u8 gale;
    if (src == NULL) {
        return EVT_RETURN_DONE;
    }
    if (src != &sCopy) {
        memcpy(&sCopy, src, sizeof(sCopy));
    }
    gale = sCopy.galeForceChance;
    memset(&sCopy.sleepChance, 0, (size_t)((char*)sCopy.pad_AE - (char*)&sCopy.sleepChance));
    if (keepGale) {
        sCopy.galeForceChance = gale;
    }
    sCopy.counterResistFlags = COUNTER_RESIST_ALL;
    evtSetValue(event, event->args[0], (EvtWord)&sCopy);
    return EVT_RETURN_DONE;
}

/* lakilesterSurgeDamage(weapon, fill 0-100): Spiny Surge's damage. PM64: by the meter, by his rank: Normal 1 (2
 * full), Super 1 to 70, 2 to 99, 3 full; Ultra 1 to 40, 2 to 70, 3 to 99, 4 full. */
static USER_FUNC(lakilesterSurgeDamage) {
    BattleWeapon* w = (BattleWeapon*)evtGetValue(event, event->args[0]);
    const int fill = evtGetValue(event, event->args[1]);
    int rank, dmg, i;
    if (w == NULL || w->hpDamageFn != weaponGetPowerFromPartyAttackLv) {
        return EVT_RETURN_DONE;
    }
    rank = weaponRank(w);
    if (rank <= 0) {
        dmg = fill <= 99 ? 1 : 2;
    } else if (rank == 1) {
        dmg = fill <= 70 ? 1 : fill <= 99 ? 2 : 3;
    } else {
        dmg = fill <= 40 ? 1 : fill <= 70 ? 2 : fill <= 99 ? 3 : 4;
    }
    for (i = 0; i < 6; i++) {
        w->hpDamageWork[i] = (u32)dmg;
    }
    pm64HoldDamage(event, w); /* (kept over the per-frame re-wear until PM64_END) */
    return EVT_RETURN_DONE;
}

/* lakilesterCloudNine(weapon, turns): weapon := a copy whose Dodgy lasts turns (PM64: as many turns as the
 * command's result, a 50% dodge: TTYD's Dodgy) */
static USER_FUNC(lakilesterCloudNine) {
    static BattleWeapon sCopy;
    const BattleWeapon* src = (const BattleWeapon*)evtGetValue(event, event->args[0]);
    const int turns = evtGetValue(event, event->args[1]);
    if (src == NULL) {
        return EVT_RETURN_DONE;
    }
    if (src != &sCopy) {
        memcpy(&sCopy, src, sizeof(sCopy));
    }
    sCopy.dodgyChance = 100;
    sCopy.dodgyTime = (s8)(turns < 1 ? 1 : turns > 9 ? 9 : turns);
    if (pm64Log()) {
        printf("[pm64] Cloud Nine: %d turns\n", (int)sCopy.dodgyTime);
        fflush(stdout);
    }
    evtSetValue(event, event->args[0], (EvtWord)&sCopy);
    return EVT_RETURN_DONE;
}

/* lakilesterPuff(unit, up): a cloud puff about the unit, up units up (20 either way across, 15 up and down) */
static USER_FUNC(lakilesterPuff) {
    const BattleUnit* unit = evtUnit(event, event->args[0]);
    const float up = (float)evtGetValue(event, event->args[1]);
    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    effKemuTestEntry(5, unit->position.x + (float)(irand(41) - 20), unit->position.y + up + (float)(irand(31) - 15),
                     unit->position.z + 5.0f, 1.0f);
    return EVT_RETURN_DONE;
}

#include "lakilester_hurricane.inc" /* the show of his hurricane */

/* PM64's mash meters on TTYD's gauge (Bob-ombast's kind 6) with the input and time PM64's command has (frames:
 * TTYD's, PM64_FRAMES of PM64's): input 7 (let go of the stick held left, Shell Slam's), 11 (A and B by turns,
 * Smooch's); gain/drain by difficulty (LW(1)/LW(2): gains for TTYD's press rate over that span), the success mark
 * at full (PM64's "nice" is the full meter) */
#define LAKI_AC_MASH(input, frames, g0, g1, g2, g3, g4, g5, g6)                                              \
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))                                                           \
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))                                                     \
    CALL(btlevtcmd_AcGetDifficulty, LW(0))                                                                    \
    SUBTRACT(LW(0), 3)                                                                                        \
    SWITCH(LW(0))                                                                                             \
        CASE_LESS_OR_EQUAL(-3)                                                                                \
        SET_VALUE(LW(1), g0)                                                                                  \
        SET_VALUE(LW(2), 15)                                                                                  \
        CASE_EQUAL(-2)                                                                                        \
        SET_VALUE(LW(1), g1)                                                                                  \
        SET_VALUE(LW(2), 20)                                                                                  \
        CASE_EQUAL(-1)                                                                                        \
        SET_VALUE(LW(1), g2)                                                                                  \
        SET_VALUE(LW(2), 23)                                                                                  \
        CASE_EQUAL(0)                                                                                         \
        SET_VALUE(LW(1), g3)                                                                                  \
        SET_VALUE(LW(2), 25)                                                                                  \
        CASE_EQUAL(1)                                                                                         \
        SET_VALUE(LW(1), g4)                                                                                  \
        SET_VALUE(LW(2), 26)                                                                                  \
        CASE_EQUAL(2)                                                                                         \
        SET_VALUE(LW(1), g5)                                                                                  \
        SET_VALUE(LW(2), 28)                                                                                  \
        CASE_DEFAULT                                                                                          \
        SET_VALUE(LW(1), g6)                                                                                  \
        SET_VALUE(LW(2), 30)                                                                                  \
    END_SWITCH                                                                                                \
    CALL(btlevtcmd_AcSetParamAll, input, frames, 178, LW(1), LW(2), 20, 100, EVT_NULLPTR)                     \
    CALL(btlevtcmd_AcSetFlag, 64)

#include "lakilester_moves.inc" /* his four scripts */
