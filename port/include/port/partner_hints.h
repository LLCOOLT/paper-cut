#ifndef PORT_PARTNER_HINTS_H
#define PORT_PARTNER_HINTS_H
/* The partner's hints that know the place (Partner hint, port/include/port/qol.h, with a remake linked): the player's
 * own copy has a table of them, chosen by the story step, where Mario stands, who is out and what he has done. The
 * chooser (partner_hint_pick_pc.c) is plain rules over rows; the reader (partner_hints_pc.c) reads the rows, the
 * boxes and the words from the linked copy as they are asked for, nothing kept in a file. A row that asks something
 * the GameCube game doesn't note is left out. */
#ifdef __cplusplus
extern "C" {
#endif

typedef struct PhRow {
    int from, to;       /* story steps, the GameCube's, both included; -1: none of ours */
    const char* places; /* areas (up to three letters) and rooms by comma, "-" before one: not there */
    const char* boxes;  /* the room's boxes, the same way */
    int out;            /* the partner who has to be out (1-7), 0 any */
    int have;           /* the partner who has to have joined and not be away, 0 any */
    int kind;           /* PH_* */
    const char* flags;  /* by comma, "-" before one: must be clear */
    int priority;       /* PH_RANDOM: any of them */
    const char* label;
} PhRow;

enum { PH_NONE, PH_SCRIPT, PH_ALL, PH_ANY, PH_TRUE };
#define PH_RANDOM (-99)

typedef struct PhNow {
    int step;
    const char* room;  /* as the table names it */
    int out;           /* the partner out, 1-7 */
    unsigned have;     /* bit n: partner n joined and not away */
    unsigned random;   /* for the rows of which any will do */
    int (*inBox)(void* user, const char* box);
    int (*flag)(void* user, const char* name); /* 1 set, 0 clear, -1 can't say */
    int (*skip)(void* user, const char* label); /* a line left out (NULL: none) */
    void* user;
} PhNow;

/* the row chosen, -1 none; *unsure (may be NULL): the best of the rows left out for what can't be answered that would
 * have come before it, -1 none */
int phPick(const PhRow* rows, int n, const PhNow* now, int* unsure);

/* The words for here and now in the game's own encoding, laid out as a talk (pages, button pictures, its last key
 * wait): 1, else 0: today's line (off, not linked, a randomizer's or Archipelago's file, no partner out, none fits) */
int portPartnerHintHere(char* out, unsigned size);

#ifdef __cplusplus
}
#endif
#endif
