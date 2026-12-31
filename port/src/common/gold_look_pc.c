/* Gold, the Journal's reward look (port/include/port/gold_look.h): unlocked with the Gold Medal, worn from the
 * Wardrobe, said over the picture once when the file in play earns it. The painting is port/settings/features/
 * gold_look.cpp's and cosmetics.cpp's; this is the condition, the setting and the notice. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "port/gold_look.h"
#include "port/postgame_extra.h"
#include "port/settings.h"
#include "port/tr.h"
#include "port/haven_rivals.h" /* PORT_HAVEN_AFTER_CH4 */
#include "port/open_world.h"   /* portStoryReached */
#include "driver/seqdrv.h"
#include "mario/mario.h"
#include "mario/mariost.h"
#include "port/practice.h"

void portSaveStateNotice(const char* text); /* (savestate_aurora.c; gameplus_pc.c's weak stub) */
const char* portSaveStateStatus(void);      /* (savestate_aurora.c; the weak stub below for headless) */

__attribute__((weak)) const char* portSaveStateStatus(void) {
    return NULL;
}

static int* setting(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("gold_look", 0, 0, 1);
    }
    return sOn;
}

/* (counted once a frame at most: the Journal's three lists are a few hundred flags) */
static unsigned sAt = ~0u;
static int sUnlocked;

int portGoldLookUnlocked(void) {
    const unsigned now = gp != NULL ? gp->retraceCount : 0;
    if (gp == NULL) {
        return 0;
    }
    if (now != sAt) {
        sAt = now;
        sUnlocked = portGoldMedal();
    }
    return sUnlocked;
}

int portGoldLookChosen(void) {
    int* on = setting();
    return on != NULL && *on != 0;
}

int portGoldLookOn(void) {
    return portGoldLookChosen() && portGoldLookUnlocked();
}

void portGoldLookSet(int on) {
    int* s = setting();
    if (s == NULL) {
        return;
    }
    *s = on != 0;
    if (on && portShadowLookChosen()) {
        portShadowLookSet(0);
    }
    portSettingsSave();
    printf("[gold] look %s%s\n", on ? "on" : "off", on && !portGoldLookUnlocked() ? " (locked on this file)" : "");
    fflush(stdout);
}

/* --- Shadow (gold_look.h) */

static int* shadowSetting(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("shadow_look", 0, 0, 1);
    }
    return sOn;
}

int portShadowLookUnlocked(void) {
    return gp != NULL && portStoryReached(PORT_HAVEN_AFTER_CH4);
}

int portShadowLookChosen(void) {
    int* on = shadowSetting();
    return on != NULL && *on != 0;
}

int portShadowLookOn(void) {
    return portShadowLookChosen() && portShadowLookUnlocked();
}

void portShadowLookSet(int on) {
    int* s = shadowSetting();
    if (s == NULL) {
        return;
    }
    *s = on != 0;
    if (on && portGoldLookChosen()) {
        portGoldLookSet(0);
    }
    portSettingsSave();
    printf("[shadow] look %s%s\n", on ? "on" : "off", on && !portShadowLookUnlocked() ? " (locked on this file)" : "");
    fflush(stdout);
}

/* the unlock said once, back in the field and with Mario's own controls (the scenes after the fight done) */
static void shadowFrame(void) {
    static int sHad = -1, sLoads = -2, sWait;
    const SequenceType seq = seqGetSeq();
    int now;
    shadowSetting(); /* (declared before settings.txt is read back) */
    if (gp == NULL || (seq != SEQ_GAME && seq != SEQ_BATTLE && seq != SEQ_MAP_CHANGE)) {
        sHad = -1;
        return;
    }
    if (seq != SEQ_GAME) {
        return;
    }
    now = portShadowLookUnlocked();
    if (sHad < 0 || sLoads != portPracticeFileLoads()) {
        sHad = now;
        sLoads = portPracticeFileLoads();
        printf("[shadow] file in play: %s\n", now ? "unlocked" : "locked");
        fflush(stdout);
        return;
    }
    if (!now || sHad) {
        sHad = now;
        sWait = 0;
        return;
    }
    sWait = marioKeyOffChk() == 0 ? sWait + 1 : 0;
    if (sWait >= 60) {
        sHad = 1;
        portSaveStateNotice(portTr("Shadow unlocked: wear it from the Wardrobe."));
        printf("[shadow] unlock said\n");
        fflush(stdout);
    }
}

void portGoldLookFrame(void) {
    static int sHad = -1, sLoads = -2, sGranted = -2, sPending, sStable;
    static char sShown[192];
    const SequenceType seq = seqGetSeq();
    int now;
    shadowFrame();
    setting(); /* (declared before settings.txt is read back: the saved choice kept) */
    if (gp == NULL || (seq != SEQ_GAME && seq != SEQ_BATTLE && seq != SEQ_MAP_CHANGE)) {
        sHad = -1; /* (the title, a load: the next file's state noted afresh) */
        return;
    }
    if (seq != SEQ_GAME) {
        return; /* (earned in a battle, the last Tattle: said back in the field) */
    }
    now = portGoldLookUnlocked();
    if (sHad < 0 || sLoads != portPracticeFileLoads()) {
        /* what the file had when it came into play is only noted, never said */
        sHad = now;
        sLoads = portPracticeFileLoads();
        printf("[gold] file in play: %s\n", now ? "unlocked" : "locked");
        fflush(stdout);
        return;
    }
    /* (the grant after the file's state is noted: the unlock is then said as a player's would be) */
    if (sGranted != gp->saveSlot) {
        const char* e = getenv("TTYD_GOLD_GRANT");
        sGranted = gp->saveSlot;
        if (e != NULL && e[0] == '1') {
            printf("[gold] condition before the grant: %d\n", portGoldMedal());
            portJournalGrantAll();
            sAt = ~0u;
            printf("[gold] test grant: every Tattle, badge and recipe set; condition now %d\n", portGoldMedal());
            fflush(stdout);
        }
    }
    now = portGoldLookUnlocked();
    if (now && !sHad) {
        printf("[gold] unlocked: every Tattle, badge and recipe on this file\n");
        fflush(stdout);
        sPending = 1;
        sStable = 0;
    }
    sHad = now;
    /* said once the picture's one notice has settled: the last Tattle can unlock costumes in the same frame, each
       said a frame after the other (costume_pc.c), and each would replace this one */
    if (sPending) {
        const char* st = portSaveStateStatus();
        if (strcmp(st != NULL ? st : "", sShown) != 0) {
            snprintf(sShown, sizeof(sShown), "%s", st != NULL ? st : "");
            sStable = 0;
        } else if (++sStable >= 3) {
            portSaveStateNotice(portTr("Gold unlocked: wear it from the Wardrobe."));
            sPending = 0;
            printf("[gold] unlock said\n");
            fflush(stdout);
        }
    }
}
