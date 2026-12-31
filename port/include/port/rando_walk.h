/* The real playthrough's feet (docs/TESTING.md, "The randomizer, played"): Mario walked through a seed's rooms by the
 * stick and the buttons, on the room's own collision, through its own doors. Test builds only (port/src/test/rando_walk.c, in
 * headless builds and in an Aurora one with -DTTYD_TEST_WALK=ON, sets gPortRandoWalk; NULL everywhere else, where the input script's `fullrun`
 * step warps from place to place as before).
 *
 * What it can't walk yet (a switch to press first, a plane's flight, a house's door) is a HOP: Mario set down by the
 * door or the item the walk was going to, one "[rwalk] HOP" line each with the room and why. The door is still the
 * game's own (shut, it stays shut), and the item is still taken as it lies. TTYD_RWALK_HOPS=0: no hop, the walk
 * stops there.
 *
 * Legs: a way across a room written by hand ($TTYD_RWALK_LEGS, tests/port/rando_legs/<room>.<door>.txt, an input
 * script's steps: a ride's attendant, a switch, a plane's flight), played where the walk finds no path of its own. */
#ifndef PORT_RANDO_WALK_H
#define PORT_RANDO_WALK_H
#ifdef __cplusplus
extern "C" {
#endif
enum { PORT_RWALK_GOING = 0, PORT_RWALK_THERE = 1, PORT_RWALK_STUCK = -1, PORT_RWALK_LEG = 2 };
typedef struct PortRandoWalk {
    int (*on)(void);                       /* $TTYD_RWALK=1 */
    void (*toRoom)(const char* map);       /* start: to that room, by the doors */
    void (*toPoint)(float x, float y, float z, float reach, const char* what); /* start: to a place of this room */
    int (*frame)(void);                    /* each frame while going: PORT_RWALK_* */
    unsigned (*pad)(signed char* x, signed char* y); /* its presses this frame */
    const char* (*leg)(void);              /* LEG: the steps to play now (then frame() again) */
    const char* (*why)(void);              /* STUCK: why */
    void (*report)(const char* wanted);    /* the "can't go on" report: seed, room, story, what the file holds */
    void (*totals)(void);                  /* the walk's own numbers (rooms walked, hops) */
    int (*survey)(void);                   /* `fullrun` under $TTYD_RWALK_SURVEY: every room's ways, 1 when done */
    void (*watch)(void);                   /* every frame: what changed, for a program to read (the "[rstep]" lines) */
    void (*note)(const char* ev, const char* what, const char* how); /* one "[rstep]" line of its own */
} PortRandoWalk;
extern const PortRandoWalk* gPortRandoWalk;
/* rando_walk.cpp's side (rando_fullrun.cpp): where a room's door leads in this file (the entrance shuffle's), NULL as
 * the game has it (to: where the game has it lead) */
int portRandoWalkNeeds(int gameItem); /* a rule of the logic names it, a trouble's or a dish's too (a key item, a partner as -N,
                                       * a star, a Coconut, a Mushroom): kept and counted. What the way to the seed's end
                                       * can ask for is less: port/archipelago/rando_needs.h */
void portFullrunReachableOnly(int on); /* portFullrunNext: only what the logic reaches now (-2: places left, none in reach) */
int portFullrunWalking(void);          /* a story segment plays inside a real playthrough */
int portFullrunHandStep(const char* what, int gives);
/* a way written by hand (UTF-8) as the game reads it, its Japanese names in Shift-JIS: the copy's path ($TEMP), or the
 * file's own where it has none */
const char* portRandoWalkReadable(const char* path);
/* the in-game check's side of the seed (port/src/test/rando_check.c): how many places marked found hold each item the
 * seed may need, counts[0x200] by game item (boots and hammers under the first of each) and partners[8]; 0: no seed
 * here (an Archipelago file's items come when its server answers: not checked) */
int portRandoLedger(short* counts, short* partners);
void portRandoCheckFrame(void); /* each frame */
void portRandoCheckTotals(void);
const char* portRandoWalkLead(const char* room, const char* bero, const char* to);
#ifdef __cplusplus
}
#endif
#endif
