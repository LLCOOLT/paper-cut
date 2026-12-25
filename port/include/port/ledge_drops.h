#ifndef PORT_LEDGE_DROPS_H
#define PORT_LEDGE_DROPS_H
/* Ledge drops, as the remake has them (Settings > Remake rules > Maps and places, "remake_ledge_drops", off by
 * default; port/src/common/ledge_drops_pc.c).
 *
 * The GameCube game walls some balconies and stairs off with invisible collision that rises from the drawn railing to the
 * ceiling, so Mario can never get over the railing. The remake's own collision for the same places (its .csb)
 * stops at the railing's top, so Mario can jump over it and drop to the floor below. With the setting on, those
 * GameCube walls end at the drawn railing's top too: walking still stops at the railing, a jump clears it.
 * Only the walls the tables name change (found by comparing the two games' collision, room by room); every
 * other wall, and the walls themselves with the setting off, are the GameCube's. Applied and taken back at once
 * when the setting changes in the room. */
#ifdef __cplusplus
extern "C" {
#endif

/* the setting (0 off) and its key */
int portLedgeDrops(void);
const char* portLedgeDropsKey(void);

/* every frame (trace_pc.c): the room's walls lowered or put back as the setting and the room want. Logs
 * "[ledge drops] <map>: <joint> lowered to y <cap>", "... lowered to the railing drawn along it" and "... put back". */
void portLedgeDropsFrame(void);

/* src/party/party_motion.c: 1 when a partner stands at a railing whose wall was lowered, on her way in direction dir
 * (the game's angles), and Mario is down below it: she hops it after him (a flier goes over it), as the game's own
 * follow has no jump that high on the way down. 0 with the setting off */
struct PartyEntry;
int portLedgeDropsHop(const struct PartyEntry* party, float dir);

#ifdef __cplusplus
}
#endif

#endif
