/* A multi-hit move's foe left at 0 HP (port/src/common/ko_at0_pc.c). Only a move's last hit
 * (DAMAGE_FLAG_LAST_HIT) knocks a unit out: a move that stops after an earlier hit took its foe to 0 HP leaves it
 * standing there, still taking its turns. The added partners' multi-hit moves call one of these as they end. */
#ifndef PORT_KO_AT0_H
#define PORT_KO_AT0_H

#include "evt/evt_cmd.h"

/* portKoAt0(unit, part): the unit knocked out if its last hit took it to 0 HP and wasn't the kind that does it;
 * nothing for one with HP left, gone, or knocked out already */
USER_FUNC(portKoAt0);
/* portKoAt0Targets(): the same for every target the move in hand was given */
USER_FUNC(portKoAt0Targets);
/* the same from C, for a move a counter cut short (its script gone before its end) */
struct BattleUnit;
void portKoAt0TargetsNow(struct BattleUnit* attacker);

#endif
