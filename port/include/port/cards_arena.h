#ifndef PORT_CARDS_ARENA_H
#define PORT_CARDS_ARENA_H

/* The Tattle card duels' stages (port/src/aurora/cards_arena_aurora.c, for cards_stage_aurora.c): one of the game's
 * battle stages for each area of the game. A duel is fought where the Tattle Log says the other side's strongest card
 * lives (the strongest that has one home). An arena's number crosses online with the duel (Duel.arena): the numbers never move, new ones go at the end. */

struct BattleStageData;

#define PORT_ARENA_HOME 0 /* Lord Crump's stage at Rogueport's harbour, every duel's before the arenas */
int portCardsArenaCount(void); /* PORT_ARENA_HOME counted */

/* The arena for a deck (n card ids, 0s passed over): the area of its strongest card that has one. Passed over: cards
 * from no one area ("Various places" in the Tattle Log: most of the bosses that come back) and from a linked game.
 * PORT_ARENA_HOME for Rogueport's own and for a deck with none; $TTYD_CARDS_ARENA=<number>
 * another, "all" each in turn, a duel each (tests). The same deck gives the same arena, whatever its order. */
int portCardsArenaFor(const short* deck, int n);

/* its stage (NULL: PORT_ARENA_HOME's, which the caller takes from Rogueport's battles), its short name for logs */
struct BattleStageData* portCardsArenaStage(int arena);
const char* portCardsArenaName(int arena);

#endif
