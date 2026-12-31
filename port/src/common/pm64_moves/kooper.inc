/* Kooper's battle moves (pm64_partner_pc.c includes this): the weapons of Dizzy Shell and Fire Shell; what he does is in
 * the file below. */


/* kooperDizzyWeapon(weapon, fill 0-100): weapon := a copy of it with Dizzy Shell's chance in it. PM64: dizzy 3
 * turns at the meter's chance, certain (resistance ignored: TTYD's status-vulnerability flag; an immune enemy
 * stays immune) when the meter is full */
static USER_FUNC(kooperDizzyWeapon) {
    static BattleWeapon sCopy;
    const BattleWeapon* src = (const BattleWeapon*)evtGetValue(event, event->args[0]);
    const int fill = evtGetValue(event, event->args[1]);
    const int v = fill < 0 ? 0 : fill > 100 ? 100 : fill;
    if (src == NULL) {
        return EVT_RETURN_DONE;
    }
    if (src != &sCopy) {
        memcpy(&sCopy, src, sizeof(sCopy));
    }
    sCopy.dizzyChance = (u8)v;
    sCopy.dizzyTime = 3;
    if (v >= 100) {
        sCopy.special |= SPECIAL_IGNORE_STATUS_VULNERABILITY;
    } else {
        sCopy.special &= ~SPECIAL_IGNORE_STATUS_VULNERABILITY;
    }
    if (pm64Log()) {
        printf("[pm64] Dizzy Shell: chance %d, 3 turns\n", v);
        fflush(stdout);
    }
    evtSetValue(event, event->args[0], (EvtWord)&sCopy);
    return EVT_RETURN_DONE;
}

/* kooperFireDamage(weapon, fill 0-100, speed out): weapon := a copy of it with Fire Shell's damage by the meter's
 * band in it (to 35, 60, 80, 99, full: 1, 3, 4, 5, 6, every rank; not through defense, as PM64's, where Shell
 * Slam's goes through) and the shell's speed (10, 16 when full). (A copy: the worn weapon itself is made again
 * every frame, portPm64BattleCosts, and the hits come later.) */
static USER_FUNC(kooperFireDamage) {
    static const signed char kBands[5] = {1, 3, 4, 5, 6};
    static BattleWeapon sCopy;
    const BattleWeapon* src = (const BattleWeapon*)evtGetValue(event, event->args[0]);
    const int fill = evtGetValue(event, event->args[1]);
    const int band = fill <= 35 ? 0 : fill <= 60 ? 1 : fill <= 80 ? 2 : fill < 100 ? 3 : 4;
    int i;
    evtSetValue(event, event->args[2], band == 4 ? 8 : 5); /* (PM64's 16 and 10 a frame, as TTYD's a frame) */
    if (src == NULL) {
        return EVT_RETURN_DONE;
    }
    if (src != &sCopy) {
        memcpy(&sCopy, src, sizeof(sCopy));
    }
    sCopy.hpDamageFn = weaponGetPowerFromPartyAttackLv;
    for (i = 0; i < 6; i++) {
        sCopy.hpDamageWork[i] = (u32)kBands[band];
    }
    sCopy.special &= ~SPECIAL_PIERCES_DEFENSE;
    if (pm64Log()) {
        printf("[pm64] Fire Shell: meter %d, damage %d\n", fill, kBands[band]);
        fflush(stdout);
    }
    evtSetValue(event, event->args[0], (EvtWord)&sCopy);
    return EVT_RETURN_DONE;
}

#include "kooper_moves.inc" /* his four scripts */
