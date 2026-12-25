#ifndef PORT_FIELD_ASK_H
#define PORT_FIELD_ASK_H
/* A small question over an online game, which goes on under it: a friend's ask, a call (port/src/common/field_ask_pc.c;
 * its card: port/src/aurora/field_ask_aurora.c). One at a time, never with another question's card, a menu or a notice.
 * It comes up in a quiet moment of the field; {A} is the first answer, {B} the second, or a click or a tap on either.
 * They count only once the player has stood still a moment with it up, so a jump pressed as it appears is a jump.
 *
 * Tests: $TTYD_FIELD_ASK=yes|no answers each a second after it's up; "friend:yes,call:no" by its id. The headless build
 * has no card: that is its only answer. */
#include <stddef.h>

struct PADStatus;

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PortFieldAsk {
    const char* id;      /* for the log and the tests */
    const char *title, *yes, *no; /* English */
    char text[256];      /* as shown: the game's encoding, names in it */
    int waitFrames;      /* the longest it waits for its quiet moment (0: as long as it's wanted) */
    int upFrames;        /* the longest it's up (0: until answered) */
    int stays;           /* 1: a step doesn't put it away (a call's: it runs out by itself) */
    void (*done)(int answer); /* 1 yes, 0 no, -1 it never came up or ran out */
} PortFieldAsk;

int portFieldAsk(const PortFieldAsk* ask); /* 0: another one is up or waiting */
int portFieldAskBusy(void);
void portFieldAskDrop(const char* id);     /* not wanted any more: gone without an answer (done isn't called) */
void portFieldAskFrame(void);              /* each frame (friends_pc.c) */
void portFieldAskPad(struct PADStatus* pads);

/* between the two files: the question now (NULL none) and whether the moment is quiet; the card's answer */
void portFieldAskCard(const PortFieldAsk* ask, int calm);
void portFieldAskAnswer(int answer, const char* how);
int portFieldAskUp(void); /* the card is up */
void portFieldAskUpSet(int up);

#ifdef __cplusplus
}
#endif
#endif
