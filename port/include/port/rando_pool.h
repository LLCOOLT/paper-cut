#pragma once
/* The randomizer's more finds, the game's side (port/src/common/rando_pool_pc.c; port/archipelago/rando_pool.h's
 * ids, docs/RANDOMIZER.md "More finds"): the linked games' and Luigi's partners found as items, Kersti, Crystal
 * Stars found anywhere, and what the file remembers of them. A file with none of them on is as it always was. */
#include "port/battlex.h"

#ifdef __cplusplus
extern "C" {
#endif

struct EventEntry;
struct PartyEntry;

/* Finds as the file keeps them (rando_gen.h's Find bits, the same numbers) */
#define PORT_FINDS_STARS 1u
#define PORT_FINDS_PM64_BADGES 8u
#define PORT_FINDS_SHOPS 16u
#define PORT_FINDS_PIT 32u
#define PORT_FINDS_PM64 64u
#define PORT_FINDS_PIXLS 128u
#define PORT_FINDS_LUIGI 256u
#define PORT_FINDS_KERSTI 512u
#define PORT_FINDS_PARTNERS (PORT_FINDS_PM64 | PORT_FINDS_PIXLS | PORT_FINDS_LUIGI | PORT_FINDS_KERSTI)

/* the partners' own icons as items: PORT_ICON_FIND_BASE + (item - PORT_FIND_PARTNER_MIN), each the partner's face in
 * the game's partner icon's frame, or the game's Mystery while the game it is from isn't linked */
#define PORT_ICON_FIND_BASE 0x7980
#define PORT_FIND_PARTNERS (PORT_FIND_PARTNER_END - PORT_FIND_PARTNER_MIN)
int portRandoPoolIconItem(unsigned iconId); /* the partner's item, or 0: not one of them */
unsigned portRandoPoolIconBin(unsigned iconId); /* the game's icon whose frame it has */

/* the file in play's finds (0: none, and in an Archipelago game) */
unsigned portRandoPoolFinds(void);
/* the classic randomizer's run (ttyd_ap.cpp): its finds, the partners it placed (a bit an item from
 * PORT_FIND_PARTNER_MIN), and whether its other option gates the Paper Mario 64 partners too */
/* mark: the run's own, 16 bits, never 0; 0: no classic run on */
void portRandoPoolRun(unsigned finds, unsigned placed, int pm64Gate, unsigned mark);
/* the classic run's older "PM64 partners" option gates the file in play: one begun in the run, or one 0.7.0 locked;
 * never an Archipelago slot's own */
int portRandoPoolPm64Gates(void);
/* a new file: a classic run's finds are the file's only when it was begun in it (open_world_pc.c portOpenNewFile) */
void portRandoPoolNewFile(void);
/* the file's partners wait for another run than this start's (or for one that is off): nobody is locked, whoever was
   found or joins meanwhile stays */
int portRandoPoolIdle(void);
/* one of Luigi's partners (superluigi.h, from 1) of a file with finds who wasn't found: never joined by himself
   (portPcApLuigiFrame); his own offer brings him */
int portRandoPoolLuigiWaits(int friendId);
/* what this start's seed puts in the world, whatever file is in play (a classic run's items are in every file's) */
unsigned portRandoPoolWorldFinds(void);
/* the kinds gated on this file, as portPcApMarkFile takes them */
unsigned portRandoPoolKinds(void);
/* each frame of play: the file set up once, Luigi's found partners joined */
void portRandoPoolFrame(void);
/* the item table's entries of the partners as items (portItemsInit) */
void portRandoPoolItems(void);
/* mario_pouch.c pouchGetItem: 1 when the item was a partner's (joined, or found and waiting; told) */
int portRandoPoolGetItem(int item);
/* the member (port/members.h) a partner's item is, or 0 (Kersti: 0 too) */
int portRandoPoolMember(int item);
/* a member found as an item on this file: he comes along though his place's own partner hasn't joined. The file's word,
 * for port/members.h's portMemberAvailable, which every list and pick asks */
int portRandoPoolFree(int m);
/* 1 when who is worn on this place is such a one and the place's own partner hasn't joined: he can be out, but does no
 * field move (a wall, a gap or a scene would open before the seed's logic has it) */
int portRandoPoolCarried(int engine);
/* party.c partyDoWork: his move asked for and held: the game's "can't" sound, 1 */
int portRandoPoolHeldMove(const struct PartyEntry* party);
/* Kersti waits to be found on this file */
/* a bit for each partner item found (the full-seed walk: rando_fullrun_pc.c) */
unsigned portRandoPoolHeld(void);
/* the Pit and Dazzle option: Dazzle's reward n (0..14) in the file's seed, 0 none (he trades as the game has him);
 * a classic run's fifteen are handed in as it starts */
int portRandoPoolDazzle(int n);
void portRandoPoolRunDazzle(const short items[15]);
int portOpenDazzleItem(int n); /* open_world.cpp */
/* The built-in randomizer's Dazzle trades as the game's does: every reward not taken yet is in his list at once, each
 * at its own Star Pieces (the game's own prices, 100 in all), taken in any order (GitHub #163; up to 0.7.1 one after
 * another, as an Archipelago seed's still are: its logic counts them so). Nothing a seed needs is ever at his place.
 * Left: how many; 0 with none, or when he isn't the randomizer's (portRandoPoolDazzle(0..14) all 0).
 * Row: the row'th of them (the cheapest first), its number 0..14, item and price; -1 past the end.
 * Pick: the row chosen, for a reward there twice; Take: the item bought (the pick's when it is that item, else the
 * cheapest of that item), 1 when it was one of his. Taken: reward n is (the tracker's) */
int portRandoDazzleLeft(void);
int portRandoDazzleRow(int row, int* item, int* price);
void portRandoDazzlePick(int row);
int portRandoDazzleTake(int item);
int portRandoDazzleTaken(int n);
int portRandoPoolKerstiLocked(void);
/* this file's Crystal Stars lie anywhere: a star held isn't its chapter done (portOpenChapterEnded) */
int portRandoPoolStars(void);
/* msgSearch's tags of the above (portOpenMsg), or NULL */
const char* portRandoPoolMsg(const char* tag);
/* a find's name for the logs (rando_gen.h's setFindNames), "" when there is none */
const char* portRandoPoolLogName(int item);
/* evt_sub.c's Crystal Star scene: args[0] the chapter whose star it hands out; args[1] gets 1 when this file has
 * something else there (given now: its own seed's, or an Archipelago seed's by its Star Shuffle), 0: the scene as the
 * game has it */
int portEvtRandoStarPlace(struct EventEntry* event, int isFirstCall);

/* the C++ side (open_world.cpp): this open-world file's seed placed item `rom` somewhere; the item at chapter's
 * Crystal Star place (0: its own star) */
int portOpenFindPlaced(int rom);
int portOpenStarPlaceItem(int chapter);

#ifdef __cplusplus
}
#endif
