/* Bombette's battle moves (pm64_partner_pc.c includes this): the damage of her three bombs; what she does is in the file
 * included at the end. */

/* pm64BombDamage(weapon, fill 0-100): Bombette's Bomb, Power Bomb and Mega Bomb. PM64: the meter's bands (to 35,
 * 60, 80, 99, full) by her rank, the same three rows for all three moves (Power Bomb from Super, Mega Bomb at
 * Ultra). */
static USER_FUNC(pm64BombDamage) {
    static const signed char kBands[3][5] = {{1, 2, 3, 4, 5}, {1, 3, 4, 5, 6}, {1, 3, 5, 6, 7}};
    BattleWeapon* w = (BattleWeapon*)evtGetValue(event, event->args[0]);
    const int fill = evtGetValue(event, event->args[1]);
    const int band = fill <= 35 ? 0 : fill <= 60 ? 1 : fill <= 80 ? 2 : fill <= 99 ? 3 : 4;
    int rank, i;
    if (w == NULL || w->hpDamageFn != weaponGetPowerFromPartyAttackLv) {
        return EVT_RETURN_DONE;
    }
    rank = weaponRank(w);
    for (i = 0; i < 6; i++) {
        w->hpDamageWork[i] = (u32)kBands[rank < 0 ? 0 : rank > 2 ? 2 : rank][band];
    }
    pm64HoldDamage(event, w);
    return EVT_RETURN_DONE;
}

#include "bombette_moves.inc" /* her four scripts */
