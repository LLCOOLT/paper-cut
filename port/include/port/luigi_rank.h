#ifndef PORT_LUIGI_RANK_H
#define PORT_LUIGI_RANK_H

/* Luigi's partners' ranks (port/src/common/luigi_rank_pc.c): Super and
 * Ultra at story moments, never Merlon's Shine Sprites (the game's 42 are the Thousand-Year Door partners' 7 x 6).
 * A moment crossed in play: Merlon's jingle and the game's window, "<name> is now Super rank!". A file already past
 * one (loaded, a late join, "from the start"): the rank at once, one short notice. */

#ifdef __cplusplus
extern "C" {
#endif

/* the field frame's hook; once at start (portLuigiPartnerRegister) */
void portLuigiRankRegister(void);
/* his next rank's moment, "Super rank after chapter 4": game 0 in the menu language (UTF-8, portTrMessage), 1 in
 * the game's encoding (portTrGame: the game's font, the UI kit); shortForm: "Super after ch. 4" (the Party tab's Rank
 * row). NULL: none (Ultra, not joined). Valid until the
 * next call */
const char* portLuigiRankNext(int friendId, int game, int shortForm);

#ifdef __cplusplus
}
#endif

#endif
