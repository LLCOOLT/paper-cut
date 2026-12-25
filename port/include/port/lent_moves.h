#ifndef PORT_LENT_MOVES_H
#define PORT_LENT_MOVES_H
/* The paper moves a mode lends Mario (port/src/common/lent_moves_pc.c): Paper, Tube, Plane and Boat Mode on a file
 * without that curse, for as long as the mode's own rooms ask for them (the Paper Tower's flats, a chapter played
 * again, a level made later in the story). Never in the pouch: nothing to give back, save, count for an
 * achievement or share online. Each mode says every frame what it lends; the game's own checks ask portMoveHas. */
#ifdef __cplusplus
extern "C" {
#endif

/* the curses' bits (chapters_aurora.c's kKit order) */
enum {
    PORT_MOVE_PLANE = 1,
    PORT_MOVE_PAPER = 2,
    PORT_MOVE_TUBE = 4,
    PORT_MOVE_BOAT = 8,
    PORT_MOVE_ALL = 15,
    PORT_MOVE_SPRING = 16, /* the Spring Jump (the Ultra Boots' field move only: a jump in battle stays the file's) */
};

/* who lends */
enum { PORT_LENDER_TOWER, PORT_LENDER_CHAPTER, PORT_LENDER_LEVEL, PORT_LENDERS };

/* what this mode lends from now on (0: nothing); a change that gives the file something new is logged */
void portMovesLend(int lender, unsigned moves);
/* Mario can do the move of this curse (ITEM_PAPER_CURSE .. ITEM_BOAT_CURSE), or the Spring Jump's (ITEM_ULTRA_BOOTS): his
 * own, or lent */
int portMoveHas(int curse);
/* PORT_MOVE_* a first playthrough has at this step of the story */
unsigned portMovesOfStory(int story);

#ifdef __cplusplus
}
#endif
#endif
