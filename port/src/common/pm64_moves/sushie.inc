/* Sushie's battle moves (pm64_partner_pc.c includes this): her commands and weapons; what she does is in the two files below. */
#include "eff/n64/eff_opuku_jetw_n64.h"
#include "eff/n64/eff_opuku_jetwrain_n64.h"

/* PM64's Squirt command (87 frames): A held fills the meter, let go it drains, and full it runs dry by itself, so
 * A is held and tapped to keep it high without reaching the end; its tip "Hold then tap A to power up, but don't
 * let it reach the edge." TTYD's: Tease's gauge (Ms. Mowz: kind 6 held, a full gauge drains again; its help "Hold
 * and release A to fill the gauge. Don't let it overflow!"), in PM64's 87 frames, its gain and drain by
 * difficulty as Tease's, the mark at the top band (SUSHIE_SQUIRT_TOP, by rank): at the end, at or over it is the
 * success, PM64's best damage. AcGetOutputParam 1 (after ResultAC): the fill (0-100) */
#define SUSHIE_AC_FILL                                                                                        \
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))                                                           \
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))                                                     \
    CALL(btlevtcmd_AcSetFlag, 43)                                                                             \
    CALL(btlevtcmd_AcGetDifficulty, LW(0))                                                                    \
    SUBTRACT(LW(0), 3)                                                                                        \
    SWITCH(LW(0))                                                                                             \
        CASE_LESS_OR_EQUAL(-3)                                                                                \
        SET_VALUE(LW(0), 3)                                                                                   \
        SET_VALUE(LW(1), 50)                                                                                  \
        CASE_EQUAL(-2)                                                                                        \
        SET_VALUE(LW(0), 4)                                                                                   \
        SET_VALUE(LW(1), 80)                                                                                  \
        CASE_EQUAL(-1)                                                                                        \
        SET_VALUE(LW(0), 5)                                                                                   \
        SET_VALUE(LW(1), 100)                                                                                 \
        CASE_EQUAL(0)                                                                                         \
        SET_VALUE(LW(0), 7)                                                                                   \
        SET_VALUE(LW(1), 100)                                                                                 \
        CASE_EQUAL(1)                                                                                         \
        SET_VALUE(LW(0), 8)                                                                                   \
        SET_VALUE(LW(1), 110)                                                                                 \
        CASE_EQUAL(2)                                                                                         \
        SET_VALUE(LW(0), 10)                                                                                  \
        SET_VALUE(LW(1), 120)                                                                                 \
        CASE_DEFAULT                                                                                          \
        SET_VALUE(LW(0), 12)                                                                                  \
        SET_VALUE(LW(1), 130)                                                                                 \
    END_SWITCH                                                                                                \
    CALL(sushieSquirtTop, LW(12), LW(2))                                                                      \
    CALL(btlevtcmd_AcSetParamAll, 1, PM64_FRAMES(87), 178, LW(0), LW(1), 100, LW(2), EVT_NULLPTR)             \
    CALL(btlevtcmd_AcSetGaugeParam, LW(2), 100, 100, 100)                                                     \
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 6, 1, 0)

/* PM64's Squirt damage by the meter at the end and Sushie's rank: the band tops (the fill at or under each) and
 * the damage in each band, the last band the success */
static const signed char kSquirtTop[3][5] = {{40, 75, 100, 100, 100}, {35, 60, 80, 100, 100}, {20, 30, 60, 80, 100}};
static const signed char kSquirtDamage[3][5] = {{3, 4, 5, 5, 5}, {3, 4, 5, 6, 6}, {3, 4, 5, 6, 7}};
static const signed char kSquirtBands[3] = {3, 4, 5};

/* sushieSquirtTop(weapon, out): out := where PM64's top band (its best damage, "Nice") starts at the weapon's rank */
static USER_FUNC(sushieSquirtTop) {
    int rank = weaponRank((const BattleWeapon*)evtGetValue(event, event->args[0]));
    rank = rank < 0 ? 0 : rank > 2 ? 2 : rank;
    evtSetValue(event, event->args[1], kSquirtTop[rank][kSquirtBands[rank] - 2] + 1);
    return EVT_RETURN_DONE;
}

/* sushieSquirtDamage(weapon, fill): weapon := a copy dealing PM64's damage for the meter's fill at the weapon's
 * rank (3 up to 5 / 6 / 7). (A copy: the worn weapon is made again every frame.) */
static USER_FUNC(sushieSquirtDamage) {
    static BattleWeapon sCopy;
    const BattleWeapon* src = (const BattleWeapon*)evtGetValue(event, event->args[0]);
    const int fill = evtGetValue(event, event->args[1]);
    int rank, band, i;
    if (src == NULL) {
        return EVT_RETURN_DONE;
    }
    rank = weaponRank(src);
    rank = rank < 0 ? 0 : rank > 2 ? 2 : rank;
    for (band = 0; band < kSquirtBands[rank] - 1 && fill > kSquirtTop[rank][band]; band++) {
    }
    if (src != &sCopy) {
        memcpy(&sCopy, src, sizeof(sCopy));
    }
    sCopy.hpDamageFn = weaponGetPowerFromPartyAttackLv;
    for (i = 0; i < 6; i++) {
        sCopy.hpDamageWork[i] = (u32)kSquirtDamage[rank][band];
    }
    if (pm64Log()) {
        printf("[pm64] Squirt: meter %d, damage %d\n", fill, kSquirtDamage[rank][band]);
        fflush(stdout);
    }
    evtSetValue(event, event->args[0], (EvtWord)&sCopy);
    return EVT_RETURN_DONE;
}

/* sushieWaterBlockWeapon(weapon, turns): weapon := a copy with Mario's defense up for that many turns (the
 * command's result) */
static USER_FUNC(sushieWaterBlockWeapon) {
    static BattleWeapon sCopy;
    const BattleWeapon* src = (const BattleWeapon*)evtGetValue(event, event->args[0]);
    const int turns = evtGetValue(event, event->args[1]);
    if (src == NULL) {
        return EVT_RETURN_DONE;
    }
    if (src != &sCopy) {
        memcpy(&sCopy, src, sizeof(sCopy));
    }
    sCopy.defChangeChance = 100;
    sCopy.defChangeStrength = 1;
    sCopy.defChangeTime = (s8)(turns < 1 ? 1 : turns);
    if (pm64Log()) {
        printf("[pm64] Water Block: %d turns\n", turns);
        fflush(stdout);
    }
    evtSetValue(event, event->args[0], (EvtWord)&sCopy);
    return EVT_RETURN_DONE;
}

#include "sushie_wave.inc" /* sushieTidalWave: she is the wave */
#include "sushie_moves.inc" /* her four scripts */
