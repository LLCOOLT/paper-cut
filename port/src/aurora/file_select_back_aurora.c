/* Back to file select (port/include/port/file_select_back.h): the steps, between two of the game's frames.
 *
 * Back to the launcher's way (launcher_back_aurora.c) up to the title: online play left first, a replay's
 * recording saved, the game to its title as the console's reset does (soft_reset_pc.c), which ends whatever runs
 * (a battle, a mode, a map change). Then, at the title with the memory card idle and nothing lent, the title is
 * told to go on to the file select (portFileSelectBackTake, title_menu_aurora.c), its wait before "Press Start"
 * cut short; done once the file select is there. Nothing here is torn down or loaded again: the title's map
 * change re-initialises the game's own state, and the port's systems reset at the title and at a file's load as
 * they do after a Game Over (Play as, practice and its timer, linked games, the remake look's caches kept). */
#include "port/file_select_back.h"
#include "port/companion_menu.h"
#include "port/launcher_back.h"
#include "port/mode_lending.h"
#include "port/online_end.h"
#include "port/replay.h"
#include "port/soft_reset.h"
#include "port/statesync.h"
#include "driver/seqdrv.h"
#include "manager/cardmgr.h"
#include "mario/mariost.h"
#include "seq/seq_title.h"
#include <stdio.h>
#include <stdlib.h>

extern TitleWork* wp2; /* seq_title.c */

enum { F_IDLE, F_LEAVE, F_TITLE, F_FILES, F_SLOTS };

/* the title waited for this long at most (a reset never seen to hang; then given up, the game plays on) */
#define TITLE_WAIT_FRAMES (60 * 30)
/* at the title, a mode's own end given this long to put back what it lent */
#define LENT_WAIT_FRAMES (60 * 5)
/* the title's way on to the files given this long */
#define FILES_WAIT_FRAMES (60 * 20)
/* at the file select, its four files said once the card is idle (given up after this long) */
#define SLOTS_WAIT_FRAMES (60 * 10)
#define SLOTS_MIN_FRAMES 120

static int sStep = F_IDLE;
static int sWaited, sAtTitle, sTotal;
static int sCardIdle; /* (at the file select: the card's frames idle in a row) */
static int sOwed; /* the title owes the files (portFileSelectBackTake) */

static void say(const char* what) {
    printf("[file-select] %s\n", what);
    fflush(stdout);
}

static int atTitle(void) {
    SequenceType seq;
    if (gp == NULL) {
        return 1;
    }
    seq = seqGetSeq();
    return (seq == SEQ_UNDEFINED || seq == SEQ_LOGO || seq == SEQ_TITLE || seq == SEQ_E3) && !seqCheckSeq();
}

int portFileSelectBackBusy(void) {
    return sStep != F_IDLE && sStep != F_SLOTS; /* (at the file select: only its files left to say) */
}

int portFileSelectBackRequest(const char** why) {
    if (gPortCompanionMenu) {
        if (why != NULL) {
            *why = "Not on the second screen: use the game's Start menu.";
        }
        return 0;
    }
    if (portReplayPlaying()) {
        if (why != NULL) {
            *why = "Not during a replay.";
        }
        return 0;
    }
    if (sStep == F_SLOTS) {
        sStep = F_IDLE; /* (a file loaded and back again before its files were said) */
    }
    if (sStep != F_IDLE) {
        return 1; /* (on its way already) */
    }
    if (portLauncherBackBusy()) {
        if (why != NULL) {
            *why = "On its way to the launcher...";
        }
        return 0;
    }
    printf("[file-select] asked (%s%s%s)\n", portLauncherBackUnsaved() ? "progress since the last save" : "saved",
           portStateSyncOn() ? ", online" : "", portModeLending() ? ", a mode lends" : "");
    fflush(stdout);
    sStep = F_LEAVE;
    sWaited = 0;
    sTotal = 0;
    sOwed = 0;
    return 1;
}

int portFileSelectBackTake(void) {
    if (!sOwed) {
        return 0;
    }
    sOwed = 0;
    say("the title goes on to the files");
    return 1;
}

static void testFrame(void) {
    /* $TTYD_FILE_SELECT_BACK_AT=<frame> (tests): asked at that retrace, as the Start menu's confirmed row asks */
    static int sRead;
    static long sAt = -1;
    static unsigned sFrame;
    if (!sRead) {
        const char* v = getenv("TTYD_FILE_SELECT_BACK_AT");
        sRead = 1;
        sAt = v != NULL ? atol(v) : -1;
    }
    if (sAt >= 0 && (long)++sFrame == sAt) {
        const char* why = NULL;
        say("TTYD_FILE_SELECT_BACK_AT: asked");
        if (!portFileSelectBackRequest(&why)) {
            printf("[file-select] refused: %s\n", why != NULL ? why : "");
            fflush(stdout);
        }
    }
}

void portFileSelectBackFrame(void) {
    testFrame();
    if (sStep == F_IDLE) {
        return;
    }
    sTotal++;
    switch (sStep) {
        case F_LEAVE:
            if (portStateSyncOn()) {
                portStateSyncLeave();
                say("online: left the room");
            }
            portOnlineEndDrop(); /* (this player chose where to go: no "where now") */
            portReplaySaveIfRecording();
            if (gp != NULL && !atTitle()) {
                gp->resetType = 1; /* soft_reset_pc.c: the title, the game's own way */
                say("back to the title first");
            }
            sStep = F_TITLE;
            sWaited = 0;
            sAtTitle = 0;
            return;
        case F_TITLE:
            portOnlineEndDrop();
            sWaited++;
            if (gp != NULL && seqGetSeq() == SEQ_LOAD && !seqCheckSeq()) {
                say("the file select is there already");
                sStep = F_IDLE;
                return;
            }
            if (!atTitle()) {
                if (gp != NULL && !portSoftResetBusy()) {
                    gp->resetType = 1; /* (asked again: one dropped, a sequence that wasn't settled) */
                }
                if (sWaited >= TITLE_WAIT_FRAMES) {
                    say("the title never came: given up, the game plays on");
                    sStep = F_IDLE;
                }
                return;
            }
            {
                const int lent = portModeLending();
                if (sAtTitle++ == 0) {
                    printf("[file-select] at the title (%d frames)%s\n", sWaited,
                           lent ? ": a mode still lends, its end awaited" : "");
                    fflush(stdout);
                }
                if ((gp != NULL && cardIsExec()) || portSoftResetBusy()) {
                    return;
                }
                if (lent != 0 && sAtTitle < LENT_WAIT_FRAMES) {
                    return;
                }
                if (lent != 0) {
                    printf("[file-select] a mode still lends (%d) at the title: nothing of it is saved\n", lent);
                    fflush(stdout);
                }
            }
            sOwed = 1;
            sStep = F_FILES;
            sWaited = 0;
            return;
        case F_FILES:
            sWaited++;
            if (gp != NULL && seqGetSeq() == SEQ_TITLE && sOwed && wp2 != NULL && wp2->state == 3 &&
                wp2->counter < 1000) {
                /* (the logo in place: the title's second before its buttons skipped, the files owed) */
                wp2->counter = 1000;
            }
            if (gp != NULL && seqGetSeq() == SEQ_LOAD && !seqCheckSeq()) {
                printf("[file-select] at the file select (%d frames from the question)\n", sTotal);
                fflush(stdout);
                sStep = F_SLOTS;
                sWaited = 0;
                sCardIdle = 0;
                sOwed = 0;
            } else if (sWaited > FILES_WAIT_FRAMES) {
                say("the file select never came: the title stays");
                sStep = F_IDLE;
                sOwed = 0;
            }
            return;
        case F_SLOTS:
            /* each file as the file select draws it (seq_load.c's loadDraw: New Game an empty one, broken one
               that failed its check, New one saved at the very start (story 0), else its name, level and
               story), once the card is idle: tests see a played file come back under its own name */
            sWaited++;
            if (gp == NULL || cardIsExec() || seqGetSeq() != SEQ_LOAD) {
                sCardIdle = 0;
            } else {
                sCardIdle++;
            }
            /* (its card check script reads the card after the menu's pictures load: the files said once the card
               has been idle half a second, two seconds in at the least; said early, the card's first file read as
               an empty one) */
            if (sWaited < SLOTS_WAIT_FRAMES && (sWaited < SLOTS_MIN_FRAMES || sCardIdle < 30)) {
                return;
            }
            if (gp != NULL && seqGetSeq() == SEQ_LOAD && cardGetFilePtr() != NULL) {
                int i;
                for (i = 0; i < 4; i++) {
                    const CardSaveSlot* save = &cardGetFilePtr()->saves[i];
                    const u16 flags = save->data.flags;
                    char name[24];
                    snprintf(name, sizeof(name), "%.20s", (const char*)save->data.global.playerName);
                    if (flags & CARD_SAVE_FLAG_CORRUPT) {
                        printf("[file-select] File %d: broken\n", i + 1);
                    } else if (flags & CARD_SAVE_FLAG_EMPTY) {
                        printf("[file-select] File %d: New Game\n", i + 1);
                    } else {
                        printf("[file-select] File %d: %s'%s', level %d, story %d\n", i + 1,
                               save->data.global.gsw0 == 0 ? "New, " : "", name, (int)save->data.pouch.level,
                               (int)save->data.global.gsw0);
                    }
                }
                fflush(stdout);
            }
            sStep = F_IDLE;
            return;
        default:
            return;
    }
}
