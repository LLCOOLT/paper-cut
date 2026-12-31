/* Watt's battle moves (pm64_partner_pc.c includes this): her commands and Turbo Charge's weapon; what she does is in the two files below. */

/* the action-command help texts of the TTYD commands the scripts set up (TTYD's own message tags, so another
 * partner's row changing a host weapon's text never changes Watt's) */
static BattleWeapon sWattHelpHoldA = {.acHelpMsg = "msg_ac_bakuhatsu"};        /* Bobbery's Bomb: hold A, let go */
static BattleWeapon sWattHelpMash = {.acHelpMsg = "msg_ac_super_bakuhatsu"};   /* Bob-ombast: mash A */

/* hold A, let go when the gauge is full (Bobbery's Bomb's command) in PM64's timing (as PM64_AC_HOLD_A:
 * it fills in 65 PM64 frames, then the light for the table's frames + 2; Electro Dash's 102 is only the time the
 * command waits) */
#define WATT_AC_HOLD_A                                                                                        \
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))                                                           \
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))                                                     \
    CALL(btlevtcmd_AcGetDifficulty, LW(0))                                                                    \
    SUBTRACT(LW(0), 3)                                                                                        \
    SWITCH(LW(0))                                                                                             \
        CASE_LESS_OR_EQUAL(-3)                                                                                \
        SET_VALUE(LW(1), 22)                                                                                  \
        CASE_EQUAL(-2)                                                                                        \
        SET_VALUE(LW(1), 20)                                                                                  \
        CASE_EQUAL(-1)                                                                                        \
        SET_VALUE(LW(1), 18)                                                                                  \
        CASE_EQUAL(0)                                                                                         \
        SET_VALUE(LW(1), 16)                                                                                  \
        CASE_EQUAL(1)                                                                                         \
        SET_VALUE(LW(1), 14)                                                                                  \
        CASE_EQUAL(2)                                                                                         \
        SET_VALUE(LW(1), 12)                                                                                  \
        CASE_DEFAULT                                                                                          \
        SET_VALUE(LW(1), 10)                                                                                  \
    END_SWITCH                                                                                                \
    CALL(btlevtcmd_AcSetParamAll, 2, PM64_FRAMES(65), LW(1), 0, 100, EVT_NULLPTR, EVT_NULLPTR, EVT_NULLPTR)   \
    CALL(btlevtcmd_AcSetFlag, 15)                                                                             \
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 15, 1, 0)                                                          \
    CALL(pm64AcTime, 1)

/* mash to fill the gauge in frames (TTYD frames: give it PM64_FRAMES(PM64's length)); TTYD's mash gauge,
 * Bob-ombast's presses and drain by difficulty; a full gauge stays full and is the Nice: PM64's Power Shock and
 * Mega Shock mash meters. input: 1 A (Power Shock: A is mashed), 11 A and B by turns (Mega Shock: Paper Mario
 * wants A and B pressed together again and again, which TTYD's gauge can't ask; Smooch's A-and-B is the nearest,
 * and its help text says so). AcGetOutputParam 1 (after ResultAC): the fill */
#define WATT_AC_MASH(input, frames)                                                                           \
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))                                                           \
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))                                                     \
    CALL(btlevtcmd_AcGetDifficulty, LW(0))                                                                    \
    SUBTRACT(LW(0), 3)                                                                                        \
    SWITCH(LW(0))                                                                                             \
        CASE_LESS_OR_EQUAL(-3)                                                                                \
        SET_VALUE(LW(1), 20)                                                                                  \
        SET_VALUE(LW(2), 20)                                                                                  \
        CASE_EQUAL(-2)                                                                                        \
        SET_VALUE(LW(1), 18)                                                                                  \
        SET_VALUE(LW(2), 22)                                                                                  \
        CASE_EQUAL(-1)                                                                                        \
        SET_VALUE(LW(1), 17)                                                                                  \
        SET_VALUE(LW(2), 23)                                                                                  \
        CASE_EQUAL(0)                                                                                         \
        SET_VALUE(LW(1), 16)                                                                                  \
        SET_VALUE(LW(2), 24)                                                                                  \
        CASE_EQUAL(1)                                                                                         \
        SET_VALUE(LW(1), 15)                                                                                  \
        SET_VALUE(LW(2), 26)                                                                                  \
        CASE_EQUAL(2)                                                                                         \
        SET_VALUE(LW(1), 14)                                                                                  \
        SET_VALUE(LW(2), 28)                                                                                  \
        CASE_DEFAULT                                                                                          \
        SET_VALUE(LW(1), 13)                                                                                  \
        SET_VALUE(LW(2), 28)                                                                                  \
    END_SWITCH                                                                                                \
    CALL(btlevtcmd_AcSetParamAll, input, frames, 178, LW(1), LW(2), 100, 100, EVT_NULLPTR)                    \
    CALL(btlevtcmd_AcSetGaugeParam, 45, 75, 100, 100)                                                         \
    CALL(btlevtcmd_AcSetFlag, 8)                                                                              \
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 6, 1, 0)

/* wattMarioFree(out): out := 1 when Mario can move (not asleep, stopped or frozen: PM64's immobilized test that
 * picks Turbo Charge's healthy or immobile version) */
static USER_FUNC(wattMarioFree) {
    const BattleUnit* mario = evtUnit(event, (EvtWord)BTL_UNIT_MARIO);
    const int canMove = mario != NULL && mario->sleepTurns <= 0 && mario->stopTurns <= 0 && mario->freezeTurns <= 0;
    evtSetValue(event, event->args[0], canMove);
    return EVT_RETURN_DONE;
}

#include "watt_whirl.inc" /* wattOrbit: her circle round Mario */

/* wattTurboWeapon(weapon, turns): weapon := a copy of it giving Mario attack +1 for turns (1-4) turns (the turns
 * are the command's result, the lights caught plus one) */
static USER_FUNC(wattTurboWeapon) {
    static BattleWeapon sCopy;
    const BattleWeapon* src = (const BattleWeapon*)evtGetValue(event, event->args[0]);
    int turns = evtGetValue(event, event->args[1]);
    if (src == NULL) {
        return EVT_RETURN_DONE;
    }
    if (src != &sCopy) {
        memcpy(&sCopy, src, sizeof(sCopy));
    }
    turns = turns < 1 ? 1 : turns > 4 ? 4 : turns;
    sCopy.atkChangeChance = 100;
    sCopy.atkChangeTime = (s8)turns;
    sCopy.atkChangeStrength = 1;
    if (pm64Log()) {
        printf("[pm64] Turbo Charge: %d turns\n", turns);
        fflush(stdout);
    }
    evtSetValue(event, event->args[0], (EvtWord)&sCopy);
    return EVT_RETURN_DONE;
}

#include "watt_moves.inc" /* her four scripts */
