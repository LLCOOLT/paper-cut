#ifndef PORT_PROGRESS_SHARE_H
#define PORT_PROGRESS_SHARE_H
/* Online: whose progress crosses (docs/STATE_SYNC.md, "Whose progress crosses"). The one rule, asked where a whole
 * progress, a change of it, the counts or a digest goes to a player (statesync_pc.c progressOut) and where one is taken
 * (takeRel, ssOnRel): a player's own file never gets another's progress, nor gives its own, but in a room where each
 * plays their own game, which says so. A party game says nothing of the kind: there only the games that hold the host's
 * world already go on sharing it. The title's no-save file and a chapter played again are nobody's progress.
 * How the values of two files that do share are made one is port/online_share.h's. */

/* what the room plays (statesync_coop_pc.inc: the host's pick, coopTogether) */
typedef enum PortSharePlay {
    PORT_SHARE_TOGETHER, /* the adventure, or a boss rush, on the host's file: the host's world, by its own rules
                            (statesync_world_pc.inc: a guest gives nothing and takes the whole of it) */
    PORT_SHARE_OWN,      /* each in their own game (the pick -1): the progress shared both ways */
    PORT_SHARE_PARTY,    /* a party game, or a mode each plays alone */
} PortSharePlay;

/* what a game has in memory */
typedef enum PortShareGame {
    PORT_SHARE_FILE,   /* a file of its player's own */
    PORT_SHARE_WORLD,  /* the host's: its own game, or a guest's copy of it (never saved over a file: sHostWorld) */
    PORT_SHARE_TITLE,  /* the title's file for the modes: the story over, every partner, never saved */
    PORT_SHARE_REPLAY, /* a file with a chapter played again: its story is put back at the end */
} PortShareGame;

/* 1: progress goes between these two games, either way; 0: none, either way */
static inline int portShareCrosses(PortSharePlay play, PortShareGame a, PortShareGame b) {
    if (play == PORT_SHARE_TOGETHER) {
        return 1;
    }
    if (a == PORT_SHARE_TITLE || b == PORT_SHARE_TITLE || a == PORT_SHARE_REPLAY || b == PORT_SHARE_REPLAY) {
        return 0;
    }
    return play == PORT_SHARE_OWN || (a == PORT_SHARE_WORLD && b == PORT_SHARE_WORLD);
}

/* Whose game reaches into another's. Every reliable message has a kind (statesync_world_pc.inc relKind, by SS_R_*;
 * tests/port/online_files_check.py wants a line for each), asked as one comes (ssOnRel): what belongs to the host's world
 * goes nowhere else, and a kind nobody has judged goes only where there is one world. */
typedef enum PortShareKind {
    PORT_SHARE_K_NEW,      /* not judged yet */
    PORT_SHARE_K_HOST,     /* the host's world and what is done in it: its changes, a guest's act there, its scenes, which
                              take the others out of their room and hold them, the next floor they are taken along to */
    PORT_SHARE_K_PROGRESS, /* a file's progress: by what the two games have in memory as well (portShareCrosses) */
    PORT_SHARE_K_ROOM,     /* the room's own: who is here, what is played, a place both stand in, a battle both are in, a
                              mode's words. Nobody is taken from their own place by it, and no file's progress is in it */
} PortShareKind;

/* 1: a thing of this kind goes from one player's game into another's in what the room plays */
static inline int portShareKindCrosses(PortSharePlay play, PortShareKind kind) {
    return play == PORT_SHARE_TOGETHER || kind == PORT_SHARE_K_PROGRESS || kind == PORT_SHARE_K_ROOM;
}

#endif
