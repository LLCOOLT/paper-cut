/* A small question over an online game: port/include/port/field_ask.h */
#include "port/field_ask.h"
#include "port/statesync.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct {
    int on, up, age, waited, calm;
    PortFieldAsk ask;
} F;

int portFieldAskBusy(void) {
    return F.on;
}

int portFieldAskUp(void) {
    return F.on && F.up;
}

void portFieldAskUpSet(int up) {
    if (F.on && F.up != up) {
        F.up = up;
        F.age = 0;
        ssLog("ask: %s: %s", F.ask.id, up ? "up" : "put away for now");
    }
}

int portFieldAsk(const PortFieldAsk* ask) {
    if (F.on || ask == NULL) {
        return 0;
    }
    memset(&F, 0, sizeof(F));
    F.ask = *ask;
    F.on = 1;
    ssLog("ask: %s: waits for a quiet moment", ask->id);
    return 1;
}

void portFieldAskDrop(const char* id) {
    if (F.on && (id == NULL || strcmp(id, F.ask.id) == 0)) {
        F.on = F.up = 0;
        portFieldAskCard(NULL, 0);
    }
}

void portFieldAskAnswer(int answer, const char* how) {
    void (*done)(int) = F.ask.done;
    if (!F.on) {
        return;
    }
    F.on = F.up = 0;
    ssLog("ask: %s: %s (%s)", F.ask.id, answer > 0 ? "yes" : answer == 0 ? "no" : "no answer", how);
    portFieldAskCard(NULL, 0);
    if (done != NULL) {
        done(answer);
    }
}

/* the test's answer to this question: 1, 0, or -1 none */
static int testAnswer(void) {
    const char* v = getenv("TTYD_FIELD_ASK");
    const char* at;
    char want[32];
    if (v == NULL || *v == '\0') {
        return -1;
    }
    if (strchr(v, ':') == NULL) {
        return strcmp(v, "yes") == 0 ? 1 : strcmp(v, "no") == 0 ? 0 : -1;
    }
    snprintf(want, sizeof(want), "%s:", F.ask.id);
    at = strstr(v, want);
    return at == NULL ? -1 : strncmp(at + strlen(want), "yes", 3) == 0 ? 1 : strncmp(at + strlen(want), "no", 2) == 0 ? 0 : -1;
}

void portFieldAskFrame(void) {
    const int calm = F.on && portStateSyncFieldCalm();
    if (!F.on) {
        portFieldAskCard(NULL, 0);
        return;
    }
    if (F.up) {
        F.age++;
        if (testAnswer() >= 0 && F.age >= 60) {
            portFieldAskAnswer(testAnswer(), "test");
            return;
        }
        if (F.ask.upFrames > 0 && F.age > F.ask.upFrames) {
            portFieldAskAnswer(-1, "time's up");
            return;
        }
    } else if (F.ask.waitFrames > 0 && ++F.waited > F.ask.waitFrames) {
        portFieldAskAnswer(-1, "no quiet moment");
        return;
    }
#ifndef TTYD_BACKEND_AURORA
    F.calm = calm ? F.calm + 1 : 0;
    if (!F.up && F.calm >= 60) {
        portFieldAskUpSet(1);
    } else if (F.up && !calm && !F.ask.stays) {
        portFieldAskUpSet(0);
    }
#endif
    portFieldAskCard(&F.ask, calm);
}

#ifndef TTYD_BACKEND_AURORA
void portFieldAskCard(const PortFieldAsk* ask, int calm) {
    (void)ask;
    (void)calm;
}

void portFieldAskPad(struct PADStatus* pads) {
    (void)pads;
}
#endif
