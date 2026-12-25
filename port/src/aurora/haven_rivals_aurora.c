/* Star Haven's rivals: when each chapter's come (port/include/port/haven_rivals.h), and the board's line in the room
 * that says who comes next and after which chapter (pm64_board_aurora.c reads it first: the board stands in Star
 * Haven with Super Paper Mario's or Sticker Star's bosses on, not only with a Paper Mario 64 ROM). */
#include "port/haven_rivals.h"
#include "port/mod_host.h"
#include "port/postgame_extra.h"
#include "port/spm_bosses.h"
#include "port/ss_bosses.h"
#include "port/tr.h"

#include <stdio.h>
#include <string.h>

static const int kAfterChapter[8] = {PORT_HAVEN_AFTER_CH1, PORT_HAVEN_AFTER_CH2, PORT_HAVEN_AFTER_CH3,
                                     PORT_HAVEN_AFTER_CH4, PORT_HAVEN_AFTER_CH5, PORT_HAVEN_AFTER_CH6,
                                     PORT_HAVEN_AFTER_CH7, PORT_HAVEN_AFTER_CH8};

int portHavenAfterChapter(int chapter) {
    chapter = chapter < 1 ? 1 : chapter > 8 ? 8 : chapter;
    return kAfterChapter[chapter - 1];
}

int portHavenChapterOf(int story) {
    int c = 1, k;
    for (k = 0; k < 8; k++) {
        if (story >= kAfterChapter[k]) {
            c = k + 1;
        }
    }
    return c;
}

static int jp(void) {
    return PORT_GAME_ID[3] == 'J';
}

/* a line of the game's window: 30 columns, three lines a page (the JP text is written broken) */
static void setLaidOut(const char* tag, const char* text) {
    portModsSetMessage(tag, jp() ? text : portGameLayout(text, 30, 3));
}

/* "%s and %s" / "%d ... %s": the values put in by hand, in the order written (a translation keeps it) */
static void putIn(char* out, size_t size, const char* format, const char* a, const char* b) {
    const char* at = strstr(format, "%s");
    const char* at2 = at != NULL ? strstr(at + 2, "%s") : NULL;
    if (at == NULL) {
        snprintf(out, size, "%s", format);
    } else if (at2 == NULL || b == NULL) {
        snprintf(out, size, "%.*s%s%s", (int)(at - format), format, a, at + 2);
    } else {
        snprintf(out, size, "%.*s%s%.*s%s%s", (int)(at - format), format, a, (int)(at2 - at - 2), at + 2, b, at2 + 2);
    }
}

int portHavenRivalsText(void) {
    int spmCh = 0, ssCh = 0, chapter;
    const char* spm;
    const char* ss;
    char a[64], b[64], names[160], text[400], num[8];
    const char* at;
    if (!portSpmBossesHaven() && !portSsBossesHaven()) {
        return 0;
    }
    spm = portSpmBossesHaven() ? portSpmBossNext(&spmCh) : NULL;
    ss = portSsBossesHaven() ? portSsBossNext(&ssCh) : NULL;
    if (spm == NULL && ss == NULL) {
        snprintf(text, sizeof(text), "%s", portTrMessage("Every rival has come. Talk to one to fight!<k>"));
        printf("[haven] rivals board: every rival has come\n");
        fflush(stdout);
        setLaidOut("pc_hv_rivals", text);
        return 1;
    }
    /* (the earlier one's; both games' come after the same chapters, so they are the same while both are on) */
    if (spm != NULL && ss != NULL && spmCh != ssCh) {
        if (spmCh < ssCh) {
            ss = NULL;
        } else {
            spm = NULL;
        }
    }
    chapter = spm != NULL ? spmCh : ssCh;
    snprintf(a, sizeof(a), "%s", portTrMessage(spm != NULL ? spm : ss));
    if (spm != NULL && ss != NULL) {
        snprintf(b, sizeof(b), "%s", portTrMessage(ss));
        putIn(names, sizeof(names), portTrMessage("%s and %s"), a, b);
    } else {
        snprintf(names, sizeof(names), "%s", a);
    }
    /* the chapter's number and the names, in whichever order a translation has them (three lines of the window: no
       heading, which left "Next:" alone on the first page before the names) */
    snprintf(text, sizeof(text), "%s", portTrMessage("Coming next, after chapter %d: %s.<k>"));
    snprintf(num, sizeof(num), "%d", chapter);
    at = strstr(text, "%d");
    if (at != NULL) {
        char tmp[400];
        snprintf(tmp, sizeof(tmp), "%.*s%s%s", (int)(at - text), text, num, at + 2);
        putIn(text, sizeof(text), tmp, names, NULL);
    }
    printf("[haven] rivals board: next %s%s%s, after chapter %d\n", spm != NULL ? spm : "",
           spm != NULL && ss != NULL ? " and " : "", ss != NULL ? ss : "", chapter);
    fflush(stdout);
    setLaidOut("pc_hv_rivals", text);
    return 1;
}
