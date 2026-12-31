/* A script that moves an effect it made (an Ember's fireball, a Magikoopa's staff light) keeps the effect's entry and writes
 * its data each frame. An effect of fixed length ends by itself, and the GameCube then went on writing into the freed block,
 * or, the entry taken again, into the data of the effect that has it now. Each effect of the pool has a number of its own
 * (effdrv.c's effEntry): the script keeps it beside the entry and asks for the data by it. */
#ifndef PORT_EFF_HELD_H
#define PORT_EFF_HELD_H

#include "driver/effdrv.h"

#ifdef __cplusplus
extern "C" {
#endif

/* the number of the effect the entry has now; 0: none (free, or the spare entry of a full pool) */
u32 portEffStamp(const EffectEntry* effect);
/* the entry's data while it's still the effect with this number, else NULL */
void* portEffHeld(const EffectEntry* effect, u32 stamp);
/* the pool's next effect run by callback, after an entry (NULL: the first); NULL: no more */
EffectEntry* portEffNext(const EffectEntry* after, EffectCallback callback);

/* eff_mahojin.c: a Crystal Star is about to go (eff_starstone.c, before its data is freed). A magic circle that draws it
 * draws it on as it is now, from a copy, until the circle has faded: the GameCube drew the freed data there */
void portMahojinStoneGone(const EffectEntry* stone);

#ifdef __cplusplus
}
#endif

#endif
