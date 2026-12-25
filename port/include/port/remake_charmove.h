#ifndef PORT_REMAKE_CHARMOVE_H
#define PORT_REMAKE_CHARMOVE_H
/* How the remake's characters turn and move, for the characters drawn as its models from a linked copy
 * (port/src/common/remake_charmove.inc, in remake_3d_pc.c: the game's side; port/settings/hd/remake_3d_charmove.inc:
 * the models' side). Drawing alone: the game's own turn, which its scripts wait on, its angles and its random numbers
 * are never touched, and a character the GameCube's model or ours draws (the Pixls, the Paper Mario 64 partners) is
 * never asked about.
 *
 * Tests, each 0 = as before: $TTYD_REMAKE_TURN (the eased paper turn), $TTYD_REMAKE_BACKS (the back seen from behind),
 * $TTYD_REMAKE_BLENDPLAY (the old clip plays on in a cross-fade), $TTYD_REMAKE_ROCK (heads, arms and hats that rock),
 * $TTYD_REMAKE_TAILS (Vivian's, Beldam's and Marilyn's tails). $TTYD_REMAKE_MOVE_SKIP = any of the letters L, P, B:
 * Luigi, Peach, Bowser as before in all of them. $TTYD_REMAKE_TURN_LOG=1: a line a frame while someone turns. */
#ifdef __cplusplus
extern "C" {
#endif

/* one draw of a character in the world's camera, handed over before it and cleared after (NULL) */
typedef struct RemakeCharMove {
    int key;          /* who, the same whichever of its poses is drawn */
    int view;         /* 0, or 1 for split screen's second view */
    int role;         /* 1 the player (whoever is played), 2 the partner out with him, 0 anyone else */
    int battle;
    int player;       /* the player's character (MarioWork.characterId: 0 Mario or a pick, 1 Peach, 2 Bowser) */
    double now;       /* the pose's own clock, frames (it stops with the game) */
    int commit;       /* 0: a picture between two of the game's frames (nothing kept) */
    int turned;       /* the sheet is turned by this (else by the game's matrix as it is) */
    int back;         /* the back is shown: 1, 0; -1 as the GameCube animation's name says */
    const char* backFile; /* its back model where our row names none (a townsperson's), or NULL */
    unsigned turns;   /* goes up as each paper turn begins */
    int noShadow;     /* no paper shadow: the GameCube draws no round one for this character now */
    float seen;       /* how much of it is seen, 1 all, 0 not drawn: people on a ship that fades near the camera */
    int tail;         /* a tail down to the floor: 1 bent to it, 0 as the clip has it */
    float tailAt[3];  /* the floor under it, world: where the GameCube bends its own */
    float tailNrm[3]; /* its slope */
    float tailTop;    /* the top of the view there, world */
    float tailSpeed;  /* its owner's speed, world units a frame */
    float right[3];   /* the camera's sideways axis, level */
    float fwd[2];     /* its level forward direction (x, z) */
} RemakeCharMove;

void portRemake3dCharMove(const RemakeCharMove* mv);
/* GameCube file `file` playing `anim` is drawn as a paper character (1), a solid one (2), or not as the remake's (0) */
int portRemake3dCharKind(const char* file, const char* anim);
/* it has a back model in the linked copy (backFile: a model's name to use where our row has none, or NULL): read now,
 * with its front, so that its first turn never waits for it */
int portRemake3dCharHasBack(const char* file, const char* anim, const char* backFile);
/* a model that may be drawn in this room: its file read ahead, off the game's thread */
void portRemake3dCharAhead(const char* model);

/* What hangs on the player or the partner by the game's angle (a costume's hat, his paper shadow): m, their matrix as
 * the game turns it, turned as their remake model was last drawn, about the same middle; *back (may be NULL) then says
 * whether that was the back. 0, both untouched: no such model of his own turn is on screen */
int portRemakeSheetAt(int poseId, float (*m)[4], int* back);

/* how much of the NPC of this name (NpcEntry.description) is seen: those who stand on an object of the remake's room
 * that fades while the camera is near it (remake_nearfade.inc) fade with it. 1 all, 0 none */
float portRemake3dNearNpc(const char* name);

#ifdef __cplusplus
}
#endif
#endif
