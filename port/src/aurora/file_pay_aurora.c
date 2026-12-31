/* One-time rewards that the device counts: given for good once a save has them (port/include/port/file_pay.h) */
#include "port/file_pay.h"

#include "port/file_in_play.h"
#include "port/mode_lending.h"
#include "port/playmodes.h"
#include "port/replay.h"
#include "port/save_words.h"
#include "port/statesync.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"

#include <SDL3/SDL_timer.h>
#include <stdio.h>

/* 12 bits each: a byte a kind, and half of the last one */
#define MARK_BITS 12
#define MARK_LOW(kind) (PORT_GSW_FILE_PAY_FIRST + (kind))
#define MARK_HIGH PORT_GSW_FILE_PAY_LAST
_Static_assert(PORT_PAY_KINDS == 2 && MARK_HIGH == PORT_GSW_FILE_PAY_FIRST + 2, "a mark for each kind: save_words.h");

static int sSaving[PORT_PAY_KINDS]; /* the marks in the save being written */
static int sSaved[PORT_PAY_KINDS];  /* the marks in the last one written whole */

static int markGet(int kind) {
    return (int)(swByteGet(MARK_LOW(kind)) & 0xFF) | (int)((swByteGet(MARK_HIGH) >> (kind * 4)) & 0xF) << 8;
}

static void markSet(int kind, int v) {
    swByteSet(MARK_LOW(kind), v & 0xFF);
    swByteSet(MARK_HIGH, (swByteGet(MARK_HIGH) & (0xF0 >> (kind * 4))) | ((v >> 8) << (kind * 4)));
}

int portFilePayable(void) {
    if (portReplayApart()) {
        return 0; /* (a replay's or a race's game: not the player's file) */
    }
    return portStateSyncCopyHeld() ? portStateSyncCopyKept() : portFileInPlay();
}

int portFilePayMark(int kind) {
    /* (any number but the file's last: an older save of it, or another file, hasn't this one) */
    const int most = (1 << MARK_BITS) - 1;
    const int old = markGet(kind);
    int v;
    if (portStateSyncCopyHeld()) {
        return 0;
    }
    v = 1 + (int)((SDL_GetTicksNS() / 1009u + (unsigned)old * 7919u) % (unsigned)most);
    if (v == old || v == sSaved[kind]) {
        v = v % most + 1;
    }
    if (v == old || v == sSaved[kind]) {
        v = v % most + 1;
    }
    markSet(kind, v);
    printf("[pay] kind %d paid, mark %d: open until the file is saved\n", kind, v);
    fflush(stdout);
    return v;
}

int portFilePayLook(int kind, int mark) {
    const SequenceType seq = seqGetSeq();
    if (mark == 0 || mark == sSaved[kind]) {
        return PORT_PAY_SAVED;
    }
    if ((seq != SEQ_GAME && seq != SEQ_MAP_CHANGE && seq != SEQ_BATTLE) || !portFileInPlay() ||
        portStateSyncCopyHeld() || portReplayApart() || portGameLent() || portChapterActive() > 0) {
        return PORT_PAY_OPEN; /* (these words aren't the file's own, or are put back) */
    }
    return markGet(kind) == mark ? PORT_PAY_OPEN : PORT_PAY_LOST;
}

void portFilePaySaving(void) {
    int k;
    for (k = 0; k < PORT_PAY_KINDS; k++) {
        sSaving[k] = markGet(k);
    }
}

void portFilePaySaved(void) {
    int k;
    for (k = 0; k < PORT_PAY_KINDS; k++) {
        sSaved[k] = sSaving[k];
    }
}
