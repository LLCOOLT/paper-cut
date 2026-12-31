/* Before the iPhone install expires (iOS; Settings > General > Tips, "Install expiry", install_expiry_warn, on):
 * a sideloaded Paper Cut (AltStore, SideStore, Sideloadly; a free Apple ID's install lasts 7 days) stops opening
 * when its provisioning profile runs out, and a player could lose a week to an app that won't start. From three
 * days before, once a day, at a quiet moment (the title screen or the field with Mario's controls his, a few
 * seconds in), a notice says when it runs out and how to refresh it: in AltStore or SideStore, Refresh (or install
 * the same IPA again over it). Saves live in the app's own Documents/Saves and stay through a refresh or a
 * reinstall over it; only deleting the app loses them, which the notice warns about too.
 *
 * The date is the app's own embedded.mobileprovision's ExpirationDate (port/ios/ios_app.m,
 * portIosInstallSecondsLeft). Other systems never warn. The time left is read again each new day (iOS can keep the
 * app suspended for days: one start's reading would go stale) and when the notice shows; "a day" is the player's
 * own calendar day, so the notice comes at most once a day wherever they are, and a clock set back or forward only
 * moves which day it is. Tests, any system: $TTYD_INSTALL_EXPIRES_IN=<seconds> stands for the profile's time left;
 * "[expiry] N days left: told" when the notice is shown. */
#include "port/settings.h"
#include "port/savestate.h"
#include "port/tr.h"
#include "driver/seqdrv.h"
#include "mario/mario.h"
#include "mario/mariost.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <dolphin/vi.h>
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif
#if defined(TARGET_OS_IOS) && TARGET_OS_IOS
#include "port/ios_pc.h"
#endif

#define WARN_DAYS 3
#define QUIET_FRAMES 300 /* five seconds of a quiet screen first */

/* the seconds left (-1: no install expiry here) */
static long long secondsLeft(void) {
    const char* test = getenv("TTYD_INSTALL_EXPIRES_IN");
    if (test != NULL && test[0] != '\0') {
        return atoll(test);
    }
#if defined(TARGET_OS_IOS) && TARGET_OS_IOS
    return portIosInstallSecondsLeft();
#else
    return -1;
#endif
}

static int quietNow(void) {
    const SequenceType seq = seqGetSeq();
    if (seq == SEQ_TITLE) {
        return 1;
    }
    return seq == SEQ_GAME && gp != NULL && !gp->inBattle && marioChkKey();
}

/* the player's calendar day, as a number that changes at their midnight (year * 1000 + day of the year) */
static int localDay(void) {
    const time_t now = time(NULL);
    const struct tm* t = localtime(&now);
    return t != NULL ? (t->tm_year + 1900) * 1000 + t->tm_yday : (int)(now / 86400);
}

/* calendar days from today to the day it runs out (0: today, 1: tomorrow), on the player's calendar */
static int daysUntil(long long left) {
    const time_t now = time(NULL);
    const time_t then = now + (time_t)left;
    struct tm a, b;
    const struct tm* t = localtime(&now);
    if (t == NULL) {
        return (int)(left / 86400);
    }
    a = *t;
    t = localtime(&then);
    if (t == NULL) {
        return (int)(left / 86400);
    }
    b = *t;
    a.tm_hour = b.tm_hour = 12; /* (noon to noon: a daylight saving change moves neither across a day) */
    a.tm_min = b.tm_min = 0;
    a.tm_sec = b.tm_sec = 0;
    a.tm_isdst = b.tm_isdst = -1;
    return (int)((difftime(mktime(&b), mktime(&a)) + 43200) / 86400);
}

void portInstallExpiryFrame(void) {
    static int sDay = -1;   /* the day the time left was last read */
    static int sWaiting;    /* within WARN_DAYS: waiting for a quiet moment */
    static unsigned sTick;
    static int sQuiet;
    static int* sOn;
    static int* sToldDay;
    char english[256], shown[512];
    long long left;
    int days;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("install_expiry_warn", 1, 0, 1);
        sToldDay = portSettingsDeclare("install_expiry_told", 0, 0, 0x7FFFFFFF);
    }
    if ((sTick++ % 60) == 0) { /* (the day looked at once a second) */
        const int today = localDay();
        if (today != sDay) {
            sDay = today;
            left = secondsLeft();
            sWaiting = left >= 0 && left <= (long long)WARN_DAYS * 86400;
            sQuiet = 0;
            if (left >= 0) {
                printf("[expiry] the install runs out in %lld s\n", left);
                fflush(stdout);
            }
        }
    }
    if (!sWaiting || !*sOn || *sToldDay == sDay) {
        return;
    }
    sQuiet = quietNow() ? sQuiet + 1 : 0;
    if (sQuiet < QUIET_FRAMES) {
        return;
    }
    sWaiting = 0;
    *sToldDay = sDay;
    portSettingsSave();
    left = secondsLeft(); /* (as it is now, not as it was at the day's first look) */
    days = left > 0 ? daysUntil(left) : 0;
    if (left <= 0) {
        snprintf(english, sizeof(english), "%s",
                 "This install has run out: refresh it in AltStore or SideStore. Your saves stay; don't delete the "
                 "app.");
        snprintf(shown, sizeof(shown), "%s", portTr(english));
    } else if (days < 1) {
        snprintf(english, sizeof(english), "%s",
                 "This install runs out today: refresh it in AltStore or SideStore. Your saves stay; don't delete "
                 "the app.");
        snprintf(shown, sizeof(shown), "%s", portTr(english));
    } else {
        const char* format = days == 1 ? "This install runs out in %d day: refresh it in AltStore or SideStore. "
                                         "Your saves stay; don't delete the app."
                                       : "This install runs out in %d days: refresh it in AltStore or SideStore. "
                                         "Your saves stay; don't delete the app.";
        snprintf(english, sizeof(english), format, days);
        snprintf(shown, sizeof(shown), "%s", portTrf(format, days));
    }
    portSaveStateNoticeMade(shown, english);
    printf("[expiry] %d days left: told\n", days);
    fflush(stdout);
}
