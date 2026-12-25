/* One conversation at a time: see port/talk_guard.h. */
#include <stdio.h>
#include "port/talk_guard.h"
#include <math.h>
#include "mario/mario.h"

#define TALK_COOLDOWN 20 /* frames after a talk's end before another can start */

static int sCool;
static float sMX, sMZ; /* Mario's place when the talk began */
static int sMoved;
static int sHeld; /* keyOffCount this talk expects (what it took), 0 none running */
static int sBattle; /* a battle started from this talk is on (1), or was and the talk goes on (2) */

void portTalkTick(void) {
    if (sCool > 0) {
        sCool--;
    }
}

int portTalkCooling(void) {
    return sCool > 0;
}

void portTalkStarted(const char* who) {
    MarioWork* m = marioGetPtr();
    sHeld = m != NULL ? (int)m->keyOffCount : 1;
    sMoved = 0;
    sBattle = 0;
    sMX = m != NULL ? m->position.x : 0.0f;
    sMZ = m != NULL ? m->position.z : 0.0f;
    printf("[talk] starts with %s (keys held %d)\n", who != NULL ? who : "?", sHeld);
    fflush(stdout);
}

void portTalkInBattle(void) {
    if (sHeld > 0 && sBattle == 0) {
        sBattle = 1;
        printf("[talk] a battle from the talk: the talk waits for it, Mario still held\n");
        fflush(stdout);
    }
}

void portTalkRunning(void) {
    MarioWork* m = marioGetPtr();
    if (m == NULL || sHeld <= 0) {
        return;
    }
    if (sBattle == 1) {
        /* (back in the field after it: the talk's place is where Mario stands now) */
        sBattle = 2;
        sMX = m->position.x;
        sMZ = m->position.z;
        printf("[talk] after the battle: Mario held for the rest of the talk (keys held %d)\n", (int)m->keyOffCount);
        fflush(stdout);
    }
    {
        /* (a talk holds Mario where he stands: say so once if he walks. Luigi, in Brothers mode, goes to his own place
           beside Mario during a talk by design: not counted) */
        if (!sMoved && (hypotf(m->position.x - sMX, m->position.z - sMZ) > 12.0f)) {
            sMoved = 1;
            printf("[talk] someone walked during a talk: Mario %.0f %.0f -> %.0f %.0f\n", sMX, sMZ, m->position.x,
                   m->position.z);
            fflush(stdout);
        }
    }
    while (m->keyOffCount < sHeld) {
        marioKeyOff(); /* (something gave the talk's lock back: Mario stays where he is until it ends) */
        printf("[talk] lock lost mid-talk: Mario held again (keys held %d)\n", (int)m->keyOffCount);
        fflush(stdout);
    }
}

void portTalkEnded(void) {
    sHeld = 0;
    sBattle = 0;
    sCool = TALK_COOLDOWN;
    printf("[talk] ends\n");
    fflush(stdout);
}
