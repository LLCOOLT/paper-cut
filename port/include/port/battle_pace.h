#ifndef PORT_BATTLE_PACE_H
#define PORT_BATTLE_PACE_H
/* A shared battle's pace (0.7.1, PORT_ONL_BATTLE; docs/STATE_SYNC.md "Shared battles"): how fast a game plays while it is
 * behind the battle's player 1, and how long player 1's game waits for another player's outcome. The rules alone, no
 * game: port/src/common/battle_pace_pc.c, tested by tests/port/battle_pace_check.py. */

#define PORT_PACE_BEHIND 3    /* this many steps behind: it catches up (two are a line's own delay, a burst's end) */
#define PORT_PACE_FAR 12      /* ... and so far behind (a phone that slept): behind the curtain, as one that was out */
#define PORT_PACE_IN_VIEW 2   /* times play speed with the battle in view: whole numbers only (portReplaySpeed) */
#define PORT_PACE_HIDDEN 8    /* ... behind the closed curtain */
#define PORT_PACE_CLOSING 10  /* frames the curtain takes */

typedef struct PortBattlePace {
    int fast;  /* catching up, until it is where player 1 is */
    int back;  /* ... after it was out of the battle: behind the curtain */
    int shade; /* the curtain: 0 open to PORT_PACE_CLOSING closed */
} PortBattlePace;

typedef struct PortBattlePaceIn {
    int behind; /* player 1's steps here past this game's */
    int back;   /* this game was out: its link gone and back, its units played by player 1, come in under way */
    int own;    /* its own player's turn, or its own end of the battle (the tally, a level-up's choice) */
    int over;   /* player 1 is out of the battle already */
} PortBattlePaceIn;

/* one frame: the speed of the next, 1 play speed */
int portBattlePace(PortBattlePace* s, const PortBattlePaceIn* in);

/* player 1's game, waiting for another player's outcome (a command, a guard, a Stylish, a half of a duo move) */
#define PORT_MISS_LATE_MS 2500    /* their game has passed it and it isn't here (they come in order: it never was sent) */
#define PORT_MISS_SILENT_MS 4000  /* without the part: their game says nothing */
#define PORT_MISS_STALL_MS 20000  /* without the part, a duo's half: after it fell due, whatever they say */
#define PORT_MISS_LIMIT_MS 8000   /* with it: the one limit from when it fell due here, whatever the line does */

#define PORT_MISS_THROWS_MS 18000 /* a command of three throws (Bobbery's Bomb Squad): the most they take with no press,
                                     6 s each: the limit above counts from what their game last said, up to this */

enum { PORT_MISS_NO, PORT_MISS_PASSED, PORT_MISS_SILENT, PORT_MISS_DUE };

typedef struct PortMissIn {
    unsigned long long now;
    unsigned long long since;    /* due here */
    unsigned long long passedAt; /* their game's word came that it is past it, 0 not yet */
    unsigned long long heard;    /* their game's last word, `since` at the earliest */
    unsigned long long slack;    /* the line's own share */
    int part;                    /* PORT_ONL_BATTLE */
    int duo;
} PortMissIn;

/* PORT_MISS_NO: wait on; else it is a miss, and why */
int portBattleMiss(const PortMissIn* in);

#endif
