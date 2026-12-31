/* Who walks with Mario over a mode (port/src/common/walkers_pc.c): the partner out, the story's follower (the egg,
 * Flavio, Punio, Frankly, and Goombella or Bobbery before they join), and who is played.
 *
 * Whatever lends the file and puts it back (a mode, a chapter, a level, a scene watched) puts back these too. They are in
 * no pouch and no word: a lent partner, or a follower a replayed scene brought, stayed for good, went into the next save
 * and, a follower, kept every mode and trip refused. One place for all of them: a mode with a pouch has it in
 * portMembersLend and portMembersReturn (port/members.h) and does nothing itself; what keeps the file another way calls
 * these two. tools/port/mode_way_back_lint.py refuses a mode with neither. */
#ifndef PORT_WALKERS_H
#define PORT_WALKERS_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PortWalkers {
    int partner;  /* 1-7, 0 nobody, -1 not known: whoever is out stays */
    int alone;    /* nobody by the player's own choice (port/alone.h): the one who rests, else 0 */
    int follower; /* the story's follower (8 on), 0 nobody; never player 3's companion, who has the same place */
    int player;   /* 0 Mario, 1 Peach, 2 Bowser */
} PortWalkers;

/* them now (as a save keeps them: one put away for a house or a scene counts). Before the file's pouch and words are
 * copied: a trade of places with player 3 or 4 (port/coop_baton.h) ends here, and gives back the partner's look, which
 * is in the words */
void portWalkersKeep(PortWalkers* w);
/* they are who w says again; nobody is moved who is there already. After the file's pouch and words are back, in the
 * field (elsewhere nothing: after a battle, the title and a file's load put out their own). who: for the log */
void portWalkersPut(const PortWalkers* w, const char* who);
/* each frame: a file loaded with a follower the story sent home long ago (a replayed chapter or a scene left him, before
 * 1.0) loses him */
void portWalkersMendFrame(void);

#ifdef __cplusplus
}
#endif

#endif
