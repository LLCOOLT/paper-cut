/* The voices the remake's scripts choose for a message (remake_msg_voice_pc.c), for remake_talk_pc.c */
#ifndef PORT_REMAKE_MSG_VOICE_H
#define PORT_REMAKE_MSG_VOICE_H

typedef struct RmvRow {
    const char* label;
    const char* voice;
    const char* who;  /* only for this NPC (its Japanese name, UTF-8), "" anybody */
    const char* area; /* only in this area ("gor"), "" anywhere */
    const char* file; /* the text file its message is in (for its stop marks), "" none needed */
    int stop;         /* 0 from the message's start, n from its n-th stop mark */
    int lo, hi;       /* the story steps (GSW 0) it's for */
} RmvRow;

/* a frame with the remake's sounds on: reads the kept rows once, or has them made on the scripts' own thread (nobody
   waits for them). 1 there are rows. TTYD_REMAKE_MSG_VOICES=0: never any */
int rmvReady(void);
/* the reader itself, without the game (tests): on the thread of the caller, the rows it makes. -1 none */
int rmvMakeNow(void);
/* the i-th row of this label (after the i before it), NULL no more */
const RmvRow* rmvRow(const char* label, int i);

#endif
