#ifndef PORT_STORY_LINE_RULE_H
#define PORT_STORY_LINE_RULE_H

/* What the story's one-way stretches (port/story_line.h) decide, from the story value, the room and the file's own
 * flags alone: no game state is read here, so tests/port/story_line_test.c walks every story step against every way the
 * game itself takes Mario out of a stretch. */

#ifdef __cplusplus
extern "C" {
#endif

/* The ways of the game's own a file has open (GSWF_*): with one, Mario outside isn't stranded. */
typedef struct PortStoryWays {
    int keelhaulPipe;  /* TIK17_PIPE_MUJ_OPEN: the sewers' pipe to Keelhaul Key, both ways */
    int poshleyPipe;   /* TIK17_PIPE_PIK_OPEN: the sewers' pipe to Poshley Heights, both ways */
    int moonDoor;      /* TIK00_STG7_DOOR_OPENED: the teleporter's house in the sewers, open from outside too */
    int moonHome;      /* TIK00_TELEPORTER_ARRIVAL or TIK00_TELEPORT_RETURN_COMMENT: the teleporter brought Mario to its
                          house, whose door he may not have been through yet */
} PortStoryWays;

enum {
    PORT_STORY_LEAVE, /* nothing to do */
    PORT_STORY_ASK,   /* out of the stretch with no way back: ask */
    PORT_STORY_THROW, /* Poshley Heights before the train gets there: back to the train at once */
};

typedef struct PortStoryStretch {
    int from, to;      /* the story waits inside, [from, to) */
    const char* in[5]; /* the areas inside */
    const char* map;   /* the way back (NULL: portStoryRuleTrain's) */
    const char* bero;
    const char* ask;   /* English */
} PortStoryStretch;

/* Mario stands in map with the story at story. *stretch: the one asked or thrown back to. */
int portStoryRule(int story, const char* map, const PortStoryWays* ways, const PortStoryStretch** stretch);

/* where the story is in chapter 6: the room and the way in */
void portStoryRuleTrain(int story, char* map, int size, const char** bero);

enum {
    PORT_STORY_CHANGE_NONE,
    PORT_STORY_CHANGE_TRAIN, /* to portStoryRuleTrain's place instead */
    PORT_STORY_CHANGE_CAR_B, /* to the same car's part b */
};
/* a room change of the game's own, a door's or a script's */
int portStoryRuleChange(int story, const char* from, const char* to, const char* bero, const PortStoryWays* ways);

/* A chapter played again with the file's own Mario, who has the later boots and curses already: a chest or a switch
 * taken late writes its own, earlier step, and a door whose key is used up shuts for good (the Pirate's Grotto's
 * floodgate, Hooktail Castle's locks). 1: the story stays at now instead of going down to to. */
int portStoryRuleReplayKeeps(int now, int to, const char* map);

#ifdef __cplusplus
}
#endif

#endif
